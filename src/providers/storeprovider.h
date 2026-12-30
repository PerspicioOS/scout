// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/storebackend.h"
#include "search/filters.h"
#include "search/searchprovider.h"

#include <QThreadPool>

#include <memory>

class Opener;

// "@loja blender": aplicativos do catálogo da PStore, lido do disco e só quando pedido. Enter abre a página na
// PStore; instalar é com ela.
class StoreProvider : public SearchProvider
{
    Q_OBJECT
public:
    explicit StoreProvider(Opener *opener, QObject *parent = nullptr);
    ~StoreProvider() override;

    QString id() const override { return QStringLiteral("store"); }
    int delay() const override { return 100; }
    int minimumLength() const override { return 2; }
    int limit() const override { return 0; }
    bool serves(const QString &filter) const override;
    void search(const SearchQuery &query, quint64 ticket) override;
    void cancel() override;
    void activate(const SearchResult &result) override;
    void release() override;

    static QString catalogFile();
    void setBackend(StoreBackend *backend);    // para os testes; nullptr = sem o plugin

private:
    struct Worker {
        StoreBackend *backend = nullptr;
        bool loaded = false;
        void load();
    };
    QList<SearchResult> describe(const QList<StoreMatch> &matches) const;
    SearchResult notice(StoreBackend::State state) const;

    Opener *m_opener;
    std::shared_ptr<Worker> m_worker;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QThreadPool m_pool;
    bool m_used = false;
};
