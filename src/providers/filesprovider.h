// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/fileaccess.h"

// Arquivos e pastas, pelo nome. Os dois saem do mesmo provedor de propósito: separados, cada pesquisa
// consultaria o índice ou leria o disco duas vezes.
//
// Usa o índice do Baloo quando ele está ativo; senão, uma leitura limitada da pasta pessoal (LocalIndex).
// "@pdf", "@imagens" e os outros tipos passam pelo mesmo caminho.
class FilesProvider : public SearchProvider
{
    Q_OBJECT
public:
    // files: o acesso dividido com os outros provedores de arquivos; nullptr = um só dele
    explicit FilesProvider(Opener *opener, std::shared_ptr<FileAccess> files = nullptr, QObject *parent = nullptr);
    ~FilesProvider() override;

    QString id() const override { return QStringLiteral("files"); }
    int delay() const override { return 60; }
    int minimumLength() const override { return 2; }
    int limit() const override { return 16; }

    // Também as pastas de "@terminal": é a mesma leitura, com outra ação
    bool serves(const QString &filter) const override;

    void search(const SearchQuery &query, quint64 ticket) override;
    void cancel() override;
    void activate(const SearchResult &result) override { open(result, FileAccess::Action::Open); }
    void activateAlternate(const SearchResult &result) override { open(result, FileAccess::Action::Reveal); }
    void activateTerminal(const SearchResult &result) override { open(result, FileAccess::Action::Terminal); }
    void prepare() override;
    void release() override;

    // Para os testes: outras regras e outro índice (nullptr = nenhum), sem ler a configuração nem o plugin
    void setSource(std::shared_ptr<PathRules> rules, FileBackend *backend, LocalIndex::Limits limits = {});

private:
    void open(const SearchResult &result, FileAccess::Action action);

    Opener *m_opener;
    std::shared_ptr<FileAccess> m_files;
    std::shared_ptr<std::atomic_bool> m_cancelled;
};
