// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Leitura do catálogo da PStore: ~/.cache/Perspicio/PStore/catalog.db, um SQLite com pesquisa de texto (FTS5) que
// a PStore gera do AppStream.
//
// Com o contrato público (chave "api" em meta), só a visão api1_apps e a tabela search são consultadas: a PStore pode mudar
// o resto. Sem ele, valem as tabelas internas da PStore 0.1.x, conferidas antes. Veja docs/INTEGRATION-STANDARD.md.
#include "providers/storebackend.h"

#include <QFile>
#include <QObject>
#include <QUrl>

#include <sqlite3.h>
#include <sys/stat.h>

using namespace Qt::StringLiterals;

namespace {

constexpr const char *Contract =
    "SELECT v.key, v.name, v.summary, v.icon, v.formats, v.installed"
    " FROM search JOIN api1_apps v ON v.id=search.rowid WHERE search MATCH ?1"
    " ORDER BY CASE WHEN v.name = ?2 COLLATE NOCASE OR v.package=?3 THEN 0"
    " WHEN substr(v.name,1,?4) = ?2 COLLATE NOCASE THEN 1 ELSE 2 END,"
    " bm25(search, 10.0, 6.0, 3.0, 1.0), v.name COLLATE NOCASE LIMIT ?5";

// Tabelas internas da PStore até a 0.1.9. Aplicativos com pelo menos uma oferta. O nome igual e o que começa igual vêm antes da relevância do texto.
constexpr const char *Legacy =
    "SELECT a.key, a.name, a.summary, a.icon,"
    " (SELECT group_concat(DISTINCT format) FROM (SELECT format FROM offers WHERE app=a.id ORDER BY format)),"
    " EXISTS(SELECT 1 FROM offers o JOIN installed i ON i.format=o.format AND i.ref=o.ref AND i.scope=o.scope WHERE o.app=a.id)"
    " FROM search JOIN apps a ON a.id=search.rowid WHERE search MATCH ?1"
    " ORDER BY CASE WHEN a.name = ?2 COLLATE NOCASE THEN 0"
    " WHEN EXISTS(SELECT 1 FROM offers WHERE app=a.id AND format='deb' AND ref=?3) THEN 0"
    " WHEN substr(a.name,1,?4) = ?2 COLLATE NOCASE THEN 1 ELSE 2 END,"
    " bm25(search, 10.0, 6.0, 3.0, 1.0), a.name COLLATE NOCASE LIMIT ?5";

// O que a consulta antiga usa, tabela por tabela
constexpr const char *LegacyColumns[][2] = {
    {"apps", "id,key,name,summary,icon"}, {"offers", "app,format,ref,scope"}, {"installed", "format,ref,scope"},
};

QString column(sqlite3_stmt *statement, int index)
{
    const auto *text = reinterpret_cast<const char *>(sqlite3_column_text(statement, index));
    return QString::fromUtf8(text, text ? sqlite3_column_bytes(statement, index) : 0);
}

// Cada palavra vira um prefixo entre aspas: nada do que se digita é lido como operador da pesquisa
QByteArray expression(const QString &text)
{
    QString words;
    QString word;
    for (const QChar c : text + u' ') {
        if (c.isLetterOrNumber() || c.isMark()) {
            word += c;
        } else if (!word.isEmpty()) {
            words += u'"' + word + "\"* "_L1;
            word.clear();
        }
    }
    return words.toUtf8();
}

} // namespace

class StoreCatalog : public QObject, public StoreBackend
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID ScoutStoreBackend_iid)
    Q_INTERFACES(StoreBackend)

