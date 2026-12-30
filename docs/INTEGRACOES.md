# Integração com a PCalc e o PConfig

O que foi encontrado nos repositórios em 29/12/2026 e o que o Scout 0.2.0 faz com isso. Nenhum repositório foi alterado.

| Projeto | O que oferece | O que o Scout usa |
|---|---|---|
| PConfig 0.1.4 | `pconfig <seção>`, com 14 seções; janela única por D-Bus (`org.perspicioos.PConfig`) | `pconfig <seção>` |
| PCalc 0.1.1 | só `--help` e `--version`; motor em C++ dentro do programa, sem biblioteca instalada nem D-Bus | nada; com o patch, `pcalc --expression` |
| Perspicio UI 0.1.5 | componentes QML | os mesmos da 0.1.1 |
| Perspicio Shell | não chama o Scout nem depende dele | nada |

## PConfig

**Não precisa de patch.** Desde a 0.1.0 ele aceita a seção como argumento, e, se já estiver aberto, a mesma janela muda
de seção.

O Scout confere o suporte na entrada `pconfig.desktop`: as ações dela abrem seções (`Exec=pconfig network`). Sem isso,
abre o PConfig na tela inicial. Sem o PConfig instalado, nenhuma configuração aparece.

As seções e os nomes das opções são os do próprio PConfig (`kPages` e `SearchIndex.qml`), com palavras relacionadas em
português. A lista está em [`settingsprovider.cpp`](../src/providers/settingsprovider.cpp): se o PConfig mudar de seções,
ela precisa acompanhar. O argumento abre a seção, não rola até a opção.

Do que foi pedido, duas coisas não existem do jeito esperado no PConfig:

- **Impressoras:** não há página. Por isso não aparecem como configuração.
- **Brilho:** não há controle próprio, só um atalho para o módulo do KDE em Energia › "Opções raras de energia". É para lá
  que `brilho` leva.

O Scout só abre a janela. Nenhuma configuração é lida nem alterada por ele.

## PCalc

### Por que o motor não é compartilhado

O motor (`src/core`) é uma biblioteca estática interna: não há pacote com a biblioteca, os cabeçalhos ou uma interface
D-Bus. Copiar o código para o Scout criaria duas versões para manter e traria o Boost.Multiprecision para a compilação.

O Scout tem um analisador próprio, pequeno, com as mesmas regras. A comparação com o motor da PCalc está no
[relatório](RELATORIO.md).

**Integração futura:** se a PCalc publicar o motor como biblioteca compartilhada (por exemplo, um pacote `libpcalc` com
`evaluate()`, `Expression::paste()` e `formatNumber()`), basta trocar o corpo de `Calculation::of()`. O provedor e a
interface não mudam. Convém carregá-la sob demanda, como o plugin do Baloo.

### Abrir uma conta na PCalc

A PCalc 0.1.1 recusa qualquer argumento. O [patch](../patches/pcalc-0.1.1-abrir-expressao.patch) acrescenta:

- `pcalc --expression "15%*200"`: abre com a conta escrita e o resultado à mostra, sem gravar no histórico;
- `X-Perspicio-OpenExpression=true` no `pcalc.desktop`: é como o Scout sabe que pode oferecer Ctrl+Enter;
- teste, manual e linha no CHANGELOG.

Para aplicar num clone da PCalc (commit `365d5df`):

```sh
git apply pcalc-0.1.1-abrir-expressao.patch
```

Sem o patch, tudo o mais funciona: a conta é feita, Enter copia e Ctrl+Enter não é oferecido.
