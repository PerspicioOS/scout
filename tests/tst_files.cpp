// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/filesprovider.h"
#include "providers/localindex.h"
#include "providers/mounttable.h"
#include "providers/pathrules.h"
#include "providers/opener.h"
#include "search/text.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTest>
#include <QThread>

#include <thread>

#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

class FakeOpener : public Opener
{
public:
    void openApplication(const QString &) override {}
    void openPath(const QString &path) override { opened = path; }
    QString opened;
};

class FakeIndex : public FileBackend
{
public:
    bool available() override { return usable; }
    QStringList candidates(const QStringList &words, int, FileKind, const std::atomic_bool &) override
    {
        ++calls;
        asked = words;
        return paths;
    }
    bool settled() override { return ready; }
    bool usable = true;
    bool ready = true;
    std::atomic_int calls = 0;
    QStringList asked;
    QStringList paths;
};

class TestFiles : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> dir;

    void touch(const QString &path)
    {
        QVERIFY(QDir(dir->path()).mkpath(QFileInfo(path).path()));
        QFile file(dir->filePath(path));
        QVERIFY(file.open(QIODevice::WriteOnly));
    }

    QByteArray root() const { return QFile::encodeName(dir->path()); }

    // Regras com a pasta temporária como pasta pessoal
    std::shared_ptr<PathRules> rules(const QByteArray &config = {}, const QByteArray &mounts = {})
    {
        PathRules::Setup setup;
        setup.home = dir->path();
        setup.configs = {"[Files]\n" + config};
        setup.mounts = MountTable(mounts);
        return std::make_shared<PathRules>(setup);
    }
    std::unique_ptr<LocalIndex> make(const std::shared_ptr<PathRules> &with, LocalIndex::Limits limits = {})
    {
        return std::make_unique<LocalIndex>(with, with->roots(), limits);
    }
    std::unique_ptr<LocalIndex> make(LocalIndex::Limits limits = {}) { return make(rules(), limits); }

    // Datas antigas, para a conferência confiar nelas (as recentes são sempre relidas). O ctime não pode ser
    // escolhido: só esperando.
    static void settle() { QTest::qWait(3100); }

    QStringList find(LocalIndex &index, const QString &query, int limit = 20)
    {
        const std::atomic_bool cancelled = false;
        QStringList names;
        index.search(Text::words(query), limit, cancelled, [&](const QList<FileMatch> &matches, bool) {
            names.clear();
            for (const FileMatch &match : matches)
                names.append(match.path.sliced(dir->path().size() + 1));
        });
        return names;
    }

