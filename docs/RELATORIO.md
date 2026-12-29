# Testes, medições e limitações — Scout 0.1.1

Máquina: Intel Core i5-8265U, Perspicio OS 0.1.2 (Debian 13), Qt 6.8, KWin 6.3, 29/12/2026.

## O que foi corrigido

| Problema na 0.1.0 | Correção |
|---|---|
| Arquivo criado depois da leitura podia não aparecer por até 30 s | datas das pastas conferidas ao abrir e durante o uso; só o que mudou é relido |
| "Nenhum resultado" mesmo com a leitura cortada pelos limites | cobertura parcial avisada; leitura continua em etapas |
| Limite de tempo somado: depois de 2,5 s, a leitura nunca mais avançava | o limite é por etapa, e a pesquisa seguinte continua |
| Itens apagados e atalhos quebrados ocupavam o lugar dos bons; a lista podia sair vazia | a conferência recebe candidatos de sobra |
| Atalho para disco de rede fora do ar podia prender a busca de arquivos | montagens conferidas pelo texto, antes do acesso |
| Atalho levava a busca para fora das pastas do usuário | o destino segue as mesmas regras |
| Resultados do Baloo sem as regras do Scout; índice em construção tratado como completo | regras únicas; estado do indexador consultado |
| Consultas ao indexador do Baloo com prazo de 25 s | prazo de 300 ms |
| Arquivo trocado ou apagado depois de aparecer era aberto sem conferência | nova conferência antes de abrir, fora da linha da interface |
| Discos NTFS (ntfs-3g) recusados como se fossem de rede | reconhecidos como locais |
| Um teste deixava arquivos em `/tmp` | removidos |

Durante a revisão, os testes novos também acharam um defeito no código novo (um `Include` dentro de uma pasta de
cache não era lido), corrigido antes da entrega.

## Testes

- **`ctest`: 10 de 10**, também na construção do pacote. O teste de arquivos passou de 11 para 32 casos, mais
  a medição opcional: etapas, criação, renomeação, movimentação, exclusão, permissões, limites, exclusões, caches,
  atalhos, montagens, configuração, Baloo com regras e cancelamento. Um deles faz 60 rodadas de mudanças ao acaso com
  cancelamentos no meio e compara com uma leitura do zero.
- **AddressSanitizer e UBSan** (arquivos, mecanismo e janela): nenhum erro, nenhum vazamento.
- **ThreadSanitizer** (arquivos e mecanismo): 15 avisos, todos na passagem de tarefas do `QThreadPool`. O Qt do
  sistema não é instrumentado, e um programa de controle só com Qt, sem código do Scout, gera os mesmos avisos.
  Nenhum aponta para dados compartilhados do Scout fora dessa passagem.
- **Integração: 67 de 67**, com o programa extraído do `.deb`, num KWin 6.3 virtual, com D-Bus e pasta pessoal
  próprios:

| Parte | Verificações | O que cobre |
|---|---|---|
| uso | 35 | abrir, digitar, setas, Enter, Esc, cliques, foco (também do arquivo aberto), instância única |
| atalhos | 5 | tecla personalizada e conflito com outro programa |
| monitores | 4 | dois monitores, com escalas de 150 % e 100 % |
| shell | 8 | com a Perspicio Shell |
| baloo | 5 | índice de um `baloo_file` de verdade, com exclusão do `scout.conf` |
| regras | 10 | exclusão, pasta acrescentada, arquivo criado, renomeado, movido e apagado, configuração nova |

## 100 ciclos

`run.py --part ciclos`: abrir, pesquisar e fechar, 100 vezes, com 20 mil arquivos na pasta pessoal e um arquivo novo
criado antes de cada abertura.

