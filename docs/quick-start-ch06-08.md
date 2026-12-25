# MA2 3.9 quick-start chapters 06–08: stored cue workflow

Primary evidence:

- [First cue and selected executor](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_06_store_the_first_cue.html)
- [More cues, repeated Time keys, IfOutput](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_07_create_more_cues.html)
- [Editing a sequence, Goto override](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_08_edit_a_sequence.html)
- [General cue timings](https://help2.malighting.com/grandMA2/en/help/key_cs_cue_timings.html)
- [IfOutput reference](https://help2.malighting.com/grandMA2/en/help/key_keyword_ifoutput.html)

A submitted bare Store appends the next highest integer cue in the selected sequence.
A selected unassigned executor receives a free integer sequence only after a successful
cue store. Empty-programmer refusal leaves the executor untouched. In the native port,
executor 1 may already carry its initial sequence even before a cue exists. Selecting an
executor does not start playback.

Inline Store timing accepts one to four positional Time fields (In Fade, Out Fade, In
Delay, Out Delay); a repeated Time without a number skips its position. Explicit Fade,
OutFade, Delay, OutDelay names are also accepted. Unset outgoing times inherit In values.
The fade engine applies outgoing timing to decreasing dimmer levels, not color/position.
Our established raw Channel layer is treated as raw intensity for this purpose, not
decoded logical channel devices. Own-format save/load persists the two extra fields;
native-show timing edits still refuse unsupported byte-level writes. Goto Cue n Time 0
snaps the transition without changing the saved cue's time.

Bare IfOutput selects known positive effective dimmer levels from the latest in-memory
frame, or positive raw channels, but refuses a mixed fixture/raw namespace selection
rather than inventing an identity translation. It does not activate or store values.
The existing relative At implementation can modify held programmer levels. Applying a
relative edit to a playback-only value with an empty programmer still needs current
playback context; that part of chapter 08 is not certified. Object/value filters for
IfOutput, inline multiple sequential verbs, cue-only Update, fractional cue numbering,
arbitrary nonzero Goto timing overrides, original user defaults, individual timing and
native timing edits remain outside this implemented subset.

Verification is synthetic, without physical output or vendor runtime comparison.
