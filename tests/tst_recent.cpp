// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Arquivos recentes: a leitura do registro do FreeDesktop, a privacidade e as regras de pastas.
#include "providers/opener.h"
#include "providers/recentfiles.h"
#include "providers/recentprovider.h"
#include "search/text.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTest>
#include <QUrl>

#include <unistd.h>

using namespace Qt::StringLiterals;

class FakeOpener : public Opener
{
public:
    void openPath(const QString &path) override { opened = path; }
    QString opened;
};

class TestRecent : public QObject
{
    Q_OBJECT

    const QString home = QDir::homePath();

    static void write(const QString &path, const QByteArray &content)
    {
        QVERIFY(QDir().mkpath(QFileInfo(path).path()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(content);
    }
    static QByteArray bookmark(const QByteArray &href, const QDateTime &used, const QByteArray &extra = {})
    {
        const QByteArray time = used.toUTC().toString(Qt::ISODateWithMs).toLatin1();
        return "<bookmark href=\"" + href + "\" added=\"" + time + "\" modified=\"" + time + "\" visited=\"" + time + "\"><info><metadata owner=\"http://freedesktop.org\">"
            + extra + "</metadata></info></bookmark>\n";
    }
    static QByteArray xbel(const QByteArray &content)
    {
        return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel version=\"1.0\" xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\">\n" + content + "</xbel>\n";
    }
    static QByteArray url(const QString &path) { return QUrl::fromLocalFile(path).toEncoded(); }

private slots:
    void ago()
    {
        const QDateTime now(QDate(2026, 3, 12), QTime(15, 0));
        const auto text = [&now](qint64 seconds) { return RecentFiles::ago(now.addSecs(-seconds), now); };
        QCOMPARE(text(10), u"agora há pouco"_s);
        QCOMPARE(text(-500), u"agora há pouco"_s);
        QCOMPARE(text(5 * 60), u"há 5 min"_s);
        QCOMPARE(text(2 * 3600), u"há 2 h"_s);
        QCOMPARE(text(20 * 3600), u"ontem"_s);
        QCOMPARE(text(3 * 86400), u"há 3 dias"_s);
        QCOMPARE(text(30 * 86400), u"10/02/2026"_s);
    }

    void reading()
    {
        const QString file = home + "/registro.xbel"_L1;
        const QDateTime now = QDateTime::currentDateTimeUtc();
        QVERIFY(RecentFiles::read(file).isEmpty());
        write(file, xbel(bookmark("file:///a/velho.txt", now.addDays(-3)) + bookmark("file:///a/Relat%C3%B3rio%20%26%201.pdf", now) + bookmark("https://exemplo.org/x", now)
                         + bookmark("smb://servidor/x.txt", now) + bookmark("file://servidor/x.txt", now) + bookmark("file:///a/segredo.txt", now, "<bookmark:private/>")
                         + bookmark("file:///a/velho.txt", now.addDays(-1)) + bookmark("relativo.txt", now)));
        const QList<RecentFiles::Entry> entries = RecentFiles::read(file);
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries.at(0).path, u"/a/Relatório & 1.pdf"_s);
        QCOMPARE(entries.at(1).path, u"/a/velho.txt"_s);
        QVERIFY(qAbs(entries.at(1).used.secsTo(now.addDays(-1))) < 2);
        // Cortado, inválido ou com entidades: vale o que deu para ler, sem travar
        write(file, xbel(bookmark("file:///a/bom.txt", now) + bookmark("file:///a/cortado.txt", now)).chopped(60));
        QCOMPARE(RecentFiles::read(file).size(), 1);
        write(file, QByteArray(5000, '\0'));
        QVERIFY(RecentFiles::read(file).isEmpty());
        write(file, "<!DOCTYPE x [<!ENTITY a \"aaaaaaaaaa\"><!ENTITY b \"&a;&a;&a;&a;&a;&a;&a;&a;&a;&a;\"><!ENTITY c \"&b;&b;&b;&b;&b;&b;&b;&b;&b;&b;\">]><xbel>&c;&c;&c;&c;</xbel>");
        QVERIFY(RecentFiles::read(file).isEmpty());
        QByteArray many;
        for (int i = 0; i < 5000; ++i)
            many += bookmark("file:///a/" + QByteArray::number(i), now.addSecs(-i));
        write(file, xbel(many));
        QCOMPARE(RecentFiles::read(file).size(), RecentFiles::MaxEntries);
    }

    void privacy()
    {
        const QString globals = home + "/.config/kdeglobals"_L1, activities = home + "/.config/kactivitymanagerd-pluginsrc"_L1;
        QVERIFY(RecentFiles::enabled());
        write(globals, "[Outro]\nUseRecent=false\n[RecentDocuments]\nUseRecent[$i]=false\n");
        QVERIFY(!RecentFiles::enabled());
        write(globals, "[RecentDocuments]\nUseRecent=true\n");
        QVERIFY(RecentFiles::enabled());
        write(activities, "[Plugin-org.kde.ActivityManager.Resources.Scoring]\nwhat-to-remember=2\n");
        QVERIFY(!RecentFiles::enabled());
        QFile::remove(activities);
        QFile::remove(globals);
    }

    void provider()
    {
        write(home + "/.config/scout/scout.conf"_L1, "[Files]\nExclude=~/Privado\n");
        const QDateTime now = QDateTime::currentDateTimeUtc();
        QByteArray content;
        const auto add = [&](const QString &path, int minutes, bool create = true) {
            if (create)
                write(path, "x");
            content += bookmark(url(path), now.addSecs(-60 * minutes));
        };
        add(home + "/Documentos/projeto antigo.txt"_L1, 5000);
        add(home + "/Documentos/Projeto.pdf"_L1, 5);
        add(home + "/Documentos/foto.png"_L1, 90);
        add(home + "/Privado/projeto secreto.txt"_L1, 1);
        add(home + "/.oculto/projeto.txt"_L1, 1);
        add(home + "/Documentos/apagado projeto.txt"_L1, 1, false);
        add(u"/etc/hostname"_s, 1, false);    // fora das pastas autorizadas
        add(home + "/Documentos/sem permissão projeto.txt"_L1, 1);
        QFile::setPermissions(home + "/Documentos/sem permissão projeto.txt"_L1, {});
        content += bookmark(url(home + "/Documentos"_L1), now);    // pastas não são arquivos
        const QString record = RecentFiles::file();
        write(record, xbel(content));
        const QByteArray before = xbel(content);

        FakeOpener opener;
        RecentProvider provider(&opener, std::make_shared<FileAccess>());
        QSignalSpy found(&provider, &SearchProvider::found);
        const auto ask = [&](const QString &text) {
            found.clear();
            provider.prepare();
            provider.search({text, Text::words(text), u"recentes"_s}, 1);
            for (int i = 0; i < 300 && found.isEmpty(); ++i)
                QTest::qWait(10);
            return found.value(0).value(1).value<QList<SearchResult>>();
        };
        const auto titles = [](const QList<SearchResult> &results) {
            QStringList list;
            for (const SearchResult &result : results)
                list.append(result.title);
            return list;
        };
        QList<SearchResult> results = ask({});
        QStringList expected{u"Projeto.pdf"_s, u"foto.png"_s, u"projeto antigo.txt"_s};
        if (::geteuid() == 0)
            expected.prepend(u"sem permissão projeto.txt"_s);
        QCOMPARE(titles(results), expected);
        QCOMPARE(results.at(expected.indexOf(u"Projeto.pdf"_s)).subtitle, u"há 5 min — ~/Documentos"_s);
        QCOMPARE(titles(ask(u"pdf"_s)), QStringList{u"Projeto.pdf"_s});
        results = ask(u"projeto antigo"_s);
        QCOMPARE(results.size(), 1);
        provider.activate(results.at(0));
        QTRY_COMPARE(opener.opened, results.at(0).target);
        // Apagado entre aparecer e ser escolhido
        QFile::remove(results.at(0).target);
        QSignalSpy failed(&provider, &SearchProvider::failed);
        provider.activate(results.at(0));
        QTRY_COMPARE(failed.count(), 1);
        // Desligado nas configurações: nada é listado, e a barra explica
        write(home + "/.config/kdeglobals"_L1, "[RecentDocuments]\nUseRecent=false\n");
        results = ask({});
        QCOMPARE(results.size(), 1);
        QVERIFY(!results.at(0).enabled && results.at(0).title.contains(u"desligado"_s));
        QFile::remove(home + "/.config/kdeglobals"_L1);
        QCOMPARE(ask({}).size(), expected.size() - 1);
        // O registro não foi tocado
        QFile file(record);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), before);
        // Só a última pesquisa responde
        found.clear();
        for (quint64 ticket = 10; ticket < 40; ++ticket)
            provider.search({{}, {}, u"recentes"_s}, ticket);
        QTRY_VERIFY(!found.isEmpty());
        QTest::qWait(100);
        QCOMPARE(found.count(), 1);
        QCOMPARE(found.at(0).at(0).toULongLong(), 39ull);
        provider.release();
    }
};

QTEST_MAIN(TestRecent)
#include "tst_recent.moc"
