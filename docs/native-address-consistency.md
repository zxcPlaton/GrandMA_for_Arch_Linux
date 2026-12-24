# Native patch/cue address consistency (audit §3.4)

This patch addresses the disagreement documented in docs/audit-2026-12-23-round3.md §3.4.
The earlier audit observed a cue referencing channel ID 366 at 65%; the old
subfixture +32 hypothesis gave address 50 while its DB_CHANNEL +28 field gave 367.
The audit established internal inconsistency, not physical correctness on onPC.

The existing read-side evidence identifies DB_CHANNEL (class 47) payload +28
as the candidate zero-based channel address for direct and nested channels,
and documents +32 of a subfixture carrying fixture numbers. This change uses
one resolver for cue decoding, patch construction, attribute offsets, and
preset target lookup. It never uses the subfixture +32 field as a DMX base.
The resolver retains DFS channel order for IDs but uses exact per-channel addresses
for the physical offsets, irrespective of tree order.

Only disjoint contiguous blocks in 1..512 can be represented by the existing
PatchTable/StoredCue model. All-ones means unpatched; incomplete fields,
partially addressed blocks, gaps, duplicate addresses, addresses out of range,
and overlapping fixtures refuse the entire affected block. Any cue naming
a refused block becomes untrusted; load_cues_into declines that cue's values.
The surviving patch remains numbered in address order, preserving holes for refused
blocks with a known base. These are port fixture numbers rather than proven onPC IDs.
The patch loader logs the count of refused blocks. There is no new inference of multiple universes,
native repatch semantics, or hardware identity.

Validation uses only synthetic byte records. The unit test covers nested
channels with differing +32 and +28, reversed DFS order, exact end offsets,
unpatched markers, gaps, out-of-range and conflicting blocks, and per-cue trust.
Run the product-entrypoint probe after building, for example:

    python3 tests/native_patch_entrypoint.py build/gma2-port build/gma2-port-offscreen

It generates two temporary native-shaped containers (not original onPC shows)
and checks the resulting own-format Save after a Go. No output device is opened.
Physical onPC/Arch/device compatibility and real vendor fixtures remain unverified.
