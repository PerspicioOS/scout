// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/scout.h"

#include "app/iconprovider.h"
#include "app/windowshadow.h"
#include "providers/applicationsprovider.h"
#include "providers/calculatorprovider.h"
#include "providers/contentprovider.h"
#include "providers/filesprovider.h"
#include "providers/filtersprovider.h"
#include "providers/opener.h"
#include "providers/placesprovider.h"
#include "providers/processprovider.h"
#include "providers/recentprovider.h"
#include "providers/settingsprovider.h"
#include "providers/storeprovider.h"
#include "providers/unitsprovider.h"
#include "providers/windowprovider.h"
#include "search/filters.h"
#include "search/searchengine.h"
#include "windows/kwinwindows.h"

#include <KGlobalAccel>
#include <KSycoca>

#include <QAction>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QKeySequence>
#include <QPixmapCache>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QScreen>

#include <malloc.h>

using namespace Qt::StringLiterals;

Scout *Scout::s_instance = nullptr;

static void bench(const char *what, qint64 nanoseconds)
{
    // QByteArray::number, e não %f: o separador decimal não pode depender do idioma
    fprintf(stderr, "SCOUT_BENCH %s %s ms\n", what, QByteArray::number(double(nanoseconds) / 1e6, 'f', 2).constData());
}

std::unique_ptr<SearchEngine> Scout::defaultEngine()
{
    auto engine = std::make_unique<SearchEngine>();
    auto *opener = new Opener(engine.get());
    // Em caso de empate, vale esta ordem
    engine->addProvider(std::make_unique<CalculatorProvider>(opener));
    engine->addProvider(std::make_unique<UnitsProvider>(opener));
    engine->addProvider(std::make_unique<ApplicationsProvider>(opener));
    engine->addProvider(std::make_unique<SettingsProvider>(opener));
    engine->addProvider(std::make_unique<PlacesProvider>(opener));
    // As mesmas regras e a mesma leitura das pastas para os três
    const auto files = std::make_shared<FileAccess>();
    engine->addProvider(std::make_unique<FilesProvider>(opener, files));
    // Só com os filtros deles: na pesquisa comum não são chamados
    engine->addProvider(std::make_unique<ContentProvider>(opener, files));
    engine->addProvider(std::make_unique<RecentProvider>(opener, files));
    engine->addProvider(std::make_unique<WindowProvider>(std::make_unique<KWinWindows>()));
    engine->addProvider(std::make_unique<ProcessProvider>(opener));
    engine->addProvider(std::make_unique<StoreProvider>(opener));
    engine->addProvider(std::make_unique<FiltersProvider>(opener));
    return engine;
}

Scout::Scout(std::unique_ptr<SearchEngine> engine, QObject *parent)
    : QObject(parent)
    , m_engine(std::move(engine))
    , m_opener(std::make_unique<Opener>())
    , m_bench(qEnvironmentVariableIsSet("SCOUT_BENCH"))
{
    s_instance = this;
    connect(m_engine.get(), &SearchEngine::resultsChanged, this, [this] {
        m_model.setResults(m_engine->results());
        if (m_acceptNext && m_model.at(0).enabled && m_model.count() > 0)
            activate(0);
    });
    connect(m_engine.get(), &SearchEngine::searchingChanged, this, [this] {
        if (!m_engine->searching())
            m_acceptNext = false;
        updateStoreOffer();
        emit searchingChanged();
    });
    connect(m_engine.get(), &SearchEngine::partialChanged, this, &Scout::partialChanged);
    connect(m_engine.get(), &SearchEngine::failed, this, &Scout::notify);

    // Tema de cores ou aplicativos mudaram: os ícones são pedidos de novo
    connect(KSycoca::self(), &KSycoca::databaseChanged, this, &Scout::refreshIcons, Qt::QueuedConnection);
    qGuiApp->installEventFilter(this);

    m_trim.setSingleShot(true);
    m_trim.setInterval(m_bench ? 1500 : 15000);    // as medições não precisam esperar tanto
    connect(&m_trim, &QTimer::timeout, this, &Scout::trim);
}

Scout::~Scout()
{
    m_shadow.reset();
    delete m_window;
    m_qml.reset();
    s_instance = nullptr;
}

Scout *Scout::create(QQmlEngine *, QJSEngine *)
{
    QQmlEngine::setObjectOwnership(s_instance, QQmlEngine::CppOwnership);
    return s_instance;
}

QQuickWindow *Scout::window() const { return m_window; }

bool Scout::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ApplicationPaletteChange && watched == qGuiApp)
        QMetaObject::invokeMethod(this, &Scout::refreshIcons, Qt::QueuedConnection);
    return QObject::eventFilter(watched, event);
}

void Scout::refreshIcons()
{
    ++m_iconRevision;
    emit iconRevisionChanged();
}

