# grandMA2 onPC 3.9.63.11 on Arch Linux (Wine 11.23) — working state

Date: 2026-12-06. Prefix: `/root/gma2-wine/final` (win64). WSL distro: GrandMA-Arch-Research.

## What actually works now (verified)
- App starts, loads show data, reaches `New data status 'Show loaded'`.
- Main window **grandMA2 onPC** 1352x800 is mapped on X display `:0` and renders the real UI:
  607 unique colors, background `(26,26,26)`, grandMA accent orange `(232,169,1)` ~19k px.
  Screenshot: `evidence/wine-onpc-ui-2026-12-06.png`.
- Process stays alive, no new crashlog for >20 min, watchdog_status written.
- Installed data tree copied: `ProgramData/MA Lighting Technologies` (154M, fixture library, settings).

## Root cause of the old MA-Net crash (solved)
`ManetSocket : Primary interface(<unk>) is down ... Using fallback 21007F` then
`ACCESS_VIOLATION`. Cause was NOT the app: Wine's `GetAdaptersInfo` /
`GetAdaptersAddresses` returned **error 2 (no adapters)** because the Wine prefix had
**no `nsiproxy` service registered**. After registering it and running the wine.inf
DefaultInstall section, `nsiproxy` loads (`trace:nsi:DriverEntry`) and enumeration works:

    GetAdaptersAddresses(size probe)=111 size=2296
    GetAdaptersAddresses=0
    GetAdaptersInfo=0 count-size=11264

## Fix recipe (reproducible)
1. Fresh `WINEARCH=win64 wineboot`.
2. Copy app to `drive_c/Program Files/...` and user data to `drive_c/ProgramData/...`.
3. Disable Mono/Gecko installers: `WINEDLLOVERRIDES="mscoree=d;mshtml=d;winemenubuilder.exe=d"`.
4. Register NSI proxy driver in the prefix (this is what `wineboot` skipped):
   - `HKLM\System\CurrentControlSet\Services\nsiproxy` with `ServiceBinary=C:\windows\system32\drivers\nsiproxy.sys`,
     `ServiceType=1`, `StartType=1`, `ErrorControl=1`, `Tag=1`, `LoadOrderGroup=System Bus Extender`.
   - `HKLM\System\CurrentControlSet\Services\NDIS` (same shape).
5. Launch with `WINEDEBUG=-all` on a real X display (WSLg `:0`).

Helper: `tools/wine-onpc-run.sh {start|stop|status|shot|doctor}`.

## Still open / not verified
- UI interaction not yet exercised (buttons, command line, programmer keys).
- Remaining log noise: `PluginApp has destroyed components` after start, backlight `/sys` probing.
- No audio (`/dev/snd/seq` absent in WSL) — audio paths unverified.
- Multicast `AddMembership 236.4.1.0 ... No Cable` may still limit MA-Net sessions between machines.
- Performance: ~110% CPU on one core (software rasterizer, no DRI3 in WSLg).
- Multi-computer operation, DMX/USB hardware, and console parity remain unverified.

## Fix 2: black area on window resize (solved 2026-12-06)
Symptom: at the default 1352x800 window the UI renders correctly, but enlarging /
maximizing leaves a large black region — content stays at the old surface size.

Cause: Wine's **builtin wined3d does not recreate the D3D9 swapchain** on resize.
The window grows, the backbuffer does not.

Fix: install **DXVK v2.5.3** d3d9/dxgi/d3d11 into `drive_c/windows/system32` and force
native (`WINEDLLOVERRIDES=...;d3d9,d3d11,dxgi=n`). WSLg exposes no hardware Vulkan,
so lavapipe is used:

    pacman -S vulkan-swrast
    VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
    wine reg add 'HKCU\Software\Wine\Direct3D' /v renderer /d vulkan /f

Verified fill ratios measured from window captures (non-black rows / height):

    1908x1107 -> 100%
    1914x1130 -> 100%
    1000x600  ->  98%
    1914x1130 -> 100%   (after shrinking, back to full)
Screenshot: evidence/wine-onpc-dxvk-resized.png

Notes:
- Without lavapipe DXVK aborts: `dxvk::DxvkError` / `0x20474343` — no Vulkan device.
- Wine virtual desktop (`wine explorer /desktop=...`) also avoids the black area but
  fixes the window size, so it is a workaround, not a fix.
- `tools/wine-onpc-run.sh doctor` reports the nsiproxy and DXVK state.
