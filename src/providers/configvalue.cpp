// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/configvalue.h"

#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

QByteArray configValue(const QString &name, const QByteArray &group, const QByteArray &key)
{
    const QStringList files = QStandardPaths::locateAll(QStandardPaths::GenericConfigLocation, name);
    for (const QString &path : files) {
        QFile file(path);
        if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
            continue;
        const QByteArrayList lines = file.read(1024 * 1024).split('\n');
        bool inside = false;
        for (const QByteArray &raw : lines) {
            const QByteArray line = raw.trimmed();
            if (line.startsWith('[')) {
                inside = line == '[' + group + ']';
                continue;
            }
            const qsizetype equal = line.indexOf('=');
            if (!inside || equal < 0)
                continue;
            QByteArray found = line.first(equal).trimmed();
            if (const qsizetype flag = found.indexOf('['); flag > 0)    // "UseRecent[$i]"
                found.truncate(flag);
            if (found == key)
                return line.sliced(equal + 1).trimmed();
        }
    }
    return {};
}
