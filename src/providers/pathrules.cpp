// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/pathrules.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>
#include <climits>
#include <cstring>
#include <iterator>

#include <fcntl.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

constexpr qint64 MaxConfigSize = 64 * 1024;

QString expanded(QString path, const QString &home)
{
    path = path.trimmed();
    if (path == "~"_L1 || path.startsWith("~/"_L1))
        path.replace(0, 1, home);
    else if (path == "$HOME"_L1 || path.startsWith("$HOME/"_L1))
        path.replace(0, 5, home);
    return path.startsWith(u'/') ? QDir::cleanPath(path) : QString();
}

QByteArray contents(const QString &path)
{
    // Um arquivo comum e pequeno: um cano ou dispositivo no lugar dele prenderia a leitura
    const QFileInfo info(path);
    QFile file(path);
    if (!info.isFile() || info.size() > MaxConfigSize || !file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

QStringList configFiles(const QString &name)
{
    return QStandardPaths::locateAll(QStandardPaths::GenericConfigLocation, name);
}

// Valor de uma chave da seção [General] do baloofilerc, no formato de lista do KDE: "$HOME/a/,$HOME/b\, c/"
bool balooList(const QByteArray &config, const QByteArray &key, QStringList *values)
{
    bool general = false;
    const QByteArrayList lines = config.split('\n');
    for (const QByteArray &raw : lines) {
        const QByteArray line = raw.trimmed();
        if (line.startsWith('[')) {
            general = line == "[General]";
            continue;
        }
        const qsizetype equal = line.indexOf('=');
        if (!general || equal < 0)
            continue;
        QByteArray name = line.left(equal).trimmed();
        if (name.endsWith("[$e]"))
            name.chop(4);
        if (name != key)
            continue;
        QString item;
        const QString text = QString::fromUtf8(line.sliced(equal + 1));
        for (qsizetype i = 0; i <= text.size(); ++i) {
            if (i == text.size() || text.at(i) == u',') {
                if (!item.trimmed().isEmpty())
                    values->append(item);
                item.clear();
            } else if (text.at(i) == u'\\' && i + 1 < text.size()) {
                item += text.at(++i);
            } else {
                item += text.at(i);
            }
        }
        return true;
    }
    return false;
}

QByteArray childName(const QByteArray &folder, const QByteArray &path)
{
    const qsizetype slash = path.lastIndexOf('/');
    const bool child = path.size() > 1 && (folder == "/" ? slash == 0 : slash == folder.size() && path.startsWith(folder));
    return child ? path.sliced(slash + 1) : QByteArray();
}

} // namespace

QByteArray PathRules::currentSignature()
{
    QStringList files = configFiles(u"scout/scout.conf"_s) + configFiles(u"baloofilerc"_s);
    files += QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/user-dirs.dirs"_L1;
    QByteArray signature;
    for (const QString &file : std::as_const(files)) {
        struct stat info {};
        const QByteArray path = QFile::encodeName(file);
        if (::stat(path.constData(), &info) == 0)
            signature += path + ' ' + QByteArray::number(qint64(info.st_ino)) + ' ' + QByteArray::number(qint64(info.st_size))
                + ' ' + QByteArray::number(qint64(info.st_ctim.tv_sec)) + '.' + QByteArray::number(qint64(info.st_ctim.tv_nsec)) + '\n';
    }
    return signature;
}

std::shared_ptr<PathRules> PathRules::load()
{
    Setup setup;
    setup.signature = currentSignature();
    setup.mounts = MountTable::current();
    setup.home = QDir::homePath();
    for (const auto location : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation,
                                QStandardPaths::DownloadLocation, QStandardPaths::PicturesLocation,
                                QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation,
                                QStandardPaths::PublicShareLocation, QStandardPaths::TemplatesLocation})
        setup.personal.append(QStandardPaths::writableLocation(location));
    for (const auto location : {QStandardPaths::GenericCacheLocation, QStandardPaths::GenericDataLocation,
                                QStandardPaths::GenericConfigLocation, QStandardPaths::GenericStateLocation})
        setup.technical.append(QStandardPaths::writableLocation(location));
    const QStringList own = configFiles(u"scout/scout.conf"_s);
    for (const QString &file : own)
        setup.configs.append(contents(file));
    // No baloofilerc, como em todo o KDE, a chave do usuário substitui a do sistema
    const QStringList baloo = configFiles(u"baloofilerc"_s);
    bool excludedSet = false;
    for (const QString &file : baloo) {
        const QByteArray text = contents(file);
        if (!setup.balooFoldersSet)
            setup.balooFoldersSet = balooList(text, "folders", &setup.balooFolders);
        if (!excludedSet)
            excludedSet = balooList(text, "exclude folders", &setup.balooExcluded);
    }
    return std::make_shared<PathRules>(setup);
}

