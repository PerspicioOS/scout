// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/placesprovider.h"

#include "providers/opener.h"
#include "search/filters.h"
#include "search/text.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
constexpr int MaxFavorites = 64;
constexpr int Advantage = 10;    // acima do mesmo nome achado como arquivo, abaixo de um aplicativo

struct Standard {
    QStandardPaths::StandardLocation location;
    const char *name;
    const char *icon;     // os mesmos do Fine
    const char *terms;    // outros nomes, já normalizados
};
constexpr Standard Folders[] = {
    {QStandardPaths::HomeLocation, QT_TRANSLATE_NOOP("PlacesProvider", "Pasta pessoal"), "user-home", "inicio home"},
    {QStandardPaths::DocumentsLocation, QT_TRANSLATE_NOOP("PlacesProvider", "Documentos"), "folder-documents", "documents"},
    {QStandardPaths::DownloadLocation, QT_TRANSLATE_NOOP("PlacesProvider", "Downloads"), "folder-download", "transferencias baixados"},
    {QStandardPaths::PicturesLocation, QT_TRANSLATE_NOOP("PlacesProvider", "Imagens"), "folder-pictures", "pictures fotos"},
    {QStandardPaths::MusicLocation, QT_TRANSLATE_NOOP("PlacesProvider", "Música"), "folder-music", "music musicas"},
    {QStandardPaths::MoviesLocation, QT_TRANSLATE_NOOP("PlacesProvider", "Vídeos"), "folder-videos", "videos filmes"},
    {QStandardPaths::DesktopLocation, QT_TRANSLATE_NOOP("PlacesProvider", "Área de trabalho"), "user-desktop", "desktop"},
};
}

PlacesProvider::PlacesProvider(Opener *opener, QObject *parent)
    : SearchProvider(parent)
    , m_opener(opener)
    , m_worker(std::make_shared<Worker>())
{
    m_pool.setMaxThreadCount(1);
    m_pool.setExpiryTimeout(1000);
}

PlacesProvider::~PlacesProvider() { m_pool.waitForDone(); }

bool PlacesProvider::serves(const QString &filter) const
{
    return filter.isEmpty() || filter == Filters::Places || (filter == Filters::Terminal && m_opener->hasTerminal());
}

void PlacesProvider::Worker::prepare()
{
    if (!rules || rules->signature() != PathRules::currentSignature() || !(rules->mounts() == MountTable::current()))
        rules = PathRules::load();
}

QStringList PlacesProvider::fineFavorites()
{
    const QString file = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/Perspicio/Fine.conf"_L1;
    const QFileInfo info(file);
    if (!info.isFile() || info.size() > 1024 * 1024)
        return {};
    // É assim que o Fine guarda (src/places.cpp dele). Nada é gravado: não há nenhuma escrita neste objeto.
    QStringList paths = QSettings(file, QSettings::IniFormat).value("favorites/paths"_L1).toStringList();
    paths.removeIf([](const QString &path) { return !path.startsWith(u'/') || path.contains(QChar(u'\0')); });
    if (paths.size() > MaxFavorites)
        paths.resize(MaxFavorites);
    return paths;
}

QList<PlacesProvider::Place> PlacesProvider::read(const PathRules &rules, bool favorites)
{
    QList<Place> places;
    const auto append = [&](const QString &raw, const QString &name, const QString &icon, const QString &kind, const QString &terms) {
        // O mesmo texto que o FilesProvider usa: a mesma pasta nunca aparece duas vezes
        const QString path = QFile::decodeName(rules.normalized(QFile::encodeName(QDir::cleanPath(raw))));
        if (path.size() < 2 || std::any_of(places.cbegin(), places.cend(), [&](const Place &place) { return place.path == path; })
            || !rules.place(path))
            return;
        const QString folder = path.sliced(path.lastIndexOf(u'/') + 1);
        Place place{name.isEmpty() ? folder : name, path, icon, kind, {}};
        place.terms = {Text::folded(place.name)};
        // O nome da pasta pessoal é o do usuário: também vale, mas só ele
        place.terms.append(Text::folded(folder));
        place.terms += terms.split(u' ', Qt::SkipEmptyParts);
        places.append(place);
    };
    for (const Standard &standard : Folders) {
        const QString path = QStandardPaths::writableLocation(standard.location);
        // Sem a pasta no user-dirs.dirs, o Qt devolve a própria pasta pessoal: ela já está na lista
        append(path, tr(standard.name), QString::fromLatin1(standard.icon), tr("Local"), QString::fromLatin1(standard.terms));
    }
    if (favorites) {
        const QStringList paths = fineFavorites();
        for (const QString &path : paths)
            append(path, {}, u"folder-favorites"_s, tr("Favorito do Fine"), {});
    }
    for (const QByteArray &path : rules.included())
        append(QFile::decodeName(path), {}, u"folder"_s, tr("Local acrescentado"), {});
    return places;
}

void PlacesProvider::prepare()
{
    m_ready = false;
    m_requested = true;
    const quint64 reading = ++m_reading;
    m_pool.start([this, worker = m_worker, reading, favorites = m_opener->hasFiles()] {
        worker->prepare();
        QMetaObject::invokeMethod(this, [this, reading, places = read(*worker->rules, favorites)] {
            if (reading != m_reading)
                return;
            m_places = places;
            m_ready = true;
            if (m_waiting)
                answer();
        }, Qt::QueuedConnection);
    });
}

void PlacesProvider::search(const SearchQuery &query, quint64 ticket)
{
    m_query = query;
    m_ticket = ticket;
    if (m_ready) {
        answer();
        return;
    }
    m_waiting = true;
    if (!m_requested)    // pesquisa sem a barra ter sido aberta: só nos testes
        prepare();
}

void PlacesProvider::answer()
{
    m_waiting = false;
    const bool filtered = !m_query.filter.isEmpty();
    const bool terminal = m_opener->hasTerminal();
    QList<SearchResult> results;
    for (const Place &place : std::as_const(m_places)) {
        int points = m_query.words.isEmpty() ? 100 - int(results.size()) - Advantage : 0;
        for (const QString &term : place.terms)
            points = qMax(points, Text::score(m_query.words, term));
        // Na pesquisa comum, só o começo de uma palavra: "ima" é Imagens, "age" não
        if (points == 0 || (!filtered && points < 75))
            continue;
        SearchResult result;
        result.key = "file:"_L1 + place.path;
        result.title = place.name;
        result.subtitle = place.kind + u" — "_s + PathRules::display(place.path);
        result.icon = place.icon;
        result.target = place.path;
        result.score = points + Advantage;
        result.copy = place.path;
        result.alternate = true;
        result.terminal = terminal;
        result.hint = Opener::placeHint(terminal);
        results.append(result);
    }
    emit found(m_ticket, results, true);
}

// Entre a leitura e a escolha a pasta pode ter sido apagada ou trocada
void PlacesProvider::open(const SearchResult &result, Action action)
{
    m_pool.start([this, worker = m_worker, path = result.target, title = result.title, action] {
        const bool valid = worker->rules && worker->rules->place(path);
        QMetaObject::invokeMethod(this, [this, valid, path, title, action] {
            if (!valid)
                emit failed(tr("Não foi possível abrir %1").arg(title), tr("A pasta foi movida, apagada ou não pode ser lida."));
            else if (action == Action::Open)
                m_opener->openPath(path);
            else if (action == Action::Reveal)
                m_opener->revealPath(path);
            else
                m_opener->openTerminal(path);
        }, Qt::QueuedConnection);
    });
}

void PlacesProvider::release()
{
    m_places = {};
    m_ready = false;
    m_requested = false;
}
