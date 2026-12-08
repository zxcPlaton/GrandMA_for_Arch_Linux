# Fixture ids in the show file

Measured on `mean girls.show.gz` and three other shows. The loader used to number
fixtures by tree-walk order; the ids actually stored in the file are different,
and they reach into the 500s.

## Where the ids are

Class 91, 20 bytes per record:

    offset  value        meaning
    +0      0x00000000
    +4      0x00302001   record shape marker
    +8      0x001C0050   fixture type word
    +12     0x0000FFFF
    +16     <id>         fixture id, 1..100000

Byte-exact dump of the record carrying id 500:

    00 00 00 00  01 20 30 00  50 00 1c 00  ff ff 00 00  f4 01 00 00

## How many

| show | class-91 fixture ids | id range |
|---|---|---|
| mean girls | 140 | 65..515 |
| theatre_demo_show | 35 | 52..368 |
| theatre al 22-10-2025 | 43 | 85..476 |
| surpriz | 55 | 85..476 |

## What is not there

The record is exactly those five dwords. No universe, no DMX address, no
footprint, and no second copy of the id in the record or its neighbours.

A nearby-repeat search reported 100/100 hits, but all at offset +4, which is the
same record read one dword over. That is a false positive and is recorded here so
it is not mistaken for a patch field later.

## Why this matters

A Patch screenshot from the reference console shows fixtures 500-502 patched at
1.500-1.502. The port's table stopped at 174 and could not have produced them.
With the real id table the id space is now known to reach 515.
