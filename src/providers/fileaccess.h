// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "providers/filebackend.h"
#include "providers/localindex.h"
#include "providers/pathrules.h"
#include "search/searchprovider.h"

#include <QElapsedTimer>
#include <QThreadPool>

#include <memory>

class Opener;

// As regras de pastas, o índice e a leitura própria, uma vez só para todos os provedores de arquivos: nomes, conteúdo e
// recentes. Tudo é usado numa única linha de trabalho, que termina sozinha depois de parada.
class FileAccess
{
public:
    FileAccess();
    ~FileAccess();

    // Só a linha de trabalho usa
    struct Worker {
        std::atomic_bool opened = true;    // a barra abriu: conferir configuração, montagens, índice e pastas
        bool fixed = false;                // regras dadas por setSource()
        std::shared_ptr<PathRules> rules;
        LocalIndex::Limits limits;
        FileBackend *backend = nullptr;
        bool backendLoaded = false;
        bool backendUsable = false;
        std::unique_ptr<LocalIndex> local;
        QByteArrayList localRoots;
        QElapsedTimer verified;
        FileTypes types;

        void prepare();
        LocalIndex *index(const QByteArrayList &roots);

    private:
        void loadBackend();
    };

    QThreadPool pool;
    const std::shared_ptr<Worker> worker = std::make_shared<Worker>();

    void prepare() { worker->opened = true; }
    void release();
    // Para os testes: outras regras e outro índice (nullptr = nenhum), sem ler a configuração nem o plugin
    void setSource(std::shared_ptr<PathRules> rules, FileBackend *backend, LocalIndex::Limits limits);

    // Um arquivo em forma de resultado; o subtítulo fica com quem chama
    static SearchResult describe(const QString &path, bool folder, bool terminal, QString *type = nullptr);

    enum class Action { Open, Reveal, Terminal };    // abrir, mostrar na pasta dele, terminal
    // Entre aparecer na lista e ser escolhido, o arquivo pode ter sido apagado ou trocado por um atalho para outro
    // lugar. A conferência é feita fora da linha da interface, como todo acesso ao disco. page e line: veja openPathAt.
    void open(SearchProvider *provider, Opener *opener, const QString &path, const QString &title, Action action, int page = 0,
              int line = 0);
};
