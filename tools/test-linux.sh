#!/bin/bash
# A scripted run of the Linux build on a hidden display: contact sheet in analysis/<name>-sheet.png, log in
# analysis/<name>.log, warnings printed. Needs Xvfb, xdotool and ImageMagick.
# usage: [SLOT=n] [CLASSIC=1] [FRESH=1] [SIZE=WxH] [SCREEN=WxH] [SETTINGS='a = 1;b = 2'] [KEYS='12 F10;14 Escape']
#            [KEEP=1] tools/test-linux.sh <name> <s,s,...> [script]
#   KEYS   keys pressed at those seconds, by their X names; "down:x" and "up:x" hold one
#   KEEP   leave the slot's settings.toml as the last run wrote it
cd "$(dirname "$0")/.." || exit 1
S=${SLOT:-0} name=$1 at=$2 script=${3:+$(realpath "$3")}
B=${BUILD:-out/build/linux-release} O=$PWD/out/sweep/$S A=$PWD/analysis D=:$((${DISPLAYS:-730} + S))
mkdir -p "$O" "$A"
for f in SpyHunter SpyHunter.so SpyHunterClassic SpyHunterClassic.so libdxcompiler.so libdxil.so; do
    [ -f "$B/$f" ] || { echo "the build is not finished: $f"; exit 1; }
    ln -f "$B/$f" "$O/$f"
done
rm -rf "$O/logs" "$O/captures" "$A/$name"-[0-9]*.png
[ -n "$FRESH" ] && rm -rf "$O/hdd"
w=${SIZE:-640x480}
[ -n "$KEEP" ] || { printf "display_mode = 'windowed'\nwidth = %s\nheight = %s\npause_on_focus_loss = false\n" "${w%x*}" "${w#*x}"
    echo "$SETTINGS" | tr ';' '\n'; } | awk -F= '{k=$1; gsub(/ /,"",k); if(k!=""){v[k]=$0; if(!(k in n)){n[k]=1; o[++c]=k}}} END{for(i=1;i<=c;i++)print v[o[i]]}' > "$O/settings.toml"
[ -e "/tmp/.X${D#:}-lock" ] && { echo "display $D is taken, set DISPLAYS"; exit 1; }
Xvfb $D -screen 0 "${SCREEN:-$w}x24" >/dev/null 2>&1 & X=$!
export DISPLAY=$D SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy} XBE_VERBOSE=1 SPY_INPUT_SCRIPT=$script
for _ in $(seq 40); do xdotool getdisplaygeometry >/dev/null 2>&1 && break; sleep 0.1; done
[ -n "$WM" ] && { openbox >/dev/null 2>&1 & }
exe=SpyHunter; [ -n "$CLASSIC" ] && exe=SpyHunterClassic
export SPY_INPUT_T0=$(date +%s%3N)
(cd "$O" && exec "./$exe" ${ARGS} 2>"$O/stderr.txt") & P=$!
since() { echo $(($(date +%s%3N) - SPY_INPUT_T0)); }
( IFS=';'; for k in $KEYS; do echo "$k"; done | while IFS=' ' read -r t key; do
    ms=$(awk "BEGIN{print int($t*1000)}"); d=$((ms - $(since))); [ $d -gt 0 ] && sleep "$(awk "BEGIN{print $d/1000}")"
    case $key in down:*) xdotool keydown "${key#down:}";; up:*) xdotool keyup "${key#up:}";;
        *) xdotool keydown "$key"; sleep 0.2; xdotool keyup "$key";; esac; done ) & K=$!
( sleep 2; for _ in 1 2 3 4 5 6; do win=$(xdotool search --onlyvisible --name SpyHunter 2>/dev/null | tail -1); [ -n "$win" ] && xdotool windowfocus "$win" && break; sleep 0.5; done ) 2>/dev/null &
for t in ${at//,/ }; do
    d=$(($(awk "BEGIN{print int($t*1000)}") - $(since))); [ $d -gt 0 ] && sleep "$(awk "BEGIN{print $d/1000}")"
    if ! kill -0 $P 2>/dev/null; then wait $P; echo "${t}s: the game is not running, exit code $?"; break; fi
    import -window root "$A/$name-$t.png"
done
kill $K 2>/dev/null
if kill -0 $P 2>/dev/null; then kill -TERM $P; for _ in $(seq 30); do kill -0 $P 2>/dev/null || break; sleep 0.1; done; kill -KILL $P 2>/dev/null; fi
kill $X; wait $X 2>/dev/null
pics=$(ls "$A/$name"-[0-9]*.png 2>/dev/null | sort -V)
[ -n "$pics" ] && montage $pics -tile "${COLS:-4}x" -geometry "${THUMB:-400x300}+4+4" -background '#222' -fill white -label '%t' "$A/$name-sheet.png"
cat "$O"/logs/*.log > "$A/$name.log" 2>/dev/null
echo "== $name"; grep -v "^\[" "$O/stderr.txt" | head -5
grep -aiE "\[(warn|error)\]|crash|signal|trap" "$A/$name.log" | grep -v "kernel import\|  e[a-ds][xip]\| esp\|esp+\|  e" | cut -c1-190 | sort | uniq -c | sort -rn | head -"${N:-15}"
true
