# Quick-start chapter 14: opt-in LTP and High priority playback

References: [Playing Back Cues, Priority](https://help2.malighting.com/grandMA2/en/help/key_cs_playback.html)
and [A Second Sequence](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_14_second_sequence.html).

Own-format executor assignments now carry LTP or High priority. Press Assign
followed by the executor title, then double-click the desired Priority row
in the real Assign menu under Options / Priority. The exact menu geometry
is independent, and is not the original Options popup. Alternatively use
Assign Executor 1 /Priority = LTP and Assign Executor 1 /Priority = High.
Unsupported priorities are refused. Old shows and new slots remain in
LegacyMax (the historical port's max-per-parameter mixer, not MA2 HTP), so
for the chapter's default normal-LTP comparison first select LTP on both
executors. An explicit priority wins over LegacyMax.

Playback arbitration operates on distinct fixture-intensity, attribute and
raw-address maps. High wins over normal LTP; equal explicit priorities
use the latest authored/changed value for that parameter. A cue that only
tracks an earlier unchanged parameter does not renew that parameter's
recency. Executor master is applied to intensity; non-dimmer attributes
of an explicit-priority playback use the authored parameter sample. The
global master is applied once to intensity. The programmer overrides
explicit-priority playback values where it holds the parameter. Off
releases the targeted sequence so the underlying still-running playback
is revealed. Relative entry reads the same pre-grand-master playback mixer.

Priority is stored on the executor in own-format Save/Load, not a running
playhead. The active executor is remembered for its sequence; the port
continues to use one playback per sequence, so multiple executors assigned
to one sequence are not independent. An unambiguous single assigned
executor supplies priority to direct sequence playback. Native-container
writing refuses authored priorities it cannot encode.

**Not implemented/verified:** MA2 HTP, Super, Swap and Low, Soft LTP transfer
and off/on-overwritten preferences, exact width-two executor and Rate /
Rate1 controls, full priority coverage for effects, original runtime and
hardware parity. This tests deterministic current samples/settled cue values;
the fade transition during ownership handoff is not an assertion of MA2
Soft LTP behavior.

## Verified

- Release CTest update-goto, command-dialogs, show-save-unit, cell-edit,
  session-dispatch and executor-functions-unit all 6/6 passed. The new
  test verifies normal LTP with a 30% and 80% cue sharing intensity and
  Red parameters, per-parameter recency on a tracked-only cue, a lower older
  High cue overriding a brighter newer normal cue, Red bytes 51 vs 217,
  Off restoring the lower-priority playback and own Save/Load/replay.
- tests/live_executor_priority_acceptance.py passed on the actual native
  X11 executable. Assign key -> executor title -> Priority High row was
  clicked. Pixel crops of the actual simulated DMX address 1 show 30%
  after High assignment instead of the active 80% normal cue; Off High
  restored the exact 80% crop. The projection of the saved own-format
  show contains priority=High and priority=LTP. No physical output or
  vendor assets were used.
