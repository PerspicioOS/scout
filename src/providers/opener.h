// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QObject>

#include <memory>

class Integrations;

// Abre aplicativos, arquivos e pastas pelo KIO, com as associações padrão do sistema.
class Opener : public QObject
{
    Q_OBJECT
public:
    explicit Opener(QObject *parent = nullptr);
    ~Opener() override;

    virtual void openApplication(const QString &desktopId);
    // Pastas usam o programa associado a inode/directory: o Fine, quando ele é o padrão
    virtual void openPath(const QString &path);
    // O documento já na página ou na linha encontrada, quando o programa padrão dele é o PPDF ou o PText e declara que
    // aceita (X-Perspicio-OpenPage, X-Perspicio-OpenLine); senão, como openPath
    virtual void openPathAt(const QString &path, int page, int line);
    // A pasta onde o item está, com ele selecionado quando o Fine é o padrão e declara X-Perspicio-SelectFile=true
    virtual void revealPath(const QString &path);
    virtual void copy(const QString &text);

    // PConfig: instalado? Aceita "pconfig <seção>"? As duas respostas vêm da entrada .desktop dele.
    virtual bool hasSettings() const;
    virtual bool opensSettingsSection() const;
    virtual void openSettings(const QString &section);    // sem suporte a seções, abre a tela inicial

    // PCalc: só quando a entrada .desktop dela declara X-Perspicio-OpenExpression=true (PCalc 0.1.2)
    virtual bool opensExpression() const;
    virtual void openExpression(const QString &expression);

    virtual bool hasFiles() const;       // Fine
    // Vox: a opção de pasta é a que a entrada .desktop dele declara (X-TerminalArgDir). Só abre o terminal na
    // pasta: nenhum comando é passado a ele.
    virtual bool hasTerminal() const;
    virtual void openTerminal(const QString &folder);

    // Pulse: com X-Perspicio-ShowProcess=true, abre com o processo selecionado; sem, na tela inicial
    virtual bool hasMonitor() const;
    virtual bool showsProcess() const;
    virtual void openProcess(int pid);

    // PStore: com X-Perspicio-ShowApp=true, abre a página do aplicativo; sem, na tela inicial
    virtual bool hasStore() const;
    virtual bool showsStoreApp() const;
    virtual void openStore(const QString &app = {});

    static QString placeHint(bool terminal);    // as ações de um arquivo ou de uma pasta

signals:
    void failed(const QString &title, const QString &reason);

private:
    Integrations &apps() const;
    void run(const QString &desktopName, const QStringList &arguments);

    mutable std::unique_ptr<Integrations> m_apps;
};
