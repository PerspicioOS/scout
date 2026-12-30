// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/installation.h"

#include <QFile>
#include <QProcess>

#include <sys/stat.h>

using namespace Qt::StringLiterals;

Installation::Installation(const QString &program, int settle, QObject *parent)
    : QObject(parent)
    , m_program(program)
{
    struct stat now{};
    if (::stat(QFile::encodeName(program).constData(), &now) != 0)
        return;
    m_device = now.st_dev;
    m_inode = now.st_ino;
    m_settle.setSingleShot(true);
    m_settle.setInterval(settle);
    connect(&m_settle, &QTimer::timeout, this, &Installation::check);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_settle, qOverload<>(&QTimer::start));
    m_watcher.addPath(program);
}

void Installation::check()
{
    struct stat now{};
    if (::stat(QFile::encodeName(m_program).constData(), &now) != 0) {
        if (errno == ENOENT)
            emit removed();
        return;
    }
    if (now.st_dev != m_device || now.st_ino != m_inode) {
        verify();
        return;
    }
    if (!m_watcher.files().contains(m_program))
        m_watcher.addPath(m_program);    // o mesmo arquivo: só os dados dele mudaram
}

// O programa novo já consegue abrir? No meio de uma atualização, uma biblioteca pode ainda não estar no lugar
void Installation::verify()
{
    auto *process = new QProcess(this);
    const auto done = [this, process](bool works) {
        process->deleteLater();
        if (works)
            emit replaced();
        else if (++m_attempts < 12)
            m_settle.start();    // um minuto ao todo; depois, o Scout de antes continua até o próximo login
    };
    connect(process, &QProcess::finished, this, [done](int code, QProcess::ExitStatus status) { done(status == QProcess::NormalExit && code == 0); });
    connect(process, &QProcess::errorOccurred, this, [done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            done(false);
    });
    process->setStandardOutputFile(QProcess::nullDevice());
    process->setStandardErrorFile(QProcess::nullDevice());
    process->start(m_program, {u"--version"_s});
}
