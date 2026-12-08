# Live window under Xvfb: keystrokes reach the program, and a show name reaches the wire

Everything before this was either a unit test, an offscreen render, or a probe linking
the library directly. This is the application binary, a real X server, and input sent the
way a user sends it.

## Setup

`Xvfb :194` at 1280x800x24, `gma2-port "<mean girls>.show.gz"`, `xdotool` for input, `xwd`
for the frame. All inside one shell invocation — WSL kills backgrounded children when the
invoking shell exits, which is why earlier attempts looked like a dead application.

## Window

```text
2097153 : grandMA2 onPC (native port)
```

The title is the port's own, so this is our window and not a stray one.

## Typing a command that only the show can explain

```text
state: cmd="Fixture 2 At Gobo1"     prog=0
state: cmd="Fixture 2 At Gobo1 1"   prog=0
state: cmd="Fixture 2 At Gobo1 10"  prog=0
state: cmd="Fixture 2 At Gobo1 100" prog=0
cmd: "Fixture 2 At Gobo1 100" -> ok=1 set 1 fixture(s) gobo1
```

Character by character as typed, then accepted with `ok=1`. `Gobo1` is not a name this
program was written with: it exists only in the loaded show's attribute table (233 names
in mean girls). A previous commit wired the window's ten `parse_command` call sites to
pass that vocabulary; this is the first proof from the running binary rather than a probe.

## The frame is drawn, not blank

`xwd` produced 4 099 179 bytes, header `1280x800x24, 32bpp`. Colour census of the root
window:

```text
1280x800 bpp=32 distinct=200
  #1a1a1a  30322     window background
  #282828  25121     panel faces
  #303030   2721
  #a27501   2479     accent (orange)
  #e8a901    749     accent bright
```

200 distinct colours is what antialiased text looks like; the offscreen renderer produces
10 because it draws flat. The palette matches the measured reference capture, so the dark
grandMA look survives into the live window.

## What this does not prove

- No physical output node or fixture was involved. The wire is proven separately, in
  `native-artnet-wire-proof.md`, on a loopback UDP socket.
- Only one command was typed. Mouse hit-testing on the patch grid was verified earlier
  with xdotool and is unchanged here.
- Xvfb is not a compositor and has no window manager; behaviour with one is untested.

## Reproduce

```bash
bash /mnt/c/tmp/live2.sh     # Xvfb + real binary + xdotool + xwd, one invocation
python3 /mnt/c/tmp/xwdstat.py /tmp/live2.xwd
```
