# Native user-profile Views: format evidence and limits

This note separates measured serialized structure, original public UI reference,
class/property metadata and semantic inferences. No proprietary executable was
run to obtain the observations below. The private test show was read only; none
of its names, images, contents, raw payloads or fixture assets belong in the
repository. Available historical demo files have root-index receipts but not
independent serialized View payloads in this checkout. Consequently the modern
binary sample plus synthetic fixtures do not establish full cross-show parity.

## Independent workspace geometry and button numbering

The official grandMA2 3.9 [Screen Layout reference](https://help2.malighting.com/grandMA2/en/help/key_ws_screen_layout.html)
describes each screen's working area separately from the other UI elements.
Counting the pool cells in the original published illustrations gives:

| Physical screen | Original source image | Grid measured from image |
|---|---|---|
| 1 (Command screen) | [Screen 1](https://help2.malighting.com/grandMA2/img/img_screen1_surface_3_2.png) | **10 columns × 4 rows**. Pool title plus slots 1–9 in top row; 10–19, 20–29 and 30–39 in the next three. Command line and X-Keys are outside this grid. |
| 2 | [Screen 2](https://help2.malighting.com/grandMA2/img/img_screen2_surface_3_2.png) | **16 × 8**. One pool title plus 15 slots; its working-area frame covers eight times the roughly square tile pitch. |
| 3 and 4 | [Screen 3/4](https://help2.malighting.com/grandMA2/img/img_screen3_surface_3_2.png) | **16 × 8**, entirely tiled above the Mini Executor Bar. |
| 5 and 6 (external) | [Screen 5/6 example](https://help2.malighting.com/grandMA2/img/img_screen3_surface_5_2.png) | Example has a different grid; do not assume an invariant internal/external size. |

The [empty user-defined area](https://help2.malighting.com/grandMA2/img/img_user_defined_area_3_2.png)
independently shows nine interior column boundaries and three row boundaries,
consistent with screen 1. The serialized sample has zero-based display numbers
0–5, and maximum observed exclusive rect extents on display 0 of 10×4 and 16×8
on 1–3, matching these public measurements. External display sample extents are
only lower bounds, not definitions of the original grids. In particular, do
not infer the dimensions of Screen 5 or 6 from the largest widget currently
present on that screen. The association of numbered serialized display slots
with Screen 1–6 follows their ordered slots, one-bit display masks and this
geometric corroboration; it is not an independent full external-monitor A/B.
Unassigned display `0xffff` has no verified destination.

The official [View Buttons reference](https://help2.malighting.com/grandMA2/en/help/key_widget_view_buttons.html)
explicitly numbers each normal page as follows:

| Screen | One-based page positions | Zero-based serialized positional slots |
|---|---|---|
| 2 | 1–10 | 0–9 |
| 3 | 11–20 | 10–19 |
| 4 | 21–30 | 20–29 |
| 5 | 31–40 | 30–39 |
| 6 | 41–50 | 40–49 |

Screen 1's X-key view buttons are a separate case: page 11 positions 1–20
and 21–40 for User1 and User2 respectively. They are not another ten ordinary
V-key positions. Page selection and non-View button references require their
own semantics. The [Quick Start chapter 3](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_03_use_screens_and_windows.html)
provides a concrete operator workflow for creating and storing a named view.

## Serialized classes and type words

The existing [class registry](../evidence/show-registry.tsv) and
[property schema](../evidence/property-schema.tsv) establish named classes:
116/117 user-profile collection/profile; 126/127 view collection/view; 128
view widget; 135/136/137 view-button page collection/page/button. Class 128
properties include `type`, `display_nr`, focus, x/y, rows and columns. Reflective
property offsets are native runtime metadata and **not** serialized offsets.
Modern observed records corroborate the classes and exact child endpoints.
The generic tree's longest-child heuristic sometimes collapses collection
boundaries, so class-specific positional framing must preserve null slots
and parent endpoints. See the production decoder and its tests for exact
field validation and supported version gate.

An independently inspected modern sample carries the type as a numeric
32-bit LE word at widget body +28. The recognizable identifiers below are
shown as the conventional FourCC integer hex, not the serialized byte order:
for `CHAN` (0x4348414e) bytes are `4e 41 48 43`.

| Word (hex) | Observed correspondence / caveat |
|---|---|
| `STGE` 0x53544745 | Stage; class 243 `DB_STAGE_VIEW_SETTINGS` under matching widgets independently corroborates the designation. |
| `LAYO` 0x4c41594f | Layout; class 237 `DB_LAYOUT_VIEW_SETTINGS` corroborates. This is the scene layout window, not the screen arrangement itself. |
| `UHR ` 0x55485220 | Clock; class 298 `DB_CLOCK_VIEW_SETTINGS` corroborates. |
| `CHAN` 0x4348414e | Channel; class 120 `DB_SHEET_SETTINGS` consistently present, corroborating sheet category. Exact options not decoded by this fact. |
| `DMX ` 0x444d5820 | DMX; space is part of word, class 120 sheet settings corroborate category. |
| `OUTP` 0x4f555450 | Output-related sheet (class 120). A controlled XML or labeled sample is needed before claiming this uniquely means Fixture Sheet. |
| `EXEC` 0x45584543 | Executor-related sheet (class 120); exact subtype needs corroboration. |
| `TRAC` 0x54524143 | Tracking-related sheet (class 120); do not silently substitute another sheet. |
| `FCON` 0x46434f4e | Sheet settings class 120; abbreviation alone is insufficient for exact semantic identity. |
| `GROU` 0x47524f55 | Group word matches the separately named class 73–75 Group pool/objects. Widget has generic metadata, not a Group-specific child; exact presentation/options remain inferred. |
| `MACR` 0x4d414352 | Macro word matches classes 87–90 Macro pool/objects; generic widget children do not prove all macro functionality. |
| `SEQU` 0x53455155 | Sequence word matches classes 91–93 Sequence pool/objects; generic widget children do not establish all settings. |
| `VIEW` 0x56494557 | View word matches classes 126–127. Pool presentation is not independently A/B verified. |
| `PRE` + byte `n` = 0x50524500 + n | Variants n=0..8 present; the show itself defines preset type vocabulary through classes 30–31. Raw suffix is not automatically a tested typed-pool identity; confirm index mapping via controlled export. |

This table is evidence about discriminators, not an assertion that all these
window types or their options are implemented by the port. An unrecognized
or unsupported type must remain explicit rather than become a visually
plausible but incorrect window. Preserve sparse positions and reject or
clearly report non-View object references; importing a View should not execute
a macro or other command. Never normalize a rectangle using guessed external
screen dimensions or silently place a widget on a different screen.

## Independent controlled fixtures still valuable

In the original offline application, preferably in an empty disposable show
and separate synthetic User Profile, place Stage plus a sheet on Screen 2 with
asymmetric grid sizes; store a numbered View to V1. Make a different sheet
arrangement on Screen 3 and store to V2. Save an original-format copy plus
an exported XML profile. Move one rectangle by one grid step, change one
button assignment, clear one working display, and save/export a second copy.
The original [User & Profiles Setup](https://help2.malighting.com/grandMA2/en/help/key_single_multi_systems_create.html)
and [Export by GUI](https://help2.malighting.com/grandMA2/en/help/key_ei_export_gui.html)
support obtaining a profile XML without publishing the real show. Label which
profile is selected; provide a GUI frame showing placement and button numbers.
Those paired controls allow independently distinguishing row/column and
profile/page semantics and validating exact widget/type and reference mapping.
Synthetic byte fixtures test the parser's grammar and behavior on known inputs,
but cannot replace this independent original-runtime correspondence test.
