// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// A pasta de leitores do Scout (src/png): os ícones saem iguais, e nenhum outro codec é carregado.
#include <QBuffer>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QTest>

using namespace Qt::StringLiterals;

class TestIcons : public QObject
{
    Q_OBJECT

    // Um quadrado de 20 px numa imagem transparente de 40 × 30. Dados prontos: gravar com o QImageWriter carregaria
    // os codecs que o teste quer ver de fora.
    static QByteArray encoded(const QByteArray &format)
    {
        if (format == "png") {
            return QByteArray::fromBase64(
            "iVBORw0KGgoAAAANSUhEUgAAACgAAAAeCAYAAABe3VzdAAAAMklEQVR42u3OMQ0AQAjAQJQgDMXv6tEAYbwm3S9C0ryX9S8HBAQE"
            "BAQEBAQEBASUtKsBBzOCniPm4PcAAAAASUVORK5CYII=");
        }
        QByteArray data = "/* XPM */\nstatic char *t[] = {\n\"40 30 2 1\",\n\"  c None\",\n\"# c #C81E5A\"";
        for (int y = 0; y < 30; ++y)
            data += ",\n\"" + (y >= 5 && y < 25 ? QByteArray(5, ' ') + QByteArray(20, '#') + QByteArray(15, ' ') : QByteArray(40, ' ')) + '"';
        return data + "\n};\n";
    }
    static QByteArrayList codecs()
    {
        QFile maps(u"/proc/self/maps"_s);
        QByteArrayList found;
        if (maps.open(QIODevice::ReadOnly)) {
            const QByteArrayList lines = maps.readAll().split('\n');
            for (const QByteArray &line : lines) {
                if (line.contains("/imageformats/") && !line.contains("libqsvg") && !line.contains("scout-png"))
                    found.append(line.mid(line.lastIndexOf('/') + 1));
            }
        }
        return found;
    }

private slots:
    void bitmaps_data()
    {
        QTest::addColumn<QByteArray>("format");
        QTest::newRow("png") << QByteArray("png");
        QTest::newRow("xpm") << QByteArray("xpm");
    }
    void bitmaps()
    {
        QFETCH(QByteArray, format);
        QByteArray data = encoded(format);
        QVERIFY(!data.isEmpty());
        QBuffer own(&data), direct(&data);
        QImageReader expected(&direct, format);
        expected.setAutoDetectImageFormat(false);    // só o leitor embutido no Qt
        QImageReader reader(&own);                   // sem dizer o formato, como o KIconThemes
        QVERIFY(reader.canRead());
        QCOMPARE(reader.size(), QSize(40, 30));
        const QImage image = reader.read();
        QVERIFY(!image.isNull());
        QCOMPARE(image.pixelColor(10, 10), QColor(200, 30, 90));
        QCOMPARE(image.pixelColor(30, 10).alpha(), 0);
        QCOMPARE(image, expected.read());
        QCOMPARE(codecs(), QByteArrayList());
    }

    void vectors()
    {
        QByteArray data = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\"><rect width=\"16\" height=\"16\"/></svg>";
        QBuffer buffer(&data);
        QImageReader reader;
        reader.setDevice(&buffer);
        reader.setFormat("svg");
        QVERIFY(reader.canRead());
        QVERIFY(!reader.read().isNull());
        QCOMPARE(codecs(), QByteArrayList());
    }

    void damaged()
    {
        QByteArray data = encoded("png").first(60);
        QBuffer buffer(&data);
        QImageReader reader(&buffer);
        QImage image;
        reader.read(&image);    // não cai
        QByteArray empty;
        QBuffer nothing(&empty);
        QVERIFY(!QImageReader(&nothing).canRead());
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication::addLibraryPath(QStringLiteral(SCOUT_TEST_READERS));    // antes do aplicativo, como no main.cpp
    QGuiApplication app(argc, argv);
    TestIcons test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_icons.moc"
