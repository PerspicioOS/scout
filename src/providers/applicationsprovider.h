// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "search/filters.h"
#include "search/searchprovider.h"

class Opener;

// Aplicativos instalados. DEB, Flatpak e AppImage chegam pelo mesmo caminho: uma entrada .desktop, lida
// e vigiada pelo KService. A lista fica na memória e a pesquisa responde na hora.
class ApplicationsProvider : public SearchProvider
{
    Q_OBJECT
public:
    explicit ApplicationsProvider(Opener *opener, QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("applications"); }
    bool serves(const QString &filter) const override { return filter.isEmpty() || filter == Filters::Apps; }
    bool browses() const override { return true; }
    void search(const SearchQuery &query, quint64 ticket) override;
    void activate(const SearchResult &result) override;
    void prepare() override { load(); }

private:
    struct App {
        QString id;
        QString name;
        QString subtitle;
        QString icon;
        // Normalizados, para a pesquisa
        QString foldedName;
        QString generic;
        QString command;
        QStringList keywords;
    };

    void load();
    static int score(const QStringList &words, const App &app);

    Opener *m_opener;
    QList<App> m_apps;
    bool m_loaded = false;
};
