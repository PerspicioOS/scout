// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// A janela de verdade, sem tela: teclado, seleção, altura e D-Bus. O que depende do KWin (foco, desfoque,
// atalho global, monitores) está em tests/integration.
#include "app/iconprovider.h"
#include "app/scout.h"
#include "app/windowshadow.h"
#include "search/searchengine.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QQmlExtensionPlugin>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;

Q_IMPORT_QML_PLUGIN(ScoutPlugin)

static QStringList warnings;
static QtMessageHandler previousHandler;

class Letters : public SearchProvider
{
    Q_OBJECT
public:
    explicit Letters(int delay) : m_delay(delay) {}
    QString id() const override { return u"letras"_s + QString::number(m_delay); }
    int delay() const override { return m_delay; }
    int limit() const override { return 20; }
    void search(const SearchQuery &query, quint64 ticket) override
    {
        QList<SearchResult> results;
        // "m" = muitos; "d..." só o demorado responde; "n" = nada
        const bool mine = query.text.startsWith(u'd') == (m_delay > 0);
        for (int i = 0; mine && query.text != u"n"_s && i < (query.text == u"m"_s ? 20 : 3); ++i)
            results.append({u"%1%2"_s.arg(query.text).arg(i), {}, u"%1 <b>%2</b>"_s.arg(query.text).arg(i), u"Teste"_s,
                            u"folder"_s, u"%1%2"_s.arg(query.text).arg(i), 50 - i});
        // "p" = parcial com resultados; "q" = parcial e vazio, ainda procurando
        if (query.text == u"q"_s)
            results.clear();
        // "x" = só informa; "a" tem o que copiar e uma segunda ação
        for (SearchResult &result : results) {
            result.enabled = query.text != u"x"_s;
            result.alternate = query.text == u"a"_s;
            result.terminal = result.alternate;
            result.completion = query.text == u"f"_s ? u"@loja "_s : QString();    // "f" = um filtro para escolher
            result.copy = result.alternate ? u"/pasta/"_s + result.target : QString();
            result.hint = result.alternate ? u"Ctrl+Enter abre a pasta · Ctrl+C copia o caminho"_s : QString();
        }
        last = ticket;
        emit found(ticket, results, query.text != u"q"_s, query.text == u"p"_s || query.text == u"q"_s);
    }
    quint64 last = 0;
    void activate(const SearchResult &result) override { opened.append(result.target); }
    void activateAlternate(const SearchResult &result) override { opened.append(u"pasta de "_s + result.target); }
    void activateTerminal(const SearchResult &result) override { opened.append(u"terminal em "_s + result.target); }
    static inline QStringList opened;

private:
    int m_delay;
};

// A loja: só responde com o filtro dela
class FakeStore : public SearchProvider
{
    Q_OBJECT
public:
    QString id() const override { return u"store"_s; }
    bool serves(const QString &filter) const override { return filter == "loja"_L1; }
    void search(const SearchQuery &query, quint64 ticket) override
    {
        asked.append(query.text);
        emit found(ticket, {{u"store:x"_s, {}, query.text, u"Na PStore"_s, u"pstore"_s, query.text, 90}}, true);
    }
    void activate(const SearchResult &result) override { Letters::opened.append(u"loja "_s + result.target); }
    static inline QStringList asked;
};

class TestWindow : public QObject
{
    Q_OBJECT

    std::unique_ptr<Scout> scout;
    QQuickWindow *window = nullptr;
    QQuickItem *field = nullptr;

    void open()
    {
        scout->show();
        QTRY_VERIFY(scout->window() && scout->window()->isVisible());
        window = scout->window();
        field = window->findChild<QQuickItem *>(u"searchField"_s);
        QVERIFY(field);
        QTRY_VERIFY(field->hasActiveFocus());
    }
    void type(const QString &text)
    {
        for (const QChar c : text)
            QTest::keyClick(window, c.toLatin1());
    }
    void key(Qt::Key code) { QTest::keyClick(window, code); }

