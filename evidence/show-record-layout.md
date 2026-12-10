# Verified structural show-record facts

Target: installed Windows `gma2onpc.exe`, SHA-256 `06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924`.
All target analysis below is static. No original executable or initializer was run.

## Top-level record framing

Following the 12-byte `MA DATA` envelope, a top-level object starts with a little-endian 32-bit class ID, followed by an **absolute uncompressed end offset**. This is not a relative length. The end-offset field is 32-bit below normalized version **2.7.83.0**, and 64-bit from that version onward; the build byte is ignored by the original threshold test.

Evidence:
- `14011e6a0` scans IDs/endpoints to find class 2 and skips unrelated objects by absolute seek (`show-info-reader.txt`).
- `1401760c0` reads the endpoint before deserializing each object; `140175f70` checks the resulting absolute position against it (`show-record-reader.txt`, `show-object-base.txt`).
- `14011dbf0` reads top-level class IDs until EOF and obtains the associated object through `14011cdd0` (`show-object-factory.txt`, `show-root-selection.txt`).
- `140175d50` reads a signed child count and child class IDs; child class 0 is a null slot **without a following object record**. This is a separate child grammar, not evidence that a root ID 0 is valid.

Native `index_show_roots` covers root framing only. Unknown nonzero class IDs remain indexed without inventing their meaning. It rejects truncated headers, endpoints before the payload or beyond EOF, unsupported null roots, and configured record-count overflow. It does not instantiate objects, validate their properties, traverse arbitrary child trees, or claim the show can run.

Official shipped demo receipts:
- `native-rpu-show-roots.json`: stored format 1.2.0.0, **29** top-level records, full coverage through byte **299105**. Class IDs 69 and 83 do not have a recovered current descriptor.
- `native-start-show-roots.json`: stored format 3.0.0.0, **45** top-level records, full coverage through byte **949562**. Class ID 83 lacks a recovered current descriptor.
- Missing historical class names are emitted as JSON null, not guessed.

## Static class catalogue recovery

`140173910` registers descriptors into a table at `DAT_1416e17f0`. The descriptor layout used there and by `140174ed0` includes:
- +0x08: class ID
- +0x10: static internal class-name pointer
- +0x18: factory pointer
- +0x20: parent descriptor pointer
- +0x30: identity category (used by `14017a7b0`)

`RegistryReport.java` examined the **547 containing initializer functions** that reference this registration routine. It decompiled each and recovered only constant assignments from high P-code; it did not emulate initializers. The first initializer also has retained P-code for inspection. Recovery completed within its bound with no unresolved/incomplete rows.

`show-registry.tsv` records **292 primary DB descriptors** with nonzero IDs and **255 CMD descriptors** with initial ID zero. The registration routine can copy IDs/categories into related descriptors; zero-ID command rows are **not** interpreted as 255 distinct serialized classes. Registration order and full runtime factory selection are not established by this report.

Examples proven by the recovered constant assignments:
- 2: DB_ROOT_START
- 3: DB_TIMECONFIG
- 4: DB_GLOBAL_SETTINGS
- 17: DB_NETWORK_CONFIG (not fixture data)
- 27: DB_SETUP
- 62: DB_PRESET_POOL_COLLECT_COLLECT
- 116: DB_USER_PROFILE_COLLECT
- 196: DB_GEL_POOL_COLLECT

`tools/generate-class-catalog.cjs` validates unique nonzero DB IDs and generates the native constexpr catalogue. It excludes command aliases, includes the TSV SHA-256, and supports `--check`. This catalogue is factual naming metadata, **not an implementation of those classes**.

## Next serialization boundaries

`1401760c0` invokes:
1. `140175b80`: conditional object identity words, with class/category and version-dependent rules (`14017a7b0`).
2. `140175a10`: base header of 16, 20, or 24 bytes depending on format version. Exact field semantics remain partially unknown.
3. `140175cb0`: optional 16-byte extra field controlled by flag 0x4000.
4. Virtual method +0x278: class-specific property serialization.
5. `140175d50`: child traversal unless flags/stream mode suppress it.
6. `140175f70`: exact end-position check.

For DB_ROOT_START, factory `1402d64f0` -> constructor `1402d6540` installs vtable `140e09498`. Slot +0x278 resolves to `1402d66d0` (`show-root-start-methods.txt`). This property reader delegates string handling to `140339300`, an eight-byte packed time field to `1403807c0`, and versioned inherited properties to `14016e010` (`show-root-primitives.txt`).

`140339300` uses a 32-bit little-endian string length, strips a high-byte 'S' marker when present, treats signed nonpositive values as null, and reads exactly the remaining positive length in bytes. The native `BinaryReader` now implements this byte-level grammar, without assuming UTF-8 or removing embedded NUL. Unlike the permissive original short-read branches, it strictly rejects truncated fields and oversized requests. A caller must keep its non-owning byte view alive. This primitive is not a full property schema or text-encoding specification.

## Reflective property schema recovery (metadata, not a show implementation)

