# Arquitetura do Scout

Um processo por sessão, com três camadas. A de cima conhece a de baixo, nunca o contrário.

```
 Meta+Espaço ─ KGlobalAccel ┐
 scout --toggle ─ D-Bus ────┤
                            ▼
 src/app      Scout ──────────── qml/Main.qml (GlassWindow, SearchField, EmptyState)
                │                       ▲
 src/search   SearchEngine ───── ResultsModel
                │
 src/providers  ├─ CalculatorProvider ──── Calculation (analisador próprio)
                ├─ UnitsProvider ───────── UnitConversion (tabela de medidas)
                ├─ ApplicationsProvider ── KService (KSycoca)
                ├─ SettingsProvider ────── seções do PConfig
                ├─ PlacesProvider ──────── pastas padrão, favoritos do Fine, scout.conf
                ├─ FilesProvider ──────── linha de trabalho
                │                           ├─ PathRules + MountTable (o que pode ser visto)
                │                           ├─ scout-baloo.so (índice do Baloo, se ligado)
                │                           ├─ LocalIndex (leitura limitada das pastas autorizadas)
                │                           └─ FileTypes (o tipo, pelo nome)
                ├─ ContentProvider ─────── o mesmo FileAccess + scout-content.so  só com @conteudo
                ├─ RecentProvider ──────── o mesmo FileAccess + registro do KDE   só com @recentes
                ├─ WindowProvider ──────── KWinWindows (protocolo do KWin)        só com @janelas
                ├─ ProcessProvider ─────── ProcessTable (/proc)           só com @processos
                ├─ StoreProvider ───────── scout-store.so (catálogo)      só com @loja
                └─ FiltersProvider ─────── a lista de filtros e os avisos  só com @

                Opener ─ o único lugar que abre outros programas
                Integrations ─ o que cada aplicativo instalado declara aceitar
```

## O caminho de uma tecla

1. O campo muda `Scout.query`, e o `SearchEngine` normaliza o texto (sem acentos, minúsculas, em palavras).
2. Cada pesquisa recebe um número, o *ticket*. A anterior é cancelada, e respostas com ticket velho são
   descartadas: um resultado atrasado nunca aparece na lista errada.
3. Provedores com `delay() == 0` (contas, aplicativos e configurações) respondem na hora, no mesmo quadro da tecla.
4. Os demais esperam uma pausa na digitação (60 ms para arquivos) e trabalham em outra linha.
5. O mecanismo junta tudo por pontuação e entrega ao modelo, que só avisa a lista do que mudou.

Dois cuidados com quem digita rápido:

- **O primeiro resultado não foge.** Se um aplicativo já está no topo quando os arquivos chegam, ele continua
  lá: Enter abre o que a pessoa estava vendo.
  Um palpite (`firm = false`) não tem esse direito: cede o lugar a uma resposta melhor.
- **Enter antes da resposta** espera o primeiro resultado e o abre.

## Filtros

`Filters` ([`filters.cpp`](../src/search/filters.cpp)) é a única tabela de filtros e o único lugar que os interpreta.
`Filters::parse()` separa o texto digitado em filtro e pesquisa:

| Texto | Filtro | Pesquisa |
|---|---|---|
| `firefox`, `ana@loja.com`, `@fulano` | nenhum | o texto inteiro |
| `@`, `@lo` | escolhendo | `lo` |
| `@loja blender` | `loja` | `blender` |

O mecanismo pergunta a cada provedor `serves(filtro)` e só chama os que respondem sim. Assim a loja e os processos não
gastam nada numa pesquisa comum: não há leitura, linha de trabalho nem biblioteca carregada. Ao trocar de filtro, a
pesquisa anterior é cancelada e a lista é esvaziada. Com um filtro, a lista de cada provedor vai até 24 itens.

Escolher um filtro não abre nada: o resultado traz `completion`, e a barra põe esse texto no campo, com o cursor no fim.

A lista de `@` segue a ordem da tabela. A primeira linha de cada grupo leva o nome dele à direita (`caption`): não há linhas de
título, então a lista não cresce e as setas passam só pelos filtros. Cada filtro tem outras palavras que o encontram.

## Relevância

Cada palavra vale 100 (nome igual), 90 (começo do nome), 75 (começo de uma palavra) ou 45 (no meio); a nota é a
média. Todas as palavras precisam aparecer. Aplicativos ganham 20 pontos, e nome genérico, comando e
palavras-chave valem cerca de metade. Nos arquivos, a extensão é opcional, pastas ganham 3 pontos e cada nível
de profundidade tira 2, até 12.

