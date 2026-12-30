// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

// Os arquivos usados há pouco tempo, no registro que todos os programas dividem: ~/.local/share/recently-used.xbel, do
// FreeDesktop. O KDE, o Fine e o GTK escrevem nele; o Scout só lê, e não tem um histórico próprio.
namespace RecentFiles {

struct Entry {
    QString path;
    QDateTime used;
};

inline constexpr qint64 MaxSize = 16 * 1024 * 1024;
inline constexpr int MaxEntries = 2000;

QString file();
// Os locais, do mais recente para o mais antigo, sem repetir. Um arquivo cortado ou inválido vale até onde deu para ler.
QList<Entry> read(const QString &file);
// O histórico está ligado nas configurações do KDE?
bool enabled();
// "agora há pouco", "há 5 min", "ontem", "12/03/2026"
QString ago(const QDateTime &used, const QDateTime &now);

} // namespace RecentFiles
