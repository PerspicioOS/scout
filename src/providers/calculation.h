// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QString>

// Uma conta escrita na barra, com as mesmas regras da PCalc: 200 + 10% = 220, -3^2 = -9, 2^3^2 = 512.
// O texto é lido por um analisador próprio, com limites de tamanho e de profundidade: nada é executado.
struct Calculation {
    enum class State {
        None,          // não é uma conta: um nome, um número sozinho, uma data
        Incomplete,    // "2 +", "15% de"
        Failed,        // divisão por zero, raiz de negativo...: o motivo está em "message"
        Done
    };
    State state = State::None;
    QString result;        // para mostrar: "1.234,5"
    QString plain;         // para copiar: "1234,5"
    QString expression;    // a conta como foi entendida: "1.200 + 34,5"
    QString portable;      // a mesma, sem depender do idioma: "1200+34.5"
    QString message;

    static Calculation of(const QString &text);
};