PathRules::PathRules(const Setup &setup)
    : m_signature(setup.signature)
    , m_mounts(setup.mounts)
    , m_homeText(QFile::encodeName(QDir::cleanPath(setup.home)))
    , m_home(m_homeText)
{
    resolve(m_homeText, &m_home);

    QStringList include;
    QStringList exclude;
    // Do sistema para o usuário: numa chave de valor único, vale a dele
    for (auto config = setup.configs.crbegin(); config != setup.configs.crend(); ++config)
        read(*config, &include, &exclude);

    // Em caso de empate no caminho, vale a posição maior
    for (const QString &path : setup.technical) {
        if (!path.isEmpty() && !pathContains(QFile::encodeName(path), m_home))
            add(path, false, 0);
    }
    for (const QString &path : setup.balooFolders)
        add(expanded(path, setup.home), true, 1);
    for (const QString &path : setup.balooExcluded)
        add(expanded(path, setup.home), false, 2);
    if (!setup.balooFoldersSet)
        m_baloo.push_back({m_home, true, 1});
    for (const Rule &rule : m_rules) {
        if (rule.rank > 0)
            m_baloo.push_back(rule);
    }
    for (const QString &path : std::as_const(include))
        add(expanded(path, setup.home), true, 3);
    for (const QString &path : std::as_const(exclude)) {
        // Sem barra é um nome, em qualquer lugar; com barra, um caminho
        const QString folder = expanded(path, setup.home);
        if (!folder.isEmpty())
            add(folder, false, 4);
        else if (!path.contains(u'/') && !path.isEmpty())
            m_names.push_back(QFile::encodeName(path));
        else
            qWarning("scout.conf: Exclude ignorado, não é um nome nem um caminho completo: %s", qPrintable(path));
    }

    const auto authorize = [this](const QString &path, QByteArrayList *group) {
        QByteArray real;
        if (path.isEmpty() || !resolve(QFile::encodeName(path), &real) || !decision(real))
            return;
        if (!m_authorized.contains(real))
            m_authorized.append(real);
        // Sem a variável no user-dirs.dirs, o Qt devolve a própria pasta pessoal
        if (group && real != m_home && !group->contains(real))
            group->append(real);
    };
    authorize(setup.home, nullptr);
    for (const QString &path : setup.personal)
        authorize(QDir::cleanPath(path), &m_personal);
    for (const QString &path : setup.balooFolders)
        authorize(expanded(path, setup.home), nullptr);
    for (const QString &path : std::as_const(include)) {
        const QString folder = expanded(path, setup.home);
        if (folder.isEmpty())
            qWarning("scout.conf: Include ignorado, não é um caminho completo: %s", qPrintable(path));
        authorize(folder, &m_included);
    }
    for (const QByteArray &path : std::as_const(m_authorized)) {
        const bool inside = std::any_of(m_authorized.cbegin(), m_authorized.cend(), [&](const QByteArray &other) {
            return other != path && reachable(other, path) && !opaqueBetween(other, path);
        });
        if (!inside)
            m_roots.append(path);
    }
}

void PathRules::read(const QByteArray &config, QStringList *include, QStringList *exclude)
{
    QString section;
    const QByteArrayList lines = config.split('\n');
    for (const QByteArray &raw : lines) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty() || line.startsWith(u'#') || line.startsWith(u';'))
            continue;
        if (line.startsWith(u'[')) {
            section = line;
            continue;
        }
        const QString key = line.section(u'=', 0, 0).trimmed();
        const QString value = line.section(u'=', 1).trimmed();
        const bool files = section == "[Files]"_L1;
        if (files && key == "Include"_L1 && !value.isEmpty())
            include->append(value);
        else if (files && key == "Exclude"_L1 && !value.isEmpty())
            exclude->append(value);
        else if (section == "[Content]"_L1 && key == "ReadTextFiles"_L1 && (value == "true"_L1 || value == "false"_L1))
            m_readsTextFiles = value == "true"_L1;
        else
            qWarning("scout.conf: linha ignorada: %s", qPrintable(line));
    }
}

