// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "search/searchengine.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class FakeProvider : public SearchProvider
{
    Q_OBJECT
public:
    FakeProvider(const QString &id, int delay) : m_id(id), m_delay(delay) {}
    QString id() const override { return m_id; }
    int delay() const override { return m_delay; }
    int minimumLength() const override { return minimum; }
    int limit() const override { return maximum; }
    void search(const SearchQuery &query, quint64 ticket) override
    {
        searches.append(query.words.join(u' '));
        tickets.append(ticket);
        if (m_delay == 0)
            emit found(ticket, answer, true);
    }
    void cancel() override { ++cancels; }
    void activate(const SearchResult &result) override { activated = result.target; }
    void activateAlternate(const SearchResult &result) override { activated = u"2: "_s + result.target; }

    static SearchResult item(const QString &name, int score) { return {name, {}, name, {}, {}, u"alvo "_s + name, score}; }

    QStringList searches;
    QList<quint64> tickets;
    QList<SearchResult> answer;
    QString activated;
    int cancels = 0;
    int minimum = 1;
    int maximum = 8;

private:
    QString m_id;
    int m_delay;
};

class TestEngine : public QObject
{
    Q_OBJECT

    std::unique_ptr<SearchEngine> engine;
    FakeProvider *fast = nullptr;
    FakeProvider *slow = nullptr;

    QStringList titles() const
    {
        QStringList names;
        for (const SearchResult &result : engine->results())
            names.append(result.title);
        return names;
    }

private slots:
    void init()
    {
        engine = std::make_unique<SearchEngine>();
        auto a = std::make_unique<FakeProvider>(u"rapido"_s, 0);
        auto b = std::make_unique<FakeProvider>(u"lento"_s, 20);
        fast = a.get();
        slow = b.get();
        engine->addProvider(std::move(a));
        engine->addProvider(std::move(b));
    }

    void partialCoverage()
    {
        QSignalSpy changed(engine.get(), &SearchEngine::partialChanged);
        engine->setQuery(u"x"_s);
        QTRY_COMPARE(slow->searches.size(), 1);
        QVERIFY(!engine->partial());
        emit slow->found(slow->tickets.constLast(), {}, false, true);
        QVERIFY(engine->partial());
        QVERIFY(engine->searching());
        emit slow->found(slow->tickets.constLast(), {}, true, true);
        QVERIFY(engine->partial());
        QVERIFY(!engine->searching());
        QCOMPARE(changed.count(), 1);
        // Outra pesquisa começa sem o aviso, e uma resposta atrasada não o traz de volta
        const quint64 old = slow->tickets.constLast();
        engine->setQuery(u"y"_s);
        QVERIFY(!engine->partial());
        emit slow->found(old, {}, true, true);
        QVERIFY(!engine->partial());
        QTRY_COMPARE(slow->searches.size(), 2);
        emit slow->found(slow->tickets.constLast(), {}, true);
        QVERIFY(!engine->partial());
        QVERIFY(!engine->searching());
    }

    void immediateResults()
    {
        fast->answer = {FakeProvider::item(u"b"_s, 10), FakeProvider::item(u"a"_s, 90)};
        QSignalSpy changed(engine.get(), &SearchEngine::resultsChanged);
        engine->setQuery(u"x"_s);
        QCOMPARE(titles(), QStringList({u"a"_s, u"b"_s}));
        QCOMPARE(changed.count(), 1);
        QVERIFY(engine->searching());
        QCOMPARE(engine->results().constFirst().provider, u"rapido"_s);
    }

    void typingFastSearchesOnce()
    {
        for (const QString &text : {u"r"_s, u"re"_s, u"rel"_s})
            engine->setQuery(text);
        QTRY_COMPARE(slow->searches, QStringList{u"rel"_s});
        QCOMPARE(slow->cancels, 3);
        QTest::qWait(50);
        QCOMPARE(slow->searches.size(), 1);
    }

    void lateAnswersAreDiscarded()
    {
        engine->setQuery(u"um"_s);
        QTRY_COMPARE(slow->tickets.size(), 1);
        const quint64 old = slow->tickets.constFirst();
        engine->setQuery(u"dois"_s);
        emit slow->found(old, {FakeProvider::item(u"um velho"_s, 100)}, true);
        QVERIFY(engine->results().isEmpty());
        QVERIFY(engine->searching());
        QTRY_COMPARE(slow->tickets.size(), 2);
        emit slow->found(slow->tickets.constLast(), {FakeProvider::item(u"dois"_s, 100)}, true);
        QCOMPARE(titles(), QStringList{u"dois"_s});
        QVERIFY(!engine->searching());
    }

