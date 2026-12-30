// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/calculation.h"

#include <QCoreApplication>
#include <QList>
#include <QRegularExpression>

#include <charconv>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

// 64 bits de precisão nos computadores comuns: sobra para os 16 algarismos mostrados
using Number = long double;

constexpr int MaxLength = 256;
constexpr int MaxDepth = 64;
constexpr int Digits = 16;

QString tr(const char *text) { return QCoreApplication::translate("Calculation", text); }

struct Failure { Calculation::State state; QString message = {}; };

[[noreturn]] void invalid() { throw Failure{Calculation::State::None}; }
[[noreturn]] void incomplete() { throw Failure{Calculation::State::Incomplete}; }
[[noreturn]] void impossible(const char *why) { throw Failure{Calculation::State::Failed, tr(why)}; }

// ---------- Números ----------

// "1.234,5", "1234.5" ou "1.234.567" -> "1234.5"; vazio se não for um número. Com um sinal só, a vírgula é
// decimal, e o ponto também, a não ser que separe um grupo de três ("1.500" é mil e quinhentos).
QByteArray readNumber(const QString &text)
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

// "-1234.5" -> "−1.234,5"
QString localized(QByteArray number)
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

// 16 algarismos significativos, sem zeros à toa; potência de dez só nos muito grandes ou muito pequenos
QByteArray written(Number value)
{
    if (value == 0)
        return "0";
    char buffer[64];
    const auto end = std::to_chars(buffer, buffer + sizeof buffer, value, std::chars_format::scientific, Digits - 1);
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

// ---------- Operações ----------

Number checked(Number value)
{
    if (!std::isfinite(value))
        impossible(QT_TRANSLATE_NOOP("Calculation", "Resultado grande demais"));
    return value;
}

Number nonZero(Number value)
{
    if (value == 0 || std::fpclassify(value) == FP_SUBNORMAL)
        impossible(QT_TRANSLATE_NOOP("Calculation", "Resultado pequeno demais"));
    return checked(value);
}

// O que sobra só do arredondamento binário (0,3 − 0,1 − 0,2) é zero
Number add(Number a, Number b)
{
    const Number sum = a + b;
    return std::fabs(sum) < std::fmax(std::fabs(a), std::fabs(b)) * 5e-19L ? 0 : checked(sum);
}

Number multiply(Number a, Number b) { return a == 0 || b == 0 ? 0 : nonZero(a * b); }

Number divide(Number a, Number b)
{
    if (b == 0)
        impossible(QT_TRANSLATE_NOOP("Calculation", "Não dá para dividir por zero"));
    return a == 0 ? 0 : nonZero(a / b);
}

Number power(Number base, Number exponent)
{
    if (exponent == 0)
        return 1;
    if (base == 0)
        return exponent < 0 ? divide(1, 0) : 0;
    if (base < 0 && exponent != std::trunc(exponent))
        impossible(QT_TRANSLATE_NOOP("Calculation", "Potência sem resultado real"));
    return nonZero(std::pow(base, exponent));
}

Number squareRoot(Number value)
{
    if (value < 0)
        impossible(QT_TRANSLATE_NOOP("Calculation", "Raiz de número negativo"));
    return std::sqrt(value);
}

// ---------- Leitura ----------

struct Token {
    char16_t kind;     // 'n' número, 'r' raiz, '?' palavra pela metade, ou o próprio sinal: + - * / ^ % ( )
    QByteArray number = {};
};

QList<Token> tokenize(const QString &text)
{
    QList<Token> tokens;
    const auto operand = [&tokens] {
        return !tokens.isEmpty() && (tokens.constLast().kind == u'n' || tokens.constLast().kind == u')' || tokens.constLast().kind == u'%');
    };
    for (qsizetype i = 0; i < text.size();) {
        const QChar c = text.at(i);
        const auto digit = [&text](qsizetype at) { return at < text.size() && text.at(at) >= u'0' && text.at(at) <= u'9'; };
        if (c.isSpace()) {
            ++i;
        } else if (digit(i) || ((c == u'.' || c == u',') && digit(i + 1))) {
            const qsizetype start = i;
            while (digit(i) || (i < text.size() && (text.at(i) == u'.' || text.at(i) == u',')))
                ++i;
            const QByteArray number = readNumber(text.sliced(start, i - start));
            if (number.isEmpty() || operand())
                invalid();
            tokens.append(Token{u'n', number});
        } else if (c.isLetter()) {
            const qsizetype start = i;
            while (i < text.size() && text.at(i).isLetter())
                ++i;
            const QString word = text.sliced(start, i - start).toLower();
            const bool percent = !tokens.isEmpty() && tokens.constLast().kind == u'%';
            if (word == "de"_L1 && percent) {
                tokens.append(Token{u'*'});
            } else if (word == "sqrt"_L1 || word == "raiz"_L1) {
                if (operand())
                    tokens.append(Token{u'*'});
                tokens.append(Token{u'r'});
            } else if (i == text.size() && ((percent && word == "d"_L1) || "sqrt"_L1.startsWith(word) || "raiz"_L1.startsWith(word))) {
                tokens.append(Token{u'?'});
            } else {
                invalid();
            }
        } else {
            char16_t kind = c.unicode();
            switch (kind) {
            case u'−': case u'–': kind = u'-'; break;
            case u'×': case u'·': kind = u'*'; break;
            case u'÷': kind = u'/'; break;
            case u'√': kind = u'r'; break;
            case u'=':
                if (i + 1 != text.size())
                    invalid();
                return tokens;
            case u'+': case u'-': case u'*': case u'/': case u'^': case u'%': case u'(': case u')': break;
            default: invalid();
            }
            if ((kind == u'(' || kind == u'r') && operand())
                tokens.append(Token{u'*'});    // 2(3 + 4), 5√9
            tokens.append(Token{kind});
            ++i;
        }
    }
    return tokens;
}

class Parser
{
public:
    explicit Parser(const QList<Token> &tokens) : m_tokens(tokens) {}

    struct Value {
        Number number = 0;
        QString shown;
        QString portable;
        bool percent = false;     // um valor seguido de % e mais nada
        bool negative = false;    // o texto começa com menos
    };

    Value run()
    {
        const Value value = sum();
        if (kind() == u'?')
            incomplete();
        if (m_at != m_tokens.size())
            invalid();
        return value;
    }

private:
    char16_t kind() const { return m_at < m_tokens.size() ? m_tokens.at(m_at).kind : u'\0'; }

    // O segundo membro de uma operação leva parênteses se for negativo: 2 × (−3)
    static Value guarded(Value value)
    {
        if (value.negative) {
            value.shown = u'(' + value.shown + u')';
            value.portable = u'(' + value.portable + u')';
            value.negative = false;
        }
        return value;
    }
    static void join(Value &left, const Value &right, QStringView shown, char16_t portable)
    {
        left.shown += shown;
        left.shown += right.shown;
        left.portable += QChar(portable) + right.portable;
        left.percent = false;
    }

    Value sum()
    {
        Value left = product();
        while (kind() == u'+' || kind() == u'-') {
            const bool minus = m_tokens.at(m_at++).kind == u'-';
            const Value right = guarded(product());
            // 200 + 10%: a porcentagem é do que está à esquerda
            const Number amount = right.percent ? multiply(left.number, right.number) : right.number;
            left.number = add(left.number, minus ? -amount : amount);
            join(left, right, minus ? u" − " : u" + ", minus ? u'-' : u'+');
        }
        return left;
    }

    Value product()
    {
        Value left = sign();
        while (kind() == u'*' || kind() == u'/') {
            const bool over = m_tokens.at(m_at++).kind == u'/';
            const Value right = guarded(sign());
            left.number = over ? divide(left.number, right.number) : multiply(left.number, right.number);
            join(left, right, over ? u" ÷ " : u" × ", over ? u'/' : u'*');
        }
        return left;
    }

    Value sign()
    {
        if (++m_depth > MaxDepth)
            impossible(QT_TRANSLATE_NOOP("Calculation", "Conta longa demais"));
        Value value;
        if (kind() == u'-') {
            ++m_at;
            value = guarded(sign());
            value.number = -value.number;
            value.shown.prepend(u'−');
            value.portable.prepend(u'-');
            value.negative = true;
        } else {
            value = atom();
            if (kind() == u'^') {
                ++m_at;
                const Value exponent = guarded(sign());    // da direita para a esquerda
                value.number = power(value.number, exponent.number);
                join(value, exponent, u"^", u'^');
            }
        }
        --m_depth;
        return value;
    }

    Value atom()
    {
        Value value = primary();
        while (kind() == u'%') {
            ++m_at;
            value.number /= 100;
            value.shown += u'%';
            value.portable += u'%';
            value.percent = true;
        }
        return value;
    }

    Value primary()
    {
        Value value;
        const char16_t what = kind();
        if (what == u'\0' || what == u'?')
            incomplete();
        const Token &token = m_tokens.at(m_at++);
        if (what == u'n') {
            std::from_chars(token.number.constBegin(), token.number.constEnd(), value.number);
            value.shown = localized(token.number);
            value.portable = QString::fromLatin1(token.number);
            // Três casas depois do ponto seriam milhares em pt-BR: um zero a mais desfaz a dúvida
            if (const qsizetype dot = token.number.indexOf('.'); dot >= 0 && token.number.size() - dot - 1 == 3)
                value.portable += u'0';
        } else if (what == u'(') {
            const Value inner = sum();
            close();
            value = Value{inner.number, u'(' + inner.shown + u')', u'(' + inner.portable + u')'};
        } else if (what == u'r') {
            Value inner;
            if (kind() == u'(') {
                ++m_at;
                inner = sum();
                close();
            } else {
                if (++m_depth > MaxDepth)
                    impossible(QT_TRANSLATE_NOOP("Calculation", "Conta longa demais"));
                inner = primary();
                --m_depth;
            }
            value = Value{squareRoot(inner.number), u"√("_s + inner.shown + u')', u"sqrt("_s + inner.portable + u')'};
        } else {
            invalid();
        }
        return value;
    }

    // O parêntese que falta no fim é fechado sozinho: o resultado aparece enquanto se digita
    void close()
    {
        if (kind() == u')')
            ++m_at;
        else if (kind() == u'?')
            incomplete();
        else if (kind() != u'\0')
            invalid();
    }

    const QList<Token> &m_tokens;
    qsizetype m_at = 0;
    int m_depth = 0;
};

// Datas e CPF têm a forma de uma conta, mas quem os escreve procura um arquivo
bool looksLikeAName(const QString &text)
{
    static const QRegularExpression pattern(
        uR"(^(\d{4}-(0[1-9]|1[0-2])-\d{2}|\d{1,2}([/-])(0?[1-9]|1[0-2])\3\d{4}|\d{3}\.\d{3}\.\d{3}-\d{2})$)"_s);
    return pattern.match(text).hasMatch();
}

} // namespace

