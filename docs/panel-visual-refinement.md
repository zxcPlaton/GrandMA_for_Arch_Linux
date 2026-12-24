# Panel visual refinement (2026-12-24)

## Reference and scope

Existing authorized captures `evidence/host-onpc.png` (1552 × 928) and
`evidence/host-onpc-reference-load.png` (1368 × 832) show a black key face,
a narrow metallic/gold-toned perimeter rather than gold disks in the corners,
compact legible captions, and more emphasis on the numeric keypad and Please.
The baseline port visibly has filled gold corners and thin, widely spaced
stroke captions. These are independently observed differences, not claims
about every original view or exact font identity.

The change in `c681979` keeps the existing key positions, dimensions, hit boxes,
key routing and palettes. It replaces the filled corner discs with an
antialiased quarter annulus, matches the straight edge colours at the tangent,
and renders the authored glyph strokes with coverage and a proportional
horizontal fit. Key cap heights adapt to the available space; numeric keypad
and Please receive more emphasis; two lines fit the face. The renderer remains
native and has no additional font assets or dependencies. The existing ASCII
fallback behavior, rather than a new full international font, is in scope.

## Controlled screenshots

The two synthetic offline renders use the same fixed scene, with no vendor
program, live DMX hardware or network output:

```sh
gma2-port-offscreen scene.png --new '' \
  'Patch Fixture 11 At Universe 1 Address 1' 'Fixture 11 At 37' \
  'Store Cue 1' 'Window 1 DMX' 'Window 2 Fixture' 'Window 3 Channel' \
  'Go Cue 1'
```

* [Before](../evidence/visual-refine-2026-12-24/before.png): `f6ba797` baseline.
* [After](../evidence/visual-refine-2026-12-24/after.png): `c681979` with the
  modified UI translation units compiled and relinked against the existing
  baseline libraries. This is a targeted offline rebuild, not an Arch package
  or full clean integrated release build.

Both command logs were byte-identical. Baseline offscreen executable SHA256:
`07e2c50cc44e55ffd56e55871c0904d1f51413e71da1e54c9777a19150ffca4b`.
PNG SHA256 values:

```
9dc310dab54b1cd78dd080502c262754a9e581dc20a0f9e3efa88a757ffe1dd2  before.png
c49ccc5d95d182a4c93af298af45f513bb8ab6f48b8de97930d746c5372b9e1b  after.png
```

A representative Tools key caption was measured in the original capture
(crop x=1151..1199, y=37..76) and the two port renders (crop x=918..964,
y=40..77). Ink mask: RGB max-minus-min < 25 and green > 65. Bounding box and
ink pixel count were: original 37 × 12 / 135; before 36 × 14 / 91; after
30 × 12 / 131. These differently sized captures are illustrative only; they
show the change toward compact, filled lettering without claiming exact
pixel equivalence. The new captions are independently generated, not copied
from the reference screenshot.

## Regression checks

The final targeted surface suite passed, including thin-rim face and exact
straight edge color checks, partial glyph coverage/broad ink/cache determinism,
and small-key caption sizing, numeral emphasis, and two-line fit. Existing
reference glyph x-height/cap metric remained 0.76 (reference 0.78), and
existing keypad, geometry, independent windows, patch, DMX view and hit tests
passed. Console layout suite also passed on the first implementation before
the final cap-height tuning (no geometry was subsequently changed).

The reference captures and evidence here do not establish the fidelity of all
windows or the integrated application's behavior on the user's actual VM.
Setup/Backup routing is separate from this change.
