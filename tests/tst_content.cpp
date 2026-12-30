// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Texto dentro dos documentos: os trechos, os limites, e o que acontece com e sem o índice do Baloo.
#include "content/linefinder.h"
#include "providers/contentprovider.h"
#include "providers/opener.h"
#include "search/text.h"

#include <KZip>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QPluginLoader>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>

using namespace Qt::StringLiterals;

class FakeOpener : public Opener
{
public:
    void openPathAt(const QString &path, int page, int line) override { opened = path; at = {page, line}; }
    QString opened;
    QPair<int, int> at;
};

class FakeIndex : public FileBackend
{
public:
    bool available() override { return true; }
    bool settled() override { return true; }
    QStringList candidates(const QStringList &, int, FileKind, const std::atomic_bool &) override { return {}; }
    bool readsContent() override { return content; }
    QStringList containing(const QStringList &words, int, const std::atomic_bool &) override
    {
        ++calls;
        asked = words;
        return paths;
    }
    bool content = true;
    std::atomic_int calls = 0;
    QStringList asked, paths;
};

class TestContent : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> dir;
    ExcerptReader *reader = nullptr;
    const std::atomic_bool go = false;

    QString write(const QString &name, const QByteArray &content)
    {
        const QString path = dir->filePath(name);
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        if (file.open(QIODevice::WriteOnly))
            file.write(content);
        return path;
    }
    QString archive(const QString &name, const QList<QPair<QString, QByteArray>> &files)
    {
        const QString path = dir->filePath(name);
        KZip zip(path);
        if (zip.open(QIODevice::WriteOnly)) {
            for (const auto &[member, content] : files)
                zip.writeFile(member, content);
        }
        zip.close();
        return path;
    }
    Excerpt find(const QString &path, const QString &words, ExcerptReader::Limits limits = {}) { return reader->find(path, Text::words(words), limits, go); }
    std::shared_ptr<PathRules> rules(const QByteArray &config = {})
    {
        PathRules::Setup setup;
        setup.home = dir->path();
        setup.configs = {config};
        return std::make_shared<PathRules>(setup);
    }

