// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// O que é e o que não é um filtro, quais provedores cada um chama e o que a barra diz quando falta alguma coisa.
#include "providers/applicationsprovider.h"
#include "providers/calculatorprovider.h"
#include "providers/contentprovider.h"
#include "providers/filesprovider.h"
#include "providers/filtersprovider.h"
#include "providers/opener.h"
#include "providers/placesprovider.h"
#include "providers/processprovider.h"
#include "providers/recentprovider.h"
#include "providers/settingsprovider.h"
#include "providers/storeprovider.h"
#include "providers/unitsprovider.h"
#include "providers/windowprovider.h"
#include "search/filters.h"
#include "search/searchengine.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class FakeOpener : public Opener
{
public:
    bool hasSettings() const override { return installed; }
    bool hasTerminal() const override { return installed; }
    bool hasMonitor() const override { return installed; }
    bool hasStore() const override { return installed; }
    bool installed = true;
};

class NoWindows : public WindowSource
{
public:
    void start() override {}
    void stop() override {}
    State state() const override { return State::Stopped; }
    QList<Window> windows() const override { return {}; }
    bool activate(const QString &) override { return false; }
};

// Responde sempre, a todos os filtros, e lembra o que perguntaram
class Recorder : public SearchProvider
{
    Q_OBJECT
public:
    Recorder(const QStringList &filters, int delay, bool browses) : m_filters(filters), m_delay(delay), m_browses(browses) {}
    QString id() const override { return m_filters.join(u'+') + QString::number(m_delay); }
    int delay() const override { return m_delay; }
    int limit() const override { return 2; }
    bool serves(const QString &filter) const override { return m_filters.contains(filter); }
    bool browses() const override { return m_browses; }
    void search(const SearchQuery &query, quint64 ticket) override
    {
        asked.append(query.filter + u':' + query.text);
        QList<SearchResult> results;
        for (int i = 0; i < 6; ++i)
            results.append({id() + QString::number(i), {}, u"item %1"_s.arg(i), {}, {}, u"alvo %1"_s.arg(i), 90 - i});
        results.first().terminal = true;
        emit found(ticket, results, true);
    }
    void activate(const SearchResult &result) override { done.append(u"abrir "_s + result.target); }
    void activateTerminal(const SearchResult &result) override { done.append(u"terminal "_s + result.target); }
    QStringList asked, done;

private:
    QStringList m_filters;
    int m_delay;
    bool m_browses;
};

class TestFilters : public QObject
{
    Q_OBJECT

