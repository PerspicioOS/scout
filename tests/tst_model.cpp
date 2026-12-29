// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "search/resultsmodel.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

static QList<SearchResult> items(const QString &letters)
{
    QList<SearchResult> list;
    for (const QChar c : letters)
        list.append({QString(c), {}, QString(c), {}, {}, {}, 1});
    return list;
}

class TestModel : public QObject
{
    Q_OBJECT
private slots:
    void reusesRows()
    {
        ResultsModel model;
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        model.setResults(items(u"abc"_s));
        QCOMPARE(model.count(), 3);
        QCOMPARE(model.currentIndex(), 0);
        model.setResults(items(u"abcd"_s));
        QCOMPARE(changed.count(), 0);
        model.setResults(items(u"xb"_s));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(model.at(0).title, u"x"_s);
        QCOMPARE(reset.count(), 0);
        model.setResults({});
        QCOMPARE(model.currentIndex(), -1);
        QCOMPARE(model.at(0).key, QString());
    }

    void navigation()
    {
        ResultsModel model;
        model.moveSelection(1);
        QCOMPARE(model.currentIndex(), -1);
        model.setResults(items(u"abc"_s));
        model.moveSelection(1);
        QCOMPARE(model.currentIndex(), 1);
        model.moveSelection(100);
        QCOMPARE(model.currentIndex(), 2);
        model.moveSelection(-100);
        QCOMPARE(model.currentIndex(), 0);
        model.select(7);
        QCOMPARE(model.currentIndex(), 0);
    }

    void choiceFollowsTheItem()
    {
        ResultsModel model;
        model.setResults(items(u"abc"_s));
        model.moveSelection(1);                      // b
        model.setResults(items(u"axyb"_s));          // resultados atrasados empurram o b
        QCOMPARE(model.currentIndex(), 3);
        model.setResults(items(u"ax"_s));            // o b sumiu
        QCOMPARE(model.currentIndex(), 0);
        model.moveSelection(1);
        model.resetSelection();
        model.setResults(items(u"xa"_s));
        QCOMPARE(model.currentIndex(), 0);
    }
};

QTEST_GUILESS_MAIN(TestModel)
#include "tst_model.moc"