private slots:
    void init() { dir = std::make_unique<QTemporaryDir>(); }

    // Pelo nome, com a base MIME do sistema
    void fileTypes_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QList<int>>("kinds");
        const auto row = [](const char *name, const QList<FileKind> &kinds) {
            QList<int> list;
            for (const FileKind kind : kinds)
                list.append(int(kind));
            QTest::newRow(name) << QString::fromUtf8(name) << list;
        };
        using K = FileKind;
        row("contrato.pdf", {K::Pdf, K::Documents});
        row("CONTRATO.PDF", {K::Pdf, K::Documents});
        row("praia.jpg", {K::Images});
        row("praia.webp", {K::Images});
        row("desenho.svg", {K::Images});
        row("viagem.mp4", {K::Videos});
        row("viagem.mkv", {K::Videos});
        row("rock.mp3", {K::Music});
        row("rock.flac", {K::Music});
        row("lista.m3u", {});
        row("relatório.docx", {K::Documents});
        row("relatório.odt", {K::Documents});
        row("tabela.xlsx", {K::Documents});
        row("tabela.ods", {K::Documents});
        row("aula.pptx", {K::Documents});
        row("aula.odp", {K::Documents});
        row("nota.txt", {K::Documents, K::Text});
        row("nota.md", {K::Documents, K::Text});
        row("dados.csv", {K::Documents, K::Text});
        row("main.cpp", {K::Code, K::Text});
        row("main.py", {K::Code, K::Text});
        row("app.ts", {K::Code, K::Text});
        row("Bar.qml", {K::Code, K::Text});
        row("Makefile", {K::Code, K::Text});
        row("CMakeLists.txt", {K::Code, K::Text});
        row("pacote.tar.gz", {});
        row("programa.exe", {});
        row("sem extensao", {});
        row("arquivo.inventada", {});
    }
    void fileTypes()
    {
        QFETCH(QString, name);
        QFETCH(QList<int>, kinds);
        FileTypes types;
        for (const FileKind kind : {FileKind::Pdf, FileKind::Images, FileKind::Videos, FileKind::Music, FileKind::Documents, FileKind::Code, FileKind::Text})
            QVERIFY2(types.matches(kind, name) == kinds.contains(int(kind)), qPrintable(u"%1 tipo %2"_s.arg(name).arg(int(kind))));
        QCOMPARE(types.consulted(), 1);
        QVERIFY(types.matches(FileKind::Any, name) && types.matches(FileKind::Files, name));
    }

    // Os filtros de tipo usam a mesma leitura: as pastas não são lidas de novo a cada um
    void typeFilters()
    {
        for (const char *name : {"viagem.pdf", "viagem.jpg", "viagem.mp4", "viagem.mp3", "viagem.odt", "viagem.py", "viagem.zip"})
            touch(u"Coisas/"_s + QString::fromLatin1(name));
        QVERIFY(QDir(dir->path()).mkpath(u"viagem.jpg.pasta/viagem.png"_s));    // uma pasta com nome de imagem
        FakeOpener opener;
        FilesProvider provider(&opener);
        FakeIndex index;
        const auto ask = [&](const char *filter) {
            QSignalSpy found(&provider, &SearchProvider::found);
            provider.search({u"viagem"_s, {u"viagem"_s}, QString::fromLatin1(filter)}, 1);
            for (int i = 0; i < 300 && (found.isEmpty() || !found.constLast().at(2).toBool()); ++i)
                QTest::qWait(10);
            QStringList names;
            for (const SearchResult &result : found.isEmpty() ? QList<SearchResult>() : found.constLast().at(1).value<QList<SearchResult>>())
                names.append(result.title);
            names.sort();
            return names.join(u' ');
        };
        const auto all = [&] {
            QCOMPARE(ask("pdf"), u"viagem.pdf"_s);
            QCOMPARE(ask("imagens"), u"viagem.jpg"_s);
            QCOMPARE(ask("videos"), u"viagem.mp4"_s);
            QCOMPARE(ask("musicas"), u"viagem.mp3"_s);
            QCOMPARE(ask("documentos"), u"viagem.odt viagem.pdf"_s);
            QCOMPARE(ask("codigo"), u"viagem.py"_s);
            QCOMPARE(ask("arquivos").split(u' ').size(), 7);
        };
        provider.setSource(rules(), nullptr);
        all();
        // E com as respostas de um índice, que devolve tudo misturado
        for (const char *name : {"pdf", "jpg", "mp4", "mp3", "odt", "py", "zip"})
            index.paths.append(dir->filePath(u"Coisas/viagem."_s + QString::fromLatin1(name)));
        index.paths.append(dir->filePath(u"viagem.jpg.pasta/viagem.png"_s));
        provider.setSource(rules(), &index);
        all();
    }

    void accentsAndCase()
    {
        touch(u"Documentos/Relatório ANUAL.pdf"_s);
        touch(u"Documentos/outro.txt"_s);
        const auto indexOwner = make();
        LocalIndex &index = *indexOwner;
        for (const QString &query : {u"relatorio"_s, u"RELATÓRIO"_s, u"anual rel"_s, u"latorio"_s, u"pdf"_s})
            QCOMPARE(find(index, query), QStringList{u"Documentos/Relatório ANUAL.pdf"_s});
        QVERIFY(find(index, u"relatorio mensal"_s).isEmpty());
        QVERIFY(!index.partial());
    }

    void foldersAndDepth()
    {
        touch(u"a/b/c/projeto.txt"_s);
        touch(u"projeto.txt"_s);
        touch(u"projeto/leia.txt"_s);
        const auto indexOwner = make();
        LocalIndex &index = *indexOwner;
        QCOMPARE(find(index, u"projeto"_s), QStringList({u"projeto"_s, u"projeto.txt"_s, u"a/b/c/projeto.txt"_s}));
    }

    void ignored()
    {
        touch(u".segredo/achado.txt"_s);
        touch(u".achado"_s);
        touch(u"node_modules/achado/index.js"_s);
        touch(u"visivel/achado.txt"_s);
        const auto indexOwner = make();
        LocalIndex &index = *indexOwner;
        QCOMPARE(find(index, u"achado"_s), QStringList{u"visivel/achado.txt"_s});
    }

    void linksDoNotLoop()
    {
        touch(u"pasta/arquivo.txt"_s);
        QVERIFY(QFile::link(dir->path(), dir->filePath(u"pasta/volta"_s)));
        const auto indexOwner = make();
        LocalIndex &index = *indexOwner;
        QCOMPARE(find(index, u"arquivo"_s), QStringList{u"pasta/arquivo.txt"_s});
        QCOMPARE(index.size(), 3);
    }

    void unreadableFolder()
    {
        touch(u"fechada/dentro.txt"_s);
        touch(u"aberta/dentro.txt"_s);
        QFile::setPermissions(dir->filePath(u"fechada"_s), {});
        const auto indexOwner = make();
        LocalIndex &index = *indexOwner;
        const QStringList found = find(index, u"dentro"_s);
        QFile::setPermissions(dir->filePath(u"fechada"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY(found.contains(u"aberta/dentro.txt"_s));
        LocalIndex missing(rules(), {root() + "/nao-existe"}, {});
        QVERIFY(find(missing, u"x"_s).isEmpty());
        QVERIFY(!missing.partial());
    }

    void limits()
    {
        for (int i = 0; i < 60; ++i)
            touch(u"p%1/item%1.txt"_s.arg(i));
        touch(u"1/2/3/4/fundo.txt"_s);
        const auto indexOwner = make({50, 3, 5000});
        LocalIndex &index = *indexOwner;
        QCOMPARE(find(index, u"item"_s, 5).size() <= 5, true);
        QCOMPARE(index.size(), 50);
        QVERIFY(index.partial());
        const auto shallowOwner = make({5000, 3, 5000});
        LocalIndex &shallow = *shallowOwner;
        QVERIFY(find(shallow, u"fundo"_s).isEmpty());
        QVERIFY(shallow.partial());
        const auto deepOwner = make();
        LocalIndex &deep = *deepOwner;
        QCOMPARE(find(deep, u"fundo"_s), QStringList{u"1/2/3/4/fundo.txt"_s});
        QVERIFY(!deep.partial());
        // Exatamente no limite, sem nada de fora, a leitura está completa
        const auto exact = make({deep.size(), 10, 5000});
        QCOMPARE(find(*exact, u"item"_s, 100).size(), 60);
        QVERIFY(!exact->partial());
    }

    void cancelledReadingContinuesLater()
    {
        for (int i = 0; i < 300; ++i)
            touch(u"p%1/item%1.txt"_s.arg(i));
        const auto indexOwner = make();
        LocalIndex &index = *indexOwner;
        std::atomic_bool cancelled = false;
        int reports = 0;
        // Interrompida no primeiro nome novo possível: nada de resposta final
        cancelled = true;
        QVERIFY(index.search({u"item"_s}, 400, cancelled, [&](const QList<FileMatch> &, bool) { ++reports; })
                == LocalIndex::Outcome::Cancelled);
        QCOMPARE(reports, 0);
        QVERIFY(index.partial());
        // A continuação acha tudo, uma vez só
        const QStringList all = find(index, u"item"_s, 400);
        QCOMPARE(all.size(), 300);
        QCOMPARE(QSet<QString>(all.cbegin(), all.cend()).size(), 300);
        QCOMPARE(index.size(), 600);
        QCOMPARE(find(index, u"item29"_s, 400).size(), 11);
        QCOMPARE(index.size(), 600);
    }

    void oddNames()
    {
        // Nome que não é UTF-8 válido: pode não ser achado, mas não atrapalha os outros
        const QByteArray raw = QFile::encodeName(dir->path()) + "/inv\xff\xfe" "alido.txt";
        FILE *file = fopen(raw.constData(), "w");
        if (file)
            fclose(file);
        touch(u"normal \"aspas\" (1) [x] *.txt"_s);
        const auto indexOwner = make();
        LocalIndex &index = *indexOwner;
        QCOMPARE(find(index, u"\"aspas\" *"_s).size(), 1);
        ::unlink(raw.constData());    // o Qt não consegue apagar este nome
    }

    void provider()
    {
        touch(u"Férias/Praia.JPG"_s);
        FakeOpener opener;
        FilesProvider provider(&opener);
        provider.setSource(rules(), nullptr);
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({u"praia"_s, {u"praia"_s}}, 7);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        QCOMPARE(found.constLast().at(0).toULongLong(), 7u);
        const auto results = found.constLast().at(1).value<QList<SearchResult>>();
        QCOMPARE(results.size(), 1);
        QCOMPARE(results[0].title, u"Praia.JPG"_s);
        QCOMPARE(results[0].icon, u"image-jpeg"_s);
        QVERIFY(results[0].subtitle.contains(u" — "_s));
        QVERIFY(results[0].subtitle.endsWith(u"Férias"_s));
        provider.activate(results[0]);
        QTRY_COMPARE(opener.opened, dir->filePath(u"Férias/Praia.JPG"_s));

        found.clear();
        provider.search({u"ferias"_s, {u"ferias"_s}}, 8);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        const auto folders = found.constLast().at(1).value<QList<SearchResult>>();
        QCOMPARE(folders.size(), 1);
        QCOMPARE(folders[0].icon, u"folder"_s);
        QVERIFY(folders[0].subtitle.startsWith(u"Pasta"_s));
    }

    void providerCancels()
    {
        touch(u"arquivo.txt"_s);
        FakeOpener opener;
        FilesProvider provider(&opener);
        provider.setSource(rules(), nullptr);
        QSignalSpy found(&provider, &SearchProvider::found);
        for (quint64 ticket = 1; ticket <= 50; ++ticket)
            provider.search({u"arquivo"_s, {u"arquivo"_s}}, ticket);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(0).toULongLong() == 50);
        found.clear();
        provider.search({u"arquivo"_s, {u"arquivo"_s}}, 51);
        provider.cancel();
        QTest::qWait(100);
        QCOMPARE(found.count(), 0);
        // Destruir com uma pesquisa em andamento não pode falhar
        provider.search({u"arquivo"_s, {u"arquivo"_s}}, 52);
    }

    void externalIndex()
    {
        touch(u"longe/Relatório.txt"_s);
        touch(u"Relatório"_s);
        FakeOpener opener;
        FakeIndex external;
        external.paths = {dir->filePath(u"longe/Relatório.txt"_s), dir->filePath(u"apagado relatorio.txt"_s),
                          dir->filePath(u"Relatório"_s), dir->filePath(u"nada a ver.txt"_s)};
        FilesProvider provider(&opener);
        provider.setSource(rules(), &external);
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({u"relatorio"_s, {u"relatorio"_s}}, 1);
        QTRY_COMPARE(found.count(), 1);
        auto results = found.constLast().at(1).value<QList<SearchResult>>();
        QCOMPARE(results.size(), 2);    // sem o que foi apagado nem o que não combina
        QCOMPARE(results[0].title, u"Relatório"_s);
        QCOMPARE(external.asked, QStringList{u"relatorio"_s});

        // Índice desligado nas configurações: vale a partir da próxima abertura, com a leitura própria
        external.usable = false;
        provider.prepare();
        found.clear();
        provider.search({u"relatorio"_s, {u"relatorio"_s}}, 2);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        results = found.constLast().at(1).value<QList<SearchResult>>();
        QCOMPARE(results.size(), 2);
        QCOMPARE(external.calls.load(), 1);
    }

    void kinds()
    {
        touch(u"projeto.txt"_s);
        for (int i = 0; i < 300; ++i)
            touch(u"muitos/projeto %1.txt"_s.arg(i));
        touch(u"longe/a/Projeto final/x"_s);
        const auto index = make();
        const std::atomic_bool cancelled = false;
        const auto ask = [&](FileKind kind) {
            QList<FileMatch> last;
            index->search({u"projeto"_s}, 4, cancelled, [&](const QList<FileMatch> &matches, bool) { last = matches; }, kind);
            return last;
        };
        // A pasta não some no meio de centenas de arquivos
        QCOMPARE(ask(FileKind::Folders).size(), 1);
        QVERIFY(ask(FileKind::Folders).constFirst().path.endsWith("/Projeto final"_L1));
        const QList<FileMatch> files = ask(FileKind::Files);
        QCOMPARE(files.size(), 4);
        QVERIFY(std::none_of(files.cbegin(), files.cend(), [](const FileMatch &match) { return match.folder; }));

        // Pelo índice externo, o mesmo
        FakeOpener opener;
        FakeIndex external;
        for (int i = 0; i < 300; ++i)
            external.paths.append(dir->filePath(u"muitos/projeto %1.txt"_s.arg(i)));
        external.paths.append(dir->filePath(u"longe/a/Projeto final"_s));
        FilesProvider provider(&opener);
        provider.setSource(rules(), &external);
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({u"projeto"_s, {u"projeto"_s}, u"pastas"_s}, 1);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        auto results = found.constLast().at(1).value<QList<SearchResult>>();
        QCOMPARE(results.size(), 1);
        QCOMPARE(results.constFirst().title, u"Projeto final"_s);
        found.clear();
        provider.search({u"projeto"_s, {u"projeto"_s}, u"arquivos"_s}, 2);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        QCOMPARE(found.constLast().at(1).value<QList<SearchResult>>().size(), 24);
    }

    // ---------- 0.1.1: etapas, mudanças no disco, regras e segurança ----------
    void stepsContinue()
    {
        for (int i = 0; i < 400; ++i)
            touch(u"p%1/item%1.txt"_s.arg(i));
        // 0 ms: cada etapa para na primeira olhada no relógio
        const auto index = make({120000, 10, 0});
        const std::atomic_bool cancelled = false;
        int finals = 0;
        const auto report = [&](const QList<FileMatch> &, bool finished) { finals += finished; };
        auto outcome = index->search({u"item"_s}, 500, cancelled, report);
        QVERIFY(outcome == LocalIndex::Outcome::Paused);
        QVERIFY(index->partial());
        QCOMPARE(finals, 0);
        int steps = 1;
        while (outcome == LocalIndex::Outcome::Paused && steps < 1000) {
            QTest::qWait(2);
            outcome = index->resume(cancelled, report);
            ++steps;
        }
        QVERIFY(outcome == LocalIndex::Outcome::Finished);
        QVERIFY(steps > 2);
        QCOMPARE(finals, 1);
        QCOMPARE(index->best(500).size(), 400);
        QVERIFY(!index->partial());
    }

    void changesAreNoticed()
    {
        touch(u"a/antigo.txt"_s);
        touch(u"a/some.txt"_s);
        touch(u"b/c/fundo.txt"_s);
        const auto index = make();
        QCOMPARE(find(*index, u"txt"_s).size(), 3);

        touch(u"a/criado novo.txt"_s);
        touch(u"b/pasta nova/dentro novo.txt"_s);
        QVERIFY(QFile::rename(dir->filePath(u"a/antigo.txt"_s), dir->filePath(u"a/renomeado.txt"_s)));
        QVERIFY(QFile::remove(dir->filePath(u"a/some.txt"_s)));
        QVERIFY(QDir().rename(dir->filePath(u"b/c"_s), dir->filePath(u"a/movida"_s)));
        index->verify();
        QStringList novo = find(*index, u"novo"_s);
        novo.sort();
        QCOMPARE(novo, QStringList({u"a/criado novo.txt"_s, u"b/pasta nova/dentro novo.txt"_s}));
        QVERIFY(find(*index, u"antigo"_s).isEmpty());
        QVERIFY(find(*index, u"some"_s).isEmpty());
        QCOMPARE(find(*index, u"renomeado"_s), QStringList{u"a/renomeado.txt"_s});
        QCOMPARE(find(*index, u"fundo"_s), QStringList{u"a/movida/fundo.txt"_s});
        QVERIFY(!index->partial());

        // Arquivo vira pasta com o mesmo nome, e uma pasta é trocada por outra igual
        QVERIFY(QFile::remove(dir->filePath(u"a/renomeado.txt"_s)));
        touch(u"a/renomeado.txt/interno.txt"_s);
        QVERIFY(QDir(dir->filePath(u"a/movida"_s)).removeRecursively());
        touch(u"a/movida/substituto.txt"_s);
        index->verify();
        QCOMPARE(find(*index, u"interno"_s), QStringList{u"a/renomeado.txt/interno.txt"_s});
        QCOMPARE(find(*index, u"substituto"_s), QStringList{u"a/movida/substituto.txt"_s});
        QVERIFY(find(*index, u"fundo"_s).isEmpty());
        // Nada repetido nem esquecido: é igual a uma leitura do zero
        const auto fresh = make();
        QStringList before = find(*index, u"txt"_s, 100);
        QStringList after = find(*fresh, u"txt"_s, 100);
        before.sort();
        after.sort();
        QCOMPARE(before, after);
        QCOMPARE(index->size(), fresh->size());
    }

    void onlyWhatChangedIsReadAgain()
    {
        for (int i = 0; i < 50; ++i)
            touch(u"p%1/item%1.txt"_s.arg(i));
        settle();
        const auto index = make();
        find(*index, u"item"_s);
        const int reads = index->foldersRead();
        QCOMPARE(reads, 51);
        find(*index, u"txt"_s);    // sem conferência, nem toca no disco
        index->verify();
        find(*index, u"item"_s);
        QCOMPARE(index->foldersRead(), reads);
        touch(u"p7/outro.txt"_s);
        index->verify();
        QCOMPARE(find(*index, u"outro"_s), QStringList{u"p7/outro.txt"_s});
        QCOMPARE(index->foldersRead(), reads + 1);
    }

    void permissionChangeIsNoticed()
    {
        if (::geteuid() == 0)
            QSKIP("o administrador lê pastas sem permissão");
        touch(u"fechada/dentro.txt"_s);
        QFile::setPermissions(dir->filePath(u"fechada"_s), {});
        settle();
        const auto index = make();
        QVERIFY(find(*index, u"dentro"_s).isEmpty());
        QFile::setPermissions(dir->filePath(u"fechada"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        index->verify();
        QCOMPARE(find(*index, u"dentro"_s), QStringList{u"fechada/dentro.txt"_s});
    }

    // Mudanças ao acaso, com cancelamentos no meio: o resultado é sempre o de uma leitura do zero
    void randomChanges()
    {
        QRandomGenerator random(20261229);
        const auto name = [&] { return u"d%1/d%2/f%3.txt"_s.arg(random.bounded(6)).arg(random.bounded(6)).arg(random.bounded(8)); };
        for (int i = 0; i < 80; ++i)
            touch(name());
        const auto index = make();
        for (int round = 0; round < 60; ++round) {
            for (int i = 0; i < 6; ++i) {
                const QString path = name();
                switch (random.bounded(4)) {
                case 0: touch(path); break;
                case 1: QFile::remove(dir->filePath(path)); break;
                case 2: QDir(dir->filePath(path.section(u'/', 0, 1))).removeRecursively(); break;
                case 3: QDir().rename(dir->filePath(path.section(u'/', 0, 1)), dir->filePath(u"d%1/m%2"_s.arg(random.bounded(6)).arg(round * 10 + i))); break;
                }
            }
            index->verify();
            // Interrompe num ponto qualquer
            std::atomic_bool cancelled = false;
            std::thread stopper([&, wait = random.bounded(300)] {
                QThread::usleep(wait);
                cancelled = true;
            });
            index->search({u"txt"_s}, 500, cancelled, [](const QList<FileMatch> &, bool) {});
            stopper.join();
            index->verify();
            find(*index, u"f"_s, 500);    // termina a conferência que estava no meio
            index->verify();
            QStringList got = find(*index, u"txt"_s, 500);
            const auto fresh = make();
            QStringList expected = find(*fresh, u"txt"_s, 500);
            got.sort();
            expected.sort();
            QCOMPARE(got, expected);
            QCOMPARE(index->size(), fresh->size());
        }
    }

    void createdAfterTheLimit()
    {
        for (int i = 0; i < 100; ++i)
            touch(u"p/item%1.txt"_s.arg(i));
        const auto index = make({60, 10, 5000});
        find(*index, u"item"_s);
        QVERIFY(index->partial());
        touch(u"recente.txt"_s);
        index->verify();
        QCOMPARE(find(*index, u"recente"_s), QStringList{u"recente.txt"_s});
        QVERIFY(index->partial());
    }

    void excludedFolders()
    {
        touch(u"Privado/achado.txt"_s);
        touch(u"Privado/liberado/achado.txt"_s);
        touch(u"Projetos/build/achado.txt"_s);
        touch(u"Projetos/achado.iso"_s);
        touch(u"Projetos/achado.txt"_s);
        const auto with = rules("# comentário\nExclude=~/Privado/\nExclude=build\nExclude = *.iso\nInclude=~/Privado/liberado\n");
        const auto index = make(with);
        QStringList found = find(*index, u"achado"_s);
        found.sort();
        QCOMPARE(found, QStringList({u"Privado/liberado/achado.txt"_s, u"Projetos/achado.txt"_s}));
        QVERIFY(!with->check(dir->filePath(u"Privado/achado.txt"_s)).valid);
        QVERIFY(!with->check(dir->filePath(u"Privado"_s)).valid);
        QVERIFY(!with->check(dir->filePath(u"Projetos/build/achado.txt"_s)).valid);
        QVERIFY(!with->check(dir->filePath(u"Projetos/achado.iso"_s)).valid);
        QVERIFY(with->check(dir->filePath(u"Privado/liberado/achado.txt"_s)).valid);

        // Só o que foi escolhido
        const auto only = make(rules("Exclude=~\nInclude=~/Projetos\n"));
        QCOMPARE(find(*only, u"achado"_s).size(), 3);
    }

    void cachesAndSystemTrees()
    {
        touch(u"alvo/debug/achado.txt"_s);
        QFile tag(dir->filePath(u"alvo/CACHEDIR.TAG"_s));
        QVERIFY(tag.open(QIODevice::WriteOnly));
        tag.write("Signature: 8a477f597d28d172789f06886806bc55\n# teste\n");
        tag.close();
        touch(u"falso/CACHEDIR.TAG"_s);    // sem a assinatura, é uma pasta como outra qualquer
        touch(u"falso/achado.txt"_s);
        touch(u"chroot/usr/lib/os-release"_s);
        touch(u"chroot/etc/achado.txt"_s);
        const auto with = rules();
        const auto index = make(with);
        QCOMPARE(find(*index, u"achado"_s), QStringList{u"falso/achado.txt"_s});
        QCOMPARE(find(*index, u"alvo"_s), QStringList{u"alvo"_s});    // a pasta em si continua na busca
        QVERIFY(!with->check(dir->filePath(u"alvo/debug/achado.txt"_s)).valid);
        QVERIFY(!with->check(dir->filePath(u"chroot/etc/achado.txt"_s)).valid);
        QVERIFY(with->check(dir->filePath(u"alvo"_s)).valid);
        // Escolhida pela pessoa, é lida
        const auto chosen = make(rules("Include=~/alvo/debug\n"));
        QCOMPARE(find(*chosen, u"achado"_s).size(), 2);
    }

    void links()
    {
        QTemporaryDir outside;
        QFile secret(outside.filePath(u"segredo.txt"_s));
        QVERIFY(secret.open(QIODevice::WriteOnly));
        secret.close();
        touch(u"docs/real.txt"_s);
        touch(u".oculta/chave.txt"_s);
        const auto link = [&](const QString &target, const QString &name) { QVERIFY(QFile::link(target, dir->filePath(name))); };
        link(dir->filePath(u"docs/real.txt"_s), u"bom.txt"_s);
        link(u"docs"_s, u"pasta boa"_s);
        link(outside.filePath(u"segredo.txt"_s), u"fora.txt"_s);
        link(outside.path(), u"pasta fora"_s);
        link(dir->filePath(u".oculta/chave.txt"_s), u"oculto.txt"_s);
        link(u"nada"_s, u"quebrado.txt"_s);
        link(u"volta2.txt"_s, u"volta1.txt"_s);
        link(u"volta1.txt"_s, u"volta2.txt"_s);
        link(u"/proc/self/environ"_s, u"proc.txt"_s);
        const auto with = rules({}, "1 0 0:1 / / rw - ext4 a a\n2 1 0:2 / /proc rw - proc proc rw\n");
        const auto valid = [&](const QString &name) { return with->check(dir->filePath(name)).valid; };
        QVERIFY(valid(u"bom.txt"_s));
        QVERIFY(valid(u"pasta boa"_s));
        QVERIFY(with->check(dir->filePath(u"pasta boa"_s)).folder);
        for (const QString &name : {u"fora.txt"_s, u"pasta fora"_s, u"pasta fora/segredo.txt"_s, u"oculto.txt"_s,
                                    u"quebrado.txt"_s, u"volta1.txt"_s, u"proc.txt"_s, u"docs/../../.."_s, u"nao existe"_s})
            QVERIFY2(!valid(name), qPrintable(name));
        QVERIFY(!with->check(u"relativo.txt"_s).valid);
        // Com o destino autorizado, o mesmo atalho vale
        const auto wider = rules("Include=" + QFile::encodeName(outside.path()) + "\n");
        QVERIFY(wider->check(dir->filePath(u"fora.txt"_s)).valid);
        QCOMPARE(make(wider)->partial(), true);    // ainda não lida
    }

    void unreadableAndSpecialFiles()
    {
        touch(u"fechado.txt"_s);
        QFile::setPermissions(dir->filePath(u"fechado.txt"_s), {});
        QCOMPARE(::mkfifo(QFile::encodeName(dir->filePath(u"cano.txt"_s)).constData(), 0600), 0);
        const auto with = rules();
        QVERIFY(!with->check(dir->filePath(u"fechado.txt"_s)).valid || ::geteuid() == 0);
        QVERIFY(!with->check(dir->filePath(u"cano.txt"_s)).valid);
        QVERIFY(find(*make(with), u"cano"_s).isEmpty());
    }

    void mountTable()
    {
        const MountTable table("22 1 0:20 / / rw,relatime shared:1 - btrfs /dev/sda2 rw\n"
                               "30 22 0:30 / /home/ana/Meu\\040NAS rw shared:2 master:3 - nfs4 servidor:/x rw\n"
                               "31 22 0:31 / /home/ana/nuvem rw - fuse.rclone r: rw\n"
                               "32 22 8:17 / /mnt/windows rw - fuseblk /dev/sdb1 rw\n"
                               "33 22 0:33 / /mnt/auto rw - autofs systemd-1 rw\n"
                               "34 33 8:33 / /mnt/auto rw - ext4 /dev/sdc1 rw\n"
                               "35 22 0:35 / /mnt/auto2 rw - autofs systemd-1 rw\n"
                               "linha estragada\n");
        QVERIFY(table.known());
        QVERIFY(table.local("/home/ana"));
        QVERIFY(!table.local("/home/ana/Meu NAS"));
        QVERIFY(!table.local("/home/ana/Meu NAS/a/b"));
        QVERIFY(table.local("/home/ana/Meu NAS2"));
        QVERIFY(!table.local("/home/ana/nuvem/x"));
        QVERIFY(table.local("/mnt/windows/Users"));
        QVERIFY(table.local("/mnt/auto/x"));      // já montado: vale o que ficou por cima
        QVERIFY(!table.local("/mnt/auto2/x"));    // entrar provocaria a montagem
        QVERIFY(MountTable::current().known());
        QVERIFY(!MountTable::current().local("/proc/self"));
    }

    void remoteMountsAreNotTouched()
    {
        touch(u"nas/achado.txt"_s);
        touch(u"aqui/achado.txt"_s);
        QVERIFY(QFile::link(dir->filePath(u"nas/achado.txt"_s), dir->filePath(u"atalho achado.txt"_s)));
        const auto with = rules("Include=~/nas\n", "1 0 0:1 / / rw - ext4 a a\n2 1 0:2 / " + root() + "/nas rw - nfs4 s:/ rw\n");
        const auto index = make(with);
        QStringList found = find(*index, u"achado"_s);
        found.sort();
        QCOMPARE(found, QStringList({u"aqui/achado.txt"_s, u"atalho achado.txt"_s}));    // o atalho cai na conferência
        QVERIFY(!with->check(dir->filePath(u"atalho achado.txt"_s)).valid);
        QVERIFY(!with->check(dir->filePath(u"nas"_s)).valid);
        QCOMPARE(index->foldersRead(), 2);
        QVERIFY(!index->partial());    // é uma regra, não uma falha
    }

    void configuration()
    {
        // Os arquivos de verdade, nas pastas XDG isoladas do teste
        const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        const auto write = [&](const QString &name, const QByteArray &text) {
            QVERIFY(QDir().mkpath(QFileInfo(config + u'/' + name).path()));
            QFile file(config + u'/' + name);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(text);
        };
        const QByteArray home = QFile::encodeName(QDir::homePath());
        const QByteArray extra = root();
        QVERIFY(QDir().mkpath(QDir::homePath() + u"/Docs, meus"_s));
        QVERIFY(QDir().mkpath(QDir::homePath() + u"/Fora"_s));
        const QByteArray before = PathRules::currentSignature();
        auto with = PathRules::load();
        QCOMPARE(with->roots(), QByteArrayList{home});
        QVERIFY(with->allows(home + "/Docs, meus/x"));

        write(u"scout/scout.conf"_s, "Exclude=antes da seção\n[Files]\nInclude=" + extra + "\nExclude=$HOME/Fora\nInclude=relativo\nExclude=a/b\nlixo\n");
        write(u"baloofilerc"_s, "[Basic Settings]\nexclude folders=/\n[General]\nexclude folders[$e]=$HOME/Docs\\, meus/,/nada\n");
        QVERIFY(PathRules::currentSignature() != before);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"linha ignorada: Exclude=antes"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"linha ignorada: lixo"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"Include ignorado.*relativo"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"Exclude ignorado.*a/b"_s));
        with = PathRules::load();
        QCOMPARE(with->roots(), QByteArrayList({home, extra}));
        QCOMPARE(with->outsideBaloo(), QByteArrayList{extra});
        QVERIFY(!with->allows(home + "/Docs, meus/x"));    // excluída na Pesquisa de arquivos do KDE
        QVERIFY(!with->allows(home + "/Fora/x"));
        QVERIFY(with->allows(home + "/outra/x"));
        QVERIFY(with->allows(extra + "/x"));
        QVERIFY(!with->allows("/etc/passwd"));
        QVERIFY(QFile::remove(config + u"/scout/scout.conf"_s));
        QVERIFY(QFile::remove(config + u"/baloofilerc"_s));
    }

    void standardFoldersOutsideHome()
    {
        QTemporaryDir disk;
        QVERIFY(QDir(disk.path()).mkpath(u"Documentos"_s));
        touch(u"z/achado.txt"_s);
        touch(u"Imagens/sub/achado.txt"_s);
        QFile file(disk.filePath(u"Documentos/achado.txt"_s));
        QVERIFY(file.open(QIODevice::WriteOnly));
        PathRules::Setup setup;
        setup.home = dir->path();
        setup.personal = {dir->path(), dir->filePath(u"Imagens"_s), disk.filePath(u"Documentos"_s), dir->filePath(u"nao existe"_s)};
        const PathRules with(setup);
        QCOMPARE(with.roots(), QByteArrayList({root(), QFile::encodeName(disk.filePath(u"Documentos"_s))}));
        QCOMPARE(with.childrenOf(root()).personal, QByteArrayList{"Imagens"});
        QVERIFY(with.check(disk.filePath(u"Documentos/achado.txt"_s)).valid);
    }

    void homeIsALink()
    {
        touch(u"disco/ana/Docs/achado.txt"_s);
        QVERIFY(QFile::link(dir->filePath(u"disco/ana"_s), dir->filePath(u"casa"_s)));
        PathRules::Setup setup;
        setup.home = dir->filePath(u"casa"_s);
        const PathRules with(setup);
        QCOMPARE(with.roots(), QByteArrayList{root() + "/disco/ana"});
        QVERIFY(with.allows(with.normalized(root() + "/casa/Docs/achado.txt")));
        QVERIFY(with.check(dir->filePath(u"casa/Docs/achado.txt"_s)).valid);
    }

    void deletedResultsGiveRoom()
    {
        // Os 20 melhores são atalhos quebrados: antes, a lista saía vazia
        for (int i = 0; i < 20; ++i)
            QVERIFY(QFile::link(u"nada"_s, dir->filePath(u"achado %1"_s.arg(i))));
        touch(u"x/y/z/meu achado.txt"_s);
        FakeOpener opener;
        FilesProvider provider(&opener);
        provider.setSource(rules(), nullptr);
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({u"achado"_s, {u"achado"_s}}, 1);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        QCOMPARE(found.constLast().at(1).value<QList<SearchResult>>().size(), 1);
    }

    void indexFollowsTheSameRules()
    {
        touch(u"Privado/achado.txt"_s);
        touch(u".oculto/achado.txt"_s);
        touch(u"node_modules/achado.txt"_s);
        touch(u"aqui/achado.txt"_s);
        QTemporaryDir disk;
        QFile other(disk.filePath(u"achado no disco.txt"_s));
        QVERIFY(other.open(QIODevice::WriteOnly));
        FakeOpener opener;
        FakeIndex external;
        for (const QString &name : {u"Privado/achado.txt"_s, u".oculto/achado.txt"_s, u"node_modules/achado.txt"_s, u"aqui/achado.txt"_s})
            external.paths.append(dir->filePath(name));
        external.paths.append(u"/etc/achado.txt"_s);
        FilesProvider provider(&opener);
        // O índice não conhece a pasta acrescentada; o Scout a lê e junta os dois
        provider.setSource(rules("Exclude=~/Privado\nInclude=" + QFile::encodeName(disk.path()) + "\n"), &external);
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({u"achado"_s, {u"achado"_s}}, 1);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        QStringList titles;
        for (const auto &result : found.constLast().at(1).value<QList<SearchResult>>())
            titles.append(result.target);
        titles.sort();
        QStringList expected{dir->filePath(u"aqui/achado.txt"_s), disk.filePath(u"achado no disco.txt"_s)};
        expected.sort();
        QCOMPARE(titles, expected);
        QVERIFY(!found.constLast().at(3).toBool());

        // Primeira indexação em andamento: a resposta é parcial
        external.ready = false;
        found.clear();
        provider.search({u"achado"_s, {u"achado"_s}}, 2);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        QVERIFY(found.constLast().at(3).toBool());
    }

    void providerContinuesInSteps()
    {
        for (int i = 0; i < 3000; ++i)
            touch(u"p%1/item%1.txt"_s.arg(i));
        touch(u"p1/q/r/s/agulha.txt"_s);
        FakeOpener opener;
        FilesProvider provider(&opener);
        provider.setSource(rules(), nullptr, {120000, 10, 1});
        QSignalSpy found(&provider, &SearchProvider::found);
        QList<SearchResult> results;
        bool warned = false;
        // Cada pesquisa avança algumas etapas; a seguinte continua, sem recomeçar
        for (quint64 ticket = 1; ticket <= 60 && results.isEmpty(); ++ticket) {
            found.clear();
            provider.search({u"agulha"_s, {u"agulha"_s}}, ticket);
            QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
            results = found.constLast().at(1).value<QList<SearchResult>>();
            if (results.isEmpty())
                QVERIFY2(found.constLast().at(3).toBool(), "vazio sem avisar que é parcial");
            warned = warned || found.constLast().at(3).toBool();
        }
        QCOMPARE(results.size(), 1);
        QVERIFY(warned);
    }

    void cancelStopsAContinuation()
    {
        for (int i = 0; i < 1500; ++i)
            touch(u"p%1/item%1.txt"_s.arg(i));
        FakeOpener opener;
        FilesProvider provider(&opener);
        provider.setSource(rules(), nullptr, {120000, 10, 0});
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({u"nada disso"_s, {u"nada"_s}}, 1);
        QTRY_VERIFY(!found.isEmpty());    // já avisou que é parcial e está entre etapas
        found.clear();
        QElapsedTimer clock;
        clock.start();
        provider.cancel();
        touch(u"depois.txt"_s);
        provider.setSource(rules(), nullptr);    // espera a linha de trabalho
        QVERIFY2(clock.elapsed() < 250, qPrintable(QString::number(clock.elapsed())));
        QTest::qWait(150);
        QCOMPARE(found.count(), 0);
    }

    void providerSeesChanges()
    {
        touch(u"um achado.txt"_s);
        FakeOpener opener;
        FilesProvider provider(&opener);
        provider.setSource(rules(), nullptr);
        QSignalSpy found(&provider, &SearchProvider::found);
        const auto titles = [&](quint64 ticket) {
            found.clear();
            provider.search({u"achado"_s, {u"achado"_s}}, ticket);
            [&] { QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool()); }();
            QStringList names;
            for (const auto &result : found.constLast().at(1).value<QList<SearchResult>>())
                names.append(result.title);
            names.sort();
            return names;
        };
        QCOMPARE(titles(1), QStringList{u"um achado.txt"_s});
        touch(u"outro achado.txt"_s);
        QFile::remove(dir->filePath(u"um achado.txt"_s));
        provider.prepare();    // a barra abriu de novo
        QCOMPARE(titles(2), QStringList{u"outro achado.txt"_s});
        // Com a barra aberta, uma pesquisa depois de 2 s também confere
        touch(u"terceiro achado.txt"_s);
        QTest::qWait(2100);
        QCOMPARE(titles(3), QStringList({u"outro achado.txt"_s, u"terceiro achado.txt"_s}));
        provider.release();
        QCOMPARE(titles(4).size(), 2);
    }

    void openingIsCheckedAgain()
    {
        touch(u"alvo.txt"_s);
        FakeOpener opener;
        FilesProvider provider(&opener);
        provider.setSource(rules(), nullptr);
        QSignalSpy found(&provider, &SearchProvider::found);
        QSignalSpy failed(&provider, &SearchProvider::failed);
        provider.search({u"alvo"_s, {u"alvo"_s}}, 1);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        const SearchResult result = found.constLast().at(1).value<QList<SearchResult>>().value(0);
        QVERIFY(!result.target.isEmpty());
        // Trocado por um atalho para fora depois de aparecer na lista
        QFile::remove(result.target);
        QVERIFY(QFile::link(u"/etc/passwd"_s, result.target));
        provider.activate(result);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(opener.opened.isEmpty());
        QFile::remove(result.target);
        provider.activate(result);
        QTRY_COMPARE(failed.count(), 2);
        touch(u"alvo.txt"_s);
        provider.activate(result);
        QTRY_COMPARE(opener.opened, result.target);
        QCOMPARE(failed.count(), 2);
        // Destruído logo depois de abrir
        provider.activate(result);
    }

    // Só informa; a rapidez depende do computador. SCOUT_BENCH=1 cria 100 mil arquivos.
    void largeFolder()
    {
        if (!qEnvironmentVariableIsSet("SCOUT_BENCH"))
            QSKIP("medição: SCOUT_BENCH=1");
        for (int i = 0; i < 1000; ++i) {
            QVERIFY(QDir(dir->path()).mkpath(u"Pasta %1"_s.arg(i)));
            for (int j = 0; j < 100; ++j) {
                QFile file(dir->filePath(u"Pasta %1/Relatório %2.pdf"_s.arg(i).arg(i * 100 + j)));
                QVERIFY(file.open(QIODevice::WriteOnly));
            }
        }
        const auto indexOwner = make();
        LocalIndex &index = *indexOwner;
        QElapsedTimer clock;
        clock.start();
        QCOMPARE(find(index, u"99999"_s).size(), 1);
        qInfo("primeira pesquisa, lendo %d nomes: %.1f ms", index.size(), double(clock.nsecsElapsed()) / 1e6);
        clock.start();
        QCOMPARE(find(index, u"77777"_s).size(), 1);
        qInfo("seguinte, uma ocorrência: %.1f ms", double(clock.nsecsElapsed()) / 1e6);
        clock.start();
        QCOMPARE(find(index, u"relatorio"_s).size(), 20);
        qInfo("seguinte, todas combinam: %.1f ms", double(clock.nsecsElapsed()) / 1e6);
        settle();
        index.verify();
        find(index, u"77777"_s);    // as pastas recém-criadas são lidas de novo uma vez
        index.verify();
        const int reads = index.foldersRead();
        clock.start();
        QCOMPARE(find(index, u"77777"_s).size(), 1);
        qInfo("conferência de 1001 pastas sem mudança: %.1f ms, %d relidas", double(clock.nsecsElapsed()) / 1e6, index.foldersRead() - reads);
        touch(u"Pasta 500/novidade.pdf"_s);
        index.verify();
        clock.start();
        QCOMPARE(find(index, u"novidade"_s).size(), 1);
        qInfo("conferência com uma mudança: %.1f ms, %d relida", double(clock.nsecsElapsed()) / 1e6, index.foldersRead() - reads);
    }
};

QTEST_GUILESS_MAIN(TestFiles)
#include "tst_files.moc"
