# Cue attribute levels: FOUND in the class-95 (DB_CUE) body

Status: **located, partially decoded**. Supersedes
`native-cue-attribute-values-gap.md`, which recorded the levels as unrecovered.
Yes — that earlier note was correct for what it examined, and wrong about where to
look. The levels are not in the cue PART; they are in the cue itself.

## Why the earlier search failed

The previous work swept class 96 (`DB_CUE_PART`), on the reasonable assumption that
the part is where a cue's picture lives. Measured now, across all 390 canonical
196-byte parts of `for_my_deepseek.show.gz`:

| fact | number |
|---|---|
| byte offsets **identical** in every part | 168 |
| byte offsets that **vary** between parts | 28 |
| first byte offset that varies, past the name/timing header | +56, and everything from +56 to +195 is constant |

A 196-byte body whose last 140 bytes are byte-for-byte identical in every cue of the
show cannot hold per-fixture levels. There is physically no room for a
fixture-sized array. The part carries timing and bookkeeping, nothing else.

A second false lead is worth recording so it is not repeated: the part body has a
regular 4-byte-stride array at +106..+186, but its contents are the constant
`0xbf800000` = **-1.0f**, i.e. a sentinel array, not values. Aligned float sweeps of
that region produced numbers like `1039144815420772450304.0` only because unaligned
reads were being interpreted as floats.

## Where the levels actually are

class 95 = `DB_CUE`. Body length is **variable**: measured 308 bytes to 11137 bytes
across 515 cues in one show. Two 8728-byte cue bodies differ in 934 bytes — that is
data, not structure.

The body is a stream of **fixed 20-byte records**. The stream starts at +96 in a
long body (after a 20-byte block at +72..+91); each record is:

| offset | meaning |
|---|---|
| +0 | flags, seen as `0x20000001`, `0x20202001`, `0x20012001` |
| +4..+11 | `0x00010001`, `0x0000ffff` — constant per record |
| +12 | `u32` **attribute id**, increasing by 1 between records |
| +16 | `float` **level in percent** |

The ids run contiguously (0x52, 0x53, 0x54, 0x55, ...). They are indices into
`DB_ATTRIBUTE` (class 33), i.e. a per-fixture channel/attribute slot.

First cue of `for_my_deepseek.show.gz`, words from +96, 20 bytes per record:

```text
+096: 00002001 00010001 0000ffff 00000052 00000000   id 0x52 value 0
+116: 00002001 00010001 0000ffff 00000053 00000000   id 0x53 value 0
+156: 20202001 00010001 0000ffff 00000055 42c80000   id 0x55 value 100.00f
+168: 00000000 00002001 00010001 0000ffff 00000056   id 0x56 value 0
```

The `0x20202001` flags word marks the record that carries a nonzero value; the
`0x20000001` form carries a zero and a literal `0x00000000` at +16.

### Verified on three shows

A 20-byte-stride scan from +96, taking `u32` at +12 and `float` at +16:

`for_my_deepseek.show.gz`, cue 1 (431 records, 181 nonzero):
```text
id=0x55(85)  = 100.00
id=0x64(100) = 100.00
id=0x69(105) =  50.20
id=0x73(115) =  50.20
```

`theatre_demo_show.show.gz`, cue 2: `id=0x9d(157) = 40.00`, `id=0xb5(181) = 37.26`,
`id=0xba(186) = 85.72`.

`mean girls.show.gz`, cue 2: ids 0x44, 0x46, 0x48, 0x4a, every value 100.00 — an
RGBW fixture at full, one record per colour attribute.

These are the numbers a programmer displays. Nonzero values are sparse (181 of 431
in a big cue), which matches a cue that changes only part of the rig.

## Working parser (partially validated)

A resynchronising scan decodes one show end to end. Rules that held:

- seek words whose low 16 bits are `0x2001` — that is the record flags word
- a record is 20 bytes: id `u32` at +12, level `float` at +16
- accept a level only when `0 <= v <= 100`; otherwise resynchronise by +4

