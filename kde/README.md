[← end4pC docs](../docs/README.md)

# KDE Plasma (KWin, Wayland)

The shell runs inside a KDE Plasma session. **It only runs on Wayland** (the "Plasma (Wayland)" session) and was tested with Plasma 6.8 (KWin 6).
Hyprland, niri, sway and MangoWC are not affected by anything on this page.

> [!IMPORTANT]
> **Nothing on your KDE is changed until you say yes.** The first time the shell starts inside KDE it asks *"Use end4pC as your KDE desktop?"*
> (Use it / Not now / Never ask). Until you answer Use it (or run `end4pC kde enable`) it only draws its bar and widgets on top of Plasma:
> it does not remove the panel, does not take any shortcut, and does not touch the notifications or the polkit agent.
> Once you said yes (or no) the question does not come back. *Not now* asks again at the next login.

## Install

- **New install:** run `installer/install.sh` and pick **6 · KDE Plasma** in the "Compositors" step (or `--compositors kde`, or `hyprland,kde`
  for both). It installs the packages below. If you run it from a Plasma session it asks *"Use the shell as your KDE desktop now?"*; from any
  other session it changes nothing and tells you to run `end4pC kde enable` from Plasma.
- **You already have end4pC:** `end4pC update`, then start the shell in a Plasma session (log in to Plasma and run `~/.config/end4pC/build/end4pC run`).
  The question above appears after five seconds. Nothing is installed or changed by the update itself.
- **Packages** (Arch names; `installer/packages/compositors/kde*.txt` has the Fedora and Void ones): `plasma-desktop`, `xdg-desktop-portal-kde`,
  `spectacle` (screenshots), `kscreen` (`kscreen-doctor`), `qt6-tools` (`qdbus6`), `python-gobject`, `gpu-screen-recorder` (recording), and
  `jq`, `python` from the base list. A missing one only disables the feature that uses it.

## Turning it on and off

```bash
end4pC kde status      # on, off (you said never) or ask (nobody was asked yet)
end4pC kde enable      # take the desktop over; the shell restarts
end4pC kde disable     # give everything back to KDE (see "Undo")
```

The same commands exist as a script that works with the shell stopped: `~/.config/end4pC/kde/setup.sh enable|disable|status`.
The answer is stored in `~/.local/state/end4pC/kde-mode` (`on` or `off`; no file = not asked yet).

## What "enable" changes (and where the backup is)

