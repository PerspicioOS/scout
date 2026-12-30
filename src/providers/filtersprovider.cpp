// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/filtersprovider.h"

#include "providers/opener.h"

#include <QIcon>

using namespace Qt::StringLiterals;

FiltersProvider::FiltersProvider(Opener *opener, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
{
}

QString FiltersProvider::missing(const QString &filter) const
{
    if (filter == Filters::Settings && !m_opener->hasSettings())
        return u"PConfig"_s;
    if (filter == Filters::Store && !m_opener->hasStore())
        return u"PStore"_s;
    if (filter == Filters::Processes && !m_opener->hasMonitor())
        return u"Pulse"_s;
    if (filter == Filters::Terminal && !m_opener->hasTerminal())
        return u"Vox"_s;
    return {};
}

static QString iconOf(const Filters::Filter &filter)
{
    if (QIcon::hasThemeIcon(filter.icon))
        return filter.icon;
    return filter.id == Filters::Files ? u"system-file-manager"_s
        : filter.id == Filters::Calculator || filter.id == Filters::Units ? u"accessories-calculator"_s : u"system-search"_s;
}

void FiltersProvider::search(const SearchQuery &query, quint64 ticket)
{
    QList<SearchResult> results;
    if (query.filter == Filters::Choosing) {
        const QList<Filters::Filter> &filters = Filters::all();
        QString group;
        for (const Filters::Filter &filter : filters) {
            if (!Filters::suggests(filter, query.words.value(0)) || !missing(filter.id).isEmpty())
                continue;
            SearchResult result;
            result.key = "filter:"_L1 + filter.id;
            result.title = u'@' + filter.id;
            result.subtitle = filter.description;
            result.icon = iconOf(filter);
            result.completion = u'@' + filter.id + u' ';
            result.score = 100 - int(results.size());
            // O nome do grupo aparece uma vez, na primeira linha dele: sem títulos que aumentem a lista
            if (filter.group != group)
                result.caption = group = filter.group;
            results.append(result);
        }
    } else if (const Filters::Filter *filter = Filters::find(query.filter)) {
        const QString application = missing(filter->id);
        const bool waiting = !filter->prompt.isEmpty() && query.text.size() < filter->minimum;
        if (!application.isEmpty() || waiting) {
            SearchResult result;
            result.key = "filter:"_L1 + filter->id;
            result.title = application.isEmpty() ? filter->prompt : tr("O %1 não está instalado").arg(application);
            if (filter->id == Filters::Store && !application.isEmpty())
                result.title = tr("A PStore não está instalada");
            result.subtitle = filter->description;
            result.icon = iconOf(*filter);
            result.score = 1;
            result.enabled = false;
            result.firm = false;
            results.append(result);
        }
    }
    emit found(ticket, results, true);
}