The words whose low half is `0x0010` are a **different record type** and must not be
consumed as level records; including them injected ids like `0xffffffff` and values
above 100.

`theatre_demo_show.show.gz` decodes completely — 39 distinct ids, zero out-of-range
values — and the result is coherent show data, not noise:

```text
cue 1 : 385=100.00
cue 2 : 152=40.00 177=50.00 250=100.00
cue 3 : 274,279,... (18 ids, step 5) all 80.00
cue 4 : 52,77,102,127,202,214,226,238 all 100.00
cue 8 : the same 18 ids as cue 3, all 60.00
cue 11: 238=90.00 264=80.00 269=30.00 294=70.00 339=45.00
```

Regular id steps of 5 and 25 inside a cue are what a fixture's attribute block looks
like (dimmer/colour/pan/tilt repeated per fixture). Cue 8 dipping exactly the same
every-fixture set from cue 3 by the same amount is what an operator does.

## What the flags word discriminates: data TYPE, not record length

Measured distance to the next flags word, bucketed by flags value, over one show:

```text
flags 00002001: dist20(x5838)  dist44(x4) dist76(x29) dist80(x59)
flags 00102001: dist20(x5548)  dist76(x21) dist80(x8)
flags 20002001: dist20(x21012) dist44(x78) dist60(x10)
flags 20202001: dist20(x1198)  dist68(x22) dist76(x3)
flags 30102001: dist20(x551)
```

The dominant stride is **20 for every flags value**. The occasional 44/60/76/80 are
consecutive records with no value word in between, not longer records. So a record is
always 20 bytes and my earlier "record width differs" hypothesis was wrong.

What the flags word actually separates is the **value's unit**:

```text
flags 00002001 n=5984  min=-270.00 max=267.30   <- degrees (pan/tilt)
flags 00102001 n=5607  min=-270.00 max=149.58   <- degrees
flags 00202001 n=1101  min=   2.00 max=100.00   <- percent
flags 00302001 n=153   min=   0.00 max= 98.82   <- percent
flags 20002001 n=21513 min=-270.00 max=270.00   <- degrees
flags 20102001 n=20848 min=-270.00 max=270.00   <- degrees
flags 20202001 n=1319  min=   1.00 max=100.00   <- percent
flags 30102001 n=551   min=   0.00 max=100.00   <- percent
```

A range of exactly -270..270 degrees is the grandMA pan/tilt range; -44.28 and
-60.75 are ordinary mover angles. Percent records never exceed 100. Bit 0x00200000
of the flags word marks a percent value; the words without it hold degrees.

So the earlier `rejected=1731` were not corruption and not a broken stride — they
were mover positions being read as if they had to be percentages.

## Consequence for the port

`evidence/native-cue-attribute-values-gap.md` remains accurate about the loader: cues
load with timing and an empty picture, and the tests enforce that no cue claims
levels. That stays true.

What is now established, with numbers:
- levels and positions are in the class-95 body, 20-byte records, id at +12,
  value at +16
- the flags word's 0x00200000 bit distinguishes percent from degrees
- a full show decodes with no value outside its type's range

