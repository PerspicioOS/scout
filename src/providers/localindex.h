// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/filebackend.h"
#include "providers/pathrules.h"

#include <QByteArray>
#include <QElapsedTimer>

#include <deque>
#include <memory>
#include <vector>

// Leitura limitada das pastas do usuário, para quando não há índice do Baloo.
//
// Só nomes, só em memória e só enquanto o Scout está em uso. A leitura é em largura (o que está mais perto
// da pasta pessoal aparece primeiro, e as pastas padrão, antes das outras), para onde parou quando a
// pesquisa é cancelada ou o tempo acaba, e continua dali. Mudanças são percebidas pela data de cada pasta
// (verify): só o que mudou é lido de novo. Usado por uma única linha de trabalho.
class LocalIndex
{
public:
    struct Limits {
        int entries = 120000;      // nomes guardados
        int depth = 10;            // níveis abaixo da raiz
        int milliseconds = 2500;   // cada etapa de leitura do disco
    };
    enum class Outcome {
        Cancelled,    // nenhum aviso final foi dado
        Paused,       // o tempo da etapa acabou; resume() continua
        Finished,     // leu tudo o que os limites permitem
    };
    // Resultados até agora, já ordenados; em Finished, o último aviso vem com finished = true
    using Report = std::function<void(const QList<FileMatch> &matches, bool finished)>;

    LocalIndex(std::shared_ptr<const PathRules> rules, const QByteArrayList &roots, Limits limits);
    ~LocalIndex();
    LocalIndex(const LocalIndex &) = delete;
    LocalIndex &operator=(const LocalIndex &) = delete;

    Outcome search(const QStringList &words, int limit, const std::atomic_bool &cancelled, const Report &report,
                   FileKind kind = FileKind::Any);
    // Mais uma etapa da mesma pesquisa
    Outcome resume(const std::atomic_bool &cancelled, const Report &report);
    // Lê sem procurar nada: para a pesquisa no conteúdo, que precisa da lista e não dos nomes
    Outcome read(const std::atomic_bool &cancelled);
    // Arquivos deste tipo entre os já lidos, dos mais próximos da pasta pessoal para os mais fundos
    QStringList files(FileKind kind, int limit, bool *more);
    // A próxima pesquisa confere a data das pastas já lidas
    void verify();

    int size() const { return int(m_entries.size()) - m_dead; }
    // Há pastas ou arquivos que não foram vistos: por limite, por erro ou porque a leitura não terminou
    bool partial() const;
    QList<FileMatch> best(int limit) const;
    int foldersRead() const { return m_reads; }    // para os testes

private:
    struct Entry {
        quint32 name;          // posição em m_names, terminado em zero
        quint32 folded;        // idem, normalizado; igual a name quando não muda
        qint32 parent;         // -1, -2... = as raízes
        qint32 next = -1;      // próximo item da mesma pasta
        qint32 record = -1;    // posição em m_folders, se já foi lida
        quint8 depth = 0;
        bool folder = false;
        bool dead = false;     // não existe mais
        bool personal = false;
    };
    struct Folder {
        qint32 entry;
        qint32 first = -1;     // primeiro item
        qint64 stamp = 0;      // data da última mudança, em ns; 0 = conferir de novo
        bool dead = false;
    };
    struct Listing {           // pasta aberta
        void *dir = nullptr;   // DIR*
        qint32 record = -1;
        PathRules::Children children;
    };

    Outcome step(const std::atomic_bool &cancelled, const Report &report);
    bool open(qint32 entry, qint32 record, Listing *listing);
    bool openNext();
    void close(Listing *listing);
    bool refresh(qint32 record, const std::atomic_bool &cancelled);
    bool wanted(const Listing &listing, const char *name, uchar *type) const;
    void add(const Listing &listing, const char *name, bool folder);
    void enqueue(qint32 entry);
    void kill(qint32 entry);
    void killChildren(qint32 record);
    void reset();
    bool allowedDevice(int fd);
    QByteArray pathOf(qint32 entry) const;
    void match(qint32 entry);

    std::shared_ptr<const PathRules> m_rules;
    QByteArrayList m_roots;
    Limits m_limits;
    QByteArray m_names;
    std::vector<Entry> m_entries;
    std::vector<Folder> m_folders;
    std::deque<qint32> m_pending[2];    // pastas ainda não lidas: as pessoais e as outras
    std::vector<quint64> m_devices;     // sistemas de arquivos já aceitos
    Listing m_open;                     // pasta que está sendo lida
    qint32 m_check = 0;                 // conferência em andamento: próxima pasta...
    qint32 m_checkEnd = 0;              // ...e até onde
    int m_dead = 0;
    int m_reads = 0;
    bool m_full = false;                // acabou o espaço para nomes
    bool m_overflow = false;            // ...e também a folga das conferências
    bool m_deep = false;                // há pastas abaixo do último nível
    bool m_failed = false;              // erro de leitura do disco

    // Pesquisa atual
    struct Hit { int score; qint32 entry; };
    QStringList m_words;
    QByteArray m_probe;
    int m_limit = 0;
    FileKind m_kind = FileKind::Any;
    FileTypes m_types;
    std::vector<Hit> m_hits;
};
