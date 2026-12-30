# Testes, medições e limitações — Scout 0.3.0

Máquina: Intel Core i5-8265U, Perspicio OS 0.1.2 (Debian 13), Qt 6.8, KWin 6.3, 29/12/2026. O relatório da 0.2.0 está no
histórico do repositório.

**Em resumo:** os filtros, locais, processos, loja e terminal funcionam com os aplicativos publicados hoje, e nada da 0.2.0
deixou de passar nos testes. Em repouso depois do uso comum são 23 MiB, e perto de 30 MiB depois de 100 ciclos com todos os
filtros. **Três detalhes dependem de versões novas do Fine, do Pulse e da PStore** (veja
[abaixo](#o-que-depende-de-outros-aplicativos)).

## O que mudou

| Pedido | Entrega |
|---|---|
| Filtros `@` | nove, numa tabela única; `@` sozinho mostra a lista; só os provedores do filtro são chamados |
| Fine | locais, favoritos, tipos de arquivo; Ctrl+Enter e Ctrl+Shift+Enter |
| Pulse | `@processos`, com PID, memória, CPU medida e ícone; Enter abre o Pulse |
| PStore | `@loja` no catálogo local; oferta discreta quando a pesquisa comum não acha nada |
| Vox | `@terminal` e Ctrl+Shift+Enter, com o argumento que o Vox já tem |
| Patches | Fine 0.2.1, Pulse 0.1.2 e PStore 0.1.8; Vox, PConfig e PCalc não precisam |

## Testes

- **`ctest`: 20 de 20**, na construção do pacote, sem avisos do compilador. São cinco conjuntos novos: filtros, locais,
  processos, loja e abertura de aplicativos. No GitHub Actions, 19 passam e o de ciclo de vida é pulado, porque lá a
  construção roda como administrador.
- **AddressSanitizer e UBSan: 17 de 17** (todos menos arquivos, ciclo de vida e verificação estática). Vazamentos do Qt, do
  KDE e do fontconfig são suprimidos.
- **Integração: 160 de 160**, com o programa extraído do `.deb`, num KWin virtual, com D-Bus e pasta pessoal próprios:

| Parte | Verificações | O que cobre |
|---|---|---|
| uso | 35 | abrir, digitar, setas, Enter, Esc, cliques, foco, instância única |
| filtros | 32 | os novos recursos, com Fine 0.2.1, Pulse 0.1.2, PStore 0.1.8 e Vox 0.1.3 de verdade |
| filtros, com os patches | 33 | o mesmo, com os três aplicativos compilados com os patches |
| integrações | 18 | contas, cópia, PConfig 0.1.4 e PCalc 0.1.2 |
| regras | 10 | exclusões, arquivos criados, movidos e apagados |
| shell | 8 | com a Perspicio Shell |
| vida | 8 | encerrar, reativar, atualizar e remover |
| baloo | 7 | índice de um `baloo_file` de verdade, também só com pastas ou só com arquivos |
| atalhos | 5 | tecla personalizada e conflito com outro programa |
| monitores | 4 | dois monitores, com escalas de 150 % e 100 % |

O que foi pedido em particular:

| Situação | Como foi testada |
|---|---|
| Aplicativos ausentes ou antigos | sem eles, com versões sem o recurso e com a entrada presente mas o programa apagado |
| Processos que terminam na pesquisa | entre as duas leituras, antes de abrir e com o PID já de outro processo |
| Catálogo indisponível | ausente, vazio, corrompido, com outras tabelas, travado por outro programa e trocado durante o uso |
| Nomes hostis | pasta com espaços, aspas, `$(…)`, crases, `;`, `&`, `%f` e `\`: chega ao Vox num argumento só, e nada é executado |
| Cancelamento | 50 pesquisas seguidas nos processos e na loja: só a última responde; locais e troca de filtro à parte |
| Privacidade | um teste barra no código a leitura dos argumentos de processos, rede, gravação e interpretadores de comandos |

### Patches

Cada um foi compilado e testado numa cópia do repositório, no commit indicado em [INTEGRACOES.md](INTEGRACOES.md).

| Projeto | Testes |
|---|---|
| Pulse | todos passam, com um caso novo |
| PStore | 7 de 7, com um conjunto novo |
| Fine | 4 de 5, com um caso novo |

No Fine, `fine.safety` falha em `archiveRoundTripAndTraversal`: a compactação não termina no prazo nesta máquina. **A falha é
a mesma sem o patch.** A causa não foi investigada.

Também no Fine, `thumbnailMemoryCycles` falhou uma vez, com a máquina compilando ao mesmo tempo (três miniaturas lidas a
mais). Não se repetiu: passou sozinho e em 4 execuções simultâneas com o patch e 4 sem ele. O patch não mexe em miniaturas,
mas a causa não foi confirmada.

## Memória

As duas versões, no mesmo dia, uma depois da outra e com a máquina parada (PSS). Onde há mais de um valor, são repetições.

| | 0.2.0 | 0.3.0 |
|---|---|---|
| Antes do primeiro uso | 10,9 e 10,8 MiB | 11,0, 10,9 e 11,1 MiB |
| Barra aberta | 28,5 e 28,6 | 28,9, 28,8 e 29,8 |
| Em repouso, depois do uso | 22,3 e 22,4 | **22,7, 22,6 e 23,6** |
| Em repouso, depois de 100 ciclos | 26,4 e 27,3 | **27,4 e 29,1** |
| Barra aberta, no ciclo 100 | 33,9 e 34,8 | 34,8 e 36,5 |
| CPU em repouso | 0,0 ms/s | 0,0 ms/s |

**100 ciclos alternando os filtros** (só a 0.3.0, com catálogo da loja de 9,9 MiB):

| | 0.3.0 |
|---|---|
| Barra aberta, ciclos 20 / 40 / 60 / 80 / 100 | 36,2 / 38,0 / 36,4 / 36,4 / 38,0 MiB |
| Em repouso, depois | 30,1 MiB |
| CPU em repouso | 0,0 ms/s |

- **Custo da versão nova:** de 0,2 a 1,3 MiB no uso comum e de 1,0 a 1,8 MiB depois de 100 ciclos.
- **A meta de cerca de 30 MiB foi cumprida** em repouso nestas condições. O PSS divide as bibliotecas com os outros
  programas abertos, então o número muda com a sessão: no relatório anterior a 0.2.0 tinha dado 36,8 MiB depois dos 100
  ciclos, e hoje dá 26,4. Só compare valores medidos juntos.
- O catálogo da loja é fechado em repouso. A biblioteca do SQLite continua carregada depois do primeiro `@loja`.
- Sem usar `@loja`, o SQLite nunca é carregado; sem `@processos`, `/proc` não é percorrido.

## Tempos

| Medida | 0.2.0 | 0.3.0 |
|---|---|---|
| Abertura aquecida, mediana | 3,6 e 4,0 ms | 4,0, 4,1 e 4,0 ms |
| Abertura aquecida, máxima | 6,3 e 6,7 ms | 7,9, 8,1 e 9,9 ms |
| Tecla até o quadro com resultados, mediana | 8,5 e 8,8 ms | 8,1, 9,0 e 9,1 ms |
| Tecla até o quadro com resultados, máxima | 50,3 e 50,7 ms | 50,8, 53,1 e 55,9 ms |
| Primeira abertura da sessão | 226 e 185 ms | 225, 218 e 182 ms |
| CPU por ciclo de abrir, pesquisar e fechar | 193 a 240 ms | 220 a 245 ms |

- Os tempos vão do pedido recebido pelo Scout até o quadro entregue ao KWin.
- A máxima da tecla passa um pouco da meta de 50 ms nas duas versões: é a primeira pesquisa, que carrega os ícones.
- A CPU por ciclo foi medida duas vezes: 202 contra 226 ms na primeira, 233 contra 236 na segunda.
- Uma leitura de `/proc` levou 17 ms nesta máquina, fora da linha da interface. A CPU de um processo aparece meio segundo
  depois, porque exige duas leituras.

## O que depende de outros aplicativos

| Recurso | Precisa de |
|---|---|
| Ctrl+Enter com o arquivo selecionado no Fine | Fine com `patches/fine-0.2.1-selecionar-arquivo.patch` |
| Enter num processo já selecionado no Pulse | Pulse com `patches/pulse-0.1.2-abrir-processo.patch` |
| Enter na página do aplicativo na PStore | PStore com `patches/pstore-0.1.8-abrir-aplicativo.patch` |

Até lá, o Scout abre a pasta, o Pulse e a PStore, e a dica na linha diz exatamente isso.

## Limitações

- **Loja:** depende das tabelas do catálogo da PStore, que não são uma interface prometida. Se mudarem, a barra avisa. O
  catálogo só existe depois de a PStore ter sido aberta uma vez, e é tão atual quanto ela o deixou.
- **Já instalados** aparecem em `@loja`, com essa indicação, conforme o último registro da PStore.
- **Processos:** a memória é a RSS, que conta as bibliotecas compartilhadas inteiras; é o mesmo número do Pulse no modo
  padrão. A CPU é a média de meio segundo.
- **Favoritos:** os do Fine. Os de outros gerenciadores não são lidos.
- **Filtros** só em português.
- Continuam as da 0.2.0: só Wayland; arquivos só pelo nome; Enter numa configuração abre a seção, não a opção; limites de
  120 mil nomes e 10 níveis; discos de rede nunca pesquisados.

## Não verificado

- A 0.3.0 instalada com o `apt` numa sessão real.
- Os aplicativos com patch numa sessão real, fora do KWin virtual.
- Leitores de tela.
- Memória com o Baloo ativo.
