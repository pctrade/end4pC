#!/usr/bin/env bash
# Builds and runs the remembered power profile test (src/power_profile.h). Also run by `meson test -C build`.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
g++ -std=c++20 -O1 -Wall -Wextra -fsanitize=address,undefined "$here/test_power_profile.cpp" -o "$out/test_power_profile"
"$out/test_power_profile"
