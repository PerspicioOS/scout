# Scout — busca universal

Busca oficial do **Perspicio OS** (versão 0.4.0): uma barra flutuante, aberta com **Meta + Espaço**, que
encontra aplicativos, arquivos, pastas, janelas e configurações, faz contas e converte medidas enquanto se digita.
C++17, Qt 6, QML e Perspicio UI. Licença MIT.

![Scout sobre a Perspicio Shell](docs/images/scout.png)

![Resultado de arquivo](docs/images/arquivo.png)

![Conta feita na barra](docs/images/conta.png)

![Lista de filtros](docs/images/filtros.png)

## O que faz

- **Aplicativos, arquivos e pastas** numa lista só, em tempo real e por relevância.
- **Contas na própria barra:** `15% de 200`, `(10+5)*3`, `2^8`, `sqrt(144)`, `12,5+3,5`. Enter copia o resultado.
- **Conversão de medidas:** `10 km em m`, `30 c em f`, `2,5 gb em mb`.
- **Texto dentro dos documentos** com `@conteudo`, se a indexação de conteúdo do KDE estiver ligada.
- **Configurações do sistema:** `wifi`, `som`, `papel de parede` abrem a seção certa do PConfig, se ele estiver
  instalado.
- **Filtros com `@`**, para procurar um assunto só: janelas abertas, arquivos recentes, imagens, processos, aplicativos da loja...
- **Não diferencia acentos nem maiúsculas:** `orcamento` encontra `Orçamento 2026.ods`.
- **Abre no programa padrão:** pastas no Fine, quando ele é o padrão do sistema. Scripts e programas
  encontrados como arquivo nunca são executados.
- **Usa o índice do Baloo** quando ele está ligado; sem ele, lê os nomes da pasta pessoal na hora, de forma
  limitada e sem travar a barra. Arquivos novos, renomeados, movidos ou apagados são percebidos.
- **Diz quando não viu tudo:** "Resultados parciais" aparece no canto da barra se algum limite foi atingido.
- **Temas claro e escuro**, com o Liquid Glass da Perspicio UI, no monitor em uso e em qualquer escala.
- **Fica em segundo plano** desde o login, com uma única instância e sem uso de processador.

Sem telemetria, sem histórico e sem internet: o que é digitado some quando a barra fecha.

## Instalar no Perspicio OS (Debian 13)

Na pasta do Scout:

```sh
./build-deb.sh                          # instala as dependências de compilação e gera o .deb
sudo apt install ../scout_0.4.0_amd64.deb
```

O Scout abre sozinho no próximo login. Para usar sem sair da sessão, rode `scout` uma vez.

**Ao atualizar da 0.1.x**, a versão antiga continua aberta até você sair da sessão. Para trocar na hora:

```sh
scout --quit
```

```sh
scout
```

Da 0.2.0 em diante isso é automático: depois de uma atualização o Scout passa sozinho para a versão nova, e depois de
desinstalado ele se encerra.

Só compilar e testar, sem instalar: `./build.sh`. Com a integração num KWin de verdade, sem tela:
`./build.sh --integration`.

## Teclado e mouse

| Ação | Resultado |
|---|---|
| Meta + Espaço | abre ou fecha |
| ↑ ↓ Page Up Page Down Tab | escolher |
| Enter ou clique | abrir; numa conta, copiar o resultado |
| Ctrl + Enter | abrir a pasta onde o arquivo está; numa conta, abrir na PCalc (se ela aceitar) |
| Ctrl + Shift + Enter | abrir o Vox na pasta, ou na pasta do arquivo |
| Ctrl + C | copiar o caminho do arquivo ou o resultado; com texto selecionado, copiar o texto |
| Ctrl + L | selecionar toda a pesquisa |
| Esc | fechar e limpar |
| Clique fora | fechar |

A tecla **Meta** sozinha continua com o lançador da Perspicio Shell. Para trocar Meta + Espaço, use
**Configurações do Sistema › Teclado › Atalhos › Scout**: a escolha é respeitada, inclusive a de não ter
atalho. Se a combinação já for de outro programa, o Scout não a toma.

## Contas

