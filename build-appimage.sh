#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Build a self-contained grandMA2 onPC AppImage for Linux x86_64.
#
# Fully automatic: downloads the official MA Lighting installer, extracts it,
# downloads portable Wine + DXVK, and packs everything into ONE file.
# No Windows machine, no MA account, no manual steps.
#
#   ./build-appimage.sh
#   ./build-appimage.sh --out grandMA2-onPC.AppImage
#
# Options:
#   --installer FILE      use an already downloaded installer instead
#   --source DIR          use an already extracted program folder instead
#   --programdata DIR     optional user data (fixtures/settings/shows)
#   --wine-version V      portable Wine version (default 11.23)
#   --dxvk-version V      DXVK version (default 2.5.3)
#   --out FILE            output path
#
# Needs: Arch Linux x86_64, curl, tar, 7z (p7zip), squashfs-tools.
# ---------------------------------------------------------------------------
set -euo pipefail

# Official MA Lighting installer for grandMA2 onPC 3.9.63.11.
INSTALLER_URL="https://xom.malighting.com/xom-rest/assets/7ad4e382-9186-4093-8b94-55f704832c18/content?access_token=xVwQmgoqDtDy8coBkejQKUfXmHw1qmEl9b3kvloyY2s"
# SHA256 of the known-good gma2onpc.exe produced by this installer.
EXE_SHA256="06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924"

INSTALLER=""
SRC=""
PD=""
WINE_VER="11.23"
DXVK_VER="2.5.3"
OUT=""
WORK="${WORK:-$PWD/.appimage-build}"

log()  { printf '\033[1;33m==>\033[0m %s\n' "$*"; }
warn() { printf '\033[1;35m!!!\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31m!!!\033[0m %s\n' "$*" >&2; exit 1; }

while [ $# -gt 0 ]; do
  case "$1" in
    --installer)    INSTALLER="${2:-}"; shift 2 ;;
    --source)       SRC="${2:-}"; shift 2 ;;
    --programdata)  PD="${2:-}"; shift 2 ;;
    --wine-version) WINE_VER="${2:-}"; shift 2 ;;
    --dxvk-version) DXVK_VER="${2:-}"; shift 2 ;;
    --out)          OUT="${2:-}"; shift 2 ;;
    -h|--help)      sed -n '2,21p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) die "unknown argument: $1" ;;
  esac
done

[ "$(uname -m)" = "x86_64" ] || die "x86_64 required"
for c in curl tar mksquashfs python3; do
  command -v "$c" >/dev/null || die "missing host tool: $c"
done

mkdir -p "$WORK"

# --- obtain the program files ----------------------------------------------
if [ -z "$SRC" ]; then
  if [ -z "$INSTALLER" ]; then
    INSTALLER="$WORK/gMA2onPC-installer.exe"
    if [ ! -f "$INSTALLER" ]; then
      log "Downloading official grandMA2 onPC installer (~527 MB)"
      curl -fL --retry 3 --retry-delay 2 -o "$INSTALLER.part" "$INSTALLER_URL" \
        || die "installer download failed"
      mv "$INSTALLER.part" "$INSTALLER"
    else
      log "Using cached installer: $INSTALLER"
    fi
  fi
  [ -f "$INSTALLER" ] || die "no such installer: $INSTALLER"

  command -v 7z >/dev/null || die "7z required to extract the installer: pacman -S p7zip"
  log "Extracting installer (NSIS)"
  EXTRACT="$WORK/extracted"
  rm -rf "$EXTRACT"; mkdir -p "$EXTRACT"
  7z x -y -o"$EXTRACT" "$INSTALLER" >/dev/null 2>&1 || die "7z extraction failed"
  SRC="$EXTRACT"
  log "Extracted $(find "$SRC" -type f | wc -l) files"
fi

[ -f "$SRC/gma2onpc.exe" ] || die "no gma2onpc.exe in: $SRC"

log "Verifying gma2onpc.exe"
got=$(sha256sum "$SRC/gma2onpc.exe" | cut -d' ' -f1)
if [ "$got" = "$EXE_SHA256" ]; then
  log "Checksum matches the known-good 3.9.63.11 build"
else
  warn "gma2onpc.exe sha256 is $got"
  warn "expected $EXE_SHA256 -- different build or a different version; continuing"
fi

APPDIR="$WORK/AppDir"
rm -rf "$APPDIR"
mkdir -p "$APPDIR"/usr "$APPDIR"/usr/share/applications

log "Downloading portable Wine $WINE_VER (amd64-wow64, no 32-bit loader needed)"
WINE_TAR="wine-$WINE_VER-amd64-wow64.tar.xz"
if [ ! -f "$WORK/$WINE_TAR" ]; then
  curl -fL --retry 3 -o "$WORK/$WINE_TAR" \
    "https://github.com/Kron4ek/Wine-Builds/releases/download/$WINE_VER/$WINE_TAR" \
    || die "could not download portable Wine"
