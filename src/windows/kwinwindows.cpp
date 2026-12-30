// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "windows/kwinwindows.h"

#include "plasma-virtual-desktop-client-protocol.h"
#include "plasma-window-management-client-protocol.h"

#include <QGuiApplication>

#include <wayland-client.h>

#include <cerrno>

using namespace Qt::StringLiterals;

namespace {
constexpr int Patience = 1500;    // ms até desistir de um compositor que não responde
constexpr quint32 ManagerVersion = 16;    // o que é usado aqui; versões mais novas do KWin aceitam
constexpr quint32 MinimumVersion = 12;    // a partir dela, as janelas têm identificador estável
}

struct KWinWindows::Listener {
    static KWinWindows *self(void *data) { return static_cast<KWinWindows *>(data); }
    static Tracked *window(void *data) { return static_cast<Tracked *>(data); }

    // ---------- Registro ----------
    static void global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
    {
        KWinWindows *that = self(data);
        if (!that->m_manager && version >= MinimumVersion && !qstrcmp(interface, org_kde_plasma_window_management_interface.name)) {
            that->m_manager = static_cast<org_kde_plasma_window_management *>(
                wl_registry_bind(registry, name, &org_kde_plasma_window_management_interface, qMin(version, ManagerVersion)));
            org_kde_plasma_window_management_add_listener(that->m_manager, &manager, that);
        } else if (!that->m_desktopManager && !qstrcmp(interface, org_kde_plasma_virtual_desktop_management_interface.name)) {
            that->m_desktopManager = static_cast<org_kde_plasma_virtual_desktop_management *>(
                wl_registry_bind(registry, name, &org_kde_plasma_virtual_desktop_management_interface, 1));
            org_kde_plasma_virtual_desktop_management_add_listener(that->m_desktopManager, &desktopManager, that);
        }
    }
    static void globalGone(void *, wl_registry *, uint32_t) {}
    static constexpr wl_registry_listener registry{global, globalGone};

    static void done(void *data, wl_callback *callback, uint32_t)
    {
        wl_callback_destroy(callback);
        self(data)->m_callback = nullptr;
        self(data)->synced();
    }
    static constexpr wl_callback_listener callback{done};

    // ---------- Janelas ----------
    static void add(KWinWindows *that, const char *uuid)
    {
        const QString id = QString::fromUtf8(uuid);
        if (id.isEmpty() || that->m_windows.contains(id))
            return;
        auto *tracked = new Tracked{that, org_kde_plasma_window_management_get_window_by_uuid(that->m_manager, uuid), {}, 0, {}};
        tracked->window.id = id;
        that->m_windows.insert(id, tracked);
        org_kde_plasma_window_add_listener(tracked->proxy, &windowEvents, tracked);
    }
    static void showDesktop(void *, org_kde_plasma_window_management *, uint32_t) {}
    static void added(void *, org_kde_plasma_window_management *, uint32_t) {}
    static void stacking(void *, org_kde_plasma_window_management *, wl_array *) {}
    static void stackingUuid(void *data, org_kde_plasma_window_management *, const char *uuids)
    {
        self(data)->m_order = QString::fromUtf8(uuids).split(u';', Qt::SkipEmptyParts);
        // Na versão 12 a lista é o único aviso que traz os identificadores
        if (org_kde_plasma_window_management_get_version(self(data)->m_manager) < 13) {
            for (const QString &id : std::as_const(self(data)->m_order))
                add(self(data), id.toUtf8().constData());
        }
    }
    static void addedUuid(void *data, org_kde_plasma_window_management *, uint32_t, const char *uuid) { add(self(data), uuid); }
    static void stacking2(void *, org_kde_plasma_window_management *) {}
    static constexpr org_kde_plasma_window_management_listener manager{showDesktop, added, stacking, stackingUuid, addedUuid, stacking2};

