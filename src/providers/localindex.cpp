// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/localindex.h"

#include "search/text.h"

#include <QFile>
#include <QHash>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <ctime>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

LocalIndex::LocalIndex(std::shared_ptr<const PathRules> rules, const QByteArrayList &roots, Limits limits)
    : m_rules(std::move(rules))
    , m_roots(roots)
    , m_limits(limits)
{
    reset();
}

LocalIndex::~LocalIndex() { close(&m_open); }

void LocalIndex::reset()
{
    close(&m_open);
    m_names.clear();
    m_entries.clear();
    m_folders.clear();
    m_hits.clear();
    m_pending[0].clear();
    m_pending[1].clear();
    for (qint32 root = 0; root < m_roots.size(); ++root)
        m_pending[0].push_back(-root - 1);
    m_check = m_checkEnd = 0;
    m_dead = 0;
    m_full = m_overflow = m_deep = m_failed = false;
}

bool LocalIndex::partial() const
{
    return m_full || m_deep || m_failed || m_open.dir || m_check < m_checkEnd || !m_pending[0].empty()
        || !m_pending[1].empty();
}

QByteArray LocalIndex::pathOf(qint32 entry) const
{
    QByteArrayList parts;
    for (; entry >= 0; entry = m_entries[entry].parent)
        parts.prepend(QByteArray(m_names.constData() + m_entries[entry].name));
    const QByteArray &root = m_roots.at(-entry - 1);
    if (parts.isEmpty())
        return root;
    return (root == "/" ? QByteArray() : root) + '/' + parts.join('/');
}

// Segunda barreira, com a pasta já aberta: uma montagem pode ter surgido depois de a tabela ser lida
bool LocalIndex::allowedDevice(int fd)
{
    struct stat info {};
    if (::fstat(fd, &info) != 0)
        return false;
    const quint64 device = info.st_dev;
    if (std::find(m_devices.cbegin(), m_devices.cend(), device) != m_devices.cend())
        return true;
    struct statfs fs {};
    if (::fstatfs(fd, &fs) != 0)
        return false;
    switch (quint32(fs.f_type)) {
    case 0x65735546:    // FUSE: só discos de verdade (NTFS), que a tabela reconhece pelo tipo "fuseblk"
        if (m_rules->mounts().known())
            break;
        return false;
    case 0x6969:        // NFS
    case 0xFF534D42:    // CIFS
    case 0xFE534D42:    // SMB2
    case 0x517B:        // SMB
    case 0x01021997:    // 9p
    case 0x00C36400:    // Ceph
    case 0x0187:        // autofs
    case 0x9FA0:        // proc
    case 0x62656572:    // sysfs
        return false;
    }
    m_devices.push_back(device);
    return true;
}

static qint64 stampOf(const struct stat &info)
{
    // ctime, e não mtime: também muda com as permissões, e nenhum programa consegue voltá-la atrás.
    // Uma pasta que acabou de mudar pode mudar de novo sem a data avançar (a do vfat anda de 2 em 2 s):
    // a data dela não é confiável, e a próxima conferência lê de novo.
    struct timespec now {};
    ::clock_gettime(CLOCK_REALTIME, &now);
    if (now.tv_sec - info.st_ctim.tv_sec <= 2)
        return 0;
    return qint64(info.st_ctim.tv_sec) * 1000000000 + info.st_ctim.tv_nsec;
}