fi
tar xf "$WORK/$WINE_TAR" -C "$WORK"
WINE_DIR="$WORK/wine-$WINE_VER-amd64-wow64"
[ -d "$WINE_DIR" ] || die "unexpected Wine archive layout"
cp -a "$WINE_DIR/." "$APPDIR/usr/"

log "Downloading DXVK $DXVK_VER"
DXVK_TAR="dxvk-$DXVK_VER.tar.gz"
if [ ! -f "$WORK/$DXVK_TAR" ]; then
  curl -fL --retry 3 -o "$WORK/$DXVK_TAR" \
    "https://github.com/doitsujin/dxvk/releases/download/v$DXVK_VER/dxvk-$DXVK_VER.tar.gz" \
    || die "could not download DXVK"
fi
tar xzf "$WORK/$DXVK_TAR" -C "$WORK"
DXVK_DIR="$WORK/dxvk-$DXVK_VER/x64"

log "Bundling grandMA2 onPC program files"
mkdir -p "$APPDIR/grandma"
cp -a "$SRC/." "$APPDIR/grandma/"

if [ -n "$PD" ]; then
  [ -d "$PD" ] || die "no such ProgramData dir: $PD"
  log "Bundling user data (fixture library / settings / shows)"
  mkdir -p "$APPDIR/grandma-programdata"
  cp -a "$PD/." "$APPDIR/grandma-programdata/"
fi

mkdir -p "$APPDIR/dxvk"
for dll in d3d9 d3d11 dxgi; do
  cp -f "$DXVK_DIR/$dll.dll" "$APPDIR/dxvk/$dll.dll"
done

APPVER=$(printf '%s' "$SRC" | grep -oE '[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+' | head -1 || true)
OUT="${OUT:-$PWD/grandMA2-onPC-${APPVER:-3.9.63.11}-x86_64.AppImage}"

log "Writing launcher"
cat > "$APPDIR/AppRun" <<'APPRUN'
#!/bin/bash
# AppRun for the grandMA2 onPC AppImage.
HERE="$(dirname "$(readlink -f "$0")")"
export PATH="$HERE/usr/bin:$PATH"
export WINEDLLPATH="$HERE/usr/lib/wine"

PREFIX="${GMA2_PREFIX:-${XDG_DATA_HOME:-$HOME/.local/share}/grandMA2onPC/prefix}"
mkdir -p "$PREFIX"

export WINEPREFIX="$PREFIX"
export WINEARCH=win64
export WINEDEBUG="${WINEDEBUG:--all}"
export WINEDLLOVERRIDES="mscoree=d;mshtml=d;winemenubuilder.exe=d;d3d9,d3d11,dxgi=n"
export DISPLAY="${DISPLAY:-:0}"

# Pick a Vulkan ICD that actually works. A hardware ICD file being present says
# nothing about the driver being loaded -- under WSL /dev/dri/card0 belongs to
# "faux_driver" and DXVK aborts with 0x20474343. So check the real driver.
if [ -n "${GMA2_ICD:-}" ]; then
  export VK_ICD_FILENAMES="$GMA2_ICD"
elif [ -z "${VK_ICD_FILENAMES:-}" ]; then
  ICD_DIR=/usr/share/vulkan/icd.d
  drm_driver=""
  for c in /sys/class/drm/card*/device/driver; do
    [ -e "$c" ] || continue
    drm_driver=$(basename "$(readlink -f "$c")")
    break
  done
  case "$drm_driver" in
    ""|faux_driver|simpledrm|vkms|dummy) gpu_ok=0 ;;
    *) gpu_ok=1 ;;
  esac
  pick=""
  if [ "$gpu_ok" -eq 1 ]; then
    case "$drm_driver" in
      amdgpu)  cands="radeon_icd.x86_64.json radeon_icd.json" ;;
      i915|xe) cands="intel_icd.x86_64.json intel_icd.json" ;;
      nouveau) cands="nouveau_icd.x86_64.json nouveau_icd.json" ;;
      nvidia*) cands="nvidia_icd.json" ;;
      *)       cands="radeon_icd.json intel_icd.json nvidia_icd.json" ;;
    esac
    for icd in $cands; do
      [ -f "$ICD_DIR/$icd" ] && { pick="$ICD_DIR/$icd"; break; }
    done
  fi
  if [ -z "$pick" ]; then
    for icd in lvp_icd.x86_64.json lvp_icd.json; do
      [ -f "$ICD_DIR/$icd" ] && { pick="$ICD_DIR/$icd"; break; }
    done
  fi
  [ -n "$pick" ] && export VK_ICD_FILENAMES="$pick"
  [ -n "${GMA2_VERBOSE:-}" ] && echo "DRM driver: ${drm_driver:-none}; Vulkan ICD: ${pick:-none}"
fi

WINE="$HERE/usr/bin/wine"
APP_DIR="$PREFIX/drive_c/Program Files/MA Lighting Technologies/grandma/grandMA2 onPC"

