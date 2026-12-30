// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "search/searchprovider.h"

#include <QAbstractListModel>
#include <QtQml/qqmlregistration.h>

// Resultados na tela e qual deles está selecionado.
class ResultsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Criado pelo Scout")
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentIndexChanged)

public:
    enum Role { TitleRole = Qt::UserRole + 1, SubtitleRole, IconRole, HintRole, CaptionRole };

    explicit ResultsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_results.size()); }
    int currentIndex() const { return m_current; }
    SearchResult at(int row) const { return m_results.value(row); }

    // Aproveita as linhas que já existem; a escolha feita com as setas acompanha o item escolhido
    void setResults(const QList<SearchResult> &results);
    // Pesquisa nova: a seleção volta ao primeiro
    void resetSelection();

    Q_INVOKABLE void moveSelection(int delta);
    Q_INVOKABLE void select(int row);

signals:
    void countChanged();
    void currentIndexChanged();

private:
    void setCurrent(int row);

    QList<SearchResult> m_results;
    QString m_chosen;    // item escolhido com as setas; vazio = o primeiro
    int m_current = -1;
};