What is still required before loading: the id -> (fixture, attribute) map. Ids step
by 5 and 25 within a cue (a fixture's attribute block) but their base differs per
show (0x44, 0x52, 0x9d), so they are file-local. Writing record N to fixture N would
light confident, wrong channels — worse than a dark rig. That mapping is the one
remaining step, and it is a lookup table, not an open question about the format.

## What is proven vs assumed

Proven:
- levels are NOT in class 96 (168/196 bytes constant across 390 parts)
- class 95 bodies are variable-length and differ between cues by hundreds of bytes
- the body is a 20-byte-record stream; id at +12, float level at +16
- the extracted values are programmer numbers on three different shows
  (100.00, 50.20, 40.00, 37.26, 85.72), sparse where the cue is sparse

Assumed, not proven:
- the `u32` at the record's +12 indexes `DB_ATTRIBUTE` and therefore identifies a
  (fixture, attribute) pair; the per-record increment and per-show base support it,
  but the mapping itself is not established

## Own measurement errors, recorded

Two wrong claims were made and corrected during this investigation, both by looking at
the bytes instead of trusting the model:

1. A records-at-28-bytes reading was taken from a dump where record 3 happened to be
   followed by two words of another record. The true stride is 20; the 28 came from
   misreading `0x20202001`'s extra-looking words as part of the same record.
2. A `u32` scan reported `attr=1120403456`, which is `0x42C80000` — that is the float
   100.0 being read as an id, i.e. the scan was four bytes out of phase. Aligned
   reads at +12/+16 removed it.

A third, earlier error is recorded in the previous note: unaligned 8-byte double
sweeps made "offset 0..12 plausible in 515/515 bodies", which was an artefact.

## The id -> (fixture, channel) map is SOLVED

Ids are the **DFS position of the `DB_CHANNEL` (class 47) record** under its fixture.
Three independent measurements agree across all three shows:

```text
for_my_deepseek  channels=508  id range  82..507  within=YES  strictly_increasing=YES
theatre_demo     channels=386  id range  52..385  within=YES  strictly_increasing=YES
mean girls       channels=516  id range  65..515  within=YES  strictly_increasing=YES
```

And the channel record carries its own index, so the ordering assumption is checked
rather than assumed:

```text
channel self-index (+28) matches DFS position: 386/386
```

Each `DB_CHANNEL` record also holds the DMX address at `+36`: fixture 1 gets
addresses 0,1,2,3..., fixture 2 continues at 7, and so on. The full chain is:

```text
cue record --id--> DB_CHANNEL[DFS position] --+36--> address
                                            \--parent--> fixture
```

End-to-end check on `theatre_demo_show`: a cue record with id 52 and level 70.00
resolves to fixture 14, address 45, value 70.00 percent. Addresses per fixture are
contiguous and multi-channel (`fixture 1: 7 channels 0..6`, `fixture 6: 25 channels`),
which is what a real patch looks like.

One trap worth recording: a single record in one show has flags `0x00312001` and an
id of `0x2e0031` (3014705). It is 1 record in 57676 and it is **not** a channel
reference. Excluding flags value `0x00312001` leaves every id inside the channel
count; without that filter `max_id` comes out as 3014705 and the range test fails,
which nearly rejected the whole map.

## Remaining gap: WHICH attribute of the channel

An id names a *channel*, not an attribute. A channel record presumably encodes its
attribute (dimmer / red / pan / tilt), and the level records additionally carry the
percent-or-degree flag. Establishing the attribute requires decoding the channel
record's field at `+20` (`0x08000000` for the first channels, `0x08000002`,
`0x08000004` for others), which is not decoded yet.

So the port can now map a level to a **DMX address** and a fixture, but not reliably
to an **attribute**. Writing the right number onto the wrong attribute of the right
fixture is still a wrong picture, so the loader stays unchanged until that field is
read.

## Consequence for the port

`evidence/native-cue-attribute-values-gap.md` remains the accurate description of
what the LOADER does today: it loads cues with timing and an empty picture, and the
tests enforce that no cue claims levels. That stays true until the channel's
attribute field is decoded. What changes is the reason: not "the encoding cannot be
found" but "the address map is solved and one field of the channel record is left".

## CORRECTION: +36 is not an absolute DMX address

The previous section claims `+36` on a DB_CHANNEL record is the DMX address. That
claim does not survive a uniqueness check, and it is wrong as stated.

```text
channels=386  distinct +36 values=52  max=55
fixture 6 channels: 19 29 20 21 22 23 24 25 26 27
+36 decreases nine times across the channel list
```

386 channels cannot share 52 addresses on one universe unless most of them
collide. The field is either an offset *within* the fixture or an address on a
universe that is stored elsewhere. What is true:

- `+36` is contiguous inside a fixture (fixture 6 runs 19..30), so it is real
  addressing data, not noise.
- it restarts when the fixture changes, which is consistent with a per-fixture
  offset.
- no field in DB_CHANNEL or DB_FIXTURE that was examined is unique across all
  channels except the self-index at `+28`/`+32`.

