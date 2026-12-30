// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/calculation.h"
#include "providers/calculatorprovider.h"
#include "providers/opener.h"
#include "search/text.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;
using State = Calculation::State;

class FakeOpener : public Opener
{
public:
    void copy(const QString &text) override { copied = text; }
    bool opensExpression() const override { return pcalc; }
    void openExpression(const QString &expression) override { expressions.append(expression); }
    bool pcalc = false;
    QString copied;
    QStringList expressions;
};

class TestCalculator : public QObject
{
    Q_OBJECT

    static SearchResult search(CalculatorProvider &provider, const QString &text)
    {
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({text, Text::words(text)}, 1);
        return found.value(0).value(1).value<QList<SearchResult>>().value(0);
    }

private slots:
    void results_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("result");
        const auto row = [](const char *text, const char *result) { QTest::newRow(text) << QString::fromUtf8(text) << QString::fromUtf8(result); };
        // Os exemplos da especificação
        row("2+2", "4");
        row("1250*3", "3.750");
        row("100/4", "25");
        row("15% de 200", "30");
        row("(10+5)*3", "45");
        row("2^8", "256");
        row("sqrt(144)", "12");
        row("12,5+3,5", "16");
        // Precedência, potência e sinal
        row("2+3*4", "14");
        row("2^3^2", "512");
        row("-3^2", "−9");
        row("(-3)^2", "9");
        row("2^-2", "0,25");
        row("10-20", "−10");
        row("-5+3", "−2");
        row("2--3", "5");
        row("2*-3", "−6");
        row("(-8)^3", "−512");
        // Porcentagens, como na PCalc
        row("200+10%", "220");
        row("200-10%", "180");
        row("50*10%", "5");
        row("12,5% DE 80", "10");
        row("10 + 15% de 200", "40");
        row("50%", "0,5");
        // Decimais e milhares
        row("12.5+3.5", "16");
        row("1.500+1", "1.501");
        row("0.500+1", "1,5");
        row("1.234,5*2", "2.469");
        row("1,234.5*2", "2.469");
        row("1.234.567+1", "1.234.568");
        row(",5+,5", "1");
        row("0,1+0,2", "0,3");
        row("0,3-0,1-0,2", "0");
        row("1/3", "0,3333333333333333");
        row("1/3*3", "1");
        row("2/3", "0,6666666666666667");
        row("99999999*99999999", "9.999.999.800.000.001");
        row("10^20", "1×10²⁰");
        row("1/10^9", "1×10⁻⁹");
        // Outras formas de escrever
        row("6×7", "42");
        row("84÷2", "42");
        row("50−8", "42");
        row("√9+1", "4");
        row("√(9+7)", "4");
        row("raiz(81)", "9");
        row("SQRT 81", "9");
        row("5√9", "15");
        row("2(3+4)", "14");
        row("2+2=", "4");
        row("  2 +  2 ", "4");
        // Parêntese ainda aberto: o resultado já aparece
        row("(10+5", "15");
        row("sqrt(144", "12");
        row("3*(2+(4-1", "15");
    }
    void results()
    {
        QFETCH(QString, text);
        const Calculation calculation = Calculation::of(text);
        QCOMPARE(calculation.state, State::Done);
        QTEST(calculation.result, "result");
        // A conta entregue à PCalc, relida, dá o mesmo
        QCOMPARE(Calculation::of(calculation.portable).result, calculation.result);
        QCOMPARE(Calculation::of(calculation.expression).result, calculation.result);
    }

    void others_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("state");
        const auto row = [](const char *text, State state) { QTest::newRow(text) << QString::fromUtf8(text) << int(state); };
        for (const char *text : {"", " ", "abc", "firefox", "relatorio 2026", "42", "-5", "(5)", "1.500", "2 3", "2+abc", "2++", "2**3", "*2+2",
                                 ")(", "2)", "(2))+1", "1.2.3+1", "1,2,3", "2+2=4", "c++", "+55 11 91234", "3x4", "1920x1080", "2;3", "$(2+2)",
                                 "2+2; ls", "15 de 200", "%5", "r", "raiz", "sqrt", "()", "(", "s2", "arquivo-1", "2\\2", "de", "e", "٣+٤",
                                 "2026-12-29", "29/12/2026", "29-12-2026", "123.456.789-00"})
            row(text, State::None);
        for (const char *text : {"2+", "2*", "2^", "15% de", "15% d", "15% de 200 +", "2+(", "(2+3)*", "sqrt(", "2+-", "2024-", "3*sq"})
            row(text, State::Incomplete);
        for (const char *text : {"1/0", "0/0", "5/(3-3)", "0^-1", "sqrt(-1)", "√(2-3)", "(-2)^0,5", "10^10^10", "9^9^9^9", "10^-4950"})
            row(text, State::Failed);
    }
    void others()
    {
        QFETCH(QString, text);
        const Calculation calculation = Calculation::of(text);
        QTEST(int(calculation.state), "state");
        QVERIFY(calculation.result.isEmpty());
        QCOMPARE(calculation.state == State::Failed, !calculation.message.isEmpty());
    }

    void hostile()
    {
        // Entradas longas, fundas ou ao acaso: respondem na hora, sem cair
        QVERIFY(Calculation::of(u"1+"_s.repeated(200) + u'1').state == State::None);
        QVERIFY(Calculation::of(u"("_s.repeated(250) + u"1+1"_s).state == State::Failed);
        QVERIFY(Calculation::of(u"-"_s.repeated(250) + u"1+1"_s).state == State::Failed);
        QVERIFY(Calculation::of(u"√"_s.repeated(250) + u'1').state == State::Failed);
        QVERIFY(Calculation::of(u"9"_s.repeated(250) + u"*9"_s).state == State::Done);
        const QString alphabet = u"0123456789,.+-*/^%()√ dersqta=×÷"_s;
        quint32 seed = 7;
        for (int round = 0; round < 60000; ++round) {
            QString text;
            for (int i = 0, size = int((seed = seed * 1664525 + 1013904223) >> 8) % 24; i < size; ++i)
                text += alphabet.at(((seed = seed * 1664525 + 1013904223) >> 8) % alphabet.size());
            const Calculation calculation = Calculation::of(text);
            QCOMPARE(calculation.state == State::Done, !calculation.result.isEmpty());
            if (calculation.state == State::Done)
                QCOMPARE(Calculation::of(calculation.portable).state, State::Done);
        }
    }

    void provider()
    {
        FakeOpener opener;
        CalculatorProvider provider(&opener);
        QCOMPARE(provider.delay(), 0);    // atualiza no quadro da tecla
        SearchResult result = search(provider, u"1.250*3"_s);
        QCOMPARE(result.title, u"3.750"_s);
        QCOMPARE(result.subtitle, u"Calculadora — 1.250 × 3"_s);
        QVERIFY(result.enabled);
        // Sem uma PCalc que aceite contas, nada é oferecido
        QVERIFY(!result.alternate);
        QVERIFY(!result.hint.contains(u"PCalc"_s));
        provider.activate(result);
        QCOMPARE(opener.copied, u"3750"_s);
        opener.pcalc = true;
        result = search(provider, u"15% de 1.234,125"_s);
        QVERIFY(result.alternate);
        QVERIFY(result.hint.contains(u"PCalc"_s));
        provider.activateAlternate(result);
        QCOMPARE(opener.expressions, QStringList{u"15%*1234.1250"_s});
        provider.activate(search(provider, u"3-5,5"_s));
        QCOMPARE(opener.copied, u"-2,5"_s);
    }

    void remarks()
    {
        FakeOpener opener;
        CalculatorProvider provider(&opener);
        const SearchResult zero = search(provider, u"10/0"_s);
        QCOMPARE(zero.title, u"Não dá para dividir por zero"_s);
        QVERIFY(!zero.enabled);
        const SearchResult half = search(provider, u"2024-"_s);
        QVERIFY(!half.enabled && !half.firm && half.score == 1);    // depois dos arquivos
        QVERIFY(search(provider, u"firefox"_s).key.isEmpty());
    }

    void speed()
    {
        QBENCHMARK { Calculation::of(u"(1.234,56 + 15% de 200) * 3 / sqrt(144)"_s); }
    }
};

QTEST_GUILESS_MAIN(TestCalculator)
#include "tst_calculator.moc"
