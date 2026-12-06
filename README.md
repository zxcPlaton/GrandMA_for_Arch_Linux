# grandMA2 native Linux port — work in progress

## Objective and completion boundary
Port the installed **grandMA2 onPC 3.9.63.11** to **Arch Linux**, native **x86-64**, without Wine, for multiple computers rather than one fixed PC. Preserve the full original functionality and original supported-device scope. The user states creator authorization and no source-code access or creator assistance.

The user intends public GitHub publication. **AppImage is a candidate, not a mandatory or selected packaging format**; packaging must follow a working implementation and redistribution review. Initial workflow validation priorities are the programmer, effects, and saving scenes; the exact scene/preset/cue/showfile reference behavior still needs to be tied to original documentation and tests. These priorities do not narrow the final scope. The user will personally test several functions with real equipment later; until results are supplied, those interoperability checks remain unverified. A supported desktop/GPU/runtime baseline and broader device coverage still need explicit validation.

**The goal is NOT complete.** This directory contains research, tooling, bounded native format/metadata readers, and an initial effect-form computation library. There is no working grandMA2 UI, playback engine, complete show parser, hardware implementation, or AppImage. The diagnostic executable is not a replacement application.

## Current verified progress
- Windows EXE and adjacent plugin identified by SHA-256 and PE imports/exports.
- Working Ghidra 12.2 installed separately under `toolchain/` from a verified official archive. Headless import, script compilation, decompilation and project save succeeded. The bounded EXE analysis was incomplete (timeout); it recovered 62,221 function entries, not 62,221 verified implementations.
- Matching official console network-update acquired and inspected read-only: ext2 filesystem, application tar, kernel with embedded CPIO rootfs. No console installer or startup script was executed.
- Protected Linux application `gma2_64` identified; it starts with `7f 47 4d 41` (GMA), not ELF magic. It is not directly executable as an ordinary ELF on Arch. Console startup checks an attached hardware licence. Limited `gmad` decompilation exposes header transformations and a cryptographic dispatch; compatibility and a lawful usable desktop execution route remain unproven.
- Dedicated **WSL2 distribution `GrandMA-Arch-Research`**, imported from the official Arch bootstrap after SHA-256 verification. GCC 16.2.1, CMake 4.5.1, Python 3.14.10, Ninja, X11/Mesa/Xvfb installed. A native ELF build/run check returned its expected exit code.
- C++20 library `gma2_container` implements the generic `MA DATA` envelope signature, modern/legacy version decoding, raw/gzip reading, CRC/truncation rejection and bounded decompression. Source evidence: original EXE functions `140328bf0`, `140328e90`, `140327f50`; retained in `evidence/show-header-functions.txt`.
- Native GCC build and CTest suite passed on Arch. Two official demo envelopes were decoded successfully: `rpu demo show.show.gz` -> version `1.2.0.0`, 299105 bytes; `gma2_start_show.show.gz` -> `3.0.0.0`, 949562 bytes. These are stored show-format versions, NOT the installed application's version.
- Native root-record indexing now handles absolute 32/64-bit endpoints and their **2.7.83.0** transition, rejects malformed bounds, and covers the two official demos to EOF: **29** and **45** top-level records respectively. Unknown historical IDs are preserved, not assigned guessed meanings. Arbitrary object properties/children are not decoded; the limited root-start/history decoders below are separate from a complete show model.
- Static Ghidra constant recovery across 547 initializer functions recovered **292 nonzero DB class descriptors** and 255 zero-ID command descriptors. A generated native catalogue names recovered DB IDs (for example 17 = `DB_NETWORK_CONFIG`, 27 = `DB_SETUP`). This is metadata, not implementations of those classes. `tools/generate-class-catalog.cjs --check` validates reproducibility against the retained evidence.
- A bounded, non-owning `BinaryReader` now provides little-endian fields and the original string-length grammar recovered from `140339300`, including the optional high-byte 'S' marker, null strings, exact byte preservation and allocation limits. The root indexer uses it; property-class decoders remain unfinished.
- Bounded metadata decoding now covers `DB_ROOT_START` for stored formats **1.2.0.0** and **3.0.0.0**, plus `DB_SHOW_HISTORY` for **3.0.0.0** only. The modern shipped demo's seven history objects are decoded through their exact ends, including nested producer version **2.8.0.0**, exact filename bytes/NUL padding, and the `Showfile Created` info note. Other versions are explicitly rejected; scalar meanings remain opaque where unproven, and arbitrary child classes are not decoded.
- Static property-schema extraction examined **292** DB classes and recovered **723** property rows with **zero unresolved arrays** in the retained report, but one raw-flags field remains unknown (`DB_3D_MODEL.BeamDiameterAtOffset`). Names, raw types/flags, and offsets are research metadata, not established serialization order, a full schema implementation, or application behavior.
- Native `gma2_effects` now computes the original subform's **8192-sample** table from sorted runtime cubic segments, with inclusive `i/8191` sampling, period/hold boundary selection, binary32 Horner arithmetic and `[0,1]` saturation. Evidence includes original `1402ca2e0` disassembly and independently decoded PE constants; see `evidence/effect-curve-layout.md`. Control-point/spline coefficient generation, playback, fixture/layer composition and programmer integration remain unimplemented. This is executable math, not a complete effect engine or a decoded show-form loader.
- The latest sources passed **7/7** CTest checks in ordinary Debug, ASan/UBSan with strict warnings/`-Werror`, and optimized Release on **2026-12-05**. Receipts: `evidence/native-effect-curve-{normal,sanitize,release}.log`, including source hashes. The added curve test includes independent numeric vectors, a full-table reference sweep and malformed inputs; both official demo integration checks actually ran. The first strict Release attempt failed on a root-start fixture zero-fill warning; the fixture was rewritten to append zero bytes, without disabling diagnostics, and all three configurations were rerun. Failed log retained as `native-effect-curve-release-failed.log`. Earlier 3/4/6-test receipts are historical, not proof for later edits.

