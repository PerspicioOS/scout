// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "search/filters.h"
#include "search/searchprovider.h"

class Opener;

// Contas na própria barra. Responde na hora, sem abrir a PCalc nem outro processo.
class CalculatorProvider : public SearchProvider
{
    Q_OBJECT
public:
    explicit CalculatorProvider(Opener *opener, QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("calculator"); }
    int minimumLength() const override { return 2; }
    int limit() const override { return 1; }
    bool serves(const QString &filter) const override { return filter.isEmpty() || filter == Filters::Calculator; }
    void search(const SearchQuery &query, quint64 ticket) override;
    void activate(const SearchResult &result) override;             // copia o resultado
    void activateAlternate(const SearchResult &result) override;    // abre a conta na PCalc

private:
    Opener *m_opener;
};
