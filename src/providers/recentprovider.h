// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/fileaccess.h"
#include "providers/recentfiles.h"
#include "search/filters.h"

// Arquivos usados há pouco tempo, só com "@recentes". Passam pelas mesmas regras de pastas da busca de arquivos.
class RecentProvider : public SearchProvider
{
    Q_OBJECT
public:
    RecentProvider(Opener *opener, std::shared_ptr<FileAccess> files, QObject *parent = nullptr);
    ~RecentProvider() override;

    QString id() const override { return QStringLiteral("recent"); }
    int delay() const override { return 40; }
    bool browses() const override { return true; }
    bool serves(const QString &filter) const override { return filter == Filters::Recent; }
    void search(const SearchQuery &query, quint64 ticket) override;
    void cancel() override;
    void activate(const SearchResult &result) override { open(result, FileAccess::Action::Open); }
    void activateAlternate(const SearchResult &result) override { open(result, FileAccess::Action::Reveal); }
    void activateTerminal(const SearchResult &result) override { open(result, FileAccess::Action::Terminal); }
    void prepare() override { m_files->prepare(); }
    void release() override;

private:
    // Do arquivo já lido, enquanto ele não muda e a barra está em uso
    struct Known {
        QString file;
        QDateTime modified;
        qint64 size = -1;
        QList<RecentFiles::Entry> entries;
    };
    void open(const SearchResult &result, FileAccess::Action action);

    Opener *m_opener;
    std::shared_ptr<FileAccess> m_files;
    std::shared_ptr<Known> m_known = std::make_shared<Known>();
    std::shared_ptr<std::atomic_bool> m_cancelled;
};
