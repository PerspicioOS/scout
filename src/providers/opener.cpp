// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/opener.h"

#include <KIO/ApplicationLauncherJob>
#include <KIO/CommandLauncherJob>
#include <KIO/OpenUrlJob>
#include <KService>

#include <KServiceAction>

#include <QClipboard>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace {
// Um aplicativo do Perspicio OS instalado e com o programa no lugar
KService::Ptr installed(const QString &desktopName)
{
    KService::Ptr service = KService::serviceByDesktopName(desktopName);
    if (service && QStandardPaths::findExecutable(QProcess::splitCommand(service->exec()).value(0)).isEmpty())
        service.reset();
    return service;
}
}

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

void Opener::copy(const QString &text)
{
    // No Wayland, a cópia só vale com a janela ativa: quem chama fecha a barra depois
    QGuiApplication::clipboard()->setText(text);
}

// Programa com argumentos, sem passar por um interpretador de comandos
void Opener::run(const QString &desktopName, const QStringList &arguments)
{
    const KService::Ptr service = installed(desktopName);
    if (!service) {
        emit failed(tr("Não foi possível abrir o aplicativo"), tr("Ele não está mais instalado."));
        return;
    }
    auto *job = new KIO::CommandLauncherJob(QProcess::splitCommand(service->exec()).constFirst(), arguments);
    job->setDesktopName(desktopName);    // ícone, grupo do systemd e foco da janela no Wayland
    connect(job, &KJob::result, this, [this, job, name = service->name()] {
        if (job->error() && job->error() != KJob::KilledJobError)
            emit failed(tr("Não foi possível abrir %1").arg(name), job->errorString());
    });
    job->start();
}

bool Opener::hasSettings() const { return bool(installed(u"pconfig"_s)); }

bool Opener::opensSettingsSection() const
{
    // As ações da entrada .desktop do PConfig abrem seções ("pconfig network"): é a prova de que ele as aceita
    const KService::Ptr service = installed(u"pconfig"_s);
    if (!service)
        return false;
    const QList<KServiceAction> actions = service->actions();
    for (const KServiceAction &action : actions) {
        const QStringList command = QProcess::splitCommand(action.exec());
        if (command.size() == 2 && !command.at(1).startsWith(u'-') && !command.at(1).startsWith(u'%'))
            return true;
    }
    return false;
}

void Opener::openSettings(const QString &section)
{
    run(u"pconfig"_s, opensSettingsSection() ? QStringList{section} : QStringList());
}

bool Opener::opensExpression() const
{
    const KService::Ptr service = installed(u"pcalc"_s);
    return service && service->property<bool>(u"X-Perspicio-OpenExpression"_s);
}

void Opener::openExpression(const QString &expression) { run(u"pcalc"_s, {"--expression="_L1 + expression}); }
