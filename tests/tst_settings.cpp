// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// A pesquisa de configurações e a integração com o PConfig e a PCalc: programas de mentira registram como
// foram chamados. Também sem eles instalados.
#include "providers/opener.h"
#include "providers/settingsprovider.h"
#include "search/text.h"

#include <KService>
#include <KSycoca>

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;

class FakeOpener : public Opener
{
public:
    bool hasSettings() const override { return installed; }
    void openSettings(const QString &section) override { opened = section; }
    bool installed = true;
    QString opened;
};

class TestSettings : public QObject
{
    Q_OBJECT

    static QList<SearchResult> search(SettingsProvider &provider, const QString &text)
    {
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({text, Text::words(text)}, 1);
        return found.value(0).value(1).value<QList<SearchResult>>();
    }

    static void write(const QString &path, const QByteArray &content, bool program = false)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(content);
        if (program)
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    static void entry(const QString &id, const QByteArray &content)
    {
        const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/applications/"_L1 + id + ".desktop"_L1;
        QFile::remove(path);    // a data da pasta muda, como numa instalação
        write(path, "[Desktop Entry]\nType=Application\n" + content);
    }
    static void refresh()
    {
        QTest::qWait(1600);    // o KSycoca só confere as pastas de novo depois de 1,5 s, com datas em segundos
        KSycoca::self()->ensureCacheValid();
    }
    static QString calls()
    {
        QFile file(QDir::homePath() + "/chamadas"_L1);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
    }

private slots:
    void terms_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("section");
        const auto row = [](const char *text, const char *section) { QTest::newRow(text) << QString::fromUtf8(text) << QString::fromUtf8(section); };
        // Os termos da especificação e formas parecidas
        row("Wi-Fi", "network"); row("wifi", "network"); row("wi fi", "network"); row("internet", "network"); row("rede", "network");
        row("Bluetooth", "bluetooth"); row("blue", "bluetooth");
        row("som", "sound"); row("áudio", "sound"); row("audio", "sound"); row("microfone", "sound"); row("volume", "sound");
        row("tela", "display"); row("monitor", "display"); row("resolução", "display"); row("resolucao", "display"); row("RESOLU", "display");
        row("brilho", "power");    // é onde o PConfig tem o atalho para ele
        row("aparência", "appearance"); row("tema", "appearance"); row("personalização", "appearance"); row("papel de parede", "appearance");
        row("teclado", "input"); row("mouse", "input"); row("teclado e mouse", "input"); row("mouse e teclado", "input");
        row("energia", "power"); row("bateria", "power"); row("energia e bateria", "power");
        row("data e hora", "system"); row("relógio", "system"); row("fuso", "system");
        row("usuários", "users"); row("usuario", "users"); row("senha", "users");
        row("aplicativos padrão", "apps"); row("navegador", "apps");
        row("privacidade", "privacy"); row("idioma", "region"); row("atualizações", "updates");
        row("configurações de som", "sound"); row("configurar wifi", "network"); row("mudar o tema", "appearance"); row("trocar a senha", "users");
    }
    void terms()
    {
        QFETCH(QString, text);
        FakeOpener opener;
        SettingsProvider provider(&opener);
        const QList<SearchResult> results = search(provider, text);
        QVERIFY(!results.isEmpty() && results.size() <= provider.limit());
        const SearchResult first = results.constFirst();
        QTEST(first.target, "section");
        QVERIFY(!first.title.isEmpty() && !first.icon.isEmpty());
        QVERIFY(first.subtitle.contains(u"PConfig"_s));
        provider.activate(first);
        QCOMPARE(opener.opened, first.target);
        QStringList titles;
        for (const SearchResult &result : results)
            titles.append(result.title);
        QCOMPARE(titles.removeDuplicates(), 0);
    }

    void nothingInvented()
    {
        FakeOpener opener;
        SettingsProvider provider(&opener);
        // O PConfig não tem página de impressoras; palavras de ligação sozinhas não pesquisam
        for (const QString &text : {u"impressoras"_s, u"impressora"_s, u"firefox"_s, u"configurações"_s, u"de"_s, u"wifi firefox"_s, u"zz"_s})
            QVERIFY2(search(provider, text).isEmpty(), qPrintable(text));
        opener.installed = false;
        QVERIFY(search(provider, u"wifi"_s).isEmpty());
    }

    void scores()
    {
        FakeOpener opener;
        SettingsProvider provider(&opener);
        QCOMPARE(search(provider, u"wifi"_s).constFirst().score, 115);
        QCOMPARE(search(provider, u"wifi"_s).constFirst().title, u"Wi-Fi"_s);
        // Só o começo de uma palavra: perde para um arquivo e não segura o topo
        const SearchResult weak = search(provider, u"inter"_s).constFirst();
        QVERIFY(weak.score < 75 && !weak.firm);
    }

    // ---------- Os programas ----------

    void withoutTheApplications()
    {
        refresh();
        if (KService::serviceByDesktopName(u"pconfig"_s))
            QSKIP("O PConfig está instalado neste computador");
        Opener opener;
        QVERIFY(!opener.hasSettings() && !opener.opensSettingsSection() && !opener.opensExpression());
        QSignalSpy failed(&opener, &Opener::failed);
        opener.openSettings(u"sound"_s);
        opener.openExpression(u"2+2"_s);
        QCOMPARE(failed.count(), 2);
    }

    void withTheApplications()
    {
        const QString folder = QDir::homePath() + "/bin/"_L1;
        const auto program = [&](const QString &name) {
            write(folder + name, "#!/bin/sh\necho \"" + name.toUtf8() + "|$#|$1\" >> \"$HOME/chamadas\"\n", true);
        };
        program(u"pconfig"_s);
        program(u"pcalc"_s);
        entry(u"pconfig"_s, "Name=Configurações\nExec=" + folder.toUtf8() + "pconfig\nActions=network;\n[Desktop Action network]\nName=Rede\nExec=pconfig network\n");
        entry(u"pcalc"_s, "Name=PCalc\nExec=" + folder.toUtf8() + "pcalc\nX-Perspicio-OpenExpression=true\n");
        refresh();
        Opener opener;
        QVERIFY(opener.hasSettings() && opener.opensSettingsSection() && opener.opensExpression());
        opener.openSettings(u"sound"_s);
        QTRY_COMPARE(calls(), u"pconfig|1|sound"_s);
        // A conta chega inteira, num argumento só, e nada dela é interpretado
        opener.openExpression(u"-(2+2)*$(touch x);`id`"_s);
        QTRY_VERIFY(calls().endsWith(u"pcalc|1|--expression=-(2+2)*$(touch x);`id`"_s));
    }

    void olderVersions()
    {
        // Sem provas de que aceitam argumentos: o PConfig abre na tela inicial, e a PCalc não é oferecida
        const QString folder = QDir::homePath() + "/bin/"_L1;
        entry(u"pconfig"_s, "Name=Configurações\nExec=" + folder.toUtf8() + "pconfig\n");
        entry(u"pcalc"_s, "Name=PCalc\nExec=" + folder.toUtf8() + "pcalc\n");
        QFile::remove(QDir::homePath() + "/chamadas"_L1);
        refresh();
        Opener opener;
        QVERIFY(opener.hasSettings() && !opener.opensSettingsSection() && !opener.opensExpression());
        opener.openSettings(u"sound"_s);
        QTRY_COMPARE(calls(), u"pconfig|0|"_s);
    }

    void missingProgram()
    {
        // A entrada ficou, mas o programa não está mais lá
        QFile::remove(QDir::homePath() + "/bin/pconfig"_L1);
        QVERIFY(!Opener().hasSettings());
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
