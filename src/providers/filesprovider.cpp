// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/filesprovider.h"

#include "providers/opener.h"
#include "search/text.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QPluginLoader>
#include <QThread>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
constexpr int VerifyAfter = 2000;     // ms entre duas conferências das pastas, com a barra aberta
constexpr int Steps = 4;              // etapas de leitura por pesquisa (LocalIndex::Limits::milliseconds cada)
constexpr int Rest = 100;             // ms de descanso do disco entre elas
constexpr int Candidates = 400;       // respostas pedidas ao índice externo
}

FilesProvider::FilesProvider(Opener *opener, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
    , m_worker(std::make_shared<Worker>())
{
    m_pool.setMaxThreadCount(1);
    m_pool.setExpiryTimeout(5000);
    m_pool.setThreadPriority(QThread::LowPriority);
}

FilesProvider::~FilesProvider()
{
    cancel();
    m_pool.waitForDone();
}

void FilesProvider::setSource(std::shared_ptr<PathRules> rules, FileBackend *backend, LocalIndex::Limits limits)
{
    cancel();
    m_pool.waitForDone();
    m_worker->fixed = true;
    m_worker->rules = std::move(rules);
    m_worker->limits = limits;
    m_worker->backend = backend;
    m_worker->backendLoaded = true;
    m_worker->local.reset();
    m_worker->opened = true;
}

void FilesProvider::Worker::loadBackend()
{
    if (backendLoaded)
        return;
    backendLoaded = true;
    // Na pasta de compilação, o plugin fica ao lado do programa
    const QStringList folders{QCoreApplication::applicationDirPath(), QStringLiteral(SCOUT_PLUGIN_DIR)};
    for (const QString &folder : folders) {
        const QString file = folder + "/scout-baloo.so"_L1;
        if (!QFile::exists(file))
            continue;
        QPluginLoader loader(file);
        backend = qobject_cast<FileBackend *>(loader.instance());
        if (backend)
            break;
        qWarning("Baloo: %s", qPrintable(loader.errorString()));
    }
}

// Uma conferência por abertura da barra: o que mudou nas configurações e nos discos vale a partir dela
void FilesProvider::Worker::prepare()
{
    const bool first = opened.exchange(false);
    if (first) {
        loadBackend();
        backendUsable = backend && backend->available();
        if (!fixed) {
            // Regras novas: os nomes lidos com as antigas não servem mais
            if (!rules || rules->signature() != PathRules::currentSignature() || !(rules->mounts() == MountTable::current())) {
                rules = PathRules::load();
                local.reset();
            }
        }
    }
    if (first || verified.hasExpired(VerifyAfter)) {
        rules->forgetFolders();
        if (local)
            local->verify();
        verified.start();
    }
}

LocalIndex *FilesProvider::Worker::index(const QByteArrayList &roots)
{
    if (!local || localRoots != roots) {
        local = std::make_unique<LocalIndex>(rules, roots, limits);
        localRoots = roots;
    }
    return local.get();
}

static QString shortFolder(const QString &path)
{
    const QString folder = QFileInfo(path).path();
    const QString home = QDir::homePath();
    if (folder == home)
        return u"~"_s;
    return folder.startsWith(home + u'/') ? u'~' + folder.sliced(home.size()) : folder;
}

// Transforma em resultados os primeiros que existem e são permitidos. Recebe mais do que o limite: o que foi
// apagado ou excluído dá lugar ao seguinte.
QList<SearchResult> FilesProvider::Worker::describe(const QList<FileMatch> &matches, int limit) const
{
    const QMimeDatabase mimes;
    QList<SearchResult> results;
    for (const FileMatch &match : matches) {
        if (results.size() == limit)
            break;
        const PathRules::Target target = rules->check(match.path);
        if (!target.valid)
            continue;
        SearchResult result;
        result.key = "file:"_L1 + match.path;
        result.target = match.path;
        result.title = match.path.sliced(match.path.lastIndexOf(u'/') + 1);
        result.score = match.score;
        QString kind;
        if (target.folder) {
            result.icon = u"folder"_s;
            kind = tr("Pasta");
        } else {
            // Só pela extensão: o conteúdo do arquivo não é lido. Pelo nome, e não pelo caminho, o Qt nem
            // consulta o disco.
            const QMimeType type = mimes.mimeTypeForFile(result.title, QMimeDatabase::MatchExtension);
            result.icon = type.iconName();
            kind = type.isDefault() ? tr("Arquivo") : type.comment();
        }
        result.subtitle = kind + u" — "_s + shortFolder(match.path);
        result.copy = match.path;
        result.alternate = true;
        result.hint = tr("Ctrl+Enter abre a pasta · Ctrl+C copia o caminho");
        results.append(result);
    }
    return results;
}

static void sortByScore(QList<FileMatch> &matches)
{
    std::stable_sort(matches.begin(), matches.end(), [](const FileMatch &a, const FileMatch &b) { return a.score > b.score; });
}

QList<FileMatch> FilesProvider::Worker::external(const QStringList &words, int limit, const std::atomic_bool &cancelled,
                                                 bool *partial)
{
    const QStringList paths = backend->candidates(words, Candidates, cancelled);
    QList<FileMatch> matches;
    const qsizetype homeLevels = QDir::homePath().count(u'/');
    for (const QString &path : paths) {
        const int points = Text::fileNameScore(words, Text::folded(path.sliced(path.lastIndexOf(u'/') + 1)));
        // O índice tem as regras dele; as do Scout valem também aqui
        if (points == 0 || !rules->allows(rules->normalized(QFile::encodeName(path))))
            continue;
        const int depth = int(qMax<qsizetype>(0, path.count(u'/') - homeLevels - 1));
        matches.append({path, false, qMax(1, points - qMin(12, depth * 2))});
    }
    // Resposta cortada só importa se faltou o que mostrar
    *partial = !backend->settled() || (paths.size() >= Candidates && matches.size() < limit);
    sortByScore(matches);
    // O índice não diz o que é pasta: consulta o disco só para os melhores
    if (matches.size() > limit * 4)
        matches.resize(limit * 4);
    for (FileMatch &match : matches) {
        if (cancelled)
            return {};
        match.folder = rules->check(match.path).folder;
        match.score += match.folder ? 3 : 0;
    }
    sortByScore(matches);
    return matches;
}

void FilesProvider::search(const SearchQuery &query, quint64 ticket)
{
    cancel();
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    m_pool.start([this, worker = m_worker, cancelled = m_cancelled, words = query.words, ticket, limit = limit()] {
        if (*cancelled)
            return;
        // O destruidor espera esta linha terminar, então "this" continua válido aqui; a entrega é
        // descartada pelo Qt se o provedor sumir antes dela
        const auto report = [&](const QList<FileMatch> &matches, bool finished, bool partial) {
            if (*cancelled)
                return;
            QMetaObject::invokeMethod(this, [this, cancelled, ticket, finished, partial,
                                             results = worker->describe(matches, limit)] {
                if (!*cancelled)
                    emit found(ticket, results, finished, partial);
            }, Qt::QueuedConnection);
        };
        worker->prepare();

        QList<FileMatch> indexed;
        bool indexPartial = false;
        QByteArrayList roots = worker->rules->roots();
        if (worker->backendUsable) {
            indexed = worker->external(words, limit, *cancelled, &indexPartial);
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
        LocalIndex::Outcome outcome = local->search(words, wide, *cancelled, progress);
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

// Entre aparecer na lista e ser escolhido, o arquivo pode ter sido apagado ou trocado por um atalho para
// outro lugar. A conferência é feita fora da linha da interface, como todo acesso ao disco.
void FilesProvider::open(const SearchResult &result, bool folder)
{
    cancel();
    m_pool.start([this, worker = m_worker, path = result.target, title = result.title, folder] {
        const bool valid = worker->rules && worker->rules->check(path).valid;
        QMetaObject::invokeMethod(this, [this, valid, path, title, folder] {
            if (valid)
                m_opener->openPath(folder ? QFileInfo(path).path() : path);
            else
                emit failed(tr("Não foi possível abrir %1").arg(title), tr("Ele foi movido, apagado ou não pode ser lido."));
        }, Qt::QueuedConnection);
    });
}

void FilesProvider::prepare() { m_worker->opened = true; }

void FilesProvider::release()
{
    cancel();
    m_pool.start([worker = m_worker] {
        worker->local.reset();
        if (worker->rules)
            worker->rules->forgetFolders();
    });
}