`show-property-registry.txt` adds evidence for a potentially broader recovery route than hand-writing every class-specific reader:
- `140332ee0` consumes a descriptor array from the class descriptor's +0xb8 pointer, stepping **0x90 bytes** per property until the signed 32-bit field at property +4 is **-1**.
- It also inherits properties from the related parent schema. This does not yet establish property-type enum semantics or the binary field order of every class.
- Example class initializer `140010f10` points at property array `1417aa190`. The on-disk array is initially zeroed; `140010980` fills it at CRT initialization. Its retained pseudocode is in `show-static-property-example.txt`.
- This initializer contains constant property name pointers (+0x10), scalar type/flag fields, and apparent object offsets (+0x38; examples 0x1b0/0x1b4/0x1b8). Those offsets are research leads, not a fully validated native memory layout.

`PropertySchemaReport.java` subsequently applied bounded high-P-code recovery with combined stores, explicit constructor effects, sparse Windows ABI signatures, and a verified identity-stub preservation rule. It did not execute vendor initializers. The retained `property-schema.tsv` footer reports **classes_examined=292 properties_recovered=723 unresolved_arrays=0**. This counts recovered metadata rows, not executable class implementations or validated property-type semantics.

One field remains unknown: class 55 `DB_3D_MODEL`, property index 27 at `1417add90`, `BeamDiameterAtOffset`, raw flags `?`, initializer `140015380`. Type enums, runtime selection, parent-property ordering and binary field order are still not established. The report's zero unresolved-array count does not mean zero unknown values. Even a complete reflective property catalogue would not itself implement programmer, effects, playback, UI, networking, or hardware behavior.

## Bounded root-start and history decoders

`read_root_start` explicitly supports stored formats **1.2.0.0** and **3.0.0.0** only. It reads the verified base-header size (16/24 bytes), optional 16-byte extra field under flag `0x4000`, opaque scalars/packed time words, exact MA strings, and version-gated inherited info. Child framing preserves null slots and unknown IDs; flag `0x20000000` suppresses child traversal. Unknown child payloads are not interpreted as implemented objects.

The 3.0.0.0 demo has seven `DB_SHOW_HISTORY` (class 258) children at absolute header offsets **92, 212, 300, 383, 466, 549, 632**, ending at byte **715**. `read_show_history` is gated to stored format 3.0.0.0, validates its supplied record against actual class-ID/endpoint bytes, decodes its base and class-specific fields, inherited info and child framing, and requires an exact end position. Evidence is retained in `show-history-constructor.txt` and `show-history-and-notes-methods.txt`; the property method is `1402d7640` and inherited info-list reader is `1401a3de0`.

The latest vendor-demo test asserts all seven histories were decoded; the first has normalized nested producer version **2.8.0.0**, a 20-byte filename string (`gma2_start_show` followed by five NUL bytes), and the info note `Showfile Created`. Producer version is distinct from outer stored format and installed app version. Tests also reject invalid history record types/bounds/header agreement and configured info-count overflow. These decoders neither load the complete show nor implement editing, scene saving, or playback.

## Verification scope

The show-reader-only snapshot receipts, `native-history-final-normal.log` and `native-history-final-sanitize.log`, record actual rebuilds of that snapshot's history assertions on **2026-12-05** and **6/6** passing CTest checks in each configuration. The sanitizer build uses AddressSanitizer, UndefinedBehaviorSanitizer, `-fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wconversion -Werror`. Both logs identify the running WSL2 Linux kernel and SHA-256 hashes of `tests/root_start_tests.cpp`, `src/root_start.cpp`, `include/gma2/root_start.hpp` and `CMakeLists.txt`.

The six show-reader checks are `container-unit`, `binary-reader-unit`, `record-unit`, `root-start-unit`, `record-vendor-demos`, and `root-start-vendor-demos`. The two vendor-demo checks are conditional on both shipped demo inputs being present; these receipts show they actually ran, rather than silently accepting a smaller suite. `tools/generate-class-catalog.cjs --check` was also re-run successfully against the retained 292-descriptor evidence.

Current combined-suite receipts `native-effect-curve-{normal,sanitize,release}.log` subsequently record **7/7** checks in each configuration, adding `effect-curve-unit` to these six. The root-start fixture's zero-fill construction was rewritten after a strict Release warning; all three configurations were rerun with the current fixture and retained source hashes. See `effect-curve-layout.md` for that arithmetic component's separate scope. `native-binary-reader-verification.log` and earlier root/history receipts remain historical evidence for earlier snapshots. An earlier strict-build failure in `native-record-build-tests.log` exposed test-only warning issues that were fixed and rechecked; the failed log is retained, not presented as success.

The tests cover framing threshold boundaries, malformed endpoints and truncation, configured record limits, unknown IDs, catalogue lookups, both official demo indices, little-endian primitives, null/marked/unmarked strings, arbitrary byte preservation, string limits and non-advancement after failed fixed-length reads. They do not prove grandMA2 workflow/engine compatibility, graphics, networking, hardware output, a real Arch desktop session, or AppImage readiness.