// Abre a pasta para leitura e anota a data dela. Falso = nada a ler (proibida, apagada, cache...)
bool LocalIndex::open(qint32 entry, qint32 record, Listing *listing)
{
    m_folders[record].stamp = 0;
    const QByteArray path = pathOf(entry);
    if (!m_rules->mounts().local(path))
        return false;
    // Sem seguir atalhos: não há como entrar em círculos nem sair das pastas autorizadas
    const int fd = ::open(path.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
    struct stat info {};
    if (fd < 0) {
        switch (errno) {
        case EACCES:    // a data muda se a permissão mudar
            if (::lstat(path.constData(), &info) == 0)
                m_folders[record].stamp = stampOf(info);
            break;
        case EPERM: case ENOENT: case ENOTDIR: case ELOOP:
            break;
        default:
            m_failed = true;
        }
        return false;
    }
    if (::fstat(fd, &info) == 0)
        m_folders[record].stamp = stampOf(info);
    DIR *dir = nullptr;
    // Uma raiz foi escolhida pela pessoa: é lida mesmo que tenha cara de cache
    if (allowedDevice(fd) && (entry < 0 || !PathRules::opaque(fd)))
        dir = ::fdopendir(fd);
    if (!dir) {
        ::close(fd);
        return false;
    }
    ++m_reads;
    listing->dir = dir;
    listing->record = record;
    listing->children = m_rules->childrenOf(path);
    return true;
}

void LocalIndex::close(Listing *listing)
{
    if (listing->dir)
        ::closedir(static_cast<DIR *>(listing->dir));
    *listing = Listing();
}

bool LocalIndex::openNext()
{
    for (auto &queue : m_pending) {
        while (!queue.empty()) {
            const qint32 entry = queue.front();
            queue.pop_front();
            if (entry >= 0 && m_entries[entry].dead)
                continue;
            const auto record = qint32(m_folders.size());
            m_folders.push_back({entry});
            if (entry >= 0)
                m_entries[entry].record = record;
            if (open(entry, record, &m_open))
                return true;
        }
    }
    return false;
}

// Este nome entra na lista? Resolve também o tipo, que alguns sistemas de arquivos não informam.
bool LocalIndex::wanted(const Listing &listing, const char *name, uchar *type) const
{
    if (m_rules->skips(name))
        return false;
    for (const QByteArray &excluded : listing.children.excluded) {
        if (excluded == name)
            return false;
    }
    if (*type == DT_UNKNOWN) {
        struct stat info {};
        if (::fstatat(::dirfd(static_cast<DIR *>(listing.dir)), name, &info, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT) != 0)
            return false;
        *type = S_ISDIR(info.st_mode) ? DT_DIR : S_ISREG(info.st_mode) ? DT_REG : S_ISLNK(info.st_mode) ? DT_LNK : DT_CHR;
    }
    // Atalhos entram só pelo nome; o destino é conferido quando viram resultado (PathRules::check)
    return *type == DT_DIR || *type == DT_REG || *type == DT_LNK;    // e não soquetes ou dispositivos
}

void LocalIndex::add(const Listing &listing, const char *name, bool folder)
{
    // Mesmo sem espaço para continuar a leitura, há uma folga para o que é criado durante o uso
    const int space = m_limits.entries + (m_check < m_checkEnd ? m_limits.entries / 20 : 0);
    if (int(m_entries.size()) >= space) {
        m_overflow = m_check < m_checkEnd;
        m_full = true;
        return;
    }
    Folder &parent = m_folders[listing.record];
    Entry entry;
    entry.parent = parent.entry;
    entry.folder = folder;
    if (parent.entry >= 0) {
        entry.depth = quint8(m_entries[parent.entry].depth + 1);
        entry.personal = m_entries[parent.entry].personal;
    } else {
        // As raízes além da pessoal foram escolhidas; na pessoal, as pastas padrão vêm antes
        entry.personal = parent.entry < -1;
    }
    entry.personal = entry.personal || listing.children.personal.contains(name);
    entry.next = parent.first;
    parent.first = qint32(m_entries.size());

    const auto length = qsizetype(std::strlen(name));
    entry.name = quint32(m_names.size());
    m_names.append(name, length + 1);
    const bool simple = std::none_of(name, name + length, [](char c) { return uchar(c) >= 128 || (c >= 'A' && c <= 'Z'); });
    if (simple) {
        entry.folded = entry.name;
    } else {
        entry.folded = quint32(m_names.size());
        const QByteArray folded = Text::folded(QString::fromUtf8(name, length)).toUtf8();
        m_names.append(folded.constData(), folded.size() + 1);
    }
    m_entries.push_back(entry);
    if (folder)
        enqueue(parent.first);
    match(parent.first);
}

void LocalIndex::enqueue(qint32 entry)
{
    if (m_entries[entry].depth + 1 < m_limits.depth)
        m_pending[m_entries[entry].personal ? 0 : 1].push_back(entry);
    else
        m_deep = true;
}

void LocalIndex::kill(qint32 entry)
{
    std::vector<qint32> doomed{entry};
    while (!doomed.empty()) {
        Entry &item = m_entries[doomed.back()];
        doomed.pop_back();
        if (item.dead)
            continue;
        item.dead = true;
        ++m_dead;
        if (item.record < 0)
            continue;
        m_folders[item.record].dead = true;
        for (qint32 child = m_folders[item.record].first; child >= 0; child = m_entries[child].next)
            doomed.push_back(child);
    }
}

void LocalIndex::killChildren(qint32 record)
{
    for (qint32 child = m_folders[record].first; child >= 0; child = m_entries[child].next)
        kill(child);
    m_folders[record].first = -1;
}

void LocalIndex::verify()
{
    if (m_check < m_checkEnd)
        return;    // a conferência anterior ainda não terminou
    // Uma pasta lida pela metade volta para a fila: o que falta dela pode ter mudado
    if (m_open.dir) {
        const qint32 record = m_open.record;
        const qint32 entry = m_folders[record].entry;
        close(&m_open);
        killChildren(record);
        m_folders[record].dead = true;
        if (entry >= 0)
            m_entries[entry].record = -1;
        m_pending[entry < 0 || m_entries[entry].personal ? 0 : 1].push_front(entry);
    }
    m_check = 0;
    m_checkEnd = qint32(m_folders.size());
}

// Confere uma pasta já lida e, se ela mudou, acerta só a diferença. Falso = cancelada no meio.
bool LocalIndex::refresh(qint32 record, const std::atomic_bool &cancelled)
{
    if (m_folders[record].dead)
        return true;
    const qint32 entry = m_folders[record].entry;
    const QByteArray path = pathOf(entry);
    struct stat info {};
    if (::lstat(path.constData(), &info) == 0 && m_folders[record].stamp != 0
        && m_folders[record].stamp == qint64(info.st_ctim.tv_sec) * 1000000000 + info.st_ctim.tv_nsec)
        return true;

    Listing listing;
    if (!open(entry, record, &listing)) {
        killChildren(record);
        return true;
    }
    struct Item { QByteArray name; bool folder; };
    std::vector<Item> items;
    auto *dir = static_cast<DIR *>(listing.dir);
    errno = 0;
    while (const dirent *item = ::readdir(dir)) {
        if ((items.size() & 0xff) == 0 && cancelled) {
            close(&listing);
            m_folders[record].stamp = 0;    // nada foi mudado; a próxima pesquisa lê de novo
            return false;
        }
        uchar type = item->d_type;
        if (wanted(listing, item->d_name, &type))
            items.push_back({item->d_name, type == DT_DIR});
        errno = 0;
    }
    m_failed = m_failed || errno != 0;

    QHash<QByteArray, qint32> known;
    for (qint32 child = m_folders[record].first; child >= 0; child = m_entries[child].next)
        known.insert(QByteArray(m_names.constData() + m_entries[child].name), child);
    std::vector<Item> added;
    qint32 first = -1;
    for (Item &item : items) {
        const auto old = known.constFind(item.name);
        if (old != known.constEnd() && m_entries[*old].folder == item.folder) {
            // Continua lá, com tudo o que já se sabe dela
            m_entries[*old].next = first;
            first = *old;
            known.erase(old);
        } else {
            added.push_back(std::move(item));
        }
    }
    m_folders[record].first = first;
    for (const qint32 gone : std::as_const(known))
        kill(gone);
    for (const Item &item : added)
        add(listing, item.name.constData(), item.folder);
    close(&listing);
    return true;
}

void LocalIndex::match(qint32 index)
{
    if (m_probe.isEmpty())
        return;
    const Entry &entry = m_entries[index];
    if (m_kind != FileKind::Any && entry.folder != FileTypes::folders(m_kind))
        return;
    const char *folded = m_names.constData() + entry.folded;
    if (entry.dead || !std::strstr(folded, m_probe.constData()))    // descarta quase tudo sem converter o texto
        return;
    int points = Text::fileNameScore(m_words, QString::fromUtf8(folded));
    if (points == 0 || !m_types.matches(m_kind, QString::fromUtf8(folded)))
        return;
    // Empate de nomes: pastas primeiro e o que está mais perto da pasta pessoal
    points = qMax(1, points - qMin(12, int(entry.depth) * 2) + (entry.folder ? 3 : 0));
    m_hits.push_back({points, index});
    // Mantém poucos candidatos, por maior que seja a pasta
    const size_t keep = size_t(m_limit) * 2;
    if (m_hits.size() >= keep * 8) {
        std::nth_element(m_hits.begin(), m_hits.begin() + qsizetype(keep), m_hits.end(), [](const Hit &a, const Hit &b) {
            return a.score != b.score ? a.score > b.score : a.entry < b.entry;
        });
        m_hits.resize(keep);
    }
}

QList<FileMatch> LocalIndex::best(int limit) const
{
    std::vector<Hit> hits = m_hits;
    std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        return a.score != b.score ? a.score > b.score : a.entry < b.entry;
    });
    QList<FileMatch> matches;
    for (const Hit &hit : hits) {
        if (matches.size() == limit)
            break;
        if (!m_entries[hit.entry].dead)
            matches.append({QFile::decodeName(pathOf(hit.entry)), m_entries[hit.entry].folder, hit.score});
    }
    return matches;
}

