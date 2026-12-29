// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/windowshadow.h"

#include <QPainter>
#include <QPainterPath>
#include <QWindow>

#include <cmath>

namespace {
constexpr int Radius = 18;    // Theme.radius da Perspicio UI
constexpr int Blur = 28;
constexpr int Offset = 8;
}

WindowShadow::WindowShadow(QWindow *window)
    : QObject(window)
    , m_window(window)
{
}

// Sombra de um retângulo de cantos redondos, com o meio vazado (o vidro é translúcido e não pode escurecer).
// O quadrado tem dois cantos inteiros de cada lado e um pixel no meio, que o KWin estica.
QImage WindowShadow::render(int radius, int blur, int offset)
{
    const int corner = blur + offset + radius;
    const int side = corner * 2 + 1;
    const double half = radius + 0.5;
    const double center = side / 2.0;
    QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < side; ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < side; ++x) {
            // Distância até a borda do retângulo, deslocado para baixo
            const double dx = std::max(std::abs(x + 0.5 - center) - (half - radius), 0.0);
            const double dy = std::max(std::abs(y + 0.5 - center - offset) - (half - radius), 0.0);
            const double distance = std::max(std::hypot(dx, dy) - radius, 0.0);
            const double strength = std::max(1.0 - distance / blur, 0.0);
            line[x] = qRgba(0, 0, 0, int(std::lround(255 * 0.34 * strength * strength * strength)));
        }
    }
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    QPainterPath hole;
    const double inset = center - half;
    hole.addRoundedRect(QRectF(inset, inset, half * 2, half * 2), radius, radius);
    painter.fillPath(hole, Qt::black);
    return image;
}

void WindowShadow::create()
{
    if (!m_window || m_shadow)
        return;
    const int corner = Blur + Offset + Radius;
    if (!m_tiles[0]) {
        const QImage image = render(Radius, Blur, Offset);
        const int far = corner + 1;
        const QRect parts[8] = {
            {0, 0, corner, corner}, {corner, 0, 1, corner}, {far, 0, corner, corner}, {far, corner, corner, 1},
            {far, far, corner, corner}, {corner, far, 1, corner}, {0, far, corner, corner}, {0, corner, corner, 1},
        };
        for (int i = 0; i < 8; ++i) {
            m_tiles[i] = KWindowShadowTile::Ptr::create();
            m_tiles[i]->setImage(image.copy(parts[i]));
        }
    }
    m_shadow = std::make_unique<KWindowShadow>();
    m_shadow->setTopLeftTile(m_tiles[0]);
    m_shadow->setTopTile(m_tiles[1]);
    m_shadow->setTopRightTile(m_tiles[2]);
    m_shadow->setRightTile(m_tiles[3]);
    m_shadow->setBottomRightTile(m_tiles[4]);
    m_shadow->setBottomTile(m_tiles[5]);
    m_shadow->setBottomLeftTile(m_tiles[6]);
    m_shadow->setLeftTile(m_tiles[7]);
    const int padding = Blur + Offset;
    m_shadow->setPadding(QMargins(padding, padding, padding, padding));
    m_shadow->setWindow(m_window);
    if (!m_shadow->create())
        m_shadow.reset();    // outro compositor: fica sem sombra
}

void WindowShadow::destroy()
{
    if (m_shadow)
        m_shadow->destroy();
    m_shadow.reset();
}
