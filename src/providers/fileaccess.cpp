// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/fileaccess.h"

#include "providers/opener.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QPluginLoader>
#include <QThread>

using namespace Qt::StringLiterals;

namespace {
constexpr int VerifyAfter = 2000;     // ms entre duas conferências das pastas, com a barra aberta
}

FileAccess::FileAccess()
{
    pool.setMaxThreadCount(1);
    pool.setExpiryTimeout(5000);
    pool.setThreadPriority(QThread::LowPriority);
}

FileAccess::~FileAccess() { pool.waitForDone(); }

void FileAccess::setSource(std::shared_ptr<PathRules> rules, FileBackend *backend, LocalIndex::Limits limits)
{
    pool.waitForDone();
    worker->fixed = true;
    worker->rules = std::move(rules);
    worker->limits = limits;
    worker->backend = backend;
    worker->backendLoaded = true;
    worker->local.reset();
    worker->opened = true;
}

void FileAccess::Worker::loadBackend()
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
void FileAccess::Worker::prepare()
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

LocalIndex *FileAccess::Worker::index(const QByteArrayList &roots)
{
    if (!local || localRoots != roots) {
        local = std::make_unique<LocalIndex>(rules, roots, limits);
        localRoots = roots;
    }
    return local.get();
}

void FileAccess::release()
{
    pool.start([worker = worker] {
        worker->local.reset();
        worker->types.clear();
        if (worker->rules)
            worker->rules->forgetFolders();
    });
}

SearchResult FileAccess::describe(const QString &path, bool folder, bool terminal, QString *type)
{
    SearchResult result;
    result.key = "file:"_L1 + path;
    result.target = path;
    result.title = path.sliced(path.lastIndexOf(u'/') + 1);
    result.icon = u"folder"_s;
    if (folder) {
        if (type)
            *type = QCoreApplication::translate("FilesProvider", "Pasta");
    } else {
        // Só pela extensão: o conteúdo do arquivo não é lido. Pelo nome, e não pelo caminho, o Qt nem consulta o disco.
        const QMimeType mime = QMimeDatabase().mimeTypeForFile(result.title, QMimeDatabase::MatchExtension);
        result.icon = mime.iconName();
        if (type)
            *type = mime.isDefault() ? QCoreApplication::translate("FilesProvider", "Arquivo") : mime.comment();
    }
    result.copy = path;
    result.alternate = true;
    result.terminal = terminal;
    result.hint = Opener::placeHint(terminal);
    return result;
}

void FileAccess::open(SearchProvider *provider, Opener *opener, const QString &path, const QString &title, Action action,
                      int page, int line)
{
    pool.start([=, worker = worker] {
        const PathRules::Target target = worker->rules ? worker->rules->check(path) : PathRules::Target();
        QMetaObject::invokeMethod(provider, [=] {
            if (!target.valid)
                emit provider->failed(QCoreApplication::translate("FilesProvider", "Não foi possível abrir %1").arg(title),
                                      QCoreApplication::translate("FilesProvider", "Ele foi movido, apagado ou não pode ser lido."));
            else if (action == Action::Open)
                opener->openPathAt(path, page, line);
            else if (action == Action::Reveal)
                opener->revealPath(path);
            else
                opener->openTerminal(target.folder ? path : QFileInfo(path).path());
        }, Qt::QueuedConnection);
    });
}
