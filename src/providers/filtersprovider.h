// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "search/filters.h"
#include "search/searchprovider.h"

class Opener;

// A ajuda dos filtros: "@" mostra os disponíveis, "@loja" sozinho diz o que falta digitar, e um filtro de um
// aplicativo que não está instalado diz por que não responde.
class FiltersProvider : public SearchProvider
{
    Q_OBJECT
public:
    explicit FiltersProvider(Opener *opener, QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("filters"); }
    bool serves(const QString &filter) const override { return !filter.isEmpty(); }
    bool browses() const override { return true; }
    void search(const SearchQuery &query, quint64 ticket) override;
    void activate(const SearchResult &) override {}    // quem completa a pesquisa é o Scout

private:
    // O aplicativo que falta para este filtro responder; vazio = nenhum
    QString missing(const QString &filter) const;

    Opener *m_opener;
};
