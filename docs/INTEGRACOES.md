# Integração com os aplicativos do Perspicio OS

O que foi encontrado nos repositórios em 29/12/2026 e o que o Scout 0.3.0 faz com isso. Nenhum repositório foi alterado:
o que falta nos outros aplicativos está em [`patches/`](../patches), um arquivo por projeto.

| Projeto | O que já oferece | O que o Scout usa | Patch |
|---|---|---|---|
| Fine 0.2.1 (`4ffda41`) | `fine <pasta>`; favoritos em `~/.config/Perspicio/Fine.conf` | os dois | `--select <arquivo>` |
| Pulse 0.1.2 (`48bbc80`) | só `--help` e `--version`; sem D-Bus nem biblioteca | abre o aplicativo | `--process <PID>` |
| PStore 0.1.8 (`42b0e4b`) | catálogo SQLite em `~/.cache/Perspicio/PStore/catalog.db`; janela única | o catálogo, só para leitura | `--app <identificador>` |
| Vox 0.1.3 (`923404e`) | `--working-directory=<pasta>`, declarado em `X-TerminalArgDir` | os dois | não precisa |
| PConfig 0.1.4 | `pconfig <seção>`; janela única | `pconfig <seção>` | não precisa |
| PCalc 0.1.2 | `--expression`, declarado em `X-Perspicio-OpenExpression` | os dois | já publicado |
| Perspicio UI 0.1.5, Perspicio Shell 0.2.0 | componentes QML; a Shell não chama o Scout | os componentes | não precisa |

## O que depende de versões novas dos outros aplicativos

| Recurso | Hoje, com as versões publicadas | Com o patch |
|---|---|---|
| Ctrl+Enter num arquivo | o Fine abre a pasta | a pasta abre com o arquivo selecionado e à vista |
| Enter num processo | o Pulse abre na Visão geral | abre em Processos, com o processo selecionado e à vista |
| Enter num aplicativo da loja | a PStore abre na tela inicial | abre a página do aplicativo, também com a loja já aberta |

Todo o resto funciona com as versões de hoje. Quando uma versão nova for instalada, o Scout percebe sozinho: nada precisa
ser configurado nem atualizado nele.

## O padrão para integrar um aplicativo

Serve para qualquer aplicativo, em quatro passos.

1. **O aplicativo aceita um argumento longo com valor**, como `--process=<PID>`. Um pedido inválido ou que já não existe
   abre a tela normal, sem erro na cara da pessoa. O argumento só *mostra* algo: nada é instalado, encerrado ou alterado
   por ele. Se a janela for única, o pedido segue para a que está aberta.
2. **O aplicativo declara isso no `.desktop`**, com uma chave `X-Perspicio-…=true`. É a única forma de um programa saber,
   sem executar o outro, se a versão instalada aceita o argumento.
3. **O Scout confere a declaração** com `Opener::declares()` na hora de mostrar o resultado e de novo na hora de abrir.
   Sem ela, abre o aplicativo sem argumento nenhum. Sem o aplicativo, o recurso não aparece.
4. **O Scout abre pelo KIO** (`CommandLauncherJob`), com o programa e cada argumento separados. Não há interpretador de
   comandos em nenhum ponto, e um nome de pasta com `$(…)`, aspas ou `%f` é só um nome.

| Chave | Aplicativo | Argumento |
|---|---|---|
| `X-Perspicio-OpenExpression` | PCalc | `--expression=<conta>` |
| `X-Perspicio-SelectFile` | Fine | `--select=<caminho>` |
| `X-Perspicio-ShowProcess` | Pulse | `--process=<PID>` |
| `X-Perspicio-ShowApp` | PStore | `--app=<identificador>` |
| `X-TerminalArgDir` (já existente, usada também pelo KDE) | Vox | o valor da chave diz qual |

Para dados, a ordem de preferência é: interface D-Bus, arquivo com formato estável e só para leitura, e por último nada.
O Scout nunca deixa um aplicativo aberto em segundo plano para consultá-lo.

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
  código. A memória é a RSS, que o sistema mostra a todos.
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
- **Dependência do formato:** as tabelas do catálogo não são uma interface prometida pela PStore. Se mudarem, `@loja` passa
  a dizer que não conseguiu ler o catálogo, e o Scout precisa de uma atualização.

## Vox

**Não precisa de patch.** O Scout lê `X-TerminalArgDir` em `vox.desktop` e passa a pasta num argumento só. O terminal abre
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

O patch proposto na 0.2.0 saiu na PCalc 0.1.2: Ctrl+Enter abre a conta nela, sem gravar no histórico. Com uma versão
anterior a ação não aparece, e o resto continua igual.

O motor (`src/core`) é uma biblioteca interna, sem pacote nem D-Bus. O Scout tem um analisador próprio, pequeno, com as
mesmas regras. Se a PCalc publicar o motor como biblioteca, basta trocar o corpo de `Calculation::of()`.

## Aplicar os patches

Cada um vale para a versão e o commit indicados na primeira tabela, com testes próprios. Num clone do projeto:

```sh
git apply fine-0.2.1-selecionar-arquivo.patch
```

```sh
git apply pulse-0.1.2-abrir-processo.patch
```

```sh
git apply pstore-0.1.8-abrir-aplicativo.patch
```
