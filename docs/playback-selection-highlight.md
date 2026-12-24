# Audit R3 §3.3/§3.1 selection and Highlight subset

The baseline 4fe0778 already separated the fixture programmer map from per-sequence
fade seats and resets transient playback/programmer state on successful Load.
This change tests those boundaries at DMX-byte level and corrects the Highlight
overlay and selection namespace. It does not claim complete grandMA2 behavior.

Primary references (MA2 manual, version 3.9):
- [Highlight](https://help2.malighting.com/grandMA2/en/help/key_keyword_highlight.html):
  applies fixture-defined highlight values to selected fixtures; the command is a mode.
- [Solo](https://help2.malighting.com/grandMA2/en/help/key_keyword_solo.html):
  separately suppresses unselected intensities.
- [Programmer](https://help2.malighting.com/grandMA2/en/help/key_of_what_is_the_programmer.html):
  Off Fixture releases programmer attributes, not the playback.
- [Playback](https://help2.malighting.com/grandMA2/en/help/key_cs_playback.html):
  priority rules distinguish intensity HTP and other attributes LTP.

The previous implementation conflated Highlight with Solo, blanked unrelated fixture
levels, and latched an outdated selection. Highlight now modifies only the currently
selected dimmer layer, leaving unselected manual and running levels unchanged.
It follows Fixture/Group and explicitly raw Channel selections in this port, including
an empty selection. Highlight Off restores underlying values; no programmer values
or stored cues are modified. The Grand Master and Tester retain their previous
relative order. The raw-address overlay is restricted to universe 1 in the in-memory
monitor, where the port's Channel layer belongs.

The current implementation has no decoded per-attribute Highlight values or
fixture-type special preset values. Full is therefore only the existing simple dimmer
subset. An identity or known physical U1 dimmer mapping can resolve a coincident raw contributor;
custom RGBW/mover highlights and ambiguous multi-channel raw fixture mappings are
not reconstructed. Raw Channel here means a wire address rather than a fully decoded
MA Channel ID. Priorities (including Freeze/Super/LTP), loaded native
fixture-defined presets, and original runtime equivalence remain unverified. The
existing HTP approximation for manual/playback dimmer merge is intentionally not
changed by this selection-layer patch. Full hardware/network behavior was not tested.

Synthetic regression entry: `console-tests --playback-only`. It performs command
parse -> programmer -> Console -> tick(false) -> dmx_frame, without network sinks.

## Solo command subset

The separate [Solo Keyword](https://help2.malighting.com/grandMA2/en/help/key_keyword_solo.html)
documentation for 3.9 establishes toggle, On/Off, and suppression of the intensity
of unselected fixtures/channels. Solo does not set selected levels to Full by itself.
The command parser supports `Solo`, `Solo On`, `Solo Off` and documented shortcut
`So`. Solo and Highlight are independent transient output views; both track the current
selection. Clear initially deselects and leaves the modes enabled. In this subset an
empty selection suppresses all modeled intensities while Solo is active.

The filter is applied after independent sequence/attribute/effect and manual layers
have been combined. For synthetic simple dimmer and built-in profiles, it gates
intensity across patch universes; known RGB/RGBW virtual masters gate their color
output without mutating staged RGB values. The unpatched raw Channel layer is scalar
in this reconstruction. For a raw address within a patched fixture, only a resolved
physical dimmer is filtered. Unknown/non-intensity raw attributes are preserved rather
than overwritten; in a loaded native show this can leave some actual lights on, and
is not an original behavior guarantee. Raw selection identifies U1 addresses, not
decoded MA Channel IDs. The existing Tester still overrides the frame, and the
existing Grand Master/Black behavior remains unchanged. The manual's React to Master
exemption is not modeled yet, nor are custom highlight values, parked output priorities,
or operator roles. Native multi-channel mapping, precise no-selection behavior on the
original console, and GUI status/icon have not been compared to original runtime.

Synthetic `console-tests --playback-only` includes current selection changes,
concurrent Highlight, non-intensity raw address preservation, U1/U2, known virtual
dimmer, Black, Clear, failed Load with mode retention, and successful Load that
clears both modes and prior live values. No network or hardware sinks are constructed.
