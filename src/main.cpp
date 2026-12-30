// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/installation.h"
#include "app/scout.h"
#include "search/searchengine.h"

#include <KWindowEffects>

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPixmapCache>
#include <QQmlExtensionPlugin>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QTextStream>

#include <malloc.h>
#include <poll.h>
#include <signal.h>
#include <sys/pidfd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

Q_IMPORT_QML_PLUGIN(ScoutPlugin)

namespace {

int fail(const QString &message)
{
    QTextStream(stderr) << "scout: " << message << "\n";
    return 1;
}

// Pede algo ao Scout desta sessão. Se ele não estiver aberto, o D-Bus o inicia (quando está instalado), a não
// ser que o pedido seja para fechar.
bool ask(QDBusConnection bus, const QString &method, const QVariantList &arguments = {}, bool start = true)
{
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.perspicioos.Scout"_s, u"/Scout"_s,
                                                          u"org.perspicioos.Scout"_s, method);
    message.setArguments(arguments);
    message.setAutoStartService(start);
    return bus.call(message, QDBus::Block, start ? 10000 : 3000).type() == QDBusMessage::ReplyMessage;
}

// O processo terminou dentro do prazo?
bool ended(int process, int milliseconds)
{
    pollfd wait{process, POLLIN, 0};
    return ::poll(&wait, 1, milliseconds) > 0;
}

// Só responde que encerrou depois de ver o processo terminar. O pidfd aponta para aquele processo, e não para
// um número: outro programa que receba o mesmo PID nunca é atingido.
int quitResident(QDBusConnection bus)
{
    const QString name = u"org.perspicioos.Scout"_s;
    const QDBusReply<uint> pid = bus.interface()->servicePid(name);
    if (!pid.isValid())
        return 0;    // saiu neste instante
    const int process = ::pidfd_open(pid_t(pid.value()), 0);
    if (process < 0)
        return errno == ESRCH ? 0 : fail(u"não foi possível acompanhar o processo %1"_s.arg(pid.value()));
    const auto close = qScopeGuard([process] { ::close(process); });
    ask(bus, u"quit"_s, {}, false);
    // Sem resposta, ou se for a 0.1.x, que ignorava o pedido depois da primeira abertura: sinal de término
    if (!ended(process, 3000) && (::pidfd_send_signal(process, SIGTERM, nullptr, 0) != 0 || !ended(process, 2000)))
        return fail(u"o processo %1 não encerrou"_s.arg(pid.value()));
    if (bus.interface()->isServiceRegistered(name))
        return fail(u"encerrado, mas outro programa o abriu de novo"_s);
    return 0;
}

struct Start {
    bool resident = false;    // este processo vira o Scout da sessão
    QString method;           // o que fazer assim que ele abrir
    QStringList arguments;
    int code = 0;
};

// Tudo o que não precisa de interface: --help, --version e os pedidos ao Scout que já está aberto
Start commandLine(int argc, char *argv[])
{
    QCoreApplication core(argc, argv);
    core.setApplicationName(u"scout"_s);
    core.setApplicationVersion(QStringLiteral(SCOUT_VERSION));
    QCommandLineParser parser;
    parser.setApplicationDescription(u"Scout - busca universal do Perspicio OS.\n"
                                     "Sem opções, abre a barra de pesquisa. Atalho: Meta + Espaço."_s);
    const QCommandLineOption help({u"h"_s, u"help"_s}, u"Mostra esta ajuda e sai."_s);
    const QCommandLineOption version({u"v"_s, u"version"_s}, u"Mostra a versão e sai."_s);
    const QCommandLineOption background(u"background"_s, u"Inicia em segundo plano, sem abrir a barra."_s);
    const QCommandLineOption toggle(u"toggle"_s, u"Abre a barra ou, se estiver aberta, fecha."_s);
    const QCommandLineOption hide(u"hide"_s, u"Fecha a barra."_s);
    const QCommandLineOption search(u"search"_s, u"Abre a barra já com um texto pesquisado."_s, u"texto"_s);
    const QCommandLineOption quit(u"quit"_s, u"Encerra o Scout desta sessão."_s);
    parser.addOptions({help, version, background, toggle, hide, search, quit});
    if (!parser.parse(core.arguments()) || !parser.positionalArguments().isEmpty()) {
        fail((parser.positionalArguments().isEmpty()
                  ? parser.errorText()
                  : u"argumento desconhecido: %1"_s.arg(parser.positionalArguments().constFirst()))
             + u"\nUse scout --help para ver as opções."_s);
        return {false, {}, {}, 2};
    }
    if (parser.isSet(help)) {
        QTextStream(stdout) << parser.helpText();
        return {};
    }
    if (parser.isSet(version)) {
        QTextStream(stdout) << "scout " SCOUT_VERSION "\n";
        return {};
    }
    if (::geteuid() == 0)
        return {false, {}, {}, fail(u"não deve ser aberto como administrador (root)"_s)};

    // Conexão só desta etapa. A sessionBus() começa com a entrega de mensagens desligada e só a liga no laço
    // de eventos: usada aqui e depois no programa residente, ele ficaria surdo aos pedidos do D-Bus.
    const auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"scout-cli"_s);
    const auto disconnect = qScopeGuard([] { QDBusConnection::disconnectFromBus(u"scout-cli"_s); });
    if (!bus.isConnected() || !bus.interface())
        return {false, {}, {}, fail(u"o barramento D-Bus da sessão não está disponível"_s)};
    const bool running = bus.interface()->isServiceRegistered(u"org.perspicioos.Scout"_s);

    if (parser.isSet(background))
        return {!running, {}, {}, 0};    // uma instância por sessão: se já existe, não há nada a fazer
    if (parser.isSet(quit))
        return {false, {}, {}, running ? quitResident(bus) : 0};
    if (parser.isSet(hide))
        return {false, {}, {}, !running || ask(bus, u"hide"_s, {}, false) ? 0 : fail(u"o Scout não respondeu"_s)};
    const QString method = parser.isSet(search) ? u"search"_s : parser.isSet(toggle) ? u"toggle"_s : u"show"_s;
    const QStringList arguments = parser.isSet(search) ? QStringList{parser.value(search)} : QStringList();
    if (ask(bus, method, arguments.isEmpty() ? QVariantList() : QVariantList{arguments.constFirst()}))
        return {};
    return {true, method, arguments, 0};    // sem ativação por D-Bus (rodando da pasta de compilação)
}

} // namespace

