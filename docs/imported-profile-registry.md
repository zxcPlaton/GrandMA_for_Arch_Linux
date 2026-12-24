# Imported fixture profile registry and physical output

The XML reader supplies independent, validated channel slot definitions.
FixtureProfile names are stable, case-insensitive IDs, indexed for lookup
while retaining the ordered built-in/imported catalog. A duplicate layout is
idempotent; a conflicting ID, duplicate attribute, overlapping coarse/fine/ultra
offset or out-of-range channel is refused before adding any definition.
A physical footprint is the maximum explicit coarse/fine/ultra offset plus one,
not the number of named attributes or a number embedded in a mode name.

Patch accepts a known imported type ID (quote names containing spaces).
Omitting Footprint reserves the known minimum; an explicit larger Footprint
is accepted and clearly reported as reserved unmapped channels. No parameter,
default, or channel address is invented for the remainder. For the user's
mode described as 11ch with only declared coarse addresses 1..10, explicitly
reserve 11 if that is the fixture's real occupied footprint; slot 11 remains
unmapped. Smaller footprints and overlapping patches are rejected.

The actual DMX converter uses the declared physical intensity and attribute
channels, including explicit non-adjacent fine/ultra offsets. Imported types do not
acquire a virtual dimmer by inference. A profile with no declared
DIM/DIMMER does not drive an arbitrary channel at Fixture At Full. A nonzero
ColorRGB default without either intensity mechanism is refused to prevent
an automatically emitting profile which cannot obey Blackout.

An explicitly declared MA2 `ChannelType attribute="DIM"` with no physical
coarse/fine/ultra addresses is accepted for a simple additive RGB fixture:
the physical ColorRGB1/2/3 channels must be present; ColorRGB4/5 are
optional, and other or ambiguous channels/functions are refused. MA2
documents that virtual dimmers master ColorRGB attributes (2.8 release
notes and 3.9 LED/Anatomy manual); a publicly documented exported XML
example has virtual DIM without offsets and an ordinary full-range DIM
function with Closed/Open sets. The logical dimmer is separate from slot
addresses and never expands the footprint. Its optional raw 8-bit default
is preserved; an absent logical initial intensity safely evaluates at
zero. This is a conservative port convention, not a measured MA initial
state. Only the declared physical colors are multiplied once by effective
DIM, including their declared defaults, explicit color values, GM, Solo,
Highlight and the existing intensity effect model. Raw DMX tester overrides
still apply last. Built-in virtual fixtures retain previous behavior.
References:
https://help2.malighting.com/grandMA2/en/help/key_basic_fixture_type_led.html
and https://forum.malighting.com/forum/thread/60790-head-moves-but-light-doesn-t/ .
Own-format `fvirtual` records the logical default count or explicit
absence, and the same channel metadata record types preserve virtual
channel function/sets without a physical slot.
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
never inferred from labels. Explicit ChannelType `default` fields now
initialize declared physical DMX slots when no programmer/playback value
exists. Explicit zero wins over a default; Clear or playback Off releases
back to that fallback. Defaults are not authored into cues or presets;
dimmer defaults obey the grand master and Solo. Raw U1 patches/tester
retain their existing override priority. A missing default remains absent,
not a fabricated white or home position. Default counts are 8-bit (0..255)
or packed 16-bit (0..65535) or 24-bit (0..16777215), split at the actual coarse/fine/ultra offsets.
Fractional raw counts round to nearest integer (port convention);
malformed/out-of-range counts are refused.
Sources: MA2 fixture anatomy
https://help2.malighting.com/grandMA2/en/help/key_adv_fixture_anatomy.html
and firsthand coarse/fine XML examples
https://forum.malighting.com/forum/thread/60790-head-moves-but-light-doesn-t/ .
Declared channel-function/physical-range/channel-set metadata is preserved,
but its complete runtime transform semantics, subfixture routing and fixture-specific calibration are **not implemented**.
Playback interpolation starts at a declared fallback for missing parameter
keys; this uses the port's existing fade/HTP model, not an asserted exact
MA per-parameter priority or fade algorithm.

Own-format Save embeds each used imported profile and its exact explicit
slot definitions. Each new `fslot` records a decimal raw default count or
`-` for explicit absence, plus the third offset for 24-bit slots. `fvirtual`
represents explicitly declared logical dimmers. `fchannelmeta`, `ffunction`
and `fset` preserve declared metadata, distinct from physical positions. For older shows that omitted this column, an
already-registered identical layout may supply the formerly unspecified
default; otherwise it stays absent. Explicit absence is never upgraded,
and registered profiles with conflicting defaults are refused. Load validates all records and patch footprints before
adding profiles to the live registry; a conflicting or missing imported
definition is refused. Reopening on another installation does not need
the original XML files. Native-loaded show type mapping and built-in fixture
profiles keep their prior representation. Imported metadata in this own-format file is limited to type/mode/source
identity, explicit channel layout, defaults and declared function/set metadata;
raw XML is not copied. Differently spelled canonical raw attributes under the
same case-insensitive fixture ID are rejected, preventing cue data loss. This is not a native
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
with no usable physical or supported virtual dimmer therefore cannot be targeted by this effect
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
