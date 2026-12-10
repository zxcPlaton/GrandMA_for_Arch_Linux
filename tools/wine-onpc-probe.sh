#!/bin/bash
# Bounded observation: original gma2onpc.exe under Wine on Arch (Xvfb).
# Goal of this probe: does the real UI window appear, or does a Wine-side
# assertion dialog block startup? No files outside the private prefix are touched.
set -u
PREFIX=/root/gma2-wine/prefix
APP="$PREFIX/drive_c/Program Files/MA Lighting Technologies/grandma/grandMA2 onPC 3.9.63.11"
export WINEPREFIX="$PREFIX" WINEARCH=win64 DISPLAY=:99 WINEDEBUG=-all
export WINEDLLOVERRIDES="${OVERRIDES:-}"
LOG=${LOG:-/tmp/onpc-run.log}

pkill -f gma2onpc.exe 2>/dev/null
pkill -f wineserver 2>/dev/null
sleep 2
cd "$APP" || exit 1
setsid nohup wine gma2onpc.exe >"$LOG" 2>&1 </dev/null &
for t in 20 40 60 90 120 150; do
  sleep 20
  n=$(xdotool search --onlyvisible --name "." 2>/dev/null | wc -l)
  cpu=$(ps -o pcpu= -C gma2onpc.exe 2>/dev/null | tr -d ' ')
  rss=$(ps -o rss= -C gma2onpc.exe 2>/dev/null | tr -d ' ')
  echo "t=${t}s windows=$n cpu=${cpu:-0} rss=${rss:-0}KB"
done
echo "=== windows"
xdotool search --onlyvisible --name "." 2>/dev/null | while read -r w; do
  echo "  $w | $(xdotool getwindowname "$w" 2>/dev/null) | $(xdotool getwindowgeometry "$w" 2>/dev/null | tr '\n' ' ')"
done
echo "=== last log lines"
tail -6 "$LOG" 2>/dev/null