void PathRules::add(const QString &path, bool allow, int rank)
{
    if (path.isEmpty())
        return;
    // Vale para o caminho escrito e, se ele passa por um atalho, também para o lugar verdadeiro
    const QByteArray text = normalized(QFile::encodeName(path));
    m_rules.push_back({text, allow, rank});
    QByteArray real;
    if (resolve(text, &real) && real != text)
        m_rules.push_back({real, allow, rank});
}

bool PathRules::decision(const QByteArray &path) const
{
    const Rule *best = nullptr;
    for (const Rule &rule : m_rules) {
        if (pathContains(rule.path, path)
            && (!best || rule.path.size() > best->path.size()
                || (rule.path.size() == best->path.size() && rule.rank > best->rank)))
            best = &rule;
    }
    return !best || best->allow;
}

bool PathRules::skips(const char *name) const
{
    if (name[0] == '.')
        return true;
    static constexpr const char *technical[] = {
        "node_modules", "bower_components", "__pycache__", "site-packages", "CMakeFiles", "CVS", "lost+found",
        "$RECYCLE.BIN", "System Volume Information",
    };
    if (std::any_of(std::begin(technical), std::end(technical), [name](const char *t) { return !std::strcmp(name, t); }))
        return true;
    return std::any_of(m_names.cbegin(), m_names.cend(),
                       [name](const QByteArray &pattern) { return ::fnmatch(pattern.constData(), name, 0) == 0; });
}

bool PathRules::reachable(const QByteArray &root, const QByteArray &path) const
{
    if (!pathContains(root, path))
        return false;
    QByteArray step = path;
    while (step.size() > root.size()) {
        const qsizetype slash = step.lastIndexOf('/');
        if (skips(step.constData() + slash + 1) || !decision(step))
            return false;
        step.truncate(qMax<qsizetype>(slash, 1));
        if (step == "/")
            break;
    }
    return true;
}

const QByteArray *PathRules::rootOf(const QByteArray &path) const
{
    const QByteArray *best = nullptr;
    for (const QByteArray &root : m_authorized) {
        if (pathContains(root, path) && (!best || root.size() > best->size()))
            best = &root;
    }
    return best;
}

bool PathRules::allows(const QByteArray &path) const
{
    const QByteArray *root = rootOf(path);
    return root && m_mounts.local(path) && reachable(*root, path);
}

PathRules::Children PathRules::childrenOf(const QByteArray &folder) const
{
    Children children;
    for (const Rule &rule : m_rules) {
        const QByteArray name = childName(folder, rule.path);
        if (!name.isEmpty() && !decision(rule.path))
            children.excluded.append(name);
    }
    for (const QByteArray &path : m_personal) {
        const QByteArray name = childName(folder, path);
        if (!name.isEmpty())
            children.personal.append(name);
    }
    return children;
}

QByteArrayList PathRules::outsideBaloo() const
{
    QByteArrayList outside;
    for (const QByteArray &path : m_roots) {
        if (!m_included.contains(path))
            continue;
        const Rule *best = nullptr;
        for (const Rule &rule : m_baloo) {
            if (pathContains(rule.path, path) && (!best || rule.path.size() > best->path.size()))
                best = &rule;
        }
        // O Baloo não entra em pastas ocultas, a não ser que comece por elas
        if (!best || !best->allow || path.indexOf("/.", best->path.size()) >= 0)
            outside.append(path);
    }
    return outside;
}

