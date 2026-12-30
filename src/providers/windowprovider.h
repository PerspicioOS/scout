// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "search/filters.h"
#include "search/searchprovider.h"
#include "windows/windowsource.h"

#include <QHash>
#include <QTimer>

#include <memory>

// Janelas abertas, só com "@janelas". A fonte é ligada na primeira tecla e desligada quando a pesquisa muda ou a barra
// fecha.
class WindowProvider : public SearchProvider
{
    Q_OBJECT
public:
    explicit WindowProvider(std::unique_ptr<WindowSource> source, QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("windows"); }
    bool browses() const override { return true; }
    bool serves(const QString &filter) const override { return filter == Filters::Windows; }
    void search(const SearchQuery &query, quint64 ticket) override;
    void cancel() override;
    void activate(const SearchResult &result) override;
    void release() override;

private:
    struct App { QString name, icon; };
    App application(const QString &id);
    void answer();

    std::unique_ptr<WindowSource> m_source;
    QTimer m_idle;
    QHash<QString, App> m_apps;
    SearchQuery m_query;
    quint64 m_ticket = 0;
    bool m_waiting = false;
};
