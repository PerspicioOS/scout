// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Janelas, com uma fonte de mentira. O KWin de verdade é conferido em integration/run.py.
#include "providers/windowprovider.h"
#include "search/text.h"
#include "windows/kwinwindows.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class FakeWindows : public WindowSource
{
public:
    void start() override { ++starts; if (now == State::Stopped) now = next; }
    void stop() override { ++stops; now = State::Stopped; }
    State state() const override { return now; }
    QList<Window> windows() const override { return list; }
    bool activate(const QString &id) override
    {
        for (const Window &window : list) {
            if (window.id == id) {
                activated = id;
                return true;
            }
        }
        return false;
    }
    void become(State state) { now = state; emit stateChanged(); }

    State now = State::Stopped, next = State::Ready;
    QList<Window> list;
    QString activated;
    int starts = 0, stops = 0;
};

class TestWindows : public QObject
{
    Q_OBJECT

    FakeWindows *source = nullptr;
    std::unique_ptr<WindowProvider> provider;
    std::unique_ptr<QSignalSpy> found;

    static WindowSource::Window window(const QString &id, const QString &title, const QString &app)
    {
        WindowSource::Window one;
        one.id = id;
        one.title = title;
        one.app = app;
        one.pid = 1;
        return one;
    }
    QList<SearchResult> ask(const QString &text)
    {
        found->clear();
        provider->search({text, Text::words(text), u"janelas"_s}, 7);
        return found->value(0).value(1).value<QList<SearchResult>>();
    }

private slots:
    void init()
    {
        auto fake = std::make_unique<FakeWindows>();
        source = fake.get();
        provider = std::make_unique<WindowProvider>(std::move(fake));
        found = std::make_unique<QSignalSpy>(provider.get(), &SearchProvider::found);
    }

    void listing()
    {
        source->list = {window(u"a"_s, u"Documentos"_s, u"fine"_s), window(u"b"_s, u"Downloads"_s, u"fine"_s), window(u"c"_s, u"Página — Navegador"_s, u"firefox"_s)};
        source->list[1].minimized = true;
        source->list[2].desktop = u"Área de trabalho 2"_s;
        // O que nunca aparece: painel, o próprio Scout, superfície sem nome
        source->list.append(window(u"dock"_s, u"Dock"_s, u"perspicio-shell"_s));
        source->list.last().hidden = true;
        source->list.append(window(u"eu"_s, u"Scout"_s, u"scout"_s));
        source->list.last().pid = quint32(QCoreApplication::applicationPid());
        source->list.append(window(u"vazia"_s, {}, {}));

        QList<SearchResult> results = ask({});
        QCOMPARE(results.size(), 3);    // na ordem da fonte
        QCOMPARE(results.at(0).title, u"Documentos"_s);
        QVERIFY(results.at(1).subtitle.contains(u"Minimizada"_s) && results.at(1).hint.contains(u"restaura"_s));
        QVERIFY(results.at(2).subtitle.contains(u"Área de trabalho 2"_s));
        QCOMPARE(ask(u"fine"_s).size(), 2);    // várias do mesmo aplicativo
        QCOMPARE(ask(u"pagina"_s).size(), 1);
        QCOMPARE(ask(u"fine down"_s).size(), 1);
        QVERIFY(ask(u"nada disso"_s).isEmpty());

        provider->activate(ask(u"downloads"_s).constFirst());
        QCOMPARE(source->activated, u"b"_s);
    }

    void closedMeanwhile()
    {
        source->list = {window(u"a"_s, u"Some"_s, u"x"_s)};
        const SearchResult result = ask({}).constFirst();
        source->list.clear();
        QSignalSpy failed(provider.get(), &SearchProvider::failed);
        provider->activate(result);
        QCOMPARE(failed.count(), 1);
    }

    void refused()
    {
        source->next = WindowSource::State::Starting;
        QVERIFY(ask({}).isEmpty());
        QCOMPARE(found->at(0).at(2).toBool(), false);
        source->become(WindowSource::State::Refused);
        QCOMPARE(found->count(), 2);
        const auto results = found->at(1).at(1).value<QList<SearchResult>>();
        QCOMPARE(results.size(), 1);
        QVERIFY(!results.at(0).enabled && results.at(0).subtitle.contains(u"KWin"_s));
    }

    void onlyWhileInUse()
    {
        ask({});
        for (int i = 0; i < 5; ++i) {    // digitando: a mesma ligação
            provider->cancel();
            ask(u"a"_s);
        }
        QCOMPARE(source->stops, 0);
        provider->cancel();
        QTRY_COMPARE(source->stops, 1);
        QCOMPARE(source->state(), WindowSource::State::Stopped);
        ask({});
        provider->release();
        QCOMPARE(source->stops, 2);
        // Uma resposta que chega depois de cancelada não é usada
        source->next = WindowSource::State::Starting;
        ask({});
        provider->cancel();
        found->clear();
        source->become(WindowSource::State::Ready);
        QCOMPARE(found->count(), 0);
    }

    // Sem Wayland, como neste teste, a fonte de verdade desiste sem travar
    void withoutWayland()
    {
        KWinWindows real;
        QSignalSpy changed(&real, &WindowSource::stateChanged);
        real.start();
        QTRY_COMPARE(changed.count(), 1);
        QCOMPARE(real.state(), WindowSource::State::Unsupported);
        QVERIFY(!real.activate(u"x"_s) && real.windows().isEmpty());
        for (int i = 0; i < 20; ++i) {
            real.start();
            real.stop();
        }
    }
};

QTEST_MAIN(TestWindows)
#include "tst_windows.moc"
