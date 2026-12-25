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
System), and up to 20 tiles in a 5-column grid. The independently drawn buttons use the
observed amber-on-black borders, a red outlined two-line Clear Screen, large
cross, and separate upper-left numerals on typed preset tiles. Native supported entries
open actual windows with mouse clicks. Unimplemented menu entries are
grey and explicitly reported as unavailable. Exact placement of every
tile beyond the directly observed Sheets/Presets reference is not claimed.

## Acceptance matrix

The [chapter observation log](official-guide-observations.md) separates the
complete written guide from its 27 original illustrations. A row is evidence for
a specific workflow, **not** a declaration that the entire chapter is implemented.
GUI means an actual X11 window; model means state, frame or serialization tests.

| Chapter | Verified native behavior and evidence | Still not established |
|---|---|---|
| 01 New Show | GUI: Backup → Internal/New Show, name, Check All, Please creates an independent file. Save/Load roundtrip; own-file collision requires separate approval before replacement. [Workflow](backup-workflow.md). | The five global, local, time and network groups not stored by the native desk are explicitly n/a. No original-format new show. |
| 02 Patch dimmers | GUI: Schedule wizard creates forty named dimmers with Fixture ID 0, Channel ID 1 and contiguous addresses; a colliding batch changes nothing. ID 700 at 2.023 is not raw channel 23. [Wizard](fixture-batch-patch.md), [logical IDs](logical-channel-ids.md). | All original Edit Setup and closure/save gestures and post-authoring renumbering not established. |
| 03 Screens and windows | GUI: ordinary no-argument start, uncovered area → Other → Stage without commands; independent Screen 2/3 and command screen, Store V1/V2, sampled thumbnail, double Assign name, scoped clear and persistent 3D/Plan recall. System → Command Line Feedback is live. [Views](view-snapshot-model.md), [archive test](../tests/live_release_view_acceptance.py). | No full simultaneous multi-monitor desktop or complete per-window options. Local snapshots now serialize supported camera state; independent native per-window camera overrides remain unverified. Unsupported menu tiles are disabled. |
| 04 Control channels | Model/GUI: default Channel, logical alias/patch, ordered selection, At At and active zero, real physical At At/dot-dot, three Clear stages plus held Clear, minus/exclusion and Off in a forty-dimmer tour; relative levels can start from running playback before grand-master scaling. [Dimmer control](quick-start-ch04.md), [playback](quick-start-cue-only-update.md). | Old files retain legacy raw namespaces. All wheel/physical gestures not A/B matched. |
| 05 Groups | GUI: real numbered empty slots, Store + tile stores ordered selection, Clear/recall, double Assign + same tile renames. Model: old raw groups and authored identities survive own-file roundtrip. [Group data](channel-groups.md), [grid](../tests/live_pool_color_acceptance.py). | Native sparse Group Pool slots and validated ordered selection links are now read; unrepresentable membership is refused. Not all twelve groups/programmed layouts or immediate last-touched typing demonstrated. |
| 06 First cue | GUI: physical Select targets genuinely empty Executor 202 and Store Please creates its first sequence/cue; linked sheet shows the selected sequence, not a row from another sequence. [Cue workflow](quick-start-ch06-08.md). | All original column resizing/auto-scroll gestures and subsequent view appearance not established. |
| 07 More cues | GUI: four physical Time fields with independent zero values, repeated Store, two Go actions with distinct simulated output and saved cue values. Model also covers directional timing and IfOutput. [Physical chapters 4–7](../tests/live_quickstart_04_07_acceptance.py). [Workflow](quick-start-ch06-08.md). | Not a timed A/B of the entire guide show, all lamps and cue transitions. |
| 08 Edit sequence | GUI: real Update key, Cue Only, choose the exact targeted cue; successor picture shielded. Linked sheet row filtering also determines hit targets. Goto temporary override leaves authored times unchanged. [Update](quick-start-cue-only-update.md). | Some absent/default successor cases refuse. Not all running-fade updates, Update defaults or original popup optics. |
| 09 Moving lights | GUI/model: catalog reads supplied XML, actual Wizard creates nine synthetic 31-slot movers on U2 at 2.001 through 2.249 with grouped dual IDs 111–113, 121–123, 131–133. Collision, Save and reopen preserve all forty original dimmers plus nine movers. [Opt-in preprogramming path](fixture-wizard-quickstart-09.md). [Library](fixture-library-import.md), [IDs](logical-channel-ids.md). | No stock MA fixture assets included. Editing IDs on an already programmed fixture not established. |
| 10 Fixture Sheet | GUI: five guide Display settings exercised; Save as Default, delete, reopen sheet and compare pixels. Real simulated dimmer/RGB output shown; zero dimmer does not disappear. [Acceptance](fixture-sheet-quickstart-10.md). | Supported horizontal primary-color display is approximate, not calibrated gobo/wheel optics. Not every concurrent worksheet option is independent. |
| 11 Control fixtures | GUI: encoder opens declared imported ChannelSet, selecting real named range; Special Dialog primary color picker and Fader RGB, CMY, HSB drive supported profiles; actual drag and decoded saved cue values checked. Normal/Fine/Ultra give distinct 5/1/0.1 percentage steps. [Fader detail](color-picker-faders.md). [Calculator](../tests/live_fixture_catalog_acceptance.py), [color GUI](../tests/live_pool_color_acceptance.py). | Unavailable wheel/Gobo names are not invented. Complete swatch catalogs, all feature swipes, full Raw Faders and calibrated optics not proven. |
| 12 Preset pools | GUI: numbered typed and Dynamic pools, frame colors, actual Store/recall; Dynamic follows selected category. First tap with no selection chooses eligible fixtures, next applies supported linked preset. [Live pools](../tests/live_pool_color_acceptance.py). | No universal coverage for imported types or persistent per-window display choices. |
| 13 Make presets | GUI/model: held Store opens scoped Store; explicit Selective or one-source same-profile Global, type-filtered parameters, S/G marker, exact links in cues and own-format Save/Load. Editing source preset updates linked playback. [Scope](scoped-presets.md). | Universal, all source/embedding modes, permanent Store defaults and unrestricted native-file writing not implemented. |
| 14 Second sequence | GUI/model: linked presets, multiple selected executors, directional timing, plus exact internal cue CMD `Goto Cue n Executor m` with save/reopen, stable target resolution, validation and cycle refusal. Real Assign offers explicit LTP/High for intensity/attributes; High release restores underlying LTP output. [Priority](quick-start-executor-priority.md). [Trigger details](quick-start-cue-commands.md). | Not a general command interpreter; no CMD Delay. Two-wide executor strip, Rate/Rate1, other priority modes and the entire cumulative sequence not certified. Historical slots default to the legacy maximum mixer unless changed to LTP/High. |

The [original-runtime A/B notes](../evidence/ab-function-test.md) and [UI
comparison](../evidence/ui-diff-report.md) are historical evidence on their own
revisions, not a fresh 3.9.63.11 A/B comparison for this release. These public
repository links remain available; raw historical evidence is omitted from
source release exports. Runtime regression evidence uses independent test
fixtures and simulated frames only, never venue data.

The [v1.38.0 build verification](quickstart-v1.38-verification.md) lists the exact archive and binary hashes, native Arch GUI evidence and unsupported conditions.

The subsequent [native User Profile import](native-view-import.md) restores supported windows and View assignments from the selected original-format profile, while reporting unsupported types/grid sizes. Its evidence is separate from the v1.38.0 archive test.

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

See the [v1.40.0 native layout and real-control verification](native-ui-v1.40-verification.md) for updated screen geometry, pools, View previews, Stage camera and supported sequence-button assignments.
