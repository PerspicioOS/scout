// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Locais, favoritos do Fine e o terminal: o que aparece, o que as regras escondem e o que é aberto.
#include "providers/filesprovider.h"
#include "providers/opener.h"
#include "providers/placesprovider.h"
#include "search/filters.h"
#include "search/searchengine.h"
#include "search/text.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class FakeOpener : public Opener
{
public:
    bool hasFiles() const override { return fine; }
    bool hasTerminal() const override { return vox; }
    void openPath(const QString &path) override { done.append(u"abrir "_s + path); }
    void revealPath(const QString &path) override { done.append(u"mostrar "_s + path); }
    void openTerminal(const QString &folder) override { done.append(u"terminal "_s + folder); }
    bool fine = true, vox = true;
    QStringList done;
};

class TestPlaces : public QObject
{
    Q_OBJECT

    const QString home = QDir::homePath();
    const QString strange = home + u"/Meus \"projetos\" $(touch x); 'é' %f\\n"_s;

    void config(const QString &path, const QByteArray &content)
    {
        const QString full = home + "/.config/"_L1 + path;
        QVERIFY(QDir().mkpath(QFileInfo(full).path()));
        QFile file(full);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(content);
    }
    // Do mesmo jeito que o Fine 0.2.1 grava
    void favorites(const QStringList &paths)
    {
        QSettings settings(u"Perspicio"_s, u"Fine"_s);
        settings.setValue("favorites/paths"_L1, paths);
        settings.sync();
        QCOMPARE(settings.fileName(), home + "/.config/Perspicio/Fine.conf"_L1);
    }
    static QList<SearchResult> ask(SearchProvider &provider, const QString &text, const QString &filter)
    {
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({text, Text::words(text), filter}, 1);
        for (int i = 0; i < 300 && (found.isEmpty() || !found.constLast().at(2).toBool()); ++i)
            QTest::qWait(10);
        return found.isEmpty() ? QList<SearchResult>() : found.constLast().at(1).value<QList<SearchResult>>();
    }
    static QStringList targets(const QList<SearchResult> &results)
    {
        QStringList paths;
        for (const SearchResult &result : results)
            paths.append(result.target);
        return paths;
    }

private slots:
    void initTestCase()
    {
        for (const QString &folder : {u"Documentos/Projetos"_s, u"Downloads"_s, u"Imagens"_s, u"Música"_s, u"Vídeos"_s, u"Mesa"_s,
                                      u"Privado"_s, u".oculta"_s, u"build"_s})
            QVERIFY(QDir(home).mkpath(folder));
        QVERIFY(QDir().mkdir(strange));
        config(u"user-dirs.dirs"_s, "XDG_DOCUMENTS_DIR=\"$HOME/Documentos\"\nXDG_DOWNLOAD_DIR=\"$HOME/Downloads\"\n"
                                    "XDG_PICTURES_DIR=\"$HOME/Imagens\"\nXDG_MUSIC_DIR=\"$HOME/Música\"\nXDG_VIDEOS_DIR=\"$HOME/Vídeos\"\n"
                                    "XDG_DESKTOP_DIR=\"$HOME/Mesa\"\n");
    }
    void init()
    {
        QFile::remove(home + "/.config/Perspicio/Fine.conf"_L1);
        QFile::remove(home + "/.config/scout/scout.conf"_L1);
    }

    void standardFolders()
    {
        FakeOpener opener;
        PlacesProvider provider(&opener);
        provider.prepare();
        const QList<SearchResult> all = ask(provider, {}, u"locais"_s);
        QCOMPARE(targets(all), (QStringList{home, home + "/Documentos"_L1, home + "/Downloads"_L1, home + "/Imagens"_L1,
                                            home + u"/Música"_s, home + u"/Vídeos"_s, home + "/Mesa"_L1}));
        QCOMPARE(all.at(6).title, u"Área de trabalho"_s);
        QCOMPARE(all.at(0).subtitle, u"Local — ~"_s);
        // Nome, sem acento, nome da pasta e outros nomes
        const QList<QPair<QString, QString>> wanted{{u"downloads"_s, u"/Downloads"_s}, {u"musica"_s, u"/Música"_s}, {u"mesa"_s, u"/Mesa"_s},
                                                    {u"desktop"_s, u"/Mesa"_s}, {u"area de trabalho"_s, u"/Mesa"_s}, {u"pasta pessoal"_s, {}},
                                                    {u"home"_s, {}}, {u"pictures"_s, u"/Imagens"_s}, {u"vid"_s, u"/Vídeos"_s}};
        for (const auto &[text, folder] : wanted) {
            const QList<SearchResult> results = ask(provider, text, {});
            QVERIFY2(!results.isEmpty(), qPrintable(text));
            QCOMPARE(results.constFirst().target, home + folder);
        }
        // Na pesquisa comum, um pedaço no meio do nome não conta
        QVERIFY(ask(provider, u"age"_s, {}).isEmpty());
        QCOMPARE(ask(provider, u"age"_s, u"locais"_s).size(), 1);
    }

