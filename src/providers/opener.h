// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QObject>

// Abre aplicativos, arquivos e pastas pelo KIO, com as associações padrão do sistema.
class Opener : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    virtual void openApplication(const QString &desktopId);
    // Pastas usam o programa associado a inode/directory: o Fine, quando ele é o padrão
    virtual void openPath(const QString &path);

signals:
    void failed(const QString &title, const QString &reason);
};
