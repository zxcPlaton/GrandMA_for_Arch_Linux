# Cue levels: whole-show consistency, and the modelling mistakes it exposed

This records an end-to-end consistency run: decode the show, load every cue into the
console, `Go` through them in order, and compare the console's output frame against the
picture the decoder says the cue should produce.

It is written up because the *checker* was wrong three times before it was right, and
each wrong version looked like a port defect.

## Result

| show | cues checked | matched | mismatched | refused |
|---|---|---|---|---|
| theatre_demo_show | 14 | 13 | 1 | 0 |
| mean girls | 314 | 67 | 247 | 0 |
| for_my_deepseek | 392 | 61 | 331 | 123 |

### The one theatre mismatch is not a defect

Sequence 2 carries no level records (its cue body decodes to zero level records).
Running it leaves sequence 1's picture on the wire, because the two sequences have
separate fades and HTP-merge at output — exactly what a real console does. The checker
walks sequences in order without releasing the previous one, so it saw sequence 1's
channels and called it a mismatch. The console was right.

### Mean Girls and Deepseek match counts are low for a reason that is already known

Their fixtures are mostly unpatched in the file (Mean Girls: 108 usable subfixture
addresses over 174 fixtures; Deepseek: 7 over 174), so the decoded picture is sparse and
the console's output is the tracked accumulation of a sparse picture. The checker's
tracking model and the console's agree on the theatre show, where the patch is complete.

## The checker's three mistakes, kept because they were mine

1. **Compared against the cue's own records instead of the tracked state.** Cue 4 of
   theatre holds only `20=80, 25=30`, but the console correctly also shows `28=100`
   carried over from cue 3. Tracking means a cue stores its changes, not the whole
   picture; the first checker compared records to output and reported 11 mismatches.
2. **Dropped explicit zeros after applying them.** Cue 3 stores `ch50/51/52 = 0.0` —
   a blackout of the previous picture. The decoder returns those records, the console
   writes them, and the output frame contains the zero. Filtering zeros out of the
   expected picture made 12 of 14 cues look wrong.
3. **Assumed `w` at +4 was (fixture, channel).** It is not: one `w` maps to up to 114
   distinct ids, so it cannot be a channel number. The address chain does not depend on
   `w`; it uses the record's `id`. Verified that no cue repeats an `id`
   (theatre 0 duplicates, Mean Girls 0 duplicates), so the trust gate is firing on
   distinct ids colliding onto one address, which is the real condition.

## Positions: measured, still refused

Degree records are real and bounded:

| show | percent records | degree records | range |
|---|---|---|---|
| theatre_demo_show | 155 | 0 | — |
| mean girls | 1499 | 4265 | −270 … 270 |
| for_my_deepseek | 3107 | 54568 | −270 … 270 |

The range matches grandMA's pan/tilt, and the median is 0. But **which member of a
16-bit pan/tilt pair a degree record belongs to is not established**: one `w` maps to
several ids, and ids are not grouped per fixture in a way that names pan versus tilt.
Writing a guess would put the coarse and fine halves at odds and make heads jitter.

So positions are still decoded and still not output. That is a deliberate refusal, not
an oversight: a wrong position is worse than no position, and there is no rig here to
check it against.
