// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Processos: numa árvore /proc de mentira e na de verdade.
#include "providers/opener.h"
#include "providers/processprovider.h"
#include "search/text.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <ctime>
#include <unistd.h>

using namespace Qt::StringLiterals;

class FakeOpener : public Opener
{
public:
    bool hasMonitor() const override { return pulse; }
    bool showsProcess() const override { return shows; }
    void openProcess(int pid) override { opened = pid; }
    bool pulse = true, shows = true;
    int opened = 0;
};

class TestProcesses : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> dir;

    void write(int pid, const char *file, const QByteArray &content)
    {
        const QString folder = dir->filePath(QString::number(pid));
        QVERIFY(QDir().mkpath(folder));
        QFile out(folder + u'/' + QLatin1StringView(file));
        QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        out.write(content);
    }
    void process(int pid, const QByteArray &name, qint64 pages, quint64 start = 100, quint64 ticks = 10, unsigned flags = 0, const QByteArray &app = {})
    {
        QByteArrayList fields{"S", "1", "1", "1", "0", "-1", QByteArray::number(flags), "0", "0", "0", "0", QByteArray::number(ticks), "0", "0", "0",
                              "20", "0", "1", "0", QByteArray::number(start), "1000000", QByteArray::number(pages), "18446744073709551615"};
        write(pid, "stat", QByteArray::number(pid) + " (" + name + ") " + fields.join(' ') + '\n');
        write(pid, "cmdline", "programa\0--senha=segredo\0");
        if (!app.isEmpty())
            write(pid, "cgroup", "0::/user.slice/user-1000.slice/user@1000.service/app.slice/" + app + '\n');
    }
    ProcessTable table() const { return ProcessTable(QFile::encodeName(dir->path())); }
    QList<ProcessTable::Process> find(const QString &text, int limit = 24)
    {
        const std::atomic_bool cancelled = false;
        bool partial = false;
        return table().find(Text::words(text), limit, cancelled, &partial);
    }

