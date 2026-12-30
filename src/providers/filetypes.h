// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QHash>
#include <QString>

// O que se procura entre os arquivos. Um tipo ("@pdf", "@imagens") só separa os nomes que já combinaram: a leitura
// das pastas e o índice são os mesmos para todos.
enum class FileKind { Any, Files, Folders, Pdf, Images, Videos, Music, Documents, Code, Text };

// O tipo de um arquivo pelo nome, com a base MIME do sistema. O arquivo não é aberto, e cada extensão é consultada
// uma vez só. Usado por uma única linha de trabalho.
class FileTypes
{
public:
    static bool folders(FileKind kind) { return kind == FileKind::Folders; }
    // Falso só para "qualquer coisa"
    static bool filesOnly(FileKind kind) { return kind != FileKind::Any && kind != FileKind::Folders; }

    bool matches(FileKind kind, const QString &name);
    void clear() { m_known = {}; }
    int consulted() const { return int(m_known.size()); }    // para os testes

private:
    static int kindsOf(const QString &name);
    QHash<QString, int> m_known;    // extensão -> tipos, um bit para cada
};