Calculation Calculation::of(const QString &text)
{
    Calculation calculation;
    // A maioria das pesquisas começa com letra e não tem algarismo nenhum: sai aqui
    if (text.size() > MaxLength || std::none_of(text.cbegin(), text.cend(), [](QChar c) {
            return (c >= u'0' && c <= u'9') || c == u'(' || c == u'√'; }) || looksLikeAName(text))
        return calculation;
    try {
        const QList<Token> tokens = tokenize(text);
        // Um número sozinho, mesmo negativo ou entre parênteses, não é uma conta
        bool operation = false;
        for (qsizetype i = 0; i < tokens.size(); ++i) {
            const char16_t kind = tokens.at(i).kind;
            const bool afterValue = i > 0 && (tokens.at(i - 1).kind == u'n' || tokens.at(i - 1).kind == u')' || tokens.at(i - 1).kind == u'%');
            operation = operation || kind == u'r' || kind == u'*' || kind == u'/' || kind == u'^'
                || ((kind == u'%' || kind == u'+' || kind == u'-') && afterValue);
        }
        if (!operation)
            return calculation;
        const Parser::Value value = Parser(tokens).run();
        const QByteArray number = written(value.number);
        calculation.state = State::Done;
        calculation.result = localized(number);
        calculation.plain = QString::fromLatin1(number).replace(u'.', u',');
        calculation.expression = value.shown;
        calculation.portable = value.portable;
    } catch (const Failure &failure) {
        calculation.state = failure.state;
        calculation.message = failure.message;
    }
    return calculation;
}
