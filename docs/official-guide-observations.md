# Original grandMA2 onPC 3.9 quick-start: observed operator contract

Reference review, 2026-12-25. Read the [official guide](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/index.html) from its [Welcome](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_qsg_welcome.html) through chapter 14 and opened each of the 27 linked figures in chapters 1–14. The figures illustrate the original program, not this reconstruction; several filenames identify images made with earlier 3.x releases. They cannot establish pixel-perfect 3.9.63.11 identity, timing of interaction or correct implementation by themselves. No vendor images are copied into this repository.

This review supplements the [acceptance matrix](official-quickstart-acceptance.md). The guide describes a cumulative exercise, not the entire manual and not a comprehensive specification of grandMA2. Commands alone cannot substitute for the prescribed GUI steps. Conversely, where the original guide explicitly prescribes typed commands, using those controls is correct. All suggested acceptance tests can use synthetic fixture types and in-memory output; never enable physical output.

## Chapter observations

### [01 — New show](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_01_create_new_show.html)

- **Text:** Open Backup on screen 1, use Internal, create a named empty show, select every reset checkbox, then confirm. A duplicate filename must require an explicit choice. Close the menu with its X.
- **Figure:** Dark popup, blue title strip, yellow outline, green editable name field, two columns of checkbox rows (seven reset categories), and two buttons at the bottom. The categories independently cover show, time, global/local settings, network protocols/config and user profiles.
- **Native evidence/gap:** Mouse Save/New/Load roundtrip exists. Exact checkbox semantics and original popup layout are not established. Test a new named show from an earlier non-empty one; verify reset state and duplicate cancel without overwriting data.

### [02 — Patch dimmers](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_02_patch_dimmers.html)

- **Text:** Setup opens the patch schedule, with an initially named layer. Fixture Wizard has contextual assistance to the right of the field selected on its left. Type selection automatically names the first fixture. Quantity 40, absence of Fixture ID, starting Channel ID 1, starting address U1.001. Apply, exit setup, save changes.
- **Figures:** Initial form has five rows, then Patch Break appears after a type is selected. Name, quantity, ID and address are green inputs, Cancel/Apply span the footer. The plot is a stage arrangement of forty conventional dimmers.
- **Native evidence/gap:** Existing real batch GUI acceptance adds forty dimmers and refuses a colliding batch without partial additions (`tests/live_batch_wizard_acceptance.py`). Need compare the original context pane, close/save confirmation and independent IDs, not solely the numerical patch result.

### [03 — Screens/windows](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_03_use_screens_and_windows.html)

- **Text:** On Screen 2 create command feedback through System, shrink using dotted lower-right corner, drag by title bar to bottom, create Channel sheet above it. Store top view button, select screens and accept default name, then label the saved view by double Assign plus that same button. The feedback records the target screen and button.
- **Figures:** Channel cells arranged in twenty columns; two auto-created fixture-type entries below regular channels. Channel top bar has readout, active/programmer-only and sort controls; its lower bar has layer and value/timing controls. Feedback pane has timestamped colored command rows, its own vertical/horizontal scroll controls. A view button contains an actual scaled screenshot thumbnail, slot/page information and label.
- **Native evidence/gap:** `tests/live_basic_window_acceptance.py` exercises the additional Other→Stage route, separate screens, clear/recall, feedback and persistent profile. That is a strong additional regression, but not a proof of title-bar dragging, exact screen selection/naming sequence or thumbnail fidelity. Test these separately; the original quick-start does not itself teach Stage 3D.

### [04 — Dimmer/channel control](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_04_control_dimmers_or_channels.html)

- **Text only:** Default selector is Channel. The selected ID turns yellow; active values have red fill. After successive Clears, selection vanishes, then active fill, then held programmer output. Second stage has red value text without red background. Hold Clear for a full clear. Double At uses configured Normal level; double dot enters zero as active content. Individual Off removes only target. Level wheel changes selected intensity. Test selection of range 1–10 plus 20, exclusion of 5, and relative edits of 5 from 20→50→0.
- **Native evidence/gap:** `docs/quick-start-ch04.md` and command/programmer tests cover core semantics. Its historical warning about raw addressing remains an area to verify against current logical Channel-ID implementation. Must verify mouse/key actions and both active fill and output, particularly zero versus inactive content.

### [05 — Groups](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_05_groups.html)

- **Text:** Resize Channel sheet to make one empty row, create group pool there. Selection only (no levels), then Store plus slot; label last touched item directly or use double Assign plus slot. Selection remains until Clear. Twelve groups divide warm odd / cold even channels by lighting location (FOH, LX1, LX2, LX4, Box) plus all warm/all cold. Test order as well as membership: group 1 has 5,7,9,11; group 2 has 17,19,21,23.
- **Figure:** Thin single-row group pool, compact blue title tile with yellow options indicator, fourteen visible numbered slots, populated slots with names in lower gray areas.
- **Native evidence/gap:** Existing group model and pool support subsets of this. Check storing and labeling with no keyboard command workaround, then recalling selection after Clear and after show reload; ensure data does not become raw levels.

