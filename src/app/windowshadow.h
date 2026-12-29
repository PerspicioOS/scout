// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <KWindowShadow>

#include <QImage>
#include <QObject>
#include <QPointer>

#include <memory>

class QWindow;

// Sombra suave em volta da janela, desenhada pelo KWin (o mesmo recurso das sombras do Plasma). Superfícies
// layer-shell não têm decoração, e a Perspicio UI deixa a sombra por conta do compositor.
class WindowShadow : public QObject
{
public:
    explicit WindowShadow(QWindow *window);

    void create();     // com a janela já na tela: a superfície é nova a cada abertura
    void destroy();    // antes de esconder a janela

    // As nove fatias saem desta imagem; pública para os testes
    static QImage render(int radius, int blur, int offset);

private:
    QPointer<QWindow> m_window;
    KWindowShadowTile::Ptr m_tiles[8];
    std::unique_ptr<KWindowShadow> m_shadow;
};
