# AppImage route — verified 2026-12-06

## Result
`build-appimage.sh` produces a single self-contained file (~308 MB) that runs
grandMA2 onPC with **no system Wine, no root, no Windows**.

    chmod +x grandMA2-onPC-3.9.63.11-x86_64.AppImage
    ./grandMA2-onPC-3.9.63.11-x86_64.AppImage

## What is bundled
- portable Wine 11.23 **amd64-wow64** (Kron4ek/Wine-Builds) — chosen because the
  plain amd64 build needs a 32-bit loader (`/lib/ld-linux.so.2`) which a
  multilib-less Arch does not have.
- DXVK 2.5.3 (d3d9/d3d11/dxgi) — fixes the black area on window resize.
- grandMA2 onPC program folder + optional ProgramData (fixtures/settings/shows).
- AppRun launcher: creates the Wine prefix on first run, installs the program,
  registers nsiproxy + NDIS, writes DllOverrides, picks a Vulkan ICD.

## Verified from a clean prefix (fresh-user condition)
    GMA2_PREFIX=/root/fp3 ./grandMA2-test.AppImage --appimage-extract-and-run
- process alive, window `grandMA2 onPC` 1352x800 mapped;
- `Device : llvmpipe (LLVM 23.1.5, 256 bits)` — DXVK running;
- fill measured from window captures: 1352x800 = 100%, 1416x802 = 100%,
  900x600 = 88% (small window, UI simply does not fill it).

## Bugs found and fixed while building
1. **zstd squashfs rejected** — hand-packing with `mksquashfs -comp zstd` plus a
   separately downloaded runtime gave
   `Squashfs image uses (null) compression, this version supports only xz, zlib`.
   Fix: use `appimagetool`, which embeds its own matching runtime.
2. **Desktop entry rejected** — `Categories=AudioVideo;Lighting;` is invalid
   (`Lighting` is not a registered main category). Fix: `AudioVideo;Graphics;Utility;`.
3. **Missing icon** — appimagetool refuses without `<name>.png`. Fix: icon in
   `assets/grandma2-onpc.png`.
4. **Wrong Vulkan ICD picked** — the launcher chose `radeon_icd.json` because the
   file exists. Under WSL `/dev/dri/card0` is backed by `faux_driver`, so DXVK
   aborted with `Unhandled exception 0x20474343` / `dxvk::DxvkError`.
   Fix: read the real DRM driver from `/sys/class/drm/card*/device/driver`, use a
   hardware ICD only for a genuine driver, else fall back to lavapipe; allow
   `GMA2_ICD=` override.

## Distribution constraint (important)
The official installer `gMA2onPC_v3.9.63.11.exe` (527 MB) is **not publicly
downloadable**: the MA Lighting asset URL returns `HTTP 401` without a logged-in
session. Its signed link is
`xom.malighting.com/xom-rest/assets/7ad4e382-.../content?access_token=...`.
Therefore neither the installer nor the AppImage can fetch onPC automatically for
the user. Both take an already-extracted program folder via `--source`.
Consequence: the AppImage cannot be redistributed legally without MA Lighting's
permission, since it would contain their binaries.

## Published
https://github.com/zxcPlaton/GrandMA_for_Arch_Linux — commits
`54a764d` (Wine setup), `b120657` (LF + exec bits), `aaef107` (AppImage build).