### [06 — First cue](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_06_store_the_first_cue.html)

- **Text:** Create Sequence Executor through Sheets on an empty screen and store the view. Select unassigned executor 1; input channel 20 at 40, bare Store. This creates cue 1 and attaches its sequence. Label cue either double Assign→Cue or right click its name; label sequence separately. Drag boundary between Name and Trig to expand column and store view again.
- **Figure:** Yellow options indicator in title, executor/sequence identifiers at left, timing and five view-set controls, encoder/selection linking, auto-scroll at right. Row shows cue 1 Go and zero fade, unset outgoing fields blank. Header separators are visible; lower scrollbar has arrow ends.
- **Native evidence/gap:** `docs/quick-start-ch06-08.md` describes auto-create and timing. Test selected-empty target where no sequence already exists, labels, selected executor highlight, column width stored/restored in view and independent DMX output on Go.

### [07 — More cues](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_07_create_more_cues.html)

- **Text only:** Keep programmer through cue authoring. Cue 2 sets channels 20 and 28 to 80 with 15 s fade. Cue 3 combines groups 1+2 at 75, 3–5 at 60 and in/out fades 20/25. Cue 4 uses IfOutput and a relative reduction of 30 percentage points (clamped at zero). Cue 5 zeroes warm group 6, raises specified cold groups and includes incoming delay; cue 6 makes an active zero for everything lit. Verify feedback expansions of shorthand Group/Thru and skipped Time fields. Number subsequent cues automatically.
- **Native evidence/gap:** Directional fade and auto-numbering, IfOutput and zero handling have unit tests; documented boundary includes mixed namespace and relative edits from playback-only state. Exercise virtual desk button chains that include Store inline and alternate typed shorthand; a parser test for a single standalone verb does not establish those chains.

### [08 — Edit sequence](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_08_edit_a_sequence.html)

- **Text:** Right-click cue 3 trigger (or Edit key plus cell), choose Follow. Rename the six cues, then instant Goto 3 with temporary zero time should not edit its authored fade. Raise group 2 by 5 points, select Update Cue Only and update. Turn executor off. Right-click timing fields, use calculator. Test with main Go and save by double Backup.
- **Figure:** Six rows; cue 3 Follow and other triggers Go. Final timing matrix (incoming fade, outgoing fade, incoming delay, outgoing delay): (0, inherited, 0, inherited), (15, inherited, 3, inherited), (20,25,0,inherited), (10,inherited,0,inherited), (15,10,0,5), (0,inherited,0,inherited). Blank outgoing cells are distinct from explicit zero override.
- **Native evidence/gap:** Temporary zero Goto and directional levels are implemented/tested; exact six-choice trigger menu, Follow handling, cue-only shielding of later tracked cues, button-driven Update, editable timing cells and fast-save gesture need integrated acceptance.

### [09 — Moving lights](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_09_add_moving_lights.html)

- **Text:** Backup Save As preserving original, create moving-light layer, use contextual wizard library import, filter by manufacturer and fixture, select extended mode, import, add nine at universe 2 address 1 with both IDs 111. Edit IDs individually to match plot, save schedule.
- **Figures:** Final dual-ID sets are 111–113, 121–123, 131–133. For the illustrated actual 31-slot extended profile, patch addresses are 2.001, .032, .063, .094, .125, .156, .187, .218, .249. The schedule shows two independently selectable panes with layer list on left, fixture IDs/name/type/patch grid on right.
- **Native evidence/gap:** Existing library and batch GUI regressions prove import and footprint preservation. Use a lawful synthetic equivalent with declared 31-slot footprint for repeatable test. Do not copy vendor profile. Verify post-patch ID edits retain distinct addresses and correctly resolve selecting each ID.

### [10 — Fixture sheet](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_10_fixture_sheet.html)

- **Text:** Lower-right encoder settings small popup can clear active or all screens (onPC click, hardware hold). Create fixture sheet. Yellow options indicator opens tabs for tools, layer masking, display, title buttons and local mask. Set symbol output Auto, symbol feature On, feature sort On, hide empty On, merged same values Off, save defaults. A new sheet should inherit defaults.
- **Figures:** Output indicator square in names, grouped headings and individual attribute subcolumns. Tiny symbols for gobos and other features reflect values. Upper bar includes feature sort selection; bottom layer row, horizontal scrolling, vertical arrows, dotted resize handle. Small encoder popup lists four actions, including scoped and global clear.
- **Native evidence/gap:** Previous A/B reports and `sheet_options_tests.cpp` give specific native option checks. Require combined sheet workflow with synthetic mover, changes in symbol based on actual output, feature sort after changing selected type, and delete/recreate after setting defaults.

### [11 — Fixture control](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_11_control_fixtures.html)

