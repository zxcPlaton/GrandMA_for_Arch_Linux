# Native show reader — first working independent component (2026-12-06)

No Wine, no Windows, no vendor binary execution. Pure C++20 + zlib.

## What it does
`gma2-show` opens a real grandMA2 show file and reports its structure and stored
text. It is a reader: it does not run the console, render a UI, or write shows.

    gma2-show <show>                summary
    gma2-show --objects <show>      top-level objects with class names
    gma2-show --strings <show>      text fields per object
    gma2-show --class <id> <show>   filter to one class

## Verified against real vendor shows
| Show | Version | Objects | Text fields |
|---|---|---|---|
| rpu demo show.show.gz | 1.2.0.0 | 29 | 2661 |
| gma2_start_show.show.gz | 3.0.0.0 | 45 | 26500 |

Real recovered content, not noise:
- `rpu demo show` (show name), `/media/sdb1/gma2shows` (show path)
- station names: `2_Light`, `2_Ultra`, `3d_1_Showroom`, `3d-1-Demoraum`, `2_RPU`, `Guest`
- `gma2_start_show` / `Showfile Created` in DB_ROOT_START
- `/media/sdb/gma2/shows`, `Default` in DB_LOCAL_SETTINGS

## String grammar — from decompilation, not guessing
`gma2onpc.exe 140339300` (evidence `show-root-primitives.txt`):
a 32-bit little-endian byte length followed by exactly that many bytes; a
nonpositive length is null; a high-byte 'S' marker is stripped.

Implemented as `scan_length_prefixed` and treated as authoritative.

## A real bug the sanitizer caught
First implementation fell back to heuristic printable-run scanning when no
length-prefixed field validated. Under ASan/UBSan, `test_skips_truncated_field`
failed: a truncated field (claims 100 bytes, has 5) was "recovered" as junk text
by the heuristic. Fix: **removed the heuristic fallback entirely** and deleted
the dead `scan_ascii` / `scan_utf16le` code. If a payload has no valid fields, it
has no fields. Tests 9/9 pass in both Release and ASan/UBSan builds, 0 warnings
under `-Wall -Wextra -Wpedantic -Wconversion`.

## CLI strings claim — honest boundary
The `ascii`/`utf16` column in `--strings` output is currently always reported as
`ascii` because only the length-prefixed ASCII grammar is implemented. UTF-16
payload support is NOT implemented; the field exists for future work.

## Tests
`tests/show_file_tests.cpp`: zero length is null; truncated field rejected;
embedded NUL rejected; mostly-high-byte field rejected; consecutive fields found;
out-of-range range rejected; plus both real shows when passed as arguments.
CTest: `show-file-unit`, `show-file-vendor-demos`.