bool PathRules::opaque(int fd)
{
    // Cópia de um sistema inteiro (chroot, imagem em construção): milhares de arquivos que não são da pessoa
    if (::faccessat(fd, "usr/lib/os-release", F_OK, AT_SYMLINK_NOFOLLOW) == 0)
        return true;
    // Padrão CACHEDIR.TAG (bford.info/cachedir): a marca só vale com a assinatura
    const int tag = ::openat(fd, "CACHEDIR.TAG", O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (tag < 0)
        return false;
    static constexpr char signature[] = "Signature: 8a477f597d28d172789f06886806bc55";
    char start[sizeof signature - 1];
    const bool cache = ::read(tag, start, sizeof start) == ssize_t(sizeof start)
        && !std::memcmp(start, signature, sizeof start);
    ::close(tag);
    return cache;
}

bool PathRules::insideOpaque(const QByteArray &path) const
{
    const QByteArray *root = rootOf(path);
    return root && opaqueBetween(*root, path);
}

bool PathRules::opaqueBetween(const QByteArray &root, const QByteArray &path) const
{
    QByteArray folder = path;
    while (true) {
        folder.truncate(folder.lastIndexOf('/'));
        if (folder.size() <= root.size())
            return false;    // a própria raiz foi escolhida pela pessoa
        auto known = m_opaque.constFind(folder);
        if (known == m_opaque.constEnd()) {
            const int fd = ::open(folder.constData(), O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            known = m_opaque.insert(folder, fd >= 0 && opaque(fd));
            if (fd >= 0)
                ::close(fd);
        }
        if (*known)
            return true;
    }
}

QByteArray PathRules::normalized(const QByteArray &path) const
{
    return m_home != m_homeText && pathContains(m_homeText, path) ? m_home + path.sliced(m_homeText.size()) : path;
}

bool PathRules::resolve(const QByteArray &path, QByteArray *real, bool followLast) const
{
    if (!path.startsWith('/'))
        return false;
    QByteArrayList todo;    // de trás para a frente
    const auto push = [&todo](const QByteArray &text) {
        const QByteArrayList parts = text.split('/');
        for (auto it = parts.crbegin(); it != parts.crend(); ++it) {
            if (!it->isEmpty() && *it != ".")
                todo.append(*it);
        }
    };
    push(path);
    QByteArray done;
    int links = 0;
    while (!todo.isEmpty()) {
        const QByteArray part = todo.takeLast();
        if (part == "..") {
            done.truncate(qMax<qsizetype>(0, done.lastIndexOf('/')));
            continue;
        }
        const QByteArray next = done + '/' + part;
        if (!m_mounts.local(next))
            return false;
        char buffer[PATH_MAX];
        const ssize_t length = ::readlink(next.constData(), buffer, sizeof buffer);
        if (length < 0) {
            if (errno != EINVAL)
                return false;    // não existe, ou sem permissão no caminho
            done = next;
            continue;
        }
        if (!followLast && todo.isEmpty()) {
            done = next;
            break;
        }
        if (length == ssize_t(sizeof buffer) || ++links > 40)
            return false;        // atalhos em círculo
        const QByteArray target(buffer, length);
        if (target.startsWith('/'))
            done.clear();
        push(target);
    }
    *real = done.isEmpty() ? QByteArray("/") : done;
    return true;
}

PathRules::Target PathRules::check(const QString &path) const
{
    QByteArray place;
    QByteArray real;
    const QByteArray name = QFile::encodeName(path);
    if (!resolve(name, &place, false) || !allows(place) || insideOpaque(place))
        return {};
    if (!resolve(place, &real) || (real != place && (!allows(real) || insideOpaque(real))))
        return {};
    struct stat info {};
    if (::lstat(real.constData(), &info) != 0 || !(S_ISREG(info.st_mode) || S_ISDIR(info.st_mode)))
        return {};
    const bool folder = S_ISDIR(info.st_mode);
    if (::access(real.constData(), folder ? R_OK | X_OK : R_OK) != 0)
        return {};
    return {true, folder};
}

bool PathRules::place(const QString &path) const
{
    QByteArray spot;
    QByteArray real;
    if (!resolve(QFile::encodeName(path), &spot, false) || !resolve(spot, &real))
        return false;
    for (const QByteArray &where : {spot, real}) {
        if (!decision(where))
            return false;
        // Os nomes excluídos valem abaixo da pasta pessoal: ela mesma não pode sumir por causa de um deles
        const QByteArrayList parts = (pathContains(m_home, where) ? where.sliced(m_home.size()) : where).split('/');
        for (const QByteArray &part : parts) {
            if (std::any_of(m_names.cbegin(), m_names.cend(), [&part](const QByteArray &pattern) {
                    return !part.isEmpty() && ::fnmatch(pattern.constData(), part.constData(), 0) == 0;
                }))
                return false;
        }
    }
    struct stat info {};
    return ::lstat(real.constData(), &info) == 0 && S_ISDIR(info.st_mode) && ::access(real.constData(), R_OK | X_OK) == 0;
}

QString PathRules::display(const QString &path)
{
    const QString home = QDir::homePath();
    if (path == home)
        return QStringLiteral("~");
    return path.startsWith(home + u'/') ? u'~' + path.sliced(home.size()) : path;
}
