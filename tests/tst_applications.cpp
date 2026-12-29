// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/applicationsprovider.h"
#include "providers/opener.h"
#include "search/text.h"

#include <KSycoca>

#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;

class FakeOpener : public Opener
{
public:
    void openApplication(const QString &id) override { opened = id; }
    QString opened;
};

class TestApplications : public QObject
{
    Q_OBJECT

    static void entry(const QString &id, const QByteArray &content)
    {
        QFile file(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/applications/"_L1 + id + ".desktop"_L1);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[Desktop Entry]\nType=Application\n" + content);
    }

    static QList<SearchResult> search(ApplicationsProvider &provider, const QString &text)
    {
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({text, Text::words(text)}, 3);
        // Responde dentro da própria chamada
        if (found.count() != 1 || !found.constFirst().at(2).toBool())
            return {{u"não respondeu na hora"_s, {}, {}, {}, {}, {}, 0}};
        return found.constFirst().at(1).value<QList<SearchResult>>();
    }

    static QStringList keys(const QList<SearchResult> &results)
    {
        QStringList list;
        for (const SearchResult &result : results)
            if (result.key.startsWith("app:zq"_L1))    // só os do teste; o sistema tem os dele
                list.append(result.key.sliced(4));
        return list;
    }

private slots:
    void initTestCase()
    {
        entry(u"zq.calc"_s, "Name=Zqcalculadora Ágil\nGenericName=Contas\nExec=zqcalc %U\nIcon=calc\nKeywords=zqsoma;\n");
        entry(u"zq.nota"_s, "Name=Bloco Zqcal\nExec=/usr/bin/env zqnota\n");
        entry(u"zq.oculto"_s, "Name=Zqcaloculto\nExec=true\nNoDisplay=true\n");
        entry(u"zq.removido"_s, "Name=Zqcalremovido\nExec=true\nHidden=true\n");
        entry(u"zq.ausente"_s, "Name=Zqcalausente\nExec=true\nTryExec=/nao/existe\n");
        entry(u"scout"_s, "Name=Zqcalscout\nExec=scout\n");
        KSycoca::self()->ensureCacheValid();
    }

    void matching()
    {
        FakeOpener opener;
        ApplicationsProvider provider(&opener);
        // Começo do nome antes de começo de palavra; ocultos, ausentes e o próprio Scout fora
        QCOMPARE(keys(search(provider, u"zqcal"_s)), QStringList({u"zq.calc.desktop"_s, u"zq.nota.desktop"_s}));
        QCOMPARE(keys(search(provider, u"AGIL"_s)), QStringList{u"zq.calc.desktop"_s});
        QCOMPARE(keys(search(provider, u"zqsoma"_s)), QStringList{u"zq.calc.desktop"_s});
        QCOMPARE(keys(search(provider, u"contas zqcalc"_s)), QStringList{u"zq.calc.desktop"_s});
        QVERIFY(keys(search(provider, u"zqcal inexistente"_s)).isEmpty());
        QVERIFY(search(provider, u"zqcal"_s).size() <= provider.limit());
    }

    void result()
    {
        FakeOpener opener;
        ApplicationsProvider provider(&opener);
        const SearchResult calc = search(provider, u"zqcalculadora"_s).value(0);
        QCOMPARE(calc.title, u"Zqcalculadora Ágil"_s);
        QCOMPARE(calc.subtitle, u"Contas"_s);
        QCOMPARE(calc.icon, u"calc"_s);
        provider.activate(calc);
        QCOMPARE(opener.opened, u"zq.calc.desktop"_s);
        QCOMPARE(search(provider, u"bloco zqcal"_s).value(0).subtitle, u"Aplicativo"_s);
    }

    void missingApplication()
    {
        Opener opener;
        QSignalSpy failed(&opener, &Opener::failed);
        opener.openApplication(u"zq.nao-existe.desktop"_s);
        QCOMPARE(failed.count(), 1);
    }

    void newApplication()
    {
        FakeOpener opener;
        ApplicationsProvider provider(&opener);
        QVERIFY(keys(search(provider, u"zqnovo"_s)).isEmpty());
        QTest::qWait(1100);    // o KSycoca compara datas em segundos
        entry(u"zq.novo"_s, "Name=Zqnovo\nExec=true\n");
        QSignalSpy changed(KSycoca::self(), &KSycoca::databaseChanged);
        QTest::qWait(1600);    // e só confere as pastas de novo depois de 1,5 s
        KSycoca::self()->ensureCacheValid();
        QTRY_VERIFY(changed.count() > 0);
        QCOMPARE(keys(search(provider, u"zqnovo"_s)), QStringList{u"zq.novo.desktop"_s});
    }
};

QTEST_GUILESS_MAIN(TestApplications)
#include "tst_applications.moc"
