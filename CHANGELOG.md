# Changelog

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
