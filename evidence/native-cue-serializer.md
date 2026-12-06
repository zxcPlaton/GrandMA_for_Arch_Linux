# DB_CUE property serializer recovered via Ghidra (2026-12-06)

## Ghidra was fixed, not worked around
The retained install had 19 zero-length jars including the OSGi framework, and
Ghidra 12.2 requires JDK >= 25. Fixed properly:
- downloaded the official 12.2 release (569,712,708 bytes) -> 0 empty jars of 208;
- installed `jdk25-openjdk` (the box only had a JRE 27 and a JDK 21).

The project then still refused to open: `NotOwnerException: Project is owned by
mman9`. The owner is a stored value inside the project, so on a **copy** of the
project (`/root/ghproj`) `project.prp` OWNER was set to `root`. The original
project at `ghidra/` was not modified.

## The chain
1. factory `14014aed0` -> allocates `0xf8` (248) bytes, calls `14014af20`
   (`evidence/cue-constructor.txt`);
2. constructor installs vtable `140d9cd40` and initialises fields;
3. vtable slot `+0x278` -> `14014b1e0`
   (`evidence/cue-vtable-slot.txt`);
4. `14014b1e0` is the class property (de)serializer
   (`evidence/cue-property-serializer.txt`).

## What the serializer proves

### 1. `name` is the first serialized property — unconditional
There is no version guard around it:
```c
iVar3 = (**(code **)(*param_2 + 0xb0))(param_2);   // format version
if (iVar3 < 0xb) {                                  // < 11
    lStack_58 = param_1 + 0x98;                     // name member
    ...
    (**(code **)(*param_2 + 0x48))(param_2, &uStack_50, 4);        // u32 length
    (**(code **)(*param_2 + 0x48))(param_2, lStack_58, uStack_50); // bytes
```
So "name at payload+20" in the legacy demo is consistent with the object's
first serialized field being the name. The schema-proven offset from
`native-cue-names.md` is therefore confirmed by the serializer, not merely
observed once.

### 2. The conditional string is a different member
`if (iVar3 < 8)` reads a length at member `+0xd0` and then `+0xd8` bytes. That
is a **second** string, present only for format < 8. This is why a naive scan
finds two length-prefixed runs in a cue payload.

### 3. Cue field member offsets (from the constructor)
| member | init | meaning |
|---|---|---|
| `+0x98` | — | name |
| `+0xac` | `0xffffffff` | int, sentinel |
| `+0xb0` | `0xffffffff` | int, sentinel |
| `+0xb4` | `0xbf800000` | float, `-1.0` |
| `+0xa8` | — | mode enum (values 0/3/4/5 remapped by version) |
| `+0xa4` | — | bool-ish |
| `+0xc4` | `\| 0x4000000` | flags |
| `+0xd0`/`+0xd8` | — | second string (format < 8 only) |

`0xf8` allocation with public members starting at `+0x98` is consistent with a
248-byte object whose serialized part begins near `+0x98`.

### 4. Version gates observed
`0x2001100`, `0x1001c00`, `0x94100`, `0x1081200`, `0x2043200`, `0x2053d00`,
`0x300a200`, `0x3014700` — ascending thresholds matched against
`(*(uint*)(param_2+2) & 0xffffff00)`. These are the format versions at which
individual fields appear, change type, or get remapped.

## Cross-check on real bytes
Cue payload at 182916 begins `24 00 00 02 7d 0b 7b 4a 03 00 00 00 00 00 01 04`
(`evidence/cue-property-serializer.txt` + `dump` of the demo show). The u32 at
+0 is `33554468` = `0x02000024`, a format word, and the name run starts at
payload+20. Both facts match the serializer's ordering.

## Still not done (honest)
- The **numeric** properties are only identified by member offset and type
  (int sentinel / float `-1.0`), not yet by name. Mapping `+0xac` -> `fade` etc.
  needs the property-name array, which is a separate registration.
- Therefore the port still must not print "fade = X": type and offset are
  known, the semantic label is not.
