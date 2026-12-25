#!/usr/bin/env python3
"""The shell's keybind table on KDE Plasma (KWin).

Hyprland reads the table (hyprland/binds.default.tsv, or the user's ~/.config/hypr/keybinds.tsv) itself. KWin cannot, so this
helper registers every bind as a global shortcut of the component "end4pC" in KGlobalAccel and runs the action when KDE reports
the key. Shell actions and commands are started; window and desktop actions are translated to KWin's own shortcut actions.

  kde-binds.py            register the binds and stay running (the shell starts it)
  kde-binds.py restore    give back the shortcuts of KDE that a bind of the table took over

Signals: SIGHUP reads the table again, SIGUSR1 lets go of every key (while Tools > Keybinds records a new one), SIGUSR2 takes them back.
A bind that has no KDE equivalent (floating, special workspaces, mouse binds, layout) is left out. "SUPER" alone (a tap) is the key
Meta of KGlobalAccel.
"""
import json
import os
import re
import shutil
import signal
import subprocess
import sys

from gi.repository import Gio, GLib

try:  # GLib 2.80 moved the unix helpers
    from gi.repository import GLibUnix
    unix_signal_add = GLibUnix.signal_add
except ImportError:
    unix_signal_add = GLib.unix_signal_add

HOME = os.path.expanduser("~")
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
USER_TABLE = os.path.join(HOME, ".config/hypr/keybinds.tsv")
DEFAULT_TABLE = os.path.join(ROOT, "hyprland/binds.default.tsv")
VARIABLE_FILES = [os.path.join(HOME, ".config/hypr/hyprland/variables.lua"), os.path.join(HOME, ".config/hypr/custom/variables.lua")]
STATE_DIR = os.path.join(os.environ.get("XDG_STATE_HOME") or os.path.join(HOME, ".local/state"), "end4pC")
REMOVED_FILE = os.path.join(STATE_DIR, "kde-binds-removed.json")
SHORTCUTS_RC = os.path.join(HOME, ".config/kglobalshortcutsrc")

COMPONENT = "end4pC"
SERVICE = "org.end4pC.Binds"      # (the newest helper owns the name; the one it replaces ends)
KEY_META = 0x01000022              # KGlobalAccel's Meta alone: the tap of the Super key
SHELL = os.path.join(ROOT, "build/end4pC")
MAX_DESKTOPS = 10          # the number row reaches desktop 10; a desktop that is missing is created when a bind asks for it
SET_PRESENT, NO_AUTOLOADING = 2, 4

MODS = {"SUPER": 0x10000000, "META": 0x10000000, "CTRL": 0x04000000, "CONTROL": 0x04000000, "ALT": 0x08000000, "SHIFT": 0x02000000}
KEYS = {
    "Escape": 0x01000000, "Tab": 0x01000001, "Return": 0x01000004, "Delete": 0x01000007, "Print": 0x01000009,
    "Left": 0x01000012, "Up": 0x01000013, "Right": 0x01000014, "Down": 0x01000015, "Page_Up": 0x01000016, "Page_Down": 0x01000017,
    "space": 0x20, "slash": 0x2F, "equal": 0x3D, "minus": 0x2D, "Semicolon": 0x3B, "Apostrophe": 0x27, "comma": 0x2C,
    "period": 0x2E, "backslash": 0x5C, "grave": 0x60, "BracketLeft": 0x5B, "BracketRight": 0x5D,
    "XF86AudioLowerVolume": 0x01000070, "XF86AudioMute": 0x01000071, "XF86AudioRaiseVolume": 0x01000072,
    "XF86AudioPlay": 0x01000080, "XF86AudioPrev": 0x01000082, "XF86AudioNext": 0x01000083, "XF86AudioPause": 0x01000085,
    "XF86MonBrightnessUp": 0x010000B2, "XF86MonBrightnessDown": 0x010000B3, "XF86AudioMicMute": 0x01000113,
}
for _n in range(1, 13):
    KEYS[f"F{_n}"] = 0x01000030 + _n - 1
KEYS = {name.lower(): code for name, code in KEYS.items()}  # (the table spells Equal, Hyprland's slash: any case)

