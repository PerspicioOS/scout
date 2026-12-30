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
    virtual void copy(const QString &text);

    // PConfig: instalado? Aceita "pconfig <seção>"? As duas respostas vêm da entrada .desktop dele.
    virtual bool hasSettings() const;
    virtual bool opensSettingsSection() const;
    virtual void openSettings(const QString &section);    // sem suporte a seções, abre a tela inicial

    // PCalc: só quando a entrada .desktop dela declara X-Perspicio-OpenExpression=true (veja patches/)
    virtual bool opensExpression() const;
    virtual void openExpression(const QString &expression);

signals:
    void failed(const QString &title, const QString &reason);

private:
    void run(const QString &desktopName, const QStringList &arguments);
};
