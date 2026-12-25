#!/usr/bin/env bash
# Pick any colour on screen and make it the shell's accent colour (Esc cancels).
hex="$("$(dirname "$0")/colorpick.sh")"
[[ "$hex" =~ ^#[0-9a-fA-F]{6}$ ]] || exit 0
bin="$(command -v end4pC || true)"
[ -n "$bin" ] || bin="$HOME/.config/end4pC/build/end4pC"
"$bin" "set accent $hex" >/dev/null 2>&1