- `+ - * /` (ou `× ÷`), `^`, `%`, parênteses e `sqrt(…)`, `raiz(…)` ou `√`. Vírgula e ponto valem como decimal;
  `1.500` é mil e quinhentos.
- As regras são as da PCalc: `200 + 10%` = 220, `-3^2` = −9. O resultado tem até 16 algarismos.
- A linha de baixo mostra como a conta foi entendida. O parêntese que falta no fim é fechado sozinho.
- O texto copiado não tem separador de milhares: `3750`.
- Datas (`29/12/2026`, `2026-12-29`) e CPF não são tratados como conta: costumam ser nomes de arquivo.

**Ctrl + Enter abre a conta na PCalc**, da versão 0.1.2 em diante.

## Medidas

- Comprimento, massa, temperatura, volume, área, tempo, velocidade e armazenamento, por nome ou símbolo:
  `5 milhas em km`, `100 km/h em m/s`, `2 horas em minutos`.
- Enter copia só o número. `gb` é decimal (1000) e `gib` é binário (1024); `Mb`, com essa grafia, é megabit.
- Meses, anos e xícaras não são convertidos, porque não têm um tamanho só. Moedas também não: o Scout não usa a internet.

## Filtros

São opcionais: sem eles a pesquisa é a de sempre. Digite só `@` para ver a lista, em grupos; Enter completa o campo.
Outras palavras também servem: `@fotos` mostra `@imagens`.

| Filtro | Exemplo | Mostra | Precisa de |
|---|---|---|---|
| `@apps` | `@apps firefox` | aplicativos instalados | |
| `@janelas` | `@janelas fine` | janelas abertas, também as minimizadas e de outras áreas de trabalho | KWin |
| `@arquivos` | `@arquivos contrato` | arquivos | |
| `@pastas` | `@pastas projetos` | pastas | |
| `@locais` | `@locais downloads` | pastas pessoais, favoritos do Fine e pastas acrescentadas | |
| `@recentes` | `@recentes contrato` | arquivos usados há pouco tempo | registro do KDE ligado |
| `@conteudo` | `@conteudo reunião` | documentos com a palavra dentro | Baloo, com o conteúdo |
| `@documentos` `@pdf` `@imagens` `@videos` `@musicas` `@codigo` | `@pdf manual` | arquivos desse tipo, pelo nome | |
| `@config` | `@config bluetooth` | configurações do sistema | PConfig |
| `@loja` | `@loja blender` | aplicativos do catálogo da PStore | PStore |
| `@processos` | `@processos firefox` | processos, por nome ou PID | Pulse |
| `@terminal` | `@terminal documentos` | pastas; Enter abre o terminal nelas | Vox |
| `@calc` | `@calc 1250*3` | contas | |
| `@converter` | `@converter 10 kg em g` | medidas | |

