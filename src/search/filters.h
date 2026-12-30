// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QList>
#include <QString>

// Os filtros opcionais: "@apps firefox" pesquisa só nos aplicativos. Este é o único lugar que os conhece e
// que decide o que é um filtro; o que cada um pesquisa quem diz é o provedor (SearchProvider::serves).
//
// Só vale um "@" no começo, com a palavra inteira: "maria@exemplo.org" e "@fulano" são pesquisas comuns.
namespace Filters {

inline constexpr QLatin1StringView Apps{"apps"};
inline constexpr QLatin1StringView Files{"arquivos"};
inline constexpr QLatin1StringView Folders{"pastas"};
inline constexpr QLatin1StringView Places{"locais"};
inline constexpr QLatin1StringView Settings{"config"};
inline constexpr QLatin1StringView Store{"loja"};
inline constexpr QLatin1StringView Processes{"processos"};
inline constexpr QLatin1StringView Terminal{"terminal"};
inline constexpr QLatin1StringView Calculator{"calc"};
// A pessoa ainda está escolhendo: "@" ou o começo de um filtro
inline constexpr QLatin1StringView Choosing{"@"};

struct Filter {
    QString id;
    QString description;
    QString icon;      // do aplicativo do Perspicio OS que responde, ou do tema
    QString prompt;    // o que falta digitar; vazio = o filtro sozinho já mostra uma lista
    int minimum = 1;   // caracteres até a pesquisa começar
};

const QList<Filter> &all();
const Filter *find(const QString &id);

struct Parsed {
    QString filter;    // vazio = pesquisa comum
    QString text;      // o que sobra para pesquisar, sem espaços nas pontas
};
Parsed parse(const QString &typed);

} // namespace Filters
