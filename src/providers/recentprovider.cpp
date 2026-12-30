// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/recentprovider.h"

#include "providers/opener.h"
#include "search/text.h"

#include <QFileInfo>

using namespace Qt::StringLiterals;

RecentProvider::RecentProvider(Opener *opener, std::shared_ptr<FileAccess> files, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
    , m_files(std::move(files))
{
}

RecentProvider::~RecentProvider()
{
    cancel();
    m_files->pool.waitForDone();
}

void RecentProvider::cancel()
{
    if (m_cancelled)
        *m_cancelled = true;
}

void RecentProvider::search(const SearchQuery &query, quint64 ticket)
{
    cancel();
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    const bool terminal = m_opener->hasTerminal();
    m_files->pool.start([this, worker = m_files->worker, known = m_known, cancelled = m_cancelled, words = query.words, ticket, terminal,
                         limit = limitFor(query.filter)] {
        if (*cancelled)
            return;
        worker->prepare();
        QList<SearchResult> results;
        if (!RecentFiles::enabled()) {
            *known = {};
            SearchResult notice;
            notice.key = u"recent:"_s;
            notice.icon = u"dialog-information"_s;
            notice.title = tr("O histórico de arquivos recentes está desligado");
            notice.subtitle = tr("Para usar @recentes, ligue-o em Arquivos recentes, nas configurações do KDE");
            notice.score = 1;
            notice.enabled = false;
            notice.firm = false;
            results.append(notice);
        } else {
            const QString file = RecentFiles::file();
            const QFileInfo info(file);
            if (known->file != file || known->size != info.size() || known->modified != info.lastModified())
                *known = {file, info.lastModified(), info.size(), RecentFiles::read(file)};
            const QDateTime now = QDateTime::currentDateTimeUtc();
            for (const RecentFiles::Entry &entry : std::as_const(known->entries)) {
                if (*cancelled)
                    return;
                if (results.size() == limit)
                    break;
                const QString name = entry.path.sliced(entry.path.lastIndexOf(u'/') + 1);
                if (!words.isEmpty() && Text::fileNameScore(words, Text::folded(name)) == 0)
                    continue;
                // Apagados, de discos de rede, excluídos ou sem permissão ficam de fora
                const PathRules::Target target = worker->rules->check(entry.path);
                if (!target.valid || target.folder)
                    continue;
                SearchResult result = FileAccess::describe(entry.path, false, terminal);
                result.subtitle = RecentFiles::ago(entry.used, now) + u" — "_s + PathRules::display(QFileInfo(entry.path).path());
                result.score = 100 - int(results.size());    // do mais recente para o mais antigo
                results.append(result);
            }
        }
        // O destruidor espera esta linha terminar, então "this" continua válido aqui
        QMetaObject::invokeMethod(this, [this, cancelled, ticket, results] {
            if (!*cancelled)
                emit found(ticket, results, true);
        }, Qt::QueuedConnection);
    });
}

void RecentProvider::open(const SearchResult &result, FileAccess::Action action)
{
    cancel();
    m_files->open(this, m_opener, result.target, result.title, action);
}

void RecentProvider::release()
{
    cancel();
    m_files->pool.start([known = m_known] { *known = {}; });
    m_files->release();
}
