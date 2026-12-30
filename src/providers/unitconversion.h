// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QList>
#include <QString>

// "10 km em m", "25 c em f", "1 gib em mib": uma medida escrita na barra. Fatores exatos numa tabela, sem rede e sem
// moedas. Só o que é inteiro reconhecido vira resposta; todo o resto continua sendo uma pesquisa comum.
struct UnitConversion {
    enum class State {
        None,        // não é uma medida
        Measure,     // "10 km", sem o destino: em "others", as unidades mais usadas do mesmo tipo
        Mismatch,    // unidades de tipos diferentes
        Failed,      // abaixo do zero absoluto
        Done
    };
    struct Answer {
        QString result;    // para mostrar: "6,213711922 mi"
        QString plain;     // para copiar: "6,213711922"
        QString unit;      // "milhas"
    };
    State state = State::None;
    Answer answer;
    QList<Answer> others;
    QString source;        // a medida como foi entendida: "10 quilômetros"
    QString message;

    static UnitConversion of(const QString &text);
};