# Shell actions that need Hyprland (its cursor zoom, the overview and switcher of the shell, force quit) do KWin's own thing here.
KWIN_FOR_SHELL = {
    "magnifier in": "view_zoom_in", "magnifier out": "view_zoom_out",
    "switcher next": "Walk Through Windows", "switcher prev": "Walk Through Windows (Reverse)",
    "overview": "Overview", "forcequit": "Kill Window",
}
DIRECTIONS = {"l": "Left", "r": "Right", "u": "Up", "d": "Down"}
TILES = {"l": "Left", "r": "Right", "u": "Top", "d": "Bottom"}

class Bind:
    def __init__(self, keys, kind, arg, desc):
        self.keys, self.kind, self.arg, self.desc = keys, kind, arg, desc
        self.qt = parse_keys(keys)
        self.unique = ""


def parse_keys(spec):
    """'SUPER + SHIFT + S' -> the Qt key code with its modifiers, or None when KDE cannot bind it."""
    if spec.replace(" ", "").upper() == "SUPER+SUPER_L":
        return KEY_META
    code = 0
    key = None
    for token in (t.strip() for t in spec.split("+")):
        if token.upper() in MODS:
            code |= MODS[token.upper()]
        elif key is None:
            key = token
        else:
            return None
    if key is None:
        return None
    if key.lower() in KEYS:
        return code | KEYS[key.lower()]
    if len(key) == 1 and (key.isalnum()):
        return code | ord(key.upper())
    return None  # code:N (keypad), mouse buttons, Super_L


def unescape(text):
    return re.sub(r"\\(.)", lambda m: {"t": "\t", "n": "\n"}.get(m.group(1), m.group(1)), text)


def read_variables():
    found = {}
    for path in VARIABLE_FILES:  # the custom file wins, as in Hyprland
        try:
            with open(path) as f:
                for line in f:
                    m = re.match(r'^\s*(\w+)\s*=\s*"(.*)"\s*$', line)
                    if m:
                        found[m.group(1)] = m.group(2)
        except OSError:
            pass
    found["E"] = SHELL
    found["lock"] = "loginctl lock-session"  # KWin has no ext-session-lock for end4pC-lock: Plasma's own locker answers logind
    return found


def expand(text, variables):
    text = re.sub(r"\{(\w+)\}", lambda m: variables.get(m.group(1), m.group(0)), text)
    return text.replace("~/", HOME + "/")


def read_table():
    path = USER_TABLE if os.path.exists(USER_TABLE) else DEFAULT_TABLE
    binds, left_out = [], []
    seen = set()
    with open(path) as f:
        for line in f:
            line = line.rstrip("\n")
            if not line or line.startswith("#"):
                continue
            row = [unescape(c) for c in line.split("\t")] + [""] * 7
            keys, kind, arg, desc, flags, rng = row[1], row[2], row[3], row[4], row[5], row[6]
            if not keys or not kind or "d" in flags or "m" in flags:
                continue
            if rng == "pad":
                left_out.append(keys)
                continue
            variants = [(keys.replace("#", str(i % 10)), arg.replace("#", str(i))) for i in range(1, 11)] if rng == "num" else [(keys, arg)]
            for k, a in variants:
                bind = Bind(k, kind, a, desc)
                if bind.qt is None or bind.qt in seen:
                    left_out.append(k)
                    continue
                seen.add(bind.qt)
                binds.append(bind)
    return binds, left_out


# ---- D-Bus helpers
BUS = Gio.bus_get_sync(Gio.BusType.SESSION, None)


def call(dest, path, iface, method, params=None, reply=None):
    result = BUS.call_sync(dest, path, iface, method, params, GLib.VariantType(reply) if reply else None,
                           Gio.DBusCallFlags.NONE, 3000, None)
    return result.unpack() if result is not None else None


def accel(method, params=None, reply=None):
    return call("org.kde.kglobalaccel", "/kglobalaccel", "org.kde.KGlobalAccel", method, params, reply)


def kwin_action(name):
    call("org.kde.kglobalaccel", "/component/kwin", "org.kde.kglobalaccel.Component", "invokeShortcut", GLib.Variant("(s)", (name,)))


def desktop_count():
    return call("org.kde.KWin", "/VirtualDesktopManager", "org.freedesktop.DBus.Properties", "Get",
                GLib.Variant("(ss)", ("org.kde.KWin.VirtualDesktopManager", "count")), "(v)")[0]


def current_desktop():
    return call("org.kde.KWin", "/KWin", "org.kde.KWin", "currentDesktop", None, "(i)")[0]


