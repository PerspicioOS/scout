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
 src/providers  ├─ ApplicationsProvider ── KService (KSycoca)
                └─ FilesProvider ──────── linha de trabalho
                                            ├─ PathRules + MountTable (o que pode ser visto)
                                            ├─ scout-baloo.so (índice do Baloo, se ligado)
                                            └─ LocalIndex (leitura limitada das pastas autorizadas)
```

## O caminho de uma tecla

1. O campo muda `Scout.query`, e o `SearchEngine` normaliza o texto (sem acentos, minúsculas, em palavras).
2. Cada pesquisa recebe um número, o *ticket*. A anterior é cancelada, e respostas com ticket velho são
   descartadas: um resultado atrasado nunca aparece na lista errada.
3. Provedores com `delay() == 0` (aplicativos) respondem na hora, no mesmo quadro da tecla.
4. Os demais esperam uma pausa na digitação (60 ms para arquivos) e trabalham em outra linha.
5. O mecanismo junta tudo por pontuação e entrega ao modelo, que só avisa a lista do que mudou.

Dois cuidados com quem digita rápido:

- **O primeiro resultado não foge.** Se um aplicativo já está no topo quando os arquivos chegam, ele continua
  lá: Enter abre o que a pessoa estava vendo.
- **Enter antes da resposta** espera o primeiro resultado e o abre.

## Relevância

Cada palavra vale 100 (nome igual), 90 (começo do nome), 75 (começo de uma palavra) ou 45 (no meio); a nota é a
média. Todas as palavras precisam aparecer. Aplicativos ganham 20 pontos, e nome genérico, comando e
palavras-chave valem cerca de metade. Nos arquivos, a extensão é opcional, pastas ganham 3 pontos e cada nível
de profundidade tira 2, até 12.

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

## Sessão

- **Início:** `/etc/xdg/autostart/scout.desktop`, com `scout --background`. O D-Bus também o inicia se alguém o
  chamar antes.
- **Instância única:** é o nome `org.perspicioos.Scout`. A segunda execução entrega o pedido à primeira e sai.
- **Atalho:** `KGlobalAccel` com carregamento automático, que preserva a tecla escolhida pela pessoa.
- **Abertura:** KIO (`ApplicationLauncherJob` e `OpenUrlJob`), com ativação do Wayland para o aplicativo novo
  receber o foco. A execução de arquivos é desligada.

Nenhuma mudança foi necessária no perspicio-shell nem no perspicio-core.
