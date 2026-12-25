[← end4pC docs](README.md)

# T3rminal: the terminal

T3rminal is the terminal of the shell, a program of its own (`end4pC-t3rminal`, or `end4pC t3rminal [command]`), like Play3r, Fil3s and T3xt. It is made of a **rail** on the left with the tabs, and on the right the **panes** of the tab, which you can split side by side or one over the other. It follows the theme and the wallpaper of the shell, it runs **fish** by default, and it has a settings page you can click through instead of a file to edit.

## Opening it

- From the application menu or the launcher: look for **T3rminal** (`end4pC update` and the installer add its entry).
- From a terminal or a key bind: `end4pC t3rminal`. To run a command in the window instead of the shell: `end4pC t3rminal htop`.
- In Tools > Keybinds it is a Shell action, so you can give it a key (for example Super+Enter).
- It needs `libvterm` (`libvterm-devel` on Fedora and Void). Without it the program is left out of the build, and the installer already asks for it.

## The window

```
+------+--------------------------------------------------------------+
| (+)  |  (shape) T3rminal   folder       [gear][|][-][x][-][o][x]    |
|      |  +-------------------------+  +-------------------------+    |
| tab  |  |                         |  |                         |    |
| tab  |  |        pane             |  |        pane             |    |
|      |  +-------------------------+  +-------------------------+    |
+------+--------------------------------------------------------------+
```

- **The rail (left).** The round button on top opens a new tab, in the folder of the pane you are in. Each tab shows the folder its shell is in. Click one to go to it; hover it and click the small x to close it. A middle click closes the pane that has the keyboard.
- **The header.** The mark and name of the program, then the title of the pane that has the keyboard (the folder, or what a program says, like `nvim .bashrc`). On the right: Settings (the gear), split side by side, split one over the other, close the pane, minimize and maximize (on desktops that need them) and close the window. Hover any button for a bubble with its name and shortcut.
- **The panes.** The one that has the keyboard has a bright border; click another to move there. A pane (or a tab, when it was the last pane) closes when its shell ends, so `exit` is enough. When the last tab goes, the window closes.

## Keys

All the shortcuts of the terminal use Ctrl+Shift, so Ctrl and Alt alone always reach the program. The two exceptions are the ones every terminal has: Ctrl and plus / minus for the size of the text, and Ctrl+arrows between panes.

| Keys | What it does |
|---|---|
| Ctrl+Shift+T | New tab |
| Ctrl+Shift+W | Close the pane (the tab with its last pane) |
| Ctrl+Shift+D | Split side by side |
| Ctrl+Shift+E | Split one over the other |
| Ctrl+arrows | Move to the pane next to this one. With one pane, or at the edge, the key goes to the program (word jump in your shell keeps working) |
| Ctrl+Shift+arrows | The same, always |
| Ctrl+PageUp / Ctrl+PageDown | Previous / next tab |
| Ctrl+Shift+C / Ctrl+Shift+V | Copy the selection / paste |
| Shift+Insert | Paste what was selected last (the middle button clipboard) |
| Shift+PageUp / Shift+PageDown | Scroll the history |
| Ctrl+`=` / Ctrl+`-` / Ctrl+0 | Bigger text / smaller / the size of the settings (Ctrl+wheel too) |
| Ctrl+Shift+B | Hides or shows all the buttons: the rail, the header and the settings. Only the space where you work stays, as when you open kitty |
| Esc | Leaves the settings page |

The size changes only in that window: a new window starts with the size in Settings > Text.

### Only the terminal (Ctrl+Shift+B)

Ctrl+Shift+B takes away everything but the panes: no rail, no header, no buttons. Press it again to bring them back. Splits, tabs and the other keys keep working while they are hidden (Ctrl+Shift+T, Ctrl+Shift+D, Ctrl+PageUp...), and the window is moved and closed as any other window of your desktop. It is not Ctrl+B on purpose: that key is the prefix of tmux and "one character back" in your shell, and it has to reach them. The state is not saved: a new window always opens with its buttons.

## The mouse

- **Select:** drag. A double click selects a word, a triple click a line. What you select can be pasted with the **middle button**; with *Copy on select* (Settings > Behaviour) it also goes to the clipboard.
- **Paste:** right click pastes the clipboard.
- **Wheel:** scrolls the history (the speed is in Settings > Behaviour). The scroll bar shows only while you scroll. In a pager or editor that does not use the mouse, the wheel is the arrow keys.
- **Programs with mouse support** (btop, tmux, vim, nvim) get the mouse. Hold **Shift** to select text instead.

## Settings

The gear in the header opens a page with five groups (Esc or the gear again goes back). Every change applies at once and is saved in `~/.local/share/end4pC/t3rminal.txt`.

- **Appearance:** the colours (the shell's theme, or colours derived from its palette), the opacity of the background (see below) and the padding of the text inside a pane.
- **Text:** the font (any monospace font of the computer; a Nerd Font gives starship and eza their icons), the size and the line height.
- **Cursor:** beam, block or underline, and whether it blinks. A program that asks for another shape (an editor) gets it.
- **Shell:** what a new tab or pane runs. *Automatic* is fish when it is installed, else your own shell. Your login shell is never changed. *Open where I left off* starts a new window in the folder the last one was in.
- **Behaviour:** copy on select, how many lines of history each pane keeps (1 000 to 100 000) and the wheel speed.

## Translucent background and blur

*Appearance > Background opacity* goes from 30 % to 100 % (80 % by default, like the `background_opacity 0.8` of the kitty of the shell). Less than 100 % lets the wallpaper and the windows behind show through; the text, the cursor and the colours a program sets stay solid. The blur behind it is the compositor's: **Hyprland** blurs translucent windows with its own blur setting, and on desktops with the `ext-background-effect` protocol (niri, recent KWin) T3rminal asks for the blur of the whole window. Hyprland blurs a window in the shape of its rounding, so the shell's Hyprland file has a rule for `end4pC-t3rminal` that rounds it to 36 px (the radius the window is drawn with): without it the blur would show square at the corners. Reload Hyprland after updating to get it. Set 100 % to turn it all off.

## Colours, starship and Neovim

- The colours are the ones the shell writes for its terminals (`kitty-theme.conf`, the file kitty includes too: the 16 colours, the text, the background, the cursor, the selection and the high colours that starship uses), so T3rminal looks like kitty and follows the theme and the wallpaper. Without that file they are derived from the palette of the shell.
- **starship** works (its pills, icons and colours); use a Nerd Font for the icons.
- **Neovim** paints its own dark background by default, which looks like a box inside the pane. When the shell writes the terminal colours (the Kitty template), it also writes `~/.config/nvim/init.lua` with the colours of the terminal (`termguicolors` off), so Neovim follows the theme. It does this only when you have no Neovim config yet, or the file is the one it wrote; delete the first line of that file to make it yours.

## Good to know

- The box and block characters are drawn as shapes, so tables and frames have no gaps. Double lines are drawn as single ones.
- The escape sequences are understood by [libvterm](https://www.leonerd.org.uk/code/libvterm/), the library Neovim uses, so full-screen programs (btop, nano, vim, tmux) work.
- Accents and dead keys work (the compose table of your locale). There is no input method support yet (Fcitx / IBus).
- Not there yet: dragging the line between two panes to resize them, a confirmation when you close a window with something running.
