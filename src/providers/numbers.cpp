// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/numbers.h"

#include <charconv>

using namespace Qt::StringLiterals;

QByteArray Numbers::read(const QString &text)
{
    const qsizetype dot = text.lastIndexOf(u'.');
    const qsizetype comma = text.lastIndexOf(u',');
    QChar decimal;
    if (dot >= 0 && comma >= 0) {
        decimal = dot > comma ? u'.' : u',';
    } else if (comma >= 0) {
        if (text.indexOf(u',') == comma)
            decimal = u',';
    } else if (dot >= 0 && text.indexOf(u'.') == dot) {
        const bool thousands = dot >= 1 && dot <= 3 && text.at(0) != u'0' && text.size() - dot - 1 == 3;
        if (!thousands)
            decimal = u'.';
    }
    QByteArray number;
    int group = 0;
    bool grouped = false, fraction = false;
    for (const QChar c : text) {
        if (c.isDigit()) {
            number += c.toLatin1();
            ++group;
        } else if (c == decimal && !fraction) {
            if (grouped && group != 3)
                return {};
            fraction = true;
            number += number.isEmpty() ? "0." : ".";
        } else {
            if (fraction || group == 0 || group > 3 || (grouped && group != 3))
                return {};
            grouped = true;
            group = 0;
        }
    }
    if (grouped && !fraction && group != 3)
        return {};
    if (number.endsWith('.'))
        number.chop(1);
    qsizetype zeros = 0;
    while (zeros + 1 < number.size() && number.at(zeros) == '0' && number.at(zeros + 1) != '.')
        ++zeros;
    return number.sliced(zeros);
}

QString Numbers::localized(QByteArray number)
{
    QString exponent;
    if (const qsizetype e = number.indexOf('e'); e >= 0) {
        exponent = u"×10"_s;
        for (const char c : number.sliced(e + 1))
            exponent += c == '-' ? QChar(u'⁻') : QStringView(u"⁰¹²³⁴⁵⁶⁷⁸⁹").at(c - '0');
        number.truncate(e);
    }
    const bool negative = number.startsWith('-');
    if (negative)
        number.removeFirst();
    const qsizetype dot = number.indexOf('.');
    QString text = QString::fromLatin1(dot < 0 ? number : number.first(dot));
    for (qsizetype at = text.size() - 3; at > 0; at -= 3)
        text.insert(at, u'.');
    if (dot >= 0)
        text += u',' + QString::fromLatin1(number.sliced(dot + 1));
    return (negative ? u"−"_s : QString()) + text + exponent;
}

QByteArray Numbers::written(Number value, int limit)
{
    if (value == 0)
        return "0";
    char buffer[64];
    const auto end = std::to_chars(buffer, buffer + sizeof buffer, value, std::chars_format::scientific, limit - 1);
    QByteArray text(buffer, end.ptr - buffer);
    const bool negative = text.startsWith('-');
    if (negative)
        text.removeFirst();
    const qsizetype e = text.indexOf('e');
    const int exponent = text.sliced(e + 1).toInt();
    QByteArray digits = text.first(e).replace(".", "");
    while (digits.size() > 1 && digits.endsWith('0'))
        digits.chop(1);
    QByteArray out;
    if (exponent >= Digits || exponent < -7) {
        out = digits.first(1) + (digits.size() > 1 ? "." + digits.sliced(1) : QByteArray()) + 'e' + QByteArray::number(exponent);
    } else if (exponent < 0) {
        out = "0." + QByteArray(-exponent - 1, '0') + digits;
    } else if (digits.size() <= exponent + 1) {
        out = digits + QByteArray(exponent + 1 - digits.size(), '0');
    } else {
        out = digits.first(exponent + 1) + '.' + digits.sliced(exponent + 1);
    }
    return negative ? '-' + out : out;
}