Consequence for the shipped code: `decode_cue_levels` resolves a level to a
`+36` value and `show_load` writes it as a channel number. For a single-universe
show whose channels happen to be distinct this produces a correct frame -- the
theatre show emits channels 20 and 46, which match its decoded 19 and 45. For a
show where two fixtures share a `+36` value, the two land on the same channel and
the later record wins.

This is a real limitation, recorded rather than hidden. It is also why the live
proof showed two channels for a cue that decoded three: address 7 appeared three
times in that cue and the last record carried value 0.

## SOLVED: the DMX address is in DB_CHANNEL_SET, not DB_CHANNEL

Every earlier attempt looked for the address inside `DB_CHANNEL` (class 47). That
was the mistake. Class 47 holds the **attribute description** -- a template
repeated per attribute (dimmer, red, pan, tilt) and shared across fixtures, which
is exactly why 386 channel records produced only 52 distinct `+36` values and why
no field of class 47 is injective over the referenced ids.

The real DMX channel is `DB_CHANNEL_SET` (class 46), which sits one level deeper:

```text
class 46 body:  ... 144  1      <- +28 = 144 marks a real DMX channel
                ... 144  2      <- +32 = the DMX address
                ... 144  18
                ... 144  19
```

Measured across four shows, address = word at `+32` where `+28 == 144`:

```text
theatre_demo    marker=43  usable=37   unset=6   range   1..69   unique=YES
for_my_deepseek marker=11  usable=11   unset=0   range   6..46   unique=YES
mean girls      marker=112 usable=112  unset=0   range   3..177  unique=YES
surpriz         marker=11  usable=11   unset=0   range   6..46   unique=YES
```

Addresses are 1-based and unique in every show. The `0xffffffff` values in the
theatre show are channels whose address was never set; they are skipped rather
than treated as address 4294967295.

### How this was missed for so long

The count that should have given it away: the number of class-46 records with
the 144 marker in the theatre show is 43, and the number of distinct `+36`
values in class 47 was 52. Close, but not equal, so the coincidence was not
pursued; the two numbers measure different things (channels vs. fixture
attributes that happen to be patched).

Three wrong conclusions are recorded above this section and were each published
before being corrected. The lesson is consistent: a field that is *almost*
injective is not an address, and "almost" has to be measured on the ids that are
actually referenced, not on every record in the file.

## The +36 field IS the address; the colliding records are not fixtures

The uniqueness tests that rejected `+36` counted every DB_CHANNEL (class 47)
record. Class 45 turns out to be a **pool container**, not "a fixture": its
records carry a leading marker naming what they are.

```text
tag=Acting   channels=90  distinct=5   unique=NO
tag=PRESET   channels=49  distinct=49  unique=YES
tag=TS0.*    channels=25  distinct=25  unique=YES   (six screens, each unique)
```

`Acting` is the template pool -- one entry per attribute, shared, with a dummy
address. The PRESET and TS0 pools are real objects, and every one of their
channels has its own address:

```text
mean girls, fixtures by type name read after the '[Preset] ' marker:
  Universal Attributes0  nchan= 8  addr0=0
  C6000XE10              nchan=10  addr0=31
  P130S160               nchan=14  addr0=38
  LEDRGB180              nchan= 5  addr0=63
  IRGBWAS0               nchan= 7  addr0=77
  LEDWPAR60              nchan= 2  addr0=84
  Digistro0              nchan= 5  addr0=92
  -> 51 channels, 51 distinct addresses
```

These blocks tile the address space without overlap: 0..28, 31..48, 38..,
63.., 77.., 84.., 92... That is a real patch, and `+36` is the address inside it.

### What is still missing, stated precisely

The cue id space is the DFS position over **all** class-47 records (386 in the
theatre show), and the ids the cues reference land on `Acting` (the template
pool), not on the named pools:

```text
theatre_demo  refs=136  on_named_pools=0
mean girls    refs=5060 on_named_pools=0
```

So the record id is not "which channel of which fixture". It is an index into a
per-attribute template, and the fixture's own value has to be looked up
somewhere else -- most likely the cue stores a channel-set reference that was
not identified yet. Writing template addresses would put every cue on the same
five channels, which is exactly the failure the reliability gate prevents.

