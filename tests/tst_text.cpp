// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "search/text.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestText : public QObject
{
    Q_OBJECT
private slots:
    void folding_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("expected");
        QTest::newRow("ascii") << u"LibreOffice"_s << u"libreoffice"_s;
        QTest::newRow("acentos") << u"Configurações do ÁUDIO"_s << u"configuracoes do audio"_s;
        QTest::newRow("cedilha") << u"Força Ação Ñandú"_s << u"forca acao nandu"_s;
        QTest::newRow("já decomposto") << u"Cafe\u0301"_s << u"cafe"_s;
        QTest::newRow("outro alfabeto") << u"ФАЙЛ"_s << u"фаил"_s;
        QTest::newRow("emoji") << u"Viagem 🏖"_s << u"viagem 🏖"_s;
        QTest::newRow("vazio") << QString() << QString();
    }
    void folding()
    {
        QFETCH(QString, text);
        QFETCH(QString, expected);
        QCOMPARE(Text::folded(text), expected);
    }

    void words()
    {
        QCOMPARE(Text::words(u"  Relatório   ANUAL "_s), QStringList({u"relatorio"_s, u"anual"_s}));
        QVERIFY(Text::words(u"   "_s).isEmpty());
    }

    void relevance()
    {
        const int exact = Text::wordScore(u"fine", u"fine");
        const int prefix = Text::wordScore(u"fin", u"fine");
        const int wordStart = Text::wordScore(u"writer", u"libreoffice writer");
        const int inside = Text::wordScore(u"office", u"libreoffice");
        QVERIFY(exact > prefix && prefix > wordStart && wordStart > inside && inside > 0);
        QCOMPARE(Text::wordScore(u"xyz", u"fine"), 0);
        QCOMPARE(Text::wordScore(u"", u"fine"), 0);
        // A primeira ocorrência é no meio, mas a segunda começa uma palavra
        QCOMPARE(Text::wordScore(u"ma", u"gamma_mapa"), wordStart);
    }

    void allWordsAreRequired()
    {
        QVERIFY(Text::score({u"zebra"_s, u"agil"_s}, u"zebra agil") > 0);
        QVERIFY(Text::score({u"agil"_s, u"zebra"_s}, u"zebra agil") > 0);
        QCOMPARE(Text::score({u"zebra"_s, u"lenta"_s}, u"zebra agil"), 0);
        QCOMPARE(Text::score({}, u"zebra"), 0);
        QCOMPARE(Text::score({u"zebra"_s, u"agil"_s}, u"zebra agil"), 100);
    }

    void fileNames()
    {
        QCOMPARE(Text::fileNameScore({u"relatorio"_s}, u"relatorio.pdf"), 99);
        QVERIFY(Text::fileNameScore({u"pdf"_s}, u"relatorio.pdf") > 0);
        QCOMPARE(Text::fileNameScore({u"relatorio.pdf"_s}, u"relatorio.pdf"), 100);
        QVERIFY(Text::fileNameScore({u"relatorio"_s}, u"relatorio.pdf") > Text::fileNameScore({u"relatorio"_s}, u"relatorio 2.pdf"));
    }
};

QTEST_APPLESS_MAIN(TestText)
#include "tst_text.moc"
