// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/filesprovider.h"

#include "providers/opener.h"
#include "search/filters.h"
#include "search/text.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QThread>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
constexpr int Steps = 4;              // etapas de leitura por pesquisa (LocalIndex::Limits::milliseconds cada)
constexpr int Rest = 100;             // ms de descanso do disco entre elas
constexpr int Candidates = 400;       // respostas pedidas ao índice externo
}

FilesProvider::FilesProvider(Opener *opener, std::shared_ptr<FileAccess> files, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
    , m_files(files ? std::move(files) : std::make_shared<FileAccess>())
{
}

FilesProvider::~FilesProvider()
{
    cancel();
    m_files->pool.waitForDone();
}

void FilesProvider::setSource(std::shared_ptr<PathRules> rules, FileBackend *backend, LocalIndex::Limits limits)
{
    cancel();
    m_files->setSource(std::move(rules), backend, limits);
}

// Transforma em resultados os primeiros que existem e são permitidos. Recebe mais do que o limite: o que foi
// apagado ou excluído dá lugar ao seguinte.
static QList<SearchResult> describe(FileAccess::Worker &worker, const QList<FileMatch> &matches, int limit, FileKind kind,
                                    bool terminal)
{
    QList<SearchResult> results;
    for (const FileMatch &match : matches) {
        if (results.size() == limit)
            break;
        const PathRules::Target target = worker.rules->check(match.path);
        if (!target.valid || (kind != FileKind::Any && target.folder != FileTypes::folders(kind)))
            continue;
        QString type;
        SearchResult result = FileAccess::describe(match.path, target.folder, terminal, &type);
        result.score = match.score;
        result.subtitle = type + u" — "_s + PathRules::display(QFileInfo(match.path).path());
        results.append(result);
    }
    return results;
}

static void sortByScore(QList<FileMatch> &matches)
{
    std::stable_sort(matches.begin(), matches.end(), [](const FileMatch &a, const FileMatch &b) { return a.score > b.score; });
}

static QList<FileMatch> external(FileAccess::Worker &worker, const QStringList &words, int limit, FileKind kind,
                                 const std::atomic_bool &cancelled, bool *partial)
{
    PathRules *rules = worker.rules.get();
    const QStringList paths = worker.backend->candidates(words, Candidates, kind, cancelled);
    QList<FileMatch> matches;
    const qsizetype homeLevels = QDir::homePath().count(u'/');
    for (const QString &path : paths) {
        const QString name = path.sliced(path.lastIndexOf(u'/') + 1);
        const int points = Text::fileNameScore(words, Text::folded(name));
        // O índice tem as regras dele; as do Scout valem também aqui
        if (points == 0 || !worker.types.matches(kind, name) || !rules->allows(rules->normalized(QFile::encodeName(path))))
            continue;
        const int depth = int(qMax<qsizetype>(0, path.count(u'/') - homeLevels - 1));
        matches.append({path, false, qMax(1, points - qMin(12, depth * 2))});
    }
    // Resposta cortada só importa se faltou o que mostrar
    *partial = !worker.backend->settled() || (paths.size() >= Candidates && matches.size() < limit);
    sortByScore(matches);
    // O índice não diz o que é pasta: consulta o disco só para os melhores, ou até achar o bastante do tipo pedido
    if (kind == FileKind::Any && matches.size() > limit * 4)
        matches.resize(limit * 4);
    int enough = limit * 4;
    for (FileMatch &match : matches) {
        if (cancelled)
            return {};
        if (enough == 0) {
            match.score = 0;
            continue;
        }
        const PathRules::Target target = rules->check(match.path);
        match.folder = target.folder;
        if (kind != FileKind::Any && (!target.valid || target.folder != FileTypes::folders(kind))) {
            match.score = 0;
            continue;
        }
        --enough;
        match.score += match.folder ? 3 : 0;
    }
    matches.removeIf([](const FileMatch &match) { return match.score == 0; });
    *partial = *partial || (paths.size() >= Candidates && matches.size() < limit);
    sortByScore(matches);
    return matches;
}

// Os filtros de tipo são a mesma pesquisa, com uma peneira a mais
static FileKind kindOf(const QString &filter)
{
    static const QHash<QString, FileKind> kinds{
        {Filters::Files, FileKind::Files},   {Filters::Folders, FileKind::Folders}, {Filters::Pdf, FileKind::Pdf},
        {Filters::Images, FileKind::Images}, {Filters::Videos, FileKind::Videos},   {Filters::Music, FileKind::Music},
        {Filters::Documents, FileKind::Documents}, {Filters::Code, FileKind::Code},
    };
    return kinds.value(filter, FileKind::Any);
}

bool FilesProvider::serves(const QString &filter) const
{
    return filter.isEmpty() || kindOf(filter) != FileKind::Any
        || (filter == Filters::Terminal && m_opener->hasTerminal());
}

void FilesProvider::search(const SearchQuery &query, quint64 ticket)
{
    cancel();
    const FileKind kind = query.filter == Filters::Terminal ? FileKind::Folders : kindOf(query.filter);
    const bool terminal = m_opener->hasTerminal();
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    m_files->pool.start([this, worker = m_files->worker, cancelled = m_cancelled, words = query.words, ticket, kind, terminal,
                  limit = limitFor(query.filter)] {
        if (*cancelled)
            return;
        // O destruidor espera esta linha terminar, então "this" continua válido aqui; a entrega é
        // descartada pelo Qt se o provedor sumir antes dela
        const auto report = [&](const QList<FileMatch> &matches, bool finished, bool partial) {
            if (*cancelled)
                return;
            QMetaObject::invokeMethod(this, [this, cancelled, ticket, finished, partial,
                                             results = describe(*worker, matches, limit, kind, terminal)] {
                if (!*cancelled)
                    emit found(ticket, results, finished, partial);
            }, Qt::QueuedConnection);
        };
        worker->prepare();

        QList<FileMatch> indexed;
        bool indexPartial = false;
        QByteArrayList roots = worker->rules->roots();
        if (worker->backendUsable) {
            indexed = external(*worker, words, limit, kind, *cancelled, &indexPartial);
            // Pastas acrescentadas no scout.conf que o Baloo não indexa são lidas aqui
            roots = worker->rules->outsideBaloo();
            if (roots.isEmpty()) {
                worker->local.reset();
                report(indexed, true, indexPartial);
                return;
            }
        }
        const auto merged = [&](const QList<FileMatch> &own) {
            if (indexed.isEmpty())
                return own;
            QList<FileMatch> all = indexed;
            for (const FileMatch &match : own) {
                if (std::none_of(indexed.cbegin(), indexed.cend(), [&](const FileMatch &o) { return o.path == match.path; }))
                    all.append(match);
            }
            sortByScore(all);
            return all;
        };

        if (!indexed.isEmpty())
            report(indexed, false, false);    // sem esperar a leitura das pastas acrescentadas

        LocalIndex *local = worker->index(roots);
        const int wide = limit * 4;    // com sobra para o que describe() descartar
        bool waited = false;           // a primeira etapa já passou: a barra avisa que falta
        const auto progress = [&](const QList<FileMatch> &matches, bool finished) {
            report(merged(matches), finished, finished ? local->partial() || indexPartial : waited);
        };
        LocalIndex::Outcome outcome = local->search(words, wide, *cancelled, progress, kind);
        for (int step = 1; outcome == LocalIndex::Outcome::Paused && step < Steps; ++step) {
            waited = true;
            report(merged(local->best(wide)), false, true);
            for (int rest = 0; rest < Rest && !*cancelled; rest += 10)
                QThread::msleep(10);
            outcome = local->resume(*cancelled, progress);
        }
        // Tempo esgotado: responde com o que há. A próxima pesquisa continua de onde esta parou.
        if (outcome == LocalIndex::Outcome::Paused)
            report(merged(local->best(wide)), true, true);
    });
}

void FilesProvider::cancel()
{
    if (m_cancelled)
        *m_cancelled = true;
}

void FilesProvider::open(const SearchResult &result, FileAccess::Action action)
{
    cancel();
    m_files->open(this, m_opener, result.target, result.title, action);
}

void FilesProvider::prepare() { m_files->prepare(); }

void FilesProvider::release()
{
    cancel();
    m_files->release();
}
