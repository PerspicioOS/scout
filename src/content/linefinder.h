// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/excerptreader.h"

#include <QByteArray>
#include <QStringDecoder>

// Recebe um texto aos pedaços e fica com a melhor linha: a que tem mais palavras diferentes, ou a primeira delas. Guarda só
// a linha em andamento, cortada quando é longa demais (um CSV ou JSON pode ter uma linha só).
class LineFinder
{
public:
    explicit LineFinder(const QStringList &words);

    // Falso quando não há mais o que melhorar: todas as palavras apareceram na mesma linha
    bool feed(const char *data, qsizetype size);
    void finish();

    int page = 1;                 // quem lê um PDF avança
    bool found() const { return m_best > 0; }
    Excerpt result(bool paged) const;

private:
    static constexpr int MaxLine = 4096;
    void line(bool last);

    QStringList m_words;
    QStringDecoder m_decoder{QStringDecoder::Utf8};
    QString m_line;
    quint64 m_seen = 0;
    int m_number = 1;
    int m_best = 0;
    int m_bestLine = 0;
    int m_bestPage = 0;
    QString m_text;
};