LocalIndex::Outcome LocalIndex::search(const QStringList &words, int limit, const std::atomic_bool &cancelled,
                                       const Report &report, FileKind kind)
{
    m_hits.clear();
    m_kind = kind;
    m_words = words;
    m_limit = limit;
    m_probe.clear();
    if (words.isEmpty() || limit <= 0) {
        report({}, true);
        return Outcome::Finished;
    }
    // A palavra mais longa é a que mais descarta
    m_probe = std::max_element(words.cbegin(), words.cend(), [](const QString &a, const QString &b) {
                  return a.size() < b.size();
              })->toUtf8();

    // O que já foi lido responde na hora; o disco vem depois
    for (qint32 i = 0; i < qint32(m_entries.size()); ++i) {
        if ((i & 0xfff) == 0 && cancelled)
            return Outcome::Cancelled;
        match(i);
    }
    if (!m_hits.empty())
        report(best(limit), false);
    return step(cancelled, report);
}

LocalIndex::Outcome LocalIndex::resume(const std::atomic_bool &cancelled, const Report &report)
{
    return step(cancelled, report);
}

LocalIndex::Outcome LocalIndex::read(const std::atomic_bool &cancelled)
{
    m_hits.clear();
    m_probe.clear();
    return step(cancelled, [](const QList<FileMatch> &, bool) {});
}

