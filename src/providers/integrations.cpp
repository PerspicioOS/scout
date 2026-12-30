// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/integrations.h"

#include <KService>
#include <KServiceAction>
#include <KSycoca>

#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

Integrations::Integrations(QObject *parent)
    : QObject(parent)
{
    connect(KSycoca::self(), &KSycoca::databaseChanged, this, [this] { m_apps.clear(); });
}

Integrations::App Integrations::read(const QString &desktopName)
{
    const KService::Ptr service = KService::serviceByDesktopName(desktopName);
    if (!service)
        return {};
    App app;
    app.name = service->name();
    app.program = QStandardPaths::findExecutable(QProcess::splitCommand(service->exec()).value(0));

    static constexpr struct { const char16_t *key; Capability capability; } declared[] = {
        {u"X-Perspicio-SelectFile", SelectFile}, {u"X-Perspicio-ShowProcess", ShowProcess},
        {u"X-Perspicio-ShowApp", ShowApp},       {u"X-Perspicio-OpenExpression", OpenExpression},
        {u"X-Perspicio-OpenPage", OpenPage},     {u"X-Perspicio-OpenLine", OpenLine},
    };
    for (const auto &[key, capability] : declared) {
        if (service->property<bool>(QString::fromUtf16(key)))
            app.capabilities |= capability;
    }
    // Só uma opção de verdade: qualquer outra coisa ali viraria um argumento solto
    static const QRegularExpression option(u"^--?[A-Za-z][A-Za-z0-9-]*=?$"_s);
    const QString folder = service->property<QString>(u"X-TerminalArgDir"_s);
    if (option.match(folder).hasMatch())
        app.folderOption = folder;
    // As ações da entrada do PConfig abrem seções ("pconfig network"): é a prova de que ele as aceita
    const QList<KServiceAction> actions = service->actions();
    for (const KServiceAction &action : actions) {
        const QStringList command = QProcess::splitCommand(action.exec());
        if (command.size() == 2 && !command.at(1).startsWith(u'-') && !command.at(1).startsWith(u'%'))
            app.capabilities |= Sections;
    }
    return app;
}

Integrations::App Integrations::find(const QString &desktopName)
{
    KSycoca::self()->ensureCacheValid();    // barato: no máximo uma conferência a cada 1,5 s
    auto known = m_apps.constFind(desktopName);
    if (known == m_apps.constEnd()) {
        ++m_readings;
        known = m_apps.insert(desktopName, read(desktopName));
    }
    // O programa pode sumir antes de a entrada .desktop mudar
    if (known->program.isEmpty() || !QFileInfo(known->program).isExecutable())
        return {};
    return *known;
}