def ensure_desktop(number):
    while desktop_count() < min(number, MAX_DESKTOPS):
        call("org.kde.KWin", "/VirtualDesktopManager", "org.kde.KWin.VirtualDesktopManager", "createDesktop",
             GLib.Variant("(us)", (desktop_count(), f"Desktop {desktop_count() + 1}")))


def target_desktop(arg):
    """Hyprland's workspace argument (3, r+1, m-1, +1) as a desktop number."""
    m = re.match(r"^(?:[rm]?)([+-]\d+)$", arg)
    if m:
        return max(1, min(current_desktop() + int(m.group(1)), desktop_count()))
    return int(arg) if arg.isdigit() else None


# ---- the actions
def run_command(command):
    subprocess.Popen(["bash", "-c", command], start_new_session=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def translate_for_kde(command):
    """The commands of the table written for Hyprland (grim, slurp, hyprctl) do not work under KWin: the shell's own commands do the same."""
    if "grim -o" in command and "hyprctl activeworkspace" in command:  # Print: the screen that has the focus (saved in Pictures/Screenshots and copied)
        return f"{shlex_quote(SHELL)} {shlex_quote('screenshot screen')}"
    if "slurp" in command and "tesseract" in command:  # the text of an area (OCR)
        return f"{shlex_quote(SHELL)} {shlex_quote('screenshot ocr')}"
    if command.strip() == "hyprpicker -a":  # pick a colour: KWin's own picker
        return f"{shlex_quote(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'colorpick.sh'))} copy"
    if command.strip() == "hyprctl kill":  # click a window to kill it: KWin's Kill Window
        return "qdbus6 org.kde.kglobalaccel /component/kwin invokeShortcut 'Kill Window'"
    return command


def perform(bind, variables):
    kind, arg = bind.kind, bind.arg
    if kind == "exec":
        run_command(translate_for_kde(expand(arg, variables)))
    elif kind == "shell" and arg in KWIN_FOR_SHELL:
        kwin_action(KWIN_FOR_SHELL[arg])
    elif kind == "shell":
        run_command(f"{shlex_quote(SHELL)} {shlex_quote(arg)}")
    elif kind == "close":
        kwin_action("Window Close")
    elif kind == "fullscreen":
        kwin_action("Window Fullscreen")
    elif kind == "focus_dir" and arg in DIRECTIONS:
        kwin_action("Switch Window " + DIRECTIONS[arg])
    elif kind == "move_dir" and arg in TILES:
        kwin_action("Window Quick Tile " + TILES[arg])
    elif kind == "workspace":
        number = target_desktop(arg)
        if number:
            ensure_desktop(number)
            call("org.kde.KWin", "/KWin", "org.kde.KWin", "setCurrentDesktop", GLib.Variant("(i)", (number,)))
    elif kind in ("movews", "movews_plain", "movews_silent"):
        number = target_desktop(arg)
        if number:
            ensure_desktop(number)
            kwin_action(f"Window to Desktop {number}")
            if kind != "movews_silent":
                call("org.kde.KWin", "/KWin", "org.kde.KWin", "setCurrentDesktop", GLib.Variant("(i)", (number,)))


def shlex_quote(text):
    return "'" + text.replace("'", "'\\''") + "'"


SUPPORTED = {"exec", "shell", "close", "fullscreen", "focus_dir", "move_dir", "workspace", "movews", "movews_plain", "movews_silent"}


# ---- KGlobalAccel
def action_id(unique, friendly):
    return [COMPONENT, unique, "end4pC", friendly]


def free_key(qt):
    """Take the key from any other shortcut of KDE that has it, remembering what was there."""
    taken = []
    # (the reply lists the action first, then its component)
    for unique, friendly, comp, comp_friendly, _ctx, _ctx_friendly, keys, _defaults in accel("getGlobalShortcutsByKey", GLib.Variant("(i)", (qt,)), "(a(ssssssaiai))")[0]:
        if comp == COMPONENT:
            continue
        remaining = [k for k in keys if k != qt]
        identity = [comp, unique, comp_friendly, friendly]
        accel("setForeignShortcutKeys", GLib.Variant("(asa(ai))", (identity, [([k],) for k in remaining])))
        taken.append({"id": identity, "keys": list(keys)})
    return taken


def save_removed(taken):
    if not taken:
        return
    os.makedirs(STATE_DIR, exist_ok=True)
    try:
        with open(REMOVED_FILE) as f:
            before = json.load(f)
    except (OSError, ValueError):
        before = []
    known = {tuple(item["id"]) for item in before}  # keep the first record of an action: those are its original keys
    before += [t for t in taken if tuple(t["id"]) not in known]
    with open(REMOVED_FILE, "w") as f:
        json.dump(before, f, indent=1)


def backup_once():
    os.makedirs(STATE_DIR, exist_ok=True)
    for path in (SHORTCUTS_RC,):
        copy = os.path.join(STATE_DIR, os.path.basename(path) + ".backup")
        if os.path.exists(path) and not os.path.exists(copy):
            shutil.copy2(path, copy)


class Binds:
    def __init__(self):
        self.binds = {}      # unique -> Bind
        self.variables = {}
        self.registered = []

    def release_all(self):
        for unique in self.registered:
            accel("setShortcut", GLib.Variant("(asaiu)", (action_id(unique, unique), [], SET_PRESENT | NO_AUTOLOADING)), "(ai)")
        self.registered = []

    def load(self):
        self.release_all()
        self.variables = read_variables()
        binds, left_out = read_table()
        old = set(self.binds)
        self.binds = {}
        taken, usable = [], 0
        for i, bind in enumerate(binds):
            if bind.kind not in SUPPORTED:
                left_out.append(bind.keys)
                continue
            bind.unique = f"bind{i}"
            friendly = bind.desc or f"{bind.kind} {bind.arg}"
            identity = action_id(bind.unique, friendly)
            accel("doRegister", GLib.Variant("(as)", (identity,)))
            taken += free_key(bind.qt)
            got = accel("setShortcut", GLib.Variant("(asaiu)", (identity, [bind.qt], SET_PRESENT | NO_AUTOLOADING)), "(ai)")[0]
            if bind.qt in got:
                self.binds[bind.unique] = bind
                self.registered.append(bind.unique)
                usable += 1
            else:
                left_out.append(bind.keys)
        for gone in old - set(self.binds):  # a bind that left the table
            accel("unregister", GLib.Variant("(ss)", (COMPONENT, gone)))
        save_removed(taken)
        print(f"kde-binds: {usable} binds registered, {len(left_out)} left out ({', '.join(sorted(set(left_out))[:12])}...)", file=sys.stderr)

    def pressed(self, unique):
        bind = self.binds.get(unique)
        if bind:
            try:
                perform(bind, self.variables)
            except GLib.Error as err:
                print("kde-binds:", err.message, file=sys.stderr)


def restore():
    try:
        with open(REMOVED_FILE) as f:
            removed = json.load(f)
    except (OSError, ValueError):
        print("nothing to restore")
        return 0
    for item in removed:
        accel("setForeignShortcutKeys", GLib.Variant("(asa(ai))", (item["id"], [([k],) for k in item["keys"]])))
    os.unlink(REMOVED_FILE)
    print(f"restored {len(removed)} shortcuts of KDE")
    return 0


def run():
    backup_once()
    binds = Binds()
    loop = GLib.MainLoop()

    def on_press(_conn, _sender, _path, _iface, _signal, params, *_):
        component, unique, _time = params.unpack()
        if component == COMPONENT:
            binds.pressed(unique)

    def on_name(_conn, _name):
        owner[0] = True
        binds.load()
        component = accel("getComponent", GLib.Variant("(s)", (COMPONENT,)), "(o)")[0]
        BUS.signal_subscribe("org.kde.kglobalaccel", "org.kde.kglobalaccel.Component", "globalShortcutPressed", component,
                             None, Gio.DBusSignalFlags.NONE, on_press, None)

    def on_lost(_conn, _name):  # a newer helper (the shell started again) replaced this one
        owner[0] = False
        loop.quit()

    owner = [False]

    def stop(*_):
        if owner[0]:  # (a helper that took over the name has the keys now: leave them)
            binds.release_all()
        loop.quit()
        return False

    unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGTERM, stop)
    unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGINT, stop)
    unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGHUP, lambda *_: (binds.load(), True)[1])
    unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGUSR1, lambda *_: (binds.release_all(), True)[1])
    unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGUSR2, lambda *_: (binds.load(), True)[1])
    flags = Gio.BusNameOwnerFlags.ALLOW_REPLACEMENT | Gio.BusNameOwnerFlags.REPLACE
    Gio.bus_own_name(Gio.BusType.SESSION, SERVICE, flags, None, on_name, on_lost)
    loop.run()
    return 0


if __name__ == "__main__":
    sys.exit(restore() if sys.argv[1:] == ["restore"] else run())
