// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/installation.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

// Como o apt faz: o arquivo novo é escrito ao lado e toma o lugar do antigo de uma vez
class TestInstallation : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> folder;
    QString program;
    QFile running;    // o processo aberto segura o próprio arquivo, e o disco não reaproveita o número (inode) dele

    void write(const QString &path, int code)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("#!/bin/sh\nexit " + QByteArray::number(code) + "\n");
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    void install(int code)
    {
        write(program + ".dpkg-new"_L1, code);
        QCOMPARE(::rename(QFile::encodeName(program + ".dpkg-new"_L1).constData(), QFile::encodeName(program).constData()), 0);
    }

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        program = folder->filePath(u"scout"_s);
        write(program, 0);
        running.close();
        running.setFileName(program);
        QVERIFY(running.open(QIODevice::ReadOnly));
    }

    void removed()
    {
        Installation installation(program, 100);
        QSignalSpy removed(&installation, &Installation::removed), replaced(&installation, &Installation::replaced);
        QVERIFY(QFile::remove(program));
        QTRY_COMPARE(removed.count(), 1);
        QCOMPARE(replaced.count(), 0);
    }

    void updated()
    {
        Installation installation(program, 100);
        QSignalSpy removed(&installation, &Installation::removed), replaced(&installation, &Installation::replaced);
        install(0);
        QTRY_COMPARE(replaced.count(), 1);
        QCOMPARE(removed.count(), 0);
    }

    void removedAndInstalledAgain()
    {
        // Entre uma coisa e outra, o Scout não some
        Installation installation(program, 300);
        QSignalSpy removed(&installation, &Installation::removed), replaced(&installation, &Installation::replaced);
        QVERIFY(QFile::remove(program));
        QTest::qWait(50);
        install(0);
        QTRY_COMPARE(replaced.count(), 1);
        QCOMPARE(removed.count(), 0);
    }

    void brokenUpdate()
    {
        // O programa novo ainda não abre: espera, e só troca quando ele funcionar
        Installation installation(program, 100);
        QSignalSpy replaced(&installation, &Installation::replaced);
        install(1);
        QTest::qWait(400);
        QCOMPARE(replaced.count(), 0);
        install(0);
        QTRY_COMPARE(replaced.count(), 1);
    }

    void untouched()
    {
        Installation installation(program, 50);
        QSignalSpy removed(&installation, &Installation::removed), replaced(&installation, &Installation::replaced);
        QFile(program).setPermissions(QFile::ReadOwner | QFile::ExeOwner);
        QTest::qWait(300);
        QCOMPARE(removed.count() + replaced.count(), 0);
        QVERIFY(QFile::remove(program));    // e continua atento
        QTRY_COMPARE(removed.count(), 1);
    }
};

QTEST_GUILESS_MAIN(TestInstallation)
#include "tst_installation.moc"
