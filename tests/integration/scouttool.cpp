// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Ferramenta do teste de integração, com a mesma ideia da shelltool da Perspicio Shell:
//   scouttool window <identificador> <título> [arquivo]   abre uma janela de teste
//   scouttool clipboard <arquivo>                         grava nele o texto da área de transferência
//   scouttool input     lê da entrada padrão: move X Y | click | key CODIGO | down CODIGO | up CODIGO | wait MS
//   scouttool shot <arquivo.png>                          fotografa a tela inteira, pelo KWin
// As permissões do KWin vêm só dos arquivos .desktop temporários do teste.
#include <KWayland/Client/connection_thread.h>
#include <KWayland/Client/fakeinput.h>
#include <KWayland/Client/registry.h>

#include <QClipboard>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusUnixFileDescriptor>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QRasterWindow>
#include <QTextStream>
#include <QThread>
#include <QTimer>

#include <linux/input-event-codes.h>
#include <unistd.h>

using namespace KWayland::Client;

class TestWindow : public QRasterWindow
{
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        QLinearGradient sky(0, 0, width(), height());
        sky.setColorAt(0, QColor("#2b5fc7"));
        sky.setColorAt(0.5, QColor("#c65f9a"));
        sky.setColorAt(1, QColor("#f3a659"));
        p.fillRect(QRect(QPoint(), size()), sky);
        p.setPen(Qt::white);
        for (int y = 24; y < height(); y += 22)
            p.drawText(20, y, title() + QStringLiteral("  texto de fundo para conferir o desfoque  ").repeated(8));
    }
};

static int input()
{
    ConnectionThread *connection = ConnectionThread::fromApplication(qApp);
    Registry registry;
    FakeInput *fake = nullptr;
    QObject::connect(&registry, &Registry::fakeInputAnnounced, qApp, [&](quint32 name, quint32 version) {
        fake = registry.createFakeInput(name, version, qApp);
    });
    QEventLoop announced;
    QObject::connect(&registry, &Registry::interfacesAnnounced, &announced, &QEventLoop::quit);
    registry.create(connection);
    registry.setup();
    announced.exec();
    if (!fake) {
        QTextStream(stderr) << "o KWin não liberou a entrada simulada\n";
        return 1;
    }
    fake->authenticate(QStringLiteral("scouttool"), QStringLiteral("teste"));
    const auto settle = [&](int ms) { connection->roundtrip(); QThread::msleep(ms); };
    QTextStream in(stdin), out(stdout);
    out << "ok" << Qt::endl;
    QString line;
    while (in.readLineInto(&line)) {
        const QStringList args = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (int i = 0; i < args.size(); ++i) {
            const QString &command = args.at(i);
            const auto next = [&] { return args.value(++i).toDouble(); };
            if (command == QLatin1String("move")) {
                const double x = next(), y = next();
                fake->requestPointerMoveAbsolute(QPointF(x, y));
            } else if (command == QLatin1String("click")) {
                fake->requestPointerButtonClick(quint32(BTN_LEFT));
            } else if (command == QLatin1String("key")) {
                const quint32 code = quint32(next());
                fake->requestKeyboardKeyPress(code);
                settle(8);
                fake->requestKeyboardKeyRelease(code);
            } else if (command == QLatin1String("down")) {
                fake->requestKeyboardKeyPress(quint32(next()));
            } else if (command == QLatin1String("up")) {
                fake->requestKeyboardKeyRelease(quint32(next()));
            } else if (command == QLatin1String("wait")) {
                settle(int(next()));
            }
            settle(12);
        }
        out << "ok" << Qt::endl;
    }
    return 0;
}

static int shot(const QString &file)
{
    int pipes[2];
    if (::pipe(pipes) != 0)
        return 1;
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"), QStringLiteral("/org/kde/KWin/ScreenShot2"),
        QStringLiteral("org.kde.KWin.ScreenShot2"), QStringLiteral("CaptureWorkspace"));
    call << QVariantMap{{QStringLiteral("native-resolution"), true}}
         << QVariant::fromValue(QDBusUnixFileDescriptor(pipes[1]));
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call);
    call = QDBusMessage();
    ::close(pipes[1]);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        QTextStream(stderr) << reply.errorMessage() << "\n";
        return 1;
    }
    const QVariantMap info = qdbus_cast<QVariantMap>(reply.arguments().constFirst());
    QFile pipe;
    if (!pipe.open(pipes[0], QIODevice::ReadOnly, QFileDevice::AutoCloseHandle))
        return 1;
    const QByteArray data = pipe.readAll();
    const QImage image(reinterpret_cast<const uchar *>(data.constData()), info.value(QStringLiteral("width")).toInt(),
                       info.value(QStringLiteral("height")).toInt(), info.value(QStringLiteral("stride")).toInt(),
                       QImage::Format(info.value(QStringLiteral("format")).toUInt()));
    return image.save(file) ? 0 : 1;
}

// No Wayland só a janela ativa lê a área de transferência
static int clipboard(const QString &path)
{
    TestWindow window;
    window.setTitle(QStringLiteral("Colar"));
    window.resize(300, 200);
    window.show();
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &window, [&] {
        const QString text = QGuiApplication::clipboard()->text();
        QFile file(path);
        if (window.isActive() && !text.isEmpty() && file.open(QIODevice::WriteOnly)) {
            file.write(text.toUtf8());
            file.close();
            qApp->quit();
        }
    });
    poll.start(100);
    QTimer::singleShot(4000, qApp, [] { QCoreApplication::exit(1); });
    return qApp->exec();
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    const QStringList args = app.arguments().mid(1);
    if (args.value(0) == QLatin1String("input"))
        return input();
    if (args.value(0) == QLatin1String("shot"))
        return shot(args.value(1));
    if (args.value(0) == QLatin1String("clipboard"))
        return clipboard(args.value(1));
    if (args.value(0) != QLatin1String("window"))
        return 2;
    QGuiApplication::setDesktopFileName(args.value(1));
    TestWindow window;
    // Com um arquivo, o título mostra o que foi aberto: é assim que o teste confere as associações
    window.setTitle(args.size() > 3 ? args.value(2) + QLatin1Char(' ') + args.value(3) : args.value(2));
    window.resize(1000, 640);
    window.show();
    return app.exec();
}
