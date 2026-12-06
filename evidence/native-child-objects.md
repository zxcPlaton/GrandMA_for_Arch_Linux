# Nested objects recovered — Steps 1 (2026-12-06)

The show is no longer a flat list of 29 roots. The object tree is now walked,
with real semantic relationships recovered.

## Method: structural proof, not guessing
`decode_children` (src/tree.cpp) tries every position inside a payload where a
child block could start and keeps a candidate **only if the whole block ends
exactly at the parent's end offset**, every child endpoint is inside the parent,
and endpoints advance monotonically. That exact-end rule comes from the
recovered grammar (`140175d50` reads a count then per-child id + endpoint;
`140175f70` enforces an exact position). A wrong start cannot reproduce the
exact end, which is why this works without a per-class property schema.

Unknown class IDs are not rejected, but a candidate whose ids are all known is
preferred — that is what suppresses false positives.

## Verified recovery on the official demos

| Show | Roots | Objects in tree | Nodes with decoded children | Max depth |
|---|---|---|---|---|
| rpu demo show (1.2.0.0) | 29 | **2563** | **361** | 5 |
| gma2_start_show (3.0.0.0) | 45 | **3301** | **519** | 6 |

That is ~88x and ~73x more objects than the root-only reader saw.

## Recovered relationships (real semantics, not names only)
```
7  DB_NETWORK_PROTOCOL_COLLECT
  9  DB_PROTOCOL_ARTNET
  10 DB_PROTOCOL_ETC
  11 DB_PROTOCOL_PATHPORT
  12 DB_PROTOCOL_ACN
  13 DB_PROTOCOL_SHOWNET

17 DB_NETWORK_CONFIG
  18 DB_NETWORK_STATION_COLLECT
    19 DB_CONSOLE_STATION   (x6)
    21 DB_3D_STATION

91 DB_SEQUENCE_POOL_COLLECT
  92 DB_SEQUENCE_POOL
    93 DB_SEQUENCE
      95 DB_CUE
        96 DB_CUE_PART
```

So cue structure is reachable: pool -> sequence -> cue -> cue part. The port
window now lists recovered cues in the viewport and sequences in the right pool.

## Integrity checks
`tests/tree_tests.cpp` asserts, for every decoded node: children start after the
parent payload, end at or before the parent end, payload <= end, and end is
inside the container. Plus two synthetic cases proving the rule both ways:
- a block ending exactly at the parent end is accepted;
- the same block one byte short is rejected.

CTest: **11/11** in Release and **11/11** under ASan+UBSan, 0 warnings with
`-Wall -Wextra -Wpedantic -Wconversion`.

## Honest limits
- Property *values* inside each object are still not decoded (schemas know
  names/order for 99 classes, not binary field order).
- Some child blocks are not provable and stay `children_decoded=false`; the
  code reports that rather than inventing an empty list.
- Cue numbering/timing/fade values are not read yet; only the cue records exist.
- Classes 69 and 83 remain unnamed (no recovered descriptor).
