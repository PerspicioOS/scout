// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/opener.h"

#include <KIO/ApplicationLauncherJob>
#include <KIO/OpenUrlJob>
#include <KService>

#include <QFileInfo>
#include <QUrl>

void Opener::openApplication(const QString &desktopId)
{
    KService::Ptr service = KService::serviceByMenuId(desktopId);
    if (!service)
        service = KService::serviceByStorageId(desktopId);
    if (!service) {
        emit failed(tr("Não foi possível abrir o aplicativo"), tr("Ele não está mais instalado."));
        return;
    }
    // O KIO cuida do que é padrão no desktop: campos %U, Terminal=true, ativação por D-Bus, foco da
    // janela nova no Wayland e o escopo do systemd de cada aplicativo
    auto *job = new KIO::ApplicationLauncherJob(service);
    connect(job, &KJob::result, this, [this, job, name = service->name()] {
        if (job->error() && job->error() != KJob::KilledJobError)
            emit failed(tr("Não foi possível abrir %1").arg(name), job->errorString());
    });
    job->start();
}

void Opener::openPath(const QString &path)
{
    const QString name = QFileInfo(path).fileName();
    auto *job = new KIO::OpenUrlJob(QUrl::fromLocalFile(path));
    // Scripts, programas e entradas .desktop achados pela busca são abertos como documentos, nunca executados
    job->setRunExecutables(false);
    connect(job, &KJob::result, this, [this, job, name] {
        if (job->error() && job->error() != KJob::KilledJobError)
            emit failed(tr("Não foi possível abrir %1").arg(name), job->errorString());
    });
    job->start();
}