    // As linhas são filhas visuais da lista, não do objeto dela
    static QQuickItem *hintIn(QQuickItem *item)
    {
        if (item->objectName() == "hint"_L1 && item->isVisible())
            return item;
        const QList<QQuickItem *> children = item->childItems();
        for (QQuickItem *child : children) {
            if (QQuickItem *found = hintIn(child))
                return found;
        }
        return nullptr;
    }
    QQuickItem *hint() const { return hintIn(window->findChild<QQuickItem *>(u"resultsList"_s)); }

private slots:
    void initTestCase()
    {
        previousHandler = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &context, const QString &text) {
            if (text.contains(".qml"_L1))
                warnings.append(text);
            previousHandler(type, context, text);
        });
        QQuickStyle::setStyle(u"Basic"_s);
    }

    void init()
    {
        Letters::opened.clear();
        auto engine = std::make_unique<SearchEngine>();
        engine->addProvider(std::make_unique<Letters>(0));
        engine->addProvider(std::make_unique<Letters>(30));
        scout = std::make_unique<Scout>(std::move(engine));
        open();
    }
    void cleanup() { scout.reset(); }

    void appearance()
    {
        QCOMPARE(window->width(), 680);
        QCOMPARE(window->height(), 62);
        QCOMPARE(field->property("placeholderText").toString(), u"Buscar no Scout..."_s);
        QVERIFY(window->flags() & Qt::FramelessWindowHint);
    }

    void growsAndShrinks()
    {
        type(u"a"_s);
        QCOMPARE(scout->results()->count(), 3);
        QTRY_COMPARE(window->height(), 62 + 3 * 54 + 13);
        field->setProperty("text", u"n"_s);
        QTRY_COMPARE(window->height(), 62 + 72);
        QVERIFY(window->findChild<QQuickItem *>(u"emptyState"_s)->isVisible());
        field->setProperty("text", QString());
        QTRY_COMPARE(window->height(), 62);
    }

    void partialIsShown()
    {
        auto *coverage = window->findChild<QQuickItem *>(u"coverage"_s);
        auto *empty = window->findChild<QQuickItem *>(u"emptyState"_s);
        QVERIFY(coverage && empty);
        type(u"a"_s);
        QTRY_VERIFY(!scout->searching());
        QVERIFY(!coverage->isVisible());
        const qreal width = field->width();
        field->setProperty("text", u"p"_s);
        QTRY_VERIFY(!scout->searching());
        QVERIFY(scout->partial());
        QVERIFY(coverage->isVisible());
        QCOMPARE(coverage->property("text").toString(), u"Resultados parciais"_s);
        QTRY_COMPARE(window->height(), 62 + 3 * 54 + 13);    // o aviso não muda o tamanho da barra
        QVERIFY(field->x() + field->width() <= coverage->x());
        // Vazio e parcial nunca é "Nenhum resultado"
        field->setProperty("text", u"q"_s);
        QTRY_VERIFY(empty->isVisible());
        QVERIFY(!coverage->isVisible());
        QVERIFY(empty->property("message").toString().startsWith(u"Nada encontrado ainda"_s));
        field->setProperty("text", u"n"_s);
        QTRY_VERIFY(!scout->searching());
        QTRY_COMPARE(empty->property("message").toString(), u"Nenhum resultado"_s);
        field->setProperty("text", u"a"_s);
        QTRY_VERIFY(!scout->searching());
        QVERIFY(!coverage->isVisible());
        QCOMPARE(field->width(), width);
    }

    void longListsScroll()
    {
        type(u"m"_s);
        QCOMPARE(scout->results()->count(), 20);
        auto *list = window->findChild<QQuickItem *>(u"resultsList"_s);
        QTRY_VERIFY(window->height() > 300);
        QTest::qWait(250);
        QVERIFY(window->height() <= scout->maximumHeight());
        for (int i = 0; i < 19; ++i)
            key(Qt::Key_Down);
        QCOMPARE(scout->results()->currentIndex(), 19);
        QTRY_VERIFY(list->property("contentY").toReal() > 0);
        key(Qt::Key_PageUp);
        QVERIFY(scout->results()->currentIndex() < 15);
    }

    void enterOpensTheSelected()
    {
        type(u"a"_s);
        key(Qt::Key_Down);
        key(Qt::Key_Down);
        key(Qt::Key_Up);
        key(Qt::Key_Return);
        QCOMPARE(Letters::opened, QStringList{u"a1"_s});
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(!scout->isVisible());
    }

    void enterBeforeTheAnswer()
    {
        type(u"d"_s);
        QCOMPARE(scout->results()->count(), 0);
        key(Qt::Key_Return);
        QVERIFY(Letters::opened.isEmpty());
        QTRY_COMPARE(Letters::opened, QStringList{u"d0"_s});
        QTRY_VERIFY(!window->isVisible());
    }

    void enterWithNothing()
    {
        key(Qt::Key_Return);
        type(u"n"_s);
        QTest::qWait(60);
        key(Qt::Key_Return);
        QTest::qWait(30);
        QVERIFY(Letters::opened.isEmpty());
        QVERIFY(window->isVisible());
    }

    void remarksDoNothing()
    {
        type(u"x"_s);
        key(Qt::Key_Return);
        QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
        QTest::qWait(80);
        QVERIFY(Letters::opened.isEmpty());
        QVERIFY(window->isVisible());
    }

    void controlEnter()
    {
        type(u"a"_s);
        key(Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(Letters::opened, QStringList{u"pasta de a1"_s});
        QTRY_VERIFY(!window->isVisible());
        // Num resultado sem segunda ação, nada acontece
        open();
        type(u"b"_s);
        QTest::keyClick(window, Qt::Key_Enter, Qt::ControlModifier | Qt::KeypadModifier);
        QTest::qWait(50);
        QCOMPARE(Letters::opened.size(), 1);
        QVERIFY(window->isVisible());
    }

    void controlShiftEnter()
    {
        type(u"a"_s);
        key(Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(Letters::opened, QStringList{u"terminal em a1"_s});
        QTRY_VERIFY(!window->isVisible());
        // Num resultado sem pasta, nada acontece
        open();
        type(u"b"_s);
        QTest::keyClick(window, Qt::Key_Enter, Qt::ControlModifier | Qt::ShiftModifier | Qt::KeypadModifier);
        QTest::qWait(50);
        QCOMPARE(Letters::opened.size(), 1);
        QVERIFY(window->isVisible());
    }

    void choosingAFilter()
    {
        type(u"f"_s);
        key(Qt::Key_Return);
        QCOMPARE(field->property("text").toString(), u"@loja "_s);    // com o espaço, pronto para digitar
        QCOMPARE(field->property("cursorPosition").toInt(), 6);
        QVERIFY(window->isVisible() && field->hasActiveFocus() && Letters::opened.isEmpty());
        QCOMPARE(scout->query(), u"@loja"_s);
        type(u"xy"_s);
        QCOMPARE(field->property("text").toString(), u"@loja xy"_s);
        // Com o mouse, o mesmo
        field->setProperty("text", u"f"_s);
        QTRY_COMPARE(window->height(), 62 + 3 * 54 + 13);
        QTest::mouseClick(window, Qt::LeftButton, {}, {300, 62 + 7 + 20});
        QTRY_COMPARE(field->property("text").toString(), u"@loja "_s);
        QTest::qWait(50);
        QVERIFY(window->isVisible());
    }

    void storeOffer()
    {
        // Sem a PStore, a mensagem é a de sempre (enterWithNothing, growsAndShrinks)
        scout.reset();
        auto engine = std::make_unique<SearchEngine>();
        engine->addProvider(std::make_unique<Letters>(30));
        engine->addProvider(std::make_unique<FakeStore>());
        scout = std::make_unique<Scout>(std::move(engine));
        open();
        FakeStore::asked.clear();
        auto *empty = window->findChild<QQuickItem *>(u"emptyState"_s);
        type(u"zz"_s);    // só o provedor imediato responderia
        QTRY_VERIFY(empty->isVisible());
        QTRY_COMPARE(empty->property("message").toString(), u"Nenhum resultado · Enter procura na PStore"_s);
        QTRY_COMPARE(window->height(), 62 + 72);    // a barra é a mesma
        QVERIFY(FakeStore::asked.isEmpty());    // a loja só é consultada quando se pede
        key(Qt::Key_Return);
        QCOMPARE(field->property("text").toString(), u"@loja zz"_s);
        QCOMPARE(FakeStore::asked, QStringList{u"zz"_s});
        QVERIFY(window->isVisible() && !scout->storeOffer());
        key(Qt::Key_Return);
        QCOMPARE(Letters::opened, QStringList{u"loja zz"_s});
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(!scout->storeOffer());
    }

    void controlC()
    {
        QClipboard *clipboard = QGuiApplication::clipboard();
        clipboard->setText(u"antes"_s);
        type(u"a"_s);
        QTRY_VERIFY(hint() && hint()->property("text").toString().contains(u"Ctrl+Enter"_s));
        key(Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(clipboard->text(), u"/pasta/a1"_s);
        QVERIFY(window->isVisible());
        QCOMPARE(hint()->property("text").toString(), u"Copiado"_s);
        QTRY_VERIFY(hint()->property("text").toString().contains(u"Ctrl+Enter"_s));
        // Com texto selecionado, é a cópia comum
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        QCOMPARE(field->property("selectedText").toString(), u"a"_s);
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(clipboard->text(), u"a"_s);
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(field->property("text").toString(), u"aa"_s);
        // Sem nada para copiar, a área de transferência fica como está
        field->setProperty("text", u"b"_s);
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(clipboard->text(), u"a"_s);
        QVERIFY(!hint());
    }

    void quitWithTheWindow()
    {
        // A janela recusa fechar: um encerramento comum do Qt era cancelado aqui (0.1.1)
        QSignalSpy leaving(qApp, &QCoreApplication::aboutToQuit);
        QTimer::singleShot(3000, qApp, [] { QCoreApplication::exit(7); });
        scout->quit();
        QCOMPARE(QCoreApplication::exec(), 0);
        QCOMPARE(leaving.count(), 1);
    }

    void escapeClosesAndClears()
    {
        type(u"abc"_s);
        QCOMPARE(scout->query(), u"abc"_s);
        key(Qt::Key_Escape);
        QVERIFY(!window->isVisible());
        QCOMPARE(scout->query(), QString());
        QCOMPARE(scout->results()->count(), 0);
        QCOMPARE(field->property("text").toString(), QString());
        open();
        QCOMPARE(window->height(), 62);
        QCOMPARE(field->property("text").toString(), QString());
    }

    void clickOpens()
    {
        type(u"a"_s);
        QTRY_COMPARE(window->height(), 62 + 3 * 54 + 13);
        QTest::mouseClick(window, Qt::LeftButton, {}, {300, 62 + 7 + 54 * 2 + 20});
        QTRY_COMPARE(Letters::opened, QStringList{u"a2"_s});
    }

    void toggleBeforeItAppears()
    {
        scout->hide();
        scout->toggle();
        scout->toggle();
        QTest::qWait(250);
        QVERIFY(!window->isVisible());
    }

    void dbus()
    {
        QVERIFY(scout->registerObject());
        QVERIFY(scout->registerService());
        // Chamadas por outra conexão, como as de outro programa
        auto other = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"outro"_s);
        const auto call = [&](const QString &method, const QVariantList &arguments = {}) {
            auto message = QDBusMessage::createMethodCall(u"org.perspicioos.Scout"_s, u"/Scout"_s, u"org.perspicioos.Scout"_s, method);
            message.setArguments(arguments);
            auto pending = other.asyncCall(message);
            while (!pending.isFinished())
                QTest::qWait(5);
            return pending.reply();
        };
        QCOMPARE(call(u"isVisible"_s).arguments().value(0).toBool(), true);
        call(u"hide"_s);
        QVERIFY(!scout->isVisible());
        call(u"search"_s, {u"abc"_s});
        QTRY_VERIFY(window->isVisible());
        QTRY_COMPARE(field->property("text").toString(), u"abc"_s);
        QCOMPARE(scout->results()->count(), 3);
        call(u"toggle"_s);
        QVERIFY(!scout->isVisible());
        // O que é interno não aparece no barramento
        QCOMPARE(call(u"activate"_s, {0}).type(), QDBusMessage::ErrorMessage);
        QDBusConnection::disconnectFromBus(u"outro"_s);
        QDBusConnection::sessionBus().unregisterService(u"org.perspicioos.Scout"_s);
        QDBusConnection::sessionBus().unregisterObject(u"/Scout"_s);
    }

    void icons()
    {
        IconProvider provider;
        QSize size;
        QVERIFY(!provider.requestPixmap(u"search/ff0000"_s, &size, {48, 48}).isNull());
        QCOMPARE(size, QSize(48, 48));
        QVERIFY(!provider.requestPixmap(u"theme/nao-existe-mesmo?revision=3"_s, &size, {32, 32}).isNull());
        QVERIFY(!provider.requestPixmap(u"theme//etc/passwd"_s, &size, {32, 32}).isNull());
        QVERIFY(!provider.requestPixmap(QString(), &size, {}).isNull());
    }

    void shadow()
    {
        const QImage image = WindowShadow::render(18, 28, 8);
        QCOMPARE(image.width(), image.height());
        const int middle = image.width() / 2;
        QCOMPARE(qAlpha(image.pixel(middle, middle)), 0);    // o vidro não escurece
        QCOMPARE(qAlpha(image.pixel(0, 0)), 0);
        QVERIFY(qAlpha(image.pixel(middle, middle + 24)) > qAlpha(image.pixel(middle, middle - 24)));    // luz de cima
    }

    void cleanupTestCase() { QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(u'\n'))); }
};

QTEST_MAIN(TestWindow)
#include "tst_window.moc"
