# Provedores

Um provedor é uma fonte de resultados. O mecanismo não conhece nenhum em particular: PCalc, PConfig, Vox, Pulse
ou PStore entram com uma classe nova e uma linha de registro. **No Scout 0.1.1 só existem os provedores de
aplicativos e de arquivos e pastas**; o exemplo abaixo é um modelo, não um recurso pronto.

## O contrato

A classe base é [`SearchProvider`](../src/search/searchprovider.h).

| Método | Para quê |
|---|---|
| `id()` | nome fixo e único |
| `delay()` | espera após a última tecla, em ms; `0` responde dentro do próprio `search()` |
| `minimumLength()` | caracteres necessários para começar |
| `limit()` | máximo de resultados na lista (o total é 24) |
| `search(query, ticket)` | pesquisa; responde com o sinal `found(ticket, resultados, terminou, parcial)` |
| `cancel()` | a pesquisa em andamento perdeu a validade |
| `activate(resultado)` | abre um resultado criado por ele |
| `prepare()` / `release()` | a barra vai abrir / fechou faz tempo: devolva a memória |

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

Uma resposta direta, como o resultado de uma conta, pode usar 120.

## Modelo

```cpp
class SettingsProvider : public SearchProvider
{
    Q_OBJECT
public:
    using SearchProvider::SearchProvider;
    QString id() const override { return u"settings"_s; }
    int limit() const override { return 4; }

    void search(const SearchQuery &query, quint64 ticket) override
    {
        QList<SearchResult> results;
        for (const Page &page : m_pages) {
            if (const int points = Text::score(query.words, page.foldedName))
                results.append({"settings:"_L1 + page.id, {}, page.name, tr("Configuração"), page.icon, page.id, points});
        }
        emit found(ticket, results, true);
    }

    void activate(const SearchResult &result) override { /* abrir a página result.target */ }
};
```

O registro fica em `Scout::defaultEngine()`, em [`scout.cpp`](../src/app/scout.cpp):

```cpp
engine->addProvider(std::make_unique<SettingsProvider>());
```

Inclua o arquivo no alvo `scoutsearch` do `CMakeLists.txt` e um teste em `tests/`. O
[`tst_engine.cpp`](../tests/tst_engine.cpp) mostra como testar com um provedor controlado. A interface não muda:
ícone, título e subtítulo já bastam.

Se o provedor precisar de bibliotecas pesadas, faça como o Baloo: um plugin carregado na primeira pesquisa.
