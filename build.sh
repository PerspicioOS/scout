#!/bin/sh
# Compila o Scout e roda os testes automáticos, sem instalar nada.
#   ./build.sh                 compila em build/ e testa
#   ./build.sh --integration   testa também num KWin de verdade, sem tela (kwin-wayland, kwayland-dev,
#                              python3-dbus e python3-gi)
# Para o pacote .deb use ./build-deb.sh.
set -e
cd "$(dirname "$0")"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure -j4
if [ "${1:-}" = "--integration" ]; then
    cmake --build build --target scouttool
    code=0
    for part in uso atalhos monitores regras integracoes vida shell janelas novos; do
        python3 -u tests/integration/run.py build --part "$part" > "build/integration-$part.log" 2>&1 &
        eval "pid_$part=$!"
    done
    for part in uso atalhos monitores regras integracoes vida shell janelas novos; do
        eval "wait \$pid_$part" || code=1
        echo "== $part"
        cat "build/integration-$part.log"
    done
    exit $code
fi
echo
echo "Compilado: build/scout   (abrir: ./build/scout)"