QStringList LocalIndex::files(FileKind kind, int limit, bool *more)
{
    // A leitura é em largura, então a ordem já é essa; as pastas padrão vêm antes das outras
    QStringList paths;
    *more = false;
    for (const bool personal : {true, false}) {
        for (qint32 i = 0; i < qint32(m_entries.size()); ++i) {
            const Entry &entry = m_entries[i];
            if (entry.dead || entry.folder || entry.personal != personal
                || !m_types.matches(kind, QString::fromUtf8(m_names.constData() + entry.folded)))
                continue;
            if (paths.size() == limit) {
                *more = true;
                return paths;
            }
            paths.append(QFile::decodeName(pathOf(i)));
        }
    }
    return paths;
}

LocalIndex::Outcome LocalIndex::step(const std::atomic_bool &cancelled, const Report &report)
{
    QElapsedTimer clock;
    clock.start();
    const auto paused = [&] {
        report(best(m_limit), false);
        return Outcome::Paused;
    };

    // 1) O que mudou desde a última conferência
    for (int steps = 1; m_check < m_checkEnd; ++steps) {
        if (cancelled)
            return Outcome::Cancelled;
        if ((steps & 0x3f) == 0 && clock.elapsed() > m_limits.milliseconds)
            return paused();
        if (!refresh(m_check, cancelled))
            return Outcome::Cancelled;
        ++m_check;
    }
    // Restos demais do que foi apagado, ou a folga ocupada por eles: começa de novo
    if (m_dead > qMax(4096, int(m_entries.size()) / 4) || (m_overflow && m_dead > 0))
        reset();

    // 2) Continua a leitura de onde ela parou
    qint64 reported = 0;
    size_t reportedHits = m_hits.size();
    for (int steps = 1; !m_full; ++steps) {
        if (cancelled)
            return Outcome::Cancelled;
        if ((steps & 0xff) == 0 && clock.elapsed() > m_limits.milliseconds)
            return paused();
        if (!m_open.dir && !openNext())
            break;
        errno = 0;
        const dirent *item = ::readdir(static_cast<DIR *>(m_open.dir));
        if (!item) {
            m_failed = m_failed || errno != 0;
            close(&m_open);
            continue;
        }
        uchar type = item->d_type;
        if (wanted(m_open, item->d_name, &type))
            add(m_open, item->d_name, type == DT_DIR);
        // Mostra o que apareceu, sem redesenhar a lista a cada arquivo
        if ((steps & 0xff) == 0 && m_hits.size() != reportedHits && clock.elapsed() - reported > 120) {
            reported = clock.elapsed();
            reportedHits = m_hits.size();
            report(best(m_limit), false);
        }
    }
    if (m_full) {
        close(&m_open);
        m_pending[0].clear();
        m_pending[1].clear();
    }
    report(best(m_limit), true);
    return Outcome::Finished;
}
