# Cue levels reach the wire — packet evidence

This is the proof that the address chain produces light, not just a plausible
decoder table. Everything below was run, not reasoned about.

## The chain

```text
a record in the DB_CUE body carries  id at +12, value at +16
id == DFS position of a DB_CHANNEL (class 47)
that channel's DB_FIXTURE ancestor (45) holds DB_SUBFIXTURE (46)
the first patched subfixture's +32 is the block start (all ones = unpatched)
address == block start + the channel's own DFS index inside the fixture
```text

## Chain, then console, then socket

Three stages, each checked separately so a wrong stage cannot hide behind the others.

**1. Loader → console.** `load_cues_into` on `theatre_demo_show.show.gz`, then
`apply(parse_command("Go Sequence 1 Cue 2"))`, then `tick` four times:

```text
cues loaded=14
cmd 'Go Sequence 1 Cue 2' ok=1 msg=Go cue 2
outputs=3: ch50=65 ch51=65 ch52=65
```text

**2. Console → socket.** The same frame through `ArtNetSender::send_all_universes`
at `127.0.0.1:9986`, captured by a raw UDP listener:

```text
ok=1 msg=Go cue 2 sent=1 sender_ok=1
len 530 from ('127.0.0.1', 51728) head 4172742d4e6574000050000e0000000002000000
  universe 0 nz [(50, 166), (51, 166), (52, 166)]
```text

166/255 = 65.1 %, matching the console's 65. Three adjacent channels at one level:
a coherent RGB wash. A wrong address map does not produce that by accident.

Header decoded: `Art-Net\0`, opcode `0x5000` (ArtDMX), universe `0`, 512 channels.

**3. Regression pin.** `tests/cue_levels_tests.cpp` (new, `cue-levels-unit`) builds
synthetic containers and asserts the five things that were wrong during discovery:

- the first channel lands exactly on the subfixture block start, not one off;
- a fixture with no subfixture writes nothing;
- an all-ones subfixture address is not an address;
- a collision inside one cue untrusts only that cue, leaving its neighbour loaded;
- an id past the channel table is ignored rather than clamped.

Suite: **30/30** CTest targets.

## Limitations, unchanged and stated

- **Mean Girls loads 32 cues with a picture of 314; Deepseek 37 of 515.** Their
  fixtures are mostly unpatched in the file: Mean Girls has 108 usable subfixture
  addresses of 174 fixtures, Deepseek 7. Whether that is a genuine unpatched rig or an
  object not yet decoded is **open** — class 59 was ruled out (`+116` runs 20, 21, 22,
  23 consecutively, so it is an id, not an address).
- **123 Deepseek cues are refused** because their own records collide on one address.
- **Position (pan/tilt) records decode but the loader takes only percent records.**
  No position is output.
- **Never run against real hardware or a live operator.**
