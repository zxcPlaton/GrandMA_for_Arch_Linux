# Fixture ids in the show file

Measured on `mean girls.show.gz` and three other shows. The loader numbers fixtures
by tree-walk order; the ids stored in the file are different numbers, and the id
space reaches into the 500s.

## Where the ids are

Class 91, 20 bytes per record:

    offset  value        meaning
    +0      0x00000000
    +4      0x00302001   record shape marker
    +8      type word    see table below
    +12     0x0000FFFF
    +16     <id>         fixture id

Byte-exact dump of the record carrying id 500:

    00 00 00 00  01 20 30 00  50 00 1c 00  ff ff 00 00  f4 01 00 00

## Correction

An earlier claim of 140 ids for mean girls was an undercount: it required the
type word to be 0x001C0010, which is wrong by 64. The type word in that block is
0x001C0050. Counting every record of this shape without a type filter gives 219
distinct ids for mean girls, not 140.

## Records by type word (mean girls)

| type | records | id range |
|---|---|---|
| 0x001c0050 | 100 | 416..515 |
| 0x0004002e | 10 | 65..402 |
| 0x00040078 | 4 | 176..206 |
| 0x000a0009 | 4 | 278..293 |
| 0x0004005b | 3 | 258..388 |
| 0x0015000e | 2 | 380..384 |
| 0x001b0017 | 2 | 380..384 |
| 0x001c001b | 2 | 134..148 |
| 0x00040071 | 2 | 331..337 |
| 0x00040037 | 1 | 409..409 |
| 0x00170016 | 1 | 176..176 |

The 0x001c0050 block is a single contiguous run of 100 records.

## What is not there

The record is exactly those five dwords. No universe, no DMX address, no
footprint, and no second copy of the id in the record or its neighbours.

Two negative results, recorded so they are not re-chased:

- A nearby-repeat search reported 100/100 hits, but all at offset +4, which is the
  same record read one dword over. Not a patch field.
- Scanning relating offsets across the 100-record block found a series 444 bytes
  earlier holding 100 distinct values (65..492). Those are a second set of ids, not
  addresses: they do not match the block's own ids and are not a channel range.

## Why this matters

A Patch screenshot from the reference console shows fixtures 500-502 patched at
1.500-1.502. The port's table stopped at 174 and could not have produced them.
The ids are now known to reach 515.

## Not done

The loader still numbers fixtures by walk order. Switching it to class-91 ids needs
the fixture-to-id association, which the id table alone does not carry. That
association is what is still missing, not the id values themselves.
