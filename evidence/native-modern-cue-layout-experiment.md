# Experiment: where are cue names / numbers in a modern (3.9.x) show?

## Question
After Ghidra proved the *legacy* layout (name = u32 length + bytes at payload+20),
does the modern 3.9 format keep the same layout, and can cue numbers be read?

## Method
Real shows with many cues, read by the existing `gma2-show` (which already
decodes the container/child tree):

| show | version | sequences | cues |
|---|---|---|---|
| `mean girls.show.gz` | 3.9.60.38 | 95 | 314 |
| `theatre_demo_show.show.gz` | 3.9.60.38 | 14 cues total | |
| `rpu demo show.show.gz` | 1.2.0.0 | legacy | 1 |

Experiments performed (all scripts kept in `C:/tmp/exp*.py`, run in WSL):

1. Byte map of cue bodies (offset 0..320, 4-byte slots), counting how many
   distinct values each slot takes across all 314 cues.
2. Search for length-prefixed strings (u32 len + exactly that many printable
   bytes — the grammar proven from `140339300`) at *every* offset of every cue.
3. Search for raw printable runs (>=3, >=6 chars) inside cue bodies.
4. Statistical test of candidate "cue number" formulas across the 1..N
   invariant per sequence.
5. Entropy / printable fraction of cue bodies vs legacy.

## Results — negative, stated plainly

| hypothesis | test | outcome |
|---|---|---|
| name at a fixed offset (modern) | length-prefixed scan, 314 cues | **no offset** is consistent; best hit rate 43/314 and text was `"`/`` ` `` |
| `u32@+12 == 1..N` per sequence | 95 sequences | **0 / 95** pass |
| `(u16@+2 >> 2) + 1` as cue number | 95 sequences | **89 / 95 violate**; initial "fit" was overfitting noise |
| `u16@+2` multiple of 512 | 290 c4-03 cues | **false** |
| cue bodies are mostly text | printable fraction | **6%** — bodies are binary |

Byte map findings that *are* solid (constants across all 314 cues):

```
+16  04 01 00 00   constant
+20  00 00 00 00   constant
+32  00 00 38 00   constant
+52  00 00 00 00   constant
+56  ff ff ff ff   sentinel
+60  ff ff ff ff   sentinel
+64  00 00 80 bf   float -1.0
+68  00 00 80 bf   float -1.0
+76  01 00 00 00   constant
+88  00 00 00 00   constant
```

`+56/+60 = 0xFFFFFFFF` and `+64/+68 = -1.0f` match the constructor-observed
members `+0xac`/`+0xb0` (int sentinel `0xffffffff`) and `+0xb4` (float `-1.0`).
So the *legacy* member layout is corroborated, but the modern stream does not
store the name as a length-prefixed field at a stable offset.

## Conclusion
The modern 3.9 cue name is **not** at a discoverable fixed offset and is not a
plain length-prefixed string in the cue record. The experiment therefore does
**not** yield cue names or numbers for modern shows. No formula was adopted from
it — two candidate formulas were tested and both failed, so they are discarded,
not "tuned".

This is recorded as a negative result. The port keeps reporting
`<no name>` / no cue number for modern shows, which is honest.
