# Padrão de integração do Perspicio OS

Como um aplicativo mostra algo que outro pediu: um arquivo, um processo, uma página. Versão 1, de 30/12/2026.
O Scout 0.4.0 segue este padrão com todos os aplicativos, e qualquer outro pode fazer o mesmo.

**Os três princípios:** só mostrar, nunca alterar. Declarar antes de aceitar. Funcionar sem o outro.

## 1. Nomes

| O quê | Regra | Exemplo |
|---|---|---|
| Entrada `.desktop` | o nome do pacote, em minúsculas | `fine.desktop` |
| Capacidade | `X-Perspicio-` + verbo + objeto, em inglês | `X-Perspicio-ShowProcess` |
| Argumento | longo, em inglês, com o valor depois de `=` | `--process=1234` |
| Serviço D-Bus | `org.perspicioos.` + nome do aplicativo | `org.perspicioos.Scout` |

Uma capacidade nunca muda de sentido. Se o argumento precisar de outro formato, crie outra capacidade.

## 2. Declaração de capacidades

Uma linha no grupo `[Desktop Entry]`, com o valor `true`:

```ini
X-Perspicio-ShowProcess=true
```

É a única forma de saber, sem executar o programa, se a versão instalada aceita o pedido. **Nunca** compare números de versão:
uma versão modificada pela distribuição pode ter o recurso, ou não. A linha entra no mesmo commit que o recurso.

| Capacidade | Aplicativo | Argumentos |
|---|---|---|
| `X-Perspicio-SelectFile` | Fine 0.2.2 | `--select=<caminho>` |
| `X-Perspicio-ShowProcess` | Pulse 0.1.3 | `--process=<PID>` |
| `X-Perspicio-ShowApp` | PStore 0.1.9 | `--app=<identificador>` |
| `X-Perspicio-OpenExpression` | PCalc 0.1.2 | `--expression=<conta>` |
| `X-Perspicio-OpenPage` | PPDF, com o patch | `--page=<número> <arquivo>` |
| `X-Perspicio-OpenLine` | PText, com o patch | `--line=<número> <arquivo>` |
| `X-TerminalArgDir` (do KDE) | Vox 0.1.3 | o valor da chave é a opção, como `--working-directory=` |

Páginas e linhas começam em 1.

## 3. Argumentos

**Quem chama**

- Passa cada argumento separado, sem interpretador de comandos. Um nome com espaços, aspas, `$(…)` ou `%f` é só um nome.
- Usa `--opção=valor` num argumento só: um valor que começa com `-` não é confundido com outra opção.
- Confere a capacidade ao mostrar a ação e de novo ao executá-la: o aplicativo pode ter sido trocado nesse meio-tempo.

**Quem recebe**

- Trata o valor como dado de fora: confere tipo, tamanho e existência.
- Só mostra. Instalar, encerrar, apagar ou alterar exige um clique da pessoa dentro do aplicativo.
- Com janela única, entrega o pedido à que está aberta e a traz para a frente.

## 4. D-Bus

Use quando o pedido precisa de resposta, ou quando o aplicativo já fica aberto. Para só mostrar algo, prefira o argumento.

- A interface fica num XML em `data/`, instalado em `/usr/share/dbus-1/interfaces/`.
- Só o barramento da sessão. Nada de serviço permanente criado só para responder a outro aplicativo.
- Métodos novos podem ser acrescentados. Uma mudança incompatível pede outro nome de interface, com número no fim.
- Quem chama usa prazo curto, não bloqueia a interface e marca a chamada para não iniciar o serviço à toa.

## 5. Dados compartilhados

Ordem de preferência: interface D-Bus sob demanda, depois um arquivo local com **contrato público**. Tabelas e arquivos internos
não são contrato.

Um arquivo com contrato tem:

1. um número de versão legível antes de qualquer outra coisa;
2. uma visão estável, separada das tabelas internas;
3. uma página no projeto dono, com o que é prometido.

Quem lê abre só para leitura, confere a versão, não interpreta uma versão desconhecida e solta o arquivo logo. O exemplo é o
[catálogo da PStore](INTEGRACOES.md#o-contrato-do-catálogo).

## 6. Erros

| Situação | Quem recebe | Quem chama |
|---|---|---|
| Valor inválido no terminal | mensagem curta na saída de erro e código 2, ou a tela normal | |
| O arquivo ou processo não existe mais | abre a tela normal, com um aviso discreto | confere antes, se puder, e avisa |
| Capacidade não declarada | | abre o aplicativo sem o argumento, e a dica diz só isso |
| Aplicativo ausente | | a ação não aparece |
| Dados ocupados, danificados ou de outra versão | | diz qual foi o caso; nunca afirma que não há nada |

## 7. Compatibilidade entre versões

- Uma versão nova de um aplicativo funciona com uma antiga do outro, nos dois sentidos.
- Um pedido novo numa conversa entre duas janelas é um campo a mais, que a versão antiga ignora.
- Uma capacidade retirada sai do `.desktop` no mesmo commit.
- Dependências entre aplicativos são `Suggests`, nunca `Depends`.

## 8. Exemplo

Um aplicativo de notas, **PNotas**, que mostra uma nota:

```ini
# pnotas.desktop
Exec=pnotas %F
X-Perspicio-ShowNote=true
```

```cpp
// main.cpp: o valor é conferido antes de ser usado
const QCommandLineOption note(u"note"_s, u"Mostra esta nota."_s, u"número"_s);
bool valid = false;
const int id = parser.value(note).toInt(&valid);
if (parser.isSet(note) && valid && notes.contains(id))
    window.show(id);
else
    window.showHome();
```

No Scout, três passos:

1. acrescentar `ShowNote` às capacidades de [`integrations.h`](../src/providers/integrations.h) e a chave à tabela de
   `integrations.cpp`;
2. um método no [`Opener`](../src/providers/opener.h), que consulta `can("pnotas", ShowNote)` e abre com
   `--note=<número>` ou sem argumento;
3. o provedor, como em [PROVEDORES.md](PROVEDORES.md).

A classe `Integrations` serve a outros projetos: depende só de Qt e KService, guarda o que leu e relê sozinha quando um
aplicativo é instalado, removido ou atualizado.

## 9. Conferir

- [ ] Sem o outro aplicativo instalado, nada quebra e nada aparece.
- [ ] Com uma versão sem a capacidade, o aplicativo abre sem argumento.
- [ ] Trocar a versão com os dois abertos funciona, sem reiniciar.
- [ ] Um nome com espaços, aspas, `$(…)`, `;` e `%f` chega inteiro.
- [ ] Um valor inválido, ou algo que já não existe, abre a tela normal.
- [ ] Com a janela já aberta, o pedido vai para ela.