private slots:
    void init() { dir = std::make_unique<QTemporaryDir>(); }

    void names()
    {
        process(10, "firefox-esr", 5000, 100, 10, 0, "app-firefox\\x2desr-1234.scope");
        process(11, "Isolated Web Co", 9000, 100, 10, 0, "app-firefox\\x2desr-1234.scope");
        process(12, "nome (com) par", 10);
        process(13, "kworker/0:1", 0, 5, 0, 0x00200000);
        QVERIFY(QDir(dir->path()).mkdir(u"self"_s));
        write(14, "stat", "14 (cortado");
        auto found = find(u"firefox"_s);
        QCOMPARE(found.size(), 2);
        QCOMPARE(found.at(0).pid, 10);    // o nome vale mais do que o aplicativo a que pertence
        QCOMPARE(found.at(0).app, u"firefox-esr"_s);
        QCOMPARE(found.at(0).memory, 5000 * ::sysconf(_SC_PAGESIZE));
        QCOMPARE(find(u"com"_s).constFirst().name, u"nome (com) par"_s);
        QVERIFY(find(u"kworker"_s).isEmpty());
        QCOMPARE(find(u"12"_s).constFirst().pid, 12);
        QVERIFY(find(u"segredo"_s).isEmpty());    // os argumentos não são lidos
        // Sem texto, os que mais usam memória
        found = find({});
        QCOMPARE(found.size(), 3);
        QCOMPARE(found.at(0).pid, 11);
        QCOMPARE(find({}, 1).size(), 1);
    }

    void cgroups()
    {
        const auto app = [](const char *unit) { return ProcessTable::applicationFromCgroup(QByteArray("0::/user.slice/app.slice/") + unit + '\n'); };
        QCOMPARE(app("app-org.kde.dolphin-4321.scope"), u"org.kde.dolphin"_s);
        QCOMPARE(app("app-gnome-firefox-99.scope"), u"firefox"_s);
        QCOMPARE(app("app-scout@autostart.service"), u"scout"_s);
        QCOMPARE(app("app-a\\x2db@1f.service"), u"a-b"_s);
        QCOMPARE(app("dbus.service"), QString());
        QCOMPARE(app("app-x.slice"), QString());
        for (const QByteArray &text : {QByteArray(), QByteArray("0::"), QByteArray("0::/app-"), QByteArray("0::/app-.scope"), QByteArray("0::/app-\\x.scope"),
                                       QByteArray("0::/app-\\x2-1.scope"), QByteArray("1:cpu:/app-a-1.scope\n")})
            ProcessTable::applicationFromCgroup(text);
        QCOMPARE(ProcessTable::applicationFromCgroup("1:cpu:/app-a-1.scope\n"), QString());
    }

    void cpuOnlyAfterTwoReadings()
    {
        process(10, "conta", 100, 100, 1000);
        process(11, "termina", 100);
        process(12, "trocado", 100, 100);
        QList<ProcessTable::Process> list = find({});
        QCOMPARE(list.size(), 3);
        for (const auto &item : std::as_const(list))
            QVERIFY(item.cpu < 0);
        const long hertz = ::sysconf(_SC_CLK_TCK), cores = ::sysconf(_SC_NPROCESSORS_ONLN);
        process(10, "conta", 200, 100, quint64(1000 + hertz));    // um núcleo inteiro por um segundo
        QVERIFY(QDir(dir->filePath(u"11"_s)).removeRecursively());
        process(12, "trocado", 100, 999);    // o PID passou para outro processo
        table().measure(&list, 1000);
        QCOMPARE(list.size(), 1);
        QCOMPARE(list.constFirst().cpu, 100.0 / double(cores));
        QCOMPARE(list.constFirst().memory, 200 * ::sysconf(_SC_PAGESIZE));
        QVERIFY(table().alive(10, 100) && !table().alive(12, 100) && !table().alive(11, 100));
    }

    void provider()
    {
        process(10, "firefox-esr", 50000, 100);
        process(11, "firefox-esr", 100, 100);
        FakeOpener opener;
        ProcessProvider provider(&opener);
        provider.setTable(table(), 400);
        QVERIFY(provider.serves(u"processos"_s) && !provider.serves({}));
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({u"firefox"_s, {u"firefox"_s}, u"processos"_s}, 5);
        QTRY_COMPARE(found.count(), 1);
        QVERIFY(!found.at(0).at(2).toBool());
        auto results = found.at(0).at(1).value<QList<SearchResult>>();
        QCOMPARE(results.size(), 2);
        QCOMPARE(results.at(0).title, u"firefox-esr"_s);
        QVERIFY(results.at(0).subtitle.contains(u"PID 10"_s) && results.at(0).subtitle.contains(u" · RSS "_s) && results.at(0).subtitle.contains(u"MiB"_s) && !results.at(0).subtitle.contains(u"CPU"_s));
        QVERIFY(!results.at(0).subtitle.contains(u"segredo"_s));
        QVERIFY(!results.at(0).icon.isEmpty());
        // Um deles termina antes da segunda leitura
        QVERIFY(QDir(dir->filePath(u"11"_s)).removeRecursively());
        QTRY_COMPARE(found.count(), 2);
        QVERIFY(found.at(1).at(2).toBool());
        results = found.at(1).at(1).value<QList<SearchResult>>();
        QCOMPARE(results.size(), 1);
        QVERIFY(results.at(0).subtitle.contains(u"CPU"_s));
        // Nada mais é lido depois disso
        QTest::qWait(600);
        QCOMPARE(found.count(), 2);

        provider.activate(results.at(0));
        QCOMPARE(opener.opened, 10);
        opener.opened = 0;
        QVERIFY(QDir(dir->filePath(u"10"_s)).removeRecursively());
        QSignalSpy failed(&provider, &SearchProvider::failed);
        provider.activate(results.at(0));
        QCOMPARE(failed.count(), 1);
        QCOMPARE(opener.opened, 0);
        opener.pulse = false;
        QVERIFY(!provider.serves(u"processos"_s));
    }

    void memoryMetrics()
    {
        const std::atomic_bool go = false;
        process(10, "grande", 50000);
        write(10, "smaps_rollup", "55d0-7ffc ---p 00000000 00:00 0 [rollup]\nRss:  200000 kB\nPss:  102400 kB\nPss_Dirty: 5 kB\nPrivate_Clean:  1024 kB\nPrivate_Dirty:  2048 kB\n");
        process(11, "negado", 1000);    // sem smaps_rollup, como o de outro usuário
        process(12, "zumbi", 0);
        QList<ProcessTable::Process> list = find({});
        table().refine(&list, ProcessTable::Metric::Pss, go);
        QCOMPARE(list.at(0).memory, 102400ll * 1024);
        QCOMPARE(list.at(0).metric, ProcessTable::Metric::Pss);
        QCOMPARE(list.at(1).metric, ProcessTable::Metric::Rss);
        QCOMPARE(list.at(1).memory, 1000 * ::sysconf(_SC_PAGESIZE));
        QCOMPARE(list.at(2).memory, -1);
        // A segunda leitura não troca o PSS pelo RSS
        table().measure(&list, 100);
        QCOMPARE(list.at(0).memory, 102400ll * 1024);
        list = find({});
        table().refine(&list, ProcessTable::Metric::Uss, go);
        QCOMPARE(list.at(0).memory, 3072ll * 1024);

        // A escolha feita no Pulse
        const QString config = QDir::homePath() + "/.config/Perspicio/Pulse.conf"_L1;
        QVERIFY(QDir().mkpath(QFileInfo(config).path()));
        QCOMPARE(ProcessTable::preferredMetric(), ProcessTable::Metric::Rss);
        QFile file(config);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[outra]\nmemory=uss\n[processes]\nmemory=pss\n");
        file.close();
        QCOMPARE(ProcessTable::preferredMetric(), ProcessTable::Metric::Pss);
        FakeOpener opener;
        ProcessProvider provider(&opener);
        provider.setTable(table(), 10);
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({{}, {}, u"processos"_s}, 1);
        QTRY_COMPARE(found.count(), 2);
        const auto results = found.at(1).at(1).value<QList<SearchResult>>();
        QVERIFY2(results.at(0).subtitle.contains(u"PID 10 · PSS 100"_s), qPrintable(results.at(0).subtitle));
        QVERIFY2(results.at(1).subtitle.contains(u"PID 11 · RSS "_s), qPrintable(results.at(1).subtitle));
        QVERIFY2(results.at(2).subtitle.contains(u"memória indisponível"_s), qPrintable(results.at(2).subtitle));
        QFile::remove(config);
    }

    void cancelled()
    {
        for (int pid = 1; pid <= 200; ++pid)
            process(pid, "item", pid);
        FakeOpener opener;
        ProcessProvider provider(&opener);
        provider.setTable(table(), 100);
        QSignalSpy found(&provider, &SearchProvider::found);
        for (quint64 ticket = 1; ticket <= 50; ++ticket)
            provider.search({u"item"_s, {u"item"_s}, u"processos"_s}, ticket);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        for (const auto &answer : found)
            QCOMPARE(answer.at(0).toULongLong(), 50ull);
        // Fechar a barra durante a espera da segunda leitura
        found.clear();
        provider.search({u"item"_s, {u"item"_s}, u"processos"_s}, 60);
        QTRY_COMPARE(found.count(), 1);
        provider.cancel();
        QTest::qWait(200);
        QCOMPARE(found.count(), 1);
    }

    void noProc()
    {
        FakeOpener opener;
        ProcessProvider provider(&opener);
        provider.setTable(ProcessTable("/nao/existe"), 10);
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({{}, {}, u"processos"_s}, 1);
        QTRY_COMPARE(found.count(), 1);
        QVERIFY(found.at(0).at(2).toBool() && found.at(0).at(3).toBool());
    }

    // O /proc deste computador, com um processo que nasce e termina durante a pesquisa
    void realSystem()
    {
        QProcess child;
        child.start(u"sleep"_s, {u"30"_s});
        QVERIFY(child.waitForStarted());
        QTRY_VERIFY(QFile::symLinkTarget(u"/proc/%1/exe"_s.arg(child.processId())).contains("sleep"_L1)
                    || !QFile::exists(u"/proc/%1/stat"_s.arg(child.processId())));
        const ProcessTable real;
        const std::atomic_bool cancelled = false;
        bool partial = false;
        QElapsedTimer clock;
        clock.start();
        QList<ProcessTable::Process> found = real.find({QString::number(child.processId())}, 24, cancelled, &partial);
        qInfo("uma leitura de /proc: %.1f ms", double(clock.nsecsElapsed()) / 1e6);
        QVERIFY(!partial);
        const auto it = std::find_if(found.cbegin(), found.cend(), [&](const auto &item) { return item.pid == child.processId(); });
        QVERIFY(it != found.cend());
        QVERIFY(real.alive(it->pid, it->start));
        const int pid = it->pid;
        const quint64 start = it->start;
        child.kill();
        child.waitForFinished();
        real.measure(&found, 100);
        QVERIFY(std::none_of(found.cbegin(), found.cend(), [&](const auto &item) { return item.pid == pid; }));
        QVERIFY(!real.alive(pid, start));
    }
};

QTEST_MAIN(TestProcesses)
#include "tst_processes.moc"
