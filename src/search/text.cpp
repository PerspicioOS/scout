// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "search/text.h"

#include <algorithm>

namespace {
constexpr int Exact = 100;
constexpr int Prefix = 90;
constexpr int WordStart = 75;
constexpr int Inside = 45;
}

QString Text::folded(const QString &text)
{
    // A decomposição não muda ASCII, e a maioria dos nomes de programas e arquivos é ASCII
    if (std::all_of(text.cbegin(), text.cend(), [](QChar c) { return c.unicode() < 128; }))
        return text.toLower();
    QString plain = text.normalized(QString::NormalizationForm_KD).toLower();
    plain.removeIf([](QChar c) { return c.category() == QChar::Mark_NonSpacing; });
    return plain;
}

QStringList Text::words(const QString &query)
{
    return folded(query).simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

int Text::wordScore(QStringView word, QStringView field)
{
    if (word.isEmpty())
        return 0;
    const qsizetype first = field.indexOf(word);
    if (first < 0)
        return 0;
    if (first == 0)
        return field.size() == word.size() ? Exact : Prefix;
    for (qsizetype at = first; at > 0; at = field.indexOf(word, at + 1)) {
        if (!field.at(at - 1).isLetterOrNumber())
            return WordStart;
    }
    return Inside;
}

int Text::score(const QStringList &words, QStringView field)
{
    if (words.isEmpty())
        return 0;
    int total = 0;
    for (const QString &word : words) {
        const int points = wordScore(word, field);
        if (points == 0)
            return 0;
        total += points;
    }
    int average = total / int(words.size());
    // As palavras juntas e na ordem valem mais do que espalhadas: "open office" em "Open Office Writer"
    if (words.size() > 1)
        average = qMax(average, wordScore(words.join(QLatin1Char(' ')), field));
    return average;
}

int Text::fileNameScore(const QStringList &words, QStringView foldedName)
{
    const int points = score(words, foldedName);
    const qsizetype dot = foldedName.lastIndexOf(QLatin1Char('.'));
    if (points == 0 || dot <= 0)
        return points;
    return qMax(points, score(words, foldedName.left(dot)) - 1);
}