    static void title(void *data, org_kde_plasma_window *, const char *text) { window(data)->window.title = QString::fromUtf8(text); }
    static void app(void *data, org_kde_plasma_window *, const char *text) { window(data)->window.app = QString::fromUtf8(text); }
    static void state(void *data, org_kde_plasma_window *, uint32_t flags) { window(data)->flags = flags; }
    static void oldDesktop(void *, org_kde_plasma_window *, int32_t) {}
    static void themedIcon(void *data, org_kde_plasma_window *, const char *text) { window(data)->window.icon = QString::fromUtf8(text); }
    static void unmapped(void *data, org_kde_plasma_window *proxy)
    {
        Tracked *gone = window(data);
        gone->owner->m_windows.remove(gone->window.id);
        org_kde_plasma_window_destroy(proxy);
        delete gone;
    }
    static void initial(void *, org_kde_plasma_window *) {}
    static void parent(void *, org_kde_plasma_window *, org_kde_plasma_window *) {}
    static void geometry(void *, org_kde_plasma_window *, int32_t, int32_t, uint32_t, uint32_t) {}
    static void icon(void *, org_kde_plasma_window *) {}
    static void pid(void *data, org_kde_plasma_window *, uint32_t value) { window(data)->window.pid = value; }
    static void entered(void *data, org_kde_plasma_window *, const char *id) { window(data)->desktops.append(QString::fromUtf8(id)); }
    static void left(void *data, org_kde_plasma_window *, const char *id) { window(data)->desktops.removeAll(QString::fromUtf8(id)); }
    static void menu(void *, org_kde_plasma_window *, const char *, const char *) {}
    static void activity(void *, org_kde_plasma_window *, const char *) {}
    static void resource(void *, org_kde_plasma_window *, const char *) {}
    static void clientGeometry(void *, org_kde_plasma_window *, int32_t, int32_t, uint32_t, uint32_t) {}
    static constexpr org_kde_plasma_window_listener windowEvents{title, app, state, oldDesktop, themedIcon, unmapped, initial, parent,
        geometry, icon, pid, entered, left, menu, activity, activity, resource, clientGeometry};

    // ---------- Áreas de trabalho ----------
    static void desktopAdded(void *data, org_kde_plasma_virtual_desktop_management *manager, const char *text, uint32_t)
    {
        KWinWindows *that = self(data);
        const QString id = QString::fromUtf8(text);
        if (that->m_desktops.contains(id))
            return;
        auto *desktop = new Desktop{that, org_kde_plasma_virtual_desktop_management_get_virtual_desktop(manager, text), {}};
        that->m_desktops.insert(id, desktop);
        org_kde_plasma_virtual_desktop_add_listener(desktop->proxy, &desktopEvents, desktop);
    }
    static void desktopGone(void *data, org_kde_plasma_virtual_desktop_management *, const char *text)
    {
        if (Desktop *desktop = self(data)->m_desktops.take(QString::fromUtf8(text))) {
            org_kde_plasma_virtual_desktop_destroy(desktop->proxy);
            delete desktop;
        }
    }
    static void desktopsDone(void *, org_kde_plasma_virtual_desktop_management *) {}
    static void desktopRows(void *, org_kde_plasma_virtual_desktop_management *, uint32_t) {}
    static constexpr org_kde_plasma_virtual_desktop_management_listener desktopManager{desktopAdded, desktopGone, desktopsDone, desktopRows};

    static void desktopText(void *, org_kde_plasma_virtual_desktop *, const char *) {}
    static void desktopName(void *data, org_kde_plasma_virtual_desktop *, const char *text) { static_cast<Desktop *>(data)->name = QString::fromUtf8(text); }
    static void desktopEvent(void *, org_kde_plasma_virtual_desktop *) {}
    static constexpr org_kde_plasma_virtual_desktop_listener desktopEvents{desktopText, desktopName, desktopEvent, desktopEvent, desktopEvent, desktopEvent};
};

KWinWindows::KWinWindows(QObject *parent)
    : WindowSource(parent)
{
    m_patience.setSingleShot(true);
    m_patience.setInterval(Patience);
    connect(&m_patience, &QTimer::timeout, this, [this] { finish(State::Unsupported); });
}

KWinWindows::~KWinWindows() { disconnectNow(); }

void KWinWindows::start()
{
    if (m_state == State::Starting || m_state == State::Ready)
        return;
    disconnectNow();
    m_state = State::Starting;
    m_display = QGuiApplication::platformName().startsWith("wayland"_L1) ? wl_display_connect(nullptr) : nullptr;
    if (!m_display) {
        finish(State::Unsupported);
        return;
    }
    m_notifier = std::make_unique<QSocketNotifier>(wl_display_get_fd(m_display), QSocketNotifier::Read);
    connect(m_notifier.get(), &QSocketNotifier::activated, this, &KWinWindows::read);
    m_registry = wl_display_get_registry(m_display);
    wl_registry_add_listener(m_registry, &Listener::registry, this);
    m_round = 0;
    m_patience.start();
    sync();
}

