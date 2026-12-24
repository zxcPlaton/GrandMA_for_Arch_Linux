# Transactional unpatch and intensity routing

Independent port follow-up, starting at 9461342.

Delete from the Fixtures bar goes through Console::unpatch_selected rather
than calling PatchTable::erase for each visible number. The live selection
must be the Fixture namespace; raw Channel numbers cannot be interpreted as
fixture IDs. Every selected fixture must exist, then the entire selection is
checked for references in cues, presets, groups, effects, programmer/released,
preview, tester, cached output, tracking and fade state. Absolute raw U1
addresses in any affected patch span block removal; the port has no safe
conversion of those addresses to fixture references. Only after every check
passes does a candidate table replace the active patch. Displayed layer
members are removed after the successful batch.

The last-patch operation receives a wider check: the current port falls back
to fixture-number identity output with an empty patch, so **any existing
fixture-keyed values** (including outside the removed patch) prevent that
transition. This intentionally conservative refusal is not native deletion
semantics. A genuinely unused last slot may be removed.

Cut is refused without touching the patch or existing clipboard. The previous
clipboard copied only fixture numbers while Paste explicitly had no backend;
a successful Cut would discard identity, footprint, channel map and inversion
without a way to restore them. The clipboard requires reversible full-record
storage/Paste before Cut is offered as a working structural operation.

Intensity routing is shared by the DMX conversion and Highlight/Solo:
- one in-range explicit DIM/DIMMER channel wins over any profile; ambiguous
  or out-of-range explicit dimmer mappings are not guessed;
- a supported profile uses its physical dimmer offset only when not claimed
  by a conflicting explicit map; verified color-only profiles retain their
  virtual dimmer, including mapped color attributes;
- an anonymous one-channel patch is the authoring convention for an ordinary
  dimmer, but a custom/unknown or anonymous multi-channel fixture without a
  usable DIM mapping does not send its intensity to a guessed offset.
- attribute profile fallback cannot overwrite a conflicting mapped channel;
  fine offsets must also fit inside the footprint. Intensity attribute aliases
  respect Highlight, Solo and the grand master.

Verified via targeted relink of affected objects: independent-show-tests
(atomic mixed/raw/missing refusals, safe delete + Save/Load, last-patch guard,
manual/attribute/effect/raw references, custom DIM offset 2 with actual bytes
and Highlight/Solo); patch-tests (physical precedence, ambiguity/bounds,
virtual dimmer). Clipboard and selection-path tests are updated to pin the
new transaction semantics. Syntax-checked changed GUI units; no physical
output, native vendor show, or full Arch/X11 acceptance.
