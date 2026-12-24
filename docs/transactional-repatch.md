# Transactional repatch

R3 follow-up for independent and native-loaded shows.

A Patch address move copies the existing entry, preserving fixture name, internal
number, fixture ID, channel ID, actual footprint, type, inversion and channel
attribute map. Omitting Footprint is distinct from explicitly requesting 1.
An explicit compatible size may extend an untyped/custom fixture; shrinking over
a mapped attribute is refused. Named built-in profiles must agree with any explicit
footprint. A genuine type replacement uses the new profile and removes obsolete
custom offsets, but refuses when stored cues, presets, or active/tracked/preview
attribute values would be reinterpreted. The complete candidate patch is checked
for overlapping spans, positive identifiers/universes, and the 512-channel limit
before committing. Invalid/trailing Patch syntax also fails before mutation.

The current raw-channel namespace is absolute universe 1. Moving/resizing/changing
a fixture, or acquiring a new span, is refused if the affected old/new spans
intersect absolute raw cue, programmer, preview, tester or current playback
levels. This is a conservative boundary rather than a guessed remap of native
cue addresses. An unchanged patch is not refused just because raw levels exist.
Native Save still refuses unsupported patch edits; the independent text format
can preserve the exact edited identity and map. This does not establish a native
fixture mode conversion or address writer.

Both DMX click routes and the legacy type click require a single fixture
selection, never a raw Channel selection. Results reach the UI with actual status.

Targeted verification:
- independent-show-tests: custom fixture with name/IDs/size/type/map/inversion,
  multiple transactional negative operations, real active output moving from
  U1.12 to U2.42, preservation through independent Save/Load/Go, explicit type
  replacement and stale map removal, and raw span refusals.
- patch-tests and console-tests passed via relinking affected objects; their
  existing transport tests use local loopback, not physical hardware.
- synthetic native-shaped gzip directly loaded through Console; repatch address
  366 -> 400 refused, Go still produces byte 166 at original channel 367,
  no output at 400, own-format Save succeeds. Extended native-patch-entrypoint
  script repeats this via the actual offscreen executable when integrated.
- Main/Console/Command/Patch changed translation units passed syntax checks.

No actual native show, vendor application, physical output, or Arch/X11 acceptance
was involved in this checkout.
