# Integração com os aplicativos do Perspicio OS

O que cada aplicativo oferece em 30/12/2026 e o que o Scout 0.4.0 usa. Nenhum deles é obrigatório.

| Projeto | O que oferece | O que o Scout usa |
|---|---|---|
| Fine 0.2.2 | `fine <pasta>`; `--select=<arquivo>`; favoritos em `~/.config/Perspicio/Fine.conf` | os três |
| Pulse 0.1.3 | `--process=<PID>`; sem D-Bus nem biblioteca | `--process` |
| PStore 0.1.9 | `--app=<identificador>`; catálogo SQLite em `~/.cache/Perspicio/PStore/catalog.db`; janela única | `--app` e o catálogo, só para leitura |
| Vox 0.1.3 | `--working-directory=<pasta>`, declarado em `X-TerminalArgDir` | os dois |
| PConfig 0.1.4 | `pconfig <seção>`; janela única | `pconfig <seção>` |
| PCalc 0.1.2 | `--expression=<conta>` | `--expression` |
| PPDF 0.1.1 | `--page <número>`; janela única | a página, se a entrada declarar (patch) |
| PText 0.1.3 | arquivos; janela única | a linha, com o patch |
| KWin 6.3 | protocolo `org_kde_plasma_window_management` | a lista de janelas e a ativação |
| KDE | `recently-used.xbel`, `kdeglobals` | arquivos recentes, só para leitura |
| Perspicio UI 0.1.5, Perspicio Shell 0.2.0 | componentes QML; a Shell não chama o Scout | os componentes |

## A partir de que versão

| Recurso | Precisa de | Com uma versão anterior |
|---|---|---|
| Ctrl+Enter mostra o arquivo selecionado | Fine 0.2.2 | o Fine abre a pasta |
| Enter mostra o processo selecionado | Pulse 0.1.3 | o Pulse abre na Visão geral |
| Enter abre a página do aplicativo | PStore 0.1.9 | a PStore abre na tela inicial |
| Ctrl+Enter abre a conta | PCalc 0.1.2 | a ação não aparece |
| `@conteudo` abre o PDF na página | PPDF com o [patch](../patches/README.md) | abre no início; a linha mostra a página |
| `@conteudo` abre o texto na linha | PText com o [patch](../patches/README.md) | abre no início; a linha mostra o número |
| `@loja` por um contrato estável | PStore com o [patch](../patches/README.md) | usa as tabelas atuais, conferidas antes |

Quando uma versão nova é instalada, o Scout percebe sozinho: nada precisa ser configurado nem atualizado nele.

Um recurso só é usado quando a entrada `.desktop` do aplicativo o declara: nenhum número de versão é comparado. Como declarar e
integrar outro aplicativo está em [INTEGRATION-STANDARD.md](INTEGRATION-STANDARD.md).

Todas as declarações são lidas por uma classe só, [`Integrations`](../src/providers/integrations.h). Ela guarda o que leu e relê
quando o KDE avisa que um aplicativo foi instalado, removido ou atualizado.

## Matriz de compatibilidade

Situação em 30/12/2026. "Testado" é com o programa de verdade, num KWin virtual.

| Aplicativo | Versão | Com o Scout 0.4.0 | Situação |
|---|---|---|---|
| Fine | 0.2.2 | pastas, favoritos e arquivo selecionado | Implementado e testado |
| Fine | anteriores | pastas e favoritos | Implementado e testado, com a entrada sem a declaração |
| Pulse | 0.1.3 | processo selecionado | Implementado e testado |
| Pulse | anteriores | abre na Visão geral | Implementado e testado (na 0.3.0 com o Pulse 0.1.2; agora, sem a declaração) |
| PStore | 0.1.9 | `@loja` pelo formato atual, página do aplicativo | Implementado e testado |
| PStore | 0.1.9 com o patch | `@loja` pelo contrato público | Testado; dependente de atualização externa |
| PStore | futura, com outro contrato | avisa que não conhece a versão | Implementado e testado |
| Vox | 0.1.3 | terminal na pasta | Implementado e testado |
| PConfig | 0.1.4 | seção certa | Implementado e testado |
| PCalc | 0.1.2 | conta aberta nela | Implementado e testado |
| PPDF | 0.1.1 | abre o PDF no início | Implementado e testado |
| PPDF | 0.1.1 com o patch | abre na página | Testado; dependente de atualização externa |
| PText | 0.1.3 | abre o texto no início | Implementado e testado |
| PText | 0.1.3 com o patch | abre na linha | Testado; dependente de atualização externa |
| Perspicio Shell | 0.2.0 | dock e barra superior fora de `@janelas` | Implementado e testado |
| KWin | 6.3 | `@janelas` | Implementado e testado; na sessão real, pendente de validação |
| Baloo | 6.13 | nomes, tipos e conteúdo | Implementado e testado; na sessão real, pendente de validação |
| PImage, PMedia | 0.1.5, 0.1.3 | abrem imagens, vídeos e músicas quando são os padrões | Nenhuma integração própria |