    static QList<SearchResult> ask(FiltersProvider &provider, const QString &typed)
    {
        const Filters::Parsed parsed = Filters::parse(typed);
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({parsed.text, parsed.text.split(u' ', Qt::SkipEmptyParts), parsed.filter}, 1);
        return found.value(0).value(1).value<QList<SearchResult>>();
    }

private slots:
    void parse_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("filter");
        QTest::addColumn<QString>("text");
        const auto row = [](const char *typed, const char *filter, const char *text) {
            QTest::newRow(typed) << QString::fromUtf8(typed) << QString::fromUtf8(filter) << QString::fromUtf8(text);
        };
        // Os da especificação
        row("@apps firefox", "apps", "firefox");
        row("@arquivos contrato", "arquivos", "contrato");
        row("@pastas projetos", "pastas", "projetos");
        row("@locais downloads", "locais", "downloads");
        row("@config bluetooth", "config", "bluetooth");
        row("@loja blender", "loja", "blender");
        row("@processos firefox", "processos", "firefox");
        row("@terminal documentos", "terminal", "documentos");
        row("@calc 1250*3", "calc", "1250*3");
        // Sozinhos, com espaços e maiúsculas
        row("@", "@", "");
        row("@terminal", "terminal", "");
        row("  @Loja   Blender 3D  ", "loja", "Blender 3D");
        row("@LOJA\tblender", "loja", "blender");
        // Ainda escolhendo
        row("@lo", "@", "lo");
        row("@P", "@", "p");
        row("@foto", "@", "foto");    // por outro nome
        // Os da 0.4.0, com e sem acento
        row("@conteúdo planejamento estratégico", "conteudo", "planejamento estratégico");
        row("@janelas fine", "janelas", "fine");
        row("@recentes", "recentes", "");
        row("@Vídeos viagem", "videos", "viagem");
        row("@código main", "codigo", "main");
        row("@converter 10 km em m", "converter", "10 km em m");
        // Pesquisas comuns
        row("firefox", "", "firefox");
        row("maria@exemplo.org", "", "maria@exemplo.org");
        row("contrato @loja", "", "contrato @loja");
        row("@fulano", "", "@fulano");
        row("@lojas blender", "", "@lojas blender");
        row("@lo blender", "", "@lo blender");
        row("@@loja", "", "@@loja");
        row("@ loja", "", "@ loja");
        row("", "", "");
    }
    void parse()
    {
        QFETCH(QString, typed);
        const Filters::Parsed parsed = Filters::parse(typed);
        QTEST(parsed.filter, "filter");
        QTEST(parsed.text, "text");
    }

    void table()
    {
        QSet<QString> ids;
        for (const Filters::Filter &filter : Filters::all()) {
            QVERIFY(!filter.description.isEmpty() && !filter.icon.isEmpty());
            QVERIFY(!ids.contains(filter.id));
            ids.insert(filter.id);
        }
        QCOMPARE(ids.size(), 19);
        // Os da 0.3.0 continuam
        for (const char *id : {"apps", "arquivos", "pastas", "locais", "config", "loja", "processos", "terminal", "calc"})
            QVERIFY(ids.contains(QString::fromLatin1(id)));
        // Cada grupo é um trecho contínuo da lista, e a lista inteira cabe no limite
        QStringList groups;
        for (const Filters::Filter &filter : Filters::all()) {
            if (groups.isEmpty() || groups.constLast() != filter.group)
                groups.append(filter.group);
        }
        QCOMPARE(groups, (QStringList{u"Aplicativos e sistema"_s, u"Arquivos e documentos"_s, u"Produtividade"_s, u"Ferramentas"_s}));
        QVERIFY(ids.size() <= SearchProvider::MaxFiltered);
        QVERIFY(!Filters::find(u"@"_s) && !Filters::find(QString()));
    }

    // Cada filtro chama só os seus, e a pesquisa comum nunca chama a loja nem os processos
    void whoAnswers()
    {
        FakeOpener opener;
        const auto who = [&opener](const QString &filter) {
            std::vector<std::unique_ptr<SearchProvider>> all;
            all.push_back(std::make_unique<CalculatorProvider>(&opener));
            all.push_back(std::make_unique<ApplicationsProvider>(&opener));
            all.push_back(std::make_unique<SettingsProvider>(&opener));
            all.push_back(std::make_unique<PlacesProvider>(&opener));
            const auto files = std::make_shared<FileAccess>();
            all.push_back(std::make_unique<FilesProvider>(&opener, files));
            all.push_back(std::make_unique<ContentProvider>(&opener, files));
            all.push_back(std::make_unique<RecentProvider>(&opener, files));
            all.push_back(std::make_unique<UnitsProvider>(&opener));
            all.push_back(std::make_unique<WindowProvider>(std::make_unique<NoWindows>()));
            all.push_back(std::make_unique<ProcessProvider>(&opener));
            all.push_back(std::make_unique<StoreProvider>(&opener));
            QStringList names;
            for (const auto &provider : all) {
                if (provider->serves(filter))
                    names.append(provider->id());
            }
            return names.join(u' ');
        };
        QCOMPARE(who({}), u"calculator applications settings places files units"_s);
        QCOMPARE(who(u"apps"_s), u"applications"_s);
        QCOMPARE(who(u"arquivos"_s), u"files"_s);
        QCOMPARE(who(u"pastas"_s), u"files"_s);
        QCOMPARE(who(u"locais"_s), u"places"_s);
        QCOMPARE(who(u"config"_s), u"settings"_s);
        QCOMPARE(who(u"loja"_s), u"store"_s);
        QCOMPARE(who(u"processos"_s), u"processes"_s);
        QCOMPARE(who(u"terminal"_s), u"places files"_s);
        QCOMPARE(who(u"calc"_s), u"calculator"_s);
        QCOMPARE(who(u"@"_s), QString());
        for (const char *type : {"pdf", "imagens", "videos", "musicas", "documentos", "codigo"})
            QCOMPARE(who(QString::fromLatin1(type)), u"files"_s);
        QCOMPARE(who(u"conteudo"_s), u"content"_s);
        QCOMPARE(who(u"recentes"_s), u"recent"_s);
        QCOMPARE(who(u"janelas"_s), u"windows"_s);
        QCOMPARE(who(u"converter"_s), u"units"_s);
        // Sem os aplicativos, só as integrações com eles somem
        opener.installed = false;
        QCOMPARE(who({}), u"calculator applications settings places files units"_s);
        for (const QString &filter : {u"config"_s, u"loja"_s, u"processos"_s, u"terminal"_s})
            QCOMPARE(who(filter), QString());
        QCOMPARE(who(u"locais"_s), u"places"_s);
    }

    void help()
    {
        FakeOpener opener;
        FiltersProvider provider(&opener);
        QList<SearchResult> results = ask(provider, u"@"_s);
        QCOMPARE(results.size(), 19);
        QStringList captions;
        for (const SearchResult &result : std::as_const(results)) {
            if (!result.caption.isEmpty())
                captions.append(result.caption);
        }
        QCOMPARE(captions.size(), 4);
        QCOMPARE(results.constFirst().caption, captions.constFirst());
        QCOMPARE(results.constFirst().title, u"@apps"_s);
        QCOMPARE(results.constFirst().completion, u"@apps "_s);
        for (const SearchResult &result : std::as_const(results))
            QVERIFY(result.enabled && !result.subtitle.isEmpty() && !result.icon.isEmpty());
        results = ask(provider, u"@p"_s);
        QCOMPARE(results.size(), 3);
        QCOMPARE(results.at(0).title, u"@processos"_s);
        QCOMPARE(results.at(1).title, u"@pastas"_s);
        QCOMPARE(results.at(2).title, u"@pdf"_s);
        results = ask(provider, u"@fotos"_s);
        QCOMPARE(results.size(), 1);
        QCOMPARE(results.at(0).completion, u"@imagens "_s);
        // O que falta digitar; não é uma ação
        results = ask(provider, u"@loja"_s);
        QCOMPARE(results.size(), 1);
        QVERIFY(!results.constFirst().enabled && results.constFirst().completion.isEmpty());
        QCOMPARE(ask(provider, u"@loja b"_s).size(), 1);
        QVERIFY(ask(provider, u"@loja bl"_s).isEmpty());
        QVERIFY(ask(provider, u"@terminal"_s).isEmpty());
    }

    void missingApplications()
    {
        FakeOpener opener;
        opener.installed = false;
        FiltersProvider provider(&opener);
        QStringList titles;
        for (const SearchResult &result : ask(provider, u"@"_s))
            titles.append(result.title);
        QCOMPARE(titles, (QStringList{u"@apps"_s, u"@janelas"_s, u"@arquivos"_s, u"@pastas"_s, u"@locais"_s, u"@recentes"_s, u"@conteudo"_s, u"@documentos"_s,
                                      u"@pdf"_s, u"@imagens"_s, u"@videos"_s, u"@musicas"_s, u"@calc"_s, u"@converter"_s, u"@codigo"_s}));
        for (const QString &typed : {u"@loja blender"_s, u"@processos x"_s, u"@terminal"_s, u"@config som"_s}) {
            const QList<SearchResult> results = ask(provider, typed);
            QCOMPARE(results.size(), 1);
            QVERIFY2(results.constFirst().title.contains(u"não está instalad"_s), qPrintable(results.constFirst().title));
            QVERIFY(!results.constFirst().enabled);
        }
    }

    // ---------- O mecanismo ----------
    void selectiveSearch()
    {
        SearchEngine engine;
        auto *common = new Recorder({QString()}, 0, false);
        auto *store = new Recorder({u"loja"_s}, 0, false);
        auto *slow = new Recorder({u"terminal"_s, u"loja"_s}, 20, true);
        for (Recorder *provider : {common, store, slow})
            engine.addProvider(std::unique_ptr<SearchProvider>(provider));

        engine.setQuery(u"blender"_s);
        QCOMPARE(common->asked, QStringList{u":blender"_s});
        QVERIFY(store->asked.isEmpty());
        QCOMPARE(engine.results().size(), 2);

        engine.setQuery(u"@loja blender"_s);
        QCOMPARE(engine.query(), u"@loja blender"_s);
        QCOMPARE(engine.filter(), u"loja"_s);
        QCOMPARE(common->asked.size(), 1);
        QCOMPARE(store->asked, QStringList{u"loja:blender"_s});
        QCOMPARE(engine.results().size(), 6);    // com um filtro, a lista é maior
        QVERIFY(engine.searching());
        QTRY_VERIFY(!engine.searching());
        QCOMPARE(slow->asked, QStringList{u"loja:blender"_s});

        // O mesmo texto com outro filtro é outra pesquisa, e nada da anterior fica na lista
        engine.setQuery(u"@terminal blender"_s);
        QVERIFY(engine.results().isEmpty());
        QTRY_COMPARE(slow->asked.size(), 2);
        QCOMPARE(store->asked.size(), 1);

        // Sem texto, só quem mostra uma lista inteira
        engine.setQuery(u"@loja"_s);
        QTRY_COMPARE(slow->asked.constLast(), u"loja:"_s);
        QCOMPARE(store->asked.size(), 1);

        // Um e-mail é uma pesquisa comum
        engine.setQuery(u"maria@loja.com"_s);
        QCOMPARE(common->asked.constLast(), u":maria@loja.com"_s);
        engine.setQuery({});
        QVERIFY(engine.results().isEmpty() && !engine.searching());
    }

    void terminalIsTheFirstAction()
    {
        SearchEngine engine;
        auto *provider = new Recorder({QString(), u"terminal"_s}, 0, false);
        engine.addProvider(std::unique_ptr<SearchProvider>(provider));
        engine.setQuery(u"x"_s);
        engine.activate(engine.results().at(0));
        QVERIFY(engine.activateTerminal(engine.results().at(0)));
        QVERIFY(!engine.activateTerminal(engine.results().at(1)));    // não declarou
        engine.setQuery(u"@terminal x"_s);
        QVERIFY(engine.results().at(0).hint.startsWith(u"Enter terminal"_s) && engine.results().at(1).hint.isEmpty());
        engine.activate(engine.results().at(0));
        engine.activate(engine.results().at(1));
        QCOMPARE(provider->done, (QStringList{u"abrir alvo 0"_s, u"terminal alvo 0"_s, u"terminal alvo 0"_s, u"abrir alvo 1"_s}));
    }

    void cancelledByTheFilter()
    {
        // A resposta demorada de um filtro não entra na lista do seguinte
        SearchEngine engine;
        auto *slow = new Recorder({u"loja"_s}, 30, false);
        engine.addProvider(std::unique_ptr<SearchProvider>(slow));
        engine.setQuery(u"@loja a"_s);
        engine.setQuery(u"@apps a"_s);
        QTest::qWait(80);
        QVERIFY(slow->asked.isEmpty() && engine.results().isEmpty() && !engine.searching());
    }

    void settingsAndCalculator()
    {
        FakeOpener opener;
        SettingsProvider settings(&opener);
        QSignalSpy found(&settings, &SearchProvider::found);
        settings.search({{}, {}, u"config"_s}, 1);
        const auto sections = found.takeFirst().at(1).value<QList<SearchResult>>();
        QCOMPARE(sections.size(), 14);    // as do PConfig
        settings.search({u"som"_s, {u"som"_s}, u"config"_s}, 2);
        QCOMPARE(found.takeFirst().at(1).value<QList<SearchResult>>().constFirst().target, u"sound"_s);
    }
};

QTEST_MAIN(TestFilters)
#include "tst_filters.moc"
