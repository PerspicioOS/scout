#!/usr/bin/python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Perspicio OS
"""Teste de integração: o Scout num KWin de verdade, sem tela (kwin_wayland --virtual).

Uso (usuário comum, depois de compilar com o alvo "scouttool"; a pasta precisa de scout, qt/ e tests/scouttool):
    tests/integration/run.py <pasta de compilação> [--shots <pasta>] [--baloo <baloo_file>]

Tudo roda num D-Bus próprio e em pastas temporárias: nada da sessão, dos atalhos ou dos arquivos de quem
testa é lido ou alterado. Teclado e mouse são simulados pelo próprio KWin.
Precisa de: kwin-wayland, python3-dbus, python3-gi. Mesma estrutura do teste da Perspicio Shell.
"""
import argparse
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument("build")
parser.add_argument("--shots", help="grava fotos da tela nesta pasta")
parser.add_argument("--part", choices=("uso", "medidas", "atalhos", "monitores", "shell", "baloo", "regras", "ciclos", "integracoes", "filtros", "alternado", "vida", "janelas", "novos", "conteudo", "loja", "versoes", "todos", "aberturas"), help="só uma parte (podem rodar ao mesmo tempo)")
parser.add_argument("--pcalc", help="testa também com esta PCalc, 0.1.2 ou mais nova")
parser.add_argument("--apps", help="pasta com fine/fine, pulse/pulse e pstore/pstore em outras versões, no lugar dos instalados")
parser.add_argument("--ptext", help="com o --baloo: este PText aceita --line (0.1.4 em diante)")
parser.add_argument("--backend", help="testa a loja também com este pstore-backend, com o contrato público (PStore 0.1.10 em diante)")
parser.add_argument("--baloo", help="testa também com este indexador (…/libexec/kf6/baloo_file)")
options = parser.parse_args()
if os.geteuid() == 0:
    sys.exit("Rode como usuário comum.")
if "SCOUT_TEST_ROOT" not in os.environ:
    # Primeira volta: prepara as pastas e reinicia dentro de um D-Bus próprio
    root = tempfile.mkdtemp(prefix="scout-")
    env = {k: v for k, v in os.environ.items() if k in ("PATH", "LANG", "LANGUAGE", "LD_LIBRARY_PATH", "QT_PLUGIN_PATH", "QML_IMPORT_PATH")}
    env.update(SCOUT_TEST_ROOT=root, HOME=root + "/home", XDG_RUNTIME_DIR=root + "/run", XDG_CONFIG_HOME=root + "/home/.config",
               XDG_DATA_HOME=root + "/home/.local/share", XDG_CACHE_HOME=root + "/home/.cache", XDG_CURRENT_DESKTOP="KDE",
               XDG_CONFIG_DIRS=root + "/xdg", XDG_DATA_DIRS="/usr/local/share:/usr/share", KDE_SESSION_VERSION="6",
               KDE_FULL_SESSION="true", QT_NO_XDG_DESKTOP_PORTAL="1")
    for folder in ("home/.config", "home/.local/share/applications", "home/.local/share/kglobalaccel", "run", "xdg/menus"):
        os.makedirs(f"{root}/{folder}", mode=0o700)
    args = [os.path.abspath(options.build)]
    if options.shots:
        os.makedirs(options.shots, exist_ok=True)
        args += ["--shots", os.path.abspath(options.shots)]
    if options.part:
        args += ["--part", options.part]
    if options.pcalc:
        args += ["--pcalc", os.path.abspath(options.pcalc)]
    if options.apps:
        args += ["--apps", os.path.abspath(options.apps)]
    if options.ptext:
        args += ["--ptext", os.path.abspath(options.ptext)]
    if options.backend:
        args += ["--backend", os.path.abspath(options.backend)]
    if options.baloo:
        args += ["--baloo", os.path.abspath(options.baloo)]
    # Interrompido (Ctrl+C ou limite de tempo), o teste de dentro ainda fecha tudo o que abriu
    session = subprocess.Popen(["dbus-run-session", "--", sys.executable, os.path.abspath(__file__), *args], env=env,
                               start_new_session=True)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    try:
        code = session.wait()
    finally:
        if session.poll() is None:
            os.killpg(session.pid, signal.SIGTERM)
            session.wait()
            time.sleep(2)
        shutil.rmtree(root, ignore_errors=True)
    sys.exit(code)

signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))

import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

ROOT, HOME = os.environ["SCOUT_TEST_ROOT"], os.environ["HOME"]
SCOUT, TOOL = options.build + "/scout", options.build + "/tests/scouttool"
APPS = os.environ["XDG_DATA_HOME"] + "/applications"
META, SPACE, ESC, ENTER, UP, DOWN, F9 = 125, 57, 1, 28, 103, 108, 67
KEYS = {" ": SPACE, **dict(zip("qwertyuiop", range(16, 26))), **dict(zip("asdfghjkl", range(30, 39))),
        **dict(zip("zxcvbnm", range(44, 51))), **dict(zip("1234567890", range(2, 12))),
        "*": 55, "-": 74, "+": 78, "/": 98, ",": 51, ".": 52, "=": 13}
SHIFTED = {"@": 3, "%": 6, "^": 7, "(": 10, ")": 11}
CTRL, SHIFT, KEY_C, KEY_L, KEY_V = 29, 42, 46, 38, 47

os.environ["DBUS_SYSTEM_BUS_ADDRESS"] = os.environ["DBUS_SESSION_BUS_ADDRESS"]
DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
context = GLib.MainContext.default()
failures = []


class Reports(dbus.service.Object):
    last = None

    @dbus.service.method("org.perspicioos.Test", in_signature="s")
    def report(self, text):
        self.last = json.loads(text)


name = dbus.service.BusName("org.perspicioos.Test", bus)
reports = Reports(bus, "/Test")


