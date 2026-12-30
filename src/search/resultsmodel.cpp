// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "search/resultsmodel.h"

ResultsModel::ResultsModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int ResultsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant ResultsModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const SearchResult &result = m_results.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole: return result.title;
    case SubtitleRole: return result.subtitle;
    case IconRole: return result.icon;
    case HintRole: return result.hint;
    case CaptionRole: return result.caption;
    }
    return {};
}

QHash<int, QByteArray> ResultsModel::roleNames() const
{
    return {{TitleRole, "title"}, {SubtitleRole, "subtitle"}, {IconRole, "iconName"}, {HintRole, "hint"}, {CaptionRole, "caption"}};
}

void ResultsModel::setResults(const QList<SearchResult> &results)
{
    const int before = count();
    const int after = int(results.size());
    const int common = qMin(before, after);

    if (after < before) {
        beginRemoveRows({}, after, before - 1);
        m_results.resize(after);
        endRemoveRows();
    }
    for (int row = 0; row < common; ++row) {
        if (m_results.at(row) == results.at(row))
            continue;
        m_results[row] = results.at(row);
        emit dataChanged(index(row), index(row));
    }
    if (after > before) {
        beginInsertRows({}, before, after - 1);
        m_results.append(results.sliced(before));
        endInsertRows();
    }
    if (before != after)
        emit countChanged();

    int row = after > 0 ? 0 : -1;
    if (!m_chosen.isEmpty()) {
        for (int i = 0; i < after; ++i) {
            if (m_results.at(i).key == m_chosen) {
                row = i;
                break;
            }
        }
    }
    setCurrent(row);
}

void ResultsModel::resetSelection()
{
    m_chosen.clear();
    setCurrent(m_results.isEmpty() ? -1 : 0);
}

void ResultsModel::moveSelection(int delta)
{
    if (!m_results.isEmpty())
        select(qBound(0, m_current + delta, count() - 1));
}

void ResultsModel::select(int row)
{
    if (row < 0 || row >= count())
        return;
    m_chosen = m_results.at(row).key;
    setCurrent(row);
}

void ResultsModel::setCurrent(int row)
{
    if (row == m_current)
        return;
    m_current = row;
    emit currentIndexChanged();
}
