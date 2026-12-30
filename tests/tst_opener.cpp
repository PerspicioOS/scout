// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// O que chega ao Fine, ao Vox, ao Pulse e à PStore: programas de mentira registram os argumentos. Também com versões
// sem o recurso e sem os aplicativos.
#include "providers/integrations.h"
#include "providers/opener.h"

#include <KService>
#include <KSycoca>

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;

class TestOpener : public QObject
{
    Q_OBJECT

    const QString home = QDir::homePath();

    static void write(const QString &path, const QByteArray &content, bool program = false)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile::remove(path);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
        if (program)
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    void entry(const QString &id, const QByteArray &extra)
    {
        write(home + "/.local/share/applications/"_L1 + id + ".desktop"_L1,
              "[Desktop Entry]\nType=Application\nName=" + id.toUtf8() + "\nExec=" + QFile::encodeName(home) + "/bin/" + id.toUtf8() + '\n' + extra);
    }
    // As quatro entradas de uma vez: o KSycoca só confere as pastas de novo depois de 1,5 s
    void entries(const QByteArray &fine, const QByteArray &vox, const QByteArray &pulse, const QByteArray &pstore)
    {
        entry(u"fine"_s, "MimeType=inode/directory;\n" + fine);
        entry(u"vox"_s, vox);
        entry(u"pulse"_s, pulse);
        entry(u"pstore"_s, pstore);
        QTest::qWait(1600);
        KSycoca::self()->ensureCacheValid();
    }
    // Uma linha por argumento, para que nada se esconda na separação
    QStringList calls()
    {
        QFile file(home + "/chamadas"_L1);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).split(u'\n', Qt::SkipEmptyParts) : QStringList();
    }
    void forget() { QFile::remove(home + "/chamadas"_L1); }

