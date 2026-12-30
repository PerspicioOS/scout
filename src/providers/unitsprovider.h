// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "search/filters.h"
#include "search/searchprovider.h"

class Opener;

// Conversão de unidades na própria barra. Na pesquisa comum só responde a uma conversão completa; em "@converter", uma
// medida sozinha mostra as unidades mais usadas.
class UnitsProvider : public SearchProvider
{
    Q_OBJECT
public:
    explicit UnitsProvider(Opener *opener, QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("units"); }
    int limit() const override { return 1; }
    bool serves(const QString &filter) const override { return filter.isEmpty() || filter == Filters::Units; }
    void search(const SearchQuery &query, quint64 ticket) override;
    void activate(const SearchResult &result) override;    // copia o número

private:
    Opener *m_opener;
};
