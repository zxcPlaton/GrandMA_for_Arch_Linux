# Native channel attribute ID resolution
The old reader interpreted class47 +36 as the ordinal of class33's name
table. That hypothesis failed on a real show where fundamentally different
fixture types use distinct channel-definition IDs but share DIM as an
attribute. The new reader uses the structural chain:
- class47 body marker 0x20 at +24; duplicate address words +28/+32 agree;
  its +36 references a definition ID.
- class38 body marker 0x34 at +24; definition ID duplicated at +28/+32;
  declared attribute ID at +80. Multiple definitions reuse an attribute ID.
- class33's existing validated name and pretty-name strings precede marker
  0x18 and the explicit attribute index. Resolve the unique index, not row.
- Embedded class39 function metadata has a different subattribute index;
  do not use that as the parent attribute index.

The same lookup serves native patch channel labels and preset import.
Duplicate definitions/attribute IDs, invalid markers, bounded reads, and
missing links are unresolved; no fallback to class33's ordinal is performed
even if a number happens to fit. This does not reconstruct missing fine/ultra
physical slots, mode/subattribute mapping, calibration, or multifixture
addresses. Current class47 patch/address validity checks remain unchanged.

Synthetic tests use arbitrary noncontiguous IDs and reordered rows; they
exercise truncation, duplicate IDs, wrong marker/address copies, and reject
both direct attribute-ID and storage-row fallback. No user show content or
device output is included.
