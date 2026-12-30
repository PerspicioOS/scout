// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/recentfiles.h"

#include "providers/configvalue.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QStandardPaths>
#include <QUrl>
#include <QXmlStreamReader>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

QString tr(const char *text) { return QCoreApplication::translate("RecentFiles", text); }

} // namespace

QString RecentFiles::file()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/recently-used.xbel"_L1;
}

bool RecentFiles::enabled()
{
    const QByteArray use = configValue(u"kdeglobals"_s, "RecentDocuments", "UseRecent").toLower();
    if (use == "false" || use == "0" || use == "off" || use == "no")
        return false;
    // Configurações > Arquivos recentes > "Não lembrar"
    return configValue(u"kactivitymanagerd-pluginsrc"_s, "Plugin-org.kde.ActivityManager.Resources.Scoring", "what-to-remember") != "2";
}

QList<RecentFiles::Entry> RecentFiles::read(const QString &path)
{
    QFile file(path);
    if (!QFileInfo(path).isFile() || file.size() > MaxSize || !file.open(QIODevice::ReadOnly))
        return {};
    QHash<QString, QDateTime> latest;
    QXmlStreamReader xml(&file);
    QString current;
    QDateTime used;
    bool hidden = false;
    while (!xml.atEnd()) {
        const QXmlStreamReader::TokenType token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            if (xml.name() == "bookmark"_L1) {
                const QXmlStreamAttributes attributes = xml.attributes();
                const QUrl url(attributes.value("href"_L1).toString(), QUrl::StrictMode);
                // "file://servidor/..." é um lugar remoto
                current = url.isLocalFile() && url.host().isEmpty() ? url.toLocalFile() : QString();
                used = qMax(QDateTime::fromString(attributes.value("modified"_L1), Qt::ISODateWithMs),
                            QDateTime::fromString(attributes.value("visited"_L1), Qt::ISODateWithMs));
                hidden = false;
            } else if (xml.name() == "private"_L1) {
                hidden = true;    // o programa pediu para não mostrar aos outros
            }
        } else if (token == QXmlStreamReader::EndElement && xml.name() == "bookmark"_L1) {
            if (current.startsWith(u'/') && used.isValid() && !hidden && !(latest.value(current) > used))
                latest.insert(current, used);
            current.clear();
        }
    }
    QList<Entry> entries;
    entries.reserve(latest.size());
    for (auto it = latest.cbegin(); it != latest.cend(); ++it)
        entries.append({it.key(), it.value()});
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.used != b.used ? a.used > b.used : a.path < b.path; });
    if (entries.size() > MaxEntries)
        entries.resize(MaxEntries);
    return entries;
}

QString RecentFiles::ago(const QDateTime &used, const QDateTime &now)
{
    const qint64 minutes = used.secsTo(now) / 60;
    const qint64 days = used.toLocalTime().date().daysTo(now.toLocalTime().date());
    if (minutes < 1)    // também um relógio adiantado
        return tr("agora há pouco");
    if (minutes < 60)
        return tr("há %1 min").arg(minutes);
    if (days == 0 || minutes < 6 * 60)
        return tr("há %1 h").arg(minutes / 60);
    if (days == 1)
        return tr("ontem");
    if (days < 7)
        return tr("há %1 dias").arg(days);
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(used.toLocalTime().date(), u"dd/MM/yyyy"_s);
}
