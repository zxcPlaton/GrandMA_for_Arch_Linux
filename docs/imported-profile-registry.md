# Imported fixture profile registry and physical output

The XML reader supplies independent, validated channel slot definitions.
FixtureProfile names are stable, case-insensitive IDs, indexed for lookup
while retaining the ordered built-in/imported catalog. A duplicate layout is
idempotent; a conflicting ID, duplicate attribute, overlapping coarse/fine
offset or out-of-range channel is refused before adding any definition.
A physical footprint is the maximum explicit coarse/fine offset plus one,
not the number of named attributes or a number embedded in a mode name.

Patch accepts a known imported type ID (quote names containing spaces).
Omitting Footprint reserves the known minimum; an explicit larger Footprint
is accepted and clearly reported as reserved unmapped channels. No parameter,
default, or channel address is invented for the remainder. For the user's
mode described as 11ch with only declared coarse addresses 1..10, explicitly
reserve 11 if that is the fixture's real occupied footprint; slot 11 remains
unmapped. Smaller footprints and overlapping patches are rejected.

The actual DMX converter uses the declared physical intensity and attribute
channels, including explicit non-adjacent fine offsets. Imported types do not
acquire a virtual dimmer unless supported by evidence; only the existing
built-in color-only profiles retain that behavior. A profile with no
declared DIM/DIMMER does not drive an arbitrary channel at Fixture At Full.
The programmer rejects unsupported imported attributes/intensity before
mutating a selected batch, including preset replay in the normal
dispatch path.

Raw MA attribute names survive. Default Red/Green/Blue/Amber/White aliases
resolve to the actually declared ColorRGB1/2/3/4/5 slots respectively, only
when present. Source: official MA2 v2.8 release notes, which specify those
default mappings:
https://help2.malighting.com/grandMA2/en/help/release_notes/key_rn_v2_8.html .
Imported generic parameters can be addressed by exact raw name,
e.g. `Fixture 1 At ColorRGB1 50`. Attribute names and physical slots are
never inferred from labels. ColorRGB defaults, channel functions, physical
ranges, channel-set semantics, subfixture routing and fixture-specific
calibration are **not implemented**. Set required color values explicitly:
if the source fixture expects default RGB at 255, a bare dimmer command
may remain dark until RGB is programmed.

Own-format Save embeds each used imported profile and its exact explicit
slot definitions. Load validates all records and patch footprints before
adding profiles to the live registry; a conflicting or missing imported
definition is refused. Reopening on another installation does not need
the original XML files. Native-loaded show type mapping and built-in fixture
profiles keep their prior representation. Imported XML metadata in this
own-format file is limited to the public-facing type/mode/source identifier
and explicit channel layout; raw XML is not copied. This is not a native
MA2 FixtureType writer, engine equivalence, or physical compatibility claim.

Tests:
- fixture_profile_registry_tests: duplicate/conflicting registry entries,
  wrong slots, exact aliases, raw generic values, non-adjacent fine bytes,
  unused reserved footprint and conflicting map refusal.
- imported_profile_tests: Console Patch/At/Store/Save, then a genuinely fresh
  process without XML or preloaded registry restores the embedded profile
  and reproduces the same DMX frame. No physical output.

## Canonical intensity and tracking safety

The own-format persisted/imported attribute key is the exact declared raw
name. User-facing default color aliases are accepted when programming, then
canonicalized before the programmer/sequence maps are changed. Imported
records containing an alias such as `red` in place of `colorrgb1`, or any
DIM/DIMMER entry in the attribute map, are rejected rather than entering a
second independent tracking lane. Fixture intensity is stored only in the
fixture values map. An imported preset, cue, or patch transition with
inconsistent attribute keys refuses before updating authored data. This
also rejects previously malformed own-format files rather than attempting
a silent repair.

The existing effect engine modulates fixture intensity. Imported fixtures
with no usable physical dimmer therefore cannot be targeted by this effect
backend; creating, loading or retyping into such a target is refused rather
than reporting a successful but invisible effect. This is not a claim to
support arbitrary MA2 attribute effects.

Imported names cannot redefine command/value tokens (Full, Zero, Thru,
Please or numeric/relative/percent values). The parser independently gives
the value vocabulary precedence, including for a native attribute list
that happens to contain one of those names.

Regression coverage: user alias Red Full → cue 1 yields 255, explicit raw
ColorRGB1 Zero → cue 2 yields 0 (including a new-process Load); malformed
noncanonical cue/preset and duplicate intensity records refuse; an
unsupported imported intensity effect or a repatch of an existing effect
to a dimmer-less type refuses. Full/Zero remain valid after importing or
rejecting fixture profiles.