    void removedFolder()
    {
        QVERIFY(QDir().rmdir(home + "/Downloads"_L1));
        FakeOpener opener;
        PlacesProvider provider(&opener);
        provider.prepare();
        QVERIFY(ask(provider, u"downloads"_s, u"locais"_s).isEmpty());
        QVERIFY(QDir().mkdir(home + "/Downloads"_L1));
        provider.prepare();
        QCOMPARE(ask(provider, u"downloads"_s, u"locais"_s).size(), 1);
    }

    void fineFavorites()
    {
        QTemporaryDir outside;
        favorites({home + "/Documentos/Projetos"_L1, home + "/Documentos"_L1, strange, outside.path(), u"/não/existe"_s, u"relativa"_s,
                   home + "/.config"_L1});
        QCOMPARE(PlacesProvider::fineFavorites().size(), 6);
        FakeOpener opener;
        PlacesProvider provider(&opener);
        provider.prepare();
        QStringList paths = targets(ask(provider, {}, u"locais"_s)).sliced(7);
        // Repetidos, inexistentes e pastas técnicas ficam de fora; fora da pasta pessoal pode, porque foi escolhida
        QCOMPARE(paths, (QStringList{home + "/Documentos/Projetos"_L1, strange, outside.path()}));
        const SearchResult result = ask(provider, u"projetos"_s, {}).constFirst();
        QCOMPARE(result.title, u"Projetos"_s);
        QVERIFY(result.subtitle.startsWith(u"Favorito do Fine"_s));
        // Sem o Fine, os favoritos dele não valem
        opener.fine = false;
        provider.prepare();
        QCOMPARE(ask(provider, {}, u"locais"_s).size(), 7);
    }

    void brokenFavorites()
    {
        FakeOpener opener;
        for (const QByteArray &content : {QByteArray(), QByteArray("[favorites]\n"), QByteArray("lixo\0\xff\xfe=", 8), QByteArray("[favorites]\npaths=@Variant(\\0)\n"),
                                          QByteArray(2 * 1024 * 1024, 'x')}) {
            config(u"Perspicio/Fine.conf"_s, content);
            PlacesProvider provider(&opener);
            provider.prepare();
            QCOMPARE(ask(provider, {}, u"locais"_s).size(), 7);
        }
    }

    void neverWritten()
    {
        favorites({strange});
        const QString file = home + "/.config/Perspicio/Fine.conf"_L1;
        const QDateTime before = QFileInfo(file).lastModified();
        const QStringList files = QDir(home + "/.config/Perspicio"_L1).entryList(QDir::Files | QDir::Hidden);
        QTest::qWait(20);
        QCOMPARE(PlacesProvider::fineFavorites(), QStringList{strange});
        QCOMPARE(QFileInfo(file).lastModified(), before);
        QCOMPARE(QDir(home + "/.config/Perspicio"_L1).entryList(QDir::Files | QDir::Hidden), files);
    }

    void exclusions()
    {
        favorites({home + "/Privado"_L1, home + "/build"_L1, home + "/.oculta"_L1});
        config(u"scout/scout.conf"_s, "[Files]\nExclude=~/Privado\nExclude=build\nExclude=~/Imagens\nInclude=~/.oculta\n");
        FakeOpener opener;
        PlacesProvider provider(&opener);
        provider.prepare();
        const QStringList paths = targets(ask(provider, {}, u"locais"_s));
        QVERIFY(!paths.contains(home + "/Privado"_L1) && !paths.contains(home + "/build"_L1) && !paths.contains(home + "/Imagens"_L1));
        QVERIFY(paths.contains(home + "/.oculta"_L1));
    }

    void includedFolder()
    {
        QTemporaryDir disk;
        QVERIFY(QDir(disk.path()).mkdir(u"Trabalho"_s));
        config(u"scout/scout.conf"_s, "[Files]\nInclude=" + QFile::encodeName(disk.path()) + "/Trabalho\n");
        FakeOpener opener;
        PlacesProvider provider(&opener);
        provider.prepare();
        // "Área de trabalho" também combina, com menos pontos
        const QList<SearchResult> results = ask(provider, u"trabalho"_s, u"locais"_s);
        QCOMPARE(results.size(), 2);
        QVERIFY(results.constLast().score > results.constFirst().score);
        QCOMPARE(results.constLast().target, disk.path() + "/Trabalho"_L1);
        QVERIFY(results.constLast().subtitle.startsWith(u"Local acrescentado"_s));
    }

