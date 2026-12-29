#!/bin/sh
# SPDX-License-Identifier: MIT
# Regras do projeto conferidas sem compilar nada: static.sh <pasta do projeto> <versão>
cd "$1" || exit 1
version=$2
code=0
bad() { echo "FALHA: $1"; code=1; }

# Offline e sem telemetria: nenhuma classe de rede nem endereço da internet no programa
grep -rnE 'QNetwork|QTcpSocket|QUdpSocket|QWebSocket|XMLHttpRequest|https?://' src qml && bad "código de rede"
# Nada do que se digita vai para o disco
grep -rnE 'QSettings|KConfig|QSaveFile|WriteOnly' src && bad "gravação em disco"
# Cores só do Theme da Perspicio UI
grep -nE '"#[0-9A-Fa-f]{3,8}"|Qt\.rgba' qml/*.qml && bad "cor fora do Theme"
for file in $(find src qml tests -name '*.cpp' -o -name '*.h' -o -name '*.qml' -o -name '*.py' -o -name '*.sh'); do
    head -n 3 "$file" | grep -q 'SPDX-License-Identifier: MIT' || bad "sem licença: $file"
done
head -n 1 debian/changelog | grep -qF "($version)" || bad "versão do debian/changelog"
grep -q "^## $version " CHANGELOG.md || bad "versão do CHANGELOG.md"
grep -q "release version=\"$version\"" data/org.perspicioos.scout.metainfo.xml || bad "versão do metainfo"
grep -q "Scout $version" docs/scout.1 || bad "versão do manual"
if command -v desktop-file-validate >/dev/null; then
    desktop-file-validate data/*.desktop || bad ".desktop inválido"
fi
[ $code -eq 0 ] && echo "ok"
exit $code