## Native port (`gma2-port`)
An independent reimplementation in its own Xlib window: no Wine, no Windows binaries, no
Qt/GTK/SDL. Dependencies are `libX11`, `libz`, `libc`, `libstdc++`. Current scope is a
**read-only show browser**, which is not the console: there is no programmer, Store,
playback, effects engine, DMX, MA-Net or show saving.

```sh
/root/gm2build/gma2-port 'shows/mean girls.show.gz'   # interactive window
/root/gm2build/gma2-port --check 'show.show.gz'        # dump rows, no display
/root/gm2build/gma2-port-offscreen frame.png           # render to PNG, no display
```

Verified against a real 3.9.60.38 show (`mean girls`): typically 95 sequences and 314
cues become 409 browsable rows; the object tree decodes to 13395 nodes at depth 7.
Navigation (arrow/page keys, selection clamping, scroll follow, case-insensitive filter)
lives in `port/src/browser.cpp` with no X11 dependency and is covered by `browser-unit`.
Details and pixel audits: `evidence/native-cue-browser.md`.

Known limits, stated rather than papered over: modern (3.9.x) cue **names** are not
recovered and display as `CUE n`; the next field of that format was measured and no
single offset fits, recorded as a negative result in
`evidence/native-modern-cue-layout-experiment.md`. There is no text-entry widget yet, so
filtering is exercised through `--check`/the browser API rather than typed into the window.

## Build the implemented components
Inside the dedicated Arch distribution:

```sh
cd /mnt/c/Users/mman9/grandma2-linux-research
cmake -S . -B /root/grandma2-build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build /root/grandma2-build
ctest --test-dir /root/grandma2-build --output-on-failure
/root/grandma2-build/gma2-container-inspect 'vendor/gma2/demoshows/rpu demo show.show.gz'
/root/grandma2-build/gma2-container-inspect --roots vendor/gma2/demoshows/gma2_start_show.show.gz
```

`gma2-container-inspect` is deliberately labelled a diagnostic; `--roots` indexes object record boundaries and recovered class names, but does not instantiate/load the show model. `arch/setup.sh` documents the isolated development environment setup. The `.clangd` file is a local Windows-editor configuration using this WSL distribution's header tree, not a Linux build requirement.

