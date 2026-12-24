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
subset. An identity or one-channel U1 patch can resolve a coincident raw contributor;
custom RGBW/mover highlights and ambiguous multi-channel raw fixture mappings are
not reconstructed. Raw Channel here means a wire address rather than a fully decoded
MA Channel ID. Solo itself, priorities (including Freeze/Super/LTP), loaded native
fixture-defined presets, and original runtime equivalence remain unverified. The
existing HTP approximation for manual/playback dimmer merge is intentionally not
changed by this selection-layer patch. Full hardware/network behavior was not tested.

Synthetic regression entry: `console-tests --playback-only`. It performs command
parse -> programmer -> Console -> tick(false) -> dmx_frame, without network sinks.