public:
    ~StoreCatalog() override { close(); }

    State find(const QString &file, const QString &text, int limit, const std::atomic_bool &cancelled,
               QList<StoreMatch> *matches) override
    {
        matches->clear();
        const State state = open(file);
        if (state != State::Ready)
            return state;
        const QByteArray match = expression(text);
        if (match.isEmpty())
            return State::Ready;
        const QByteArray typed = text.toUtf8();
        const QByteArray package = text.toLower().toUtf8();
        sqlite3_progress_handler(m_db, 2000, [](void *flag) { return int(static_cast<const std::atomic_bool *>(flag)->load()); },
                                 const_cast<std::atomic_bool *>(&cancelled));
        sqlite3_reset(m_statement);
        sqlite3_bind_text(m_statement, 1, match.constData(), int(match.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(m_statement, 2, typed.constData(), int(typed.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(m_statement, 3, package.constData(), int(package.size()), SQLITE_TRANSIENT);
        sqlite3_bind_int(m_statement, 4, int(text.size()));
        sqlite3_bind_int(m_statement, 5, limit);
        int code;
        while ((code = sqlite3_step(m_statement)) == SQLITE_ROW) {
            StoreMatch found;
            found.key = column(m_statement, 0);
            found.name = column(m_statement, 1);
            found.summary = column(m_statement, 2);
            found.icon = column(m_statement, 3);
            if (found.icon.startsWith("theme:"_L1))
                found.icon.remove(0, 6);
            found.formats = column(m_statement, 4).split(u',', Qt::SkipEmptyParts);
            found.installed = sqlite3_column_int(m_statement, 5) != 0;
            if (!found.key.isEmpty() && !found.formats.isEmpty())
                matches->append(found);
        }
        sqlite3_reset(m_statement);    // solta a trava de leitura: a PStore pode gravar
        sqlite3_progress_handler(m_db, 0, nullptr, nullptr);
        if (code == SQLITE_DONE)
            return State::Ready;
        matches->clear();
        if (code == SQLITE_INTERRUPT)
            return State::Cancelled;
        close();
        return stateOf(code);
    }

    qint64 updated() const override { return m_modified; }

    void close() override
    {
        sqlite3_finalize(m_statement);
        sqlite3_close(m_db);
        m_statement = nullptr;
        m_db = nullptr;
    }

private:
    // Tabela ou coluna que falta é SQLITE_ERROR: o arquivo está bom, o formato é que é outro
    static State stateOf(int code)
    {
        switch (code & 0xff) {
        case SQLITE_BUSY:
        case SQLITE_LOCKED: return State::Busy;
        case SQLITE_ERROR:
        case SQLITE_SCHEMA: return State::Incompatible;
        default: return State::Damaged;
        }
    }

    // O primeiro valor de uma consulta pequena, sem dados de fora
    int single(const char *query, QByteArray *value) const
    {
        sqlite3_stmt *statement = nullptr;
        int code = sqlite3_prepare_v2(m_db, query, -1, &statement, nullptr);
        if (code == SQLITE_OK) {
            code = sqlite3_step(statement);
            if (code == SQLITE_ROW)
                *value = column(statement, 0).toUtf8();
        }
        sqlite3_finalize(statement);
        return code == SQLITE_ROW || code == SQLITE_DONE ? SQLITE_OK : code;
    }

    // Confere o formato antes de consultar qualquer coisa
    State choose(const char **query) const
    {
        QByteArray api;
        const int code = single("SELECT value FROM meta WHERE key='api'", &api);
        if (code != SQLITE_OK)
            return stateOf(code);
        if (api == "1") {
            *query = Contract;
            return State::Ready;
        }
        if (!api.isEmpty())
            return State::Incompatible;
        for (const auto &[table, columns] : LegacyColumns) {
            QByteArray found;
            const QByteArray list = QByteArray("SELECT group_concat(name) FROM pragma_table_info('") + table + "')";
            if (const int failure = single(list.constData(), &found); failure != SQLITE_OK)
                return stateOf(failure);
            const QByteArrayList present = found.split(',');
            const QByteArrayList needed = QByteArray(columns).split(',');
            for (const QByteArray &name : needed) {
                if (!present.contains(name))
                    return State::Incompatible;
            }
        }
        *query = Legacy;
        return State::Ready;
    }

    State open(const QString &file)
    {
        struct stat info {};
        const QByteArray path = QFile::encodeName(file);
        if (::stat(path.constData(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_size == 0) {
            close();
            return State::Missing;
        }
        // A PStore troca o arquivo inteiro quando refaz o catálogo: o aberto seria o antigo
        m_modified = info.st_mtim.tv_sec;
        if (m_db && m_path == path && m_device == info.st_dev && m_inode == info.st_ino)
            return State::Ready;
        close();
        // Só leitura, e "mode=ro" nunca cria um arquivo
        const QByteArray address = "file:" + QUrl::toPercentEncoding(QFile::decodeName(path), "/") + "?mode=ro";
        int code = sqlite3_open_v2(address.constData(), &m_db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI | SQLITE_OPEN_NOMUTEX, nullptr);
        if (code != SQLITE_OK) {
            close();
            return stateOf(code);
        }
        sqlite3_busy_timeout(m_db, 150);
        sqlite3_db_config(m_db, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
        sqlite3_db_config(m_db, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
        sqlite3_exec(m_db, "PRAGMA query_only=1; PRAGMA cache_size=-512; PRAGMA mmap_size=0", nullptr, nullptr, nullptr);
        const char *query = nullptr;
        const State state = choose(&query);
        if (state != State::Ready) {
            close();
            return state;
        }
        code = sqlite3_prepare_v2(m_db, query, -1, &m_statement, nullptr);
        if (code != SQLITE_OK) {
            close();
            return stateOf(code);
        }
        m_path = path;
        m_device = info.st_dev;
        m_inode = info.st_ino;
        return State::Ready;
    }

    sqlite3 *m_db = nullptr;
    sqlite3_stmt *m_statement = nullptr;
    QByteArray m_path;
    dev_t m_device = 0;
    ino_t m_inode = 0;
    qint64 m_modified = 0;
};

#include "storecatalog.moc"
