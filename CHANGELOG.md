# Changelog

## 0.4.0 — 30/12/2026

### Novo

- **`@conteudo`:** procura o texto dentro de documentos, pelo índice de conteúdo do KDE (Baloo). Mostra um trecho e, no PDF
  e no texto, abre na página ou na linha quando o aplicativo aceitar.
- **`@janelas`:** janelas abertas, com o aplicativo, a área de trabalho e se estão minimizadas. Enter mostra a janela.
- **`@recentes`:** arquivos usados há pouco tempo, do registro que o KDE já mantém.
- **Tipos de arquivo:** `@documentos`, `@pdf`, `@imagens`, `@videos`, `@musicas` e `@codigo`.
- **Conversor:** `10 km em m`, `30 c em f`, `2,5 gb em mb`. Funciona na pesquisa comum e com `@converter`; Enter copia o
  número. Não converte moedas.
- A lista de `@` tem grupos e aceita outras palavras: `@fotos` mostra `@imagens`.

### Mudou

- **Memória dos processos** sempre com o nome da medida: RSS, PSS ou USS. Vale a escolha feita no Pulse. Um valor que o
  sistema não deixa ler aparece como indisponível, nunca como zero.
- **Loja:** o Scout lê o catálogo da PStore por um contrato com versão, quando ela o oferecer. Com as versões atuais
  da PStore, confere as tabelas antes de consultar. A barra diz se o catálogo está ausente, ocupado, danificado ou é de uma
  versão desconhecida.

### Depende dos outros aplicativos

- Abrir o texto na linha encontrada (PText), o PDF na página (PPDF) e o contrato do catálogo (PStore) dependem de
  versões novas deles. Elas saíram logo depois: PText 0.1.4, PPDF 0.1.2 e PStore 0.1.10. Com as anteriores, o arquivo abre no
  início e a loja usa o formato antigo.

### Para quem escreve provedores e aplicativos

- `docs/INTEGRATION-STANDARD.md` é o padrão para integrar um aplicativo. A classe `Integrations` confere as declarações.
- Resultados podem ter `caption`, o nome do grupo.
- O pacote passa a ter mais um plugin, `scout-content.so`, carregado só com `@conteudo`.

## 0.3.0 — 29/12/2026

### Novo

- **Filtros com `@`:** `@apps`, `@arquivos`, `@pastas`, `@locais`, `@config`, `@loja`, `@processos`, `@terminal` e
  `@calc` limitam a pesquisa a um assunto. Só `@` mostra a lista, e Enter completa o campo. Sem `@` no começo, a
  pesquisa é a de sempre.
- **Locais:** pasta pessoal, Documentos, Downloads e as outras pastas padrão, os favoritos do Fine e as pastas
  acrescentadas em `scout.conf`.
- **Processos:** nome, PID, memória e CPU medida no momento. Enter abre o Pulse.
- **PStore:** aplicativos do catálogo que a loja já tem no computador, sem internet. Uma pesquisa comum sem resultado
  oferece procurar lá.
- **Terminal:** `@terminal` procura pastas e abre o Vox nelas; **Ctrl+Shift+Enter** faz o mesmo com qualquer pasta, ou
  com a pasta do arquivo selecionado.
- Ctrl+Enter mostra o arquivo já selecionado no Fine, quando a versão dele aceitar.

### Depende dos outros aplicativos

- Selecionar o arquivo no Fine, o processo no Pulse e abrir a página do aplicativo na PStore precisam de versões novas
  deles. Elas saíram logo depois: Fine 0.2.2, Pulse 0.1.3 e PStore 0.1.9. Com as anteriores, o Scout abre a pasta, o Pulse e a
  PStore.

### Para quem escreve provedores

- Cada provedor diz a quais filtros responde e pode ter uma ação de terminal. O padrão para integrar um aplicativo está
  em `docs/INTEGRACOES.md`.
- O pacote passa a ter um plugin a mais, `scout-store.so`, carregado só com `@loja`.

## 0.2.0 — 29/12/2026

### Novo

