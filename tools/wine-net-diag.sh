#!/bin/bash
# Capture what Wine's networking returns while the app starts.
export WINEPREFIX=/root/gma2-wine/prefix WINEARCH=win64 DISPLAY=:99
APP="$WINEPREFIX/drive_c/Program Files/MA Lighting Technologies/grandma/grandMA2 onPC 3.9.63.11"
OUT=/root/gma2-wine/netdiag.txt
pkill -f gma2onpc.exe 2>/dev/null; pkill -f wineserver 2>/dev/null; sleep 2
cd "$APP" || exit 1
WINEDEBUG=+iphlpapi,+ws2_32 timeout 120 wine gma2onpc.exe > "$OUT" 2>&1
echo "exit=$?" >> "$OUT"
