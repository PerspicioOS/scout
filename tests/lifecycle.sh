#!/bin/sh
# SPDX-License-Identifier: MIT
# O programa de verdade, sem tela, num D-Bus próprio: início, encerramento, atualização e remoção.
# Chamado por isolated.sh: lifecycle.sh <scout>
# O Scout não abre como administrador, e é assim que o pacote é construído em contêineres
[ "$(id -u)" -ne 0 ] || exit 77
code=0
check() { if [ "$2" = "$3" ]; then echo "ok: $1"; else echo "FALHA: $1 (era '$2', veio '$3')"; code=1; fi; }
bus() { dbus-send --session --print-reply --dest="$1" "$2" "$3" $4 2>/dev/null; }
owner() { bus org.freedesktop.DBus / org.freedesktop.DBus.GetConnectionUnixProcessID string:org.perspicioos.Scout | awk '/uint32/ { print $2 }'; }
alive() { [ -n "$1" ] && [ -d "/proc/$1" ] && ! grep -q '^State:.Z' "/proc/$1/status" && echo sim || echo não; }
until_is() { n=0; while [ "$($2)" != "$1" ] && [ $n -lt "$3" ]; do sleep 0.1; n=$((n + 1)); done; }
begin() { "$bin" --background 2>>"$HOME/log" & until_is "$!" owner 80; pid=$(owner); }

# Uma instalação de mentira, com ativação por D-Bus de verdade
bin=$HOME/usr/bin/scout
mkdir -p "$HOME/usr/bin" "$XDG_DATA_HOME/dbus-1/services"
cp "$1" "$bin"
service=$XDG_DATA_HOME/dbus-1/services/org.perspicioos.Scout.service
printf '[D-BUS Service]\nName=org.perspicioos.Scout\nExec=%s --background\n' "$bin" > "$service"
bus org.freedesktop.DBus / org.freedesktop.DBus.ReloadConfig >/dev/null

"$bin" --quit; check "encerrar sem nada aberto não é erro" 0 $?
"$bin" --hide; check "nem fechar a barra" 0 $?
check "e o D-Bus não abriu o Scout por causa disso" "" "$(owner)"

begin
check "inicia em segundo plano" sim "$(alive "$pid")"
"$bin" --background; check "a segunda instância sai" 0 $?
check "e continua a primeira" "$pid" "$(owner)"
"$bin" --quit; check "encerra" 0 $?
check "o processo acabou quando o comando volta" não "$(alive "$pid")"

for state in fechada aberta; do
    begin
    "$bin" --toggle
    [ $state = fechada ] && sleep 0.5 && "$bin" --hide
    sleep 0.5
    check "a barra já foi usada ($state)" sim "$(alive "$pid")"
    "$bin" --quit; check "encerra depois do uso, com a barra $state" 0 $?
    check "e o processo acabou" não "$(alive "$pid")"
done
sleep 1
check "nada o abre de novo" "" "$(owner)"

begin
kill -STOP "$pid"
"$bin" --quit 2>"$HOME/erro"; check "um processo parado, que nem o sinal alcança, é uma falha" 1 $?
grep -q "não encerrou" "$HOME/erro"; check "com a explicação" 0 $?
kill -CONT "$pid"
n=0; while [ "$(alive "$pid")" = sim ] && [ $n -lt 50 ]; do sleep 0.1; n=$((n + 1)); done
check "e ele sai assim que volta a rodar" não "$(alive "$pid")"

"$bin" --toggle    # aberto pelo D-Bus
until_is x owner 5
pid=$(owner)
check "o D-Bus abre o Scout quando alguém o chama" sim "$(alive "$pid")"
"$bin" --hide

# Atualização, como o dpkg faz: o arquivo novo toma o lugar do antigo
cp "$1" "$bin.dpkg-new"; mv "$bin.dpkg-new" "$bin"
new=$(stat -c %i "$bin")
running() { stat -Lc %i "/proc/$pid/exe" 2>/dev/null; }
until_is "$new" running 120
check "depois de atualizado, roda o programa novo" "$new" "$(running)"
until_is "$pid" owner 50
check "no mesmo processo, e responde" "$pid" "$(owner)"
"$bin" --toggle; check "abre a barra" 0 $?

# Remoção com o Scout aberto, sem --quit
rm "$bin" "$service"
bus org.freedesktop.DBus / org.freedesktop.DBus.ReloadConfig >/dev/null
gone() { alive "$pid"; }
until_is não gone 120
check "desinstalado, o processo sai sozinho" não "$(alive "$pid")"
check "e o nome fica livre" "" "$(owner)"
exit $code