def spin(seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        while context.pending():
            context.iteration(False)
        time.sleep(0.005)


def wait(condition, seconds=6):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        value = condition()
        if value:
            return value
        spin(0.05)
    return condition()


def check(what, ok, detail=""):
    print(("ok: " if ok else "FALHA: ") + what + ("" if ok else f"  {detail}"), flush=True)
    if not ok:
        failures.append(what)


def write(path, text=""):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as file:
        file.write(text)


def entry(app, title, command, extra="", folder=APPS):
    write(f"{folder}/{app}.desktop", f"[Desktop Entry]\nType=Application\nName={title}\nExec={command}\n{extra}")


def kwin_script(text):
    """Roda um script no KWin; devolve o que ele mandou para report."""
    path = ROOT + "/windows.js"
    write(path, text)
    reports.last = None
    scripting = dbus.Interface(bus.get_object("org.kde.KWin", "/Scripting"), "org.kde.kwin.Scripting")
    number = scripting.loadScript(path, "scout-test", signature="ss")
    dbus.Interface(bus.get_object("org.kde.KWin", f"/Scripting/Script{number}"), "org.kde.kwin.Script").run()
    for _ in range(300):
        spin(0.01)
        if reports.last is not None:
            break
    scripting.unloadScript("scout-test")
    return reports.last


REPORT = 'callDBus("org.perspicioos.Test", "/Test", "org.perspicioos.Test", "report", JSON.stringify(%s));'


def windows():
    """Pergunta ao KWin, por um script dele, onde está cada janela."""
    list_ = kwin_script("""
        const list = workspace.windowList().map(w => ({title: w.caption, app: String(w.resourceClass), x: w.frameGeometry.x,
            y: w.frameGeometry.y, w: w.frameGeometry.width, h: w.frameGeometry.height, active: w.active, pid: w.pid,
            hidden: w.hidden, minimized: w.minimized, desktop: w.desktops.map(d => d.name).join(), layer: w.layer, output: w.output ? w.output.name : ""}));
        callDBus("org.perspicioos.Test", "/Test", "org.perspicioos.Test", "report", JSON.stringify(list));""")
    return [w for w in (list_ or []) if not w["hidden"]]


def bar():
    return next((w for w in windows() if w["pid"] == scout.pid and w["w"] <= 680), None)


def titled(text):
    return next((w for w in windows() if text in w["title"]), None)


def size(w):
    return (round(w["w"]), round(w["h"])) if w else None


def start(*command, **kwargs):
    return subprocess.Popen(command, start_new_session=True, **kwargs)


def stop(process):
    try:
        os.killpg(process.pid, signal.SIGTERM)
        process.wait(5)
    except (ProcessLookupError, subprocess.TimeoutExpired):
        process.kill()
        process.wait()


def device(*commands):
    keyboard.stdin.write(" ".join(map(str, commands)) + "\n")
    keyboard.stdin.flush()
    if keyboard.stdout.readline() != "ok\n":
        sys.exit("O KWin não aceitou a entrada simulada.")


def press(code):
    device("key", code)


def meta_space():
    device("down", META, "key", SPACE, "up", META)


def type_text(text):
    device(*[part for letter in text for part in
             (("down", SHIFT, "key", SHIFTED[letter], "up", SHIFT) if letter in SHIFTED else ("key", KEYS[letter]))])


def control(code):
    device("down", CTRL, "key", code, "up", CTRL)


def clipboard():
    """O texto copiado, lido por outro programa."""
    path = ROOT + "/copiado"
    if os.path.exists(path):
        os.remove(path)
    subprocess.call([TOOL, "clipboard", path], timeout=10)
    return open(path).read() if os.path.exists(path) else None


def search(text):
    """Abre a barra e pesquisa."""
    meta_space()
    wait(bar)
    type_text(text)
    return wait(lambda: (w := bar()) and w["h"] > 100 and w)


def grab_key(component, action, key):
    """Outro programa da sessão com uma tecla de atalho; devolve a lista das vezes em que ela foi usada."""
    accel = dbus.Interface(bus.get_object("org.kde.kglobalaccel", "/kglobalaccel"), "org.kde.KGlobalAccel")
    ident = dbus.Array([component, action, component, action], signature="s")
    accel.doRegister(ident)
    accel.setShortcut(ident, dbus.Array([key], signature="i"), dbus.UInt32(2))
    used = []
    bus.add_signal_receiver(lambda unique, name, _: used.append(name) if name == action else None, "globalShortcutPressed",
                            "org.kde.kglobalaccel.Component", path=f"/component/{component}")
    return used


def visible():
    return bool(dbus.Interface(bus.get_object("org.perspicioos.Scout", "/Scout"), "org.perspicioos.Scout").isVisible())


def shot(label):
    if options.shots:
        spin(0.5)
        subprocess.call([TOOL, "shot", f"{options.shots}/{label}.png"])


def memory(pid):
    with open(f"/proc/{pid}/smaps_rollup") as file:
        return int(re.search(r"^Pss:\s+(\d+)", file.read(), re.M).group(1)) / 1024


def ticks(pid):
    with open(f"/proc/{pid}/stat") as file:
        fields = file.read().rsplit(")", 1)[1].split()
    return int(fields[11]) + int(fields[12])


def bench(kind):
    with open(ROOT + "/scout.log") as file:
        return [float(v) for v in re.findall(rf"SCOUT_BENCH {kind} ([\d.]+) ms", file.read())]


def start_scout():
    global scout
    scout = start(SCOUT, "--background", stderr=open(ROOT + "/scout.log", "a"), env=dict(os.environ, SCOUT_BENCH="1"))
    ready = wait(lambda: bus.name_has_owner("org.perspicioos.Scout"), 15)
    spin(0.5)
    return ready


def desktop(*args, before=None):
    global kwin, keyboard
    kwin = start("kwin_wayland", "--virtual", "--no-lockscreen", "--socket", "scout-test", *map(str, args),
                 stderr=open(ROOT + "/kwin.log", "a"))
    if not wait(lambda: os.path.exists(os.environ["XDG_RUNTIME_DIR"] + "/scout-test") and bus.name_has_owner("org.kde.KWin"), 20):
        sys.exit("O KWin não abriu:\n" + open(ROOT + "/kwin.log").read())
    os.environ["WAYLAND_DISPLAY"] = "scout-test"
    if before:
        before()
    check("o Scout abre em segundo plano e se registra no D-Bus", start_scout())
    keyboard = start(TOOL, "input", stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    keyboard.stdout.readline()
    spin(1)


def close():
    for process in (keyboard, scout, kwin):
        stop(process)
    wait(lambda: not bus.name_has_owner("org.kde.KWin"))


# ---------- Aplicativos e arquivos de teste ----------
write(ROOT + "/xdg/menus/applications.menu", "<Menu><Name>Applications</Name><DefaultAppDirs/><Include><All/></Include></Menu>")
# O KWin olha a primeira entrada que aponta para o executável, então todas declaram as permissões
RIGHTS = "X-KDE-Wayland-Interfaces=org_kde_kwin_fake_input\nX-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2\n"
entry("scouttool", "Ferramenta", TOOL, "NoDisplay=true\n" + RIGHTS)
entry("teste.zebra", "Zebra Ágil", f"{TOOL} window teste.zebra 'Janela Zebra'", "Icon=utilities-terminal\nGenericName=Aplicativo listrado\n" + RIGHTS)
entry("teste.zangao", "Zangão", f"{TOOL} window teste.zangao 'Janela Zangao'", "Icon=accessories-text-editor\nKeywords=mel;abelha;\n" + RIGHTS)
entry("teste.editor", "Editor de Teste", f"{TOOL} window teste.editor Editor %f", "NoDisplay=true\nMimeType=text/plain;\n" + RIGHTS)
entry("fine", "Fine", f"{TOOL} window fine Fine %f", "Icon=system-file-manager\nMimeType=inode/directory;\n" + RIGHTS)
write(os.environ["XDG_CONFIG_HOME"] + "/mimeapps.list", "[Default Applications]\ninode/directory=fine.desktop\ntext/plain=teste.editor.desktop\n")
write(HOME + "/Documentos/Relatório Anual.txt", "teste")
write(HOME + "/Documentos/Orçamento/planilha.ods")
write(HOME + "/Imagens/Férias na praia.jpg")
write(HOME + "/script perigoso.sh", f"#!/bin/sh\ntouch {ROOT}/executado\n")
os.chmod(HOME + "/script perigoso.sh", 0o755)
subprocess.call(["kbuildsycoca6", "--noincremental"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def uso():
    """Janela, teclado, mouse, abertura de resultados, instância única e D-Bus."""
    desktop("--width", 1366, "--height", 768)
    try:
        launcher = grab_key("plasmashell", "activate application launcher", 0x01000022)
        start(TOOL, "window", "fundo", "Fundo")
        wait(lambda: titled("Fundo"))
        check("a janela não aparece sozinha", bar() is None and not visible())

        meta_space()
        window = wait(bar)
        check("Meta+Espaço abre a barra, com 680 px e centralizada", window and size(window) == (680, 62)
              and abs(window["x"] + 340 - 683) <= 1 and 100 < window["y"] < 300, window)
        check("e ela recebe o foco", window and window["active"], window)
        spin(0.5)
        check("a barra continua aberta", visible())
        check("a tecla Meta não disparou o lançador junto", not launcher)
        shot("1-barra")

        type_text("zebra agil")
        window = wait(lambda: (w := bar()) and w["h"] > 100 and w)
        check("digitar mostra resultados e a barra cresce para baixo", bool(window), size(bar()))
        top = window["y"] if window else 0
        spin(0.5)
        check("sem sair do lugar", bar()["y"] == top)
        shot("2-aplicativo")
        press(ENTER)
        opened = wait(lambda: titled("Janela Zebra"))
        check("Enter abre o aplicativo (pesquisa sem acento)", bool(opened))
        check("e fecha a barra", wait(lambda: bar() is None) and not visible())
        check("o aplicativo aberto recebe o foco", wait(lambda: (w := titled("Janela Zebra")) and w["active"]), titled("Janela Zebra"))

        meta_space()
        window = wait(bar)
        spin(0.3)
        check("reabre vazia e recolhida", size(bar()) == (680, 62), size(bar()))
        type_text("z")
        spin(0.5)
        grown = size(bar())
        check("um filtro curto lista mais de um aplicativo", grown and grown[1] >= 62 + 2 * 54, grown)
        os.kill(titled("Janela Zebra")["pid"], signal.SIGTERM)
        wait(lambda: not titled("Janela Zebra"))
        press(DOWN)
        press(ENTER)
        check("a seta escolhe o segundo da lista", bool(wait(lambda: titled("Janela Zebra"))) and not titled("Janela Zangao"))

        meta_space()
        wait(bar)
        type_text("relatorio")
        wait(lambda: (w := bar()) and w["h"] > 100)
        shot("3-arquivo")
        press(ENTER)
        check("arquivo encontrado sem o acento abre no programa padrão",
              bool(wait(lambda: titled("Editor " + HOME + "/Documentos/Relatório Anual.txt"))), [w["title"] for w in windows()])
        check("e o programa aberto recebe o foco", wait(lambda: (w := titled("Editor ")) and w["active"]), titled("Editor "))

        meta_space()
        wait(bar)
        type_text("orcamento")
        press(ENTER)    # antes de a resposta chegar
        check("Enter antes da resposta abre a pasta assim que ela chega, no programa de pastas padrão",
              bool(wait(lambda: titled("Fine " + HOME + "/Documentos/Orçamento"))), [w["title"] for w in windows()])

        meta_space()
        wait(bar)
        type_text("script perigoso")
        wait(lambda: (w := bar()) and w["h"] > 100)
        press(ENTER)
        wait(lambda: not visible())
        spin(1)
        check("um script encontrado não é executado", not os.path.exists(ROOT + "/executado"))

        meta_space()
        wait(bar)
        type_text("xyzw")
        check("sem resultados, a barra avisa", wait(lambda: size(bar()) == (680, 134)), size(bar()))
        shot("4-nada")
        press(ESC)
        check("Esc fecha", wait(lambda: bar() is None))
        meta_space()
        wait(bar)
        spin(0.3)
        check("e limpa a pesquisa", size(bar()) == (680, 62), size(bar()))
        meta_space()
        check("Meta+Espaço de novo fecha", wait(lambda: bar() is None))

        meta_space()
        window = wait(bar)
        behind = titled("Fundo")
        device("move", behind["x"] + 20, behind["y"] + behind["h"] - 20, "click")
        check("clicar em outra janela fecha", wait(lambda: bar() is None) and not visible())
        meta_space()
        wait(bar)
        spin(0.4)
        device("move", 20, 740, "click")
        check("clicar na área de trabalho fecha", wait(lambda: bar() is None) and not visible())
        check("sem deixar superfícies para trás", not [w for w in windows() if w["pid"] == scout.pid])

        meta_space()
        window = wait(bar)
        type_text("zangao")
        window = wait(lambda: (w := bar()) and w["h"] > 100 and w)
        old = titled("Janela Zangao")
        if old:
            os.kill(old["pid"], signal.SIGTERM)
            wait(lambda: not titled("Janela Zangao"))
        device("move", window["x"] + 200, window["y"] + 62 + 30, "click")
        check("clicar num resultado abre", bool(wait(lambda: titled("Janela Zangao"))))

        device("key", META)
        check("a tecla Meta sozinha continua com o lançador", bool(wait(lambda: launcher)))
        check("e não abre o Scout", bar() is None)

        # ---------- Instância única e D-Bus ----------
        pid = scout.pid
        check("uma segunda instância sai sem erro", subprocess.call([SCOUT, "--background"], timeout=10) == 0)
        check("scout --toggle fala com a que já existe", subprocess.call([SCOUT, "--toggle"], timeout=10) == 0 and wait(bar))
        check("continua uma só", int(dbus.Interface(bus.get_object("org.freedesktop.DBus", "/"), "org.freedesktop.DBus")
                                     .GetConnectionUnixProcessID("org.perspicioos.Scout")) == pid)
        subprocess.call([SCOUT, "--hide"], timeout=10)
        check("scout --hide fecha", wait(lambda: bar() is None))
        subprocess.call([SCOUT, "--search", "zebra"], timeout=10)
        check("scout --search abre já com resultados", wait(lambda: (w := bar()) and w["h"] > 100), size(bar()))
        press(ESC)
        wait(lambda: bar() is None)

        # ---------- Aplicativo instalado durante o uso ----------
        entry("teste.novo", "Quokka", f"{TOOL} window teste.novo 'Janela Nova'", RIGHTS)
        subprocess.call(["kbuildsycoca6"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        spin(1)
        meta_space()
        wait(bar)
        type_text("quokka")
        press(ENTER)
        check("um aplicativo recém-instalado aparece sem reiniciar", bool(wait(lambda: titled("Janela Nova"))))
        with open(ROOT + "/scout.log") as file:
            problems = [line for line in file if ".qml" in line or "rror" in line or "arning" in line]
        check("nenhum aviso do QML", not problems, "".join(problems[:5]))
    finally:
        close()


def medidas():
    """Tempo de abertura e de resposta, memória e CPU. Rode sozinha, com o computador parado."""
    desktop("--width", 1366, "--height", 768)
    try:
        spin(2)
        print(f"medida: memória PSS em segundo plano, antes do primeiro uso: {memory(scout.pid):.1f} MiB")
        os.truncate(ROOT + "/scout.log", 0)
        meta_space()
        wait(bar)
        spin(0.5)
        print(f"medida: primeira abertura da sessão até o primeiro quadro: {bench('quadro')[0]:.1f} ms")
        os.truncate(ROOT + "/scout.log", 0)
        type_text("z")
        spin(0.3)
        print(f"medida: primeira tecla da sessão até o quadro com resultados: {bench('quadro')[0]:.1f} ms")
        press(ESC)
        wait(lambda: bar() is None)
        os.truncate(ROOT + "/scout.log", 0)
        for _ in range(10):
            meta_space()
            wait(bar)
            spin(0.2)
            press(ESC)
            wait(lambda: bar() is None)
        frames = sorted(bench("quadro"))
        print(f"medida: abertura aquecida até o primeiro quadro, 10 vezes: mediana {frames[len(frames) // 2]:.1f} ms, máxima {frames[-1]:.1f} ms")
        os.truncate(ROOT + "/scout.log", 0)
        meta_space()
        wait(bar)
        spin(0.3)
        os.truncate(ROOT + "/scout.log", 0)
        for text in ("ze", "za", "fi", "ma", "ed"):
            type_text(text)
            spin(0.3)
            for _ in text:
                press(14)
            spin(0.2)
        values, frames = sorted(bench("aplicativos")), sorted(bench("quadro"))
        print(f"medida: pesquisa de aplicativos: mediana {values[len(values) // 2]:.2f} ms, máxima {values[-1]:.2f} ms")
        print(f"medida: tecla até o quadro com resultados: mediana {frames[len(frames) // 2]:.1f} ms, máxima {frames[-1]:.1f} ms")
        print(f"medida: memória PSS com a barra aberta: {memory(scout.pid):.1f} MiB")
        press(ESC)
        spin(9)
        print(f"medida: memória PSS em repouso, depois do uso: {memory(scout.pid):.1f} MiB")
        before = ticks(scout.pid)
        spin(10)
        used = ticks(scout.pid) - before
        print(f"medida: CPU em repouso: {used * 1000 / os.sysconf('SC_CLK_TCK') / 10:.1f} ms por segundo")
        check("sem uso de CPU em repouso", used <= 1, used)

    finally:
        close()


def regras():
    """Configuração, mudanças nos arquivos durante o uso e leitura parcial."""
    write(os.environ["XDG_CONFIG_HOME"] + "/scout/scout.conf", f"[Files]\nExclude=~/Privado\nInclude={ROOT}/disco\n")
    write(HOME + "/Privado/quimera.txt")
    write(ROOT + "/disco/fenix no disco.txt")
    os.makedirs(HOME + "/Documentos/copia")
    desktop("--width", 1366, "--height", 768)

    def height(text):
        """Abre a barra, pesquisa e devolve a altura em que ela para."""
        meta_space()
        wait(bar)
        type_text(text)
        spin(0.8)
        return size(bar())[1]

    def leave():
        press(ESC)
        wait(lambda: bar() is None)

    one, nothing = 62 + 54 + 13, 62 + 72
    try:
        check("uma pasta excluída não aparece", height("quimera") == nothing, size(bar()))
        leave()
        check("uma pasta acrescentada é pesquisada", height("fenix") == one, size(bar()))
        leave()
        write(HOME + "/Documentos/grifo.txt")
        check("um arquivo recém-criado aparece", height("grifo") == one, size(bar()))
        leave()
        os.rename(HOME + "/Documentos/grifo.txt", HOME + "/Documentos/copia/hidra.txt")
        check("renomeado e movido, o nome antigo some", height("grifo") == nothing, size(bar()))
        leave()
        check("e o novo aparece", height("hidra") == one, size(bar()))
        os.remove(HOME + "/Documentos/copia/hidra.txt")
        press(ENTER)
        spin(0.7)
        check("apagado com a barra aberta, não abre nada", not titled("hidra") and bar() is None, [w["title"] for w in windows()])
        check("e some da busca", height("hidra") == nothing, size(bar()))
        leave()
        write(os.environ["XDG_CONFIG_HOME"] + "/scout/scout.conf", "[Files]\n")
        check("a configuração nova vale sem reiniciar", height("quimera") == one, size(bar()))
        leave()
        write(HOME + "/1/2/3/4/5/6/7/8/9/10/11/unicornio.txt")
        height("unicornio")
        shot("9-parcial-vazio")
        leave()
        height("relatorio")
        shot("10-parcial")
        leave()
        with open(ROOT + "/scout.log") as file:
            problems = [line for line in file if ".qml" in line or "rror" in line or "arning" in line]
        check("nenhum aviso do QML", not problems, "".join(problems[:5]))
    finally:
        close()


def ciclos():
    """100 vezes abrir, pesquisar e fechar, com arquivos mudando. Rode sozinha, com o computador parado."""
    total = 100
    for folder in range(400):    # uma pasta pessoal de tamanho comum: 400 pastas, 20 mil arquivos
        for item in range(50):
            write(f"{HOME}/Documentos/Pasta {folder % 20}/{folder}/Arquivo {folder * 50 + item}.txt")
    desktop("--width", 1366, "--height", 768)
    try:
        spin(1)
        print(f"medida: antes do primeiro uso: {memory(scout.pid):.1f} MiB PSS")
        # Altura final da barra: uma linha (129) ou a lista cheia (560). "fresco" acabou de ser criado.
        words = (("fresco", 129), ("relatorio", 129), ("arquivo", 560), ("pasta", 560), ("orcamento", 129),
                 ("1250*3", 129), ("fuso horario", 129 if shutil.which("pconfig") else 134))
        missed, began = [], time.monotonic()
        busy = ticks(scout.pid)
        for cycle in range(1, total + 1):
            fresh = f"{HOME}/Documentos/Pasta {cycle % 20}/fresco.txt"
            write(fresh)
            meta_space()
            wait(bar)
            word, height = words[cycle % len(words)]
            type_text(word)
            if not wait(lambda: size(bar()) == (680, height), 1.5):
                missed.append((cycle, word, size(bar())))
            spin(0.1)
            if cycle % 20 == 0:
                now = ticks(scout.pid)
                print(f"medida: ciclo {cycle:3}, barra aberta: {memory(scout.pid):.1f} MiB PSS, "
                      f"{(now - busy) * 1000 / os.sysconf('SC_CLK_TCK') / 20:.0f} ms de CPU por ciclo")
                busy = now
            press(ESC)
            wait(lambda: bar() is None)
            os.remove(fresh)
        print(f"medida: {total} ciclos em {time.monotonic() - began:.0f} s")
        check("todos os ciclos mostraram resultados", not missed, missed)
        spin(9)
        rest = memory(scout.pid)
        print(f"medida: em repouso, depois dos {total} ciclos: {rest:.1f} MiB PSS")
        before = ticks(scout.pid)
        spin(8)
        used = ticks(scout.pid) - before
        print(f"medida: CPU em repouso: {used * 1000 / os.sysconf('SC_CLK_TCK') / 8:.1f} ms por segundo")
        check("sem uso de CPU em repouso", used <= 1, used)
        check("memória em repouso até 30 MiB", rest <= 30, rest)
        with open(f"/proc/{scout.pid}/status") as file:
            print("medida: linhas de execução em repouso:", re.search(r"Threads:\s+(\d+)", file.read()).group(1))
        print("medida: descritores abertos em repouso:", len(os.listdir(f"/proc/{scout.pid}/fd")))
    finally:
        close()


def atalhos():
    """A tecla escolhida pela pessoa e a de outro programa são respeitadas."""
    desktop("--width", 1366, "--height", 768)
    try:
        accel = dbus.Interface(bus.get_object("org.kde.kglobalaccel", "/kglobalaccel"), "org.kde.KGlobalAccel")
        action = dbus.Array(["scout", "toggle", "Scout", "Abrir ou fechar o Scout"], signature="s")
        qt_f9 = 0x01000038
        accel.setForeignShortcut(action, dbus.Array([qt_f9], signature="i"))
        spin(0.5)
        stop(scout)
        start_scout()
        press(F9)
        check("a tecla personalizada vale depois de reiniciar", bool(wait(bar)))
        press(ESC)
        wait(lambda: bar() is None)
        meta_space()
        spin(1)
        check("e Meta+Espaço não volta por conta própria", bar() is None)
    finally:
        close()

    os.remove(os.environ["XDG_CONFIG_HOME"] + "/kglobalshortcutsrc")
    used = []
    desktop("--width", 1366, "--height", 768, before=lambda: used.append(grab_key("outro", "abrir", 0x10000020)))
    try:
        meta_space()
        check("Meta+Espaço de outro programa não é tomado", bool(wait(lambda: used[0])) and bar() is None, used)
    finally:
        close()


def monitores():
    """Dois monitores e escala fracionária."""
    write(os.environ["XDG_CONFIG_HOME"] + "/kwinrc", "[Windows]\nActiveMouseScreen=true\n")
    desktop("--width", 1920, "--height", 1080, "--output-count", 2)
    try:
        # O KWin virtual ignora --scale com configuração nova; o kscreen-doctor muda as telas como as configurações do KDE
        subprocess.call(["kscreen-doctor", "output.Virtual-0.scale.1.5", "output.Virtual-1.scale.1", "output.Virtual-0.position.0,0",
                         "output.Virtual-1.position.1280,0"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        spin(1)
        for output, x, center, scale in (("Virtual-0", 300, 640, 150), ("Virtual-1", 1280 + 300, 1280 + 960, 100), ("Virtual-0", 300, 640, 150)):
            device("move", x, 600)
            spin(0.3)
            meta_space()
            window = wait(bar)
            check(f"abre no monitor do mouse ({output}), centralizada, com escala de {scale}%", window and size(window) == (680, 62)
                  and window["output"] == output and abs(window["x"] + 340 - center) <= 1, window)
            type_text("zebra")
            wait(lambda: (w := bar()) and w["h"] > 100)
            shot(f"5-monitor-{output}")
            press(ESC)
            wait(lambda: bar() is None)
    finally:
        close()


def command(program):
    """Argumentos dos processos de um programa abertos neste teste."""
    found = []
    for pid in filter(str.isdigit, os.listdir("/proc")):
        try:
            with open(f"/proc/{pid}/environ", "rb") as file:
                mine = f"SCOUT_TEST_ROOT={ROOT}".encode() in file.read().split(b"\0")
            with open(f"/proc/{pid}/cmdline", "rb") as file:
                line = file.read().decode().split("\0")[:-1]
        except OSError:
            continue
        if mine and line and os.path.basename(line[0]) == program:
            found.append((int(pid), line[1:]))
    return found


def integracoes():
    """Calculadora, PConfig, PCalc e os atalhos de produtividade."""
    if options.pcalc:
        entry("pcalc", "PCalc", os.path.abspath(options.pcalc), "Icon=pcalc\nX-Perspicio-OpenExpression=true\n")
        subprocess.call(["kbuildsycoca6"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    desktop("--width", 1366, "--height", 768)
    try:
        start(TOOL, "window", "fundo", "Fundo")
        wait(lambda: titled("Fundo"))
        # ---------- Calculadora ----------
        search("1250*3")
        check("uma conta mostra um resultado", wait(lambda: size(bar()) == (680, 62 + 54 + 13)), size(bar()))
        spin(0.4)
        shot("12-conta")
        check("sem abrir a PCalc", not command("pcalc"))
        press(ENTER)
        check("Enter fecha a barra", wait(lambda: bar() is None))
        check("e o resultado está na área de transferência", clipboard() == "3750", clipboard())
        search("15%")
        type_text(" de 200")
        press(ENTER)
        wait(lambda: bar() is None)
        check("porcentagem por extenso", clipboard() == "30", clipboard())
        search("10/0")
        spin(0.4)
        shot("13-divisao-por-zero")
        press(ENTER)
        spin(0.5)
        check("divisão por zero: avisa, e Enter não faz nada", bar() is not None and visible())
        control(KEY_L)
        type_text("@")
        spin(0.4)
        shot("13-filtros")
        control(KEY_L)
        type_text("2+2")
        press(ENTER)
        wait(lambda: bar() is None)
        check("Ctrl+L troca a pesquisa inteira", clipboard() == "4", clipboard())
        if options.pcalc:
            search("(10+5)*3")
            shot("14-conta-pcalc")
            device("down", CTRL, "key", ENTER, "up", CTRL)
            check("Ctrl+Enter abre a conta na PCalc", wait(lambda: command("pcalc")) and command("pcalc")[0][1] == ["--expression=(10+5)*3"], command("pcalc"))
            check("e fecha a barra", wait(lambda: bar() is None))
            wait(lambda: titled("PCalc"))
            spin(1)
            shot("15-pcalc")
            for pid, _ in command("pcalc"):
                os.kill(pid, signal.SIGTERM)
        # ---------- Arquivos ----------
        search("relatorio")
        spin(0.4)
        shot("16-dicas")
        control(KEY_C)
        spin(0.3)
        check("Ctrl+C mantém a barra aberta", visible())
        shot("17-copiado")
        press(ESC)
        wait(lambda: bar() is None)
        check("e copia o caminho do arquivo", clipboard() == HOME + "/Documentos/Relatório Anual.txt", clipboard())
        search("relatorio")
        spin(0.3)
        device("down", CTRL, "key", ENTER, "up", CTRL)
        check("Ctrl+Enter abre a pasta do arquivo, no programa de pastas padrão", bool(wait(lambda: titled("Fine " + HOME + "/Documentos"))),
              [w["title"] for w in windows()])
        check("e fecha a barra", wait(lambda: bar() is None))
        # ---------- PConfig ----------
        if shutil.which("pconfig"):
            search("bluetooth")
            spin(0.4)
            shot("18-configuracao")
            press(ENTER)
            check("uma configuração abre a seção dela no PConfig", wait(lambda: command("pconfig")) and command("pconfig")[0][1] == ["bluetooth"],
                  command("pconfig"))
            window = wait(lambda: next((w for w in windows() if w["app"] == "pconfig"), None), 10)
            check("a janela do PConfig aparece com o foco", window and wait(lambda: any(w["app"] == "pconfig" and w["active"] for w in windows())), window)
            spin(1.5)
            shot("19-pconfig-bluetooth")
            search("resolucao")
            press(ENTER)
            wait(lambda: bar() is None)
            spin(2)
            shot("20-pconfig-tela")
            check("com o PConfig já aberto, a mesma janela muda de seção", len(command("pconfig")) == 1
                  and len([w for w in windows() if w["app"] == "pconfig"]) == 1, command("pconfig"))
            for pid, _ in command("pconfig"):
                os.kill(pid, signal.SIGTERM)
        with open(ROOT + "/scout.log") as file:
            problems = [line for line in file if ".qml" in line or "rror" in line or "arning" in line]
        check("nenhum aviso do QML", not problems, "".join(problems[:5]))
    finally:
        close()


def close_programs(*programs):
    for program in programs:
        for pid, _ in command(program):
            os.kill(pid, signal.SIGTERM)
    wait(lambda: not any(command(program) for program in programs))


def native_apps():
    """Fine, Pulse e PStore de verdade: os instalados ou, com --apps, os dessa pasta."""
    os.remove(APPS + "/fine.desktop")
    if options.apps:
        for app, extra in (("fine", "MimeType=inode/directory;\nX-Perspicio-SelectFile=true\n"), ("pulse", "X-Perspicio-ShowProcess=true\n"),
                           ("pstore", "X-Perspicio-ShowApp=true\n")):
            entry(app, app, f"{options.apps}/{app}/{app}", f"Icon={app}\n" + extra)
    subprocess.call(["kbuildsycoca6"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def declares(app, capability):
    """O aplicativo em uso neste teste declara a capacidade? Os instalados podem ser de antes dela."""
    if options.apps:
        return True
    with open(f"/usr/share/applications/{app}.desktop") as file:
        return f"X-Perspicio-{capability}=true" in file.read()


def filtros():
    """Filtros, locais, terminal, processos e loja, com os aplicativos nativos que houver."""
    have = {app: bool(shutil.which(app)) or bool(options.apps and app != "vox") for app in ("fine", "pulse", "pstore", "vox")}
    strange = "Obra $(touch x) 'nº 1' %f"
    write(os.environ["XDG_CONFIG_HOME"] + "/user-dirs.dirs", 'XDG_DOCUMENTS_DIR="$HOME/Documentos"\nXDG_DOWNLOAD_DIR="$HOME/Downloads"\nXDG_PICTURES_DIR="$HOME/Imagens"\n')
    os.makedirs(HOME + "/Downloads")
    write(f"{HOME}/Documentos/{strange}/contrato final.txt")
    for number in range(60):
        write(f"{HOME}/Documentos/{strange}/anexo {number:02}.txt")
    write(os.environ["XDG_CONFIG_HOME"] + "/Perspicio/Fine.conf", f"[favorites]\npaths={HOME}/Documentos/Or\\xe7\\x61mento\n")
    native_apps()
    desktop("--width", 1366, "--height", 768)
    one, nothing = 62 + 54 + 13, 62 + 72

    def leave():
        press(ESC)
        wait(lambda: bar() is None)

    def look(text, label=None, pause=0.8):
        meta_space()
        wait(bar)
        type_text(text)
        spin(pause)
        if label:
            shot(label)
        return size(bar())[1]

    try:
        # ---------- Escolher um filtro ----------
        tall = look("@", "21-filtros")
        check("só @ mostra os filtros", tall > 62 + 5 * 54, tall)
        press(DOWN)
        press(DOWN)
        press(ENTER)
        spin(0.5)
        check("escolher um filtro mantém a barra aberta", visible() and bar())
        shot("22-filtro-escolhido")
        type_text("contrato")
        spin(0.6)
        check("e o campo fica pronto para digitar", size(bar())[1] == nothing, size(bar()))
        control(30)
        control(KEY_C)
        spin(0.3)
        leave()
        check("com o texto do filtro completo", clipboard() in ("@processos contrato", "@pastas contrato"), clipboard())
        check("@arquivos encontra só o arquivo", look("@arquivos contrato") == one, size(bar()))
        leave()
        check("@pastas encontra só a pasta", look("@pastas obra") == one, size(bar()))
        leave()
        check("um e-mail é uma pesquisa comum", look("ana@loja.com") == nothing, size(bar()))
        leave()
        check("@calc faz a conta", look("@calc 1250*3") == one)
        press(ENTER)
        wait(lambda: bar() is None)
        check("e copia o resultado", clipboard() == "3750", clipboard())
        check("@apps não mostra arquivos", look("@apps relatorio") == nothing, size(bar()))
        leave()
        # ---------- Locais ----------
        look("@locais", "23-locais")
        leave()
        if have["fine"]:
            check("@locais encontra Downloads", look("@locais downloads") == one, size(bar()))
            press(ENTER)
            check("e Enter abre no Fine", wait(lambda: command("fine")) and command("fine")[0][1] == [HOME + "/Downloads"], command("fine"))
            wait(lambda: bar() is None)
            close_programs("fine")
            look("contrato")
            device("down", CTRL, "key", ENTER, "up", CTRL)
            path = f"{HOME}/Documentos/{strange}"
            expected = [f"--select={path}/contrato final.txt"] if declares("fine", "SelectFile") else [path]
            check("Ctrl+Enter mostra o arquivo no Fine", wait(lambda: command("fine")) and command("fine")[0][1] == expected, command("fine"))
            wait(lambda: next((w for w in windows() if w["app"] == "fine"), None), 10)
            spin(1.5)
            shot("24-fine")
            close_programs("fine")
        # ---------- Terminal ----------
        if have["vox"]:
            def shell_folder():
                """A pasta do interpretador que o Vox abriu, pelo sistema."""
                for pid, _ in command("vox"):
                    for task in os.listdir(f"/proc/{pid}/task"):
                        with open(f"/proc/{pid}/task/{task}/children") as file:
                            for child in file.read().split():
                                return os.readlink(f"/proc/{child}/cwd")
                return None

            look("@terminal", "25-terminal")
            leave()
            check("@terminal encontra pastas", look("@terminal obra") == one, size(bar()))
            press(ENTER)
            check("Enter abre o Vox com um argumento só", wait(lambda: command("vox")) and command("vox")[0][1] == [f"--working-directory={path}"], command("vox"))
            check("e o terminal está na pasta, com espaços e símbolos", wait(lambda: shell_folder() == path, 10), shell_folder())
            wait(lambda: next((w for w in windows() if w["app"] == "vox"), None), 10)
            spin(1)
            shot("26-vox")
            check("nada do nome da pasta foi executado", not os.path.exists(path + "/x") and not os.path.exists(HOME + "/x"))
            close_programs("vox")
            look("relatorio")
            device("down", CTRL, "down", SHIFT, "key", ENTER, "up", SHIFT, "up", CTRL)
            check("Ctrl+Shift+Enter abre o Vox na pasta do arquivo", wait(lambda: shell_folder() == HOME + "/Documentos", 10), command("vox"))
            check("e fecha a barra", wait(lambda: bar() is None))
            close_programs("vox")
        # ---------- Processos ----------
        if have["pulse"]:
            check("@processos encontra o próprio Scout", look("@processos scout", "27-processos", 1.4) >= one, size(bar()))
            leave()
            victim = start("sleep", "100")
            check("e um processo pelo número", look(f"@processos {victim.pid}", None, 1.2) == one, size(bar()))
            press(ENTER)
            expected = [f"--process={victim.pid}"] if declares("pulse", "ShowProcess") else []
            check("Enter abre o Pulse", wait(lambda: command("pulse")) and command("pulse")[0][1] == expected, command("pulse"))
            wait(lambda: next((w for w in windows() if w["app"] == "pulse"), None), 10)
            spin(3.5)
            shot("28-pulse")
            close_programs("pulse")
            look(f"@processos {victim.pid}", None, 1.2)
            stop(victim)
            press(ENTER)
            spin(0.7)
            check("um processo que terminou não abre nada", not command("pulse"), command("pulse"))
            if bar():
                leave()
        # ---------- Loja ----------
        if have["pstore"]:
            check("sem o catálogo, a loja explica", look("@loja blender", "29-loja-sem-catalogo") == one, size(bar()))
            press(ENTER)
            check("e Enter abre a PStore", wait(lambda: command("pstore")) and command("pstore")[0][1] == [], command("pstore"))
            catalog = os.environ["XDG_CACHE_HOME"] + "/Perspicio/PStore/catalog.db"
            check("que cria o catálogo", wait(lambda: os.path.exists(catalog) and os.path.getsize(catalog), 40))
            spin(1)
            close_programs("pstore")
            changed = os.stat(catalog).st_mtime_ns
            found = look("@loja blender", "30-loja") >= one
            check("com o catálogo, @loja encontra o aplicativo", found, size(bar()))
            press(ENTER)
            expected = ["--app=org.blender.blender"] if declares("pstore", "ShowApp") else []
            check("Enter abre a PStore no aplicativo" if expected else "Enter abre a PStore", wait(lambda: command("pstore"))
                  and (command("pstore")[0][1] == expected or expected and command("pstore")[0][1] and command("pstore")[0][1][0].startswith("--app=")), command("pstore"))
            wait(lambda: next((w for w in windows() if w["app"] == "pstore"), None), 10)
            spin(3)
            shot("31-pstore")
            if options.apps:
                look("@loja inkscape")
                press(ENTER)
                wait(lambda: bar() is None)
                spin(2)
                shot("32-pstore-ja-aberta")
                check("com a PStore aberta, a mesma janela muda", len(command("pstore")) == 1 and len([w for w in windows() if w["app"] == "pstore"]) == 1, command("pstore"))
            close_programs("pstore")
            print("catálogo alterado pela PStore depois de criado:", os.stat(catalog).st_mtime_ns != changed)
            check("uma pesquisa comum não consulta a loja", look("inkscape", "33-oferta-da-loja") == nothing, size(bar()))
            press(ENTER)
            spin(0.8)
            check("mas Enter leva a pesquisa para lá", visible() and size(bar())[1] >= one, size(bar()))
            shot("34-oferta-aceita")
            leave()
        with open(ROOT + "/scout.log") as file:
            # Os programas abertos escrevem no mesmo registro; as mensagens deles não contam
            problems = [line for line in file if not re.search(r"qml/(PStore|Pulse|Fine|fine)/", line) and (".qml" in line or "rror" in line or "arning" in line)]
        check("nenhum aviso do QML", not problems, "".join(problems[:5]))
    finally:
        close_programs("fine", "vox", "pulse", "pstore")
        close()


def todos():
    """O mesmo que "alternado", mais os provedores da 0.4.0, com a leitura de textos autorizada."""
    stamp = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    write(os.environ["XDG_DATA_HOME"] + "/recently-used.xbel", '<?xml version="1.0"?><xbel version="1.0">' + "".join(
        f'<bookmark href="file://{HOME}/Documentos/Pasta%200/0/Arquivo%20{n}.txt" modified="{stamp}"/>' for n in range(50)) + "</xbel>")
    write(os.environ["XDG_CONFIG_HOME"] + "/scout/scout.conf", "[Content]\nReadTextFiles=true\n")
    write(HOME + "/Documentos/ata.md", "o planejamento da reunião\n")
    entry("scout", "Scout", SCOUT, "NoDisplay=true\nX-KDE-Wayland-Interfaces=org_kde_plasma_window_management\n")
    alternado(["@janelas", "@recentes", "@conteudo planejamento", "@documentos arquivo", "@codigo script", "@imagens praia", "@converter 10 km em m", "3 kg em g"])


def aberturas():
    """500 vezes abrir e fechar. Rode sozinha, com o computador parado."""
    desktop("--width", 1366, "--height", 768)
    try:
        spin(1)
        os.truncate(ROOT + "/scout.log", 0)
        busy = ticks(scout.pid)
        for cycle in range(1, 501):
            meta_space()
            if not wait(visible, 3):
                failures.append(f"abertura {cycle}")
            spin(0.03)
            press(ESC)
            wait(lambda: not visible(), 3)
            if cycle in (50, 500):
                spin(9)
                print(f"medida: em repouso, depois de {cycle} aberturas: {memory(scout.pid):.1f} MiB PSS, {len(os.listdir(f'/proc/{scout.pid}/fd'))} descritores")
        frames = sorted(bench("quadro"))
        print(f"medida: {len(frames)} aberturas até o primeiro quadro: mediana {frames[len(frames) // 2]:.1f} ms, 95% até {frames[int(len(frames) * .95)]:.1f} ms, máxima {frames[-1]:.1f} ms")
        print(f"medida: CPU por abertura e fechamento: {(ticks(scout.pid) - busy) * 1000 / os.sysconf('SC_CLK_TCK') / 500:.1f} ms")
        check("500 aberturas sem falha", not failures and visible() is False, failures)
    finally:
        close()


def alternado(extra=()):
    """100 ciclos alternando os filtros e provedores. Rode sozinha, com o computador parado."""
    total = 100
    for folder in range(400):
        for item in range(50):
            write(f"{HOME}/Documentos/Pasta {folder % 20}/{folder}/Arquivo {folder * 50 + item}.txt")
    native_apps()
    catalog = os.environ["XDG_CACHE_HOME"] + "/Perspicio/PStore/catalog.db"
    if os.path.exists("/usr/libexec/pstore-backend"):
        os.makedirs(os.path.dirname(catalog))
        subprocess.call(["/usr/libexec/pstore-backend", "index", catalog, "pt_BR"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    desktop("--width", 1366, "--height", 768)
    words = ["zebra", "@apps z", "arquivo", "@arquivos arquivo", "@pastas pasta", "@locais", "1250*3", "@calc 7*8", "@"]
    words += ["@config som"] if shutil.which("pconfig") else []
    words += ["@terminal pasta"] if shutil.which("vox") else []
    words += ["@processos scout", "@processos"] if shutil.which("pulse") else []
    words += ["@loja editor", "@loja blender"] if os.path.exists(catalog) else []
    words += list(extra)
    window = start(TOOL, "window", "teste.zangao", "Colmeia")
    try:
        spin(1)
        print("medida: catálogo da loja neste teste:", f"{os.path.getsize(catalog) / 1048576:.1f} MiB" if os.path.exists(catalog) else "ausente")
        print(f"medida: antes do primeiro uso: {memory(scout.pid):.1f} MiB PSS")
        missed, busy = [], ticks(scout.pid)
        for cycle in range(1, total + 1):
            meta_space()
            wait(bar)
            word = words[cycle % len(words)]
            type_text(word)
            if not wait(lambda: (w := bar()) and w["h"] >= 62 + 54 + 13 and w["h"] != 62 + 72, 1.5):
                missed.append((cycle, word, size(bar())))
            spin(0.1)
            if cycle % 20 == 0:
                now = ticks(scout.pid)
                print(f"medida: ciclo {cycle:3}, barra aberta: {memory(scout.pid):.1f} MiB PSS, "
                      f"{(now - busy) * 1000 / os.sysconf('SC_CLK_TCK') / 20:.0f} ms de CPU por ciclo")
                busy = now
            press(ESC)
            wait(lambda: bar() is None)
        check("todos os ciclos mostraram resultados", not missed, missed)
        spin(9)
        print(f"medida: em repouso, depois dos {total} ciclos: {memory(scout.pid):.1f} MiB PSS")
        before = ticks(scout.pid)
        spin(8)
        used = ticks(scout.pid) - before
        print(f"medida: CPU em repouso: {used * 1000 / os.sysconf('SC_CLK_TCK') / 8:.1f} ms por segundo")
        check("sem uso de CPU em repouso", used <= 1, used)
        with open(f"/proc/{scout.pid}/maps") as file:
            mapped = file.read()
        check("o catálogo da loja não fica aberto em repouso", not any("catalog.db" in os.readlink(f"/proc/{scout.pid}/fd/{fd}")
              for fd in os.listdir(f"/proc/{scout.pid}/fd") if os.path.lexists(f"/proc/{scout.pid}/fd/{fd}")))
        parts_ = {}
        with open(f"/proc/{scout.pid}/smaps") as file:
            for line in file:
                if re.match(r"[0-9a-f]+-", line):
                    where = line.split(None, 5)[5].strip() if len(line.split(None, 5)) > 5 else "(anônima)"
                elif line.startswith("Pss:"):
                    parts_[where] = parts_.get(where, 0) + int(line.split()[1])
        print("medida: onde está a memória em repouso:", ", ".join(f"{os.path.basename(k)} {v / 1024:.1f}" for k, v in sorted(parts_.items(), key=lambda i: -i[1])[:14]))
        print("medida: plugin de conteúdo carregado:", "scout-content" in mapped)
        print("medida: SQLite carregado depois de usar a loja:", "libsqlite3" in mapped)
        with open(f"/proc/{scout.pid}/status") as file:
            print("medida: linhas de execução em repouso:", re.search(r"Threads:\s+(\d+)", file.read()).group(1))
        print("medida: descritores abertos em repouso:", len(os.listdir(f"/proc/{scout.pid}/fd")))
    finally:
        stop(window)
        close()


def leave():
    press(ESC)
    wait(lambda: bar() is None)


def look(text, label=None, pause=0.7):
    """Abre a barra, digita e espera; devolve a altura."""
    meta_space()
    wait(bar)
    type_text(text)
    spin(pause)
    if label:
        shot(label)
    return size(bar())[1] if bar() else 0


def rows(count):
    return 62 + 54 * count + 13


def janelas():
    """Janelas abertas, pelo protocolo do KWin."""
    desktop("--width", 1366, "--height", 768)
    programs = []
    try:
        for app, title in (("teste.zebra", "Listras um"), ("teste.zebra", "Listras dois"), ("teste.zangao", "Colmeia")):
            programs.append(start(TOOL, "window", app, title))
            wait(lambda: titled(title))
        check("sem a permissão do pacote, só um aviso", look("@janelas", "40-janelas-sem-permissao") == rows(1), size(bar()))
        press(ENTER)
        spin(0.3)
        check("e Enter não faz nada", visible())
        leave()
        entry("scout", "Scout", SCOUT, "NoDisplay=true\nX-KDE-Wayland-Interfaces=org_kde_plasma_window_management\n")
        subprocess.call(["kbuildsycoca6"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        kwin_script("""
            workspace.createDesktop(1, "Estudos");
            for (const w of workspace.windowList()) {
                if (w.caption.includes("Listras dois")) w.desktops = [workspace.desktops[1]];
                if (w.caption.includes("Colmeia")) w.minimized = true;
            }""" + REPORT % "1")
        spin(0.5)
        check("com a permissão, as três janelas, e não o Scout", look("@janelas", "41-janelas") == rows(3), size(bar()))
        leave()
        check("as duas janelas do mesmo aplicativo", look("@janelas zebra") == rows(2), size(bar()))
        leave()

        def activated(text, app, title, label):
            check(f"{label}: encontrada", look(text) == rows(1), size(bar()))
            press(ENTER)
            ok = wait(lambda: (w := titled(title)) and w["active"] and not w["minimized"])
            check(f"{label}: fica ativa", ok, windows())
            check(f"{label}: a barra fecha", wait(lambda: bar() is None))
            spin(1.2)
            check(f"{label}: e o foco não volta", titled(title)["active"], windows())

        activated("@janelas colmeia", "teste.zangao", "Colmeia", "minimizada")
        activated("@janelas dois", "teste.zebra", "Listras dois", "noutra área de trabalho")
        check("e o KWin foi para essa área", kwin_script(REPORT % "workspace.currentDesktop.name") == "Estudos", reports.last)
        activated("@janelas um", "teste.zebra", "Listras um", "de volta")
        # Fechada enquanto a lista está na tela
        look("@janelas colmeia")
        stop(programs[2])
        spin(0.4)
        press(ENTER)
        spin(0.5)
        check("uma janela fechada nesse meio-tempo não abre nada, e a barra fecha", not visible() and not titled("Colmeia") and len(windows()) == 2, windows())
        spin(1)
        connections = [os.readlink(f"/proc/{scout.pid}/fd/{fd}") for fd in os.listdir(f"/proc/{scout.pid}/fd") if os.path.lexists(f"/proc/{scout.pid}/fd/{fd}")]
        rest = len(connections)
        look("@janelas")
        during = len(os.listdir(f"/proc/{scout.pid}/fd"))
        leave()
        check("a conexão com o KWin só existe durante o uso", wait(lambda: len(os.listdir(f"/proc/{scout.pid}/fd")) <= rest, 5),
              (rest, during, len(os.listdir(f"/proc/{scout.pid}/fd"))))
    finally:
        for program in programs:
            if program.poll() is None:
                stop(program)
        close()


def novos():
    """Lista de filtros agrupada, tipos de arquivo, conversor e recentes."""
    from urllib.parse import quote
    for file in ("Relato.pdf", "Relato.png", "Relato.mp4", "Relato.mp3", "Relato.odt", "Relato.cpp", "Relato.txt"):
        write(f"{HOME}/Documentos/tipos/{file}", "x")
    write(HOME + "/Privado/segredo.txt", "x")
    write(os.environ["XDG_CONFIG_HOME"] + "/scout/scout.conf", "[Files]\nExclude=~/Privado\n")
    stamp = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - 1200))
    marks = "".join(f'<bookmark href="file://{quote(HOME + path)}" added="{stamp}" modified="{stamp}" visited="{stamp}"/>' for path in
                    ("/Documentos/Relatório Anual.txt", "/Documentos/tipos/Relato.pdf", "/Documentos/sumiu.txt", "/Privado/segredo.txt"))
    xbel = os.environ["XDG_DATA_HOME"] + "/recently-used.xbel"
    write(xbel, f'<?xml version="1.0"?><xbel version="1.0">{marks}<bookmark href="smb://servidor/a.txt" modified="{stamp}"/></xbel>')
    before = open(xbel).read()
    desktop("--width", 1366, "--height", 768)
    try:
        look("@", "43-filtros")
        for number in range(3):
            for _ in range(5):
                press(DOWN)
            shot(f"44-filtros-{number + 1}")
        leave()
        check("a lista de filtros aceita palavras", look("@fotos", "45-filtro-por-palavra") == rows(1), size(bar()))
        leave()
        for name_, count in (("pdf", 1), ("imagens", 1), ("videos", 1), ("musicas", 1), ("documentos", 4), ("codigo", 1), ("arquivos", 7)):
            height = look(f"@{name_} relato", f"46-{name_}" if name_ == "documentos" else None)
            check(f"@{name_} mostra só esse tipo", height == (rows(count) if name_ != "arquivos" else height) and height >= rows(1), (height, rows(count)))
            leave()
        look("10 km em m", "47-conversao")
        press(ENTER)
        wait(lambda: bar() is None)
        check("a conversão aparece na pesquisa comum e é copiada", clipboard() == "10000", clipboard())
        look("@converter 2,5 gb em mb", "48-converter")
        press(ENTER)
        wait(lambda: bar() is None)
        check("e com @converter", clipboard() == "2500", clipboard())
        check("uma frase com unidade não vira conversão", look("dez km em casa") == 62 + 72, size(bar()))
        leave()
        check("@recentes: só os que existem e são permitidos", look("@recentes", "49-recentes") == rows(2), size(bar()))
        leave()
        look("@recentes anual")
        press(ENTER)
        check("e Enter abre no programa padrão", bool(wait(lambda: titled("Relatório Anual.txt"))))
        wait(lambda: bar() is None)
        check("o registro de recentes não é alterado pelo Scout", open(xbel).read() == before)
        write(os.environ["XDG_CONFIG_HOME"] + "/kdeglobals", "[RecentDocuments]\nUseRecent=false\n")
        check("com o histórico desligado, um aviso", look("@recentes", "50-recentes-desligado") == rows(1), size(bar()))
        leave()
        with open(ROOT + "/scout.log") as file:
            problems = [line for line in file if ".qml" in line or "rror" in line or "arning" in line]
        check("nenhum aviso do QML", not problems, "".join(problems[:5]))
    finally:
        close()
        os.remove(os.environ["XDG_CONFIG_HOME"] + "/kdeglobals")


def conteudo():
    """Pesquisa dentro dos documentos, com o índice do Baloo de verdade."""
    folder = HOME + "/Documentos/Conteúdo"
    subprocess.check_call([sys.executable, os.path.dirname(os.path.abspath(__file__)) + "/documents.py", folder])
    write(HOME + "/Privado/nota.txt", "o planejamento secreto de textoplano")
    settings = os.environ["XDG_CONFIG_HOME"] + "/scout/scout.conf"
    write(settings, "[Files]\nExclude=~/Privado\n")
    defaults = "[Default Applications]\ninode/directory=fine.desktop\ntext/plain=teste.editor.desktop\n"
    if shutil.which("ppdf"):
        entry("ppdf", "PPDF", "/usr/bin/ppdf %F", "MimeType=application/pdf;\nX-Perspicio-OpenPage=true\n")
        defaults += "application/pdf=ppdf.desktop\n"
    if options.ptext:
        entry("ptext", "PText", f"{options.ptext} %F", "MimeType=text/plain;text/markdown;\nX-Perspicio-OpenLine=true\n")
        defaults = defaults.replace("teste.editor", "ptext") + "text/markdown=ptext.desktop\n"
    write(os.environ["XDG_CONFIG_HOME"] + "/mimeapps.list", defaults)
    subprocess.call(["kbuildsycoca6"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    desktop("--width", 1366, "--height", 768)
    indexer = None
    try:
        # ---------- Sem índice ----------
        check("sem o índice, só um aviso discreto", look("@conteudo textoplano", "51-conteudo-desligado", 1.2) == rows(1), size(bar()))
        press(ENTER)
        spin(0.3)
        check("e Enter não liga nada", visible() and not os.path.exists(os.environ["XDG_CONFIG_HOME"] + "/baloofilerc"))
        leave()
        write(settings, "[Files]\nExclude=~/Privado\n[Content]\nReadTextFiles=true\n")
        check("com a leitura direta autorizada, os textos, sem a pasta excluída", look("@conteudo textoplano", "52-conteudo-textos", 1.5) == rows(2), size(bar()))
        leave()
        check("inclusive o código-fonte", look("@conteudo cppzz", None, 1.5) == rows(2), size(bar()))
        leave()
        check("mas não os documentos", look("@conteudo docxzz", None, 1.5) == rows(1), size(bar()))
        leave()
        write(settings, "[Files]\nExclude=~/Privado\n")
        # ---------- Com o índice ----------
        write(os.environ["XDG_CONFIG_HOME"] + "/baloofilerc", "[Basic Settings]\nIndexing-Enabled=true\n[General]\nonly basic indexing=false\n")
        indexer = start(options.baloo, stderr=subprocess.DEVNULL)
        wait(lambda: bus.name_has_owner("org.kde.baloo"), 15)
        spin(16)
        for word in ("textoplano", "markdownzz", "csvzz", "docxzz", "xlsxzz", "pptxzz", "odtzz", "odszz", "odpzz", "pdfzz"):
            check(f"@conteudo encontra {word}", look(f"@conteudo {word}", "53-conteudo-" + word if word in ("docxzz", "pdfzz") else None, 1.2) == rows(1), size(bar()))
            leave()
        meta_space()
        wait(bar)
        type_text("@conteudo planejament")
        spin(1)
        leave()
        meta_space()
        wait(bar)
        began = time.monotonic()
        type_text("@conteudo planejament")
        wait(lambda: bar()["h"] > rows(7), 5)
        print(f"medida: da digitação à lista com o conteúdo de 10 documentos: {(time.monotonic() - began) * 1000:.0f} ms, com os 150 ms de espera")
        leave()
        height = look("@conteudo planejamento", "54-conteudo", 2.5)
        check("e uma palavra comum encontra todos", height == 62 + 54 * 9 + 13 or height > rows(7), height)
        leave()
        check("nada disso na pesquisa comum", look("textoplano") == 62 + 72, size(bar()))
        leave()
        print("índice sozinho, código-fonte:", look("@conteudo cppzz", None, 1.2) == rows(1) and "encontrado" or "não indexado")
        leave()
        write(settings, "[Files]\nExclude=~/Privado\n[Content]\nReadTextFiles=true\n")
        check("a leitura autorizada completa o índice com o código-fonte", look("@conteudo cppzz", None, 1.5) == rows(1), size(bar()))
        leave()
        # ---------- Abrir no lugar ----------
        if shutil.which("ppdf"):
            look("@conteudo pdfzz", None, 1.5)
            press(ENTER)
            check("o PDF abre na página do trecho", wait(lambda: command("ppdf")) and command("ppdf")[0][1] == ["--page=3", folder + "/manual.pdf"], command("ppdf"))
            wait(lambda: next((w for w in windows() if w["app"] == "ppdf"), None), 10)
            spin(2)
            shot("55-ppdf")
            close_programs("ppdf")
        if options.ptext:
            look("@conteudo textoplano", None, 1.5)
            press(ENTER)
            check("o texto abre na linha do trecho", wait(lambda: command("ptext")) and command("ptext")[0][1] == ["--line=51", folder + "/nota.txt"], command("ptext"))
            wait(lambda: next((w for w in windows() if w["app"] == "ptext"), None), 10)
            spin(2)
            shot("56-ptext")
            look("@conteudo markdownzz", None, 1.5)
            press(ENTER)
            wait(lambda: bar() is None)
            spin(1.5)
            shot("57-ptext-ja-aberto")
            check("com o PText aberto, a mesma janela", len(command("ptext")) == 1, command("ptext"))
            close_programs("ptext")
        # ---------- Removido depois da pesquisa ----------
        look("@conteudo csvzz", None, 1.2)
        os.remove(folder + "/nota.csv")
        press(ENTER)
        spin(0.6)
        check("um arquivo apagado nesse meio-tempo não abre nada", not titled("nota.csv") and not command("ptext"), windows())
    finally:
        if indexer:
            stop(indexer)
        close_programs("ppdf", "ptext")
        close()


def loja():
    """A loja com cada geração do catálogo e com o catálogo com problemas."""
    import sqlite3
    catalog = os.environ["XDG_CACHE_HOME"] + "/Perspicio/PStore/catalog.db"
    native_apps()
    desktop("--width", 1366, "--height", 768)
    try:
        for label, backend in (("catálogo da PStore instalada", "/usr/libexec/pstore-backend"), ("catálogo com o contrato público", options.backend)):
            if not backend or not os.path.exists(backend):
                continue
            shutil.rmtree(os.path.dirname(catalog), ignore_errors=True)
            os.makedirs(os.path.dirname(catalog))
            subprocess.check_call([backend, "index", catalog, "pt_BR"], stdout=subprocess.DEVNULL)
            with sqlite3.connect(catalog) as db:
                api = db.execute("SELECT value FROM meta WHERE key='api'").fetchone()
            print(f"{label}: api {api[0] if api else 'nenhuma, formato anterior ao contrato'}")
            if backend == options.backend:
                check(f"{label}: tem o contrato", api == ("1",))
            check(f"{label}: @loja encontra", look("@loja blender", "59-loja-" + ("nova" if api else "antiga")) >= rows(1), size(bar()))
            leave()
        shutil.copy(catalog, catalog + ".novo")    # a PStore também troca o arquivo inteiro
        with sqlite3.connect(catalog + ".novo") as db:
            db.execute("INSERT OR REPLACE INTO meta VALUES('api', '99')")
        os.replace(catalog + ".novo", catalog)
        check("uma versão futura do contrato não é interpretada", look("@loja blender", "60-loja-versao-futura") == rows(1), size(bar()))
        leave()
        write(catalog, "isto não é um banco de dados" * 100)
        check("um catálogo corrompido vira um aviso", look("@loja blender", "61-loja-corrompida") == rows(1), size(bar()))
        leave()
    finally:
        close()


def versoes():
    """Um aplicativo trocado de versão, e removido, com o Scout aberto."""
    if not options.apps or not shutil.which("fine"):
        return print("Precisa do Fine instalado e de --apps.")
    strange = HOME + "/Documentos/Obra $(touch x) 'nº 1' %f; & #1"
    write(f"{strange}/contrato, final = \"100%\".txt")
    old = "Icon=fine\nMimeType=inode/directory;\n"
    entry("fine", "Fine", "/usr/bin/fine %F", old)
    subprocess.call(["kbuildsycoca6"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    desktop("--width", 1366, "--height", 768)

    def folder(label, expected):
        look("contrato")
        device("down", CTRL, "key", ENTER, "up", CTRL)
        check(label, wait(lambda: command("fine")) and command("fine")[0][1] == [expected], command("fine"))
        wait(lambda: bar() is None)
        wait(lambda: next((w for w in windows() if w["app"] == "fine"), None), 10)
        close_programs("fine")
        spin(0.3)

    try:
        folder("sem a declaração, só a pasta", strange)
        entry("fine", "Fine", f"{options.apps}/fine/fine %F", old + "X-Perspicio-SelectFile=true\n")
        subprocess.call(["kbuildsycoca6"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        spin(1.5)
        folder("atualizado com o Scout aberto, o arquivo já selecionado", f"--select={strange}/contrato, final = \"100%\".txt")
        entry("fine", "Fine", "/usr/bin/fine %F", old)
        subprocess.call(["kbuildsycoca6"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        spin(1.5)
        folder("e de volta à versão antiga, só a pasta", strange)
        check("nada do nome foi executado", not os.path.exists(HOME + "/x") and not os.path.exists(strange + "/x"))
        # O programa sumiu, e só a entrada ficou
        entry("pulse", "Pulse", "/nao/existe/pulse", "X-Perspicio-ShowProcess=true\n")
        subprocess.call(["kbuildsycoca6"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        spin(1.5)
        without = look("@processos scout", "62-sem-pulse", 1.2)
        press(ENTER)
        spin(0.6)
        check("sem o Pulse, nada falha", without in (rows(1), 62 + 72) and not command("pulse"), without)
        if bar():
            leave()
    finally:
        close_programs("fine")
        close()


def vida():
    """Encerramento e atualização, com o atalho global."""
    global SCOUT
    original = options.build
    SCOUT = ROOT + "/instalado/scout"
    os.makedirs(os.path.dirname(SCOUT))
    shutil.copy2(original + "/scout", SCOUT)
    desktop("--width", 1366, "--height", 768)
    try:
        search("zebra")
        press(ESC)
        wait(lambda: bar() is None)
        shutil.copy2(original + "/scout", SCOUT + ".dpkg-new")
        os.rename(SCOUT + ".dpkg-new", SCOUT)
        fresh = os.stat(SCOUT).st_ino
        check("depois de atualizado, o Scout passa para o programa novo",
              wait(lambda: os.stat(f"/proc/{scout.pid}/exe").st_ino == fresh, 15))
        check("no mesmo processo", wait(lambda: bus.name_has_owner("org.perspicioos.Scout"), 10) and scout.poll() is None)
        spin(1.5)
        check("e Meta+Espaço continua valendo", bool(search("zebra")))
        code = subprocess.call([SCOUT, "--quit"], timeout=15)
        check("scout --quit encerra, com a barra aberta", code == 0 and wait(lambda: scout.poll() is not None, 1), code)
        meta_space()
        spin(2)
        check("e a tecla de atalho não o traz de volta", not bus.name_has_owner("org.perspicioos.Scout") and not command("scout"))

        check("abre de novo", start_scout())
        os.remove(SCOUT)
        check("desinstalado, sai sozinho", wait(lambda: scout.poll() is not None, 15))
    finally:
        SCOUT = original + "/scout"
        close()


def shell():
    """Junto com a Perspicio Shell instalada: papel de parede, tecla Meta e tema escuro."""
    scheme = "/usr/share/color-schemes/BreezeDark.colors"
    if os.path.exists(scheme):
        with open(scheme) as file:
            write(os.environ["XDG_CONFIG_HOME"] + "/kdeglobals", file.read() + "\n[Icons]\nTheme=breeze-dark\n")
    desktop("--width", 1366, "--height", 768)
    program = start("perspicio-shell", stderr=subprocess.DEVNULL)
    try:
        check("a Perspicio Shell abre", wait(lambda: bus.name_has_owner("org.perspicioos.Shell"), 15))
        spin(2)
        def launcher():
            return [w for w in windows() if w["pid"] == program.pid and w["active"] and w["w"] >= 1366]
        meta_space()
        window = wait(bar)
        check("Meta+Espaço abre o Scout, não o lançador", window and window["active"] and not launcher(), windows())
        shot("7-shell")
        type_text("co")
        wait(lambda: (w := bar()) and w["h"] > 100)
        shot("8-escuro")
        device("move", 300, 600, "click")
        check("clicar no papel de parede fecha", wait(lambda: bar() is None))
        device("key", META)
        check("Meta sozinha abre o lançador", bool(wait(launcher)) and bar() is None)
        device("key", META)
        check("e fecha", wait(lambda: not launcher()))
        device("key", META)
        wait(launcher)
        press(ESC)
        spin(0.5)
        if os.path.exists(options.build + "/scout-content.so"):    # 0.4.0 em diante
            entry("scout", "Scout", SCOUT, "NoDisplay=true\nX-KDE-Wayland-Interfaces=org_kde_plasma_window_management\n")
            subprocess.call(["kbuildsycoca6"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            window = start(TOOL, "window", "teste.zebra", "Listras")
            wait(lambda: titled("Listras"))
            check("@janelas não mostra a dock, a barra superior nem o papel de parede", look("@janelas", "9-janelas-com-a-shell") == rows(1), size(bar()))
            leave()
            stop(window)
            look("@", "10-filtros-com-a-shell")
            leave()
        device("key", META)
        wait(launcher)
        meta_space()
        check("com o lançador aberto, o Scout aparece por cima e recebe o foco", bool(wait(lambda: (w := bar()) and w["active"])))
        type_text("zebra")
        check("e a digitação vai para ele", wait(lambda: (w := bar()) and w["h"] > 100), size(bar()))
        press(ESC)
        wait(lambda: bar() is None)
    finally:
        stop(program)
        close()


def baloo():
    """Pesquisa pelo índice do Baloo."""
    write(os.environ["XDG_CONFIG_HOME"] + "/baloofilerc", "[Basic Settings]\nIndexing-Enabled=true\n[General]\nonly basic indexing=true\n")
    write(HOME + "/a/b/c/d/e/f/g/h/i/j/k/l/Fundão do poço.txt")
    write(HOME + "/a/b/c/d/e/f/g/h/i/j/k/l/Fossa/fossa abissal.txt")    # a leitura própria não desce tanto
    desktop("--width", 1366, "--height", 768)
    indexer = start(options.baloo, stderr=subprocess.DEVNULL)
    try:
        wait(lambda: bus.name_has_owner("org.kde.baloo"), 15)
        index = os.environ["XDG_DATA_HOME"] + "/baloo/index"
        check("o Baloo criou o índice", wait(lambda: os.path.exists(index), 20))
        spin(6)
        scheduler = dbus.Interface(bus.get_object("org.kde.baloo", "/scheduler"), "org.freedesktop.DBus.Properties")
        print("estado do indexador:", int(scheduler.Get("org.kde.baloo.scheduler", "state")))
        meta_space()
        wait(bar)
        type_text("fundao poco")
        wait(lambda: (w := bar()) and w["h"] > 140, 3)
        shot("6-baloo")
        press(ENTER)
        check("arquivo que só o índice do Baloo conhece é encontrado sem acento", bool(wait(lambda: titled("Fundão do poço.txt"))))
        with open(f"/proc/{scout.pid}/maps") as file:
            check("pelo plugin do Baloo", "scout-baloo.so" in file.read())
        # O Baloo conhece este arquivo, mas o scout.conf exclui a pasta
        write(HOME + "/Privado/quimera.txt")
        write(HOME + "/Publico/quimera aberta.txt")
        write(os.environ["XDG_CONFIG_HOME"] + "/scout/scout.conf", "[Files]\nExclude=~/Privado\n")
        spin(8)
        meta_space()
        wait(bar)
        type_text("quimera")
        spin(0.8)
        check("a exclusão do scout.conf vale para o Baloo", size(bar()) == (680, 62 + 54 + 13), size(bar()))
        shot("11-baloo-regras")
        press(ESC)
        wait(lambda: bar() is None)
        if os.path.exists(options.build + "/scout-store.so"):    # 0.3.0 em diante
            # O arquivo e a pasta mais funda só estão no índice
            for text, found in (("@pastas fossa", 62 + 54 + 13), ("@arquivos fossa", 62 + 54 + 13)):
                meta_space()
                wait(bar)
                type_text(text)
                spin(0.8)
                check(f"{text}: só o tipo pedido, pelo índice", size(bar()) == (680, found), size(bar()))
                press(ESC)
                wait(lambda: bar() is None)
    finally:
        stop(indexer)
        close()


parts = {"uso": uso, "medidas": medidas, "atalhos": atalhos, "monitores": monitores, "regras": regras, "ciclos": ciclos, "integracoes": integracoes, "filtros": filtros, "alternado": alternado, "vida": vida, "janelas": janelas, "novos": novos, "loja": loja, "versoes": versoes, "todos": todos, "aberturas": aberturas}
if shutil.which("perspicio-shell"):
    parts["shell"] = shell
if options.baloo:
    parts["baloo"] = baloo
    parts["conteudo"] = conteudo
for label, part in parts.items():
    if options.part in (None, label):
        for leftover in ("kglobalshortcutsrc", "kwinrc", "scout/scout.conf"):
            if os.path.exists(f"{os.environ['XDG_CONFIG_HOME']}/{leftover}"):
                os.remove(f"{os.environ['XDG_CONFIG_HOME']}/{leftover}")
        part()

print(f"\n{len(failures)} falha(s)" if failures else "\nTudo certo.")
sys.exit(1 if failures else 0)
