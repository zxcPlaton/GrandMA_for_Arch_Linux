#!/bin/bash
# Working grandMA2 onPC launcher for Arch/WSL under Wine.
# Recipe proven 2026-12-06: MA-Net crash root cause was missing nsiproxy
# driver registration in the prefix (GetAdaptersInfo returned error 2).
set -u
export WINEPREFIX=/root/gma2-wine/final
export WINEARCH=win64
export WINEDEBUG=-all
export WINEDLLOVERRIDES="mscoree=d;mshtml=d;winemenubuilder.exe=d"
export DISPLAY="${DISPLAY:-:0}"

APP_DIR="$WINEPREFIX/drive_c/Program Files/MA Lighting Technologies/grandma/grandMA2 onPC 3.9.63.11"

case "${1:-start}" in
  doctor)
    echo "prefix: $WINEPREFIX"
    echo "system.reg nsiproxy: $(grep -c nsiproxy "$WINEPREFIX/system.reg" 2>/dev/null)"
    echo "service key: $(wine reg query 'HKLM\System\CurrentControlSet\Services\nsiproxy' >/dev/null 2>&1 && echo present || echo missing)"
    ;;
  start)
    cd "$APP_DIR" || exit 1
    setsid nohup wine gma2onpc.exe > /root/gma2-wine/onpc-run.log 2>&1 < /dev/null &
    echo "started; log /root/gma2-wine/onpc-run.log"
    ;;
  stop)
    pkill -x gma2onpc.exe; sleep 2; pkill -x wineserver
    ;;
  shot)
    W=$(xdotool search --onlyvisible --name "grandMA2 onPC" | head -1)
    [ -z "$W" ] && { echo "no window"; exit 1; }
    xwd -id "$W" -silent > /root/ui.xwd && xwdtopnm /root/ui.xwd 2>/dev/null | pnmtopng > "${2:-/root/ui.png}"
    echo "saved ${2:-/root/ui.png}"
    ;;
  status)
    echo "process: $(pgrep -x gma2onpc.exe | wc -l)"
    xdotool search --onlyvisible --name "grandMA2 onPC" 2>/dev/null | sed 's/^/window: /'
    ;;
  *) echo "usage: $0 {start|stop|status|shot [out.png]|doctor}"; exit 2 ;;
esac