bool Scout::registerObject()
{
    return QDBusConnection::sessionBus().registerObject(u"/Scout"_s, this,
                                                        QDBusConnection::ExportScriptableSlots
                                                            | QDBusConnection::ExportScriptableSignals);
}

bool Scout::registerService()
{
    return QDBusConnection::sessionBus().registerService(u"org.perspicioos.Scout"_s);
}

void Scout::registerShortcut()
{
    m_shortcut = new QAction(tr("Abrir ou fechar o Scout"), this);
    m_shortcut->setObjectName(u"toggle"_s);
    m_shortcut->setProperty("componentName", u"scout"_s);
    m_shortcut->setProperty("componentDisplayName", u"Scout"_s);
    connect(m_shortcut, &QAction::triggered, this, &Scout::toggle);
    // Só a combinação com Espaço: a tecla Meta sozinha continua com o lançador. O carregamento automático
    // do KGlobalAccel respeita a tecla que a pessoa escolheu nas configurações, inclusive nenhuma, e nunca
    // toma uma combinação que já é de outro programa.
    const QList<QKeySequence> keys{QKeySequence(Qt::META | Qt::Key_Space)};
    KGlobalAccel::self()->setDefaultShortcut(m_shortcut, keys);
    KGlobalAccel::self()->setShortcut(m_shortcut, keys);
    if (KGlobalAccel::self()->shortcut(m_shortcut).isEmpty())
        qInfo("Sem tecla de atalho: Meta+Espaço está em uso ou foi retirada nas configurações.");
}

bool Scout::preload()
{
    if (m_window)
        return true;
    if (!m_qml) {
        m_qml = std::make_unique<QQmlEngine>();
        m_qml->addImageProvider(u"scout"_s, new IconProvider);
    }
    QQmlComponent component(m_qml.get());
    component.loadFromModule("Scout", "Main");
    std::unique_ptr<QObject> object(component.create());
    auto *window = qobject_cast<QQuickWindow *>(object.get());
    if (!window) {
        qCritical("A interface não pôde ser carregada (o pacote qml6-module-perspicio-ui está instalado?)\n%s",
                  qPrintable(component.errorString()));
        return false;
    }
    object.release();
    m_window = window;
    m_shadow = std::make_unique<WindowShadow>(window);
    connect(window, &QWindow::activeChanged, this, [this] {
        // Clique em outra janela, na área de trabalho ou em outro monitor
        if (m_window && !m_window->isActive() && m_window->isVisible())
            hide();
    });
    if (m_bench) {
        connect(window, &QQuickWindow::frameSwapped, this, [this] {
            if (m_clock.isValid())
                bench("quadro", m_clock.nsecsElapsed());
            m_clock.invalidate();
        });
    }
    return true;
}

QString Scout::query() const { return m_engine->query(); }
bool Scout::searching() const { return m_engine->searching(); }
bool Scout::partial() const { return m_engine->partial(); }

void Scout::setQuery(const QString &text)
{
    if (text == m_engine->query())
        return;
    m_acceptNext = false;
    if (m_bench)
        m_clock.start();
    // A seleção volta ao primeiro antes de os resultados mudarem
    m_model.resetSelection();
    m_engine->setQuery(text);
    updateStoreOffer();
    if (m_bench)
        bench("aplicativos", m_clock.nsecsElapsed());
    emit queryChanged();
}

void Scout::activate(int row)
{
    const SearchResult result = m_model.at(row);
    if (result.key.isEmpty() || !result.enabled)
        return;
    if (!result.completion.isEmpty()) {
        m_acceptNext = false;
        emit completed(result.completion);
        return;
    }
    // Primeiro o pedido de abertura, com a janela ainda ativa: é ela que autoriza, no Wayland, o
    // aplicativo novo a receber o foco. A janela some na volta seguinte do laço de eventos.
    m_engine->activate(result);
    leave();
}

void Scout::leave()
{
    m_acceptNext = false;
    QMetaObject::invokeMethod(this, &Scout::hide, Qt::QueuedConnection);
}

void Scout::alternate()
{
    if (m_engine->activateAlternate(m_model.at(m_model.currentIndex())))
        leave();
}

void Scout::terminal()
{
    if (m_engine->activateTerminal(m_model.at(m_model.currentIndex())))
        leave();
}

// A pesquisa comum nunca consulta a loja. Quando ela não encontra nada, a barra oferece procurar lá.
void Scout::updateStoreOffer()
{
    const SearchProvider *store = m_engine->provider(u"store"_s);
    const bool offer = m_engine->filter().isEmpty() && !m_engine->searching() && m_engine->results().isEmpty()
        && m_engine->query().size() >= 2 && store && store->serves(Filters::Store);
    if (offer == m_storeOffer)
        return;
    m_storeOffer = offer;
    emit storeOfferChanged();
}

