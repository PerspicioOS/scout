// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QQuickImageProvider>

// Ícones da lista e a lupa da barra:
//   image://scout/theme/<nome>      ícone do tema do sistema
//   image://scout/theme//caminho    imagem indicada por uma entrada .desktop
//   image://scout/search/RRGGBB     lupa de traço, na cor do tema
class IconProvider : public QQuickImageProvider
{
public:
    IconProvider();
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    static QPixmap fromTheme(const QString &name, const QSize &box);
    static QPixmap fromFile(const QString &path, const QSize &box);
    static QPixmap magnifier(const QColor &color, const QSize &box);
};
