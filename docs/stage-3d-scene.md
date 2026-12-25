# Native 3D preview scene
StagePosition Fixture N X x Y y Z z [Yaw deg Pitch deg] sets preview-only placement in
metres, +Z up. Pitch zero points down; yaw rotates the approximate tilt plane.
StagePosition Fixture N Auto removes the placement and returns to a bounded
automatic grid. Native fixture placement is now decoded only through a proven structural link:
class45 owns a class46 subfixture (inline or directly nested), with guarded
duplicate ID words at +32/+36. Class59 position records with the verified
128-byte layout plus validated name length, finite positive scale, and unique link at name-tail +84 supply xyz at name-tail +52/+56/+60. Every subfixture of an accepted fixture must link uniquely;
different positions refuse flattening. Zero coordinates remain legitimate.
Native orientation is not decoded; zero yaw/pitch is an approximate preview.
Own-format records retain native provenance; explicit StagePosition overrides
it, while Auto releases to the preview grid. No native position is guessed.
The own show format stores explicit placement as stageposition records keyed
by internal patch identity; an address move retains placement, unpatch removes
it. Native Save refuses changed placements instead of dropping them.

The scene consumes the Console's actual cached per-universe DMX frame, not
programmer values or guessed fixture state. Known physical slots use their
actual coarse/fine/ultra positions; named native channel mappings read only
their known bytes. Unmapped fixtures remain proxies without a known beam.
Additive RGB hue and effective intensity are approximate visual proxies, not
photometry. Hue mixes additive channels; brightness is the maximum emitter level to preserve virtual DIM and GM scaling even when RGB and white overlap. Ambiguous aliases or DIM mappings are unresolved. Physical intensity and physical colors multiply once, whereas
virtual DIM is already applied to physical RGB bytes and is not multiplied
again. Approximate moving-head directions use declared full-range natural
pan/tilt angles when available, otherwise a generic 540/270 degree span.
No fixture-specific beam shape, wheel/filter/zoom, actual native orientation
or fixture geometry is asserted. Automatic grid and fixture count are bounded;
omitted and unresolved counts are explicit. No network or hardware output.
