#!/bin/bash
export WINEPREFIX=/root/gma2-wine/prefix
export WINEARCH=win64
export WINEDEBUG=-all
export DISPLAY=:99
LOG=/root/gma2-wine/onpc.log
APP="$WINEPREFIX/drive_c/Program Files/MA Lighting Technologies/grandma/grandMA2 onPC 3.9.63.11"
pkill -f gma2onpc.exe 2>/dev/null
pkill -f wineserver 2>/dev/null
sleep 1
if ! xdpyinfo -display :99 >/dev/null 2>&1; then
  nohup Xvfb :99 -screen 0 1920x1080x24 >/root/gma2-wine/xvfb.log 2>&1 &
  sleep 3
fi
cd "$APP" || exit 1
setsid nohup wine gma2onpc.exe >"$LOG" 2>&1 </dev/null &
echo started pid $!
