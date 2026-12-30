// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QtPlugin>

#include <atomic>
#include <functional>

enum class FileKind { Any, Files, Folders };

struct FileMatch {
    QString path;
    bool folder = false;
    int score = 0;
};

// Índice de arquivos externo, como o Baloo. É um plugin (lib/scout), carregado só na primeira pesquisa de
// arquivos: sem ela, o Scout não paga a memória dessas bibliotecas. Usado sempre na mesma linha de trabalho.
class FileBackend
{
public:
    virtual ~FileBackend() = default;

    // O índice existe, está ligado e é mantido em dia? Se não, o Scout lê as pastas por conta própria.
    virtual bool available() = 0;
    // Terminou de conhecer os arquivos? Falso durante a primeira indexação, por exemplo.
    virtual bool settled() = 0;
    // Caminhos candidatos, dos mais recentes para os mais antigos, sem ordem de relevância
    virtual QStringList candidates(const QStringList &words, int limit, FileKind kind,
                                   const std::atomic_bool &cancelled) = 0;
};

#define ScoutFileBackend_iid "org.perspicioos.Scout.FileBackend/3"
Q_DECLARE_INTERFACE(FileBackend, ScoutFileBackend_iid)
