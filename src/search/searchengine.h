// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "search/searchprovider.h"

#include <QTimer>

#include <memory>
#include <vector>

// Distribui a pesquisa entre os provedores, descarta respostas atrasadas e junta tudo por relevância.
class SearchEngine : public QObject
{
    Q_OBJECT
public:
    static constexpr int MaxResults = 24;

    explicit SearchEngine(QObject *parent = nullptr);
    ~SearchEngine() override;

    void addProvider(std::unique_ptr<SearchProvider> provider);
    SearchProvider *provider(const QString &id) const;

    void setQuery(const QString &text);
    QString query() const { return m_typed; }                // como foi digitada, com o filtro
    QString filter() const { return m_query.filter; }
    const QList<SearchResult> &results() const { return m_results; }
    bool searching() const { return m_searching; }
    // Algum provedor não conseguiu ver tudo nesta pesquisa
    bool partial() const { return m_partial; }

    bool activate(const SearchResult &result);
    bool activateAlternate(const SearchResult &result);
    bool activateTerminal(const SearchResult &result);
    void prepare();
    void release();

signals:
    void resultsChanged();
    void searchingChanged();
    void partialChanged();
    void failed(const QString &title, const QString &reason);

private:
    struct Source {
        std::unique_ptr<SearchProvider> provider;
        std::unique_ptr<QTimer> timer;
        QList<SearchResult> results;
        bool busy = false;
        bool partial = false;
    };

    void accept(Source &source, quint64 ticket, const QList<SearchResult> &results, bool finished,
                bool partial);
    void publish();

    std::vector<std::unique_ptr<Source>> m_sources;
    QString m_typed;
    SearchQuery m_query;
    QList<SearchResult> m_results;
    QString m_top;    // primeiro resultado imediato desta pesquisa
    quint64 m_ticket = 0;
    bool m_searching = false;
    bool m_partial = false;
    bool m_starting = false;
};
