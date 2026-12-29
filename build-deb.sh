#!/bin/sh
# Gera o pacote .deb do Scout (rodar dentro da pasta do projeto, no Debian 13 ou no Perspicio OS).
set -e
cd "$(dirname "$0")"

# Evita erro de "relógio" quando o zip veio de outro computador
find . -type f -exec touch {} +

if ! dpkg -s qml6-module-perspicio-ui >/dev/null 2>&1; then
    echo "Falta a Perspicio UI 0.1.5. Ela está no repositório APT do Perspicio OS:"
    echo "    sudo apt install qml6-module-perspicio-ui"
    exit 1
fi

# Instala o que está em Build-Depends (debian/control)
sudo apt install -y build-essential dpkg-dev fakeroot
sudo apt build-dep -y .

dpkg-buildpackage -us -uc -b

VERSION=$(dpkg-parsechangelog -S Version)
ARCH=$(dpkg --print-architecture)
echo
echo "Pronto! O pacote está na pasta acima:"
ls -1 "../scout_${VERSION}_${ARCH}.deb"
echo "Instalar:  sudo apt install ../scout_${VERSION}_${ARCH}.deb"
echo "O Scout abre sozinho no próximo login. Para usar agora:  scout"
