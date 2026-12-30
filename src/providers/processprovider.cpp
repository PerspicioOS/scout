// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/processprovider.h"

#include "providers/opener.h"

#include <KService>

#include <QElapsedTimer>
#include <QIcon>
#include <QLocale>
#include <QThread>

using namespace Qt::StringLiterals;

ProcessProvider::ProcessProvider(Opener *opener, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
{
    m_pool.setMaxThreadCount(1);
    m_pool.setExpiryTimeout(1000);
    m_pool.setThreadPriority(QThread::LowPriority);
}

ProcessProvider::~ProcessProvider()
{
    cancel();
    m_pool.waitForDone();
}

void ProcessProvider::setTable(const ProcessTable &table, int interval)
{
    m_table = table;
    m_interval = interval;
}

bool ProcessProvider::serves(const QString &filter) const
{
    return filter == Filters::Processes && m_opener->hasMonitor();
}

void ProcessProvider::cancel()
{
    if (m_cancelled)
        *m_cancelled = true;
}

void ProcessProvider::search(const SearchQuery &query, quint64 ticket)
{
    cancel();
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    m_pool.start([this, table = m_table, interval = m_interval, cancelled = m_cancelled, words = query.words, ticket,
                  limit = limitFor(query.filter)] {
        // O destruidor espera esta linha terminar, então "this" continua válido aqui
        const auto report = [&](const QList<ProcessTable::Process> &processes, bool finished, bool partial) {
            QMetaObject::invokeMethod(this, [this, cancelled, ticket, processes, finished, partial] {
                if (!*cancelled)
                    emit found(ticket, describe(processes), finished, partial);
            }, Qt::QueuedConnection);
        };
        bool partial = false;
        QElapsedTimer clock;
        clock.start();
        QList<ProcessTable::Process> processes = table.find(words, limit, *cancelled, &partial);
        if (*cancelled)
            return;
        table.refine(&processes, ProcessTable::preferredMetric(), *cancelled);
        report(processes, processes.isEmpty(), partial);
        if (processes.isEmpty())
            return;
        clock.restart();
        while (!*cancelled && !clock.hasExpired(interval))
            QThread::msleep(10);
        if (*cancelled)
            return;
        table.measure(&processes, clock.elapsed());
        report(processes, true, partial);
    });
}

ProcessProvider::App ProcessProvider::application(const QString &id)
{
    if (id.isEmpty())
        return {};
    auto known = m_apps.constFind(id);
    if (known == m_apps.constEnd()) {
        KService::Ptr service = KService::serviceByDesktopName(id);
        if (!service)
            service = KService::serviceByStorageId(id);
        known = m_apps.insert(id, service ? App{service->name(), service->icon()} : App{});
    }
    return *known;
}

QList<SearchResult> ProcessProvider::describe(const QList<ProcessTable::Process> &processes)
{
    const QLocale locale;
    const bool selects = m_opener->showsProcess();
    QList<SearchResult> results;
    for (const ProcessTable::Process &process : processes) {
        const App own = application(process.name);    // "fine" é o próprio aplicativo
        const App owner = application(process.app);
        SearchResult result;
        result.key = "process:"_L1 + QString::number(process.pid) + u'/' + QString::number(process.start);
        result.title = process.name;
        QStringList parts{tr("PID %1").arg(process.pid)};
        // Sempre com o nome da medida: o mesmo programa tem números bem diferentes em cada uma
        const QString metric = process.metric == ProcessTable::Metric::Pss ? u"PSS"_s : process.metric == ProcessTable::Metric::Uss ? u"USS"_s : u"RSS"_s;
        parts.append(process.memory < 0 ? tr("memória indisponível")
                                        : metric + u' ' + locale.formattedDataSize(process.memory, 1, QLocale::DataSizeIecFormat));
        if (process.cpu >= 0)
            parts.append(tr("CPU %1%").arg(locale.toString(process.cpu, 'f', 1)));
        if (!owner.name.isEmpty() && owner.name.compare(process.name, Qt::CaseInsensitive) != 0)
            parts.append(owner.name);
        result.subtitle = parts.join(u" · "_s);
        result.icon = !own.icon.isEmpty() ? own.icon
            : !owner.icon.isEmpty() ? owner.icon
            : QIcon::hasThemeIcon(process.name) ? process.name : u"application-x-executable"_s;
        result.target = QString::number(process.pid) + u'/' + QString::number(process.start);
        result.score = process.score;
        result.hint = selects ? tr("Enter mostra no Pulse") : tr("Enter abre o Pulse");
        results.append(result);
    }
    return results;
}

void ProcessProvider::activate(const SearchResult &result)
{
    cancel();
    const int pid = result.target.section(u'/', 0, 0).toInt();
    if (m_table.alive(pid, result.target.section(u'/', 1).toULongLong()))
        m_opener->openProcess(pid);
    else
        emit failed(tr("%1 não está mais em execução").arg(result.title), tr("O processo terminou antes de ser aberto no Pulse."));
}