## Dependências externas

| Pacote | Para quê | Sem ele |
|---|---|---|
| KWin 6.3 com Wayland (`Recommends`) | a barra, o atalho e `@janelas` | `@janelas` mostra um aviso |
| `baloo6` (`Suggests`) | índice de nomes e de conteúdo | nomes lidos na hora; `@conteudo` avisa |
| `poppler-utils` (`Suggests`) | trecho e página dos PDF | o PDF é encontrado, sem trecho nem página |
| `fine` (`Recommends`), `pulse`, `pstore`, `vox`, `pconfig`, `pcalc`, `ppdf`, `ptext` (`Suggests`) | cada integração | o recurso não aparece, ou abre o programa padrão |

## Fine

- **Favoritos:** a chave `favorites/paths` do `Fine.conf`, lida quando a barra abre. O Scout nunca grava nesse arquivo.
  Sem o Fine instalado, ela é ignorada.
- **Regras:** um favorito passa pelas mesmas regras das outras pastas. Excluídos, ocultos, discos de rede e pastas que não
  existem mais ficam de fora. Um favorito fora da pasta pessoal aparece, porque foi escolhido; o conteúdo dele só é
  pesquisado se estiver em `Include`.
- **Outro gerenciador:** o arquivo só é mostrado no Fine quando ele é o programa padrão de pastas. Se for outro, é ele que
  abre a pasta.

## Pulse

- **Dados:** o Scout lê `/proc` só com `@processos`, em outra linha, com limite de 8192 processos e de 500 ms. São duas
  leituras com meio segundo entre elas: a CPU só aparece depois da segunda, porque uma leitura só não mede nada. Depois
  disso nada mais é lido.
- **Privacidade:** os argumentos (`cmdline`) e o ambiente nunca são lidos, porque podem ter senhas. Um teste barra isso no
  código.
- **Memória:** sempre com o nome da medida, como em `PID 1234 · RSS 245,3 MiB · CPU 2,1%`. É a escolhida no Pulse
  (`[processes] memory` em `Pulse.conf`): RSS, PSS ou USS. PSS e USS custam mais, então só são lidas para os processos que
  estão na lista, em até 200 ms. O sistema não as mostra para processos de outros usuários: nesses, aparece a RSS, com esse
  nome, ou "memória indisponível".
- **Antes de abrir**, o Scout confere se o PID ainda é do mesmo processo, pela hora de início.

### Uma interface comum com o Pulse

O coletor do Pulse (`src/core`) é uma biblioteca estática interna, ligada ao ritmo da janela dele. Não há pacote com
cabeçalhos nem serviço. As opções estudadas:

| Opção | Conclusão |
|---|---|
| Serviço D-Bus no Pulse | exigiria um processo a mais, sempre aberto ou iniciado a cada pesquisa; contraria os dois projetos |
| Copiar o coletor | duas versões de cerca de mil linhas, das quais o Scout usaria uma pequena parte |
| Biblioteca comum | o melhor caminho, se um terceiro aplicativo precisar; hoje seria um pacote novo por cerca de 200 linhas |

Por isso o Scout tem um leitor pequeno, [`processtable.cpp`](../src/providers/processtable.cpp), com as mesmas regras do
Pulse para o nome do aplicativo e a CPU. Se o Pulse publicar a biblioteca, só esse arquivo muda.

## PStore

- **Dados:** o catálogo que a própria PStore cria. O Scout o abre só para leitura, com `@loja`, por um plugin separado
  (`scout-store.so`, o único que usa SQLite), e o fecha pouco depois de a barra fechar. A consulta usa o mesmo índice de
  texto da PStore, então nada é carregado inteiro.
- **Sem catálogo**, com um defeito ou de uma versão com outras tabelas, a barra diz o que houve e oferece abrir a PStore.
- **Nunca:** instalar, pedir senha, rodar `apt update` ou usar a internet. Quem mostra a página e baixa as capturas de
  tela dela é a PStore, depois que a pessoa a abre.
