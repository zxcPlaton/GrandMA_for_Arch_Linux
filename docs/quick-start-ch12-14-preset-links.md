# MA2 3.9 quick-start chapters 12–14: preset references

Primary evidence:

- [Preset pool and applying preset links](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_12_preset_pool.html)
- [Making presets](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_13_making_presets.html)
- [A second sequence](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_14_second_sequence.html)
- [Update presets](https://help2.malighting.com/grandMA2/en/help/key_presets_update.html)
- [Extract/reference behavior](https://help2.malighting.com/grandMA2/en/help/key_keyword_extract.html)

The native programmer records an exact preset key and source parameter for
each parameter it recalls. The source fixture may differ from the selected
target; the mapping is captured at recall and is never reconstructed from a
later selection. A typed preset key (e.g. 4.1) is distinct from a flat preset 4.
A direct level edit detaches that target parameter's active reference.

Cue Store/Merge/Update keeps references for parameters supplied by an active
preset link and numeric fallback levels for all parameters. The explicit
`Update Preset n` or `Update Preset t.s` updates matching original source
content only; unsupported selective/global/universal extrapolation is not
inferred. Subsequent Go/Goto uses the refreshed stored cue levels, while an
already playing sequence is not restarted. Moving a preset preserves links
under the new key; deleting it or removing a source parameter detaches those
links and retains the latest resolved numeric fallback. Recreating the number
does not silently acquire detached links.

Own show format retains version 2 with optional `prefv` / `prefa` records after
a cue's numeric parameter records. New readers accept legacy shows without
these records. Every reference requires a corresponding numeric fallback;
orphan or duplicate links are rejected. A missing source preset/parameter
is detached at Load, preserving the fallback. Native MA show writes cannot
encode these new authored references and explicitly refuse. The legacy
standalone snapshot API, which takes no programmer/preset registry, remains
a numeric-only snapshot; use real Save/Load for linked cues.

Boundary: active programmer references only. The second Clear step retains
inactive numeric output, not live preset links; a block cue snapshots numeric
tracked values except new active programmer references. No embedded/cyclic
presets, original scope arbitration, selection-without-target preset recall,
automatic preset update dialog targeting, live playback re-evaluation,
vendor binary link decoding, or full MA compatibility is claimed. Verified
only with synthetic in-memory DMX and independent own-format show files.
