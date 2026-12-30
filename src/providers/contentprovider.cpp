// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/contentprovider.h"

#include "providers/opener.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QPluginLoader>
#include <QSet>

using namespace Qt::StringLiterals;

namespace {
constexpr int Candidates = 200;    // respostas pedidas ao índice
constexpr int FolderLength = 26;   // letras da pasta na linha, para o trecho caber
}

ContentProvider::ContentProvider(Opener *opener, std::shared_ptr<FileAccess> files, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
    , m_files(std::move(files))
{
}

ContentProvider::~ContentProvider()
{
    cancel();
    m_files->pool.waitForDone();
}

void ContentProvider::Reader::load()
{
    if (loaded)
        return;
    loaded = true;
    // Na pasta de compilação, o plugin fica ao lado do programa
    const QStringList folders{QCoreApplication::applicationDirPath(), QStringLiteral(SCOUT_PLUGIN_DIR)};
    for (const QString &folder : folders) {
        const QString file = folder + "/scout-content.so"_L1;
        if (!QFile::exists(file))
            continue;
        QPluginLoader loader(file);
        plugin = qobject_cast<ExcerptReader *>(loader.instance());
        if (plugin)
            break;
        qWarning("Conteúdo: %s", qPrintable(loader.errorString()));
    }
}

void ContentProvider::setReader(ExcerptReader *reader)
{
    m_files->pool.waitForDone();
    m_reader->plugin = reader;
    m_reader->loaded = true;
}

void ContentProvider::cancel()
{
    if (m_cancelled)
        *m_cancelled = true;
}

// Uma pesquisa, na linha de trabalho
struct ContentProvider::Task {
    FileAccess::Worker &worker;
    ExcerptReader *reader;
    const QStringList &words;
    const Limits &limits;
    const std::atomic_bool &cancelled;
    int limit;

    QList<Hit> hits = {};
    bool partial = false;
    int step = 0;

    bool allowed(const QString &path) const
    {
        const PathRules::Target target = worker.rules->check(path);
        return target.valid && !target.folder;
    }

    // O que o índice do Baloo encontrou, pelas regras do Scout
    void indexed()
    {
        const QStringList paths = worker.backend->containing(words, Candidates, cancelled);
        for (const QString &path : paths) {
            if (cancelled)
                return;
            if (hits.size() == limit) {
                partial = true;
                break;
            }
            if (worker.rules->allows(worker.rules->normalized(QFile::encodeName(path))) && allowed(path))
                hits.append({path, {}});
        }
        partial = partial || !worker.backend->settled() || (paths.size() >= Candidates && hits.size() < limit);
    }

    // Um trecho por vez, avisando a cada um: a lista já está na tela
    template<typename Report> void excerpts(const Report &report)
    {
        if (!reader)
            return;
        QElapsedTimer clock;
        clock.start();
        const qsizetype last = qMin<qsizetype>(hits.size(), limits.excerpts);
        for (qsizetype i = 0; i < last && !cancelled && !clock.hasExpired(limits.excerptMilliseconds); ++i) {
            hits[i].excerpt = reader->find(hits.at(i).path, words, {}, cancelled);
            if (!hits.at(i).excerpt.text.isEmpty())
                report(false);
        }
    }

    // Leitura direta, autorizada no scout.conf
    template<typename Report> void scan(const QByteArrayList &roots, FileKind kind, const Report &report)
    {
        if (roots.isEmpty() || !reader)
            return;
        QElapsedTimer clock;
        clock.start();
        LocalIndex *local = worker.index(roots);
        LocalIndex::Outcome outcome = local->read(cancelled);
        while (outcome == LocalIndex::Outcome::Paused && !clock.hasExpired(limits.milliseconds))
            outcome = local->read(cancelled);
        partial = partial || local->partial();
        bool more = false;
        const QStringList paths = local->files(kind, limits.files, &more);
        partial = partial || more;
        QSet<QString> known;
        for (const Hit &hit : std::as_const(hits))
            known.insert(hit.path);
        qint64 total = 0;
        clock.restart();
        ExcerptReader::Limits each;
        each.bytes = limits.fileSize;
        for (const QString &path : paths) {
            if (cancelled)
                return;
            if (hits.size() == limit || total >= limits.total || clock.hasExpired(limits.milliseconds)) {
                partial = true;
                break;
            }
            const qint64 size = QFileInfo(path).size();
            if (size > limits.fileSize) {
                partial = true;
                continue;
            }
            if (size == 0 || known.contains(path) || !allowed(path))
                continue;
            total += size;
            const Excerpt excerpt = reader->find(path, words, each, cancelled);
            if (excerpt.complete) {
                hits.append({path, excerpt});
                report(false);
            }
        }
    }
};

void ContentProvider::search(const SearchQuery &query, quint64 ticket)
{
    cancel();
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    m_files->pool.start([this, worker = m_files->worker, loader = m_reader, cancelled = m_cancelled, words = query.words, ticket,
                         limits = m_limits, limit = limitFor(query.filter)] {
        if (*cancelled)
            return;
        worker->prepare();
        loader->load();
        const bool authorized = worker->rules->readsTextFiles();
        const bool index = worker->backendUsable && worker->backend->readsContent();
        // A última linha da lista fica para o aviso
        Task task{*worker, loader->plugin, words, limits, *cancelled, index ? limit : limit - 1};
        // O destruidor espera esta linha terminar, então "this" continua válido aqui
        const auto report = [&](bool finished) {
            QMetaObject::invokeMethod(this, [this, cancelled, ticket, hits = task.hits, finished, index, authorized, partial = task.partial] {
                if (*cancelled)
                    return;
                QList<SearchResult> results;
                for (const Hit &hit : hits)
                    results.append(describe(hit, int(results.size())));
                if (finished && !index) {
                    SearchResult notice;
                    notice.key = u"content:"_s;
                    notice.icon = u"dialog-information"_s;
                    notice.title = authorized ? tr("Só os arquivos de texto foram lidos") : tr("A pesquisa no conteúdo está desligada");
                    notice.subtitle = authorized ? tr("PDF e documentos dependem da indexação de conteúdo do KDE")
                                                 : tr("Ligue a indexação de conteúdo na Pesquisa de arquivos do KDE");
                    notice.score = 1;
                    notice.enabled = false;
                    notice.firm = false;
                    results.append(notice);
                }
                emit found(ticket, results, finished, partial);
            }, Qt::QueuedConnection);
        };
        if (index) {
            task.indexed();
            if (!task.hits.isEmpty())
                report(false);
            task.excerpts(report);
        }
        // Com o índice, a leitura direta só completa o que ele não alcança: o código-fonte e as pastas acrescentadas
        if (authorized && index) {
            task.scan(worker->rules->roots(), FileKind::Code, report);
            task.scan(worker->rules->outsideBaloo(), FileKind::Text, report);
        } else if (authorized) {
            task.scan(worker->rules->roots(), FileKind::Text, report);
        }
        if (!*cancelled)
            report(true);
    });
}

SearchResult ContentProvider::describe(const Hit &hit, int position) const
{
    SearchResult result = FileAccess::describe(hit.path, false, m_opener->hasTerminal());
    QString folder = PathRules::display(QFileInfo(hit.path).path());
    if (!hit.excerpt.text.isEmpty()) {
        if (folder.size() > FolderLength)
            folder = u'…' + folder.last(FolderLength - 1);
        result.subtitle = u'“' + hit.excerpt.text + u"” — "_s + folder;
    } else {
        result.subtitle = folder;
    }
    // Curta: divide a linha com o trecho
    result.hint = hit.excerpt.page > 0 ? tr("Enter abre · página %1").arg(hit.excerpt.page)
        : hit.excerpt.line > 0         ? tr("Enter abre · linha %1").arg(hit.excerpt.line)
                                       : tr("Enter abre · Ctrl+Enter pasta");
    result.target = QString::number(hit.excerpt.page) + u':' + QString::number(hit.excerpt.line) + u':' + hit.path;
    result.score = 100 - position;    // a ordem é a do índice
    return result;
}

void ContentProvider::open(const SearchResult &result, FileAccess::Action action)
{
    cancel();
    m_files->open(this, m_opener, result.target.section(u':', 2), result.title, action, result.target.section(u':', 0, 0).toInt(),
                  result.target.section(u':', 1, 1).toInt());
}

void ContentProvider::release()
{
    cancel();
    m_files->release();
}