    void firstResultStaysUnderEnter()
    {
        fast->answer = {FakeProvider::item(u"app"_s, 60)};
        engine->setQuery(u"a"_s);
        QTRY_COMPARE(slow->tickets.size(), 1);
        emit slow->found(slow->tickets.constLast(), {FakeProvider::item(u"arquivo"_s, 100), FakeProvider::item(u"anexo"_s, 50)}, true);
        QCOMPARE(titles(), QStringList({u"app"_s, u"arquivo"_s, u"anexo"_s}));
    }

    void weakResultsGiveWay()
    {
        // Um palpite fraco ou um aviso mostrado na hora não fica acima de uma resposta melhor
        SearchResult weak = FakeProvider::item(u"palpite"_s, 60);
        weak.firm = false;
        fast->answer = {weak};
        engine->setQuery(u"a"_s);
        QTRY_COMPARE(slow->tickets.size(), 1);
        emit slow->found(slow->tickets.constLast(), {FakeProvider::item(u"arquivo"_s, 100)}, true);
        QCOMPARE(titles(), QStringList({u"arquivo"_s, u"palpite"_s}));
    }

    void duplicatesAppearOnce()
    {
        fast->answer = {FakeProvider::item(u"mesmo"_s, 60)};
        engine->setQuery(u"a"_s);
        QTRY_COMPARE(slow->tickets.size(), 1);
        emit slow->found(slow->tickets.constLast(), {FakeProvider::item(u"mesmo"_s, 90), FakeProvider::item(u"outro"_s, 50)}, true);
        QCOMPARE(titles(), QStringList({u"mesmo"_s, u"outro"_s}));
    }

    void previousResultsStayWhileTheyMatch()
    {
        engine->setQuery(u"re"_s);
        QTRY_COMPARE(slow->tickets.size(), 1);
        emit slow->found(slow->tickets.constLast(), {FakeProvider::item(u"Relatório"_s, 90), FakeProvider::item(u"Receita"_s, 90)}, true);
        engine->setQuery(u"rel"_s);
        QCOMPARE(titles(), QStringList{u"Relatório"_s});    // sem piscar, antes da nova resposta
        emit slow->found(slow->tickets.constLast(), {}, true);    // ticket antigo
        QCOMPARE(titles().size(), 1);
        QTRY_COMPARE(slow->tickets.size(), 2);
        emit slow->found(slow->tickets.constLast(), {}, false);    // parcial vazia não apaga
        QCOMPARE(titles().size(), 1);
        emit slow->found(slow->tickets.constLast(), {}, true);
        QVERIFY(titles().isEmpty());
    }

    void limitsAndMinimumLength()
    {
        slow->minimum = 2;
        slow->maximum = 3;
        engine->setQuery(u"a"_s);
        QVERIFY(!engine->searching());
        engine->setQuery(u"ab"_s);
        QTRY_COMPARE(slow->tickets.size(), 1);
        QList<SearchResult> many;
        for (int i = 0; i < 10; ++i)
            many.append(FakeProvider::item(QString::number(i), i + 1));
        emit slow->found(slow->tickets.constLast(), many, true);
        QCOMPARE(titles(), QStringList({u"9"_s, u"8"_s, u"7"_s}));
    }

    void equivalentQueriesAreNotRepeated()
    {
        engine->setQuery(u"Relatório"_s);
        engine->setQuery(u"relatorio "_s);
        QCOMPARE(fast->searches.size(), 1);
    }

    void clearing()
    {
        fast->answer = {FakeProvider::item(u"a"_s, 1)};
        engine->setQuery(u"a"_s);
        engine->setQuery(QString());
        QVERIFY(engine->results().isEmpty());
        QVERIFY(!engine->searching());
        QTest::qWait(40);
        QVERIFY(slow->searches.isEmpty());
    }

    void activationGoesToTheOwner()
    {
        fast->answer = {FakeProvider::item(u"a"_s, 1)};
        engine->setQuery(u"a"_s);
        QVERIFY(engine->activate(engine->results().constFirst()));
        QCOMPARE(fast->activated, u"alvo a"_s);
        QVERIFY(slow->activated.isEmpty());
        QVERIFY(!engine->activate({}));
        SearchResult item = engine->results().constFirst();
        QVERIFY(!engine->activateAlternate(item));    // não declarou uma segunda ação
        item.alternate = true;
        QVERIFY(engine->activateAlternate(item));
        QCOMPARE(fast->activated, u"2: alvo a"_s);
    }
};

QTEST_GUILESS_MAIN(TestEngine)
#include "tst_engine.moc"
