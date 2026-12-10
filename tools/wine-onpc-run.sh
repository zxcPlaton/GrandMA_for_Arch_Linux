#!/bin/bash
# grandMA2 onPC 3.9.63.11 launcher for Arch Linux / WSLg under Wine 11.23.
#
# Proven 2026-12-06. Two independent fixes are required:
#   1. nsiproxy + NDIS must be registered in the prefix, otherwise Wine reports
#      zero adapters (GetAdaptersInfo = error 2) and MA-Net crashes the app
#      with ACCESS_VIOLATION.
#   2. Wine's builtin wined3d does NOT recreate the swapchain on window resize:
#      content stays 1352x800 and the rest of the window is black. Installing
#      DXVK (d3d9/dxgi/d3d11) on top of a Vulkan ICD fixes resize completely
#      (verified 100% fill at 1914x1130, 1000x600, and back).
#
# WSLg has no hardware Vulkan, so lavapipe (vulkan-swrast) is used:
#   pacman -S vulkan-swrast
#   VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
set -u
export WINEPREFIX="${WINEPREFIX:-/root/gma2-wine/final}"
export WINEARCH=win64
export WINEDEBUG="${WINEDEBUG:--all}"
export WINEDLLOVERRIDES="mscoree=d;mshtml=d;winemenubuilder.exe=d;d3d9,d3d11,dxgi=n"
export VK_ICD_FILENAMES="${VK_ICD_FILENAMES:-/usr/share/vulkan/icd.d/lvp_icd.json}"
export DISPLAY="${DISPLAY:-:0}"

APP_DIR="$WINEPREFIX/drive_c/Program Files/MA Lighting Technologies/grandma/grandMA2 onPC 3.9.63.11"

case "${1:-start}" in
  doctor)
    echo "prefix: $WINEPREFIX"
    echo "nsiproxy regs: $(grep -c nsiproxy "$WINEPREFIX/system.reg" 2>/dev/null)"
    echo "nsiproxy service: $(wine reg query 'HKLM\System\CurrentControlSet\Services\nsiproxy' >/dev/null 2>&1 && echo present || echo MISSING)"
    for d in d3d9 dxgi d3d11; do
      f="$WINEPREFIX/drive_c/windows/system32/$d.dll"
      if [ -f "$f" ] && [ "$(stat -c%s "$f")" -gt 1000000 ]; then echo "$d.dll: DXVK"; else echo "$d.dll: wine builtin"; fi
    done
    echo "vulkan icd: $VK_ICD_FILENAMES $([ -f "$VK_ICD_FILENAMES" ] && echo ok || echo MISSING)"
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