| | 0.1.0 | 0.1.1 (do pacote) |
|---|---|---|
| Antes do primeiro uso | 10,2 MiB | 10,2 MiB |
| Barra aberta, ciclos 20 / 40 / 60 / 80 / 100 | 36,2 / 36,4 / 36,7 / 36,7 / 36,6 | 36,3 / 36,4 / 36,5 / 37,1 / 37,0 |
| Em repouso, depois dos 100 | 29,1 MiB | 29,3 MiB |
| CPU em repouso | 0,0 ms/s | 0,0 ms/s |
| CPU por ciclo | 110 a 152 ms | 79 a 90 ms |
| Arquivo recém-criado não encontrado | **15 de 20** | **0 de 20** |

A memória em repouso cumpre a meta de 30 MiB, com pouca folga. Uma rodada anterior da 0.1.1, com o mesmo teste,
deu 29,6 MiB e de 142 a 174 ms de CPU por ciclo: a diferença de CPU entre as versões está dentro da variação do
computador e **não** deve ser lida como ganho.

## Medições

`run.py --part medidas`, com o programa do pacote:

| Medida | Meta | 0.1.0 | 0.1.1 |
|---|---|---|---|
| Memória antes do primeiro uso | ≤ 30 MiB PSS | 10,5 | 10,3 |
| Memória em repouso, depois do uso | ≤ 30 MiB PSS | 27,8 | 28,1 |
| Memória com a barra aberta | — | 34,0 | 34,2 |
| CPU em repouso | ~0 | 0,0 ms/s | 0,0 ms/s |
| Abertura aquecida, 10 vezes (mediana / máxima) | ≤ 100 ms | 3,7 / 7,2 ms | 1,8 / 3,0 ms |
| Primeira abertura da sessão | — | 64 ms | 79 ms |
| Tecla até o quadro com aplicativos (mediana / máxima) | ≤ 50 ms | 6,5 / 40,0 ms | 3,9 / 26,8 ms |

Outra rodada da 0.1.1 deu 3,7 / 7,9 ms na abertura e 6,5 / 40,0 ms na tecla: os tempos são equivalentes aos da 0.1.0.

Leitura de arquivos, com o disco em cache:

| Medida | Resultado |
|---|---|
| Primeira leitura de 101 mil nomes | 111 ms |
| Pesquisa seguinte | de 1 a 10 ms |
| Conferência de 1001 pastas sem mudança | 2,4 ms, nenhuma relida |
| Conferência com um arquivo novo | 2,4 ms, 1 pasta relida |
| Pasta pessoal real de desenvolvimento (316 mil nomes, a maioria em chroots) | 15 mil nomes lidos em 237 ms; conferência em 6 ms |

Os tempos vão do pedido recebido pelo Scout até o quadro entregue ao KWin; não incluem o caminho da tecla nem o monitor.
O PSS divide as bibliotecas entre os programas que as usam e varia com o que mais está aberto.

## Limitações

- **Só Wayland**, e Meta + Espaço depende do Scout em execução e de a combinação estar livre.
- **Arquivos só pelo nome.** Interface só em português.
- **Limites de 120 mil nomes e 10 níveis:** quem tem árvores muito fundas verá "Resultados parciais" sempre, até
  excluí-las no `scout.conf`.
- **Com a barra parada, nada é lido:** um arquivo criado enquanto se olha para a lista aparece na próxima tecla (depois
  de 2 s) ou abertura.
- **Atalhos para fora das pastas autorizadas não aparecem.** Na 0.1.0 apareciam. Para tê-los, acrescente o destino
  com `Include`.
- **Discos de rede nunca são pesquisados**, nem com `Include`.
- **Nomes que não são UTF-8 válido** podem não ser encontrados.
- Entre a conferência final e a abertura pelo KIO há um intervalo mínimo em que o arquivo ainda pode ser trocado.

## Não verificado

- A 0.1.1 instalada com o `apt` numa sessão real.
- Um servidor de rede de verdade fora do ar: as montagens foram testadas com tabelas simuladas.
- O Baloo durante a primeira indexação: testado com um índice simulado; o real já estava ocioso ao ser consultado.
- Memória com o Baloo ativo.
- A construção no GitHub Actions e leitores de tela.
