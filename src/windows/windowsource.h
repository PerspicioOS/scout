// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QList>
#include <QObject>
#include <QString>

// As janelas abertas, vindas de algum lugar. Só funciona entre start() e stop(): parada, não guarda nada nem fica ligada a
// nenhum serviço. Usada na linha da interface.
class WindowSource : public QObject
{
    Q_OBJECT
public:
    struct Window {
        QString id;
        QString title;
        QString app;          // identificador do aplicativo ("fine", "org.kde.dolphin")
        QString icon;         // nome no tema, se o compositor informou
        QString desktop;      // área de trabalho virtual; vazio = só há uma, ou não se sabe
        quint32 pid = 0;
        bool active = false;
        bool minimized = false;
        bool hidden = false;  // pediu para não aparecer em listas de janelas: painéis, papel de parede
    };
    enum class State {
        Stopped,
        Starting,
        Ready,
        Refused,        // o compositor não liberou a lista
        Unsupported,    // a sessão não é Wayland, ou a conexão falhou
    };

    using QObject::QObject;
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual State state() const = 0;
    // Da usada há menos tempo para a mais antiga, quando a ordem é conhecida
    virtual QList<Window> windows() const = 0;
    // Mostra a janela: restaura e troca de área de trabalho se for preciso. Falso se ela já não existe.
    virtual bool activate(const QString &id) = 0;

signals:
    void stateChanged();
};
