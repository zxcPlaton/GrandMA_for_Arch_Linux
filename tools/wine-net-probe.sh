#!/bin/bash
# Runs wine network queries detached; results land in /root/gma2-wine/netprobe.txt
export WINEPREFIX=/root/gma2-wine/prefix WINEARCH=win64 DISPLAY=:99 WINEDEBUG=-all
OUT=/root/gma2-wine/netprobe.txt
{
  echo "== date $(date -Is)"
  echo "== linux ip"
  ip -4 addr show | grep -E "^[0-9]+: |inet "
  echo "== wine ipconfig"
  timeout 45 wine ipconfig 2>&1 | tr -d '\r'
  echo "== wine netstat -rn"
  timeout 45 wine netstat -rn 2>&1 | tr -d '\r'
  echo "== done"
} > "$OUT" 2>&1
