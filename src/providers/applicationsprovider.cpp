// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/applicationsprovider.h"

#include "providers/opener.h"
#include "search/text.h"

#include <KApplicationTrader>
#include <KService>
#include <KSycoca>

#include <QCollator>
#include <QFileInfo>
#include <QProcess>

using namespace Qt::StringLiterals;

ApplicationsProvider::ApplicationsProvider(Opener *opener, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
{
    connect(opener, &Opener::failed, this, &SearchProvider::failed);
    // Aplicativo instalado, removido ou alterado: a lista é refeita na próxima vez que for preciso
    connect(KSycoca::self(), &KSycoca::databaseChanged, this, [this] {
        m_apps.clear();
        m_loaded = false;
    });
}

void ApplicationsProvider::load()
{
    if (m_loaded)
        return;
    m_loaded = true;
    // O KApplicationTrader já respeita Hidden, TryExec e OnlyShowIn/NotShowIn
    const KService::List services = KApplicationTrader::query([](const KService::Ptr &service) {
        return !service->noDisplay() && !service->exec().isEmpty() && service->desktopEntryName() != "scout"_L1;
    });
    m_apps.clear();
    m_apps.reserve(services.size());
    for (const KService::Ptr &service : services) {
        App app;
        app.id = service->menuId().isEmpty() ? service->storageId() : service->menuId();
        app.name = service->name();
        app.icon = service->icon();
        const QString generic = service->genericName();
        app.subtitle = !generic.isEmpty() && generic != app.name ? generic : tr("Aplicativo");
        app.foldedName = Text::folded(app.name);
        app.generic = Text::folded(generic);
        const QStringList command = QProcess::splitCommand(service->exec());
        // Em Flatpaks e scripts o comando é o do intermediário, e não diz nada sobre o aplicativo
        static const QStringList wrappers{u"flatpak"_s, u"env"_s, u"sh"_s, u"bash"_s, u"python3"_s, u"pkexec"_s};
        const QString program = command.isEmpty() ? QString() : QFileInfo(command.constFirst()).fileName();
        if (!wrappers.contains(program))
            app.command = Text::folded(program);
        const QStringList keywords = service->keywords();
        for (const QString &keyword : keywords)
            app.keywords.append(Text::folded(keyword));
        m_apps.append(app);
    }
    // Empates de relevância saem em ordem alfabética
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    std::stable_sort(m_apps.begin(), m_apps.end(),
                     [&collator](const App &a, const App &b) { return collator.compare(a.name, b.name) < 0; });
}

int ApplicationsProvider::score(const QStringList &words, const App &app)
{
    // O nome vale mais; nos outros campos só conta o começo de uma palavra, para não trazer ruído
    int total = 0;
    for (const QString &word : words) {
        int best = Text::wordScore(word, app.foldedName);
        const auto secondary = [&](const QString &field, int percent) {
            const int points = Text::wordScore(word, field);
            if (points >= 75)
                best = qMax(best, points * percent / 100);
        };
        secondary(app.generic, 60);
        secondary(app.command, 55);
        for (const QString &keyword : app.keywords)
            secondary(keyword, 50);
        if (best == 0)
            return 0;
        total += best;
    }
    // Um aplicativo vem antes de um arquivo que combina tão bem quanto ele
    return qMax(total / int(words.size()), Text::score(words, app.foldedName)) + 20;
}

void ApplicationsProvider::search(const SearchQuery &query, quint64 ticket)
{
    load();
    QList<QPair<int, const App *>> matches;
    for (const App &app : std::as_const(m_apps)) {
        // "@apps" sozinho mostra os primeiros, em ordem alfabética
        if (const int points = query.words.isEmpty() ? 1 : score(query.words, app); points > 0)
            matches.append({points, &app});
    }
    std::stable_sort(matches.begin(), matches.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    if (matches.size() > limitFor(query.filter))
        matches.resize(limitFor(query.filter));

    QList<SearchResult> results;
    results.reserve(matches.size());
    for (const auto &[points, app] : std::as_const(matches))
        results.append({"app:"_L1 + app->id, {}, app->name, app->subtitle, app->icon, app->id, points});
    emit found(ticket, results, true);
}

void ApplicationsProvider::activate(const SearchResult &result)
{
    m_opener->openApplication(result.target);
}