- **Contas na barra:** aritmética, porcentagem (`15% de 200`), potência, raiz, parênteses e negativos, com vírgula ou
  ponto. O resultado acompanha a digitação; Enter copia e fecha.
- **Configurações do sistema:** nomes e palavras relacionadas levam à seção certa do PConfig.
- **Ctrl+Enter** abre a pasta do arquivo selecionado. Numa conta, abre a PCalc, se ela aceitar (patch em `patches/`).
- **Ctrl+C** copia o caminho do arquivo ou o resultado; **Ctrl+L** seleciona toda a pesquisa.
- As ações disponíveis aparecem, discretas, na linha selecionada.

### Corrigido

- `scout --quit` não encerrava o Scout depois da primeira abertura da barra e devolvia sucesso mesmo assim. Agora
  espera o processo terminar e devolve erro se ele não encerrar.
- Depois de desinstalado, o Scout continuava aberto até o fim da sessão. Agora ele percebe e sai.
- Depois de atualizado, a versão antiga continuava em uso até o próximo login. Agora ele passa para a nova sozinho. Vale
  da 0.2.0 em diante.
- `scout --hide` avisa se o Scout não respondeu e nunca o inicia.

### Mais leve

- De 5 a 7 MiB a menos depois do uso: os ícones não carregam mais todos os codecs de imagem do sistema.

### Para quem escreve provedores

- Resultados podem ter segunda ação, texto para copiar, dica, e ser só informativos ou palpites.
- O mesmo item vindo de dois provedores aparece uma vez.

## 0.1.1 — 29/12/2026

Estabilização da busca de arquivos. A aparência e o uso não mudam.

**Busca**

- Pastas a mais e exclusões em `~/.config/scout/scout.conf`, sem janela de configurações.
- As exclusões da Pesquisa de arquivos do KDE também valem.
- Documentos, Imagens e as outras pastas padrão são lidas primeiro, mesmo em outro disco.
- Ficam de fora caches marcados com `CACHEDIR.TAG`, cópias de sistemas inteiros (chroots) e mais pastas técnicas.
- Partições NTFS montadas pelo ntfs-3g, antes recusadas como se fossem de rede, podem ser acrescentadas.

**Resultados**

- Aviso discreto "Resultados parciais" quando os limites impediram de ver tudo; "Nenhum resultado" só aparece
  quando a pesquisa foi completa.
- A leitura continua em etapas, com descanso entre elas, e a pesquisa seguinte segue de onde a anterior parou.
- Arquivos criados, renomeados, movidos e apagados são percebidos ao abrir a barra e durante o uso.

**Correções**

- Um arquivo criado depois da leitura podia não aparecer por até 30 s.
- Atalhos quebrados e arquivos apagados ocupavam o lugar de resultados bons, e a lista podia sair vazia.
- Um atalho para um disco de rede fora do ar podia prender a busca de arquivos.
- O tipo do arquivo era consultado no disco sem necessidade.
- Um indexador do Baloo ocupado podia prender a busca por até 25 s.
- Resultados do Baloo ignoravam as regras do Scout e a primeira indexação passava por completa.
- O arquivo escolhido é conferido de novo antes de abrir, fora da linha da interface.
- O teste de integração deixava programas abertos quando interrompido, e um teste deixava arquivos em `/tmp`.

## 0.1.0 — 29/12/2026

Primeira versão.

- Barra de pesquisa flutuante com o visual Liquid Glass da Perspicio UI, aberta com Meta + Espaço no
  monitor em uso; cresce para baixo conforme surgem resultados. Temas claro e escuro.
- Aplicativos, arquivos e pastas em tempo real, por relevância, sem diferenciar acentos nem maiúsculas.
- Arquivos pelo índice do Baloo, quando ativo, ou por uma leitura limitada da pasta pessoal.
- Abertura pelas associações padrão do sistema: pastas no Fine, quando ele é o padrão.
- Início automático em segundo plano, instância única por sessão e interface D-Bus `org.perspicioos.Scout`.
- Mecanismo modular de provedores, pronto para outros aplicativos do Perspicio OS.
- Integração: .desktop, AppStream, ícone, manual, `--help` e `--version`.
