// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Catálogo da PStore: o plugin de verdade, num banco com as mesmas tabelas da PStore 0.1.8 e em bancos com defeito.
#include "providers/opener.h"
#include "providers/storeprovider.h"
#include "search/text.h"

#include <QDir>
#include <QFile>
#include <QPluginLoader>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <sqlite3.h>

using namespace Qt::StringLiterals;
using State = StoreBackend::State;

class FakeOpener : public Opener
{
public:
    bool hasStore() const override { return true; }
    bool showsStoreApp() const override { return page; }
    void openStore(const QString &app) override { opened = app; ++count; }
    bool page = true;
    QString opened;
    int count = 0;
};

class TestStore : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> dir;
    StoreBackend *backend = nullptr;
    const std::atomic_bool go = false;

    // As instruções do pstore-backend index (src/backend/index.cpp)
    static constexpr const char *Schema = R"(
CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE apps(id INTEGER PRIMARY KEY, key TEXT NOT NULL UNIQUE, name TEXT NOT NULL, summary TEXT NOT NULL,
    icon TEXT NOT NULL, categories INTEGER NOT NULL, local INTEGER NOT NULL DEFAULT 0);
CREATE TABLE offers(id INTEGER PRIMARY KEY, app INTEGER NOT NULL REFERENCES apps(id), format TEXT NOT NULL,
    ref TEXT NOT NULL, appstream_id TEXT NOT NULL, origin TEXT NOT NULL, scope TEXT NOT NULL,
    version TEXT NOT NULL, license TEXT NOT NULL, homepage TEXT NOT NULL, developer TEXT NOT NULL,
    summary TEXT NOT NULL, description TEXT NOT NULL, desktop_id TEXT NOT NULL,
    screenshots TEXT NOT NULL, local INTEGER NOT NULL DEFAULT 0);
CREATE TABLE installed(format TEXT NOT NULL, ref TEXT NOT NULL, scope TEXT NOT NULL, version TEXT NOT NULL,
    origin TEXT NOT NULL DEFAULT '', PRIMARY KEY(format, ref, scope)) WITHOUT ROWID;
CREATE VIRTUAL TABLE search USING fts5(name, alt, keywords, summary, content='', tokenize='unicode61 remove_diacritics 2', prefix='2 3 4');
CREATE INDEX offers_app ON offers(app);
)";

    static void run(sqlite3 *db, const QByteArray &sql)
    {
        char *error = nullptr;
        if (sqlite3_exec(db, sql.constData(), nullptr, nullptr, &error) != SQLITE_OK)
            QFAIL(error);
    }
    static void app(sqlite3 *db, int id, const QByteArray &key, const QByteArray &name, const QByteArray &summary, const QByteArray &icon,
                    const QByteArrayList &formats, bool installed = false)
    {
        const QByteArray number = QByteArray::number(id);
        run(db, "INSERT INTO apps VALUES(" + number + ",'" + key + "','" + name + "','" + summary + "','" + icon + "',0,0)");
        run(db, "INSERT INTO search(rowid,name,alt,keywords,summary) VALUES(" + number + ",'" + name + "','" + key + "','','" + summary + "')");
        for (const QByteArray &format : formats)
            run(db, "INSERT INTO offers(app,format,ref,appstream_id,origin,scope,version,license,homepage,developer,summary,description,desktop_id,screenshots)"
                    " VALUES(" + number + ",'" + format + "','" + key + "','','','','','','','','','','','[]')");
        if (installed)
            run(db, "INSERT INTO installed(format,ref,scope,version) VALUES('" + formats.constFirst() + "','" + key + "','','1')");
    }
    void create(const QString &file, bool other = false)
    {
        QFile::remove(file);
        sqlite3 *db = nullptr;
        QCOMPARE(sqlite3_open(QFile::encodeName(file).constData(), &db), SQLITE_OK);
        run(db, Schema);
        run(db, "BEGIN");
        if (other) {
            app(db, 1, "outro", "Blender Novo", "Refeito", "", {"deb"});
        } else {
            app(db, 1, "org.blender.blender", "Blender", "Criação em 3D", "/icones/blender.png", {"flatpak", "deb"});
            app(db, 2, "de.bforartists", "Bforartists", "Blender para artistas", "theme:bforartists", {"flatpak"});
            app(db, 3, "org.gimp.gimp", "Editor de imagem do GNU", "Imagens", "", {"deb"}, true);
            app(db, 4, "org.inkscape", "Inkscape", "Vetores com ação e “aspas”", "", {"appimage"});
            app(db, 5, "vazio", "Blender sem oferta", "Nada", "", {});
            for (int id = 100; id < 160; ++id)
                app(db, id, "muitos" + QByteArray::number(id), "Muitos " + QByteArray::number(id), "Repetido", "", {"deb"});
        }
        run(db, "COMMIT");
        sqlite3_close(db);
    }
    QString file() const { return dir->filePath(u"catálogo com espaço % ?#.db"_s); }
    State find(const QString &text, QList<StoreMatch> *matches, int limit = 24) { return backend->find(file(), text, limit, go, matches); }
    static QStringList keys(const QList<StoreMatch> &matches)
    {
        QStringList list;
        for (const StoreMatch &match : matches)
            list.append(match.key);
        return list;
    }

