#!/bin/sh
# Linux build: ./build.sh, then out/build/linux-release/SpyHunter
# Needs clang, lld or binutils, cmake, ninja, git, and the development packages SDL builds against (on Ubuntu:
# libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxkbcommon-dev
# libwayland-dev wayland-protocols libdecor-0-dev libpulse-dev libasound2-dev libpipewire-0.3-dev libudev-dev
# libdbus-1-dev libdrm-dev libgbm-dev libegl-dev).
set -e
cd "$(dirname "$0")"
for xbe in default.xbe spy.xbe; do
    [ -f assets/$xbe ] || { echo "Put your disc's files in the assets folder first: $xbe is missing."; exit 1; }
done
for tool in clang++ cmake ninja git; do
    command -v "$tool" >/dev/null || { echo "Missing: $tool. Install it, then run this again."; exit 1; }
done
OUT=out/build/linux-release
[ -f "$OUT/build.ninja" ] || cmake --preset linux-release
cmake --build "$OUT" "$@"
# without a stamp of the first start's own build, the code built here is the current one
rm -f "$OUT/SpyHunter_built.txt" "$OUT/SpyHunterClassic_built.txt"
touch "$OUT/SpyHunter.so" "$OUT/SpyHunterClassic.so"
echo "Built: $OUT/SpyHunter"
