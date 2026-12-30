#!/bin/sh
# SPDX-License-Identifier: MIT
# Roda um teste isolado: isolated.sh <dbus-run-session> <programa> [argumento]
# Pastas temporárias e D-Bus próprio: nada da máquina ou da sessão de quem compila é lido ou alterado.
set -e
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
mkdir -p "$root/home/.local/share/applications" "$root/run" "$root/system/xdg/menus"
chmod 700 "$root/run"
export HOME="$root/home" XDG_RUNTIME_DIR="$root/run"
export XDG_CONFIG_HOME="$HOME/.config" XDG_DATA_HOME="$HOME/.local/share" XDG_CACHE_HOME="$HOME/.cache"
export XDG_CONFIG_DIRS="$root/system/xdg" XDG_DATA_DIRS="/usr/share"
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software LC_ALL=C.UTF-8 XDG_CURRENT_DESKTOP=KDE
echo '<Menu><Name>Applications</Name><DefaultAppDirs/><Include><All/></Include></Menu>' > "$root/system/xdg/menus/applications.menu"
# shellcheck disable=SC2016
"$1" -- sh -c 'DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS" exec "$0" "$@"' "$2" ${3:+"$3"}
