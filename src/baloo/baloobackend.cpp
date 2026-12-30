// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "providers/filebackend.h"

#include <Baloo/IndexerConfig>
#include <Baloo/Query>
#include <Baloo/ResultIterator>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QFileInfo>
#include <QObject>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

// Consulta o índice de arquivos do KDE. Só lê: nada é indexado, iniciado ou configurado pelo Scout.
class BalooBackend : public QObject, public FileBackend
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID ScoutFileBackend_iid)
    Q_INTERFACES(FileBackend)

public:
    bool available() override
    {
        if (!Baloo::IndexerConfig().fileIndexingEnabled())
            return false;
        const QFileInfo database(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                 + "/baloo/index"_L1);
        if (!database.isFile() || database.size() == 0)
            return false;
        // Sem o indexador em execução, o índice que sobrou no disco pode estar velho
        const QVariant owned = call(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s, u"org.freedesktop.DBus"_s,
                                    u"NameHasOwner"_s, {u"org.kde.baloo"_s});
        return owned.toBool();
    }

    bool settled() override
    {
        const QVariant answer = call(u"org.kde.baloo"_s, u"/scheduler"_s, u"org.freedesktop.DBus.Properties"_s, u"Get"_s,
                                     {u"org.kde.baloo.scheduler"_s, u"state"_s});
        const QVariant state = answer.value<QDBusVariant>().variant();
        // Baloo::IndexerState: 1 suspenso, 2 primeira vez, 3 arquivos novos, 7 procurando não indexados
        return !(state.isValid() && QList<int>{1, 2, 3, 7}.contains(state.toInt()));
    }

    QStringList candidates(const QStringList &words, int limit, FileKind kind, const std::atomic_bool &cancelled) override
    {
        const QStringList terms = termsOf(words, "filename:"_L1);
        if (terms.isEmpty())
            return {};
        Baloo::Query query;
        query.setSearchString(typeOf(kind) + terms.join(u' '));
        query.setLimit(uint(limit));
        if (kind == FileKind::Folders)
            query.addType(u"Folder"_s);
        return run(query, cancelled);
    }

    // "only basic indexing" é a opção "Também indexar o conteúdo dos arquivos" desligada
    bool readsContent() override { return !Baloo::IndexerConfig().onlyBasicIndexing(); }

    QStringList containing(const QStringList &words, int limit, const std::atomic_bool &cancelled) override
    {
        const QStringList terms = termsOf(words, "content:"_L1);
        if (terms.isEmpty())
            return {};
        Baloo::Query query;
        query.setSearchString(terms.join(u' '));
        query.setLimit(uint(limit));
        return run(query, cancelled);
    }

private:
    // Só letras e números chegam à linguagem de busca do Baloo; o resto separa palavras, como no próprio índice. A
    // conferência exata do nome é feita depois, pelo FilesProvider.
    static QStringList termsOf(const QStringList &words, QLatin1StringView property)
    {
        QStringList terms;
        for (const QString &word : words) {
            QString part;
            for (const QChar c : word + u' ') {
                if (c.isLetterOrNumber()) {
                    part += c;
                } else if (!part.isEmpty()) {
                    terms.append(property + part);
                    part.clear();
                }
            }
        }
        return terms;
    }

    // Reduz as respostas ao que interessa. O tipo exato é conferido depois, pela mesma regra da leitura própria.
    static QString typeOf(FileKind kind)
    {
        switch (kind) {
        case FileKind::Pdf: return u"type:Document "_s;
        case FileKind::Images: return u"type:Image "_s;
        case FileKind::Videos: return u"type:Video "_s;
        case FileKind::Music: return u"type:Audio "_s;
        case FileKind::Documents: return u"(type:Document OR type:Text OR type:Spreadsheet OR type:Presentation) AND "_s;
        default: return {};
        }
    }

    static QStringList run(Baloo::Query &query, const std::atomic_bool &cancelled)
    {
        QStringList paths;
        for (Baloo::ResultIterator it = query.exec(); !cancelled && it.next();)
            paths.append(it.filePath());
        return paths;
    }

    // Direto pela conexão, que pode ser usada fora da linha da interface, e com prazo curto: um indexador
    // ocupado não pode segurar a pesquisa pelos 25 s de praxe
    static QVariant call(const QString &service, const QString &path, const QString &interface, const QString &method,
                         const QVariantList &arguments)
    {
        QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, method);
        message.setArguments(arguments);
        message.setAutoStartService(false);
        return QDBusConnection::sessionBus().call(message, QDBus::Block, 300).arguments().value(0);
    }
};

#include "baloobackend.moc"