bool Scout::copy()
{
    const QString text = m_model.at(m_model.currentIndex()).copy;
    if (text.isEmpty())
        return false;
    m_opener->copy(text);
    emit copied();
    return true;
}

void Scout::accept()
{
    if (m_model.at(m_model.currentIndex()).enabled && m_model.count() > 0)
        activate(m_model.currentIndex());
    else if (m_engine->searching())
        m_acceptNext = true;    // digitou e apertou Enter antes de a resposta chegar
    else if (m_storeOffer)
        emit completed(u'@' + Filters::Store + u' ' + m_engine->query());
}

void Scout::warmUp()
{
    if (m_warm)
        return;
    m_warm = true;
    // O primeiro ícone do processo carrega o tema e o leitor de SVG, o que atrasaria a primeira tecla
    QElapsedTimer clock;
    clock.start();
    IconProvider().requestPixmap(u"theme/folder"_s, nullptr, {32, 32});
    if (m_bench)
        bench("aquecimento", clock.nsecsElapsed());
}

void Scout::toggle()
{
    if (m_shown)
        hide();
    else
        show();
}

void Scout::search(const QString &text)
{
    show();
    setQuery(text.left(256));
}

void Scout::show()
{
    if (m_shown)
        return;
    m_shown = true;
    m_trim.stop();
    if (m_bench)
        m_clock.start();
    if (!preload()) {
        m_shown = false;
        return;
    }
    m_engine->prepare();

    // O monitor em uso é o KWin quem sabe. A pergunta não bloqueia; sem resposta, vale o principal.
    const QDBusMessage question = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/KWin"_s, u"org.kde.KWin"_s,
                                                                 u"activeOutputName"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(question, 150), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        if (!m_shown || m_window->isVisible())
            return;    // fechado antes de aparecer
        const QDBusPendingReply<QString> reply = *watcher;
        QScreen *target = QGuiApplication::primaryScreen();
        if (reply.isValid()) {
            const QList<QScreen *> screens = QGuiApplication::screens();
            for (QScreen *screen : screens) {
                if (screen->name() == reply.value())
                    target = screen;
            }
        }
        openOn(target);
    });
}

void Scout::place(const QScreen *screen)
{
    const QSize size = screen ? screen->size() : QSize(1280, 720);
    // Um pouco acima do meio, com espaço para a lista crescer para baixo
    m_topMargin = qMax(24, size.height() * 22 / 100);
    m_maximumWidth = qMin(680, size.width() - 32);
    m_maximumHeight = qMin(560, size.height() - m_topMargin - 24);
    emit placed();
}

void Scout::openOn(QScreen *screen)
{
    if (screen && m_window->screen() != screen)
        m_window->setScreen(screen);
    place(screen);
    emit opened();
    m_window->show();
    m_shadow->create();
    m_window->requestActivate();
    emit visibleChanged(true);
}

void Scout::hide()
{
    if (!m_shown)
        return;
    m_shown = false;
    m_acceptNext = false;
    m_shadow->destroy();
    m_window->hide();
    // Nada do que foi digitado sobrevive ao fechamento
    m_model.resetSelection();
    m_engine->setQuery({});
    updateStoreOffer();
    emit queryChanged();
    emit visibleChanged(false);
    m_trim.start();
}

// Fechado há algum tempo: devolve ao sistema o que só a pesquisa usa
void Scout::trim()
{
    m_engine->release();
    if (m_window)
        m_window->releaseResources();
    if (m_qml) {
        m_qml->collectGarbage();
        m_qml->trimComponentCache();
    }
    QPixmapCache::clear();
    // Depois que a linha de trabalho soltar os nomes lidos
    QTimer::singleShot(6000, this, [this] {
        if (!m_shown)
            ::malloc_trim(0);
    });
}

void Scout::notify(const QString &title, const QString &reason)
{
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.freedesktop.Notifications"_s,
                                                          u"/org/freedesktop/Notifications"_s,
                                                          u"org.freedesktop.Notifications"_s, u"Notify"_s);
    message << u"Scout"_s << quint32(0) << u"scout"_s << title << reason << QStringList()
            << QVariantMap{{u"desktop-entry"_s, u"scout"_s}} << -1;
    QDBusConnection::sessionBus().send(message);
}

void Scout::quit()
{
    // QCoreApplication::quit() pede às janelas que se fechem, e a barra recusa: ela só se esconde (onClosing,
    // no Main.qml). O pedido era cancelado em silêncio depois da primeira abertura. O exit() não pergunta.
    // Na volta seguinte do laço de eventos, para a resposta do D-Bus sair antes.
    QMetaObject::invokeMethod(qApp, [] { QCoreApplication::exit(0); }, Qt::QueuedConnection);
}