int main(int argc, char *argv[])
{
    const Start start = commandLine(argc, argv);
    if (!start.resident)
        return start.code;

    // O Scout fica aberto o dia todo: menos áreas de memória e devolução do que não está em uso
    ::mallopt(M_ARENA_MAX, 2);
    ::mallopt(M_TRIM_THRESHOLD, 128 * 1024);

    // Desenho pelo processador, como na Perspicio Shell: a janela é pequena, o desfoque e a sombra são do
    // KWin, e o driver de vídeo sozinho custaria mais memória do que o programa inteiro.
    // Para comparar: QT_QUICK_BACKEND=rhi scout --background
    const bool software = !qEnvironmentVariableIsSet("QT_QUICK_BACKEND");
    if (software) {
        QQuickWindow::setSceneGraphBackend(u"software"_s);
        qputenv("QT_WAYLAND_DISABLE_HW_INTEGRATION", "1");
    }
    // A barra é uma superfície "layer-shell", que só existe no Wayland ("offscreen" é dos testes)
    const bool offscreen = qgetenv("QT_QPA_PLATFORM") == "offscreen";
    if (!offscreen)
        qputenv("QT_QPA_PLATFORM", "wayland");

    // Ao ler um ícone, o Qt pergunta a cada codec instalado, em ordem, se sabe abri-lo: HEIF, AVIF, EXR, RAW... Uns
    // 7 MiB para nada. Com os de SVG e PNG na frente (src/png), ele para no primeiro. Precisa vir antes do
    // QGuiApplication, que já monta a lista.
    const QString own = QFileInfo(QFileInfo(u"/proc/self/exe"_s).symLinkTarget()).path();
    for (const QString &folder : {own, QStringLiteral(SCOUT_PLUGIN_DIR)}) {
        if (QFile::exists(folder + "/qt/imageformats"_L1)) {
            QCoreApplication::addLibraryPath(folder + "/qt"_L1);
            break;
        }
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName(u"scout"_s);
    app.setApplicationDisplayName(u"Scout"_s);
    app.setApplicationVersion(QStringLiteral(SCOUT_VERSION));
    QGuiApplication::setDesktopFileName(u"scout"_s);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle(u"Basic"_s);
    QPixmapCache::setCacheLimit(2048);    // KiB

    // Valeram só para o Scout: os aplicativos abertos por ele não podem herdar estas escolhas
    if (!offscreen)
        qunsetenv("QT_QPA_PLATFORM");
    if (software)
        qunsetenv("QT_WAYLAND_DISABLE_HW_INTEGRATION");

    // A primeira resposta do KF6 sobre o desfoque é sempre "não": ela só prepara a pergunta ao KWin
    KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);

    Scout scout(Scout::defaultEngine());
    if (!scout.registerObject())
        return fail(u"não foi possível registrar /Scout no D-Bus"_s);
    if (!scout.registerService()) {
        // Outro Scout abriu neste instante: o pedido vai para ele
        if (!start.method.isEmpty())
            ask(QDBusConnection::sessionBus(), start.method, start.arguments.isEmpty() ? QVariantList() : QVariantList{start.arguments.constFirst()});
        return 0;
    }
    scout.registerShortcut();
    if (start.method == "search"_L1)
        scout.search(start.arguments.value(0));
    else if (!start.method.isEmpty())
        scout.show();

    Installation installation(QCoreApplication::applicationFilePath());
    QObject::connect(&installation, &Installation::removed, &scout, &Scout::quit);
    QObject::connect(&installation, &Installation::replaced, &scout, [&] {
        // Com a barra aberta, espera ela fechar. Trocar o programa sem trocar de processo mantém o que o
        // systemd sabe dele, e o nome no D-Bus é solto antes para o programa novo poder tomá-lo.
        const auto restart = [&installation] {
            const QByteArray program = QFile::encodeName(installation.program());
            QDBusConnection::sessionBus().unregisterService(u"org.perspicioos.Scout"_s);
            ::execl(program.constData(), program.constData(), "--background", nullptr);
            QCoreApplication::exit(fail(u"não foi possível abrir a versão nova"_s));
        };
        if (scout.isVisible())
            QObject::connect(&scout, &Scout::visibleChanged, &scout, restart, Qt::QueuedConnection);
        else
            restart();
    });
    return app.exec();
}
