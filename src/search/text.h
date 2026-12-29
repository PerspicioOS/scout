// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QString>
#include <QStringList>

// Comparação de textos da busca: sem acentos, sem diferença entre maiúsculas e minúsculas.
namespace Text {

// "Configurações do Áudio" -> "configuracoes do audio"
QString folded(const QString &text);

// Palavras de uma pesquisa, já normalizadas
QStringList words(const QString &query);

// Relevância de UMA palavra normalizada num campo normalizado, de 0 (ausente) a 100 (campo idêntico)
int wordScore(QStringView word, QStringView field);

// Relevância de uma pesquisa inteira num campo. Todas as palavras precisam aparecer; 0 se faltar alguma.
int score(const QStringList &words, QStringView field);

// O mesmo para nomes de arquivo: "relatorio" vale como nome completo de "Relatório.pdf"
int fileNameScore(const QStringList &words, QStringView foldedName);

} // namespace Text
