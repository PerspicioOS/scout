// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "search/searchengine.h"

#include "search/filters.h"
#include "search/text.h"

#include <QSet>

#include <algorithm>

SearchEngine::SearchEngine(QObject *parent)
    : QObject(parent)
{
}

SearchEngine::~SearchEngine() = default;

void SearchEngine::addProvider(std::unique_ptr<SearchProvider> provider)
{
    auto source = std::make_unique<Source>();
    Source *raw = source.get();
    raw->timer = std::make_unique<QTimer>();
    raw->timer->setSingleShot(true);
    raw->timer->setInterval(provider->delay());
    connect(raw->timer.get(), &QTimer::timeout, this, [this, raw] { raw->provider->search(m_query, m_ticket); });
    connect(provider.get(), &SearchProvider::found, this,
            [this, raw](quint64 ticket, const QList<SearchResult> &results, bool finished, bool partial) {
                accept(*raw, ticket, results, finished, partial);
            });
    connect(provider.get(), &SearchProvider::failed, this, &SearchEngine::failed);
    raw->provider = std::move(provider);
    m_sources.push_back(std::move(source));
}

SearchProvider *SearchEngine::provider(const QString &id) const
{
    for (const auto &source : m_sources) {
        if (source->provider->id() == id)
            return source->provider.get();
    }
    return nullptr;
}

void SearchEngine::setQuery(const QString &text)
{
    m_typed = text.trimmed();
    const Filters::Parsed parsed = Filters::parse(m_typed);
    SearchQuery query{parsed.text, Text::words(parsed.text), parsed.filter};
    const bool sameFilter = query.filter == m_query.filter;
    const bool same = sameFilter && query.words == m_query.words;
    m_query = std::move(query);
    if (same)
        return;

    ++m_ticket;
    m_top.clear();
    m_starting = true;
    for (const auto &source : m_sources) {
        SearchProvider *provider = source->provider.get();
        source->timer->stop();
        provider->cancel();
        source->partial = false;
        source->busy = provider->serves(m_query.filter)
            && (m_query.words.isEmpty() ? !m_query.filter.isEmpty() && provider->browses()
                                        : m_query.text.size() >= provider->minimumLength());
        if (!source->busy || !sameFilter)
            source->results.clear();
        if (!source->busy)
            continue;
        if (provider->delay() == 0) {
            source->results.clear();
            provider->search(m_query, m_ticket);
        } else {
            // O que já estava na lista e ainda combina continua nela até a resposta nova chegar:
            // a lista não pisca a cada tecla
            for (SearchResult &result : source->results) {
                if (provider->matchesTitle())
                    result.score = qMin(result.score, Text::fileNameScore(m_query.words, Text::folded(result.title)));
            }
            source->results.removeIf([](const SearchResult &result) { return result.score == 0; });
            source->timer->start();
        }
    }
    m_starting = false;
    publish();
}

void SearchEngine::accept(Source &source, quint64 ticket, const QList<SearchResult> &results, bool finished,
                          bool partial)
{
    if (ticket != m_ticket || !source.busy)
        return;    // resposta de uma pesquisa que já mudou
    // Uma resposta parcial vazia não apaga o que veio da pesquisa anterior e ainda vale
    if (finished || !results.isEmpty()) {
        source.results = results;
        const QString id = source.provider->id();
        for (SearchResult &result : source.results) {
            result.provider = id;
            // Com este filtro, Enter abre o terminal (veja activate): a dica acompanha
            if (result.terminal && m_query.filter == Filters::Terminal)
                result.hint = tr("Enter terminal · Ctrl+Enter pasta · Ctrl+C caminho");
        }
        std::stable_sort(source.results.begin(), source.results.end(),
                         [](const SearchResult &a, const SearchResult &b) { return a.score > b.score; });
        const int limit = source.provider->limitFor(m_query.filter);
        if (source.results.size() > limit)
            source.results.resize(limit);
    }
    source.busy = !finished;
    source.partial = partial;
    if (!m_starting)
        publish();
}

void SearchEngine::publish()
{
    QList<SearchResult> merged;
    bool searching = false;
    bool partial = false;
    QString immediateTop;
    int immediateScore = 0;
    for (const auto &source : m_sources) {
        searching = searching || source->busy;
        partial = partial || source->partial;
        merged += source->results;
        if (source->provider->delay() == 0 && !source->results.isEmpty() && source->results.constFirst().firm
            && source->results.constFirst().score > immediateScore) {
            immediateScore = source->results.constFirst().score;
            immediateTop = source->results.constFirst().key;
        }
    }
    // Empates mantêm a ordem de registro dos provedores e a ordem de cada um
    std::stable_sort(merged.begin(), merged.end(),
                     [](const SearchResult &a, const SearchResult &b) { return a.score > b.score; });

    // O mesmo item vindo de dois provedores aparece uma vez, na melhor posição
    QSet<QString> seen;
    merged.removeIf([&seen](const SearchResult &result) {
        const qsizetype before = seen.size();
        seen.insert(result.key);
        return seen.size() == before;
    });

    // O primeiro resultado imediato não sai do lugar quando chegam os demorados: quem digita rápido e
    // aperta Enter abre exatamente o que estava vendo
    if (m_top.isEmpty() && !merged.isEmpty() && merged.constFirst().key == immediateTop)
        m_top = immediateTop;
    if (!m_top.isEmpty()) {
        const auto top = std::find_if(merged.begin(), merged.end(),
                                      [this](const SearchResult &result) { return result.key == m_top; });
        if (top != merged.end())
            std::rotate(merged.begin(), top, top + 1);
    }
    if (merged.size() > MaxResults)
        merged.resize(MaxResults);

    const bool changed = merged != m_results;
    m_results = std::move(merged);
    const bool searchingBefore = m_searching;
    m_searching = searching;
    const bool partialBefore = m_partial;
    m_partial = partial;
    if (changed)
        emit resultsChanged();
    if (partialBefore != m_partial)
        emit partialChanged();
    if (searchingBefore != m_searching)
        emit searchingChanged();
}

bool SearchEngine::activate(const SearchResult &result)
{
    SearchProvider *owner = provider(result.provider);
    if (!owner)
        return false;
    // Em "@terminal downloads", abrir é abrir o terminal
    if (result.terminal && m_query.filter == Filters::Terminal)
        owner->activateTerminal(result);
    else
        owner->activate(result);
    return true;
}

bool SearchEngine::activateAlternate(const SearchResult &result)
{
    SearchProvider *owner = provider(result.provider);
    if (!owner || !result.alternate)
        return false;
    owner->activateAlternate(result);
    return true;
}

bool SearchEngine::activateTerminal(const SearchResult &result)
{
    SearchProvider *owner = provider(result.provider);
    if (!owner || !result.terminal)
        return false;
    owner->activateTerminal(result);
    return true;
}

void SearchEngine::prepare()
{
    for (const auto &source : m_sources)
        source->provider->prepare();
}

void SearchEngine::release()
{
    for (const auto &source : m_sources)
        source->provider->release();
}
