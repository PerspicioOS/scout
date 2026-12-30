// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/excerptreader.h"
#include "providers/fileaccess.h"
#include "search/filters.h"

// Texto dentro dos documentos, só com "@conteudo". Quem encontra é o índice do Baloo, se a pessoa o deixou ligado: o Scout
// não cria um segundo índice nem liga o do KDE. Dos primeiros resultados, lê o bastante para mostrar o trecho.
//
// Sem o índice, só procura em arquivos de texto simples, e só com "ReadTextFiles=true" no scout.conf.
class ContentProvider : public SearchProvider
{
    Q_OBJECT
public:
    struct Limits {
        int files = 2000;                         // arquivos de texto lidos por pesquisa
        qint64 fileSize = 1024 * 1024;            // maiores do que isso ficam de fora
        qint64 total = 64 * 1024 * 1024;
        int milliseconds = 3000;
        int excerpts = 12;                        // documentos lidos para mostrar o trecho
        int excerptMilliseconds = 2500;           // no total
    };

    ContentProvider(Opener *opener, std::shared_ptr<FileAccess> files, QObject *parent = nullptr);
    ~ContentProvider() override;

    QString id() const override { return QStringLiteral("content"); }
    int delay() const override { return 150; }
    int minimumLength() const override { return 3; }
    bool matchesTitle() const override { return false; }
    bool serves(const QString &filter) const override { return filter == Filters::Content; }
    void search(const SearchQuery &query, quint64 ticket) override;
    void cancel() override;
    void activate(const SearchResult &result) override { open(result, FileAccess::Action::Open); }
    void activateAlternate(const SearchResult &result) override { open(result, FileAccess::Action::Reveal); }
    void activateTerminal(const SearchResult &result) override { open(result, FileAccess::Action::Terminal); }
    void prepare() override { m_files->prepare(); }
    void release() override;

    void setReader(ExcerptReader *reader);    // para os testes; nullptr = nenhum
    void setLimits(const Limits &limits) { m_limits = limits; }

private:
    struct Hit { QString path; Excerpt excerpt; };
    struct Reader {
        ExcerptReader *plugin = nullptr;
        bool loaded = false;
        void load();
    };
    struct Task;

    SearchResult describe(const Hit &hit, int position) const;
    void open(const SearchResult &result, FileAccess::Action action);

    Opener *m_opener;
    std::shared_ptr<FileAccess> m_files;
    std::shared_ptr<Reader> m_reader = std::make_shared<Reader>();
    std::shared_ptr<std::atomic_bool> m_cancelled;
    Limits m_limits;
};