private slots:
    void initTestCase()
    {
        // Sem os aplicativos deste computador: o teste decide o que está instalado
        QVERIFY(QDir().mkpath(home + "/sistema"_L1));
        QVERIFY(QFile::link(u"/usr/share/mime"_s, home + "/sistema/mime"_L1));
        qputenv("XDG_DATA_DIRS", QFile::encodeName(home + "/sistema"_L1));
        for (const QString &name : {u"fine"_s, u"vox"_s, u"pulse"_s, u"pstore"_s})
            write(home + "/bin/"_L1 + name, "#!/bin/sh\n{ printf '%s %s\\n' " + name.toUtf8() + " \"$#\"; for a; do printf '[%s]\\n' \"$a\"; done; } >> \"$HOME/chamadas\"\n", true);
        write(home + "/.config/mimeapps.list"_L1, "[Default Applications]\ninode/directory=fine.desktop\n");
    }

    void currentVersions()
    {
        entries("X-Perspicio-SelectFile=true\n", "X-TerminalArgDir=--working-directory=\n", "X-Perspicio-ShowProcess=true\n", "X-Perspicio-ShowApp=true\n");
        Opener opener;
        QVERIFY(opener.hasFiles() && opener.hasTerminal() && opener.hasMonitor() && opener.hasStore());
        QVERIFY(opener.showsProcess() && opener.showsStoreApp());
        // Nada do nome de uma pasta é interpretado, nem pelo KIO (%f) nem por um interpretador de comandos
        const QString folder = home + u"/Meus \"projetos\" $(touch invadido) `id`; & | 'é' %f %U ~ * \\n"_s;
        QVERIFY(QDir().mkpath(folder));
        opener.openTerminal(folder);
        QTRY_COMPARE(calls(), (QStringList{u"vox 1"_s, u"[--working-directory="_s + folder + u']'}));
        forget();
        opener.revealPath(folder + "/-contrato; rm x.txt"_L1);
        QTRY_COMPARE(calls(), (QStringList{u"fine 1"_s, u"[--select="_s + folder + "/-contrato; rm x.txt]"_L1}));
        forget();
        opener.openProcess(4321);
        QTRY_COMPARE(calls(), (QStringList{u"pulse 1"_s, u"[--process=4321]"_s}));
        forget();
        opener.openStore(u"org.blender.blender"_s);
        QTRY_COMPARE(calls(), (QStringList{u"pstore 1"_s, u"[--app=org.blender.blender]"_s}));
        forget();
        opener.openStore();
        QTRY_COMPARE(calls(), QStringList{u"pstore 0"_s});
        forget();
        QVERIFY(!QFile::exists(home + "/invadido"_L1) && !QFile::exists(u"invadido"_s));
    }

    void otherFileManager()
    {
        // Outro programa de pastas escolhido pela pessoa: o Fine não toma o lugar dele
        write(home + "/bin/outro"_L1, "#!/bin/sh\n{ printf 'outro %s\\n' \"$#\"; for a; do printf '[%s]\\n' \"$a\"; done; } >> \"$HOME/chamadas\"\n", true);
        entry(u"outro"_s, "MimeType=inode/directory;\n");
        write(home + "/.config/mimeapps.list"_L1, "[Default Applications]\ninode/directory=outro.desktop\n");
        QTest::qWait(1600);
        KSycoca::self()->ensureCacheValid();
        forget();
        QVERIFY(QDir().mkpath(home + "/Pasta"_L1));
        Opener().revealPath(home + "/Pasta/arquivo.txt"_L1);
        Opener opener;
        opener.revealPath(home + "/Pasta/arquivo.txt"_L1);
        QTRY_VERIFY(!calls().isEmpty());
        QTest::qWait(200);
        QVERIFY(calls().constFirst().startsWith("outro"_L1) && !calls().contains(u"fine 1"_s));
        write(home + "/.config/mimeapps.list"_L1, "[Default Applications]\ninode/directory=fine.desktop\n");
    }

    void olderVersions()
    {
        // Sem a declaração, nenhum argumento que o aplicativo recusaria: abre na tela inicial
        entry(u"fine"_s, "MimeType=inode/directory;\n");
        write(home + "/.local/share/applications/fine.desktop"_L1, "[Desktop Entry]\nType=Application\nName=fine\nMimeType=inode/directory;\nExec=" + QFile::encodeName(home) + "/bin/fine %U\n");
        entry(u"vox"_s, "X-TerminalArgDir=--workdir\n");    // com a opção e a pasta separadas
        entry(u"pulse"_s, {});
        entry(u"pstore"_s, {});
        QTest::qWait(1600);
        KSycoca::self()->ensureCacheValid();
        forget();
        Opener opener;
        QVERIFY(opener.hasMonitor() && !opener.showsProcess() && opener.hasStore() && !opener.showsStoreApp());
        opener.openProcess(4321);
        QTRY_COMPARE(calls(), QStringList{u"pulse 0"_s});
        forget();
        opener.openStore(u"org.blender.blender"_s);
        QTRY_COMPARE(calls(), QStringList{u"pstore 0"_s});
        forget();
        opener.openTerminal(home);
        QTRY_COMPARE(calls(), (QStringList{u"vox 2"_s, u"[--workdir]"_s, u'[' + home + u']'}));
        forget();
        opener.revealPath(home + "/Pasta/arquivo.txt"_L1);
        QTRY_COMPARE(calls().size(), 2);    // a pasta, sem a seleção
        QCOMPARE(calls().at(0), u"fine 1"_s);
        QVERIFY2(calls().at(1).endsWith("/Pasta]"_L1), qPrintable(calls().at(1)));
        // Um Vox que não declara como recebe a pasta: a integração fica desligada
        entry(u"vox"_s, "X-TerminalArgDir=pasta\n");
        QTest::qWait(1600);
        KSycoca::self()->ensureCacheValid();
        QVERIFY(!opener.hasTerminal());
    }

    // O documento na página ou na linha, só no PPDF e no PText que declaram e são o programa padrão
    void atThePlace()
    {
        for (const QString &name : {u"ppdf"_s, u"ptext"_s})
            write(home + "/bin/"_L1 + name, "#!/bin/sh\n{ printf '%s %s\\n' " + name.toUtf8() + " \"$#\"; for a; do printf '[%s]\\n' \"$a\"; done; } >> \"$HOME/chamadas\"\n", true);
        entry(u"ppdf"_s, "MimeType=application/pdf;\nX-Perspicio-OpenPage=true\n");
        entry(u"ptext"_s, "MimeType=text/plain;\nX-Perspicio-OpenLine=true\n");
        write(home + "/.config/mimeapps.list"_L1, "[Default Applications]\ninode/directory=fine.desktop\napplication/pdf=ppdf.desktop\ntext/plain=ptext.desktop\n");
        QTest::qWait(1600);
        KSycoca::self()->ensureCacheValid();
        forget();
        const QString pdf = home + u"/Relatório; $(x).pdf"_s, text = home + "/notas.txt"_L1;
        write(pdf, "%PDF-1.4\n");
        write(text, "nada\n");
        Opener opener;
        opener.openPathAt(pdf, 3, 0);
        QTRY_COMPARE(calls(), (QStringList{u"ppdf 2"_s, u"[--page=3]"_s, u'[' + pdf + u']'}));
        forget();
        opener.openPathAt(text, 0, 12);
        QTRY_COMPARE(calls(), (QStringList{u"ptext 2"_s, u"[--line=12]"_s, u'[' + text + u']'}));
        forget();
        // Versão antiga: só o documento
        write(home + "/.local/share/applications/ppdf.desktop"_L1, "[Desktop Entry]\nType=Application\nName=ppdf\nMimeType=application/pdf;\nExec=" + QFile::encodeName(home) + "/bin/ppdf %f\n");
        QTest::qWait(1600);
        KSycoca::self()->ensureCacheValid();
        opener.openPathAt(pdf, 3, 0);
        QTRY_COMPARE(calls(), (QStringList{u"ppdf 1"_s, u'[' + pdf + u']'}));
        forget();
    }

    // Uma leitura por aplicativo, refeita quando a instalação muda com o Scout aberto
    void capabilitiesAreCached()
    {
        entries({}, {}, "X-Perspicio-ShowProcess=true\n", {});
        Integrations apps;
        QVERIFY(apps.can(u"pulse"_s, Integrations::ShowProcess) && !apps.can(u"pstore"_s, Integrations::ShowApp));
        for (int i = 0; i < 50; ++i)
            QVERIFY(apps.installed(u"pulse"_s) && apps.installed(u"pstore"_s));
        QCOMPARE(apps.readings(), 2);
        entries({}, "X-TerminalArgDir=; rm -rf\n", {}, "X-Perspicio-ShowApp=true\n");
        QTRY_VERIFY(apps.can(u"pstore"_s, Integrations::ShowApp));
        QVERIFY(!apps.can(u"pulse"_s, Integrations::ShowProcess));
        QVERIFY(apps.installed(u"vox"_s) && apps.find(u"vox"_s).folderOption.isEmpty());
        QVERIFY(!apps.installed(u"inexistente"_s));
    }

    void missingApplications()
    {
        QVERIFY(QDir(home + "/.local/share/applications"_L1).removeRecursively());
        QVERIFY(QDir().mkpath(home + "/.local/share/applications"_L1));
        QTest::qWait(1600);
        KSycoca::self()->ensureCacheValid();
        Opener opener;
        QVERIFY(!opener.hasFiles() && !opener.hasTerminal() && !opener.hasMonitor() && !opener.hasStore());
        QVERIFY(!opener.showsProcess() && !opener.showsStoreApp());
        QSignalSpy failed(&opener, &Opener::failed);
        opener.openTerminal(home);
        opener.openProcess(1);
        opener.openStore(u"x"_s);
        QCOMPARE(failed.count(), 3);
        // A entrada ficou, mas o programa sumiu
        entries({}, "X-TerminalArgDir=--working-directory=\n", {}, {});
        QVERIFY(opener.hasTerminal());
        QFile::remove(home + "/bin/vox"_L1);
        QVERIFY(!opener.hasTerminal());
    }
};

QTEST_GUILESS_MAIN(TestOpener)
#include "tst_opener.moc"