- O filtro vale no começo do texto. Um e-mail ou um `@` no meio é uma pesquisa comum.
- Sem o aplicativo, o filtro some da lista, e o resto continua igual.
- **`@conteudo`** procura em textos, PDF e documentos do Office e do LibreOffice. Enter abre o arquivo; veja
  [quando ele abre no lugar certo](docs/INTEGRACOES.md#a-partir-de-que-versão).
- **`@janelas`** pergunta ao KWin só na hora. Enter restaura a janela e vai para a área de trabalho dela.
- **`@recentes`** lê o registro do KDE. Se você o desligou, o Scout respeita; ele nunca grava nada ali.
- **`@loja`** lê o catálogo que a PStore já tem no computador: não usa a internet nem instala nada. Numa pesquisa comum sem
  resultado, Enter procura lá.
- **`@processos`** só olha os processos na hora da pesquisa. Nunca lê os argumentos deles, que podem ter senhas, e não
  encerra nada: isso é com o Pulse.
- Em `@conteudo`, abrir o texto na linha e o PDF na página pede PText 0.1.4 e PPDF 0.1.2. Com versões anteriores, o arquivo abre
  no início.
- Selecionar o arquivo no Fine, o processo no Pulse e abrir a página do aplicativo na PStore pedem Fine 0.2.2, Pulse 0.1.3 e
  PStore 0.1.9. Com versões anteriores, o Scout abre só a pasta, o Pulse ou a PStore: veja
  [o que cada versão aceita](docs/INTEGRACOES.md#a-partir-de-que-versão).

## Linha de comando e D-Bus

```sh
scout                       # abre a barra
scout --toggle              # abre ou fecha
scout --search "relatório"  # abre já pesquisando
scout --quit                # encerra; só volta quando o processo acabou, e avisa se não conseguir
```

Outros programas falam com ele por D-Bus, no serviço `org.perspicioos.Scout`, objeto `/Scout`
([interface](data/org.perspicioos.Scout.xml)):

```sh
busctl --user call org.perspicioos.Scout /Scout org.perspicioos.Scout search s "relatório"
```

## Onde a pesquisa de arquivos procura

| | Baloo ligado | Baloo desligado |
|---|---|---|
| Onde | nas pastas que o Baloo indexa e nas acrescentadas | na pasta pessoal, nas pastas padrão e nas acrescentadas |
| Limites | os do Baloo | 120 mil nomes, 10 níveis, até 4 etapas de 2,5 s por pesquisa |

Nos dois casos ficam de fora: ocultos, caches, pastas técnicas (`node_modules`, `CMakeFiles`...), cópias de
sistemas inteiros, discos de rede e o que você excluir. Um atalho só aparece se o destino também é permitido.

### Acrescentar ou excluir pastas

Crie `~/.config/scout/scout.conf`:

```ini
[Files]
Include=/mnt/dados
Exclude=~/Documentos/Privado
Exclude=build
Exclude=*.iso
```

Uma pasta por linha; sem barra, é um nome em qualquer lugar. Vale na próxima vez que a barra abrir. O que está
excluído em **Configurações do Sistema › Pesquisa de arquivos** também é respeitado. Modelo comentado:
[scout.conf.example](docs/scout.conf.example).

Se "Resultados parciais" aparece sempre, há pastas demais ou fundas demais: exclua as que não interessam.

A busca comum é pelo **nome** e começa em dois caracteres.

### Procurar dentro dos documentos

`@conteudo` usa o índice do Baloo. O Scout nunca o liga nem configura: `sudo apt install baloo6` e, em **Configurações do
Sistema › Pesquisa de arquivos**, ligue também a indexação do **conteúdo**.

Sem o índice, você pode autorizar o Scout a ler arquivos de texto na hora, só com `@conteudo`:

```ini
[Content]
ReadTextFiles=true
```

São no máximo 2000 arquivos de até 1 MiB por pesquisa, nas pastas permitidas. Com o Baloo ligado, a mesma opção acrescenta o
código-fonte, que ele não indexa por padrão. PDF e documentos continuam só pelo índice.

## Desligar o início automático

```sh
mkdir -p ~/.config/autostart
```

```sh
(cat /etc/xdg/autostart/scout.desktop; echo Hidden=true) > ~/.config/autostart/scout.desktop
```

Sem o programa em segundo plano, Meta + Espaço não funciona; `scout` e o menu de aplicativos, sim.

## Estrutura

```
src/search     mecanismo: filtros, normalização, pontuação, junção dos resultados, modelo da lista
src/providers  provedores: calculadora, configurações, aplicativos, locais, arquivos, conteúdo, recentes, janelas, processos, loja, medidas; regras de pastas; leitura local; abertura
src/baloo      plugin do Baloo, carregado só quando é preciso
src/store      plugin do catálogo da PStore, carregado só com @loja
src/content    plugin que lê o trecho dos documentos, carregado só com @conteudo
src/windows    janelas abertas, pelo protocolo do KWin
src/png        leitor de ícones que evita carregar os outros codecs de imagem
src/app        janela, atalho, D-Bus, sombra e ícones
qml            interface (Perspicio UI)
data, assets   .desktop, início automático, D-Bus, AppStream e ícone
tests          testes automáticos (ctest) e integração num KWin de verdade
debian         empacotamento
```

- [Arquitetura](docs/ARQUITETURA.md)
- [Integração com os outros aplicativos](docs/INTEGRACOES.md)
- [Padrão de integração, para novos aplicativos](docs/INTEGRATION-STANDARD.md)
- [Como criar um provedor](docs/PROVEDORES.md)
- [Testes, medições e limitações](docs/RELATORIO.md)
- [Mudanças](CHANGELOG.md)
