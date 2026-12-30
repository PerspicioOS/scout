// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/storeprovider.h"

#include "providers/opener.h"

#include <QCoreApplication>
#include <QFile>
#include <QPluginLoader>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

StoreProvider::StoreProvider(Opener *opener, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
    , m_worker(std::make_shared<Worker>())
{
    m_pool.setMaxThreadCount(1);
    m_pool.setExpiryTimeout(1000);
}

StoreProvider::~StoreProvider()
{
    cancel();
    m_pool.waitForDone();
}

void StoreProvider::setBackend(StoreBackend *backend)
{
    m_worker->backend = backend;
    m_worker->loaded = true;
}

QString StoreProvider::catalogFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/Perspicio/PStore/catalog.db"_L1;
}

bool StoreProvider::serves(const QString &filter) const { return filter == Filters::Store && m_opener->hasStore(); }

void StoreProvider::Worker::load()
{
    if (loaded)
        return;
    loaded = true;
    // Na pasta de compilação, o plugin fica ao lado do programa
    const QStringList folders{QCoreApplication::applicationDirPath(), QStringLiteral(SCOUT_PLUGIN_DIR)};
    for (const QString &folder : folders) {
        const QString file = folder + "/scout-store.so"_L1;
        if (!QFile::exists(file))
            continue;
        QPluginLoader loader(file);
        backend = qobject_cast<StoreBackend *>(loader.instance());
        if (backend)
            break;
        qWarning("PStore: %s", qPrintable(loader.errorString()));
    }
}

void StoreProvider::cancel()
{
    if (m_cancelled)
        *m_cancelled = true;
}

void StoreProvider::search(const SearchQuery &query, quint64 ticket)
{
    cancel();
    m_used = true;
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    m_pool.start([this, worker = m_worker, cancelled = m_cancelled, text = query.text, ticket, file = catalogFile(),
                  limit = limitFor(query.filter)] {
        if (*cancelled)
            return;
        worker->load();
        QList<StoreMatch> matches;
        const StoreBackend::State state = worker->backend ? worker->backend->find(file, text, limit, *cancelled, &matches)
                                                          : StoreBackend::State::Unusable;
        if (state == StoreBackend::State::Cancelled)
            return;
        // O destruidor espera esta linha terminar, então "this" continua válido aqui
        QMetaObject::invokeMethod(this, [this, cancelled, ticket, state, matches] {
            if (!*cancelled)
                emit found(ticket, state == StoreBackend::State::Ready ? describe(matches) : QList<SearchResult>{notice(state)}, true);
        }, Qt::QueuedConnection);
    });
}

QList<SearchResult> StoreProvider::describe(const QList<StoreMatch> &matches) const
{
    const bool page = m_opener->showsStoreApp();
    QList<SearchResult> results;
    for (const StoreMatch &match : matches) {
        QStringList formats;
        for (const QString &format : match.formats)
            formats.append(format == "deb"_L1 ? u"DEB"_s : format == "flatpak"_L1 ? u"Flatpak"_s : format == "appimage"_L1 ? u"AppImage"_s : format);
        SearchResult result;
        result.key = "store:"_L1 + match.key;
        result.title = match.name;
        result.subtitle = (match.installed ? tr("Já instalado") : tr("Na PStore")) + " ("_L1 + formats.join(", "_L1) + u')'
            + (match.summary.isEmpty() ? QString() : u" — "_s + match.summary);
        result.icon = match.icon.isEmpty() ? u"application-x-executable"_s : match.icon;
        result.target = match.key;
        result.score = 100 - int(results.size());    // a ordem é a da PStore
        result.hint = page ? tr("Enter mostra na PStore") : tr("Enter abre a PStore");
        results.append(result);
    }
    return results;
}

SearchResult StoreProvider::notice(StoreBackend::State state) const
{
    SearchResult result;
    result.key = u"store:"_s;
    result.icon = u"pstore"_s;
    result.score = 1;
    result.firm = false;
    result.title = tr("Abrir a PStore");
    result.subtitle = state == StoreBackend::State::Missing ? tr("O catálogo ainda não existe: ela o cria ao abrir")
        : state == StoreBackend::State::Busy                ? tr("O catálogo está sendo atualizado")
                                                            : tr("O catálogo não pôde ser lido pelo Scout");
    return result;
}

void StoreProvider::activate(const SearchResult &result) { m_opener->openStore(result.target); }

void StoreProvider::release()
{
    cancel();
    if (!m_used)
        return;
    m_used = false;
    m_pool.start([worker = m_worker] {
        if (worker->backend)
            worker->backend->close();
    });
}