install_payload() {
  local sys32="$PREFIX/drive_c/windows/system32"
  mkdir -p "$sys32"
  for dll in d3d9 d3d11 dxgi; do
    [ -f "$HERE/dxvk/$dll.dll" ] && cp -f "$HERE/dxvk/$dll.dll" "$sys32/$dll.dll"
  done
  for key in d3d9 d3d11 dxgi; do
    "$WINE" reg add 'HKCU\Software\Wine\DllOverrides' /v "$key" /d native /f >/dev/null 2>&1 || true
  done
  "$WINE" reg add 'HKCU\Software\Wine\Direct3D' /v renderer /d vulkan /f >/dev/null 2>&1 || true
  # nsiproxy + NDIS: without them Wine reports zero adapters and MA-Net crashes
  # the whole application with ACCESS_VIOLATION.
  local svc exe rkey
  for svc in nsiproxy NDIS; do
    exe="$svc"; [ "$svc" = "NDIS" ] && exe="ndis"
    rkey="HKLM\\System\\CurrentControlSet\\Services\\$svc"
    "$WINE" reg add "$rkey" /v Description    /d "$svc service" /f >/dev/null 2>&1 || true
    "$WINE" reg add "$rkey" /v DisplayName    /d "$svc" /f >/dev/null 2>&1 || true
    "$WINE" reg add "$rkey" /v ServiceBinary  /d "C:\\windows\\system32\\drivers\\$exe.sys" /f >/dev/null 2>&1 || true
    "$WINE" reg add "$rkey" /v ServiceType    /t REG_DWORD /d 1 /f >/dev/null 2>&1 || true
    "$WINE" reg add "$rkey" /v StartType      /t REG_DWORD /d 1 /f >/dev/null 2>&1 || true
    "$WINE" reg add "$rkey" /v ErrorControl   /t REG_DWORD /d 1 /f >/dev/null 2>&1 || true
    "$WINE" reg add "$rkey" /v Tag            /t REG_DWORD /d 1 /f >/dev/null 2>&1 || true
    "$WINE" reg add "$rkey" /v LoadOrderGroup /d "System Bus Extender" /f >/dev/null 2>&1 || true
  done
  if [ -d "$HERE/grandma-programdata" ]; then
    mkdir -p "$PREFIX/drive_c/ProgramData/MA Lighting Technologies"
    cp -a "$HERE/grandma-programdata/." \
          "$PREFIX/drive_c/ProgramData/MA Lighting Technologies/" 2>/dev/null || true
  fi
}

if [ ! -f "$PREFIX/system.reg" ]; then
  echo "First run: creating Wine prefix in $PREFIX (this takes a few minutes)..."
  timeout 900 "$WINE" wineboot >/dev/null 2>&1 || true
fi

if [ ! -f "$APP_DIR/gma2onpc.exe" ]; then
  echo "Installing grandMA2 onPC into the prefix..."
  mkdir -p "$(dirname "$APP_DIR")"
  cp -a "$HERE/grandma" "$APP_DIR"
  install_payload
fi

cd "$APP_DIR" || exit 1
exec "$WINE" gma2onpc.exe "$@"
APPRUN
chmod 755 "$APPDIR/AppRun"

cat > "$APPDIR/grandma2-onpc.desktop" <<DESK
[Desktop Entry]
Type=Application
Name=grandMA2 onPC
Comment=grandMA2 onPC ${APPVER:-3.9.63.11} on Linux (bundled Wine)
Exec=AppRun
Icon=grandma2-onpc
Categories=AudioVideo;Graphics;Utility;
Terminal=false
DESK

log "Installing icon"
ICON_SRC="$(dirname "$(readlink -f "$0")")/assets/grandma2-onpc.png"
[ -f "$ICON_SRC" ] || ICON_SRC="$PWD/assets/grandma2-onpc.png"
[ -f "$ICON_SRC" ] && cp -f "$ICON_SRC" "$APPDIR/grandma2-onpc.png" \
  || die "icon not found (assets/grandma2-onpc.png)"

log "Downloading appimagetool"
if [ ! -x "$WORK/appimagetool" ]; then
  curl -fL --retry 3 -o "$WORK/appimagetool" \
    "https://github.com/AppImage/AppImageKit/releases/download/continuous/appimagetool-x86_64.AppImage" \
    || die "could not download appimagetool"
  chmod +x "$WORK/appimagetool"
fi

log "Building AppImage"
rm -f "$OUT"
ARCH=x86_64 "$WORK/appimagetool" --appimage-extract-and-run \
  --no-appstream "$APPDIR" "$OUT" >/dev/null 2>&1 \
  || { ARCH=x86_64 "$WORK/appimagetool" --appimage-extract-and-run --no-appstream "$APPDIR" "$OUT"; die "appimagetool failed"; }

log "Done: $OUT ($(du -h "$OUT" | cut -f1))"
echo
echo "Run it:"
echo "    $OUT"
echo
echo "Emulate a fresh user (clean prefix):"
echo "    GMA2_PREFIX=\$(mktemp -d) $OUT --appimage-extract-and-run"
