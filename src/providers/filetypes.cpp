// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/filetypes.h"

#include <QMimeDatabase>
#include <QStringList>

#include <algorithm>
#include <iterator>

using namespace Qt::StringLiterals;

namespace {

constexpr int bit(FileKind kind) { return 1 << int(kind); }

template<size_t N> bool startsWithAny(const QString &text, const QLatin1StringView (&list)[N])
{
    return std::any_of(std::begin(list), std::end(list), [&text](QLatin1StringView start) { return text.startsWith(start); });
}

int kindsOf(const QMimeType &mime)
{
    const QString name = mime.name();
    if (name == "application/pdf"_L1)
        return bit(FileKind::Pdf) | bit(FileKind::Documents);
    if (name.startsWith("image/"_L1))
        return bit(FileKind::Images);
    if (name.startsWith("video/"_L1) || name == "application/vnd.rn-realmedia"_L1)
        return bit(FileKind::Videos);
    if (name.endsWith("mpegurl"_L1) || name == "audio/x-scpls"_L1)
        return 0;    // listas de reprodução: nem música, nem código
    if (name.startsWith("audio/"_L1))
        return bit(FileKind::Music);

    static constexpr QLatin1StringView office[] = {
        "application/msword"_L1, "application/vnd.openxmlformats-officedocument."_L1, "application/vnd.oasis.opendocument."_L1,
        "application/vnd.ms-excel"_L1, "application/vnd.ms-powerpoint"_L1, "application/vnd.ms-word"_L1, "application/rtf"_L1,
        "text/rtf"_L1, "application/epub+zip"_L1, "application/postscript"_L1, "application/vnd.sun.xml."_L1,
        "application/x-abiword"_L1, "application/x-mobipocket-ebook"_L1, "application/vnd.apple.pages"_L1,
    };
    if (startsWithAny(name, office))
        return bit(FileKind::Documents);
    if (!mime.inherits(u"text/plain"_s) && name != "application/json"_L1)
        return 0;
    // Textos para ler, e não para programar
    static constexpr QLatin1StringView prose[] = {
        "text/plain"_L1, "text/markdown"_L1, "text/csv"_L1, "text/tab-separated-values"_L1, "text/x-tex"_L1, "text/x-log"_L1,
        "text/x-readme"_L1, "text/x-changelog"_L1, "text/x-copying"_L1, "text/x-install"_L1, "text/x-authors"_L1,
        "text/x-credits"_L1, "text/x-rst"_L1, "text/org"_L1, "application/x-subrip"_L1, "text/vtt"_L1, "text/calendar"_L1,
        "text/vcard"_L1,
    };
    return bit(FileKind::Text) | (startsWithAny(name, prose) ? bit(FileKind::Documents) : bit(FileKind::Code));
}

} // namespace

int FileTypes::kindsOf(const QString &name)
{
    // ".ts" é TypeScript, legenda do Qt e vídeo: onde há dúvida, vale o código
    int kinds = 0;
    const QList<QMimeType> mimes = QMimeDatabase().mimeTypesForFileName(name);
    for (const QMimeType &mime : mimes)
        kinds |= ::kindsOf(mime);
    return kinds & bit(FileKind::Code) ? kinds & (bit(FileKind::Code) | bit(FileKind::Text)) : kinds;
}

bool FileTypes::matches(FileKind kind, const QString &name)
{
    if (kind == FileKind::Any || kind == FileKind::Files || kind == FileKind::Folders)
        return true;
    // "Makefile" e "README" não têm extensão; "a.tar.gz" vale pelas duas últimas
    const qsizetype last = name.lastIndexOf(u'.');
    const qsizetype before = last > 0 ? name.lastIndexOf(u'.', last - 1) : -1;
    // O nome inteiro decide em poucos casos: "Makefile", e o "CMakeLists.txt", que não é um texto qualquer
    const bool whole = last <= 0 || name.compare("CMakeLists.txt"_L1, Qt::CaseInsensitive) == 0;
    const QString key = whole ? name.toLower() : name.sliced(before > 0 && last - before <= 5 ? before : last).toLower();
    auto known = m_known.constFind(key);
    if (known == m_known.constEnd()) {
        if (m_known.size() >= 1024)
            m_known.clear();
        known = m_known.insert(key, kindsOf(whole ? name : u'x' + key));
    }
    return *known & bit(kind);
}
