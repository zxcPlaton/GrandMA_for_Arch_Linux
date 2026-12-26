# Native preset addresses and sparse slots

The old port used one-based preset **type** numbers and compacted the
non-null children of each preset collection. This was an addressing bug, not
an alternative numbering scheme. Historical A/B notes showing e.g. Color
`5.1` or Dimmer `2.2` established that some values decoded and could be
recalled under the **old port's** address; those notes did not establish the
original desk address. The original 3.9 console uses All=0, Dimmer=1, Position=2,
Gobo=3, Color=4, Beam=5, Focus=6, Control=7, Shapers=8, Video=9. Object
slots within a type are one-based.

The following framing was read independently in two previously authorized
modern show copies. Only structural aggregates are reported here; the files,
names, images and raw values are not part of this repository.

| Class | Exact framing |
|---|---|
| 27 (Setup) | Top-level; child count at payload+68, includes class 30 |
| 30 (Preset Type collection) | Child count at payload+32, ten class 31 objects |
| 31 (Preset Type) | Length-prefixed short name at payload+24; immediately followed by length-prefixed pretty name; then two matching LE u32 type indices, 0 through 9 in both samples |
| 62 (Preset Pool collection collection) | Top-level; child count at payload+72, ten positional class 64 records |
| 64 (Preset Pool) | Child count at payload+24; positional class 65 objects and null slots |
| 65 (Preset) | Existing class-specific body/label and known value decoder with exact record end bounds |

Every non-null child has a class ID and absolute 64-bit endpoint, and the
whole list must consume its parent's record exactly. A null child is just a
zero class ID and occupies one slot. For example, both samples had a
Position collection of 40 positions with many holes and a Color collection
with occupied slots beyond earlier holes. Deleting a hole from the record
inventory changes the identity of every following preset and is invalid.

The browser list and executable programmer now share the same validated
native inventory. Native objects with unreadable/unsupported values can
remain visible at their actual slot, but no executable values are invented.
A corrupt native address structure is refused rather than silently shifted.
Typed and flat keys already persisted by the port's own .show format are
not migrated or reinterpreted. The address correction applies only when
reading an original native show.

The synthetic native-preset entrypoint test generates sparse All, Dimmer
and Color objects and an independent physical patch with native attribute
IDs. It exercises direct recall, missing slots, attribute-vs-intensity
separation, corrupt type-index refusal and Save/Load of the port's own
format. These generated records test the recovered framing, not every
original preset scope, attribute remap or storage mode. The same native
inventory remains reusable by imported typed preset windows.
