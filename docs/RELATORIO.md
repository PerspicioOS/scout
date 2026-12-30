# Testes, medições e limitações — Scout 0.2.0

Máquina: Intel Core i5-8265U, Perspicio OS 0.1.2 (Debian 13), Qt 6.8, KWin 6.3, 29/12/2026.

**Em resumo:** tudo o que foi pedido funciona e passou nos testes, com uma exceção: **a meta de 30 MiB em repouso não
foi cumprida**. Foram 32,0 MiB depois do uso e 36,8 MiB depois de 100 ciclos (veja [Memória](#memória)).

## O que mudou

| Pedido | Entrega |
|---|---|
| Contas na barra | provedor próprio, com um interpretador local de expressões; nada é executado |
| Configurações do PConfig | 14 seções e cerca de 48 opções, com palavras relacionadas; Enter abre a seção |
| Ctrl+Enter, Ctrl+C, Ctrl+L | feitos, com dicas discretas na linha selecionada |
| Classificação | conta válida em primeiro, sem duplicados, seleção preservada |
| `scout --quit` | causa encontrada e corrigida (abaixo) |
| Patch para a PCalc | `patches/pcalc-0.1.1-abrir-expressao.patch`: acrescenta `pcalc --expression` |
| Patch para o PConfig | desnecessário: `pconfig <seção>` já existe |

O motor da PCalc está dentro do aplicativo, sem biblioteca que outro programa possa usar. Por isso a solução local. O
caminho para um motor comum está em [INTEGRACOES.md](INTEGRACOES.md).

### Por que o `--quit` falhava

Depois da primeira abertura da barra, `QCoreApplication::quit()` pede às janelas que se fechem. A barra recusa o
fechamento, porque só se esconde, e o Qt cancelava a saída. O comando devolvia sucesso sem conferir. O defeito foi
reproduzido com o programa publicado da 0.1.1: sem uso, ele encerra; depois de aberto uma vez, continua vivo.

Agora a saída não depende das janelas. O comando espera o processo terminar por 3 s, envia SIGTERM se preciso, espera mais
2 s e devolve erro se ele ainda existir. O Scout também percebe quando é desinstalado, e sai, ou atualizado, e
passa para a versão nova.

## Testes

- **`ctest`: 15 de 15**, na construção do pacote, sem avisos do compilador. No GitHub Actions, 14 passam e o de ciclo de
  vida é pulado, porque lá a construção roda como administrador. A primeira construção lá achou uma falha no teste de
  atualização: o disco reaproveitava o número do arquivo apagado. O teste foi corrigido; o Scout não mudou.
- **AddressSanitizer e UBSan: 12 de 12** (todos menos arquivos, ciclo de vida e verificação estática). O LeakSanitizer
  aponta vazamentos do Qt, do KDE e do fontconfig, que foram suprimidos. No teste de aplicativos, conferido com as
  pilhas completas, nenhum passa pelo código do Scout.
- **Integração: 93 de 93**, com o programa extraído do `.deb`, num KWin virtual, com D-Bus e pasta pessoal próprios:

| Parte | Verificações | O que cobre |
|---|---|---|
| uso | 35 | abrir, digitar, setas, Enter, Esc, cliques, foco, instância única |
| atalhos | 5 | tecla personalizada e conflito com outro programa |
| monitores | 4 | dois monitores, com escalas de 150 % e 100 % |
| shell | 8 | com a Perspicio Shell |
| regras | 10 | exclusões, arquivos criados, movidos e apagados |
| integrações | 18 | contas, cópia, PConfig 0.1.4 de verdade e PCalc com o patch |
| vida | 8 | encerrar, reativar, atualizar e remover |
| baloo | 5 | índice de um `baloo_file` de verdade |

- **Sem o PConfig instalado:** o teste de configurações passa inteiro, e nenhuma configuração é oferecida.
- **Patch da PCalc:** aplicado numa cópia limpa do repositório; os 5 testes da PCalc passam.

### Contas comparadas com a PCalc

45 mil expressões ao acaso, nos dois motores. Cerca de um quarto eram números soltos, que para o Scout não são contas. Nas
demais:

| Resultado | Expressões |
|---|---|
| Idêntico | 32.906 |
| Mesmo erro nos dois | 793 |
| Diferença só no 16º algarismo | 19 |
| Errado | 0 |

### Instalação com o dpkg

`dpkg` de verdade, numa raiz isolada, com o Scout aberto a partir dela:

| Passo | Resultado |
|---|---|
| 0.1.1 usada, atualizada para a 0.2.0, `scout --quit` | processo antigo encerrado em 3,1 s, código 0 |
| 0.2.0 reinstalada por cima, em uso | mesmo PID, já com o programa novo |
| `dpkg --purge` com a barra aberta, sem `--quit` | processo encerrado em 4,7 s, nome livre no D-Bus |

## Memória

As duas versões, no mesmo dia e com a máquina nas mesmas condições (PSS):

| | 0.1.1 | 0.2.0 |
|---|---|---|
| Em repouso, depois do uso | 38,0 e 38,1 MiB | **32,0 MiB** |
| Em repouso, depois de 100 ciclos | 40,5 MiB | **36,8 MiB** |
| Barra aberta, ciclos 20 / 40 / 60 / 80 / 100 | 46,2 / 46,6 / 46,6 / 48,7 / 48,0 | 41,7 / 42,3 / 41,9 / 44,4 / 44,5 |
| Antes do primeiro uso | 13,6 | 13,9 |
| CPU em repouso | 0,0 ms/s | 0,0 ms/s |

- **A meta de 30 MiB não foi cumprida.** A 0.1.1 tinha dado 29,3 MiB no relatório dela e hoje dá 40,5. O PSS divide as
  bibliotecas entre os programas que as usam, e agora havia poucos programas do Qt e do KDE abertos. Com mais programas abertos
  o número deve cair, mas isso **não foi medido** nesta versão.
- **Os recursos novos custam 0,3 MiB.** A economia vem de os ícones não carregarem mais os codecs de imagem do sistema
  (HEIF, AVIF, EXR, RAW...). Os 99 ícones comparados saíram idênticos, ponto a ponto.
- **O que resta** depois dos 100 ciclos: 7,5 MiB de dados do próprio programa e, no mais, bibliotecas do Qt, do KDE e
  de idiomas. Baixar disso exigiria encerrar a interface depois do uso, o que deixaria a abertura mais lenta.
- Entre os ciclos 20 e 100 a barra aberta subiu 2,8 MiB na 0.2.0 e 1,8 na 0.1.1. Os testes não mostram se
  ela se estabiliza depois disso.

## Tempos

`run.py --part medidas`, com o programa do pacote:

| Medida | Meta | 0.2.0 |
|---|---|---|
| Abertura aquecida, 10 vezes (mediana / máxima) | ≤ 100 ms | 3,6 / 6,5 ms |
| Tecla até o quadro com resultados (mediana / máxima) | ≤ 50 ms | 7,8 / 41,0 ms |
| Pesquisa de aplicativos (mediana / máxima) | — | 1,05 / 39,44 ms |
| Primeira abertura da sessão | — | 52,5 ms |
| CPU por ciclo de abrir, pesquisar e fechar | — | 154 a 164 ms (0.1.1: 152 a 166) |

Os tempos vão do pedido recebido pelo Scout até o quadro entregue ao KWin; não incluem o caminho da tecla nem o monitor.

## Limitações

- **Atualizar da 0.1.x pede um passo manual:** `scout --quit` e depois `scout`, ou um novo login. A versão antiga não
  sabe se atualizar sozinha.
- **Abrir a conta na PCalc** depende do patch. Sem ele, a ação não aparece.
- **Configurações:** Enter abre a seção, não a opção exata. A lista é uma cópia da do PConfig 0.1.4 e precisa
  acompanhar as próximas versões. Impressoras não aparecem porque o PConfig não as tem.
- **Contas:** 16 algarismos; sem funções além da raiz.
- O teste de ciclo de vida é pulado quando a construção roda como administrador.
- Continuam as da 0.1.1: só Wayland; arquivos só pelo nome; interface só em português; limites de 120 mil nomes e 10
  níveis; discos de rede nunca pesquisados.

## Não verificado

- A 0.2.0 instalada com o `apt` numa sessão real.
- Leitores de tela.
- Memória com o Baloo ativo e com muitos programas do KDE abertos.
- Versões da PCalc e do PConfig posteriores às usadas aqui.
