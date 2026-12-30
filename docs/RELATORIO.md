# Testes, medições e limitações — Scout 0.4.0

Máquina: Intel Core i5-8265U, Perspicio OS (Debian 13), Qt 6.8, KWin 6.3, Baloo 6.13, 30/12/2026. O relatório da 0.3.0 está
no histórico do repositório.

**Em resumo:** os novos filtros, a pesquisa em documentos, as janelas e o conversor funcionam num KWin e com um Baloo de
verdade, e nada da 0.3.0 deixou de passar. A 0.4.0 gasta até 1 MiB a mais que a 0.3.0 no mesmo uso e abre no mesmo tempo. **A meta de
30 MiB em repouso não foi cumprida depois de 100 ciclos** nesta sessão: foram 31 a 36 MiB, e a 0.3.0 também passou dela. O que
falta validar é o uso numa sessão real.

## Situação de cada item

| Item | Situação |
|---|---|
| `@conteudo` com o índice do Baloo | Implementado e testado |
| `@conteudo` com leitura direta autorizada | Implementado e testado |
| `@janelas` | Implementado e testado |
| `@recentes` | Implementado e testado |
| `@documentos` `@pdf` `@imagens` `@videos` `@musicas` `@codigo` | Implementado e testado |
| Conversor de unidades | Implementado e testado |
| Lista de `@` agrupada e pesquisável | Implementado e testado |
| Memória com o nome da medida; PSS e USS conforme o Pulse | Implementado e testado |
| Fine `--select`, Pulse `--process`, PStore `--app` | Implementado e testado, com Fine 0.2.2, Pulse 0.1.3 e PStore 0.1.9 |
| Leitura da loja pelo formato atual | Implementado e testado |
| Leitura da loja pelo contrato público | Implementado e testado, com a PStore 0.1.10 |
| Abrir o texto na linha | Implementado e testado, com o PText 0.1.4 |
| Abrir o PDF na página | Implementado e testado, com o PPDF 0.1.2 |
| `@janelas` e `@conteudo` na sessão da pessoa | Implementado e pendente de validação: exige instalar o pacote |
| Endereço oficial do mantenedor | Indisponível: veja [abaixo](#metadados-do-pacote) |

## Testes

- **`ctest`: 24 de 24** na construção do pacote. No GitHub Actions, o de ciclo de vida é pulado, porque lá a
  construção roda como administrador. São quatro conjuntos novos: medidas, janelas, recentes e conteúdo. Os de arquivos,
  loja, processos, filtros e abertura cresceram.
- **AddressSanitizer e UBSan: 21 de 21** (todos menos arquivos, ciclo de vida e verificação estática). Vazamentos do Qt, do KDE e do
  fontconfig são suprimidos.
- **Integração: 234 de 234**, com o programa extraído do `.deb`, num KWin virtual, com D-Bus e pasta pessoal próprios:

| Parte | Verificações | O que cobre |
|---|---|---|
| uso | 35 | abrir, digitar, setas, Enter, Esc, cliques, foco, instância única |
| filtros | 33 | os recursos da 0.3.0, com Fine 0.2.2, Pulse 0.1.3 e PStore 0.1.9 dos pacotes oficiais, e o Vox 0.1.3 |
| filtros, aplicativos instalados | 32 | o mesmo, com os que estão neste computador |
| conteúdo | 23 | dez formatos no Baloo de verdade, sem índice, com autorização, PPDF e PText na posição |
| janelas | 20 | listar, restaurar, trocar de área de trabalho, foco, permissão, conexão fechada depois do uso |
| integrações | 18 | contas, cópia, PConfig 0.1.4 e PCalc 0.1.2 |
| novos | 17 | lista agrupada, tipos, medidas, recentes |
| regras | 10 | exclusões, arquivos criados, movidos e apagados |
| shell | 9 | com a Perspicio Shell, e `@janelas` sem a dock e a barra dela |
| vida | 8 | encerrar, reativar, atualizar e remover |
| baloo | 7 | índice só com nomes |
| loja | 7 | catálogo atual, com contrato, futuro e corrompido |
| versões | 6 | Fine trocado de versão e Pulse removido, com o Scout aberto |
| atalhos | 5 | tecla personalizada e conflito com outro programa |
| monitores | 4 | dois monitores, com escalas de 150 % e 100 % |

Depois saíram o PText 0.1.4, o PPDF 0.1.2 e a PStore 0.1.10. Com os pacotes oficiais deles e o do Scout 0.4.0, as partes
"filtros, aplicativos instalados", "conteúdo" e "loja" foram repetidas sem falhas. Entrou também o caso do PPDF com o
documento já aberto, que até a 0.1.1 ignorava a página pedida.

O que foi pedido em particular:

| Situação | Como foi testada |
|---|---|
| Formatos | TXT, MD, CSV, DOCX, XLSX, PPTX, ODT, ODS, ODP e PDF, cada um com uma palavra própria, encontrados pelo Baloo |
| Baloo ausente ou sem conteúdo | só um aviso, e nada é ligado nem gravado |
| Documentos grandes, inválidos ou removidos | arquivos corrompidos, acima do limite e apagados com a lista na tela |
| Pastas excluídas | no conteúdo, nos recentes e nos nomes |
| Histórico desligado | aviso, sem ler o registro; o arquivo não muda em nenhum caso |
| Janelas | minimizada, noutra área de trabalho, duas do mesmo aplicativo, fechada com a lista na tela, sem permissão do KWin; dock e barra superior de fora |
| Foco | 1,2 s depois de ativar, a janela continua com ele |
| Medidas | as oito grandezas, vírgula e ponto, unidades incompatíveis, números inválidos e frases comuns |
| Aplicativo trocado com o Scout aberto | Fine sem a declaração, com ela e de novo sem |
| Aplicativo ausente | a entrada presente, mas o programa apagado |
| Nomes hostis | espaços, aspas, `$(…)`, `;`, `&`, `%f` e `#`: chegam num argumento só, e nada é executado |
| Catálogo da loja | ausente, corrompido, ocupado, do formato atual, do contrato público e de uma versão futura |
| Cancelamento | conteúdo e janelas: uma resposta que chega depois de cancelada não é usada; processos e loja: de 50 pesquisas seguidas, só a última responde |

## Memória

As duas versões, no mesmo dia, uma depois da outra e com a máquina parada (PSS, em MiB).

| | 0.3.0 | 0.4.0 |
|---|---|---|
| Antes do primeiro uso | 11,7 a 12,4 | 11,9 a 12,7 |
| Barra aberta, uso comum | 33,1 | 33,3 |
| Em repouso, depois do uso comum | 26,9 | **27,1** |
| Em repouso, depois de 50 e de 500 aberturas | 23,4 e 23,4 | **23,7 e 23,7** |
| Em repouso, depois de 100 ciclos de pesquisa | 31,7 | **31,4** |
| Em repouso, 100 ciclos com os filtros da 0.3.0 | 33,0 | **34,0** |
| Em repouso, 100 ciclos com todos os provedores | | **35,5 e 34,9** |
| Barra aberta, ciclos 20 e 100, todos os provedores | | 40,8 e 43,5 |
| CPU em repouso | 0,0 ms/s | 0,0 ms/s |

- **A meta de cerca de 30 MiB** foi cumprida no uso comum e não depois de 100 ciclos, em nenhuma das duas. O PSS divide as
  bibliotecas com os programas abertos: a mesma 0.3.0 tinha dado 30,1 no teste dos filtros na véspera, e hoje dá 33,0.
- **500 aberturas não acumulam memória** nem descritores: 18 no fim, nas duas versões.
- Em repouso, os 34,9 MiB são principalmente memória própria (8,7), ícones do tema (4,8), a janela guardada para abrir rápido
  (2,2) e bibliotecas do Qt.
- Com todos os provedores, 1 a 2 MiB são das bibliotecas do conteúdo e das pesquisas novas. Quem não usa `@conteudo` não as carrega.

## Tempos

| Medida | 0.3.0 | 0.4.0 |
|---|---|---|
| Abertura aquecida, mediana de 500 | 3,7 ms | 3,3 ms |
| Abertura aquecida, 95 % | 7,4 ms | 6,0 ms |
| Primeira abertura da sessão | 69 a 93 ms | 90 a 94 ms |
| Pesquisa de aplicativos, mediana | 2,1 ms | 1,2 ms |
| Pesquisa de aplicativos, máxima | 38,6 ms | 39,5 ms |
| Tecla até o quadro com resultados, mediana | 7,4 ms | 6,7 ms |
| Tecla até o quadro com resultados, máxima | 40,0 ms | 40,8 ms |
| CPU por abertura e fechamento | 10,7 ms | 8,3 ms |
| CPU por ciclo, mesmos filtros | 164 a 182 ms | 171 a 184 ms |

- Os tempos vão do pedido recebido pelo Scout até o quadro entregue ao KWin. Diferenças pequenas são variação da medida.
- **As metas de tempo foram cumpridas:** abertura abaixo de 100 ms e aplicativos em até 50 ms.
- `@conteudo planejament`, com o índice, levou 0,8 s da primeira letra à lista. Isso inclui digitar as 21 letras, a espera de
  150 ms e a consulta do teste ao KWin: é um teto, não o tempo da pesquisa.

## Revisão dos provedores da 0.3.0

| Ponto | O que se viu | O que foi feito |
|---|---|---|
| Carregamentos desnecessários | cada integração relia a entrada `.desktop` a cada pergunta | uma leitura por aplicativo, refeita só quando o KDE avisa de uma mudança |
| Consultas repetidas ao catálogo | já era uma por pesquisa, preparada uma vez | mantido; o formato é conferido uma vez por abertura |
| Linhas de trabalho | os provedores de arquivos teriam uma cada | uma só para nomes, conteúdo e recentes; em repouso, 9 no processo, como na 0.3.0 |
| Recursos depois de fechar | catálogo, nomes e ícones já eram soltos | o mesmo para o registro de recentes e a conexão com o KWin |
| Leituras de `/proc` | duas por pesquisa | mantido; PSS e USS só para os processos da lista |
| Bloqueio da interface | nenhum provedor lê disco na linha dela | mantido também nos novos |

Não houve otimização sem medida: os números acima não apontam outra que valha a troca.

## Metadados do pacote

Conferidos: `control`, `changelog`, `copyright`, `.desktop`, AppStream, dependências, endereços e licença. Organização,
repositório e licença MIT estão corretos. A PStore lê o AppStream do pacote, com nome, ícone e novidades em português.

**Pendente: o endereço do mantenedor.** `contato@perspicio.invalid` é um marcador, não um endereço. Procurei no Scout, na
Perspicio UI, na Shell, no Core, no Branding, no Build, no repositório APT, no site, na chave de assinatura, no perfil da organização
no GitHub e em dez aplicativos: todos usam esse mesmo marcador ou nenhum. Nada foi inventado. Quando houver um endereço oficial, ele
entra em `debian/control`, `debian/copyright` e `debian/changelog`.

## Integrações pendentes

| Projeto | O que falta |
|---|---|
| Projeto | definir um endereço de contato |

## Limitações

- **Conteúdo:** depende de o Baloo indexar o conteúdo, o que não vem ligado em toda instalação. Código-fonte ele não indexa. Os
  documentos precisam ter texto: um PDF digitalizado não tem.
- **Trechos:** só nos 12 primeiros resultados. Num documento muito grande ou protegido, a linha aparece sem trecho.
- **Lugar certo:** PDF na página e texto na linha. Nos documentos do Office e do LibreOffice, só o arquivo.
- **Janelas:** só no KWin com Wayland, e só com o Scout instalado em `/usr/bin`.
- **Recentes:** só o que os programas registram. Se um deles não grava no registro do KDE, o arquivo não aparece.
- **Tipos:** pelo nome do arquivo, não pelo conteúdo dele.
- **Medidas:** sem moedas, meses, anos nem xícaras.
- **Loja:** até a PStore adotar o contrato, uma mudança nas tabelas dela desliga `@loja`, com aviso.
- **Filtros** só em português.
- Continuam as da 0.3.0: só Wayland; limites de 120 mil nomes e 10 níveis; discos de rede nunca pesquisados.

## Não verificado

- Uso numa sessão real, fora do KWin virtual, com a coleção de documentos de uma pessoa.
- Leitores de tela.
- Memória com o Baloo ativo.
