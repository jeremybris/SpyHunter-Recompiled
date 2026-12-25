#!/bin/bash
# A scripted run in its own slot: contact sheet in analysis/<name>-sheet.png, log in analysis/<name>.log, warnings printed.
# usage: [SLOT=n] [CLASSIC=1] [FRESH=1] [WINDOW=1] [RENDERER=x] [SIZE=WxH] [SETTINGS='a = 1;b = 2'] tools/test.sh <name> <s,s,...> [script]
cd "$(dirname "$0")/.." || exit 1
S=${SLOT:-0}; a=(-At "$2" -Name "$1" -Slot "$S"); [ -n "$3" ] && a+=(-Script "$3")
[ -n "$CLASSIC" ] && a+=(-Classic); [ -n "$FRESH" ] && a+=(-Fresh); [ -n "$RENDERER" ] && a+=(-Renderer "$RENDERER")
[ -n "$WINDOW" ] && a+=(-Window)
[ -n "$SIZE" ] && a+=(-Size "$SIZE"); [ -n "$SETTINGS" ] && a+=(-Settings "$SETTINGS")
rm -f analysis/"$1"-[0-9]*.png analysis/"$1"-[0-9]*.frame.txt
powershell -NoProfile -ExecutionPolicy Bypass -File tools/capture.ps1 "${a[@]}"
python -P tools/sheet.py "$1" "${COLS:-4}"
cat out/sweep/$S/logs/*.log > "analysis/$1.log"
echo "== $1"; grep -aiE "\[(warn|error)\]|crash|unhandled|trap" "analysis/$1.log" | grep -v "kernel import\|  e[a-ds][xip]\| esp\|esp+\|  e" | cut -c1-190 | sort | uniq -c | sort -rn | head -"${N:-15}"
ls out/sweep/$S/CrashDumps 2>/dev/null; true