| Pontos | O que é |
|---|---|
| 200 | uma medida convertida, uma conta com resultado, ou que não pode ser feita (divisão por zero) |
| 120 / 110 / 95 | aplicativo: nome exato / começo do nome / começo de palavra |
| 115 | configuração com o nome exato |
| 100 / 90 / 75 | arquivo: nome exato / começo / começo de palavra, menos a profundidade |
| 92 / 88 | configuração: palavra inteira do nome / palavra relacionada inteira |
| 81 / 67 / 60 | configuração: começo do nome / de uma palavra do nome / de uma palavra relacionada |
| 1 | aviso de conta incompleta |

Assim, a conta vem primeiro, o nome exato vence e uma configuração só passa à frente de um arquivo quando a palavra foi
escrita inteira. O mesmo item (mesma `key`) nunca aparece duas vezes.

## Contas

`Calculation::of()` recebe o texto e responde: não é conta, incompleta, impossível ou pronta. É um analisador
descendente escrito para isso: nada é executado, interpretado nem passado a outro processo. Há limite de 256
caracteres e de 64 níveis. Os números são `long double`, que em PCs tem 64 bits de precisão (cerca de 19 algarismos);
mostram-se 16. Por que não o motor da PCalc: [INTEGRACOES.md](INTEGRACOES.md).

## Medidas

`UnitConversion` reconhece número, unidade, "em" (ou "para") e unidade, e só entre grandezas iguais. Uma frase que não tenha
essa forma inteira é uma pesquisa comum. O cálculo é em `long double`, com fatores exatos.

## Locais e terminal

`PlacesProvider` lê as pastas uma vez, em outra linha, quando a barra vai abrir. A chave de um local é a mesma que o
`FilesProvider` usa para aquela pasta, então ela aparece uma vez só, na melhor posição. Em `@terminal` os dois respondem,
só com pastas, e o mecanismo troca a ação principal pela de terminal.

## Processos

`ProcessTable` lê `/proc` numa linha de trabalho: nome, uso de memória, hora de início e o aplicativo a que o processo
pertence (pelo *cgroup* que o Plasma cria). São no máximo 8192 processos e 500 ms. A primeira resposta sai sem a CPU; meio
segundo depois, os que estão na lista são lidos de novo, a CPU é calculada e os que terminaram somem. Não há terceira leitura
nem relógio. Um PID reaproveitado por outro processo é reconhecido pela hora de início.

O nome da medida de memória vem sempre junto. PSS e USS, se escolhidas no Pulse, são lidas de `smaps_rollup` só para os
processos da lista, em até 200 ms: ler de todos custaria segundos.

## Conteúdo

1. O plugin do Baloo devolve até 200 documentos com as palavras. Cada um passa por `PathRules`, como qualquer arquivo.
2. A lista aparece. Depois, `scout-content.so` procura o trecho nos 12 primeiros, em até 2,5 s, e as linhas se completam.
3. Se `ReadTextFiles=true`, os textos que o índice não alcança são lidos na hora, com limite de 2000 arquivos, 1 MiB cada, 64 MiB
   no total e 3 s.

Nenhum documento é carregado inteiro: textos são lidos em blocos, e os do Office e do LibreOffice, descompactados aos poucos, com
um leitor de XML que não expande entidades. PDF passa pelo `pdftotext`, num processo com limite de memória e de tempo. Nada é
guardado em disco. Uma tecla nova cancela tudo isso.

## Recentes

`RecentFiles` lê o `recently-used.xbel` em outra linha e o guarda enquanto a data e o tamanho dele não mudam. Antes, confere se
a pessoa desligou o histórico, no KDE ou nas atividades do Plasma. Cada arquivo é conferido por `PathRules::check`.

## Janelas

