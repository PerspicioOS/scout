// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/windowprovider.h"

#include "search/text.h"

#include <KService>

#include <QCoreApplication>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
constexpr int IdleTime = 400;    // ms sem pesquisar janelas até desligar a fonte
}

WindowProvider::WindowProvider(std::unique_ptr<WindowSource> source, QObject *parent)
    : SearchProvider(parent)
    , m_source(std::move(source))
{
    connect(m_source.get(), &WindowSource::stateChanged, this, &WindowProvider::answer);
    m_idle.setSingleShot(true);
    m_idle.setInterval(IdleTime);
    connect(&m_idle, &QTimer::timeout, this, [this] { m_source->stop(); });
}

void WindowProvider::search(const SearchQuery &query, quint64 ticket)
{
    m_idle.stop();
    m_query = query;
    m_ticket = ticket;
    m_waiting = true;
    m_source->start();
    answer();
}

// Chamado a cada tecla: só desliga se nenhuma pesquisa de janelas vier em seguida
void WindowProvider::cancel()
{
    m_waiting = false;
    if (m_source->state() != WindowSource::State::Stopped)
        m_idle.start();
}

void WindowProvider::release()
{
    cancel();
    m_idle.stop();
    m_source->stop();
    m_apps = {};
}

WindowProvider::App WindowProvider::application(const QString &id)
{
    if (id.isEmpty())
        return {};
    auto known = m_apps.constFind(id);
    if (known == m_apps.constEnd()) {
        KService::Ptr service = KService::serviceByDesktopName(id);
        if (!service)
            service = KService::serviceByDesktopName(id.toLower());
        if (!service)
            service = KService::serviceByStorageId(id);
        known = m_apps.insert(id, service ? App{service->name(), service->icon()} : App{});
    }
    return *known;
}

void WindowProvider::answer()
{
    const WindowSource::State state = m_source->state();
    if (!m_waiting)
        return;
    if (state == WindowSource::State::Starting || state == WindowSource::State::Stopped) {
        emit found(m_ticket, {}, false);
        return;
    }
    m_waiting = false;
    QList<SearchResult> results;
    if (state != WindowSource::State::Ready) {
        SearchResult notice;
        notice.key = u"window:"_s;
        notice.icon = u"dialog-information"_s;
        notice.title = tr("As janelas abertas não podem ser listadas aqui");
        notice.subtitle = state == WindowSource::State::Refused ? tr("O KWin só libera a lista ao Scout instalado pelo pacote")
                                                                : tr("É preciso uma sessão Wayland com o KWin");
        notice.score = 1;
        notice.enabled = false;
        notice.firm = false;
        emit found(m_ticket, {notice}, true);
        return;
    }
    const QList<WindowSource::Window> windows = m_source->windows();
    for (const WindowSource::Window &window : windows) {
        // O próprio Scout e o que não é uma janela para a pessoa: painéis, papel de parede, superfícies da Shell
        if (window.hidden || window.pid == quint32(QCoreApplication::applicationPid()) || (window.title.isEmpty() && window.app.isEmpty()))
            continue;
        const App app = application(window.app);
        const QString name = app.name.isEmpty() ? window.app : app.name;
        SearchResult result;
        result.score = 50;
        if (!m_query.words.isEmpty()) {
            // Cada palavra pode estar no título ou no aplicativo: "fine documentos"
            result.score = qMax(Text::score(m_query.words, Text::folded(name)), Text::score(m_query.words, Text::folded(window.title)));
            if (result.score == 0)
                result.score = Text::score(m_query.words, Text::folded(name + u' ' + window.app + u' ' + window.title)) / 2;
            if (result.score == 0)
                continue;
        }
        result.key = "window:"_L1 + window.id;
        result.target = window.id;
        result.title = window.title.isEmpty() ? name : window.title;
        QStringList parts;
        if (!name.isEmpty() && name != result.title)
            parts.append(name);
        if (window.minimized)
            parts.append(tr("Minimizada"));
        if (!window.desktop.isEmpty())
            parts.append(window.desktop);
        result.subtitle = parts.isEmpty() ? tr("Janela aberta") : parts.join(u" · "_s);
        result.icon = !app.icon.isEmpty() ? app.icon : !window.icon.isEmpty() ? window.icon : u"application-x-executable"_s;
        result.hint = window.minimized ? tr("Enter restaura a janela") : tr("Enter mostra a janela");
        results.append(result);
    }
    std::stable_sort(results.begin(), results.end(), [](const SearchResult &a, const SearchResult &b) { return a.score > b.score; });
    emit found(m_ticket, results, true, results.size() > MaxFiltered);
}

void WindowProvider::activate(const SearchResult &result)
{
    if (!m_source->activate(result.target))
        emit failed(tr("%1 não está mais aberta").arg(result.title), tr("A janela foi fechada."));
}
