// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "search/resultsmodel.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <memory>

class Opener;
class QAction;
class QJSEngine;
class QQmlComponent;
class QQmlEngine;
class QQuickWindow;
class QScreen;
class SearchEngine;
class WindowShadow;

// O programa residente: atalho global, interface D-Bus (org.perspicioos.Scout), janela e pesquisa.
class Scout : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_CLASSINFO("D-Bus Interface", "org.perspicioos.Scout")
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
    Q_PROPERTY(bool partial READ partial NOTIFY partialChanged)
    Q_PROPERTY(bool storeOffer READ storeOffer NOTIFY storeOfferChanged)
    Q_PROPERTY(ResultsModel *results READ results CONSTANT)
    Q_PROPERTY(int topMargin READ topMargin NOTIFY placed)
    Q_PROPERTY(int maximumWidth READ maximumWidth NOTIFY placed)
    Q_PROPERTY(int maximumHeight READ maximumHeight NOTIFY placed)
    Q_PROPERTY(int iconRevision READ iconRevision NOTIFY iconRevisionChanged)

public:
    explicit Scout(std::unique_ptr<SearchEngine> engine, QObject *parent = nullptr);
    ~Scout() override;
    static Scout *create(QQmlEngine *, QJSEngine *);    // a instância única, para o QML

    static std::unique_ptr<SearchEngine> defaultEngine();

    bool registerObject();     // antes de poder responder
    bool registerService();    // depois; false = já existe um Scout nesta sessão
    void registerShortcut();
    bool preload();            // cria a janela, sem mostrar

    QString query() const;
    void setQuery(const QString &text);
    bool searching() const;
    bool partial() const;    // nem tudo pôde ser pesquisado
    bool storeOffer() const { return m_storeOffer; }    // nada encontrado, e a PStore pode ter: Enter procura lá
    ResultsModel *results() { return &m_model; }
    int topMargin() const { return m_topMargin; }
    int maximumWidth() const { return m_maximumWidth; }
    int maximumHeight() const { return m_maximumHeight; }
    int iconRevision() const { return m_iconRevision; }

    Q_INVOKABLE void activate(int row);    // clique
    Q_INVOKABLE void accept();             // Enter: o selecionado, ou o primeiro que chegar

    Q_INVOKABLE void alternate();          // Ctrl+Enter: a segunda ação do selecionado
    Q_INVOKABLE void terminal();           // Ctrl+Shift+Enter: o terminal na pasta do selecionado
    Q_INVOKABLE bool copy();               // Ctrl+C: falso = o selecionado não tem o que copiar

    // Logo depois da primeira abertura, enquanto a pessoa ainda não digitou
    Q_INVOKABLE void warmUp();

    QQuickWindow *window() const;

public slots:
    Q_SCRIPTABLE void show();
    Q_SCRIPTABLE void hide();
    Q_SCRIPTABLE void toggle();
    // Abre já com um texto pesquisado, para outros aplicativos do Perspicio OS
    Q_SCRIPTABLE void search(const QString &text);
    Q_SCRIPTABLE bool isVisible() const { return m_shown; }
    Q_SCRIPTABLE void quit();

signals:
    void queryChanged();
    void searchingChanged();
    void partialChanged();
    void storeOfferChanged();
    void placed();
    void iconRevisionChanged();
    // Para a janela: a barra acabou de aparecer
    void opened();
    void copied();
    void completed(const QString &text);    // um filtro foi escolhido: o campo recebe o texto e o cursor vai para o fim
    Q_SCRIPTABLE void visibleChanged(bool visible);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refreshIcons();
    void openOn(QScreen *screen);
    void place(const QScreen *screen);
    void trim();
    void leave();
    void updateStoreOffer();
    void notify(const QString &title, const QString &reason);

    static Scout *s_instance;

    std::unique_ptr<SearchEngine> m_engine;
    std::unique_ptr<Opener> m_opener;    // só para a cópia
    ResultsModel m_model;
    std::unique_ptr<QQmlEngine> m_qml;
    QPointer<QQuickWindow> m_window;
    std::unique_ptr<WindowShadow> m_shadow;
    QAction *m_shortcut = nullptr;
    QTimer m_trim;
    QElapsedTimer m_clock;    // só para as medições (SCOUT_BENCH)
    int m_topMargin = 160;
    int m_maximumWidth = 680;
    int m_maximumHeight = 560;
    int m_iconRevision = 0;
    bool m_shown = false;       // pedida ou na tela
    bool m_acceptNext = false;
    bool m_warm = false;
    bool m_storeOffer = false;
    const bool m_bench;
};
