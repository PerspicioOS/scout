// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>

// O que os outros aplicativos do Perspicio OS aceitam, lido da entrada .desktop de cada um. É o único lugar do Scout
// que conhece essas propriedades; o padrão está em docs/INTEGRATION-STANDARD.md.
//
// Sem a declaração, o Scout não tenta: uma versão antiga recusaria o argumento. A leitura fica guardada até o KDE
// avisar que um aplicativo foi instalado, atualizado ou removido.
class Integrations : public QObject
{
    Q_OBJECT
public:
    enum Capability {
        SelectFile = 0x01,        // Fine: --select=<caminho>
        ShowProcess = 0x02,       // Pulse: --process=<PID>
        ShowApp = 0x04,           // PStore: --app=<identificador>
        OpenExpression = 0x08,    // PCalc: --expression=<conta>
        OpenPage = 0x10,          // PPDF: --page=<número> <arquivo>
        OpenLine = 0x20,          // PText: --line=<número> <arquivo>
        Sections = 0x40,          // PConfig: <seção>, provado pelas ações da entrada dele
    };

    struct App {
        QString name;
        QString program;           // caminho completo; vazio = não instalado
        QString folderOption;      // X-TerminalArgDir: "--working-directory=" ou "--workdir"
        int capabilities = 0;
    };

    explicit Integrations(QObject *parent = nullptr);

    // Vazio se o aplicativo não está instalado, ou se a entrada ficou e o programa sumiu
    App find(const QString &desktopName);
    bool installed(const QString &desktopName) { return !find(desktopName).program.isEmpty(); }
    bool can(const QString &desktopName, Capability capability) { return find(desktopName).capabilities & capability; }

    int readings() const { return m_readings; }    // para os testes

private:
    static App read(const QString &desktopName);

    QHash<QString, App> m_apps;
    int m_readings = 0;
};