    void actions()
    {
        favorites({strange});
        FakeOpener opener;
        PlacesProvider provider(&opener);
        provider.prepare();
        const SearchResult result = ask(provider, u"projetos"_s, {}).constFirst();
        QCOMPARE(result.copy, strange);
        QVERIFY(result.alternate && result.terminal);
        QVERIFY(result.hint.contains(u"Ctrl+Shift+Enter"_s));
        provider.activate(result);
        provider.activateAlternate(result);
        provider.activateTerminal(result);
        QTRY_COMPARE(opener.done, (QStringList{u"abrir "_s + strange, u"mostrar "_s + strange, u"terminal "_s + strange}));
        // Sem o Vox, a ação não é oferecida
        opener.vox = false;
        QVERIFY(!ask(provider, u"projetos"_s, {}).constFirst().terminal);
        QVERIFY(!provider.serves(u"terminal"_s) && provider.serves(u"locais"_s));
    }

    void removedBeforeOpening()
    {
        QVERIFY(QDir().mkdir(home + "/Passageira"_L1));
        favorites({home + "/Passageira"_L1});
        FakeOpener opener;
        PlacesProvider provider(&opener);
        provider.prepare();
        const SearchResult result = ask(provider, u"passageira"_s, {}).constFirst();
        QVERIFY(QDir().rmdir(home + "/Passageira"_L1));
        QSignalSpy failed(&provider, &SearchProvider::failed);
        provider.activateTerminal(result);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(opener.done.isEmpty());
    }

    // "@terminal": locais e pastas, sem repetir e sem arquivos
    void terminalFolders()
    {
        QFile file(home + "/Documentos/Projetos.txt"_L1);
        QVERIFY(file.open(QIODevice::WriteOnly));
        favorites({home + "/Documentos/Projetos"_L1});
        FakeOpener opener;
        SearchEngine engine;
        engine.addProvider(std::make_unique<PlacesProvider>(&opener));
        engine.addProvider(std::make_unique<FilesProvider>(&opener));
        engine.prepare();
        engine.setQuery(u"@terminal"_s);
        QTRY_VERIFY(engine.results().size() == 8);
        QCOMPARE(engine.results().constFirst().target, home);
        engine.setQuery(u"@terminal projetos"_s);
        QTRY_VERIFY(!engine.searching());
        QCOMPARE(targets(engine.results()), (QStringList{home + "/Documentos/Projetos"_L1, strange}));
        for (const SearchResult &result : engine.results())
            engine.activate(result);
        QTRY_COMPARE(opener.done.size(), 2);
        opener.done.sort();
        QCOMPARE(opener.done, (QStringList{u"terminal "_s + home + "/Documentos/Projetos"_L1, u"terminal "_s + strange}));

        // Os tipos, com a mesma leitura
        engine.setQuery(u"@arquivos projetos"_s);
        QTRY_VERIFY(!engine.searching());
        QCOMPARE(targets(engine.results()), QStringList{file.fileName()});
        opener.done.clear();
        QVERIFY(engine.activateTerminal(engine.results().constFirst()));    // o terminal na pasta do arquivo
        QTRY_COMPARE(opener.done, QStringList{u"terminal "_s + home + "/Documentos"_L1});
        engine.setQuery(u"@pastas projetos"_s);
        QTRY_VERIFY(!engine.searching());
        QCOMPARE(targets(engine.results()).size(), 2);
        // Na pesquisa comum, a pasta favorita aparece uma vez só
        engine.setQuery(u"projetos"_s);
        QTRY_VERIFY(!engine.searching());
        QCOMPARE(targets(engine.results()).count(home + "/Documentos/Projetos"_L1), 1);
        QCOMPARE(engine.results().size(), 3);
    }

    void releaseAndCancel()
    {
        FakeOpener opener;
        PlacesProvider provider(&opener);
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.prepare();
        provider.search({u"doc"_s, {u"doc"_s}}, 1);
        provider.cancel();
        QTest::qWait(100);
        QVERIFY(found.isEmpty());
        provider.release();
        QCOMPARE(ask(provider, u"doc"_s, {}).size(), 1);    // lê de novo
    }
};

QTEST_GUILESS_MAIN(TestPlaces)
#include "tst_places.moc"