private slots:
    void initTestCase()
    {
        QPluginLoader loader(QStringLiteral(SCOUT_STORE_PLUGIN));
        backend = qobject_cast<StoreBackend *>(loader.instance());
        QVERIFY2(backend, qPrintable(loader.errorString()));
    }
    void init() { dir = std::make_unique<QTemporaryDir>(); }
    void cleanup() { backend->close(); }

    void search()
    {
        create(file());
        QList<StoreMatch> matches;
        QCOMPARE(find(u"blender"_s, &matches), State::Ready);
        // O nome exato primeiro; o que não tem de onde instalar não aparece
        QCOMPARE(keys(matches), (QStringList{u"org.blender.blender"_s, u"de.bforartists"_s}));
        QCOMPARE(matches.at(0).formats, (QStringList{u"deb"_s, u"flatpak"_s}));
        QCOMPARE(matches.at(0).icon, u"/icones/blender.png"_s);
        QCOMPARE(matches.at(1).icon, u"bforartists"_s);
        QVERIFY(!matches.at(0).installed);
        QCOMPARE(find(u"gimp"_s, &matches), State::Ready);    // pelo identificador
        QVERIFY(matches.at(0).installed);
        QCOMPARE(find(u"BLEN"_s, &matches), State::Ready);
        QCOMPARE(matches.size(), 2);
        QCOMPARE(find(u"criacao"_s, &matches), State::Ready);    // sem acento
        QCOMPARE(matches.size(), 1);
        QCOMPARE(find(u"muitos"_s, &matches), State::Ready);
        QCOMPARE(matches.size(), 24);
        QCOMPARE(find(u"inexistente"_s, &matches), State::Ready);
        QVERIFY(matches.isEmpty());
    }

    void hostileText()
    {
        create(file());
        QList<StoreMatch> matches;
        for (const QString &text : {u"\" OR 1=1 --"_s, u"'); DROP TABLE apps; --"_s, u"name:blender"_s, u"NEAR(a b)"_s, u"*"_s, u"\"\"\""_s, u"^blender"_s,
                                    u"a AND"_s, u"%"_s, u"𝕏"_s, QString(300, u'a')})
            QCOMPARE(find(text, &matches), State::Ready);
        QCOMPARE(find(u"blender"_s, &matches), State::Ready);
        QCOMPARE(matches.size(), 2);
    }

    void unavailable()
    {
        QList<StoreMatch> matches;
        QCOMPARE(find(u"blender"_s, &matches), State::Missing);
        QVERIFY(!QFile::exists(file()));    // consultar não cria nada
        QFile broken(file());
        QVERIFY(broken.open(QIODevice::WriteOnly));
        QCOMPARE(find(u"blender"_s, &matches), State::Missing);    // vazio: a PStore ainda está criando
        broken.write(QByteArray(8192, 'x'));
        broken.flush();
        QCOMPARE(find(u"blender"_s, &matches), State::Damaged);
        broken.remove();
        // Uma versão futura com outras tabelas
        sqlite3 *db = nullptr;
        sqlite3_open(QFile::encodeName(file()).constData(), &db);
        run(db, "CREATE TABLE aplicativos(id INTEGER)");
        sqlite3_close(db);
        QCOMPARE(find(u"blender"_s, &matches), State::Incompatible);
        // Consertado, volta a valer sem reiniciar
        create(file());
        QCOMPARE(find(u"blender"_s, &matches), State::Ready);
        QFile::remove(file());
        QCOMPARE(find(u"blender"_s, &matches), State::Missing);
    }

    // O contrato: só a visão e a tabela search. As tabelas internas têm outros nomes de propósito.
    void contract()
    {
        sqlite3 *db = nullptr;
        sqlite3_open(QFile::encodeName(file()).constData(), &db);
        run(db, R"(CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT NOT NULL);
INSERT INTO meta VALUES('api','1');
CREATE TABLE interno(n INTEGER PRIMARY KEY, chave TEXT, nome TEXT, texto TEXT, tem INTEGER);
CREATE VIEW api1_apps AS SELECT n AS id, chave AS key, nome AS name, texto AS summary, '' AS icon, chave AS package, 'deb,flatpak' AS formats, tem AS installed FROM interno;
CREATE VIRTUAL TABLE search USING fts5(name, alt, keywords, summary, content='', tokenize='unicode61 remove_diacritics 2', prefix='2 3 4');
INSERT INTO interno VALUES(1,'gimp','Editor de imagem','Do GNU',1),(2,'outro','Gimp auxiliar','x',0);
INSERT INTO search(rowid,name,alt,keywords,summary) VALUES(1,'Editor de imagem','gimp','',''),(2,'Gimp auxiliar','','','');)");
        QList<StoreMatch> matches;
        QCOMPARE(find(u"gimp"_s, &matches), State::Ready);
        QCOMPARE(keys(matches), (QStringList{u"gimp"_s, u"outro"_s}));    // o pacote com esse nome vem antes
        QVERIFY(matches.at(0).installed && !matches.at(1).installed);
        QCOMPARE(matches.at(0).formats, (QStringList{u"deb"_s, u"flatpak"_s}));
        QVERIFY(backend->updated() > 1700000000);
        // Um contrato futuro não é adivinhado
        backend->close();
        run(db, "UPDATE meta SET value='2'");
        QCOMPARE(find(u"gimp"_s, &matches), State::Incompatible);
        QVERIFY(matches.isEmpty());
        // Diz que segue o contrato, mas não segue
        run(db, "UPDATE meta SET value='1'; DROP VIEW api1_apps");
        QCOMPARE(find(u"gimp"_s, &matches), State::Incompatible);
        sqlite3_close(db);
    }

    // Sem o contrato, uma coluna que mudou é percebida antes da consulta
    void changedLegacySchema()
    {
        create(file());
        sqlite3 *db = nullptr;
        sqlite3_open(QFile::encodeName(file()).constData(), &db);
        run(db, "ALTER TABLE offers RENAME COLUMN format TO formato");
        sqlite3_close(db);
        QList<StoreMatch> matches;
        QCOMPARE(find(u"blender"_s, &matches), State::Incompatible);
    }

    void damagedInTheMiddle()
    {
        create(file());
        QFile broken(file());
        QVERIFY(broken.open(QIODevice::ReadWrite));
        QVERIFY(broken.size() > 12288);
        broken.seek(4096);
        broken.write(QByteArray(int(broken.size() - 4096), char(0xa5)));
        broken.close();
        QList<StoreMatch> matches;
        const State state = find(u"blender"_s, &matches);
        QVERIFY2(state == State::Damaged || state == State::Incompatible, qPrintable(QString::number(int(state))));
        QVERIFY(matches.isEmpty());
    }

    void replacedWhileOpen()
    {
        create(file());
        QList<StoreMatch> matches;
        QCOMPARE(find(u"blender"_s, &matches), State::Ready);
        // Como a PStore faz: arquivo novo e troca
        create(file() + ".new"_L1, true);
        QCOMPARE(::rename(QFile::encodeName(file() + ".new"_L1).constData(), QFile::encodeName(file()).constData()), 0);
        QCOMPARE(find(u"blender"_s, &matches), State::Ready);
        QCOMPARE(keys(matches), QStringList{u"outro"_s});
    }

    void writerIsNotBlocked()
    {
        create(file());
        QList<StoreMatch> matches;
        QCOMPARE(find(u"blender"_s, &matches), State::Ready);
        sqlite3 *db = nullptr;
        sqlite3_open(QFile::encodeName(file()).constData(), &db);
        run(db, "BEGIN EXCLUSIVE; UPDATE apps SET name='Blender 5' WHERE id=1");
        QCOMPARE(find(u"blender"_s, &matches), State::Busy);
        run(db, "COMMIT");
        sqlite3_close(db);
        QCOMPARE(find(u"blender"_s, &matches), State::Ready);
        QCOMPARE(matches.constFirst().name, u"Blender 5"_s);
    }

    void cancelled()
    {
        create(file());
        QList<StoreMatch> matches;
        const std::atomic_bool stop = true;
        const State state = backend->find(file(), u"muitos"_s, 24, stop, &matches);
        QVERIFY(state == State::Cancelled || state == State::Ready);    // termina antes de olhar, se for muito rápida
        QCOMPARE(find(u"blender"_s, &matches), State::Ready);
    }

    void provider()
    {
        const QString catalog = StoreProvider::catalogFile();
        QCOMPARE(catalog, QDir::homePath() + "/.cache/Perspicio/PStore/catalog.db"_L1);
        QVERIFY(QDir().mkpath(QFileInfo(catalog).path()));
        create(catalog);
        FakeOpener opener;
        StoreProvider provider(&opener);
        provider.setBackend(backend);
        QVERIFY(provider.serves(u"loja"_s) && !provider.serves({}) && !provider.serves(u"apps"_s));
        QSignalSpy found(&provider, &SearchProvider::found);
        const auto ask = [&](const QString &text) {
            found.clear();
            provider.search({text, Text::words(text), u"loja"_s}, 3);
            for (int i = 0; i < 300 && found.isEmpty(); ++i)
                QTest::qWait(10);
            return found.value(0).value(1).value<QList<SearchResult>>();
        };
        QList<SearchResult> results = ask(u"blender"_s);
        QCOMPARE(results.size(), 2);
        QCOMPARE(results.at(0).title, u"Blender"_s);
        QCOMPARE(results.at(0).subtitle, u"Na PStore (DEB, Flatpak) — Criação em 3D"_s);
        QVERIFY(results.at(0).score > results.at(1).score);
        QVERIFY(ask(u"gimp"_s).constFirst().subtitle.startsWith(u"Já instalado"_s));
        provider.activate(results.at(0));
        QCOMPARE(opener.opened, u"org.blender.blender"_s);
        opener.page = false;
        QCOMPARE(ask(u"blender"_s).constFirst().hint, u"Enter abre a PStore"_s);
        // Depois de solto, a próxima pesquisa abre o banco de novo
        provider.release();
        QCOMPARE(ask(u"blender"_s).size(), 2);

        // Só a última pesquisa responde
        found.clear();
        for (quint64 ticket = 10; ticket < 60; ++ticket)
            provider.search({u"blender"_s, {u"blender"_s}, u"loja"_s}, ticket);
        QTRY_VERIFY(!found.isEmpty());
        QTest::qWait(100);
        QCOMPARE(found.count(), 1);
        QCOMPARE(found.at(0).at(0).toULongLong(), 59ull);

        // Um catálogo esquecido continua servindo, com um aviso no fim
        QFile old(catalog);
        QVERIFY(old.open(QIODevice::ReadWrite));
        QVERIFY(old.setFileTime(QDateTime::currentDateTime().addDays(-40), QFileDevice::FileModificationTime));
        old.close();
        results = ask(u"blender"_s);
        QCOMPARE(results.size(), 3);
        QVERIFY(results.constLast().subtitle.contains(u"30 dias"_s) && results.constLast().score < results.at(1).score);

        // Sem catálogo e sem plugin: a barra explica e oferece abrir a PStore
        QFile::remove(catalog);
        results = ask(u"blender"_s);
        QCOMPARE(results.size(), 1);
        QVERIFY(results.at(0).enabled && results.at(0).subtitle.contains(u"ainda não existe"_s));
        provider.activate(results.at(0));
        QCOMPARE(opener.opened, QString());
        QCOMPARE(opener.count, 2);
        StoreProvider without(&opener);
        without.setBackend(nullptr);
        QSignalSpy answer(&without, &SearchProvider::found);
        without.search({u"blender"_s, {u"blender"_s}, u"loja"_s}, 1);
        QTRY_COMPARE(answer.count(), 1);
        QCOMPARE(answer.at(0).at(1).value<QList<SearchResult>>().size(), 1);
    }
};

QTEST_MAIN(TestStore)
#include "tst_store.moc"
