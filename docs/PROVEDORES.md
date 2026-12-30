# Provedores

Um provedor é uma fonte de resultados. O mecanismo não conhece nenhum em particular: outro aplicativo entra com uma
classe nova e uma linha de registro. O Scout 0.4.0 tem doze: calculadora, medidas, aplicativos, configurações, locais,
arquivos, conteúdo, recentes, janelas, processos, loja e a lista de filtros. O exemplo abaixo é um modelo, não um recurso pronto.

## O contrato

A classe base é [`SearchProvider`](../src/search/searchprovider.h).

| Método | Para quê |
|---|---|
| `id()` | nome fixo e único |
| `delay()` | espera após a última tecla, em ms; `0` responde dentro do próprio `search()` |
| `minimumLength()` | caracteres necessários para começar |
| `limit()` | máximo de resultados na lista, sem filtro (o total é 24) |
| `serves(filtro)` | a quais filtros responde; o vazio é a pesquisa comum. O padrão é só ela |
| `matchesTitle()` | `false` se a palavra não está no título, como em `@conteudo`: a cada tecla, a lista anterior não é mantida pelo título |
| `browses()` | tem o que mostrar com o filtro sozinho, sem texto (como `@locais`) |
| `search(query, ticket)` | pesquisa; responde com o sinal `found(ticket, resultados, terminou, parcial)` |
| `cancel()` | a pesquisa em andamento perdeu a validade |
| `activate(resultado)` | abre um resultado criado por ele |
| `activateAlternate(resultado)` | Ctrl+Enter, nos resultados com `alternate = true` |
| `activateTerminal(resultado)` | Ctrl+Shift+Enter, nos resultados com `terminal = true` |
| `prepare()` / `release()` | a barra vai abrir / fechou faz tempo: devolva a memória |

Além de título, subtítulo, ícone e pontos, um resultado pode ter:

| Campo | Para quê |
|---|---|
| `hint` | ações disponíveis, mostradas à direita só na linha selecionada |
| `caption` | o nome do grupo, à direita do título; use só na primeira linha dele |
| `copy` | o que Ctrl+C copia |
| `alternate` | tem uma segunda ação |
| `terminal` | é uma pasta, ou está numa, onde o terminal pode abrir |
| `completion` | Enter põe este texto no campo, em vez de abrir algo |
| `enabled = false` | só informa: Enter não faz nada e a barra continua aberta |
| `firm = false` | palpite: cede o topo quando os provedores demorados respondem algo melhor |

Regras:

1. Todos os métodos são chamados na linha da interface e voltam na hora. Um provedor com `delay() == 0`
   tem poucos milissegundos; o resto vai para outra linha, com `found()` emitido na da interface.
2. Devolva sempre o `ticket` recebido.
3. Cada `found()` traz o conjunto completo até ali, não só as novidades. O último leva `terminou = true`, mesmo
   vazio: sem ele a barra não sabe dizer "Nenhum resultado".
4. Se algo ficou de fora por um limite ou erro, passe `parcial = true`: a barra avisa, em vez de afirmar que não há
   nada. O parâmetro é opcional.
5. `key` é única entre todos os provedores: use um prefixo, como `app:` e `file:`.
6. Sem processos permanentes, sem gravar a pesquisa e sem internet. O teste `static` barra código de rede.

## Pontuação

De 1 a cerca de 120. Use `Text::score()` para que os provedores sejam comparáveis:

| Pontos | Significado |
|---|---|
| 120 | aplicativo com o nome exato |
| 100 | nome exato |
| 90 / 75 / 45 | começo do nome / começo de palavra / no meio |

Uma resposta direta, como o resultado de uma conta, usa 200. A tabela completa está em [ARQUITETURA.md](ARQUITETURA.md).

## Modelo

```cpp
class NotesProvider : public SearchProvider
{
    Q_OBJECT
public:
    using SearchProvider::SearchProvider;
    QString id() const override { return u"notes"_s; }
    int limit() const override { return 4; }

    void search(const SearchQuery &query, quint64 ticket) override
    {
        QList<SearchResult> results;
        for (const Note &note : m_notes) {
            if (const int points = Text::score(query.words, note.foldedName))
                results.append({"notes:"_L1 + note.id, {}, note.name, tr("Nota"), note.icon, note.id, points});
        }
        emit found(ticket, results, true);
    }

    void activate(const SearchResult &result) override { /* abrir a nota result.target */ }
};
```

**Um filtro novo** é uma linha em [`filters.cpp`](../src/search/filters.cpp) (nome, descrição, ícone, o que pedir, grupo e outras palavras que o encontram) e o
`serves()` do provedor. A lista de `@`, o preenchimento do campo e a ativação seletiva vêm de graça. Se ele depender de um
aplicativo, acrescente o aviso em `FiltersProvider` e faça `serves()` responder não quando o aplicativo faltar.

O registro fica em `Scout::defaultEngine()`, em [`scout.cpp`](../src/app/scout.cpp):

```cpp
engine->addProvider(std::make_unique<NotesProvider>());
```

Inclua o arquivo no alvo `scoutsearch` do `CMakeLists.txt` e um teste em `tests/`. O
[`tst_engine.cpp`](../tests/tst_engine.cpp) mostra como testar com um provedor controlado. A interface não muda.

Para abrir outro aplicativo com argumentos, acrescente um método ao `Opener`, como `openSettings()`: ele confere na
entrada `.desktop` se o aplicativo aceita o pedido e o abre pelo KIO, sem interpretador de comandos. O passo a passo está em
[INTEGRATION-STANDARD.md](INTEGRATION-STANDARD.md).

Um provedor que pesquisa arquivos deve receber o `FileAccess` que os outros já usam: a linha de trabalho, as regras de pastas e o
índice são um só. Para um **tipo de arquivo** novo, basta uma linha em [`filetypes.cpp`](../src/providers/filetypes.cpp).

Se o provedor precisar de bibliotecas pesadas, faça como o Baloo, a loja e o conteúdo: um plugin carregado na primeira pesquisa.