| What | Change | Backup |
|---|---|---|
| The KDE panel | removed (the shell has its own bar and dock) | `~/.local/state/end4pC/plasma-org.kde.plasma.desktop-appletsrc.backup`, `plasmashellrc.backup` |
| KDE global shortcuts | the ones the shell's keybind table also uses (Meta+1..9, Alt+F4, volume and brightness keys, Meta+E, Meta+Shift+S...) are taken over | `kglobalshortcutsrc.backup` and the list `kde-binds-removed.json` |
| Notifications and polkit agent | at every start the shell stops `plasmashell` and `plasma-polkit-agent.service` for the session, so its own notification centre and polkit dialog own the names | nothing to back up: KDE starts them again at the next login |
| Plasma wallpaper | `plasmashell` is started again **only** to hold the wallpaper (KWin's Overview draws Plasma's wallpaper, not the shell's): `scripts/kde-desktop.py` sets it to the shell's picture each time it changes, empties Plasma's desktop icons, turns off its volume/brightness pop-ups and gives the KDE lock screen the same picture | `kwinrc.backup`, `kscreenlockerrc.backup` |
| Autostart | `~/.config/autostart/end4pC.desktop` (`OnlyShowIn=KDE`, so other sessions ignore it) | removed by `disable` |
| kitty | `background_blur 1` in the shell's kitty colour file, so KWin blurs what is behind a translucent kitty (`background_opacity`) | the file is regenerated with the palette |

## Undo

`end4pC kde disable` (or `kde/setup.sh disable`) stops the keybind helper, gives back every shortcut, restores the panel and `plasmashell`'s
settings (`kde/restore-panel.sh`), turns Plasma's pop-ups back on, starts the KDE polkit agent, removes the autostart file and records
"off", so the shell does not ask again. `end4pC kde enable` turns it on again. Only `kscreenlockerrc` (the lock screen picture) is not restored
by `disable`: change it in System Settings → Screen Locking.

## What works

- **Bar, widgets, dock, dock to panel, launcher, quick settings, media, notifications, settings, tools, lock button**: as in Hyprland.
- **Workspaces** are KWin's virtual desktops (created on demand up to 10 by a bind). The window list, focus, close, minimize and the
  running apps in the dock come from KWin through `scripts/kwin-watch.py` / `kwin-watch.js` (the shell starts and stops them).
- **Dock and dock to panel:** a click on the icon of the app that is in front minimizes it (when it has a single window); a click on a
  minimized or background app brings it forward.
- **The shell's own apps** (Play3r, Fil3s, T3xt, Imag3s, Calculat3, View3r, Vid3os, Softwar3, Disk Manag3r, T3rminal, Settings, Tools) get **minimize and
  maximize buttons** next to their close button (KDE only: elsewhere the compositor handles windows). They have rounded corners while floating and
  square ones while maximized or fullscreen (KWin does not round windows).
- **Screenshots:** the area selector opens over a `spectacle` picture. **Recording:** `gpu-screen-recorder` (screen or area, with the
  computer's sound and the microphone); the "editor compatible" option is not used here.
- **Lock screen:** Super+L and the lock buttons run `loginctl lock-session`, i.e. **KDE's own lock screen**, with the shell's wallpaper. The shell's
  lock screen cannot run here: KWin does not offer `ext-session-lock`, the protocol it needs. The shell does not lock the session at start.
- **Overview:** KWin's Overview (Super+W or the bind) with the shell's wallpaper. The shell's own overview and window switcher need
  `ext-foreign-toplevel-list` and `ext-image-copy-capture`, which KWin does not offer, so those binds do KWin's: overview → Overview, switcher → Alt+Tab,
  magnifier → KWin's zoom, force quit → Kill Window.
- **Frame and bar:** KWin does not chain the exclusive zones of the frame strips like Hyprland, so a top or bottom bar sits inside the frame with
  two small "joint" surfaces that paint the frame beside it. A bar at the left or right is not adjusted yet.
- **Desktop visualizer, widgets and wallpaper** are in the bottom layer, above Plasma's wallpaper window, so the right-click menu of the desktop is
  the shell's and not Plasma's. The visualizer is behind the widgets.

## Not available on KDE

Keyboard layout in the bar, pausing the video wallpaper under a fullscreen window, the shell's own overview and window switcher, the shell's lock
screen, and the keybinds for: floating toggle, special workspaces, split ratio, move/resize with the mouse, mouse buttons and wheel, the keypad.
Binds do not repeat while the key is held.

## Keybinds

The shell's table (`hyprland/binds.default.tsv`, or your copy `~/.config/hypr/keybinds.tsv`; Tools → Keybinds edits it) works here too.
`scripts/kde-binds.py` (started and stopped by the shell) registers every bind as a global shortcut of the component `end4pC` in KGlobalAccel.
`{terminal}`, `{fileManager}` and the other variables come from `~/.config/hypr/hyprland/variables.lua` and `custom/variables.lua`; `{lock}` is
`loginctl lock-session`. Window and desktop binds are KWin actions: close, fullscreen, focus left/right/up/down, move to a tile, go to desktop N and
send the window to desktop N. The tap of the Super key opens the launcher. **Print** (and Ctrl+Print) takes a screenshot of the screen that has the focus, Super+Shift+X reads the text of an area (OCR) and Super+Shift+Alt+Q kills a window: the table's commands written for Hyprland (`grim`, `slurp`, `hyprctl`) are swapped for the shell's own on KDE. `SIGHUP` makes the helper read the table again (Tools does it after every
change), `SIGUSR1` lets go of every key while Tools records a new one, `SIGUSR2` takes them back, and `scripts/kde-binds.py restore` gives back the
shortcuts it took.

## Files

| File | What it is |
|---|---|
| `kde/setup.sh` | `enable`, `disable`, `status` |
| `kde/restore-panel.sh` | puts the panel, the pop-ups and the polkit agent of Plasma back |
| `scripts/kwin-watch.py`, `scripts/kwin-watch.js` | the window and desktop list of KWin (state in `$XDG_RUNTIME_DIR/end4pC-kwin.json`); `focus`, `minimize`, `close {id}` |
| `scripts/kde-binds.py` | the shortcuts |
| `scripts/kde-desktop.py` | Plasma's wallpaper, desktop icons, pop-ups and the lock screen picture |
| `~/.local/state/end4pC/` | `kde-mode` and every backup named above |
