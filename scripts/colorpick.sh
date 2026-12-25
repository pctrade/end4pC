#!/usr/bin/env bash
# Pick a colour on screen and print it as #rrggbb (nothing when cancelled).
#   colorpick.sh [copy]    "copy" also puts it on the clipboard.
# Hyprland: hyprpicker. KDE Plasma: KWin's own picker (hyprpicker needs wlr-screencopy, which KWin does not have).
hex=""
if [ -z "${HYPRLAND_INSTANCE_SIGNATURE:-}" ] && busctl --user introspect org.kde.KWin /ColorPicker org.kde.kwin.ColorPicker >/dev/null 2>&1; then
  value="$(busctl --user call org.kde.KWin /ColorPicker org.kde.kwin.ColorPicker pick 2>/dev/null | awk '{print $2}')"
  [[ "$value" =~ ^[0-9]+$ ]] && hex="$(printf '#%06x' $((value & 0xFFFFFF)))"
else
  hex="$(hyprpicker -f hex 2>/dev/null | head -n1)"
fi
[[ "$hex" =~ ^#[0-9a-fA-F]{6}$ ]] || exit 0
[ "${1:-}" = copy ] && { printf '%s' "$hex" | wl-copy 2>/dev/null; }
printf '%s\n' "$hex"
