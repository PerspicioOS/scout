// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/iconprovider.h"

#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QPainter>

using namespace Qt::StringLiterals;

IconProvider::IconProvider()
    : QQuickImageProvider(QQuickImageProvider::Pixmap)
{
}

QPixmap IconProvider::requestPixmap(const QString &rawId, QSize *size, const QSize &requestedSize)
{
    const QString id = rawId.section(u"?revision="_s, 0, 0);
    const QSize box = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize.boundedTo(QSize(256, 256))
                                                                          : QSize(32, 32);
    QPixmap pixmap;
    if (id.startsWith("search/"_L1)) {
        pixmap = magnifier(QColor(u'#' + id.sliced(7)), box);
    } else {
        const QString name = id.sliced(qMin(id.size(), qsizetype(6)));    // depois de "theme/"
        pixmap = name.startsWith(u'/') ? fromFile(name, box) : fromTheme(name, box);
        if (pixmap.isNull())
            pixmap = fromTheme(u"application-x-executable"_s, box);
    }
    if (pixmap.isNull()) {
        pixmap = QPixmap(box);
        pixmap.fill(Qt::transparent);
    }
    if (size)
        *size = pixmap.size();
    return pixmap;
}

QPixmap IconProvider::fromTheme(const QString &name, const QSize &box)
{
    QIcon icon = QIcon::fromTheme(name);
    // Tipos de arquivo sem ícone próprio: "text-x-python" vira "text-x-generic"
    if (icon.isNull() && name.contains(u'-'))
        icon = QIcon::fromTheme(name.section(u'-', 0, 0) + "-x-generic"_L1, QIcon::fromTheme(u"unknown"_s));
    return icon.pixmap(box, 1.0);
}

QPixmap IconProvider::fromFile(const QString &path, const QSize &box)
{
    // O caminho vem de uma entrada .desktop: arquivo comum, pequeno e de medidas razoáveis
    const QFileInfo info(path);
    if (!info.isFile() || info.size() > 4 * 1024 * 1024)
        return {};
    QImageReader reader(info.canonicalFilePath());
    const QSize size = reader.size();
    if (!size.isValid() || size.width() > 4096 || size.height() > 4096)
        return {};
    reader.setScaledSize(size.scaled(box, Qt::KeepAspectRatio));
    return QPixmap::fromImage(reader.read());
}

QPixmap IconProvider::magnifier(const QColor &color, const QSize &box)
{
    QPixmap pixmap(box);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    // Mesma grade e traço dos ícones da Perspicio UI: 24 x 24, pontas redondas, 1,8
    painter.scale(box.width() / 24.0, box.height() / 24.0);
    painter.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawEllipse(QPointF(10.5, 10.5), 6.5, 6.5);
    painter.drawLine(QPointF(15.4, 15.4), QPointF(20, 20));
    return pixmap;
}
