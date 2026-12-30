# Patches para outros aplicativos

O Scout 0.4.0 funciona sem eles. Cada um liga um recurso a mais, e o Scout percebe sozinho quando a versão nova é instalada.
**Nenhum foi enviado aos projetos:** a decisão é de quem mantém cada um. Não mudam o número da versão nem o changelog deles.

| Patch | Base | O que liga |
|---|---|---|
| `ptext-0.1.3-abrir-na-linha.patch` | PText 0.1.3, commit `e5f7988` | `--line=<n>` e a declaração: `@conteudo` abre o texto na linha |
| `ppdf-0.1.1-declara-pagina.patch` | PPDF 0.1.1, commit `c1ac2db` | só a declaração: o PPDF já aceita `--page` |
| `pstore-0.1.9-contrato-do-catalogo.patch` | PStore 0.1.9, commit `797c19f` | versão e visão públicas no catálogo, com teste e `docs/CATALOGO.md` |

Os da 0.3.0 não estão mais aqui: foram incorporados no Fine 0.2.2, no Pulse 0.1.3 e na PStore 0.1.9. O KWin, a Perspicio
Shell, o Vox, o PConfig e a PCalc não precisam de nada.

## Aplicar

Na pasta do aplicativo, por exemplo o PText:

```sh
git apply --check ../scout/patches/ptext-0.1.3-abrir-na-linha.patch
```

```sh
git apply ../scout/patches/ptext-0.1.3-abrir-na-linha.patch
```

Para desfazer, `git apply -R` com o mesmo arquivo.

## Testar

Os testes de cada projeto (`ctest`, na pasta de compilação) e depois:

| Patch | Como conferir |
|---|---|
| PText | `ptext --line=51 arquivo.txt` abre na linha 51; repita com o PText já aberto; `--line=abc` sai com código 2 |
| PPDF | `ppdf --page=3 arquivo.pdf` abre na página 3 |
| PStore | `sqlite3 -readonly ~/.cache/Perspicio/PStore/catalog.db "SELECT value FROM meta WHERE key='api'"` devolve `1` |

Com o Scout, num KWin virtual, sem tocar na sua sessão. Troque os caminhos entre `<>`:

```sh
tests/integration/run.py <build do Scout> --part loja --backend <build da PStore>/pstore-backend
```

```sh
tests/integration/run.py <build do Scout> --part conteudo --baloo /usr/lib/x86_64-linux-gnu/libexec/kf6/baloo_file --ptext <build do PText>/ptext
```

## Resultado

Em 30/12/2026, em cópias dos projetos: PText 11 de 11 testes, PStore 7 de 7 (com um caso novo para o contrato), e as duas partes
de integração acima sem falhas. O PPDF não foi recompilado, porque só o `.desktop` muda: o teste usou o PPDF 0.1.1 instalado
com a entrada do patch.

O catálogo da PStore é refeito uma vez depois do patch, porque a versão das tabelas muda.
