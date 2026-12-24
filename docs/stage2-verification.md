# Independent port: verification of the playback and native-address stage

Date: 2026-12-24. Build source: `c85c4da70a03b795eabe90ab722a4c6fcb0ef13d` (the subsequent documentation commit does not change compiled source).

The first independent-show stage and the next playback/native-address changes were built together in **Release**, with GCC 14.2.0, CMake 4.5.1 and Ninja on Linux x86_64 (Debian 13 cloud environment). The final CTest run from this integrated build registered 58 tests:

```text
100% tests passed out of 58
Total Test time (real) = 4.04 sec
```

Notable scenarios, all starting from owned synthetic or independent-format data:

- `independent-cli`: empty show, patch, programmer, Store, executor modes, Save, fresh-process `--check`, Go, Pause, macro, exact byte-for-byte Save and PNG from the shared software renderer.
- `executor-functions-unit`: actual Console/DMX state through sparse backward/forward tracking, pause across delay/fade/Follow, isolation of simultaneous sequences, temporary Flash and authored fader restore, Toggle/Off, Save/Load and Assign Menu model.
- `native-patch-entrypoint`: creates two native-shaped containers; a nested valid channel block decodes address 367 rather than the old incorrect address 49, and a conflicting block contributes neither patch nor cue values.
- `cue-levels-unit`, `effect-unit`, `console-layout`: address validation and the extended scalar forms, including the formerly invalid Lfo selection.

The staged CMake installation (private `DESTDIR`, `/usr` prefix) produced `usr/bin/gma2-port`, `usr/bin/gma2-show`, the desktop entry and icon. The installed `gma2-port --new --check` reported version `gma2port-show 2`, one sequence and zero cues. `readelf -d` on the application listed only direct dependencies `libX11`, `libz`, `libstdc++`, `libm`, `libgcc_s`, `libc`. `bash -n packaging/PKGBUILD` passed; Python is a test-only package dependency.

Reproduce on a native Linux development installation with the X11 and zlib development files:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
build/gma2-port --new --check
```

## Not demonstrated by this suite

No original onPC executable or third-party show fixture was present in the cloud build. Vendor-demo tests are conditional and were not registered, and historical tests with optional local example files did not exercise those examples. There was no physical DMX or lighting hardware output; only synthetic state and local loopback networking tests. The cloud's X11 display setup was blocked, so the shared offscreen renderer and model tests do not establish interactive pointer/display equivalence. Arch-specific `makepkg` and a real Arch desktop were not available here. The standalone Linux binary and staged install are evidence of an independent implementation, not evidence of full onPC feature, visual, or hardware parity.

See [executor-functions.md](executor-functions.md), [native-address-consistency.md](native-address-consistency.md), [effect-form-subset.md](effect-form-subset.md) for precise supported scope and remaining limitations.