- **Já instalados** aparecem como "Já instalado" em `@loja`. Na pesquisa comum a loja não é consultada; se não houver
  resultado, a barra oferece procurar lá.

### O contrato do catálogo

Até a 0.1.9, as tabelas do catálogo são internas da PStore. O caminho proposto, no [patch](../patches/README.md):

- a PStore grava `api = 1` na tabela `meta` e cria a visão `api1_apps`, com só o que é público;
- o Scout lê `api` primeiro. Com `1`, usa a visão. Sem a chave, confere se as tabelas e colunas do formato atual existem e o usa.
  Com outro número, não interpreta nada;
- as tabelas internas ficam livres para mudar.

As opções estudadas:

| Opção | Conclusão |
|---|---|
| Biblioteca compartilhada | um pacote novo, com ABI para manter, por uma consulta |
| D-Bus sob demanda | abriria um processo a cada pesquisa, com Qt e o catálogo |
| Saída estruturada na linha de comando | o mesmo custo, por tecla |
| **Catálogo local com contrato** | escolhida: a consulta leva poucos milissegundos e nada fica aberto |

| Catálogo | O que a barra diz |
|---|---|
| Ausente ou vazio | que ele ainda não existe, e que a PStore o cria ao abrir |
| De mais de 30 dias | mostra os resultados e a idade |
| Ocupado | que está sendo atualizado |
| De outra versão | que este Scout não a conhece |
| Danificado | que a loja o refaz ao abrir |

Em todos, Enter abre a PStore.

## Janelas

O KWin só mostra a lista de janelas a programas autorizados. O Scout pede essa única permissão em `scout.desktop`
(`X-KDE-Wayland-Interfaces=org_kde_plasma_window_management`), o mecanismo que o próprio KDE oferece. Nenhuma política do KWin
muda. Ele confere o caminho do programa, então vale para o Scout instalado em `/usr/bin`; de outra pasta, `@janelas` explica.

A conexão abre com `@janelas` e fecha 0,4 s depois do uso. O próprio Scout e o que não é janela para a pessoa (dock, barra
superior, papel de parede) ficam de fora. `wmctrl` e `xdotool` não servem no Wayland e não são usados.

## Baloo

| Formato | Pelo índice |
|---|---|
| TXT, Markdown, CSV | sim |
| PDF, DOCX, ODT, XLSX, ODS, PPTX, ODP | sim |
| Código-fonte | não, no padrão do KDE; só com `ReadTextFiles=true` |

A palavra é procurada pelo começo e sem diferença de acentos. Só os primeiros 12 resultados ganham trecho, lido por partes e com
limites. Os trechos de PDF vêm do `pdftotext`, com limite de memória e de tempo.

## Arquivos recentes

O registro é o `recently-used.xbel`, comum ao KDE e a outros programas. O Fine não tem um próprio. Discos de rede, arquivos
apagados, excluídos ou ilegíveis não aparecem. Se a pessoa desligou o registro no KDE, `@recentes` diz isso.

## Vox

O Scout lê `X-TerminalArgDir` em `vox.desktop` e passa a pasta num argumento só. O terminal abre
ali com o interpretador da pessoa; o Scout não envia nenhum comando. Se a chave não existir, a integração se desliga.

## PConfig

Desde a 0.1.0 ele aceita a seção como argumento, e, se já estiver aberto, a mesma janela muda de seção. O Scout confere o
suporte na entrada `pconfig.desktop`: as ações dela abrem seções (`Exec=pconfig network`). Sem isso, abre o PConfig na tela
inicial.

As seções e os nomes das opções são os do próprio PConfig, com palavras relacionadas em português. A lista está em
[`settingsprovider.cpp`](../src/providers/settingsprovider.cpp): se o PConfig mudar de seções, ela precisa acompanhar. O
argumento abre a seção, não rola até a opção. **Impressoras** não aparecem porque o PConfig não tem essa página; **brilho**
leva a Energia, onde há um atalho para o módulo do KDE.

## PCalc

Da 0.1.2 em diante, Ctrl+Enter abre a conta nela, sem gravar no histórico. Com uma versão
anterior a ação não aparece, e o resto continua igual.

O motor (`src/core`) é uma biblioteca interna, sem pacote nem D-Bus. O Scout tem um analisador próprio, pequeno, com as
mesmas regras. Se a PCalc publicar o motor como biblioteca, basta trocar o corpo de `Calculation::of()`.
