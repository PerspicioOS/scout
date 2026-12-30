// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QList>
#include <QObject>
#include <QStringList>

struct SearchQuery {
    QString text;         // como foi digitada, sem espaços nas pontas e sem o filtro
    QStringList words;    // normalizada: sem acentos e em minúsculas
    QString filter = {};  // "loja" em "@loja blender"; vazio na pesquisa comum (search/filters.h)
};

struct SearchResult {
    QString key;         // identidade estável do item, única entre todos os provedores ("app:fine.desktop")
    QString provider;    // preenchido pelo mecanismo
    QString title;
    QString subtitle;
    QString icon;        // nome no tema de ícones ou caminho absoluto de uma imagem
    QString target;      // só o provedor entende: identificador .desktop, caminho, expressão...
    int score = 0;       // de 1 a cerca de 120; veja docs/PROVEDORES.md

    QString hint = {};        // ações disponíveis, mostradas só na linha selecionada
    QString copy = {};        // o que Ctrl+C copia; vazio = nada
    bool alternate = false;   // Ctrl+Enter chama activateAlternate()
    bool terminal = false;    // Ctrl+Shift+Enter chama activateTerminal()
    QString completion = {};  // em vez de abrir, Enter troca a pesquisa por este texto ("@loja ")
    bool enabled = true;      // falso = só informa (conta incompleta, divisão por zero): Enter não faz nada
    QString caption = {};     // assunto da linha, discreto, ao lado do título ("Arquivos e documentos")
    bool firm = true;         // no topo, continua lá quando chegam os provedores demorados

    bool operator==(const SearchResult &o) const
    {
        return key == o.key && provider == o.provider && title == o.title && subtitle == o.subtitle
            && icon == o.icon && target == o.target && score == o.score && hint == o.hint && copy == o.copy
            && alternate == o.alternate && terminal == o.terminal && completion == o.completion && caption == o.caption && enabled == o.enabled && firm == o.firm;
    }
};

// Uma fonte de resultados. O mecanismo não conhece nenhum provedor em particular: para integrar outro
// aplicativo basta implementar esta classe e registrá-la em Scout. Guia: docs/PROVEDORES.md.
//
// Regras: tudo aqui é chamado na linha da interface e deve voltar na hora. Trabalho demorado vai para
// outra linha, e o resultado volta pelo sinal found(), emitido na linha da interface.
class SearchProvider : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    virtual QString id() const = 0;
    // Espera depois da última tecla, em ms. 0 = responde dentro do próprio search()
    virtual int delay() const { return 0; }
    // Tamanho mínimo da pesquisa, em caracteres
    virtual int minimumLength() const { return 1; }
    // Máximo de resultados deste provedor na lista
    virtual int limit() const { return 8; }
    static constexpr int MaxFiltered = 24;    // com um filtro, a lista inteira é de um assunto só
    int limitFor(const QString &filter) const { return filter.isEmpty() ? limit() : MaxFiltered; }
    // Participa desta pesquisa? Vazio = a comum. Só os provedores que respondem "sim" são chamados.
    virtual bool serves(const QString &filter) const { return filter.isEmpty(); }
    // Com um filtro, responde antes de se digitar qualquer coisa ("@locais" mostra todos os locais)
    virtual bool browses() const { return false; }
    // O que estava na lista continua nela, a cada tecla, enquanto o título combinar. Falso quando a resposta não está
    // no título: o conteúdo de um documento.
    virtual bool matchesTitle() const { return true; }

    virtual void search(const SearchQuery &query, quint64 ticket) = 0;
    // A pesquisa em andamento perdeu a validade
    virtual void cancel() {}
    // Abre um resultado que este provedor criou
    virtual void activate(const SearchResult &result) = 0;
    // A segunda ação de um resultado que declarou "alternate"
    virtual void activateAlternate(const SearchResult &) {}
    // Abre o terminal na pasta de um resultado que declarou "terminal"
    virtual void activateTerminal(const SearchResult &) {}

    virtual void prepare() {}    // a janela vai aparecer
    virtual void release() {}    // a janela fechou faz algum tempo: devolva a memória

signals:
    // Conjunto completo até agora (substitui o anterior), com o ticket recebido em search()
    // partial = nem tudo foi visto (limites, índice incompleto): a barra avisa, em vez de afirmar que não há.
    // Com finished = false, a busca continua, e uma resposta melhor ainda pode chegar.
    void found(quint64 ticket, const QList<SearchResult> &results, bool finished, bool partial = false);
    void failed(const QString &title, const QString &reason);
};
