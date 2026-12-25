# Explicit scoped presets (independent shows)

This is a bounded Chapter 13 increment. On the hardware panel, hold Store
for at least 500 ms and release on that button. Choose Selective or Global
in the real Store Options subset, then click an empty typed preset pool
cell. This scope applies to the next Store only. An ordinary Store is
unchanged for compatibility with prior port and imported data.

Selective captures active values of the selected fixture identities. Global
requires exactly one active source fixture and applies that source's
parameters to every selected fixture with the same declared, unambiguous
profile. The numeric pool types use the official 0–9 order; All permits
all declared attributes, other types filter known canonical attributes
or explicit fixture metadata. Unknown category mappings are not guessed.
The dimmer is stored separately and only by All/Dimmer. S/G markers on
objects indicate these explicit scopes. With no fixture selected, clicking
the object selects its eligible fixtures, the second click applies its
actual live parameter references.

An independent saved show records scope with `pscope selective ""` or
`pscope global "profile"`, retaining the exact original fixture/attribute
source of each cue parameter reference. The reader rejects duplicate scope,
empty scoped objects, unpatched sources, invalid typed addresses and
global profile mismatches. Native MA show mutation is refused for explicit
scoped authoring. Ordinary legacy presets retain their existing interpretation.
Scoped Store cannot overwrite an existing slot; use Update on original
active source parameters. Copy/Move of a scoped object is limited to empty
slots of the same type. Existing cue linkage and Save/Load were tested.

Not covered: Universal scope, global multi-source arbitration, persistent
Store Options defaults, exact original long-press dialog chrome, All for
Selected default-value activation, native preset-scope decoding or real
hardware. Explicit filtering does not change semantics of old saved presets.

Tests: `scoped-preset-tests` asserts exact filtering, scoped eligibility,
one-to-many references in cues, a source update changing cue values,
Save/Load and mismatch/overwrite refusal.
`tests/live_scoped_preset_acceptance.py` drives real mouse hold, GUI scope
selection, empty slot store, and two-step global recall with synthetic
built-in SPOT fixtures. All tests are local, with no network DMX output.