## Evidence and tools
- `evidence/pe-inventory.json`: complete output of the custom PE reader for both input images, including SHA-256, sections, normal imports, named exports, bounded selected strings with file offsets.
- `evidence/ghidra-first-pass.txt`: initial EXE decompilation and import references.
- `evidence/gmad-*.txt`: bounded code extracts and references; not full behavioral specifications.
- `evidence/show-record-layout.md`, `show-registry.tsv`, `property-schema.tsv` and adjacent decompilation reports: framing, class/property metadata, and bounded root-start/history recovery. `native-*-show-roots.json` retain native diagnostic outputs. `native-history-final-{normal,sanitize}.log` verify the earlier history snapshot; current seven-test receipts are `native-effect-curve-{normal,sanitize,release}.log`.
- `evidence/effect-curve-layout.md`, `effect-curve-build.txt`, `effect-curve-instructions.txt`: native curve computation, original static arithmetic, numeric reference provenance and explicit remaining engine boundaries.
- `evidence/console-files.json`, `console-tar-files.txt`, `initramfs-files.json`: read-only inventories.
- `evidence/arch-setup.log`, `arch-toolchain-verification.txt`, `native-build-and-tests.log`, `native-demo-container-checks.txt`: environment/build/test receipts. WSL may prefix mixed-encoding warning text.
- `tools/inspect-pe.cjs`, `ext2-read.cjs`, `cpio-read.cjs`: offline readers; they do not execute targets. CPIO extraction skips device nodes and links.
- `tools/strip-bootstrap.cjs`: rebases the official bootstrap tar for WSL without extracting Linux links onto NTFS.
- `tools/*.java`: static Ghidra reporting scripts. A successful headless process exit alone is insufficient: inspect script output and logs for script exceptions.
- `ghidra/grandma2.gpr` and associated repository: persisted analysis database.

## Input identity
Installation: `C:/Program Files/MA Lighting Technologies/grandma/grandMA2 onPC 3.9.63.11`.

- `gma2onpc.exe`: `06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924`
- `dll_gma3_plugin.dll`: `763eadcc95b0151ef72efac413e97674ab078462947909bc8b05c69b43a45c68`

Both are x86-64 PE32+. Application version originates from the Windows installation entry, not a decoded executable version resource.

Observed main imports include Direct3D9/D3DX, DirectInput, DirectSound, WinUSB and Winsock. Plugin export names include commands, Lua, faders and LEDs; signatures and semantics remain to be recovered. String matches alone are navigation leads, not proof of behavior.

## Download provenance
- Ghidra: `https://github.com/NationalSecurityAgency/ghidra/releases/tag/Ghidra_12.2_build`; archive SHA-256 `2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67`, matches release API digest.
- The pre-existing `Downloads/ghidra_12.2_PUBLIC_20261016.zip` has a different hash and failed extraction. An attempted missing-file repair there failed on corrupt entries and added partial files; that tree is NOT the research toolchain. The verified separate tree under this project is used instead.
- MA console update: matching version from `https://www.malighting.com/downloads/products/grandma2/`; downloaded through the public asset link in that listing. Preserve the licence and ownership boundaries; do not redistribute vendor payloads by default.
- Arch: `https://geo.mirror.pkgbuild.com/iso/latest/`, bootstrap `2026.12.01`; SHA-256 `9aae9261f3cbbbec396f73ca0173834f0f451e33679ad753f1a80a0dec7eeb0c`, matches retained `arch-sha256sums.txt`.

## Tool limitations
REA is not connected as MCP. Its 7.0.0 npm metadata requires Node `^22.23.4 || ^24.22.1 || >=26.12.1`, but host Node is 24.20.0. One acquisition attempt timed out after the engine warning; no REA Evidence was obtained. Direct Ghidra research follows the installed skill's fallback guidance and is labelled as ordinary local evidence.

Windows-hosted LSP initially lacked the Linux standard-library and project include paths. Native GCC compilation and tests succeeded. Local `.clangd` now supplies the real Arch headers; direct clangd check parses the source but reports refactoring-tweak failures, while the managed session's diagnostic results remain stale/inconclusive for some files. Cached missing-header cascades were explicitly marked false positives with native build evidence; this is not a successful active LSP scan. Some newly opened/edited files now receive clean editor diagnostics, but full coverage is still not established. Do not claim a clean full LSP scan.

## Remaining requirements — all mandatory before goal completion
1. Recover and implement the complete application behavior needed for a real grandMA2 onPC port, not merely a header reader or UI mockup. Map serialization, object/state model, playback/timing, UI/rendering/input, plugins, media, networking and hardware boundaries.
2. Establish original-vs-port behavioral tests and compatibility corpus, using copies/synthetic inputs; do not modify user shows.
3. Implement native Linux platform backends and verify appropriate operational workflows. No Windows PE execution, Wine, or hidden VM fallback.
4. Exercise graphics on real Arch desktops and distinguish WSL checks from desktop/hardware verification. Retain the full original supported-device requirement; user testing of several functions is not proof of every device/protocol or every supported computer.
5. Select and produce an appropriate Linux distribution artifact only from a working implementation; AppImage remains optional. Verify launches and actual functions across the declared platform baseline, and resolve publication/licensing boundaries before public GitHub distribution. Do not bundle vendor payloads by default.

No installed grandMA executable was launched or modified. No user show content was analyzed or modified. Only shipped vendor demo files were decoded. No console script, kernel module, licence daemon or hardware output was executed.
