// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/processtable.h"
#include "search/filters.h"
#include "search/searchprovider.h"

#include <QHash>
#include <QThreadPool>

#include <memory>

class Opener;

// "@processos firefox": o que está em execução. Só mostra; quem encerra é o Pulse, que Enter abre.
// Cada pesquisa lê /proc uma vez e, meio segundo depois, relê só os da lista, para medir a CPU. Nada é
// consultado fora disso.
class ProcessProvider : public SearchProvider
{
    Q_OBJECT
public:
    explicit ProcessProvider(Opener *opener, QObject *parent = nullptr);
    ~ProcessProvider() override;

    QString id() const override { return QStringLiteral("processes"); }
    int delay() const override { return 80; }
    int limit() const override { return 0; }
    bool serves(const QString &filter) const override;
    bool browses() const override { return true; }
    void search(const SearchQuery &query, quint64 ticket) override;
    void cancel() override;
    void activate(const SearchResult &result) override;
    void release() override { m_apps = {}; }

    void setTable(const ProcessTable &table, int interval);    // para os testes

private:
    struct App { QString name, icon; };
    App application(const QString &id);
    QList<SearchResult> describe(const QList<ProcessTable::Process> &processes);

    Opener *m_opener;
    ProcessTable m_table;
    int m_interval = 500;    // ms entre as duas leituras
    QHash<QString, App> m_apps;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QThreadPool m_pool;
};
