// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/pathrules.h"
#include "search/searchprovider.h"

#include <QThreadPool>

#include <memory>

class Opener;

// Locais: a pasta pessoal, as pastas padrão (QStandardPaths), os favoritos do Fine e as pastas acrescentadas no
// scout.conf. Só as pastas em si; o que há nelas é com o FilesProvider.
//
// A lista é lida fora da linha da interface quando a barra abre, e a pesquisa responde da memória.
class PlacesProvider : public SearchProvider
{
    Q_OBJECT
public:
    explicit PlacesProvider(Opener *opener, QObject *parent = nullptr);
    ~PlacesProvider() override;

    QString id() const override { return QStringLiteral("places"); }
    int minimumLength() const override { return 2; }
    bool serves(const QString &filter) const override;
    bool browses() const override { return true; }
    void search(const SearchQuery &query, quint64 ticket) override;
    void cancel() override { m_waiting = false; }
    void activate(const SearchResult &result) override { open(result, Action::Open); }
    void activateAlternate(const SearchResult &result) override { open(result, Action::Reveal); }
    void activateTerminal(const SearchResult &result) override { open(result, Action::Terminal); }
    void prepare() override;
    void release() override;

    struct Place {
        QString name;
        QString path;
        QString icon;
        QString kind;           // "Local", "Favorito do Fine"...
        QStringList terms;      // normalizados: o nome, o nome da pasta e outros nomes dela
    };
    // Lê e confere. Demorado para a linha da interface: roda na de trabalho.
    static QList<Place> read(const PathRules &rules, bool favorites);
    // O arquivo de configuração do Fine, só para leitura
    static QStringList fineFavorites();

private:
    enum class Action { Open, Reveal, Terminal };
    struct Worker {
        std::shared_ptr<PathRules> rules;
        void prepare();
    };

    void open(const SearchResult &result, Action action);
    void answer();

    Opener *m_opener;
    std::shared_ptr<Worker> m_worker;
    QList<Place> m_places;
    SearchQuery m_query;
    quint64 m_ticket = 0;
    quint64 m_reading = 0;     // leitura mais recente
    bool m_requested = false;
    bool m_ready = false;
    bool m_waiting = false;    // há uma pesquisa esperando a leitura
    QThreadPool m_pool;
};