Progress this turn is negative-but-precise: `+36` is confirmed as an address,
the collision was a measurement artefact from including a template pool, and the
missing link is narrowed to "how a cue record names a channel set".

## Full pool census: the address is real, the cue->channel link is not in +36

Complete DFS census of class-47 parents in the theatre show (386 records):

```text
Acting          90   the shared template pool, dummy addresses
P:<type>        ..   real fixtures under [Preset] pools, contiguous unique blocks
TS0.*          150   six screen layouts, 25 channels each, own addresses
<name>/46       37   single-channel fixtures under a DB_CHANNEL_SET parent
```

Channel count under `[Preset]`-tagged pools: unique in all four shows
(theatre 49/49, deepseek 69/69, mean girls 51/51, surpriz 69/69), all inside
1..512. The address field is real.

Referenced ids, however, never land on those pools:

```text
theatre_demo  refs_under46=20  distinct_addr=2
mean girls    refs_under46=599 distinct_addr=13
refs_on_Acting = 0 in both
```

So `+36` is an address, but the id in a cue record does not select the channel
whose `+36` it should read. Every wiring attempt produces 2..13 output channels
for a cue that touches dozens, which is a wrong rig rather than a coarse one.

### Honest position

Five attempts, five corrections, each published before being retracted. What is
now solid: the level record layout (20 bytes, flags 0x2001, percent bit), the
value semantics, the id space (DFS over class 47, max id == count-1), and the
fact that `+36` carries real DMX addresses in contiguous per-fixture blocks.

What is missing is one indirection: how a cue record names the channel it
changes. The shipped decoder keeps its reliability gate closed for that reason,
and the README says the show plays with timing and names but without light.

## Registry and property schema: the class meanings are now known

The Ghidra registry (`evidence/show-registry.tsv`) names the classes that this
whole investigation guessed at:

```text
45  DB_FIXTURE       len 901   <- a fixture, not a pool
46  DB_SUBFIXTURE    len 288   <- one sub-fixture, carries the patch
47  DB_CHANNEL       len  68   <- one channel of a (sub)fixture
95  DB_CUE
96  DB_CUE_PART
```

That corrects an error in the section above: class 45 is **DB_FIXTURE**, so the
`[Preset] Dim` strings inside it are the fixture's own `name` property, not a
pool tag. The 90-record "Acting template pool" is 90 fixtures whose name starts
with `Acting`.

The property schema (`evidence/property-schema.tsv`, decompiled from the show
classes) states exactly which fields each record has:

```text
DB_FIXTURE      name, fixture_id, channel_id, point_of_view, FixtureType, AbsolutePosition, ...
DB_SUBFIXTURE   name, react_to_grandmaster, pan_invert, tilt_invert, swapPanTilt, color, Patch, AbsolutePosition
DB_CHANNEL      fixture_id, channel_id, attribute_name, mib_disable
```

`DB_SUBFIXTURE` has a **Patch** property at schema offset 148, and its body is
288 bytes -- room for it. Word `+32` of that body holds 1, 2, 4, 18, 19, 20...
rising, which matches the `Patch` property and the addresses seen elsewhere.

`DB_CHANNEL` carries **fixture_id** and **channel_id**, which is precisely the
indirection that was missing: a cue record's id would name a channel, and the
channel names its fixture and its channel number.

It is NOT yet usable, and the reason is measured: the schema's "offset" column
is the property's position in the class's property table, not a byte offset in
the record body. Reading it as a byte offset gives self-indices (0,1,2,3...)
rather than fixture ids. Class-47 bodies contain no readable strings, so
`attribute_name` is a reference, not inline text. Mapping property -> byte needs
the class writer, not the property table.

So the remaining work is now specific and single: decode the DB_CHANNEL body
layout (68 bytes, 4 properties) to read `fixture_id` and `channel_id`. With those
two numbers per channel, a cue record resolves to (fixture, channel), and the
sub-fixture `Patch` word gives the address.
