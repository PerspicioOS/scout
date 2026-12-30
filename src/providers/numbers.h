// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QByteArray>
#include <QString>

// Números como se escrevem e se leem em pt-BR. Usado pelas contas e pelas conversões.
namespace Numbers {

// 64 bits de precisão nos computadores comuns: sobra para os 16 algarismos mostrados
using Number = long double;
inline constexpr int Digits = 16;

// "1.234,5", "1234.5" ou "1.234.567" -> "1234.5"; vazio se não for um número. Com um sinal só, a vírgula é
// decimal, e o ponto também, a não ser que separe um grupo de três ("1.500" é mil e quinhentos).
QByteArray read(const QString &text);
// "-1234.5" -> "−1.234,5"
QString localized(QByteArray number);
// Até "digits" algarismos significativos, sem zeros à toa; potência de dez só nos muito grandes ou muito pequenos
QByteArray written(Number value, int digits = Digits);

} // namespace Numbers
