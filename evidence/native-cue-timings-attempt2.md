# Attempt 2: cue timing values in the file. Still not recovered.

## What was tried

Following the first investigation (which proved the member offsets `+0xe4`
`CueInFade`, `+0xe8` `CueOutFade`, `+0xec` `CueInDelay`, `+0xf0` `CueOutDelay`),
this attempt went after the property registration engine to learn the
serialization order.

### The engine chain, fully traced

| address | role | evidence |
| --- | --- | --- |
| `0x140173910` | registers a property descriptor into a global registry (548 callers) | `prop-engine-registry.txt` |
| `0x140332ee0` | builds a class descriptor: stores class id, name, and appends properties | `prop-engine-classdesc.txt` |
| `0x1403333b0` | appends one property pointer into a vector | `prop-engine-classdesc.txt` |
| `0x140334f80` | inserts the property into a sorted container keyed by name | `prop-engine-sort.txt` |
| `0x14018c330` | allocates that container node | `prop-engine-sort.txt` |

**Finding: property ids are not assigned by declaration order.** They are
inserted into a container ordered by property *name*, so the serialized order is
name-dependent, not the order the `{id, type, memberOff, name}` array is written
in. That is why the array in the file looks all-zero: the metadata is rebuilt at
startup from these registration calls.

This explains the earlier dead end but does **not** by itself yield the file
layout, because the descriptor structs those calls pass are themselves built at
runtime.

## The empirical result, and why it is rejected

A promising lead appeared: in `theatre_demo_show`, unmistakable times (`2.0`,
`3.0`) clustered at a **fixed distance from the end of the part body** (152 and
153 bytes), repeating across many parts. Measured on `mean girls` at that same
distance, the slot held `0.5, 1.0, 1.5, 2.0, 15.0, 20.0` — all sensible fade
values, and 32 of 314 parts were non-zero.

That looked like a real find, so it got a control test instead of being adopted.

**Control:** count, for every distance from 100 to 220 bytes from the body end,
how many parts hold a plausible time (0 < v <= 60). If distance 152 is a real
field position, it should stand out.

```
top distances: (310, 117) (310, 109) (309, 145) (309, 113) (309, 112)
               (308, 163) (305, 137) (304, 131) (303, 147)
median 74, max 310        <- distance 152 is not in the top group
```

Distance 152 is **not** special. A dozen neighbouring distances score the same
or higher. The "sensible fade values" appear at many offsets because the part
bodies contain repeated float-shaped padding (`0.0`, small integers, `-1.0`), so
"0 < v <= 60" matches noise wherever it is sampled.

A second warning sign: the slot's alignment mod 4 was `{0:181, 1:40, 2:50, 3:43}`.
A genuine serialized float field would sit at a fixed alignment because bodies
of the same class share a prefix layout; a value that moves across all four
alignments is being read out of varying padding.

**Conclusion: rejected.** This is the third coincidence-shaped candidate
discarded (after cue numbers and the 5-float run scan). The pattern is
consistent: with ~200-byte bodies of mostly padding, any "plausible float"
criterion matches at many positions.

## What is now known for certain

1. The member offsets of all five timing fields are proven (`+0xe0`..`+0xf4`).
2. The `-1.0` sentinel rule is proven.
3. Property metadata in the file is zero and rebuilt at runtime by 548
   registration calls; ids are name-sorted, not declaration-ordered.
4. **The file layout of the values is still unknown.**

## What remains, honestly

The static path is not exhausted, but it is expensive: it requires recovering
the descriptor struct contents that each of the 548 registration calls passes
(name, type, member offset, and the size/type table), then reconstructing the
name-sorted id assignment, then matching that order against the serialized
byte stream. That is a template-heavy reverse-engineering job on thousands of
scattered records, not a single function.

The alternative (dump `+0xe4..+0xf4` from a running instance of the original
binary) is excluded by the native route's own rules.

Until one of those is done, the port keeps saying timings are not recovered.
