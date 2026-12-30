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
    static const QList<Filter> filters{
        {Apps, tr("Aplicativos instalados"), u"applications-all"_s, {}},
        {Files, tr("Arquivos, pelo nome"), u"fine"_s, tr("Digite parte do nome do arquivo"), 2},
        {Folders, tr("Pastas, pelo nome"), u"folder"_s, tr("Digite parte do nome da pasta"), 2},
        {Places, tr("Pastas pessoais e favoritos do Fine"), u"user-home"_s, {}},
        {Settings, tr("Configurações do sistema, no PConfig"), u"pconfig"_s, {}},
        {Store, tr("Aplicativos disponíveis na PStore"), u"pstore"_s, tr("Digite o nome de um aplicativo"), 2},
        {Processes, tr("Programas em execução, no Pulse"), u"pulse"_s, {}},
        {Terminal, tr("Abrir o Vox em uma pasta"), u"vox"_s, {}},
        {Calculator, tr("Contas"), u"pcalc"_s, tr("Digite uma conta")},
    };
    return filters;
}

const Filters::Filter *Filters::find(const QString &id)
{
    const QList<Filter> &filters = all();
    const auto it = std::find_if(filters.cbegin(), filters.cend(), [&id](const Filter &filter) { return filter.id == id; });
    return it == filters.cend() ? nullptr : &*it;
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
        if (std::any_of(filters.cbegin(), filters.cend(), [&name](const Filter &filter) { return filter.id.startsWith(name); }))
            return {Choosing, name};
    }
    return {{}, text};
}
