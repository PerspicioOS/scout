// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/filebackend.h"
#include "providers/localindex.h"
#include "providers/pathrules.h"
#include "search/searchprovider.h"

#include <QElapsedTimer>
#include <QThreadPool>

#include <memory>

class Opener;

// Arquivos e pastas, pelo nome. Os dois saem do mesmo provedor de propósito: separados, cada pesquisa
// consultaria o índice ou leria o disco duas vezes.
//
// Usa o índice do Baloo quando ele está ativo; senão, uma leitura limitada da pasta pessoal (LocalIndex).
// Tudo acontece numa única linha de trabalho, que termina sozinha depois de parada.
class FilesProvider : public SearchProvider
{
    Q_OBJECT
public:
    explicit FilesProvider(Opener *opener, QObject *parent = nullptr);
    ~FilesProvider() override;

    QString id() const override { return QStringLiteral("files"); }
    int delay() const override { return 60; }
    int minimumLength() const override { return 2; }
    int limit() const override { return 16; }

    // Também as pastas de "@terminal": é a mesma leitura, com outra ação
    bool serves(const QString &filter) const override;

    void search(const SearchQuery &query, quint64 ticket) override;
    void cancel() override;
    void activate(const SearchResult &result) override { open(result, Action::Open); }
    void activateAlternate(const SearchResult &result) override { open(result, Action::Reveal); }
    void activateTerminal(const SearchResult &result) override { open(result, Action::Terminal); }
    void prepare() override;
    void release() override;

    // Para os testes: outras regras e outro índice (nullptr = nenhum), sem ler a configuração nem o plugin
    void setSource(std::shared_ptr<PathRules> rules, FileBackend *backend, LocalIndex::Limits limits = {});

private:
    // Só a linha de trabalho usa; sobrevive ao provedor se uma tarefa ainda estiver terminando
    struct Worker {
        std::atomic_bool opened = true;    // a barra abriu: conferir configuração, montagens, índice e pastas
        bool fixed = false;                // regras dadas por setSource()
        std::shared_ptr<PathRules> rules;
        LocalIndex::Limits limits;
        FileBackend *backend = nullptr;
        bool backendLoaded = false;
        bool backendUsable = false;
        std::unique_ptr<LocalIndex> local;
        QByteArrayList localRoots;
        QElapsedTimer verified;

        void prepare();
        LocalIndex *index(const QByteArrayList &roots);
        void loadBackend();
        QList<FileMatch> external(const QStringList &words, int limit, FileKind kind, const std::atomic_bool &cancelled, bool *partial);
        QList<SearchResult> describe(const QList<FileMatch> &matches, int limit, FileKind kind, bool terminal) const;
    };

    enum class Action { Open, Reveal, Terminal };    // abrir, mostrar na pasta dele, terminal
    void open(const SearchResult &result, Action action);

    Opener *m_opener;
    std::shared_ptr<Worker> m_worker;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QThreadPool m_pool;
};
