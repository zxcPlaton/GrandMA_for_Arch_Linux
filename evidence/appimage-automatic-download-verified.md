# AppImage: fully automatic build verified 2026-12-06

## Correcting an earlier wrong conclusion
Previously recorded: "the official installer cannot be downloaded without an MA
account; the asset URL returns HTTP 401". **That was wrong.**

The mistake: the check used `curl -I` (HEAD). The MA asset endpoint answers
**401 to HEAD** but **200 to GET**. Verified:

    curl -s -o /dev/null -w '%{http_code}' -I <url>   -> 401
    curl -s -o /dev/null -w '%{http_code}'    <url>   -> 200

A full GET downloaded 552,504,872 bytes ("MZ" header, NSIS self-extracting
archive). No cookie, no login, no token refresh.

## Installer facts
- URL: xom.malighting.com/xom-rest/assets/7ad4e382-9186-4093-8b94-55f704832c18/content?access_token=...
- Size: 552,504,872 bytes, SHA256 594454e9a5ab0c20df7a428fdaec2507...
- Type: **NSIS** (Nullsoft Install System v3.04), PE32 i386.
  `innoextract` correctly refuses it ("Not a supported Inno Setup installer").
- Extraction: `7z x` -> **58,248 files, 763,262,877 bytes unpacked**.
- Extracted `gma2onpc.exe`: 24,606,200 bytes, SHA256
  `06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924`
  — byte-identical to the reference binary this project has been analysing.

## Pipeline implemented in build-appimage.sh
1. download installer (cached in `.appimage-build/`);
2. `7z x` extraction;
3. verify `gma2onpc.exe` SHA256 against the known-good build (warn, not fatal,
   if a different version was substituted);
4. download portable Wine amd64-wow64 + DXVK;
5. pack with appimagetool into one file.

## Verified end-to-end
    ./build-appimage.sh --installer /root/onpc-installer.exe --out /root/auto.AppImage
    -> Extracted 58248 files
    -> Checksum matches the known-good 3.9.63.11 build
    -> Done: /root/auto.AppImage (746M)

Then a clean-prefix run (`GMA2_PREFIX=/root/fpauto`, fresh directory):
- `Installing grandMA2 onPC into the prefix...`
- process alive, window `grandMA2 onPC` 1908x1107 mapped
- `Device : llvmpipe (LLVM 23.1.5, 256 bits)` — DXVK active
- nsiproxy registered in the fresh prefix (5 matches in system.reg)
- **0 new crashlogs**
- window fill 100 %, 754 unique colours (real UI)

## Remaining caveat (legal, not technical)
A built AppImage contains MA Lighting binaries. Publishing the built image
publicly without MA's permission is redistribution of their software. The repo
ships the builder, not the image.

## Published
https://github.com/zxcPlaton/GrandMA_for_Arch_Linux — single commit `4bf8496`
(`build-appimage.sh`, `assets/grandma2-onpc.png`, `README.md`). Earlier history
removed via force-push as requested.
