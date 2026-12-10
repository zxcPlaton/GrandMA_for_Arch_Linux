# Art-Net on the wire, from a real show

Until this measurement, Art-Net was verified "on sockets" in the weak sense: a packet
was built and a unit test read its bytes back. Never from a loaded show through a real
`Console` with a real `ArtNetSender` and a real `recvfrom` on the other end. The user's
requirement is about what happens on a rig, so this closes a real gap.

## Setup

Loopback UDP, a listener bound before the sender is constructed, a show loaded the way
the application loads it (patch, channel attributes, cues), and `Go Sequence 95` — the
sequence that actually carries levels in `mean girls`.

## Result

```text
go 1: dmx_frame nonzero=146  packets=1
go 2: dmx_frame nonzero=150  packets=1

pkt1 len=530 dmxlen=512 nonzero=146 first=ch37=128
pkt2 len=530 dmxlen=512 nonzero=150 first=ch37=128
RESULT packets=2 total_nonzero=296
```

Packet length 530 = 18-byte Art-Net header + 512 DMX slots. Header opcode `0x5000`
(ArtDMX), sequence increments per packet. Channel 37 is the first lit slot, at 128.

Two independent things agree: `dmx_frame(1)` (what the monitor shows) and the bytes a
listener received. That is the property that matters — a monitor that derives levels
separately from the sending path can display a plausible rig while the wire is dark.

## Three of my own mistakes, all of which produced zeroes

Each one made the wire look broken while the port was fine:

1. Called `console.apply(cmd, programmer)` without `programmer.apply(cmd)` first. The
   console copies the programmer, so it copied nothing, and both calls still returned
   ok. Fixed by staging first; pinned by a test.
2. Called `ArtNetSender::send_all_universes(con.output_values(), ...)` directly instead
   of giving the console a sink. Raw show channels live in the console's channel layer,
   not in the fixture-percent map, so the packet was all zeroes. Giving
   `Console` a sink is the supported path (`Console(std::shared_ptr<OutputSink>)`).
3. Passed universe `1` to `make_artnet_sink` whose parameter is **0-based**. The levels
   went to universe 2; the patch uses universe 1, so nothing landed where the listener
   was looking. With `0` the same command lights 146 slots.

A fourth, in the harness only: a `Spy` sink that did not implement `ok()`, `protocol()`
and `frames_sent()` is abstract and cannot be constructed — a compile error, not a
silent one.

## What this does not prove

It does not prove behaviour on physical hardware: no rig, no node, no operator. It
proves the application produces correct ArtDMX packets carrying the levels it shows.
sACN/E1.31 is verified the same way (its own tests) but not re-measured here.

## Reproduce

```bash
/tmp/wire_show ".../mean girls.show.gz"    # real UDP loopback + real show
/tmp/sinkprobe ".../mean girls.show.gz"    # what the sink is handed
```
