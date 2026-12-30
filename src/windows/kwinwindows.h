// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "windows/windowsource.h"

#include <QHash>
#include <QSocketNotifier>
#include <QTimer>

#include <memory>

struct wl_callback;
struct wl_display;
struct wl_registry;
struct org_kde_plasma_virtual_desktop;
struct org_kde_plasma_virtual_desktop_management;
struct org_kde_plasma_window;
struct org_kde_plasma_window_management;

// As janelas do KWin, pelo mesmo protocolo da barra e da dock da Perspicio Shell (org_kde_plasma_window_management). O KWin
// só o oferece a programas instalados que o pedem na entrada .desktop (X-KDE-Wayland-Interfaces): é essa a autorização, e o
// Scout não muda nenhuma outra regra.
//
// A conexão é própria, separada da que desenha a barra, e só existe enquanto "@janelas" está em uso: fora disso, o KWin nem
// avisa o Scout das janelas que mudam. Nada espera o compositor: as respostas chegam pelo laço de eventos.
class KWinWindows : public WindowSource
{
    Q_OBJECT
public:
    explicit KWinWindows(QObject *parent = nullptr);
    ~KWinWindows() override;

    void start() override;
    void stop() override;
    State state() const override { return m_state; }
    QList<Window> windows() const override;
    bool activate(const QString &id) override;

private:
    struct Listener;    // as funções em C que o protocolo chama
    struct Tracked {
        KWinWindows *owner;
        org_kde_plasma_window *proxy;
        Window window;
        quint32 flags = 0;
        QStringList desktops;
    };
    struct Desktop {
        KWinWindows *owner;
        org_kde_plasma_virtual_desktop *proxy;
        QString name;
    };

    void read();
    void flush();
    void sync();
    void synced();
    void finish(State state);
    void disconnectNow();

    State m_state = State::Stopped;
    int m_round = 0;
    wl_display *m_display = nullptr;
    wl_registry *m_registry = nullptr;
    wl_callback *m_callback = nullptr;
    org_kde_plasma_window_management *m_manager = nullptr;
    org_kde_plasma_virtual_desktop_management *m_desktopManager = nullptr;
    std::unique_ptr<QSocketNotifier> m_notifier;
    QTimer m_patience;
    QHash<QString, Tracked *> m_windows;
    QHash<QString, Desktop *> m_desktops;
    QStringList m_order;    // da mais baixa para a mais alta
};
