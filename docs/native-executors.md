# Guarded native executor assignments

Measured modern 3.9.60/3.9.63 show data contains DB_PAGE_POOL_COLLECT (101), DB_PAGE_POOL
(103), DB_PAGE (104), DB_EXEC (105), and DB_SEQUENCE (93) records. The
decoder walks exact absolute child endpoints and preserves null positions
through the two-level collection hierarchy. In the measured modern shape,
the second positional page collection has 220 physical slots per page; the
button range starts at slot index 200. Its identity-bearing DB_EXEC has an
object-class word at payload +32 and an object identity at +36. Sequence
assignments (class 93) match the identity word at +0 of a structurally
located DB_SEQUENCE in the class 91/92 collection. Mapping that sequence's
record header back to the existing loaded cue namespace avoids guessing
from slot number, sequence order, or names.

The supported view is limited to 201–220 on unnamed pages of that measured
shape; the port stores these in its existing 30-slot-per-page bank. The
physical fader/multi-bank namespaces are not yet independently modeled, and
the port's flattened executor addressing across pages still differs from
MA's page-qualified addressing. No native button-mode, fader/master level,
priority, active user profile page, executor selection, or live playback
state is recovered: Go and master defaults are the port's own defaults,
not a restoration of those parameters. Sequence labels are the names
already verified by the sequence decoder, or the explicit SEQUENCE-number
fallback if the name cannot be decoded. Non-sequence and dangling
assignments remain empty with diagnostic counts. A missing or malformed
native page pool no longer fabricates assignments in sequence order.
A second genuine 3.9.60 control independently confirms the same collection framing and sequence-reference identity rule; it has no sequence references in the supported physical 201–220 domain. Complete UI comparison and evidence for the other physical namespaces remain necessary.

The unit test constructs varied independent record identities, sparse pages
and slots, reordered sequence entries, non-sequence references, a dangling
reference, and malformed framing; it asserts supported assignments and
empty slots. No test fixture or released data derives its names or numbers
from a user's show.

The imported native desk shows only verified sequence-button assignments in the
supported physical range. Missing assignments remain empty; unsupported native
fader namespaces are not offered as verified sequence playback. Locally authored
own-format assignments continue to use the port's own playback engine.
