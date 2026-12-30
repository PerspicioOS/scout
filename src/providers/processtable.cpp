// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/processtable.h"

#include "providers/configvalue.h"
#include "search/text.h"

#include <QElapsedTimer>
#include <QFile>

#include <algorithm>
#include <cerrno>
#include <climits>

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
constexpr unsigned KernelThread = 0x00200000;    // PF_KTHREAD
constexpr int NameLimit = 15;                    // o kernel corta o nome aqui
}

ProcessTable::ProcessTable(const QByteArray &proc)
    : m_proc(proc)
{
}

QByteArray ProcessTable::read(int pid, const char *file) const
{
    const QByteArray path = m_proc + '/' + QByteArray::number(pid) + '/' + file;
    const int fd = ::open(path.constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return {};
    char buffer[4096];
    ssize_t length;
    do {
        length = ::read(fd, buffer, sizeof buffer);
    } while (length < 0 && errno == EINTR);
    ::close(fd);
    return length > 0 ? QByteArray(buffer, length) : QByteArray();
}

bool ProcessTable::readStat(int pid, Stat *stat) const
{
    const QByteArray text = read(pid, "stat");
    // O nome pode ter espaços e parênteses: vale o último ')'
    const qsizetype open = text.indexOf('(');
    const qsizetype close = text.lastIndexOf(')');
    if (open < 0 || close < open)
        return false;
    const QByteArrayList fields = text.sliced(close + 1).simplified().split(' ');
    if (fields.size() < 22)
        return false;    // campos 3 a 24
    bool ok[5];
    stat->name = text.sliced(open + 1, close - open - 1);
    stat->flags = fields.at(6).toUInt(&ok[0]);
    stat->ticks = fields.at(11).toULongLong(&ok[1]) + fields.at(12).toULongLong(&ok[2]);
    stat->start = fields.at(19).toULongLong(&ok[3]);
    stat->pages = fields.at(21).toLongLong(&ok[4]);
    return std::all_of(std::begin(ok), std::end(ok), [](bool value) { return value; });
}

// Convenção do systemd: app[-iniciador]-<ID>-<número>.scope ou app[-iniciador]-<ID>[@...].service, com os hífens
// do próprio ID escritos como \x2d
QString ProcessTable::applicationFromCgroup(const QByteArray &text)
{
    QByteArray path;
    const QByteArrayList lines = text.split('\n');
    for (const QByteArray &line : lines) {
        if (line.startsWith("0::"))
            path = line.sliced(3);
    }
    QByteArray found;
    const QByteArrayList units = path.split('/');
    for (const QByteArray &unit : units) {
        const qsizetype dot = unit.lastIndexOf('.');
        if (!unit.startsWith("app-") || dot < 4)
            continue;
        QByteArray id = unit.sliced(4, dot - 4);
        const QByteArray type = unit.sliced(dot);
        if (type == ".scope" && id.contains('-'))
            id.truncate(id.lastIndexOf('-'));
        else if (type == ".service")
            id = id.left(id.indexOf('@') < 0 ? id.size() : id.indexOf('@'));
        else
            continue;
        id = id.sliced(id.lastIndexOf('-') + 1);
        if (!id.isEmpty())
            found = id;
    }
    QByteArray plain;
    for (qsizetype i = 0; i < found.size(); ++i) {
        bool ok = false;
        const int code = found.at(i) == '\\' && i + 3 < found.size() && found.at(i + 1) == 'x' ? found.sliced(i + 2, 2).toInt(&ok, 16) : 0;
        plain += ok ? char(code) : found.at(i);
        i += ok ? 3 : 0;
    }
    return QString::fromUtf8(plain);
}

QList<ProcessTable::Process> ProcessTable::find(const QStringList &words, int limit, const std::atomic_bool &cancelled,
                                                bool *partial) const
{
    QList<Process> found;
    *partial = false;
    DIR *dir = ::opendir(m_proc.constData());
    if (!dir) {
        *partial = true;
        return found;
    }
    QElapsedTimer clock;
    clock.start();
    const qint64 page = ::sysconf(_SC_PAGESIZE);
    int seen = 0;
    while (const dirent *entry = ::readdir(dir)) {
        bool number = false;
        const int pid = QByteArray(entry->d_name).toInt(&number);
        if (!number || pid <= 0)
            continue;
        if (cancelled) {
            ::closedir(dir);
            return {};
        }
        if (++seen > MaxProcesses || clock.hasExpired(MaxMilliseconds)) {
            *partial = true;
            break;
        }
        Stat stat;
        if (!readStat(pid, &stat) || (stat.flags & KernelThread))
            continue;    // terminou durante a leitura, ou é uma tarefa do kernel
        Process process;
        process.pid = pid;
        process.start = stat.start;
        process.ticks = stat.ticks;
        process.memory = stat.pages > 0 ? stat.pages * page : -1;
        process.name = QString::fromUtf8(stat.name);
        if (stat.name.size() == NameLimit) {
            // O resto do nome vem do programa, quando o kernel deixa ver e o começo é o mesmo
            char target[PATH_MAX];
            const QByteArray link = m_proc + '/' + QByteArray::number(pid) + "/exe";
            const ssize_t length = ::readlink(link.constData(), target, sizeof target);
            QByteArray program = length > 0 ? QByteArray(target, length) : QByteArray();
            if (program.endsWith(" (deleted)"))
                program.chop(10);
            program = program.sliced(program.lastIndexOf('/') + 1);
            if (program.startsWith(stat.name))
                process.name = QString::fromUtf8(program);
        }
        process.app = applicationFromCgroup(read(pid, "cgroup"));
        if (words.isEmpty()) {
            process.score = 50;
        } else {
            process.score = Text::score(words, Text::folded(process.name));
            // O aplicativo a que ele pertence vale um pouco menos: "firefox" também acha "Isolated Web Co"
            process.score = qMax(process.score, Text::score(words, Text::folded(process.app)) - 10);
            if (words.size() == 1 && words.constFirst() == QString::number(pid))
                process.score = 100;
            if (process.score <= 0)
                continue;
        }
        found.append(process);
    }
    ::closedir(dir);
    std::sort(found.begin(), found.end(), [](const Process &a, const Process &b) {
        return a.score != b.score ? a.score > b.score : a.memory != b.memory ? a.memory > b.memory : a.pid < b.pid;
    });
    if (found.size() > limit)
        found.resize(limit);
    return found;
}

ProcessTable::Metric ProcessTable::preferredMetric()
{
    const QByteArray chosen = configValue(u"Perspicio/Pulse.conf"_s, "processes", "memory");
    return chosen == "pss" ? Metric::Pss : chosen == "uss" ? Metric::Uss : Metric::Rss;
}

void ProcessTable::refine(QList<Process> *processes, Metric metric, const std::atomic_bool &cancelled) const
{
    if (metric == Metric::Rss)
        return;
    QElapsedTimer clock;
    clock.start();
    for (Process &process : *processes) {
        if (cancelled || clock.hasExpired(MaxRefining))
            return;
        qint64 kilobytes = -1;
        const QByteArrayList lines = read(process.pid, "smaps_rollup").split('\n');
        for (const QByteArray &line : lines) {
            const bool counts = metric == Metric::Pss ? line.startsWith("Pss:")
                                                      : line.startsWith("Private_Clean:") || line.startsWith("Private_Dirty:");
            if (!counts)
                continue;
            bool ok = false;
            const qint64 value = line.sliced(line.indexOf(':') + 1).simplified().split(' ').constFirst().toLongLong(&ok);
            if (ok)
                kilobytes = qMax<qint64>(0, kilobytes) + value;
        }
        if (kilobytes > 0) {
            process.memory = kilobytes * 1024;
            process.metric = metric;
        }
    }
}

void ProcessTable::measure(QList<Process> *processes, qint64 elapsedMs) const
{
    const double total = double(elapsedMs) / 1000 * double(::sysconf(_SC_CLK_TCK)) * double(qMax(1L, ::sysconf(_SC_NPROCESSORS_ONLN)));
    const qint64 page = ::sysconf(_SC_PAGESIZE);
    QList<Process> running;
    for (Process process : std::as_const(*processes)) {
        Stat stat;
        if (!readStat(process.pid, &stat) || stat.start != process.start)
            continue;
        if (total > 0 && stat.ticks >= process.ticks)
            process.cpu = qMin(100.0, 100.0 * double(stat.ticks - process.ticks) / total);
        if (process.metric == Metric::Rss)
            process.memory = stat.pages > 0 ? stat.pages * page : -1;
        running.append(process);
    }
    *processes = running;
}

bool ProcessTable::alive(int pid, quint64 start) const
{
    Stat stat;
    return readStat(pid, &stat) && stat.start == start;
}
