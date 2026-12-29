// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/mounttable.h"

#include <QByteArrayList>
#include <QFile>

#include <algorithm>
#include <iterator>

bool pathContains(const QByteArray &folder, const QByteArray &path)
{
    return folder == "/"
        || (path.startsWith(folder) && (path.size() == folder.size() || path.at(folder.size()) == '/'));
}

static bool localType(const QByteArray &type)
{
    // "fuseblk" é um disco de verdade (NTFS); os outros FUSE são programas: sshfs, rclone, gvfs, cofres...
    if (type == "fuse" || type.startsWith("fuse."))
        return false;
    static constexpr const char *refused[] = {
        "nfs", "nfs4", "cifs", "smb3", "smbfs", "ncpfs", "9p", "ceph", "afs", "coda", "lustre", "gfs2", "ocfs2",
        "beegfs", "glusterfs", "davfs", "autofs",
        "proc", "sysfs", "devtmpfs", "devpts", "cgroup", "cgroup2", "debugfs", "tracefs", "securityfs", "pstore",
        "bpf", "configfs", "mqueue", "hugetlbfs", "binfmt_misc", "efivarfs", "fusectl", "rpc_pipefs", "nfsd",
    };
    return std::none_of(std::begin(refused), std::end(refused), [&type](const char *name) { return type == name; });
}

// Espaço, tabulação, quebra de linha e barra invertida vêm como \040, \011...
static QByteArray unescaped(const QByteArray &text)
{
    QByteArray plain;
    for (qsizetype i = 0; i < text.size(); ++i) {
        bool octal = false;
        const int code = text.at(i) == '\\' ? text.mid(i + 1, 3).toInt(&octal, 8) : 0;
        if (octal && i + 3 < text.size()) {
            plain += char(code);
            i += 3;
        } else {
            plain += text.at(i);
        }
    }
    return plain;
}

MountTable::MountTable(const QByteArray &mountinfo)
{
    const QByteArrayList lines = mountinfo.split('\n');
    for (const QByteArray &line : lines) {
        // 36 35 98:0 /raiz /ponto opções [opcionais...] - tipo origem opções
        const QByteArrayList fields = line.split(' ');
        const qsizetype dash = fields.indexOf("-", 6);
        if (dash < 0 || dash + 1 >= fields.size())
            continue;
        m_mounts.push_back({unescaped(fields.at(4)), localType(fields.at(dash + 1))});
    }
}

MountTable MountTable::current()
{
    QFile file(QStringLiteral("/proc/self/mountinfo"));
    return file.open(QIODevice::ReadOnly) ? MountTable(file.readAll()) : MountTable();
}

bool MountTable::local(const QByteArray &path) const
{
    qsizetype longest = -1;
    bool local = true;
    for (const Mount &mount : m_mounts) {
        // No mesmo ponto vale a última: é a montagem que ficou por cima (como a do autofs depois de montado)
        if (mount.point.size() >= longest && pathContains(mount.point, path)) {
            longest = mount.point.size();
            local = mount.local;
        }
    }
    return local;
}
