// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "content/linefinder.h"

#include "search/text.h"

#include <QList>
#include <QtAlgorithms>

using namespace Qt::StringLiterals;

namespace {

constexpr int Before = 24;    // letras do trecho antes da palavra encontrada
constexpr int Length = 72;    // e no total

// No começo de uma palavra do texto, como no índice do Baloo: "plan" acha "planejamento", mas não "aeroplano"
qsizetype wordAt(const QString &text, const QString &word)
{
    for (qsizetype at = text.indexOf(word); at >= 0; at = text.indexOf(word, at + 1)) {
        if (at == 0 || !text.at(at - 1).isLetterOrNumber() || !word.at(0).isLetterOrNumber())
            return at;
    }
    return -1;
}

// O pedaço da linha original em volta da primeira palavra. A versão sem acentos pode ter outro tamanho: a posição é
// contada letra por letra.
QString around(const QString &line, const QStringList &words)
{
    QString folded;
    QList<qsizetype> origin;
    for (qsizetype i = 0; i < line.size(); ++i) {
        const QString plain = Text::folded(line.sliced(i, 1));
        folded += plain;
        origin.insert(origin.size(), plain.size(), i);
    }
    qsizetype first = -1;
    for (const QString &word : words) {
        const qsizetype at = wordAt(folded, word);
        if (at >= 0 && (first < 0 || at < first))
            first = at;
    }
    if (first < 0)
        return {};
    qsizetype start = qMax<qsizetype>(0, origin.at(first) - Before);
    qsizetype end = qMin(line.size(), start + Length);
    start = qMax<qsizetype>(0, qMin(start, end - Length));
    // Sem palavras cortadas nas pontas, se houver um espaço por perto
    if (start > 0) {
        const qsizetype space = line.indexOf(u' ', start);
        if (space >= 0 && space < origin.at(first))
            start = space + 1;
        else if (line.at(start).isLowSurrogate())
            ++start;
    }
    if (end < line.size()) {
        const qsizetype space = line.lastIndexOf(u' ', end);
        if (space > origin.at(first) + 12)
            end = space;
        else if (line.at(end - 1).isHighSurrogate())
            --end;
    }
    return (start > 0 ? u"…"_s : QString()) + line.sliced(start, end - start).trimmed() + (end < line.size() ? u"…"_s : QString());
}

} // namespace

LineFinder::LineFinder(const QStringList &words)
    : m_words(words.first(qMin<qsizetype>(words.size(), 64)))
{
}

bool LineFinder::feed(const char *data, qsizetype size)
{
    const QString text = m_decoder.decode(QByteArrayView(data, size));
    for (const QChar c : text) {
        if (c == u'\n') {
            line(true);
        } else if (c == u'\r') {
            continue;
        } else {
            // Caracteres de controle e de direção mudariam a aparência da lista
            const bool plain = c.isPrint() && c.category() != QChar::Other_Format && c != QChar::ReplacementCharacter;
            if (plain && !c.isSpace())
                m_line += c;
            else if (!m_line.isEmpty() && m_line.back() != u' ')
                m_line += u' ';
            if (m_line.size() >= MaxLine)
                line(false);
        }
    }
    return m_words.isEmpty() || m_best < m_words.size();
}

void LineFinder::finish() { line(true); }

void LineFinder::line(bool last)
{
    if (!m_line.isEmpty()) {
        const QString folded = Text::folded(m_line);
        quint64 here = 0;
        for (qsizetype i = 0; i < m_words.size(); ++i) {
            if (wordAt(folded, m_words.at(i)) >= 0)
                here |= quint64(1) << i;
        }
        m_seen |= here;
        const int points = int(qPopulationCount(here));
        if (points > m_best) {
            m_best = points;
            m_bestLine = m_number;
            m_bestPage = page;
            m_text = around(m_line, m_words);
        }
    }
    if (last) {
        m_line.clear();
        ++m_number;
    } else {
        // A palavra pode estar no corte: o fim desta parte entra na seguinte
        m_line = m_line.last(256);
    }
}

Excerpt LineFinder::result(bool paged) const
{
    Excerpt excerpt;
    excerpt.read = true;
    excerpt.complete = !m_words.isEmpty() && int(qPopulationCount(m_seen)) == m_words.size();
    excerpt.text = m_text;
    if (m_best > 0)
        (paged ? excerpt.page : excerpt.line) = paged ? m_bestPage : m_bestLine;
    return excerpt;
}
