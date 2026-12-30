// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>

#include <sys/types.h>

// O arquivo do próprio programa. O apt troca ou apaga o arquivo, mas não alcança o processo que já está
// aberto na sessão: é o Scout que percebe e sai de cena. O kernel avisa (inotify); em repouso, nada roda.
class Installation : public QObject
{
    Q_OBJECT
public:
    // settle: espera, em ms, para o apt terminar o que está fazendo
    explicit Installation(const QString &program, int settle = 5000, QObject *parent = nullptr);

    QString program() const { return m_program; }

signals:
    void removed();     // desinstalado
    void replaced();    // atualizado, e o programa novo funciona

private:
    void check();
    void verify();

    QString m_program;
    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    dev_t m_device = 0;
    ino_t m_inode = 0;
    int m_attempts = 0;
};
