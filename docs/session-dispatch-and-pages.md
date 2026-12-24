# Session command dispatch and playback page consistency

R3 audit §4.1/4.2, independent reconstruction on 4fe0778.

The keyboard Return (including keypad Enter) and on-panel Please now invoke the same
entry action: first commit an open editor, otherwise submit the same prompt buffer and
history. The offscreen executable invokes the same parsed-command dispatcher as the
live application. Window, Page, View and Edit are screen commands; the dispatcher does
not call the programmer and engine merely to collect a spurious refusal. For other
commands the nonempty Console answer is authoritative, otherwise the Programmer
answer is retained. The final status is attached to the session as well as logged.
Clear remains an independent hard key, and B.O. does not submit or erase the prompt.

The independent flat executor bank uses a stable logical page of 30 slots, with bank
1 and bank 2 each showing 15. The same mapping determines the visible number, cell
hit, action and lower panel title/key mapping. Fader and button pages are independent
when link is off; floating windows select their appropriate live page and fixed
settings use their configured page. The old geometry-driven right-side legacy column
retains its own scrolling viewport. Ordinary Playback uses the small-cell renderer
and the same hit rule instead of drawing in whole-surface coordinates.

This mapping is a **port-local convention**, not evidence of decoded native MA2
executor page/assignment records. Native assignment, fixed-page controls, and the
full link configuration dialog remain incomplete. The session model tests can set
the existing link and fixed page state; they are not proof those settings are all
exposed in the live UI. The 20-cell lower panel geometry retains five empty positions
per 15-slot bank. Those positions refuse a click.

Playback editors now reject actions that have no cue-editing backend instead of
claiming success on a generic row selection. Label uses the current cue of the actual
executor sequence and verifies the row exists. Cue cell commits check their bounds and
unsupported columns report failure.

Verification:
- session-dispatch-tests: shared dispatcher and status, typed Please suffix,
  Store Group/Preset, invalid Window and Go, linked/independent/fixed pages, separate
  bank slices, clicked cell mapped to executor 76 with a real in-memory DMX level.
- playback-window-tests: geometry, visual editor, direct action and fader fill.
- session-dispatch-entrypoint.py: synthetic authored 60-slot own-format show, real
  offscreen executable, one factual result per command, page 1 first fader black
  and page 2 first fader yellow in Playback, Playback Big, Playback Small.
- Changed X11 and offscreen translation units syntax checked; offscreen relinked
  against existing build plus changed UI modules for these targeted tests.

No vendor installation, physical output, network traffic, actual onPC comparison, or
full integrated Arch/X11 acceptance was performed in this checkout.
