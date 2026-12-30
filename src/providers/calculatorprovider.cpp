// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/calculatorprovider.h"

#include "providers/calculation.h"
#include "providers/opener.h"

#include <QIcon>

using namespace Qt::StringLiterals;

namespace {
constexpr int Answer = 200;    // acima de qualquer nome: a conta é a resposta
constexpr int Remark = 1;      // "2024-" pode ser o começo de um arquivo: fica depois de tudo
}

CalculatorProvider::CalculatorProvider(Opener *opener, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
{
    connect(opener, &Opener::failed, this, &SearchProvider::failed);
}

void CalculatorProvider::search(const SearchQuery &query, quint64 ticket)
{
    const Calculation calculation = Calculation::of(query.text);
    if (calculation.state == Calculation::State::None) {
        emit found(ticket, {}, true);
        return;
    }
    SearchResult result;
    result.key = u"calc:"_s;
    result.icon = QIcon::hasThemeIcon(u"pcalc"_s) ? u"pcalc"_s : u"accessories-calculator"_s;
    switch (calculation.state) {
    case Calculation::State::Done:
        result.title = calculation.result;
        result.subtitle = tr("Calculadora — %1").arg(calculation.expression);
        result.score = Answer;
        result.copy = calculation.plain;
        result.target = calculation.portable;
        result.alternate = m_opener->opensExpression();
        result.hint = result.alternate ? tr("Enter copia · Ctrl+Enter abre na PCalc") : tr("Enter copia o resultado");
        break;
    case Calculation::State::Failed:
        result.title = calculation.message;
        result.subtitle = tr("Calculadora");
        result.score = Answer;
        result.enabled = false;
        break;
    default:
        result.title = tr("Conta incompleta");
        result.subtitle = tr("Calculadora");
        result.score = Remark;
        result.enabled = false;
        result.firm = false;
    }
    emit found(ticket, {result}, true);
}

void CalculatorProvider::activate(const SearchResult &result) { m_opener->copy(result.copy); }

void CalculatorProvider::activateAlternate(const SearchResult &result) { m_opener->openExpression(result.target); }
