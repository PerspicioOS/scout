// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "search/filters.h"

#include "search/text.h"

#include <QCoreApplication>

#include <algorithm>

using namespace Qt::StringLiterals;

const QList<Filters::Filter> &Filters::all()
{
    const auto tr = [](const char *text) { return QCoreApplication::translate("Filters", text); };
    static const QString system = tr("Aplicativos e sistema"), files = tr("Arquivos e documentos"),
                         work = tr("Produtividade"), tools = tr("Ferramentas");
    static const QList<Filter> filters{
        {Apps, tr("Aplicativos instalados"), u"applications-all"_s, {}, 1, system, {u"programas"_s}},
        {Windows, tr("Janelas abertas"), u"preferences-system-windows"_s, {}, 1, system, {u"abertas"_s}},
        {Processes, tr("Programas em execução, no Pulse"), u"pulse"_s, {}, 1, system, {u"memoria"_s}},
        {Settings, tr("Configurações do sistema, no PConfig"), u"pconfig"_s, {}, 1, system, {u"ajustes"_s}},
        {Store, tr("Aplicativos disponíveis na PStore"), u"pstore"_s, tr("Digite o nome de um aplicativo"), 2, system, {u"instalar"_s}},
        {Files, tr("Arquivos, pelo nome"), u"fine"_s, tr("Digite parte do nome do arquivo"), 2, files, {}},
        {Folders, tr("Pastas, pelo nome"), u"folder"_s, tr("Digite parte do nome da pasta"), 2, files, {u"diretorios"_s}},
        {Places, tr("Pastas pessoais e favoritos do Fine"), u"user-home"_s, {}, 1, files, {u"favoritos"_s}},
        {Recent, tr("Arquivos usados há pouco tempo"), u"document-open-recent"_s, {}, 1, files, {u"historico"_s, u"ultimos"_s}},
        {Content, tr("Texto dentro dos documentos"), u"edit-find"_s, tr("Digite uma palavra que está no documento"), 3, files, {u"texto"_s}},
        {Documents, tr("Textos, planilhas, apresentações e PDF"), u"x-office-document"_s, tr("Digite parte do nome do documento"), 2, files, {u"planilhas"_s, u"apresentacoes"_s}},
        {Pdf, tr("Documentos PDF"), u"application-pdf"_s, tr("Digite parte do nome do PDF"), 2, files, {}},
        {Images, tr("Fotos e imagens"), u"image-x-generic"_s, tr("Digite parte do nome da imagem"), 2, files, {u"fotos"_s}},
        {Videos, tr("Vídeos"), u"video-x-generic"_s, tr("Digite parte do nome do vídeo"), 2, files, {u"filmes"_s}},
        {Music, tr("Músicas e outros áudios"), u"audio-x-generic"_s, tr("Digite parte do nome da música"), 2, files, {u"audio"_s}},
        {Calculator, tr("Contas"), u"pcalc"_s, tr("Digite uma conta"), 1, work, {u"contas"_s}},
        {Units, tr("Conversão de unidades"), u"pcalc"_s, tr("Digite, por exemplo, 10 km em m"), 1, work, {u"unidades"_s, u"medidas"_s}},
        {Terminal, tr("Abrir o Vox em uma pasta"), u"vox"_s, {}, 1, tools, {u"console"_s}},
        {Code, tr("Arquivos de código-fonte"), u"text-x-script"_s, tr("Digite parte do nome do arquivo"), 2, tools, {u"fonte"_s}},
    };
    return filters;
}

const Filters::Filter *Filters::find(const QString &id)
{
    const QList<Filter> &filters = all();
    const auto it = std::find_if(filters.cbegin(), filters.cend(), [&id](const Filter &filter) { return filter.id == id; });
    return it == filters.cend() ? nullptr : &*it;
}

bool Filters::suggests(const Filter &filter, const QString &typed)
{
    if (filter.id.startsWith(typed))
        return true;
    // Uma letra só ficaria com metade da lista por causa das palavras
    return typed.size() >= 2 && std::any_of(filter.keywords.cbegin(), filter.keywords.cend(), [&typed](const QString &word) {
        return word.startsWith(typed);
    });
}

Filters::Parsed Filters::parse(const QString &typed)
{
    const QString text = typed.trimmed();
    if (!text.startsWith(u'@'))
        return {{}, text};
    const auto space = std::find_if(text.cbegin(), text.cend(), [](QChar c) { return c.isSpace(); });
    const QString name = Text::folded(text.sliced(1, space - text.cbegin() - 1));
    if (find(name))
        return {name, text.sliced(space - text.cbegin()).trimmed()};
    // Ainda sem espaço: o começo de um filtro mostra os que combinam
    if (space == text.cend()) {
        const QList<Filter> &filters = all();
        if (std::any_of(filters.cbegin(), filters.cend(), [&name](const Filter &filter) { return suggests(filter, name); }))
            return {Choosing, name};
    }
    return {{}, text};
}
