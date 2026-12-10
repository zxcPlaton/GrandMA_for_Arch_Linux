#!/bin/bash
# Single-invocation observation run: everything (Xvfb, wine, capture) lives inside
# this one process tree so WSL does not tear it down between commands.
export WINEPREFIX=/root/gma2-wine/prefix WINEARCH=win64 WINEDEBUG=-all DISPLAY=:99
LOG=/root/gma2-wine/onpc.log
APP="$WINEPREFIX/drive_c/Program Files/MA Lighting Technologies/grandma/grandMA2 onPC 3.9.63.11"
OUT=/mnt/c/Users/mman9/grandma2-linux-research/evidence
pkill -f gma2onpc.exe 2>/dev/null
pkill -f wineserver 2>/dev/null
pkill -f "Xvfb :99" 2>/dev/null
sleep 1
nohup Xvfb :99 -screen 0 1920x1080x24 >/root/gma2-wine/xvfb.log 2>&1 &
sleep 3
cd "$APP" || exit 1
: > "$LOG"
wine gma2onpc.exe >>"$LOG" 2>&1 &
WPID=$!
for t in 30 60 90 120 150 180 240; do
  sleep 30
  n=0
  for w in $(xdotool search --onlyvisible --name "." 2>/dev/null); do n=$((n+1)); done
  cpu=$(ps -o pcpu= -p "$WPID" 2>/dev/null | tr -d ' ')
  echo "t=${t}s windows=$n wine_cpu=${cpu:-gone} alive=$(kill -0 $WPID 2>/dev/null && echo yes || echo no)"
  if [ "$t" = 90 ] || [ "$t" = 180 ]; then
    xwd -root -silent -out /tmp/shot.xwd 2>/dev/null
    xwdtopnm /tmp/shot.xwd 2>/dev/null > /tmp/shot.ppm
    pnmtopng /tmp/shot.ppm > "$OUT/wine-onpc-${t}s.png" 2>/dev/null
  fi
done
echo "=== windows"
for w in $(xdotool search --onlyvisible --name "." 2>/dev/null); do
  echo "  $w | $(xdotool getwindowname "$w") | $(xdotool getwindowgeometry "$w" | tr '\n' ' ')"
done
echo "=== crashlogs"
ls -t "$WINEPREFIX/drive_c/ProgramData/MALightingTechnology/gma3_2.5.1/plugin/temp/crashlogs" 2>/dev/null | head -3
echo "=== last app log"
tail -12 "$LOG"
