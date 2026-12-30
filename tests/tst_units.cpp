// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Conversões: as contas, as formas de escrever, e o que não pode virar conversão.
#include "providers/calculation.h"
#include "providers/opener.h"
#include "providers/unitconversion.h"
#include "providers/unitsprovider.h"

#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;
using State = UnitConversion::State;

class FakeOpener : public Opener
{
public:
    void copy(const QString &text) override { copied = text; }
    QString copied;
};

class TestUnits : public QObject
{
    Q_OBJECT

private slots:
    void conversions_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("result");
        const auto row = [](const char *typed, const char *result) { QTest::newRow(typed) << QString::fromUtf8(typed) << QString::fromUtf8(result); };
        // Os da especificação
        row("10 km em m", "10.000 m");
        row("100 cm em m", "1 m");
        row("2 kg em g", "2.000 g");
        row("25 c em f", "77 °F");
        row("32 f em c", "0 °C");
        row("1 litro em ml", "1.000 mL");
        row("2 horas em minutos", "120 min");
        row("1 gb em mb", "1.000 MB");
        row("1 gib em mib", "1.024 MiB");
        row("80 km/h em m/s", "22,22222222 m/s");
        // Decimais e binárias não se confundem; "Mb" é megabit
        row("1 GiB em MB", "1.073,741824 MB");
        row("1 TB em GiB", "931,3225746 GiB");
        row("3 TiB em bytes", "3.298.534.883.328 B");
        row("100 Mb em MB", "12,5 MB");
        row("100 mb em kb", "100.000 kB");
        row("8 bits em bytes", "1 B");
        // Escritas
        row("1,5 km em metros", "1.500 m");
        row("1.5 km em m", "1.500 m");
        row("1.500 m em km", "1,5 km");
        row("1.234,5 m em km", "1,2345 km");
        row("10km em m", "10.000 m");
        row("10 KM PARA METROS", "10.000 m");
        row("10 km -> m", "10.000 m");
        row("10 km→m", "10.000 m");
        row("10 km = m", "10.000 m");
        row("1 quilômetro em metros", "1.000 m");
        row("1 quilometro em metros", "1.000 m");
        row("12 in in cm", "30,48 cm");
        row("5 pés em cm", "152,4 cm");
        row("30 °C em °F", "86 °F");
        row("30ºC em ºF", "86 °F");
        row("-40 c em f", "−40 °F");
        row("0 k em c", "−273,15 °C");
        row("100 graus celsius em kelvin", "373,15 K");
        row("2 m2 em cm2", "20.000 cm²");
        row("2 m² em cm^2", "20.000 cm²");
        row("1 hectare em metros quadrados", "10.000 m²");
        row("1 metro cubico em litros", "1.000 L");
        row("1 galão em litros", "3,785411784 L");
        row("1 galão imperial em ml", "4.546,09 mL");
        row("100 quilômetros por hora em mph", "62,13711922 mph");
        row("10 nós em km/h", "18,52 km/h");
        row("1 semana em horas", "168 h");
        row("90 min em h", "1,5 h");
        row("1 libra em gramas", "453,59237 g");
        row("0 km em m", "0 m");
        row("5 m em m", "5 m");
        row("1 ano-luz em km", "9.460.730.472.580,8 km");
    }
    void conversions()
    {
        QFETCH(QString, typed);
        const UnitConversion conversion = UnitConversion::of(typed);
        QCOMPARE(int(conversion.state), int(State::Done));
        QTEST(conversion.answer.result, "result");
        // Uma conversão nunca é também uma conta
        QCOMPARE(int(Calculation::of(typed).state), int(Calculation::State::None));
    }

    void notConversions()
    {
        for (const char *text : {"", "km", "10", "10 em 20", "km em m", "relatório 10 km em m", "10 km em", "10 km em x", "10 usd em brl", "10 reais em dólares",
                                 "3 para 2", "2024-05-01", "10 banana em m", "1.2.3 km em m", "10,,5 km em m", "10 meses em dias", "1 ano em dias",
                                 "2+2", "10 km em m em cm", "foto 10 m.jpg", "10 em em em", "-", "--5 km em m", "."})
            QVERIFY2(UnitConversion::of(QString::fromUtf8(text)).state == State::None, text);
        QCOMPARE(int(UnitConversion::of(u"10 km em kg"_s).state), int(State::Mismatch));
        QCOMPARE(int(UnitConversion::of(u"-300 c em f"_s).state), int(State::Failed));
        QCOMPARE(int(UnitConversion::of(u"10 km"_s).state), int(State::Measure));
        // Contas continuam contas
        QCOMPARE(int(UnitConversion::of(u"200 + 10%"_s).state), int(State::None));
        QCOMPARE(int(UnitConversion::of(u"15% de 200"_s).state), int(State::None));
    }

    void hostile()
    {
        for (const QString &text : {QString(5000, u'9'), QString(90, u'9') + u" km em m"_s, u"1e999 km em m"_s, u"9"_s + QString(80, u'0') + u" tb em bit"_s,
                                    u"1 "_s + QString(90, u'm'), u"1 \u0000 em m"_s, u"1 🙂 em 🙂"_s, u"0,000000000000000000000001 nm em al"_s})
            UnitConversion::of(text);
        const QString letters = u"0123456789.,- kmgtibchf/²³°\"em para->="_s;
        for (int i = 0; i < 100000; ++i) {
            QString text;
            const int size = QRandomGenerator::global()->bounded(24);
            for (int n = 0; n < size; ++n)
                text += letters.at(QRandomGenerator::global()->bounded(int(letters.size())));
            const UnitConversion conversion = UnitConversion::of(text);
            if (conversion.state == State::Done)
                QVERIFY2(!conversion.answer.plain.isEmpty() && !conversion.answer.plain.contains(u"nan"_s) && !conversion.answer.plain.contains(u"inf"_s), qPrintable(text));
        }
    }

    void provider()
    {
        FakeOpener opener;
        UnitsProvider provider(&opener);
        QSignalSpy found(&provider, &SearchProvider::found);
        const auto ask = [&](const QString &text, const QString &filter) {
            found.clear();
            provider.search({text, text.split(u' ', Qt::SkipEmptyParts), filter}, 1);
            return found.value(0).value(1).value<QList<SearchResult>>();
        };
        QList<SearchResult> results = ask(u"1,5 milhas em km"_s, {});
        QCOMPARE(results.size(), 1);
        QCOMPARE(results.at(0).title, u"2,414016 km"_s);
        QCOMPARE(results.at(0).subtitle, u"Conversor — 1,5 milha em quilômetros"_s);
        QVERIFY(results.at(0).score > 120);
        provider.activate(results.at(0));
        QCOMPARE(opener.copied, u"2,414016"_s);
        // Na pesquisa comum, silêncio enquanto não é uma conversão inteira
        for (const QString &text : {u"10 km"_s, u"10 km em"_s, u"10 km em kg"_s, u"relatorio"_s})
            QVERIFY(ask(text, {}).isEmpty());
        results = ask(u"10 km"_s, u"converter"_s);
        QVERIFY(results.size() >= 4);
        QCOMPARE(results.at(0).title, u"10.000 m"_s);
        for (const QString &text : {u"10 km em kg"_s, u"abc"_s, u"-300 c em k"_s}) {
            results = ask(text, u"converter"_s);
            QCOMPARE(results.size(), 1);
            QVERIFY(!results.at(0).enabled);
        }
    }
};

QTEST_GUILESS_MAIN(TestUnits)
#include "tst_units.moc"
