// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QByteArray>

#include <vector>

// Os sistemas de arquivos montados, lidos de /proc/self/mountinfo.
//
// Serve para saber que um caminho está num disco de rede ANTES de tocar nele: um simples stat() num
// servidor fora do ar trava por minutos, e entrar numa pasta do autofs provoca a montagem.
class MountTable
{
public:
    MountTable() = default;
    explicit MountTable(const QByteArray &mountinfo);
    static MountTable current();

    // O caminho (absoluto, sem atalhos) está num disco deste computador?
    bool local(const QByteArray &path) const;
    bool known() const { return !m_mounts.empty(); }
    bool operator==(const MountTable &o) const { return m_mounts == o.m_mounts; }

private:
    struct Mount {
        QByteArray point;
        bool local;
        bool operator==(const Mount &o) const { return point == o.point && local == o.local; }
    };
    std::vector<Mount> m_mounts;
};

// "/casa/ana" contém "/casa/ana" e "/casa/ana/x", mas não "/casa/anabela"
bool pathContains(const QByteArray &folder, const QByteArray &path);