`KWinWindows` usa o protocolo `org_kde_plasma_window_management` numa conexão própria com o KWin, aberta na primeira pesquisa e
fechada 400 ms depois da última. O pedido de ativação é o mesmo de uma barra de tarefas: o KWin restaura a janela, troca de área
de trabalho e dá o foco. A barra fecha antes, e nada do Scout pede o foco de volta. A permissão está em
[INTEGRACOES.md](INTEGRACOES.md#janelas).

## Loja

O catálogo é um banco SQLite da PStore, aberto só para leitura pelo plugin `scout-store.so`. Cada consulta tem limite de
itens e para no meio se a pessoa continuar digitando. Se a PStore trocar o arquivo, ele é reaberto. O formato é conferido uma vez por
abertura: contrato público, tabelas atuais ou desconhecido. O banco é fechado junto
com a liberação de memória, depois que a barra fecha; a biblioteca, uma vez carregada, continua mapeada.

## Arquivos

`FilesProvider` cuida de arquivos **e** pastas, porque dois provedores leriam o disco duas vezes. Ele tem
uma linha de trabalho de baixa prioridade, que se encerra após 5 s sem uso.

- **Baloo:** as bibliotecas ficam num plugin, carregado na primeira pesquisa de arquivos. É usado se a indexação
  está ligada, o índice existe e o indexador está em execução. O Scout só lê, e as perguntas a ele têm prazo de
  300 ms. As pastas do `scout.conf` que ele não indexa são lidas pelo LocalIndex, e as duas respostas são juntadas.
- **LocalIndex:** lê os nomes em largura (o que está perto da pasta pessoal vem antes, e as pastas padrão,
  antes das outras) e guarda onde parou. Uma tecla nova interrompe a leitura, pesquisa o que já foi lido e continua
  dali. Os nomes ficam só na memória e são soltos algum tempo depois de a barra fechar.

### Regras de pastas

`PathRules` é o único lugar que decide o que pode ser visto. Vale para a leitura própria, para o Baloo e para a hora
de abrir.

- **Autorizadas:** a pasta pessoal, as pastas padrão (`QStandardPaths`), as da Pesquisa de arquivos do KDE e as de
  `Include`. O que está fora delas não aparece, nem por meio de um atalho.
- **Excluídas:** ocultos, caches, pastas técnicas, `Exclude` e as exclusões do KDE. Entre duas regras de pasta vale a
  de caminho mais longo; em caso de empate, a exclusão do `scout.conf`.
- **Pastas opacas:** a pasta aparece, o conteúdo não. São as marcadas com `CACHEDIR.TAG` (com a assinatura do padrão)
  e as raízes de outros sistemas (`usr/lib/os-release`). Escolhidas com `Include`, são lidas.

A configuração é relida quando a barra abre, e só se algum dos arquivos mudou.

### Atalhos e discos de rede

`MountTable` lê `/proc/self/mountinfo`. Um caminho num disco de rede é recusado **pelo texto**, antes de qualquer
acesso: um `stat()` num servidor fora do ar pode travar por minutos, e entrar numa pasta do autofs provoca a montagem.

`PathRules::resolve` segue os atalhos um a um, conferindo a tabela a cada passo, com até 40 saltos.
`PathRules::check` confere o lugar, o destino, o tipo (arquivo comum ou pasta) e a permissão de leitura. É chamada antes
de um item virar resultado e de novo antes de abrir, sempre na linha de trabalho. A leitura nunca entra em
atalhos (`O_NOFOLLOW`): não há como andar em círculos.

### Cobertura parcial e continuação

| Situação | O que a barra mostra |
|---|---|
| Tudo foi visto | os resultados, ou "Nenhum resultado" |
| Um limite foi atingido, há resultados | "Resultados parciais" no canto do campo |
| Um limite foi atingido, nada encontrado | "Nada encontrado, mas nem todas as pastas foram lidas" |
| Ainda lendo depois da primeira etapa | "Nada encontrado ainda, buscando mais…" |

O limite de 2,5 s é o de uma **etapa**. Uma pesquisa faz até quatro, com 100 ms de descanso para o disco, e cada
resposta aparece assim que chega. Se não bastar, a pesquisa seguinte continua de onde esta parou. Cancelar vale em
qualquer ponto, inclusive no descanso.

Os limites de 120 mil nomes e de 10 níveis não têm continuação. Passar do primeiro exigiria mais memória ou reler o
disco a cada tecla. O segundo protege contra árvores geradas por programas. Nos dois casos o aviso aparece, e o
caminho é excluir o que não interessa.

Com o Baloo, a resposta é parcial durante a primeira indexação, com o indexador suspenso ou quando o índice devolveu o
máximo de candidatos e sobraram poucos.

### Mudanças nos arquivos

Criar, renomear, mover ou apagar um item muda a data (`ctime`) da pasta onde ele está. Cada pasta lida guarda a sua.
Na primeira pesquisa depois de abrir a barra, e no máximo a cada 2 s enquanto se digita, o LocalIndex compara as
datas e relê **só as pastas que mudaram**, acertando a diferença. Subpastas que continuam lá não são relidas.

- Primeiro sai a resposta com o que já se sabe; a conferência vem em seguida e pode ser cancelada e retomada.
- Uma pasta alterada nos últimos 2 s é sempre relida: a data pode não avançar entre duas mudanças seguidas.
- Há uma folga de 5 % além dos 120 mil nomes, para o que é criado durante o uso.

Não há relógio, vigilância (inotify) nem índice em disco. Com a barra parada, nada é lido: um arquivo criado
enquanto se olha para a lista aparece na próxima tecla ou abertura. Vigiar milhares de pastas o dia todo custaria
memória do sistema por um ganho pequeno, e esse já é o trabalho do Baloo.

## Janela

- `GlassWindow` da Perspicio UI numa superfície *layer-shell*, na camada de cima, sem reservar espaço. A
  janela tem sempre o tamanho do cartão e só cresce para baixo.
- O monitor é o que o KWin diz estar em uso (`activeOutputName`). A pergunta não bloqueia e tem prazo de
  150 ms; sem resposta, vale o monitor principal.
- Vidro e desfoque vêm da Perspicio UI; a sombra é a do KWin (`KWindowShadow`), porque uma superfície
  *layer-shell* não recebe decoração.
- O clique em outra janela tira o foco e fecha a barra. O papel de parede da Perspicio Shell não aceita foco;
  por isso, enquanto a barra está aberta, uma superfície transparente logo acima dele percebe o clique.
- O desenho é feito pelo processador, como na Perspicio Shell. A janela é pequena, e o driver de vídeo
  custaria mais memória que o programa.

## Memória e processador

A janela é criada na primeira abertura e reaproveitada. Antes disso o processo só tem o atalho e o D-Bus. Quinze
segundos após fechar, o Scout solta os nomes lidos, os ícones e a memória livre. Não há relógios
periódicos: em repouso, o processo dorme.

**Codecs de imagem.** Para ler um ícone, o Qt pergunta a cada codec instalado, em ordem, se sabe abri-lo, e todos ficam na
memória: HEIF, AVIF, JPEG XL, EXR, RAW... O Scout só precisa de SVG, PNG e XPM. Por isso tem uma pasta de plugins própria,
consultada antes (`/usr/lib/<arquitetura>/scout/qt`), com um atalho para o leitor de SVG do sistema e o `scout-png.so`, que
reconhece PNG e XPM e repassa ao leitor embutido no Qt. Os ícones saem idênticos, e são de 5 a 7 MiB a menos. Sem a pasta,
tudo funciona como antes.

## Encerramento, atualização e remoção

- **`quit`** usa `QCoreApplication::exit()`. O `quit()` do Qt pede antes às janelas que se fechem, e a barra recusa
  (ela só se esconde): na 0.1.1 o pedido era cancelado em silêncio depois da primeira abertura.
- **`scout --quit`** acompanha o processo por um `pidfd` e só volta quando ele acabou. Sem reação em 3 s, manda
  `SIGTERM` e espera mais 2 s. Se ainda assim o processo continuar, ou outro programa abrir o Scout de novo, devolve 1 com a
  explicação. O pedido nunca inicia o Scout pelo D-Bus.
- **Atualizar e remover:** o apt roda como administrador, fora da sessão, e não alcança o processo aberto. A classe
  `Installation` vigia o arquivo do próprio programa (inotify, sem relógio). Cinco segundos depois de uma mudança: se
  ele sumiu, o Scout sai; se foi trocado, o Scout confere que o novo abre (`--version`), espera a barra fechar e o executa
  no lugar do atual, com o mesmo PID.
- **O que pode reativá-lo:** o início automático no login e a ativação por D-Bus, quando alguém chama
  `org.perspicioos.Scout`. A tecla de atalho não: o KGlobalAccel só avisa quem está aberto. A Perspicio Shell não chama
  o Scout.

## Sessão

- **Início:** `/etc/xdg/autostart/scout.desktop`, com `scout --background`. O D-Bus também o inicia se alguém o
  chamar antes.
- **Instância única:** é o nome `org.perspicioos.Scout`. A segunda execução entrega o pedido à primeira e sai.
- **Atalho:** `KGlobalAccel` com carregamento automático, que preserva a tecla escolhida pela pessoa.
- **Abertura:** KIO (`ApplicationLauncherJob` e `OpenUrlJob`), com ativação do Wayland para o aplicativo novo
  receber o foco. A execução de arquivos é desligada.

O que cada aplicativo oferece, a partir de que versão, e o padrão para integrar outros: [INTEGRACOES.md](INTEGRACOES.md).
