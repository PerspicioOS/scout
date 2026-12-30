// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/unitsprovider.h"

#include "providers/opener.h"
#include "providers/unitconversion.h"

#include <QIcon>

using namespace Qt::StringLiterals;

namespace {
constexpr int Answer = 200;    // como a conta: é a resposta, e não um nome parecido
}

UnitsProvider::UnitsProvider(Opener *opener, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
{
}

void UnitsProvider::search(const SearchQuery &query, quint64 ticket)
{
    const UnitConversion conversion = UnitConversion::of(query.text);
    const bool alone = query.filter == Filters::Units;
    QList<SearchResult> results;
    const auto add = [&](const QString &title, const QString &subtitle) -> SearchResult & {
        SearchResult result;
        result.key = "unit:"_L1 + QString::number(results.size());
        result.title = title;
        result.subtitle = subtitle;
        result.icon = QIcon::hasThemeIcon(u"pcalc"_s) ? u"pcalc"_s : u"accessories-calculator"_s;
        result.score = Answer - int(results.size());
        results.append(result);
        return results.last();
    };
    const auto answer = [&](const UnitConversion::Answer &one) {
        SearchResult &result = add(one.result, tr("Conversor — %1 em %2").arg(conversion.source, one.unit));
        result.copy = one.plain;
        result.hint = tr("Enter copia o número");
    };
    switch (conversion.state) {
    case UnitConversion::State::Done:
        answer(conversion.answer);
        break;
    case UnitConversion::State::Failed:
        add(conversion.message, tr("Conversor")).enabled = false;
        break;
    // Daqui para baixo só com o filtro: na pesquisa comum, "10 m" pode ser o começo de um nome
    case UnitConversion::State::Measure:
        if (alone) {
            for (const UnitConversion::Answer &one : conversion.others)
                answer(one);
        }
        break;
    case UnitConversion::State::Mismatch:
        if (alone)
            add(conversion.message, tr("Conversor")).enabled = false;
        break;
    case UnitConversion::State::None:
        if (alone)
            add(tr("Escreva a medida e as unidades"), tr("Por exemplo: 10 km em m, 25 c em f, 1 gib em mib")).enabled = false;
    }
    emit found(ticket, results, true);
}

void UnitsProvider::activate(const SearchResult &result) { m_opener->copy(result.copy); }
