# Primary executor button and tracking subset

The previous Assign Menu could name button functions but the playback engine always performed Go. The assignable primary button now invokes the same Console action as the explicit command. This is an independently implemented subset.

Example in a newly-created show:

```text
Channel 1 At 50
Store Cue 3
Channel 1 At 100
Store Cue 20
Assign Executor 201 Sequence 1
Assign GoBack Executor 201
Go Executor 201
Go Executor 201
GoBack Executor 201
Pause Sequence 1
Pause Off Sequence 1
Assign Flash Executor 201
Flash On Executor 201
Flash Off Executor 201
Assign Toggle Executor 201
Toggle Executor 201
Save "my-show"
```

- Go and GoBack select the adjacent **existing** numeric cue, not `current + 1`; Top selects the first. Goto and Preview rebuild the tracked picture in chronological cue order. Our own Block cue replaces the prior tracked picture. Not an inference about vendor Block encoding.
- Pause freezes that sequence's fade and the Time/Follow trigger deadline. Other sequences continue. Go advances to the next existing cue, clearing Pause when that cue starts; Pause On/Off explicitly sets the paused state; bare Pause addresses the selected sequence.
- Flash temporarily raises the executor to full while pressed. From Off it plays the first cue immediately, does not auto-follow during the hold, and goes back Off when released. When already active it restores the author's fader level on release, including a fader edit made while held. The authored fader, not the temporary boost, is saved.
- Toggle switches the assigned sequence between Off and playback. Off releases the sequence. Assign Empty clears the slot. Button modes are included in our v2 show format, defaulting to Go when the field is absent. Copy/Move of an executor preserves its mode.
- The Assign dialog exposes the functions for the selected executor; software workspace buttons map independently from fader pages and invoke the selected function. Explicit `Go Executor` always means Go irrespective of the assignment.

The supported actions correspond to the [grandMA2 Assign Menu](https://help2.malighting.com/grandMA2/en/help/key_exec_assign.html), [Flash keyword](https://help2.malighting.com/grandMA2/en/help/key_keyword_flash.html), and [tracking](https://help2.malighting.com/grandMA2/en/help/key_cs_what_is_tracking.html). The implementation's syntax and boundaries are specified by this repository, not a claim of exact vendor conformance.

## Verification and boundaries

`executor-functions-unit` exercises real Console playback and DMX frame values for sparse cue orders, backwards tracking, direct Goto/Preview, independent sequence timing, paused Follow, Flash, Toggle, Off, and Save/Reload. It also checks Assign dialog row metadata. `independent-cli` passes the commands through the offscreen product entry point and verifies a fresh-process check, render, and exact saved-file round-trip. No actual output node, vendor executable or Windows dependency is used.

The port still has one assignable primary key per slot, not all physical executor keys. Multiple slots driving a single sequence share one playback and master model. Temp, separate fade/Off timing preferences, wrap-around, advanced tracking options, loading the vendor button-mode encoding, and full onPC input/visual/hardware equivalence are outside this subset. The offscreen path includes software rendering but does not demonstrate real X11 pointer use.
