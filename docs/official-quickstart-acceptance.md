# grandMA2 3.9 official quick-start acceptance map

This is the product acceptance specification, not an assertion that all
chapters have passed. Each row describes the documented user path, actual
result required, and current native implementation/gap. Use synthetic profiles
and shows for reproducible tests; actual MA-provided fixture profiles are not
bundled. Inspect the official screenshots via the links, not copied vendor
images. Real hardware output remains outside these tests.

## Primary references

- [Official 3.9 manual and six-category window catalogue](https://help2.malighting.com/grandMA2/en/help/key_windows.html)
- [Complete Quick Start Guide index](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/index.html)
- [Create and manage windows](https://help2.malighting.com/grandMA2/en/help/key_windows_create_manage.html), [Clear/Delete](https://help2.malighting.com/grandMA2/en/help/key_windows_clear_delete.html), [Screen layout](https://help2.malighting.com/grandMA2/en/help/key_ws_screen_layout.html), [Working with views](https://help2.malighting.com/grandMA2/en/help/key_ws_work_with_views.html)
- [Official Sheets popup image](https://help2.malighting.com/grandMA2/img/popup_createbasicwindow_3_2.png), [Presets popup image](https://help2.malighting.com/grandMA2/img/window_basic-window_presets_v3-3.png), [Stage View](https://help2.malighting.com/grandMA2/en/help/key_patch_stage.html), [Stage under Other](https://help2.malighting.com/grandMA2/en/help/key_xyz_use_stage_markers.html)

The observed popup is 600×325 with a blue title bar, a red Clear Screen
button and X, six equal tabs (Sheets, Pools, Presets, Playbacks, Other,
System), and up to 20 tiles in a 5-column grid. Native supported entries
open actual windows with mouse clicks. Unimplemented menu entries are
grey and explicitly reported as unavailable. Exact placement of every
tile beyond the directly observed Sheets/Presets reference is not claimed.

## Acceptance matrix

| Guide chapter (3.9) | Required operator workflow and observable result | Native evidence and outstanding acceptance gaps |
|---|---|---|
| 01 Create new show | Backup → Internal → New Show → name, Check All, Please; confirm name collision then close | Independent Backup/New/Save/Load passed; exact checkbox/settings and dialog parity outstanding. |
| 02 Patch dimmers | Setup → Patch & Fixture Schedule → add layer Dimmers → Fixture Wizard; Dimmer, Dim 1, Qty 40, Fixture ID 0, Channel ID 1, U1.001, Apply and close/save | Single-fixture native patch + catalogue passed; batch wizard, independent logical Channel IDs including ID 0 and patch collision transaction not verified. |
| 03 Screens and windows | Screen 2 empty → System → Command Line Feedback; resize; Sheets → Channel; Store → V1 → screen/label → recall; window layout state | **Mouse Create Basic Window, Other → Stage, numbered screen switching, Clear Screen and 3D tested**; feedback history, view assignment, exact screen-specific chrome/persistence pending. |
| 04 Control dimmers/channels | Default keyword Channel, numeric selection, At At and dot-dot, Clear selection then active then output, hold Clear, individual Off, Level wheel, +/−/Thru/exclusion | Explicit command/backend covered; short hands, logical Channel-ID namespace, relative and Clear lifecycle require additional acceptance. |
| 05 Groups | Pools → Groups next to Channel sheet; Store+empty slot; Assign×2 labels; ordered selection recall | Group backend and pool reachable; logical Channel ID and original mouse Store/label gestures and screen layout acceptance pending. |
| 06 First cue | Sheets → Sequence Executor, select empty Exec1, Channel 20 At40, Store Please auto-creates sequence/cue; label, resize columns, store view | Native cue/sequence model, selected executor sheet; auto creation into selected empty executor, original gestures and view recall pending. |
| 07 More cues | Repeated Store auto-numbering, fade/outfade/delay/outdelay, IfOutput, relative subtract, blackout | Cue playback/basic fade and delay supported; four timing fields, auto numbering, IfOutput acceptance pending. |
| 08 Edit sequence | Trig right-click Go/Time/Follow choices, Goto3 Time0 without changing authored timing, Group2 At+5 Update Cue Only, editable timing cells | Go/Time/Follow and update partial; temporary timing override, cue-only shielding, right-click original widgets and fast save pending. |
| 09 Moving lights | Save As, new layer, From Library extended mode, nine fixtures dual IDs111, U2.001; adjust IDs; apply/save | XML profile catalog + native patch tested; batch dual-ID editing and exact dialog parity pending. Use an authorized Mac700 profile or clearly labeled synthetic equivalent. |
| 10 Fixture Sheet | Yellow ball Options (five tabs); Symbol Output Auto, Symbol Feature On, Feature Sort On, Hide Empty On, Merge Same Off; Save Default/reopen | Prior measured Fixture Sheet options and UI A/B report; exact symbol output and saved defaults on repeat creation require acceptance. |
| 11 Control fixtures | Select fixture; preset availability/active markers; encoder Normal/Fine/Ultra; press opens dynamic Gobo calculator, choose named ChannelSet; swipe features; RGB/CMY Special Dialog Color Picker modes | Physical 8/16/24-bit and ChannelSet metadata supported; context-aware controls, actual named ChannelSet/feature calculation and color modes pending. Never invent device-set names. |
| 12 Preset pools | All/Position/Gobo/Color + Dynamic; frame color options; no selection click selects eligible, second click applies linked preset | Typed presets and pool implemented; Dynamic and per-pool display, eligibility, live references rather than copied values pending. |
| 13 Make presets | Long Store Options/types/default; 3 selective Positions and global Colors/Gobos; All preset with activated defaults; labels and S/G markers | Typed stored values/recall; selective/global/universal, attribute masks, linked playback persistence and exact Store Options pending. |
| 14 Second sequence | Linked presets → Exec3 / Merge/new cue, zero timing; Assign width2 Rate/Rate1 and step keys; cue CMD cross-executor; Add New Content Update; priority High vs LTP; save/reopen | Executors and sequence playback partial; live link, cue CMD safety/recursion guard, rate/master behavior and priority arbitration acceptance pending. |

## Regression gates

1. Reproduce each operator sequence using visible native controls (not just
   commands); check screen/panel hit targets and before/after pixels.
2. Assert patch, programmer, sequence and in-memory DMX state. Verify
   save/reopen in a fresh process. Never send real lighting outputs.
3. Preserve named limitations. A grey menu entry is not counted as
   implemented, and a typed fallback does not qualify as GUI parity.
4. Commit increments with test results, then continue sequentially from the
   first blocked step; screenshots of synthetic tests are allowed for private
   inspection but do not copy original MA screenshots into releases.
