# Command line, parser and virtual programmer

## Why this step
The previous increment could browse a show but not be *driven*. On a real
console nearly everything goes through the command line, so this adds the input
path: an editable prompt, a parser for a bounded syntax subset, and a programmer
that reacts to it. Without these, "similarity to the original" was limited to
looking at data.

## What is new

| unit | file | tested by |
|---|---|---|
| command line editor | `port/src/command_line.cpp` | `command-line-tests` (11) |
| command parser | `port/src/command.cpp` | `command-tests` (10) |
| virtual programmer | `port/src/programmer.cpp` | `programmer-tests` (12) |

The window now routes typing to the prompt; the prompt draws the text, a caret
at the real insertion point, the last response above it, and the programmer
panel on the left.

## Invariants proven by tests

**Command line**
- editing in the middle, Backspace at 0 and Delete at end are inert (no wrap)
- movement clamps at both ends
- UTF-8: Backspace removes a whole code point, never half of one
- history: Up walks to older entries and stops; Down past the newest restores
  the unfinished draft; blank lines are not stored; `clear()` resets the walk

**Parser**
- `1 Thru 5`, `1 Thru 3 + 7`, overlapping ranges merged, not duplicated
- `At` variants: absolute, `Full`, `Zero`, `+10`, `-10`, `75%`
- `Store Cue 5`, `Store Sequence 2 Cue 7`; bare `Goto 5` means cue 5
- **14 malformed/unsupported inputs are rejected with a specific error**, e.g.
  `fixture 1 at 200`, `fixture 1 2`, `fixture thru 5`, `store`, `delete`,
  `fixture 1 at 50 extra`

**Programmer**
- `At` sets values; `Full`/`Zero`; relative is relative to the staged value and
  clamps at 0..100 (90 + 50 = 100, not 40)
- relative on an unset fixture starts at 0 rather than an invented default
- `Clear` empties values *and* selection; `Off Fixture 2` removes only 2 and
  reports the real removed count (0 for an unknown number, not a fake success)
- `Store`, `Delete`, `Label`, `Go`, `Goto` **fail loudly** and change nothing
- values are listed in fixture-number order regardless of edit order

## A real bug this caught

`Store` with no destination returned `CommandKind::Store` *and* an error. A
caller checking only the kind would have treated it as done. Fixed by enforcing
one invariant in a single place: if an error is set, the kind becomes `Invalid`.
Without the negative tests this would have shipped as "Store works".

## The letters problem — environment, not port

Typing letters into the live window initially produced only digits and spaces.
Investigation showed the cause is outside the port:

```
XDisplayKeycodes range 8..255
letters available:            <- none
digits available: 0 1 2 3 4 5 6 7 8 9
```

The WSLg keyboard mapping exposes **no letter keysyms at all**, so any injected
letter arrives as keycode 0 and no X11 application can receive it. Digits,
space, Return and navigation keys do work.

Verified end-to-end with the keys that exist: the prompt received `1 2 3`
(`cmd="1 2 3"`), Enter submitted it, the parser rejected it with
`unknown command: 1`, and the response line showed that text. So the input path,
cursor, submission and response rendering all work; the missing letters are a
headless-environment limitation. This must be re-checked on a real desktop
session before claiming the console is typable — that check is still open.

## Offscreen verification of command effects

`gma2-port-offscreen out.png "" "<command>" submit` renders a frame after running
a command, so results are checkable without a display:

| command | ok | message |
|---|---|---|
| `Fixture 1 Thru 3 At 50` | 1 | `At 50.0 -> 3 fixtures` |
| `Store Cue 1` | 0 | `Store is not implemented: this port has no show-writing engine` |
| `Clear` | 0->1 | `programmer cleared` |

Images: `port-command-at50.png`, `port-command-store-refused.png`.

## Honest scope
The programmer is **in-memory only**. It does not drive DMX, does not speak
MA-Net and does not write show files. Store/Delete/Label/Go/Goto are parsed and
then explicitly refused, because implementing them as no-ops that return `ok`
would be a lie. The status bar says `READ ONLY SHOW DATA -- NO DMX OUTPUT` at all
times.

## Status
- 17/17 CTest pass on a clean Release build; 0 warnings.
- Dependencies unchanged: `libX11`, `libz`, `libc`, `libstdc++`.
