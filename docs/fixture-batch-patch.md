# Fixture Wizard batch patch model

`PatchTable::add_batch(PatchBatchRequest)` is an atomic add-only operation.
Pass registered profile ID, nonempty name, quantity, starting Fixture ID and/or
Channel ID, absolute one-based DMX address and optional reserved footprint.
For an address of `U.A`, supply `(U-1)*512+A`. Existing fixture IDs and
channel IDs are separate namespaces; zero means absent, not a fixture
number. Nonzero IDs increment independently. Stable internal key is the
Fixture ID when supplied, otherwise Channel ID; no replacement or collision
is allowed, including an old patch's internal identity. The result gives
the new internal fixture keys and an explanatory refusal on failure.
Name suffixes following a space and digits are incremented preserving
padding; other bulk names gain a numbered suffix (port convention).

This supports the official Quick Start Guide section 02 dimmer workflow:
https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_02_patch_dimmers.html
and section 09 moving lights:
https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_09_add_moving_lights.html .

The UI's programmer currently interprets Channel as raw U1 address, not a
general public Channel ID mapping. Therefore **Channel-only** fixture batches
are refused unless every fixture is a one-slot physical DIM on U1 and its
Channel ID matches its actual DMX address. Both public IDs may be stored for
fixtures with a Fixture ID; the existing command path should not be claimed
to resolve arbitrary distinct Channel IDs until that separate routing exists.
No unsupported physical offsets are inferred. Built-ins require their exact
footprint; imported types may reserve a larger unknown tail.
A batch may advance exactly to the next universe, but any fixture straddling
the boundary refuses the entire transaction rather than guessing gaps.
No overlap, integer overflow, invalid type/name, or partially added fixture
is allowed; all changes are staged on a copy before publication.

A wizard editing a copy of the active patch should validate Console-level
references before applying it, particularly transition from an empty identity
fallback patch to an explicit table with stored/live Fixture levels. This
model does not own those values, the programmer, cue references, network
output, or a Setup cancel/confirm dialog. Existing native read semantics
and patch format are untouched; fixture metadata uses existing PatchEntry
fields and own-format Save/Load machinery.

## Console commit boundary

Call `Console::add_patch_batch(request, programmer)` when the staged wizard
is confirmed, not the lower-level patch method on the active desk. It checks
the whole candidate against current authored and released programmer levels,
saved cues and presets, groups, effects, preview, output cache, tracking/fade
layers, raw U1 channel addresses and tester. The first explicit patch refuses
any pre-existing fixture references (identity fallback would change meaning);
subsequent additions refuse references to the new internal keys. Native-source
shows refuse the operation until saved to a port-format copy and reopened,
because the native writer cannot append fixtures. On success the active patch
is swapped and Console marks the next frame dirty; on refusal neither patch
nor output is mutated. Macro text is not interpreted as structured references.