- **Text:** Type bar only exposes available categories and reappears when fixture/channel sheet focused. Green frame marks selected fixture's compatible categories, red marker marks active/storable category. Move via encoder, hold turn speeds it, Normal/Fine/Ultra resolution. Gobo calculator opens by encoder press; choose named physical wheel set. Feature selection cycles on tap, swipe outside control opens choice menu. Color supports wheel and MixColor controls plus separate color picker modes: Fader (HSB/CMY/RGB), HSB area, swatch book, raw faders; default picker sets supported wheel to open/white and uses mixing.
- **Figures:** Seven adjacent numbered category buttons, small corner state markers, light frame around enabled type. Position encoder panels have a right-side vertical resolution selector. Gobo calculator has category tabs, numeric keypad on left, profile-specific set tiles with symbols on right, scroll arrows. Feature popup has vertical choices; swipe hint in bottom right corner of trigger button.
- **Native evidence/gap:** Named set calculator and imported attribute mapping exist; current GUI color picker work must be checked against declared profile encodings, selected-only edits and resulting Fixture Sheet/output. Do not invent missing gobo sets, white-wheel positions or gel manufacturer data. Explicitly refuse unsupported modes rather than treating an RGB hex control as full parity.

### [12 — Preset pools](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_12_preset_pool.html)

- **Text:** Create separately typed All, Position, Gobo and Color pools. Dynamic shows the currently selected type and inherits its frame color. Options permit distinct frame color changes. Recall with no selection first selects compatible fixtures without changing levels; another press applies parameter links; selection already present applies links immediately for eligible fixtures.
- **Figures:** Each pool title tile has number/name with yellow options indicator; dark independent numbered slots and colored borders; Dynamic title also displays source type. The colors in tutorial illustration are operator-configured, not authoritative default colors.
- **Native evidence/gap:** `docs/quick-start-ch12-14-preset-links.md` documents source references and own-format persistence but not scope selection/eligibility or dynamic presentation. Test independent pools coexisting in one view, dynamic switching, retained frame color and later changed preset affecting stored linked cue.

### [13 — Make presets](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_13_making_presets.html)

- **Text:** Hold Store ~1 second to open options, set and save default, Esc twice exits without storing. Create three selective positions; global color and gobo presets created from one fixture must be usable by same type. Universal scope may cross type for supported parameters. Three Please presses from input select/activate all attributes at defaults; then store All. Position and All labels via double Assign, color/gobo auto-label when supported. Sheet displays preset reference/name instead of plain value.
- **Figures:** Store options preset-area screenshot shows Preset Filter active, mode Preset Type Default, Allow Embedded and Keep Activation not active. Final slots show red S (selective) versus amber G (global), color/gobo visual sample, generated names ending #, and selective All with nine fixtures count. Dynamic mirrors current Gobo pool.
- **Native evidence/gap:** Existing reference preservation and selective source mapping are not equivalent to implemented scope arbitration, activation toggles, filtered Store Options and generated labels. Verify type-scoped eligibility, post-store link and active state, compatible versus incompatible fixture behavior (including newly added fixtures), and settings persistence.

### [14 — Second sequence](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_14_second_sequence.html)

- **Text:** Recall first position with two presses, create executor 3 sequence; merge first Gobo/Color into cue 1, create second cue by explicit choice, then bare Store creates next cue automatically. Last cue recalls All; all times zero. Main executor assignment width two and rate/step controls. Set cue commands in first sequence to Goto cues of second sequence; first sequence cues 1,3,4,6 trigger second cues 1,2,3,4 respectively. Update must target correct sequence and allow added content; when multiple targets include preset, do not update it unintentionally. Compare LTP result vs higher priority playback; double Backup then reload.
- **Figures:** Store-method modal includes six choices, distinguishing merge from second-cue creation. Executor assignment has side-by-side columns; top rows Off/Rate1 and backward/forward fast steps, faders Mstr/Rate, and bottom GoBack/Go. Command column has colored keywords and separate command delay column.
- **Native evidence/gap:** Several independent models already exist; reference persistence tests are useful but this integrated executor workflow remains demanding. Need guard against malformed/recursive cue commands, rate reset independent of authored timing, time-free steps without triggering Follow, selected explicit Update targets, priority conflict semantics and save/load replay. Do not mark complete based on building two independent playback objects.

## Highest-impact remaining acceptance order

1. Carry out chapters 1–5 end to end using the same show and native control surfaces. Match resize/drag, view thumbnail, screen-specific behavior, ordered groups and visible active/selected states. Stage is an additional separate regression. Record whether each result is exact, equivalent or explicitly unavailable.
2. Advance the same synthetic show through chapters 6–10 and compare six cue rows, actual timing, authoring gestures, save/reopen, then gapped IDs with reserved footprint. Cue-only and Update must not silently mutate later values or wrong object.
3. Complete chapters 11–14 with declared supported profile attributes. Keep GUI dialogs tied to actual domain state. Test scope, links, reference update, typed/dynamic presentation, executor storage choice, priority/rate/command behavior. Mark unsupported options, rather than approximating their effects invisibly.

For all stages, a passed isolated unit test proves its stated contract only. Prior original-program A/B evidence (`evidence/ui-diff-report.md`, `evidence/ab-function-test.md`) is historical and should not be relabeled as a current comparison. Current GUI checks should be run from ordinary packaged startup on Arch with synthetic data, no fixture assets copied from the original, no connected DMX output, and an isolated user profile.
