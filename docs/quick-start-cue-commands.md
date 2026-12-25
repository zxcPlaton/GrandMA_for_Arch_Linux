# Quick-start chapter 14: internal Cue CMD

The [MA2 3.9 second sequence lesson](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_14_second_sequence.html)
uses a cue command to jump the other executor to a specified cue.

In an own-format show, select the source executor and open the Sequence
Executor sheet (Create Basic Window → Sheets → Sequence Executor). Right-click
a CMD cell, enter Goto Cue 1 Executor 3, and press Enter. The cell now reads
back the authored command. Empty text clears it. Firing the source cue first
validates the target executor's current assignment and the target cue; then it
starts the source and follows the requested internal Goto. Nothing is sent to
a shell or to another service, and no free-form command text is stored in the
show. The actual saved record is a structured pair of positive integers.

Whole-chain preflight rejects cycles, missing assignments/targets and paths
longer than 64 cues before doing any playback. An automatic Time/Follow trigger
whose CMD repeats a target in the same advance stops advancing that sequence
until manual Go. Own-format load checks record type, range and duplicate/extra
fields; loading never executes actions. Stored actions are preserved on cue
overwrite and own-format Save/Load.

The renderer and click handler now share the linked sequence's filtered row
projection, including autoscroll. Previously the renderer showed sequence 2
but the same row click wrote the show-wide first row (sequence 1), and the
display/trigger lookup concatenated 2.1 into 21. Both problems are fixed.
The active row consults its own sequence playhead.

**Scope:** only the documented exact internal Goto syntax above (integer cues
and executor numbers), not arbitrary cue commands, macros, shell or file
operations, command delay, Cmd Disable/Test Cmd, native-container decoding or
editing, actual MA hardware, or exact original runtime/menu parity.

## Verification

- Release CTest: update-goto, cell-edit, show-save-unit,
  command-dialogs, session-dispatch: all 5/5 passed.
  Includes direct cross-executor execution and in-memory dimmer levels,
  exact filtered row mapping, Save/Load/replay, editor rejection of unrelated
  command syntax and missing targets, reassignment-created cycle refusal,
  malformed stored-command refusal, and repeated Follow/Goto auto-trigger
  disarming.
- Optional live test tests/live_cue_command_acceptance.py: synthetic sequences
  1/2/3, select executor 2, actual mouse Screen 2 → Sheets →
  Sequence Executor, right-click CMD, enter the documented Goto, save,
  verify the only ccmd record belongs to sequence 2, trigger source with both
  independent sequences running, reload and trigger again. Native X11 run
  passed with frames sent to hardware disabled. No vendor images/shows.
