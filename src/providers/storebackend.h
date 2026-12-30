// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QtPlugin>

#include <atomic>

struct StoreMatch {
    QString key;            // identificador do aplicativo na PStore
    QString name;
    QString summary;
    QString icon;           // caminho de uma imagem ou nome no tema
    QStringList formats;    // "deb", "flatpak", "appimage"
    bool installed = false;
};

// O catálogo que a PStore guarda no computador, só para leitura. É um plugin (lib/scout), carregado na primeira
// pesquisa com "@loja": sem ela, o Scout não carrega o SQLite. Usado sempre na mesma linha de trabalho.
class StoreBackend
{
public:
    enum class State {
        Ready,
        Missing,       // a PStore ainda não criou o catálogo
        Unusable,      // danificado, ou de uma versão com outro formato
        Busy,          // a PStore está gravando
        Cancelled,
    };
    virtual ~StoreBackend() = default;
    // Os melhores para o texto digitado, na ordem de relevância da própria PStore
    virtual State find(const QString &file, const QString &text, int limit, const std::atomic_bool &cancelled,
                       QList<StoreMatch> *matches) = 0;
    virtual void close() = 0;
};

#define ScoutStoreBackend_iid "org.perspicioos.Scout.StoreBackend/1"
Q_DECLARE_INTERFACE(StoreBackend, ScoutStoreBackend_iid)
