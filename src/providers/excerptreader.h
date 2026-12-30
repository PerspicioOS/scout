// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QString>
#include <QStringList>
#include <QtPlugin>

#include <atomic>

// Onde as palavras aparecem dentro de um documento.
struct Excerpt {
    bool read = false;       // o documento pôde ser lido, inteiro ou até o limite
    bool complete = false;   // todas as palavras foram encontradas
    QString text;            // "…a linha com a ocorrência…"; vazio = nada encontrado
    int line = 0;            // nos arquivos de texto, a partir de 1
    int page = 0;            // nos PDF, a partir de 1
};

// Procura as palavras num documento, aos pedaços e com limites: nenhum documento é carregado inteiro na memória, e nada é
// guardado. É um plugin (lib/scout), carregado na primeira pesquisa com "@conteudo".
class ExcerptReader
{
public:
    struct Limits {
        qint64 bytes = 4 * 1024 * 1024;           // de texto lido, já descompactado, por documento
        qint64 archive = 64 * 1024 * 1024;        // tamanho dos DOCX, ODT... que são abertos
        int milliseconds = 1200;                  // por documento
    };
    virtual ~ExcerptReader() = default;
    virtual Excerpt find(const QString &path, const QStringList &words, const Limits &limits, const std::atomic_bool &cancelled) = 0;
};

#define ScoutExcerptReader_iid "org.perspicioos.Scout.ExcerptReader/1"
Q_DECLARE_INTERFACE(ExcerptReader, ScoutExcerptReader_iid)
