# Sequence -> cue hierarchy (2026-12-06, uncommitted work)

## What changed
`read_sequences` / `read_sequences_from` return, in show order:

```
SequenceEntry { position, header_offset, name, cues[] }
CueEntry      { position, header_offset, name }
```

A cue is attributed to the sequence it actually hangs under in the recovered
object tree, not to "the only sequence in the file".

## Verified output (rpu demo show)
```
ok: 1 sequence(s), 1 cue(s) attributed, matches flat scan
   seq 1 Channel 1 -> 1 cue(s)
      cue 1 Test Cannel 1
```

## Tests added
`test_sequence_cue_hierarchy`:
- sequence positions are contiguous from 1;
- cue positions are contiguous from 1 inside each sequence;
- a cue's header offset is not before its sequence's;
- **the total attributed cue count equals the flat class-95 scan** — the
  hierarchy may not silently lose or invent cues.

CTest **13/13** Release and **13/13** ASan+UBSan, 0 warnings.

## UI
The window now shows `sequence.position` in the right pool and
`sequence.position.cue.position` in the viewport, both with real names.
Capture: `evidence/port-ui-cue-hierarchy.png`.
Measured text pixels: viewport 183, right pool 131 (both non-empty).

## Also improved
The port previously decoded the show file twice (once for the tree, once for
sequences). `read_sequences_from(container, roots)` reuses one tree, so a show
is decoded once.

## Still NOT claimed
- Cue numbers as stored by the console: `position` is list order, not a
  decoded `cue number` field.
- Fade / delay / trigger values: offsets unproven; not read.
- Cross-references (e.g. an executor pointing at a sequence). Only the
  containment tree is known.

## Environment note
Ghidra 12.2 in this workspace is unusable: 19 jars including the OSGi
framework are zero-length (`ZipException: zip file is empty`), and the
included JDK must be >= 25. A working JDK 25 was installed, but the corrupt
jars block headless analysis, so the cue constructor's property array could
not be decompiled. The name offset therefore still rests on the class-93
schema proof, as documented in `native-cue-names.md`.
