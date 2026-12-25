# Quick-start ch08: selected cue update

Source: [MA2 3.9 quick-start editing a sequence](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_08_edit_a_sequence.html).
The native Update key now opens the real Update menu when there is staged original
cue content. The target row carries and displays the actual sequence even if
multiple sequences have the same cue number. Click the Tracking row twice to
select Update Cue Only, then double-click the desired Cue row. A successful entry
writes the selected cue and closes the modal; a refused operation leaves it open.
The native menu does not yet match the original layout of its buttons and filters.

For a single cue in an own-format show, Cue Only propagates compensating records
into the first successor cue when a changed value originally tracked through it.
Existing records and a successor Block cue are untouched. Preset source identity
is preserved on compensating records. If a changed parameter was absent at the
successor, there is no representable release tombstone in our current model;
the entire operation is refused rather than inventing a zero that could affect
other playbacks. An already-settled current cue refreshes its playback without
resetting its start/finish clocks; a paused or running fade retains its existing
transition. An ordinary explicit command also accepts
`Update Sequence N Cue N /CueOnly`. Original-content-only limits the dialog's
edit to values actually authored in the selected cue.

Not yet verified against the original runtime: exact Update candidate-filter
behavior, all executor filters, Tracking Shield, Add New Content with originally
absent successor values, and native-container Cue Only writes. Those unsupported
options are not claimed as complete.

## Verification

- Release `command-dialogs` and `update-goto` CTest targets pass. Added exact
  sequence selection, successor compensation, settled playback after three
  Clears and next Goto, and atomic absence refusal.
- `tests/live_update_acceptance.py` opens the actual native X11 Update key, clicks
  the tracking choice and cue row, and saves the result. The test verifies
  that sequence 1 cue 1 remains 25%, sequence 2 cue 1 becomes 80%, and sequence 2
  cue 2 restores fixture 1 to 25% while retaining fixture 2 at 30%. It uses a
  disposable own-format show, no vendor assets, and no lighting output flags.

Relative At entry through the real desk now uses the current playback sample
before Grand Master, highlight, solo and effects when there is no active or
released programmer value. Fixture, raw-address and attribute maps are distinct,
and each sequence's master is applied once at this baseline. The regression
starts a 40% cue, sets Grand Master to 50%, then verifies a new At +5 stages
45%, not 25% or 5%; repeated edits use the staged level. This remains the
port's current HTP playback model, not verified original playback arbitration.