void KWinWindows::sync()
{
    m_callback = wl_display_sync(m_display);
    wl_callback_add_listener(m_callback, &Listener::callback, this);
    flush();
}

// Três idas e voltas: o que o compositor oferece, quais são as janelas, e como é cada uma
void KWinWindows::synced()
{
    if (m_state != State::Starting)
        return;
    if (!m_manager)
        finish(State::Refused);
    else if (++m_round < 3)
        sync();
    else
        finish(State::Ready);
}

void KWinWindows::finish(State state)
{
    m_patience.stop();
    m_state = state;
    // Na fila: quem chamou start() ainda pode estar nele, e a conexão não pode ser desfeita dentro de um aviso dela
    QMetaObject::invokeMethod(this, [this, state] {
        if (m_state != state)
            return;
        if (state != State::Ready)
            disconnectNow();
        emit stateChanged();
    }, Qt::QueuedConnection);
}

void KWinWindows::read()
{
    while (wl_display_prepare_read(m_display) != 0)
        wl_display_dispatch_pending(m_display);
    wl_display_flush(m_display);
    if (wl_display_read_events(m_display) < 0 && errno != EAGAIN) {
        m_notifier->setEnabled(false);
        finish(State::Unsupported);
        return;
    }
    wl_display_dispatch_pending(m_display);
    flush();
}

void KWinWindows::flush()
{
    // São poucos pedidos pequenos: cabem no canal
    if (wl_display_flush(m_display) < 0 && errno != EAGAIN)
        finish(State::Unsupported);
}

void KWinWindows::stop()
{
    disconnectNow();
    m_state = State::Stopped;
}

void KWinWindows::disconnectNow()
{
    m_patience.stop();
    m_notifier.reset();
    for (Tracked *tracked : std::as_const(m_windows)) {
        org_kde_plasma_window_destroy(tracked->proxy);
        delete tracked;
    }
    m_windows = {};
    for (Desktop *desktop : std::as_const(m_desktops)) {
        org_kde_plasma_virtual_desktop_destroy(desktop->proxy);
        delete desktop;
    }
    m_desktops = {};
    m_order = {};
    if (!m_display)
        return;
    if (m_callback)
        wl_callback_destroy(m_callback);
    if (m_manager)
        org_kde_plasma_window_management_destroy(m_manager);
    if (m_desktopManager)
        org_kde_plasma_virtual_desktop_management_destroy(m_desktopManager);
    wl_registry_destroy(m_registry);
    wl_display_flush(m_display);    // um pedido de ativação recém-feito ainda chega
    wl_display_disconnect(m_display);
    m_callback = nullptr;
    m_manager = nullptr;
    m_desktopManager = nullptr;
    m_registry = nullptr;
    m_display = nullptr;
}

QList<WindowSource::Window> KWinWindows::windows() const
{
    constexpr quint32 hidden = ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_SKIPTASKBAR | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_SKIPSWITCHER;
    QList<Window> list;
    const auto append = [&](const Tracked *tracked) {
        Window window = tracked->window;
        window.active = tracked->flags & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE;
        window.minimized = tracked->flags & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED;
        window.hidden = tracked->flags & hidden;
        if (m_desktops.size() > 1) {
            QStringList names;
            for (const QString &id : tracked->desktops) {
                if (const Desktop *desktop = m_desktops.value(id); desktop && !desktop->name.isEmpty())
                    names.append(desktop->name);
            }
            // Em nenhuma quer dizer em todas
            window.desktop = tracked->desktops.isEmpty() ? tr("Todas as áreas de trabalho") : names.join(", "_L1);
        }
        list.append(window);
    };
    for (auto id = m_order.crbegin(); id != m_order.crend(); ++id) {
        if (const Tracked *tracked = m_windows.value(*id))
            append(tracked);
    }
    for (const Tracked *tracked : m_windows) {
        if (!m_order.contains(tracked->window.id))
            append(tracked);
    }
    return list;
}

bool KWinWindows::activate(const QString &id)
{
    const Tracked *tracked = m_state == State::Ready ? m_windows.value(id) : nullptr;
    if (!tracked)
        return false;
    // O KWin troca de área de trabalho ao ativar
    if (tracked->flags & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED)
        org_kde_plasma_window_set_state(tracked->proxy, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED, 0);
    org_kde_plasma_window_set_state(tracked->proxy, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE);
    flush();
    return true;
}
