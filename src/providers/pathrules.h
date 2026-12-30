// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/mounttable.h"

#include <QByteArray>
#include <QByteArrayList>
#include <QHash>
#include <QString>

#include <memory>
#include <vector>

// Onde a busca de arquivos pode olhar e o que ela pode mostrar. As mesmas regras valem para a leitura
// própria (LocalIndex), para o que vem do Baloo e para o momento de abrir (FilesProvider).
//
// Pastas autorizadas: a pessoal, as pastas padrão do usuário (Documentos, Imagens...), as que a pessoa
// escolheu na Pesquisa de arquivos do KDE e as de "Include" em ~/.config/scout/scout.conf.
// Dentro delas ficam de fora: ocultos, caches, pastas técnicas, discos de rede e o que foi excluído, no
// scout.conf ou no KDE. Entre duas regras de pasta, vale a mais específica.
//
// Lê a configuração, nunca grava. Usada só pela linha de trabalho, depois de criada.
class PathRules
{
public:
    // Configuração desta sessão
    static std::shared_ptr<PathRules> load();
    // Muda quando algum dos arquivos de configuração é criado, alterado ou apagado
    static QByteArray currentSignature();

    struct Setup {
        QString home;
        QStringList personal;       // pastas padrão do usuário
        QStringList technical;      // cache, dados e configurações dos programas
        QList<QByteArray> configs;  // conteúdo dos scout.conf
        bool balooFoldersSet = false;
        QStringList balooFolders;
        QStringList balooExcluded;
        MountTable mounts;
        QByteArray signature;
    };
    explicit PathRules(const Setup &setup);

    const QByteArray &signature() const { return m_signature; }
    const MountTable &mounts() const { return m_mounts; }

    // Por onde começar a ler: caminhos sem atalhos, sem repetir uma pasta que está dentro de outra
    const QByteArrayList &roots() const { return m_roots; }
    // As pastas de "Include" que o índice do Baloo não alcança
    QByteArrayList outsideBaloo() const;

    // Só pelo nome: ocultos, pastas técnicas e os nomes excluídos na configuração
    bool skips(const char *name) const;
    // Só pelo texto do caminho, sem tocar no disco
    bool allows(const QByteArray &path) const;
    // Filhos diretos de uma pasta que têm regra própria
    struct Children { QByteArrayList excluded, personal; };
    Children childrenOf(const QByteArray &folder) const;
    // Pasta aberta que não deve ser lida: cache marcado com CACHEDIR.TAG ou a raiz de outro sistema
    static bool opaque(int fd);

    // Troca a pasta pessoal pelo lugar verdadeiro, quando ela é um atalho para outro disco
    QByteArray normalized(const QByteArray &path) const;
    // Segue os atalhos um a um, sem encostar em discos de rede. Falso se não existe ou não é permitido.
    bool resolve(const QByteArray &path, QByteArray *real, bool followLast = true) const;

    struct Target { bool valid = false; bool folder = false; };
    // Confere tudo: o lugar, o destino dos atalhos, o tipo e a permissão de leitura
    Target check(const QString &path) const;
    // Um lugar escolhido pela pessoa (favorito do Fine, Include): só a pasta, não o que há nela. Pode estar fora
    // das pastas autorizadas, mas não num disco de rede nem no que foi excluído.
    bool place(const QString &path) const;
    // "ReadTextFiles=true" em [Content]: a pessoa autorizou ler arquivos de texto em "@conteudo"
    bool readsTextFiles() const { return m_readsTextFiles; }
    const QByteArrayList &included() const { return m_included; }
    static QString display(const QString &path);    // "~/Documentos"
    void forgetFolders() { m_opaque.clear(); }

private:
    struct Rule { QByteArray path; bool allow; int rank; };

    void read(const QByteArray &config, QStringList *include, QStringList *exclude);
    void add(const QString &path, bool allow, int rank);
    bool decision(const QByteArray &path) const;
    bool reachable(const QByteArray &root, const QByteArray &path) const;
    bool insideOpaque(const QByteArray &path) const;
    bool opaqueBetween(const QByteArray &root, const QByteArray &path) const;
    const QByteArray *rootOf(const QByteArray &path) const;

    QByteArray m_signature;
    bool m_readsTextFiles = false;
    MountTable m_mounts;
    QByteArray m_homeText;
    QByteArray m_home;
    std::vector<Rule> m_rules;
    std::vector<QByteArray> m_names;    // nomes excluídos, com * e ?
    QByteArrayList m_authorized;
    QByteArrayList m_roots;
    QByteArrayList m_personal;
    QByteArrayList m_included;
    std::vector<Rule> m_baloo;
    mutable QHash<QByteArray, bool> m_opaque;
};
