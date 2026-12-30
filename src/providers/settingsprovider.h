// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "search/searchprovider.h"

class Opener;

// Configurações do sistema que existem no PConfig. O Scout só abre a seção; quem altera é o PConfig.
class SettingsProvider : public SearchProvider
{
    Q_OBJECT
public:
    explicit SettingsProvider(Opener *opener, QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("settings"); }
    int minimumLength() const override { return 2; }
    int limit() const override { return 4; }
    bool serves(const QString &filter) const override;
    bool browses() const override { return true; }
    void search(const SearchQuery &query, quint64 ticket) override;
    void activate(const SearchResult &result) override;
    void release() override { m_entries = {}; }

private:
    struct Entry {
        QString section;
        QString title;
        QString icon;
        // Normalizados, para a pesquisa
        QString name;
        QStringList nameWords;
        QStringList terms;
    };

    void load();
    static int score(const QStringList &words, const Entry &entry);

    Opener *m_opener;
    QList<Entry> m_entries;
};