private slots:
    void initTestCase()
    {
        QPluginLoader loader(QStringLiteral(SCOUT_CONTENT_PLUGIN));
        reader = qobject_cast<ExcerptReader *>(loader.instance());
        QVERIFY2(reader, qPrintable(loader.errorString()));
    }
    void init() { dir = std::make_unique<QTemporaryDir>(); }

    void plainText()
    {
        const QString path = write(u"nota.txt"_s, "início\n\nA reunião de planejamento estratégico ficou para sexta.\nfim\n");
        Excerpt excerpt = find(path, u"planejamento ESTRATEGICO"_s);
        QVERIFY(excerpt.read && excerpt.complete);
        QCOMPARE(excerpt.line, 3);
        QCOMPARE(excerpt.text, u"A reunião de planejamento estratégico ficou para sexta."_s);
        // Só o começo das palavras, como no Baloo
        QVERIFY(find(path, u"planej"_s).complete);
        QVERIFY(!find(path, u"nejamento"_s).complete);
        excerpt = find(path, u"inexistente"_s);
        QVERIFY(excerpt.read && !excerpt.complete && excerpt.text.isEmpty());
        // As palavras em linhas diferentes: fica a linha com mais delas
        excerpt = find(write(u"duas.md"_s, "sexta\noutra\nreunião na sexta\nplanejamento\n"), u"sexta reuniao planejamento"_s);
        QVERIFY(excerpt.complete);
        QCOMPARE(excerpt.line, 3);
    }

    void longLinesAndOddText()
    {
        const QString longLine = write(u"grande.csv"_s, QByteArray(300000, 'a') + " alvo " + QByteArray(300000, 'b'));
        Excerpt excerpt = find(longLine, u"alvo"_s);
        QVERIFY(excerpt.complete);
        QVERIFY(excerpt.text.contains(u"alvo"_s) && excerpt.text.size() < 90);
        QCOMPARE(excerpt.line, 1);
        // A palavra cortada entre dois pedaços da leitura
        QVERIFY(find(write(u"corte.txt"_s, QByteArray(32 * 1024 + 1024 - 2, ' ') + "alvo\n"), u"alvo"_s).complete);
        QVERIFY(find(write(u"acento.txt"_s, QByteArray(1023, ' ') + "ação\n"), u"acao"_s).complete);
        // Sem caracteres que bagunçam a linha: direção, controle, tabulação
        excerpt = find(write(u"estranho.txt"_s, u"um\u202e alvo\t\u0007dois\u200b\n"_s.toUtf8()), u"alvo"_s);
        QCOMPARE(excerpt.text, u"um alvo dois"_s);
        // Latin-1 lido como UTF-8 não trava nem mostra lixo
        QVERIFY(find(write(u"latin.txt"_s, "a\xe7\xe3o alvo\n"), u"alvo"_s).complete);
        QVERIFY(!find(write(u"binario.txt"_s, QByteArray("alvo\0alvo", 9)), u"alvo"_s).read);
        QVERIFY(find(write(u"emoji.txt"_s, u"𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏𝕏 alvo"_s.toUtf8()), u"alvo"_s).complete);
    }

    void limits()
    {
        const QString path = write(u"enorme.txt"_s, QByteArray(6 * 1024 * 1024, 'x') + "\nalvo\n");
        QVERIFY(!find(path, u"alvo"_s).complete);    // depois do limite de leitura
        ExcerptReader::Limits wide;
        wide.bytes = 32 * 1024 * 1024;
        wide.milliseconds = 20000;
        QVERIFY(find(path, u"alvo"_s, wide).complete);
        // Um ZIP pequeno que vira 200 MB de XML para no limite
        QElapsedTimer clock;
        clock.start();
        const QString bomb = archive(u"bomba.docx"_s, {{u"word/document.xml"_s, "<w:p>" + QByteArray(200 * 1024 * 1024, 'x') + "</w:p><w:p>alvo</w:p>"}});
        QVERIFY(QFileInfo(bomb).size() < 1024 * 1024);
        clock.restart();
        QVERIFY(!find(bomb, u"alvo"_s).complete);
        QVERIFY2(clock.elapsed() < 2500, qPrintable(QString::number(clock.elapsed())));
        const std::atomic_bool stop = true;
        QVERIFY(!reader->find(path, {u"alvo"_s}, {}, stop).complete);
    }

    void officeDocuments()
    {
        const QByteArray phrase = "Or&#231;amento &amp; <b x=\"a>b\"/>metas do <w:t>ano</w:t>";
        const QString docx = archive(u"carta.docx"_s, {{u"word/document.xml"_s, "<w:document><w:p><w:r><w:t>Título</w:t></w:r></w:p><w:p>O orça<w:r/>mento do ano</w:p></w:document>"}});
        QCOMPARE(find(docx, u"orcamento"_s).text, u"O orçamento do ano"_s);
        QCOMPARE(find(docx, u"orcamento"_s).line, 0);    // não há uma linha para abrir
        QCOMPARE(find(archive(u"t.odt"_s, {{u"content.xml"_s, "<text:p>" + phrase + "</text:p><text:p>fim</text:p>"}}), u"metas"_s).text, u"Orçamento & metas do ano"_s);
        QVERIFY(find(archive(u"t.ods"_s, {{u"content.xml"_s, "<text:p>um</text:p><text:p>alvo</text:p>"}}), u"alvo"_s).complete);
        QVERIFY(find(archive(u"t.odp"_s, {{u"content.xml"_s, "<text:p>alvo</text:p>"}}), u"alvo"_s).complete);
        QVERIFY(find(archive(u"t.xlsx"_s, {{u"xl/sharedStrings.xml"_s, "<sst><si><t>a</t></si><si><t>alvo</t></si></sst>"}}), u"alvo"_s).complete);
        QVERIFY(find(archive(u"t.pptx"_s, {{u"ppt/slides/slide10.xml"_s, "<a:p>nada</a:p>"}, {u"ppt/slides/slide2.xml"_s, "<a:p>alvo</a:p>"}}), u"alvo"_s).complete);
        // Defeituosos e disfarçados
        QVERIFY(!find(write(u"quebrado.docx"_s, "PK\x03\x04lixo"), u"alvo"_s).read);
        QVERIFY(!find(write(u"vazio.odt"_s, {}), u"alvo"_s).read);
        QVERIFY(!find(archive(u"outro.docx"_s, {{u"x"_s, "alvo"}}), u"alvo"_s).read);
        QVERIFY(!find(dir->filePath(u"nao existe.txt"_s), u"alvo"_s).read);
        const QString pipe = dir->filePath(u"cano.txt"_s);
        QCOMPARE(::mkfifo(QFile::encodeName(pipe).constData(), 0600), 0);
        QVERIFY(!find(pipe, u"alvo"_s).read);
    }

    void pdf()
    {
        if (QStandardPaths::findExecutable(u"pdftotext"_s).isEmpty())
            QSKIP("sem o pdftotext (poppler-utils)");
        const auto page = [](const QByteArray &text) { return "BT /F1 12 Tf 50 700 Td (" + text + ") Tj ET"; };
        QByteArrayList objects{"<< /Type /Catalog /Pages 2 0 R >>", "<< /Type /Pages /Kids [5 0 R 7 0 R] /Count 2 >>", "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"};
        for (const QByteArray &text : {page("Capa"), page("O planejamento anual")}) {
            objects.append("<< /Length " + QByteArray::number(text.size()) + " >>\nstream\n" + text + "\nendstream");
            objects.append("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents " + QByteArray::number(objects.size()) + " 0 R /Resources << /Font << /F1 3 0 R >> >> >>");
        }
        QByteArray content = "%PDF-1.4\n";
        for (int i = 0; i < objects.size(); ++i)
            content += QByteArray::number(i + 1) + " 0 obj\n" + objects.at(i) + "\nendobj\n";
        content += "trailer << /Size 8 /Root 1 0 R >>\n%%EOF\n";
        const Excerpt excerpt = find(write(u"-manual; $(x).pdf"_s, content), u"planejamento"_s);
        QVERIFY(excerpt.complete);
        QCOMPARE(excerpt.page, 2);
        QCOMPARE(excerpt.text, u"O planejamento anual"_s);
        QVERIFY(!find(write(u"quebrado.pdf"_s, "%PDF-1.4\nnada"), u"planejamento"_s).complete);
    }

    void provider()
    {
        const QString first = write(u"Documentos/ata.txt"_s, "linha\nA reunião foi boa\n"), hidden = write(u".segredo/ata.txt"_s, "reunião"),
                      out = write(u"Privado/ata.txt"_s, "reunião"), code = write(u"Documentos/main.py"_s, "# reunião\n");
        FakeIndex index;
        index.paths = {out, first, hidden, dir->filePath(u"apagado.txt"_s), dir->filePath(u"Documentos"_s)};
        const auto files = std::make_shared<FileAccess>();
        FakeOpener opener;
        ContentProvider provider(&opener, files);
        provider.setReader(reader);
        files->setSource(rules("[Files]\nExclude=" + QFile::encodeName(dir->path()) + "/Privado\n"), &index, {});
        QVERIFY(provider.serves(u"conteudo"_s) && !provider.serves({}) && !provider.serves(u"arquivos"_s));
        QSignalSpy found(&provider, &SearchProvider::found);
        const auto ask = [&](const QString &text) {
            found.clear();
            provider.search({text, Text::words(text), u"conteudo"_s}, 1);
            for (int i = 0; i < 500 && (found.isEmpty() || !found.constLast().at(2).toBool()); ++i)
                QTest::qWait(10);
            return found.isEmpty() ? QList<SearchResult>() : found.constLast().at(1).value<QList<SearchResult>>();
        };
        QList<SearchResult> results = ask(u"reunião"_s);
        QCOMPARE(index.asked, QStringList{u"reuniao"_s});
        QCOMPARE(results.size(), 1);
        QVERIFY(found.count() >= 2 && !found.at(0).at(2).toBool());    // os nomes antes, os trechos depois
        QCOMPARE(results.at(0).title, u"ata.txt"_s);
        QVERIFY2(results.at(0).subtitle.startsWith(u"“A reunião foi boa” — "_s), qPrintable(results.at(0).subtitle));
        provider.activate(results.at(0));
        QTRY_COMPARE(opener.opened, first);
        QCOMPARE(opener.at, qMakePair(0, 2));

        // Conteúdo desligado no KDE: explica, e não lê nada sem autorização
        index.content = false;
        index.calls = 0;
        results = ask(u"reunião"_s);
        QCOMPARE(index.calls, 0);
        QCOMPARE(results.size(), 1);
        QVERIFY(!results.at(0).enabled && results.at(0).title.contains(u"desligada"_s));

        // Com autorização, só textos, e as mesmas exclusões
        write(u"Documentos/planilha.ods"_s, "reunião");
        files->setSource(rules("[Files]\nExclude=" + QFile::encodeName(dir->path()) + "/Privado\n[Content]\nReadTextFiles=true\n"), nullptr, {});
        results = ask(u"reunião"_s);
        QCOMPARE(results.size(), 3);
        QStringList paths{results.at(0).copy, results.at(1).copy};
        paths.sort();
        QCOMPARE(paths, (QStringList{first, code}));
        QVERIFY(!results.at(2).enabled);
        // Com o índice ligado, a autorização só acrescenta o código-fonte
        index.content = true;
        files->setSource(rules("[Content]\nReadTextFiles=true\n"), &index, {});
        index.paths = {first};
        results = ask(u"reunião"_s);
        QCOMPARE(results.size(), 2);
        QCOMPARE(results.at(1).copy, code);

        // Limites da leitura direta
        for (int i = 0; i < 60; ++i)
            write(u"Documentos/n%1.txt"_s.arg(i), "nada\n");
        write(u"Documentos/zz grande.txt"_s, "reunião" + QByteArray(2 * 1024 * 1024, 'x'));
        files->setSource(rules("[Content]\nReadTextFiles=true\n"), nullptr, {});
        ContentProvider::Limits few;
        few.files = 10;
        provider.setLimits(few);
        ask(u"reunião"_s);
        QVERIFY(found.constLast().at(3).toBool());    // parcial

        // Cancelada, não responde mais
        provider.setLimits({});
        found.clear();
        for (quint64 ticket = 10; ticket < 30; ++ticket)
            provider.search({u"nada"_s, {u"nada"_s}, u"conteudo"_s}, ticket);
        QTRY_VERIFY_WITH_TIMEOUT(!found.isEmpty() && found.constLast().at(2).toBool(), 10000);
        for (const auto &answer : found)
            QCOMPARE(answer.at(0).toULongLong(), 29ull);
        found.clear();
        provider.search({u"nada"_s, {u"nada"_s}, u"conteudo"_s}, 40);
        provider.cancel();
        QTest::qWait(150);
        QCOMPARE(found.count(), 0);
        provider.release();
    }

    // Apagado entre a resposta do índice e a leitura do trecho
    void removedDuringSearch()
    {
        class Removing : public ExcerptReader
        {
        public:
            Excerpt find(const QString &path, const QStringList &, const Limits &, const std::atomic_bool &) override
            {
                QFile::remove(path);
                return {};
            }
        } removing;
        FakeIndex index;
        index.paths = {write(u"a.txt"_s, "x"), write(u"b.txt"_s, "x")};
        const auto files = std::make_shared<FileAccess>();
        FakeOpener opener;
        ContentProvider provider(&opener, files);
        provider.setReader(&removing);
        files->setSource(rules(), &index, {});
        QSignalSpy found(&provider, &SearchProvider::found);
        provider.search({u"xxx"_s, {u"xxx"_s}, u"conteudo"_s}, 1);
        QTRY_VERIFY(!found.isEmpty() && found.constLast().at(2).toBool());
        const auto results = found.constLast().at(1).value<QList<SearchResult>>();
        QCOMPARE(results.size(), 2);
        QSignalSpy failed(&provider, &SearchProvider::failed);
        provider.activate(results.at(0));
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(opener.opened.isEmpty());
    }
};

QTEST_MAIN(TestContent)
#include "tst_content.moc"
