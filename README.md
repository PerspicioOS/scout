# Scout — busca universal

Busca oficial do **Perspicio OS** (versão 0.1.1): uma barra flutuante, aberta com **Meta + Espaço**, que
encontra aplicativos, arquivos e pastas enquanto se digita.
C++17, Qt 6, QML e Perspicio UI. Licença MIT.

![Scout sobre a Perspicio Shell](docs/images/scout.png)

![Resultado de arquivo](docs/images/arquivo.png)

## O que faz

- **Aplicativos, arquivos e pastas** numa lista só, em tempo real e por relevância.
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
sudo apt install ../scout_0.1.1_amd64.deb
```

O Scout abre sozinho no próximo login. Para usar sem sair da sessão, rode `scout` uma vez.

Só compilar e testar, sem instalar: `./build.sh`. Com a integração num KWin de verdade, sem tela:
`./build.sh --integration`.

## Teclado e mouse

| Ação | Resultado |
|---|---|
| Meta + Espaço | abre ou fecha |
| ↑ ↓ Page Up Page Down Tab | escolher |
| Enter ou clique | abrir |
| Esc | fechar e limpar |
| Clique fora | fechar |

A tecla **Meta** sozinha continua com o lançador da Perspicio Shell. Para trocar Meta + Espaço, use
**Configurações do Sistema › Teclado › Atalhos › Scout**: a escolha é respeitada, inclusive a de não ter
atalho. Se a combinação já for de outro programa, o Scout não a toma.

## Linha de comando e D-Bus

```sh
scout                       # abre a barra
scout --toggle              # abre ou fecha
scout --search "relatório"  # abre já pesquisando
scout --quit                # encerra o Scout desta sessão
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

A busca é pelo **nome**, não pelo conteúdo, e começa em dois caracteres. O Scout nunca liga nem configura o
Baloo. Para usá-lo: `sudo apt install baloo6` e **Configurações do Sistema › Pesquisa de arquivos**.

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
src/search     mecanismo: normalização, pontuação, junção dos resultados, modelo da lista
src/providers  provedores: aplicativos, arquivos e pastas; regras de pastas; leitura local; abertura
src/baloo      plugin do Baloo, carregado só quando é preciso
src/app        janela, atalho, D-Bus, sombra e ícones
qml            interface (Perspicio UI)
data, assets   .desktop, início automático, D-Bus, AppStream e ícone
tests          testes automáticos (ctest) e integração num KWin de verdade
debian         empacotamento
```

- [Arquitetura](docs/ARQUITETURA.md)
- [Como criar um provedor](docs/PROVEDORES.md)
- [Testes, medições e limitações](docs/RELATORIO.md)
- [Mudanças](CHANGELOG.md)
