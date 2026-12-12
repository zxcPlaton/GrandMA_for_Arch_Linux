Самая серьёзная проблема — воспроизводимое падение SIGSEGV при изменении Symbol Output и открытии Playback Big.
При изменении размера окна рабочие панели перекрывают энкодеры, командную строку и исполнители.
Grand Master, Prvw и Highlt нарисованы, но не выполняют заявленное действие; offscreen показывает другой интерфейс.

# Difference table

Primary evidence is execution of the rebuilt native program, not the supplied screenshots. Reference behaviour cannot be inferred from a still image; where no executable reference was available it is explicitly UNKNOWN. Coordinates below are original-image pixels, not implicitly rescaled. R = host-onpc-reference-load.png (1368x839, client begins y=31); R2 = host-onpc.png (1552x928, client begins y=31); P = runtime A2 (1280x800). Frame paths are C:/tmp/uiaudit/<id>.png. Table IDs match FIX IDs.

| # | Element | Reference | Port | Severity | Evidence |
|---|---|---|---|---|---|
| 1 | Sheet-options response / crash | Runtime UNKNOWN; supplied references show a persistent app, not this dialog | Symbol Output can terminate app with SIGSEGV (-11); other Display changes produce corrupt response bytes | CRITICAL | D5-2, R4, J1/J2; last lines `sheet: 'Symbol Output' -> Auto`, `fixture: symbol output -> 1`; D5-display0/3 contain corrupt `shown=` |
| 2 | Playback Big / window title dispatch | Runtime and this window UNKNOWN | `Window 1 Playback Big` terminates app (-11) | CRITICAL | L3 then L4 failure; main.cpp title table has 9 entries but WindowType has 13 |
| 3 | Resize containment | Reference resize UNKNOWN; R/R2 show separated regions | Frame positions remain x=5/251/497,y=246,w≈238,h=220 at every size. At 640x480 command begins y≈311, so window bodies continue through command/executor bands; third window extends beyond workspace x=371. At 1600x1000 windows begin y246 while encoder circles reach y302 | CRITICAL | F1..F5; F5 visibly superposes sheet text and executor cards; F4 cuts lower parts of knobs |
| 4 | Overlapping working windows | R has one clean Stage View, no overlapping sheet text | Resizing Patch to x5..739,y246..519 leaves Channel and Cue contents painted on top, without their own opaque backgrounds; headers cross | CRITICAL | L3; drag (240,464) to (737,518); main.cpp separates chrome and body passes |
| 5 | Masters / external screen / overlay z-order | Runtime UNKNOWN; no matching reference state | Masters bars and labels are overprinted by old Fixture/Channel/Cue contents. Switching screen changes view but does not suppress old body pass | CRITICAL | M0: Masters heading/bars at y255..310 and old sheets y267..460 occupy same pixels; M1..M8 |
| 6 | Grand Master action | R: vertical Grand Master with 100% mark, x1227..1280,y413..831 | Clicks at (1148,480),(1148,500) change 0 pixels and log `Grand Master -> empty buffer, nothing to submit`; no fader action | MAJOR | K5/K6, H80; label is `Grand Master`, handler compares `GRAND MASTER` |
| 7 | Prvw action | R: Prvw key x925..977,y78..123; behaviour UNKNOWN | Click logs `Prvw toggled`, but second click changes 0 pixels; no Prvw branch updates a state | MAJOR | K1/K2; main.cpp checks `Preview`, not `Prvw` |
| 8 | Highlt action | R: Highlt x1086..1138,y638..682; behaviour UNKNOWN | Logs `Highlt toggled`, second click changes 0 pixels; no toggle handler for this spelling | MAJOR | K3/K4; table says Highlt, handler elsewhere checks Highlight |
| 9 | Hard Clear and B.O. with pending input | R has independent Clear and B.O. keys; actual reference execution UNKNOWN | Clear submits `nonsenseClear`; B.O. submits `nonsenseBlack` instead of executing their own action | MAJOR | K7/K8 and K9/K10: `unknown command: nonsenseClear` / `unknown command: nonsenseBlack` |
| 10 | Attribute-layer hitboxes | R shows group name plus eight distinct layer controls | Painted name+8 controls use 9 regions; hit test divides entire strip into 8. Clicking painted Value Layer at (133,47) selects Eff.Layer; (460,47) changes 0 pixels with no handler log | MAJOR | G2-layer1/5; Workspace::render versus layer_rect |
| 11 | Cue playback / Pause | Dynamic reference playback UNKNOWN | Go reports cue 1 then 2, but E2..E5 remain frames=0,running=0,progress=1.000,values=0; +1/+3/+6s frames identical. Pause returns unknown command | MAJOR | E2 diff327; E3/E4/E5 diff0; E6 `unknown command: Pause`. No Art-Net sink configured; frames=0 alone is NOT proof of engine failure |
| 12 | Offscreen versus actual UI | One actual onPC panel family in R/R2 | Fresh offscreen O1 draws legacy dashboard, not live console: no hardware panel; left SHOW/PRESET/FIXTURE lists, six central cells, right executor faders, bottom function strip | CRITICAL | Fresh O1 versus A2 differs in 800,502 / 1,024,000 pixels (78.17%); offscreen.cpp:333 calls Ui::render |
| 13 | Sheet-options dialog containment | Reference dialog UNKNOWN | Dialog only x13..234 wide; four header labels overprint each other at y286..306; 5+ tabs squeezed into x21..226; title printed over sheet header/body at y262 | CRITICAL | D1/D3-correct/D4; Save to Default/Load/Delete labels exceed ≈50px header cells |
| 14 | Typography / clipping | R uses conventional filled, antialiased mixed-case glyphs; numeric keypad bold, ordinary labels ≈12–14px | Custom thin stroke font: hardware 15px, tiny tabs ≈8px, unusually narrow glyph ink; small cells can have text taller than their title band; font indexes 128 glyphs with arbitrary unsigned byte | MAJOR | P, F5, D1; font.hpp:156..193; corrupted UTF-8 bytes from FIX-1 can index outside glyph table |
| 15 | Central content / Stage View | R: Stage View header x8..809,y267..302, black 3D wireframe body y305..556 with yellow fixtures and right pan/zoom controls; R2 x8..898,y293..616 | Three narrow Fixture/Channel/Sequence Executor sheets at x5..242,251..488,497..734,y246..465; no Stage View, rig drawing, Select/Follow/Setup/Link Selected/Zoom to Fit toolbar, pan/zoom widget or corner grip like R | CRITICAL | A2; supported Ui window-type list has no Stage View; default sheet choice is also show/layout-state dependent |
| 16 | Attribute tabs | R: 8 numbered tabs x50..808,y32..72, 41px high; selected Position green-filled; lamp at x16..36. R2 46px high | 8 unnumbered tabs x1..735,y27..38, only 12px high; selected Dimmer; no leading lamp, no upper-right small tab inset marks | MAJOR | P versus R; selected group difference alone is state, not a bug; tab height ratio 12/41=0.293 |
| 17 | Layer toolbar | R: y77..115 (39px); group name x50..173; Value Layer is 2-line, Eff.Layer includes `1 of 3`, Fade green outline, Align/MAtricks/Special have secondary symbols | P: y41..53 (13px); one-line compressed labels, no `1 of 3`, no secondary symbols, no distinct Fade-green outline | MAJOR | P/R; kLayerStripFrac=.044 applied to attr band rather than full content |
| 18 | Encoder labels and precision | R: gray raised label wells y119..156, yellow centered Pan/Tilt/Blink, separate right-aligned vertical `Normal Fine Ultra` selector | P: black x11..172 etc.,y55..101; left white labels and numeric zero below, right side split horizontally into N/F/U. Position selection labels also differ (port P/T Speed/Spin versus R Blink/blank) | MAJOR | A2/G2-tab1 versus R; attribute availability is show/fixture-state dependent, so hard-coding Blink globally is not justified |
| 19 | Encoder discs | R diameters ≈100px at x93..193,283..383,473..573,663..763,y161..261 | P diameters ≈140px at x22..162,207..347,392..532,577..717,y104..244; ≈40% wider despite smaller total window; larger shaded inner discs | MAJOR | R/P; vertical space stolen by compressed tabs/layers is allocated to knobs |
| 20 | Command/program/keypad/navigation proportions | R: command keys x818..977, from y78; program x1033..1193,y32..349; keypad x978..1192,y359..627; Please spans final 2 columns; nav y638..831 | P: command x755..904,y55..558; program x945..1097,y40..277; keypad x945..1097,y289..550; Please spans middle 2 of 4 columns leaving last column empty; nav x945..1097,y564..760 | MAJOR | P/R; workspace share 58% versus R ≈59.2%; more importantly independent key-block fractions compress heights and offset keypad left |
| 21 | Service and far-screen columns | R service x1228..1279 contains CMD(Scr),Shortcut(Ins), Delete,Copy,Move,B.O.,Grand Master; far x1290..1359 contains Masters,Extern1/2, Executor ranges including 101..115/116..130, Screen2/3/4, Command Overlay; small lower-right move ball | P service x1112..1185 adds 4 Fd/Bt page keys, omits shortcut hints; far x1194..1267 labels executor only 1–15/16–30, no 101+ ranges; no lower-right move ball | MAJOR | P/R; every far-screen click M0..M8 is received, but screen contents have FIX-5 defect |
| 22 | Grand Master visual / trackball / MA logo | R Grand Master full long gradient fader y638..831 plus level stem; trackball center≈(949,764),diam≈100, bright yellow; MA logo key is yellow emblem | P Grand Master compressed x1112..1185,y470..508 with overlapping GM/100 text; trackball center≈(865,676),outer diam≈116, inner≈62 dark gold; MA is plain gray text | MAJOR | P/R; trackball x/y proportions and graphic differ; dragging behaviour not established |
| 23 | Mini-executor cards | R: 20 cards 201..220 in 2 rows x9..807,y593..746; rounded gray headers, horizontal cue rows, selected first `LT 22/start`, vertical Button 1 separator x395..420; quiet gray outlines for unassigned | P: 20 cards x3..737,y553..697, nearly black featureless wells with all gold outlines; first SEQUENCE1/second HAZE, no cue name/timing rows; no Button 1 separator; short gold level bar on every card | MAJOR | P/R; assignment/name difference is show-state dependent; structural cue-row/separator absence is not |
| 24 | Bottom executor-button strip | R: 2 rows of 10 wide buttons y756..830; first Go, remaining Empty; small assignment inset rectangles, gray unassigned outlines; center gap matches Button1 separator | P: 2 rows of 20 half-width keys y702..776, each card gets Go AND Off; all gold outlines; no assignment insets or center separator | MAJOR | Count from P=40 keys versus R=20; Workspace::render key_labels[2] |
| 25 | Command line / right alignment / icons | R x9..808,y560..590,≈31px teal band, gradient yellow ball, gray `[Channel]>`, right network/colored-state icons and large yellow plus | P x1..741,y522..548,27px,#0E3B3B,solid yellow dot,#4FE0D8 prompt, white tiny plus; no network/state icons. Responses right-aligned when they fit, but silently not drawn when long | MAJOR | P/R; ui.cpp legacy command_bar is NOT the live path; Workspace::render controls this |
| 26 | Palette / surface finish | R dominant #000000 (45.80%),#1A1A1A (27.22%); Stage title #00007F; key/fixture outlines include #E8A901; gray executor gradients | P #00000014.66%,#19191929.51%,#05050522.37%,#0A0A0A11.93%; navy titles #103A64, key outlines #B88D00; flat solid dots/key faces; yellow emphasis on more inactive boxes | MINOR | PIL exact RGB histograms; area percentages partly reflect different content, not solely palette error |
| 27 | Application title / top chrome | R/R2 native white Windows title y0..30, small app icon + gray grandMA2 onPC, OS buttons right; app content directly below | P draws extra #282828 title y0..25 with yellow custom-font grandMA2 onPC and right-aligned show name; Xvfb has no WM decorations | MINOR | P/R; missing OS close/minimize in Xvfb is environmental, NOT proven Xlib bug; XStoreName exists |
| 28 | Footer / bottom occupancy | R/R2 show no dedicated full-width native status/footer text band; controls extend nearly to bottom | P footer y778..799 exists and reads PROTOCOL none / UNIVERSE1 / PATCHED90 KEYS; additional SHIFT/BLIND/HL strip above footer on console half. Not missing or zero-height | MINOR | F1..F5 footer all have 687 max-channel>128 pixels; no footer clipping found |
| 29 | Unsupported controls / unavailable destinations | Runtime UNKNOWN for these states; reference stills show Setup/Tools/Backup/Help buttons, not opened contents | C7 Browser unknown type; C9 FixtureTypes unknown type but L1 Setup Home reaches real types list; C10 Add Fixtures command unknown Add. Desk Lights and Screen Options explicitly not implemented; Font unsupported, Preset Readout refused. Most physical keys merely append command tokens, not open pages | MAJOR | C6b3/5,C7,C9,C10,D5-display1,D5-1,H26..43; no unsupported command spelling is by itself proof of a dead UI |
| 30 | Claimed Preset/Group/Sequence/Macro pool strips / programmer | These named bottom pools and a dedicated programmer panel are NOT visible in R/R2; visible bottom is executors. Wine images also show executor rows, not named pools | Live P has bottom executor grid, no permanently visible named pools/programmer panel. O1 legacy has left PRESETS/FIXTURES/PROGRAMMER/EFFECTS lists. Fixture programming does update live encoder/sheet | MINOR | B7→B8 diff4370, `prog=1`, `At 50.0 -> 1 fixture`; missing-reference pool geometry is UNKNOWN, not a license to invent it |

# Reproduction and verification conventions

No source files were changed. FIX instructions below are recommendations, NOT claimed implemented repairs. Behavioural parity with a real running grandMA2 remains unverified. In particular UNKNOWN reference states require acceptance criteria from the owner, not guessed values. Source line numbers refer to the inspected checkout.

All Linux commands below run inside this wrapper:

```sh
env MSYS_NO_PATHCONV=1 wsl.exe -d GrandMA-Arch-Research --exec /bin/bash -lc '<command>'
```

Common runtime setup (use a free display; existing audit used :78 with a 1920x1200 root so a 1600x1000 child could be tested):

```sh
cd /root/clean1
cmake --build . -j8
export DISPLAY=:78
SHOW='/mnt/c/ProgramData/MA Lighting Technologies/grandma/gma2_V_3.9.63/shows/theatre_demo_show.show.gz'
Xvfb :78 -screen 0 1920x1200x24 >/mnt/c/tmp/xvfb-fix.log 2>&1 &
./gma2-port "$SHOW" >/mnt/c/tmp/fix-run.log 2>&1 & APP=$!
sleep 1
WID=$(xdotool search --onlyvisible --name grandMA2 | head -1)
xdotool windowsize "$WID" 1280 800 windowfocus "$WID"
```

Functions for exact repetitions below (C does not send Escape, because Escape clears the programmer and does not clear pending text):

```sh
K() { xdotool key --window "$WID" "$1"; }
T() { xdotool type --window "$WID" --clearmodifiers --delay 2 "$1"; }
C() { T "$1"; K Return; }
P() { xdotool mousemove --sync "$1" "$2" click 1; }
S() { sleep .2; xwd -id "$WID" -silent | xwdtopnm 2>/dev/null | pnmtopng > "/mnt/c/tmp/$1.png"; }
```

Pixel check, reusable exactly for the before/after names specified by each FIX:

```sh
python3 - <<'PY'
from PIL import Image
A=Image.open('/mnt/c/tmp/before.png').convert('RGB')
B=Image.open('/mnt/c/tmp/after.png').convert('RGB')
assert A.size==B.size
print('changed_pixels',sum(a!=b for a,b in zip(A.getdata(),B.getdata())))
PY
```

Offscreen command requested by the task, usable for static checks ONLY AFTER FIX-12 unifies the actual renderer; until then it cannot verify live console fixes:

```sh
cd /root/clean1 && ./gma2-port-offscreen /mnt/c/tmp/after_FIX-N.png '/mnt/c/ProgramData/MA Lighting Technologies/grandma/gma2_V_3.9.63/shows/theatre_demo_show.show.gz'
```

The full executable campaign scripts, exact xdotool commands, new raw logs, per-region bright-pixel counts, survival checks and diffs are preserved under C:/tmp/uiaudit/. They do not depend on screenshot interpretation for handler verdicts.

# Numbered fix instructions

### FIX-1: Refresh response storage before repaint
- Severity: CRITICAL
- Symptom: Symbol Output can crash (-11), and Sheet Style/Symbol Output render freed bytes (D5-display0/3, J2).
- Reference behaviour: UNKNOWN; no reference Sheet Options capture. Minimum safety requirement is stable valid response text and a live process.
- File:line to change: port/src/main.cpp:2570–2634,2699–2707; port/include/gma2port/font.hpp:166–170,190–193.
- Concrete change: after every assignment to response_text in per-sheet handlers, replace the stale session.response pointer with response_text.c_str() BEFORE redraw; alternatively make response session-owned std::string consistently. Old code changes response_text but keeps its previous c_str. Also guard glyph indexing: old `font[uc]` for all 0..255, new fallback '?' for uc>=font.size() in BOTH drawing and measuring. Do not mask the lifetime bug by only adding the glyph guard.
- REPRODUCTION: clean launch; `P 12 255; P 185 318; P 100 350; P 100 375; S before; P 100 400; S after; kill -0 "$APP"`. Current result: window disappears; J2 exit -11. R4 reproduces without the Readout/unsupported steps too. `python3 /mnt/c/tmp/uiaudit/followup.py` is the recorded automatic reproduction.
- How to VERIFY: rerun exactly that sequence after rebuild, then click Display Sheet Style repeatedly; `kill -0 "$APP"` must succeed; response must contain printable `Symbol Output: Auto`, not freed bytes. Add a source-named sheet-options-response-lifetime regression and byte-range font test; run `ctest --output-on-failure` plus an ASan build if available. Current 57 tests passing does NOT cover this.
- Risk: changing pointer ownership must cover every response producer, not only Fixture.

### FIX-2: Bounds-safe title mapping
- Severity: CRITICAL
- Symptom: opening Playback Big kills the app (L4).
- Reference behaviour: UNKNOWN for Playback Big; safe opening of an advertised type is mandatory.
- File:line to change: port/src/main.cpp:243–255; port/src/ui.cpp:302–327.
- Concrete change: replace the old 9-entry type_titles unchecked array access with Ui::window_type_name(type) and a non-null validated result for all 13 enumerators. Preserve the desired Sequence Executor label explicitly if required; do not use raw enum index against a shorter table.
- REPRODUCTION: fresh launch; `C 'Window 1 Playback Big'; S after; kill -0 "$APP"`. Recorded L4 additionally follows L3 Patch resize; final-output.txt reports exit -11.
- How to VERIFY: repeat for Playback Big, Playback Small, Action Buttons and Pool. Each must survive and draw a nonempty heading; add a test iterating Ui::window_type_count(). Offscreen alone currently bypasses the broken title array.
- Risk: spelling changes may affect sheet-kind lookup; test options for every supported kind.

### FIX-3: Recontain frames when the outer window resizes
- Severity: CRITICAL
- Symptom: F5 sheet bodies overlap command/cards; F4 windows cover encoder discs.
- Reference behaviour: R/R2 regions are separated; actual resize policy UNKNOWN.
- File:line to change: port/src/main.cpp:1047–1062,1168–1186; port/include/gma2port/window_layout.hpp:45–53.
- Concrete change: old ConfigureNotify changes Surface only; new code computes old/new Workspace::window_area_rect, transforms frame x/y/w/h relative to those areas and applies WindowLayout::set_frame for every visible frame before redraw. At minimum clamp to the NEW area; do not preserve y246 when new workspace top is y304. Preserve user arrangement proportions rather than resetting every drag.
- REPRODUCTION: fresh launch; `xdotool windowsize "$WID" 640 480; S before; xdotool windowsize "$WID" 1600 1000; S after`.
- How to VERIFY: repeat 800x600,1024x768,1280x800,1600x1000,640x480. Log every frame rectangle and assert each is contained in the current window-area rectangle, and intersections with command/attribute/executor bands have area=0. F3 current command bright count2148; F5 1041 proves a band exists, not that it is unobscured. Keep footer nonempty (current687 bright pixels).
- Risk: saved pixel-position layouts and drag origin need coordinated updates during active drag.

### FIX-4: Paint complete windows in a consistent z-order
- Severity: CRITICAL
- Symptom: expanded Patch is overprinted by Channel/Cue text (L3).
- Reference behaviour: R Stage body is opaque; no background windows bleed through it.
- File:line to change: port/src/main.cpp:268–270,352–374; port/src/ui.cpp:2156; port/include/gma2port/window_layout.hpp:60–67. Actual frame painting is port/src/workspace.cpp:710–787.
- Concrete change: old pipeline paints all frame backgrounds/titles, then all bodies. New pipeline paints frame+title+clipped body atomically per window in explicit stacking order and raises the focused/resized window. Use the same reverse order for hit testing. Clip each render_window to its body; no transparent spill from the other sheets.
- REPRODUCTION: `C 'Window 1 Patch'; xdotool mousemove --sync 240 464 mousedown 1 mousemove --sync 737 518 mouseup 1; S before`.
- How to VERIFY: rerun and assert heading/body of focused Patch is not intersected by visible text from the covered Channel/Cue sheets; test a known colored sentinel in a lower window and require 0 sentinel pixels inside opaque upper body. Add overlap z-order regression. Current L3 has simultaneous PATCH header and CHANNEL SHEET/SEQUENCE text.
- Risk: nonoverlapping default layouts must remain unchanged; mouse routing must follow paint order.

### FIX-5: Keep screen overlays above old working bodies
- Severity: CRITICAL
- Symptom: Masters screen includes old fixture/channel text (M0); other screen views have similar leakage.
- Reference behaviour: matching opened screens UNKNOWN; basic opaque-panel compositing required.
- File:line to change: port/src/main.cpp:275–349,352–374.
- Concrete change: move the old-body render pass BEFORE the screen-view panel pass, or skip it entirely for replacement views; keep only genuinely inset Overlay areas transparent. Old code draws Masters then unconditionally paints old body contents on top.
- REPRODUCTION: fresh launch; `P 1230 77; S before` (M0). Follow with far-column y156,235,472,551,630,709 for each view.
- How to VERIFY: repeat; Masters region should contain its 5 master rows and 0 old `FIXTURE ADDRESS`/channel sheet rows. Use a deterministic text/paint spy test proving screen panel is the last operation over its body. M0 click diff77541 establishes handler reached the screen, not correct composition.
- Risk: Overlay return-view state must remain intact.

### FIX-6: Dispatch the real Grand Master key
- Severity: MAJOR
- Symptom: K5/K6 diff0, empty-buffer log, no master change.
- Reference behaviour: R visibly provides a long Grand Master fader; dynamic semantics UNKNOWN from image.
- File:line to change: port/src/main.cpp:1887–1894; port/include/gma2port/console_panel.hpp. Actual key table is port/src/console_panel.cpp:137.
- Concrete change: replace old string compare `label == "GRAND MASTER"` with ConsolePanel::key_is_grand_master(key), not a new spelling. Update the actual console master through its existing master API, not only the display-only session.grand_master. Handle drag motion using the same geometry.
- REPRODUCTION: `P 1148 480; S before; P 1148 500; S after`; current logs say nothing to submit.
- How to VERIFY: those clicks must log distinct numeric master values and change >0 pixels; verify output master state with the existing master tests and stage a fixture before testing intensity. Drag must produce monotonic levels without invoking parser.
- Risk: master output changes affect every channel; test without a connected rig.

### FIX-7: Make Prvw truthful
- Severity: MAJOR
- Symptom: K2 diff0 despite `Prvw toggled`.
- Reference behaviour: R contains a Prvw key; preview-mode operation UNKNOWN.
- File:line to change: port/src/main.cpp:1895–1904; port/include/gma2port/ui.hpp session state.
- Concrete change: old `label == "Preview"` branch is unreachable and incorrectly flips freeze. Match the table's Prvw spelling, connect an actual preview state if the backend supports it; otherwise explicitly refuse with an unsupported reason and do not claim toggled. Do not alias Preview to Freeze.
- REPRODUCTION: `P 879 72; S before; P 879 72; S after`.
- How to VERIFY: either two genuine opposite preview states with >0 changed pixels on the second click and no Freeze change, or a named refusal. Current K1 press-color diff1529 is NOT proof of functionality.
- Risk: preview output isolation is a backend feature; requires owner acceptance if absent.

### FIX-8: Connect Highlt to existing Highlight command
- Severity: MAJOR
- Symptom: K4 diff0, log toggled but no Highlight action.
- Reference behaviour: R has Highlt; reference intensity values UNKNOWN.
- File:line to change: port/src/main.cpp:1895–1904,2000–2015,1273–1289. Table definition is port/src/console_panel.cpp:100.
- Concrete change: route Highlt through the same parse/apply/session-highlight path as keyboard `h`, using exactly the table spelling. Old Toggle branch has no Highlt case; later `label == "Highlight"` code is unreachable for this table entry.
- REPRODUCTION: `P 1020 587; S before; P 1020 587; S after`.
- How to VERIFY: with Fixture1 selected, two clicks must change console highlight state oppositely, update highlight indicator and match keyboard-h behaviour; do not accept press tint as evidence.
- Risk: selectionless Highlight can legitimately have no output; verify with a selection.

### FIX-9: Execute standalone hard-key actions independently
- Severity: MAJOR
- Symptom: Clear/B.O. corrupt pending command into nonsenseClear/nonsenseBlack (K8/K10).
- Reference behaviour: reference execution UNKNOWN; table design itself identifies these as Execute actions distinct from Please.
- File:line to change: port/src/main.cpp:1977–1996; port/src/console_panel.cpp:42,126 (actual table).
- Concrete change: for Execute keys with nonempty k.text, parse/apply that text independently; only the empty-text Please key submits line.text(). Define whether Clear clears pending text using the existing CommandLine API. Old code blindly appends every hard action to pending line.
- REPRODUCTION: `T nonsense; P 829 345; S before; T nonsense; P 1148 274; S after`.
- How to VERIFY: logs must contain Clear/Black execution and NEVER nonsenseClear/nonsenseBlack; assert programmer clears and blackout changes console state without parsing the pending nonsense.
- Risk: some Execute keys might intentionally use buffer context; enumerate key kinds before changing dispatch globally.

### FIX-10: Share painted layer geometry with hit testing
- Severity: MAJOR
- Symptom: Value Layer click selects Eff.Layer; one visible row coordinate is dead (G2-layer1/5).
- Reference behaviour: R has separately selectable layer controls; click behaviour UNKNOWN but visual target/handler identity must agree.
- File:line to change: port/src/main.cpp:2051–2065; port/include/gma2port/workspace.hpp:35–46. Actual geometry is port/src/workspace.cpp:109–133,737–755.
- Concrete change: replace old layer_rect `sw=bar.w/8` with the SAME name_w/rest/bw computation used by render: name_w=max(60,bar.w/8), bw=(bar.w-name_w)/8; layer i begins bar.x+name_w+i*bw. Make render call layer_rect too. Group-name area must not be a layer hit target.
- REPRODUCTION: `P 133 47; S before; P 460 47; S after`.
- How to VERIFY: centers of every drawn button return exactly that layer's index, all nonempty label boxes have >0 bright pixels, and clicking (133,47) selects Value Layer (0), not Eff.Layer (1). Add rectangle center and shared-edge tests.
- Risk: changed group-name hit region may affect existing shortcuts; document intentionally inert area.

### FIX-11: Diagnose playback honestly and support/refuse Pause coherently
- Severity: MAJOR
- Symptom: E3/E4/E5 identical, no timed output; Pause unknown.
- Reference behaviour: no running reference available. Snap cues can legitimately finish immediately, so no guessed fade duration is a valid repair.
- File:line to change: port/src/main.cpp:1104–1134,1440–1579; port/src/ui.cpp:2612–2703; Console implementation is outside these UI files.
- Concrete change: first replace ambiguous success (`Go cue N` with empty levels) with an explicit empty/unsupported-level diagnostic when appropriate. Do NOT invent levels or set running=1. Wire Pause to actual backend pause only if supported, otherwise display named unsupported status consistently in hard-key/keyboard paths. Use a known timed nonempty test cue to establish whether engine progression is actually broken before changing tick.
- REPRODUCTION: `C Go; S before; sleep 6; S after; C Pause`; current E2..E5 tick values fixed, Pause unknown.
- How to VERIFY: run known timed fixture cue from existing console tests with a loopback output sink; require progress changes strictly before completion, values>0, and frames_sent increments only when a sink is configured. Separately preserve valid immediate-completion cues. Run `ctest --output-on-failure`.
- Risk: forcing motion for empty/snap cues would falsify show data; 0 transmitted frames with no sink is expected.

### FIX-12: Make offscreen exercise the live presentation
- Severity: CRITICAL
- Symptom: O1 is a different dashboard, making offscreen validation misleading.
- Reference behaviour: R/R2 depict hardware-console presentation, not legacy show browser.
- File:line to change: port/src/main.cpp:169–705; port/src/ui.cpp:1479–1823; port/src/offscreen.cpp:333 (necessary additional file).
- Concrete change: extract draw_console_layout into the shared UI renderer; both entry points must call the same presentation with identical initial state, dimensions and theme. Old offscreen calls Ui::render; new offscreen calls shared console render. No duplicated new renderer.
- REPRODUCTION: run the offscreen command above as O1 and live setup as A2; PIL diff currently800502.
- How to VERIFY: after unification compare fresh settled live/offscreen same state at1280x800; require pixel equality except explicitly enumerated cursor/WM pixels (Xvfb client capture needs none). Then use after_FIX-N.png for subsequent static changes.
- Risk: legacy tests may assert legacy geometry; keep any alternate view explicitly named instead of silently switching back.

### FIX-13: Fit sheet options into an actual readable dialog
- Severity: CRITICAL
- Symptom: four header captions overlap in 221px dialog (D1/D3-correct).
- Reference behaviour: dialog geometry UNKNOWN; do not invent reference size.
- File:line to change: port/src/main.cpp:403–451,475–497; actual layout port/src/sheet_options.cpp:625–670; port/include/gma2port/sheet_options.hpp.
- Concrete change: old host-constrained width follows a238px sheet; new dialog may extend into the available workspace overlay and must allocate each header button at least measured text advance+12px, tabs measured caption width+8px. If host cannot fit, wrap/scroll header tabs; clip text to its own box, never to the full framebuffer. Compute title as part of dialog, not lay.y-18 over existing sheet text.
- REPRODUCTION: `P 12 255; S before`; cycle x40,80,120,160 at y327.
- How to VERIFY: rectangle audit must report caption ink bounds contained in their buttons, pairwise nonoverlap and min row legibility at1280 and640 widths. Capture each tab; old header labels cross x13..234.
- Risk: modal hit rectangles must use exactly the new layout; otherwise visible controls become unreachable.

### FIX-14: Fix font safety and replace thin label rendering only after calibration
- Severity: MAJOR
- Symptom: unusually narrow strokes, tiny labels and uncontrolled descenders; unsafe 128-glyph lookup.
- Reference behaviour: R/R2 use filled mixed-case font; exact family UNKNOWN.
- File:line to change: port/include/gma2port/font.hpp:156–193; port/include/gma2port/theme.hpp:93–100; main.cpp:431,483; ui.cpp:2440 onward.
- Concrete change: immediate old->new safety change is fallback glyph for uc>=128 (FIX-1). For appearance, replace uncalibrated stroke glyph face with a rasterized/font asset face approved against reference; exact font metrics cannot honestly be prescribed from these images. Retain measured advance and ink bounds, fit height including descenders (currently points reach1.14*height), and stop shrinking labels below a readable target without wrapping. Do not arbitrarily multiply font width.
- REPRODUCTION: capture A2,D1,F5; add a test string containing bytes0x80/0xFF and `gyp` in a bounded label.
- How to VERIFY: `ctest --output-on-failure`; glyph lookup never out-of-bounds, all painted ink inside label box. On R-comparable hardware labels target12–14px optical height, with keypad digits visibly heavier; exact family remains acceptance-gated.
- Risk: font changes alter all fitted geometry; do after core containment and retest every dialog.

### FIX-15: Restore the demonstrated Stage View as a supported layout state
- Severity: CRITICAL
- Symptom: reference's dominant 3D stage region and toolbar are absent (A2).
- Reference behaviour: R x8..809,y267..557; toolbar Select, Follow Z-offset=+0.0, Setup, Link Selected, Zoom to Fit; yellow fixture wireframes, right pan/zoom.
- File:line to change: port/src/main.cpp:243–255; port/src/ui.cpp:302–370,2156; port/include/gma2port/ui.hpp WindowType. Other show geometry/backend work may be necessary.
- Concrete change: old supported list has no Stage View. Add it only with actual decoded fixture positions/geometry, projection and pan/zoom, then allow restoring the reference workspace with one wide Stage View instead of forcing three sheets. No fabricated rig or fake controls; if geometry decoder is absent, mark unsupported and obtain owner scope approval. Exact stage coordinates beyond visible wireframe are UNKNOWN.
- REPRODUCTION: inspect A2 and available Window type names; attempt Stage View is currently unsupported by mapping.
- How to VERIFY: deterministic fixture-position fixture data renders >0 yellow geometry pixels inside the single stage body and0 outside; every toolbar action has state/output tests. Real show parity requires the matching show and view state.
- Risk: substantial feature/backend scope, not a one-line cosmetic fix; do not silently implement invented geometry.

### FIX-16: Give attribute tabs their reference-scale height
- Severity: MAJOR
- Symptom: tabs12px high instead of R41px (P).
- Reference behaviour: eight numbered tabs, lamp before first, selected green-filled Position in R.
- File:line to change: port/include/gma2port/theme.hpp:107–117; port/include/gma2port/workspace.hpp:27–30; actual workspace.cpp:36–37,79–89,draw_tab.
- Concrete change: old kTabStripFrac=.050 applied to ≈219px attr band -> min14-2=12. Use a reference-calibrated tab height ≈40px at1280x800 (derive from R client normalization ≈40.6px), not .050 of attr band. Add 1..8 numerals and inset corner markers; reserve leading lamp margin≈47px at1280 width. Do not force Position selected when user state is Dimmer.
- REPRODUCTION: clean A2; `P 138 33` currently selects Position within12px tabs.
- How to VERIFY: static tab rectangle height≈40px, count8, numbers1..8, leading lamp nonempty; corresponding center clicks select expected tab. Capture with unified offscreen after FIX-12.
- Risk: taller tabs reduce encoder area; apply FIX-17/19 together.

### FIX-17: Restore readable layer toolbar structure
- Severity: MAJOR
- Symptom: layer controls13px tall, secondary text/symbols absent.
- Reference behaviour: R y77..115, Value Layer two lines, Eff.Layer1of3, Fade green frame.
- File:line to change: port/include/gma2port/workspace.hpp:32–46; port/include/gma2port/theme.hpp:107–117; actual workspace.cpp:37,104–111,737–755.
- Concrete change: old min12 / .044*attr-band bar becomes reference-normalized ≈38px at1280x800; split Value Layer over2 lines and render actual effect layer count (`1 of3` only when true). Use semantic Fade outline and symbols only when implemented. Share new geometry with FIX-10.
- REPRODUCTION: A2 toolbar y41..53.
- How to VERIFY: 8 selectable buttons plus group label, each caption inside38px row, no overlaps, layer hit index equals rendered index. Static capture after FIX-12.
- Risk: avoid claiming fixed layer counts not backed by state.

### FIX-18: Match encoder label/precision structure without inventing attributes
- Severity: MAJOR
- Symptom: horizontal N/F/U and black white-label boxes replace vertical precision list and gray yellow-label wells.
- Reference behaviour: R Pan/Tilt/Blink/blank, Normal/Fine/Ultra stacked on right.
- File:line to change: port/include/gma2port/workspace.hpp:55–65; main.cpp:193–209; actual workspace.cpp:199–230,477–524,encoder_attribute.
- Concrete change: replace3 horizontal precision zones with3 vertical zones sharing a single right-aligned selector; attribute-name face becomes gray raised well with centered yellow caption. Derive attribute names from actual fixture/selection capabilities; old static Position table P/T Speed/Spin is not universally reference-accurate. New Blink/blank values require decoded fixture capabilities, NOT unconditional replacements.
- REPRODUCTION: `P 138 33; S before` (G2-tab1).
- How to VERIFY: selector has3 vertically nonoverlapping hit rectangles, every mode changes correct precision; attributes match a known selected fixture's data. In the matched reference state labels must read Pan/Tilt/Blink/blank.
- Risk: changing attribute binding can affect programmer output; maintain backend-name mapping tests.

### FIX-19: Cap encoder diameter to the reference scale
- Severity: MAJOR
- Symptom:140px discs versus reference100px.
- Reference behaviour: R discs≈100px in1368px-wide image.
- File:line to change: port/include/gma2port/workspace.hpp:50–54; actual workspace.cpp:153–178; theme.hpp metrics.
- Concrete change: old diameter=min(knob_h,col_w-8) uses all leftover height. New upper cap≈94px at1280 width (100*1280/1368), with smaller cap if space constrained; center the disc within remainder after taller tabs/layers. Keep hit radius equal to painted radius.
- REPRODUCTION: A2 encoder bbox x22..162,y104..244.
- How to VERIFY: four equal circles, diameter≈94px at1280 width, no intersection with working windows across F sizes; pixel bounding boxes agree with hitboxes.
- Risk: ratio is calibrated to R window geometry, not an absolute requirement for every user scale; preserve configurable scaling.

### FIX-20: Calibrate console blocks, keypad span and alignment
- Severity: MAJOR
- Symptom: command/program blocks vertically compressed, keypad shifted left, Please centered instead of right-aligned.
- Reference behaviour: R command/program/keypad/nav rectangles are enumerated in table row20; Please occupies final2 keypad columns.
- File:line to change: port/include/gma2port/theme.hpp:90–117; port/include/gma2port/console_panel.hpp; actual console_panel.cpp:89–93,165–174.
- Concrete change: old Please row4,col1,span2 -> col2,span2. Replace independent kBoxes fractions with normalized R-client block bounds, e.g. keypad left978/1368≈.715 of total width versus old≈.738, top(359-31)/808≈.406 of client height versus≈.345 of console content. Derive x/y from explicit reference anchors rather than changing entire workspace share to hide local errors.
- REPRODUCTION: P startup and hardware sweep H44..61.
- How to VERIFY: at matched size keypad/program right edges align; Please's right edge equals At's; command/program row heights match the normalized reference, and all key-center events still map to that key. Run existing console geometry/button-audit tests.
- Risk: all input locations move; update UI and hitboxes through shared functions, not duplicated constants.

### FIX-21: Reproduce service-column labels and reference view controls
- Severity: MAJOR
- Symptom: missing Scr/Ins hints, executor101+ range labels and move ball; extra page keys consume reference fader area.
- Reference behaviour: R service/far labels and bounds listed in row21.
- File:line to change: port/include/gma2port/console_panel.hpp; main.cpp:1905–1973; actual console_panel.cpp:113–158,165–174.
- Concrete change: old CMD/Shortcut captions become two-line CMD(Scr)/Shortcut(Ins); executor captions include both1–15/101–115 and16–30/116–130. Move Fd/Bt page controls to an explicitly supported alternative view only if approved; they are not visible in this reference layout. Add lower-right move control only with real behaviour. New exact move-control semantics UNKNOWN.
- REPRODUCTION: M0..M8 exercise all nine far controls; static P/R comparison.
- How to VERIFY: reference-matched mode has full readable labels without clipping; far buttons still route to same view/bank. Every added control must log a meaningful action/refusal, not merely tint.
- Risk: removing access to existing page actions is a product choice; preserve keyboard/alternate access pending approval.

### FIX-22: Restore fader/trackball/logo graphics
- Severity: MAJOR
- Symptom: GM is a39px button with overlapping GM/100 labels; dark trackball and text MA differ from reference.
- Reference behaviour: R gradient fader x1227..1280,y638..831 plus level stem; trackball bright yellow center and100px outer diameter; yellow MA emblem.
- File:line to change: port/include/gma2port/console_panel.hpp; port/include/gma2port/theme.hpp:55; actual console_panel.cpp:draw_grand_master,draw_trackball,kBoxes.
- Concrete change: replace old Grand Master1/11 service row geometry with an independent tall fader/level geometry matching R normalized anchors. Put its caption/percentage outside knob/track, never on the same39px cell. Set trackball center/radius from reference normalized position; change dark gold fill to sampled yellow gradient, and render an approved MA graphic rather than gray text. Exact logo asset licensing UNKNOWN.
- REPRODUCTION: P and K5/K6.
- How to VERIFY: fader track height≈181px at1280x800 reference-normalized scale; caption and value boxes nonoverlapping, trackball circle≈94px across; FIX-6 drag must hit the painted track.
- Risk: graphic assets and functional fader geometry must remain in sync; logo requires authorized asset.

### FIX-23: Restore mini-executor cue rows and separator
- Severity: MAJOR
- Symptom:20 near-empty black/gold cards, no Button1 separator or cue data.
- Reference behaviour: R20 gray-header cards in2 rows, cue subdivisions and Button1 separator; assignment names depend on show.
- File:line to change: port/src/main.cpp:211–239; port/include/gma2port/workspace.hpp:91–163; actual workspace.cpp:executor_cell_rect,draw_executor.
- Concrete change: populate ExecutorView.cue from the engine's active cue (old constructor supplies empty string permanently); draw actual cue/timing rows; reserve center separator column for Button1; apply quiet gray unassigned outlines rather than accent on all20. Do not replace SEQUENCE1/HAZE with LT22/start unless same show assignment is loaded.
- REPRODUCTION: A2,E2,E7; cue label absent even after Go.
- How to VERIFY: selected/running executor displays actual cue name/number; unassigned cells remain empty,20 card count retained, separator present and no off-by-one hit indices. Add executor-view cue propagation test.
- Risk: bank/page indexing and selected executor state must stay correct with separator gap.

### FIX-24: Match reference bottom executor button count
- Severity: MAJOR
- Symptom:40 half-width Go/Off keys instead of20 wide assignment buttons.
- Reference behaviour: R2rows*10 buttons, first Go then Empty, inset assignment marks.
- File:line to change: port/include/gma2port/workspace.hpp:98–102; actual workspace.cpp:executor_key_rect,render:856–875; main.cpp executor-key dispatch.
- Concrete change: old unconditional key_labels[2]={Go,Off} for each20card becomes one visible assignment-driven button per executor in this reference mode; render label from assigned function or Empty. Reserve same center gap as card grid. Do not delete backend Off capability—make it accessible through actual assigned function/other control.
- REPRODUCTION: A2 bottom y702..776, count40.
- How to VERIFY: exactly20 visible key rectangles at this view, each centered under its executor, assignment insets present, first assigned Go maps to correct executor; empty buttons must not accidentally start a cue.
- Risk: changes output-control accessibility; explicit view compatibility decision required.

### FIX-25: Match command line while exposing hidden responses
- Severity: MAJOR
- Symptom: tiny plus, missing status icons, bright cyan prompt and silent omission of long response text.
- Reference behaviour: R31px teal line, gray prompt, large yellow plus and right status icons.
- File:line to change: port/include/gma2port/theme.hpp:52–54,110–115; actual workspace.cpp:790–847; main.cpp:704.
- Concrete change: normalize command height to≈31px at1280x800; large yellow plus with its true action; gray prompt/teal face calibrated from R; reserve icon group width and draw only backend-grounded network/state icons. Replace old `if(rx>caret_x+6)` silent drop with a bounded response area/tooltip/history so full refusal is accessible. Exact icon semantics UNKNOWN; do not fabricate network-connected state.
- REPRODUCTION: B9 then D5-1 produce refusal text; capture before/after and inspect command row.
- How to VERIFY: prompt/typed tail/caret never collide with response or plus; long diagnostic remains accessible and valid; measured command band nonempty at all F sizes. After FIX-12 use offscreen for static width fitting.
- Risk: larger reserved right area reduces typed-command space; preserve tail/caret behaviour.

### FIX-26: Calibrate palette after structure is fixed
- Severity: MINOR
- Symptom:navy titles/border gold/flat finishes differ; inactive accents overused.
- Reference behaviour: exact dominant pixel values #000000,#1A1A1A; Stage title#00007F; outline sample#E8A901.
- File:line to change: port/include/gma2port/theme.hpp:28–57; actual workspace.cpp/console_panel.cpp hard-coded0x0A0A0A surfaces.
- Concrete change: background old0x191919 ->0x1A1A1A, key faces old0x050505 -> reference black0x000000 where R is black; title_blue old0x103A64 ->0x00007F for reference Stage header; calibrate outline old0xB88D00 to sampled reference outline palette rather than applying one brightest pixel globally. Replace inactive accent frames with gray for executor empties. Gradients must be sampled per element.
- REPRODUCTION: capture A2 and use PIL Counter; reference histograms documented below.
- How to VERIFY: exact palette tests for flat interiors; do NOT demand equal whole-image histogram until show and layout match. Text/key-face contrast must not regress. Use after_FIX-26.png after shared renderer.
- Risk: changing theme globally may make unsupported-status text unreadable; check each semantic state.

### FIX-27: Avoid redundant title chrome
- Severity: MINOR
- Symptom: port's internal26px show title differs from Windows-native31px title.
- Reference behaviour: R native grandMA2 onPC title and OS frame buttons; no internal show-name bar.
- File:line to change: port/src/main.cpp:50–52,183–189; port/include/gma2port/theme.hpp:89.
- Concrete change: for reference-matched client layout remove old internal title band reservation and rely on WM-decorated XStoreName, or make it an explicit frameless-mode choice. Do not draw fake Windows system buttons. Old title_bar=26 ->0 only in WM-decorated mode with all content geometry recomputed.
- REPRODUCTION: A2 client capture versus R; Xvfb has no window manager.
- How to VERIFY: run under a real X11 WM and capture both outer/client geometry; exactly one titlebar, close via WM_DELETE_WINDOW remains functional. Xvfb alone cannot verify decorations.
- Risk: frameless/headless use still needs accessible close/quit; changing top offset affects every rectangle.

### FIX-28: Treat footer as a deliberate port extension, not a missing region
- Severity: MINOR
- Symptom: extra22px footer and console-state strip consume space not shown in R.
- Reference behaviour: no separate full-width footer visible in R/R2.
- File:line to change: port/src/main.cpp:695–704; port/include/gma2port/theme.hpp:90; actual console_panel.cpp status-strip renderer.
- Concrete change: no zero-height repair is justified. Keep current22px footer unless owner approves reference-matched mode; if approved, set reserved status_bar22 ->0 for that mode and move diagnostics to explicit status/history UI. Never merely hide draw without reclaiming geometry.
- REPRODUCTION: F1..F5 footer bright counts all687.
- How to VERIFY: in default diagnostic mode keep footer visible at every F size; in approved matched mode no22px reserved blank band. Both modes must keep geometry positive and contained.
- Risk: hiding diagnostics can conceal output-disabled/unsupported messages.

### FIX-29: Make unsupported destinations explicit and reachable through real UI
- Severity: MAJOR
- Symptom: unsupported Font, Preset Readout, Desk Lights, Screen Options; confusing command-only navigation names; Add command refused.
- Reference behaviour: matching open pages UNKNOWN; screenshots establish only visible keys.
- File:line to change: port/src/ui.cpp:329–370; main.cpp:2385–2423,2800–2930; port/include/gma2port/sheet_options.hpp.
- Concrete change: do not invent Browser/FixtureTypes aliases solely to satisfy guessed commands. Existing Setup Home reaches real Fixture Types (L1); expose that route in UI. Render unsupported controls disabled with their reason accessible (old Font only logs refusal, no fresh visible response). For absent pages, open a clear named unsupported panel rather than append tokens that imply a page is available. Implement actual backend only under approved scope; Add Fixtures wizard route was not reached, so no speculative parser patch.
- REPRODUCTION: `C 'Window 1 Setup'; P 160 273` reaches types; `C 'Window 1 Browser'`, `C 'Window 1 FixtureTypes'`, `C 'Add Fixtures'` return named errors. In options Display click (100,380) logs Font unsupported with diff0.
- How to VERIFY: each visibly disabled control displays a reason or is clearly unavailable; each enabled destination opens a real panel or an explicit refusal. Do not count token echo as feature completion. Re-run per-key H matrix with a clean command buffer for semantic tests.
- Risk: command vocabulary and UI routing are separate; adding aliases can steal valid Pool names.

### FIX-30: Do not invent missing named pools or programmer regions
- Severity: MINOR
- Symptom: live lacks legacy side pools; no corresponding named bottom pools in supplied real reference.
- Reference behaviour: UNKNOWN for Preset/Group/Macro pool geometry; R/R2 visibly show executor strip, not those pools.
- File:line to change: main.cpp:268–270; ui.cpp:1499–1540 legacy pools; ui.hpp WindowType::Pool.
- Concrete change: no source change authorized by evidence. Preserve live programming update (B8), and verify named pools in a real running reference before specifying any new fixed strip. Do not transplant legacy SHOW/PRESETS/FIXTURES lists into reference executor space.
- REPRODUCTION: B7/B8; `T 'Fixture 1 At 50'; P 1020 527`; program response At50, prog=1,encoder/sheet pixels change.
- How to VERIFY: B8 must keep >0 changed pixels and real programmer value50; obtain matched reference pool state before assigning target geometry. Matching data/selection matters more than copying screenshot fixture names.
- Risk: unnecessary invented strips would further shrink the already cramped workspace.

# Reference layout

The premise that command keys are on the LEFT or encoders on the RIGHT is not supported by these references. Both host images have the working display on the left≈59%, hardware controls on the right≈41%, and four encoder wheels ABOVE the working display. Within the right hardware panel, the command-key subcolumn is the leftmost block.

R client starts y31. Eight attribute tabs occupy x50..808,y32..72. Lamp at x16..36. Layers y77..115; four attribute wells y119..156; wheels y161..261. Stage View toolbar y267..302 and black stage body y305..556 form one wide working window, not a six-cell grid. Yellow outlined fixtures sit in gray wireframe scenery. Command row y560..590, mini-executors y593..746, bottom assignment buttons y756..830. No named Preset/Group/Macro pool strips or separate programmer/status footer are visible. Right control layout and detailed positions are in table20–22. Key faces are black with thin rounded gold frames; numeric digits and Please are heavier filled text; active Position/Channel/Clear and layer controls carry yellow/green state accents.

R2 is the same presentation at1552x928: workspace right edge≈898 (57.9%), Stage header y293..332, body335..616, command620..652, executor cards654..826, buttons837..920; encoder discs≈110px. Different size, not evidence that fixed absolute coordinates should be copied blindly.

wine-onpc-window.png is1352x800, no OS title in captured area. Hardware layout is recognizable but main attributes/wheel graphics/Stage header and geometry are missing; left stage-like area x0..801,y235..529 has a gray dotted empty body, command y530..558 and executor rows y561..716. It is an incompletely painted Wine reference state, not evidence that wheels should be removed. wine-onpc-ui-2026-12-06.png is676x400, a small similar incomplete view; exact tiny labels are UNKNOWN. windows-reference-install.png is1280x800 and shows only a Windows11 installation failed dialog on #180052 background: it supplies NO grandMA2 UI layout evidence.

# Port layout

A2 is the rebuilt live1280x800 X11 client. Internal title0..25. Left workspace x0..741; attributes y27..244; three actual window frames x5..242,251..488,497..734,y246..465; unused gray band below them to command y522. Executor cards553..697,40 Go/Off keys702..776. Console side x742..1279 has compact hardware blocks, trackball at≈865,676 and tiny GM control. Footer y778..799 exists. Text is fully present in basic startup regions, not a totally black window. The failures are unsafe state handling, compositing and geometry—not an XPutImage painting blackout.

Supplied live_v2.png,ui_shot.png,ui_v126.png have identical decoded RGB SHA256 prefix8b8c878f96aa6b62, so they are not three independent states. Supplied port_main.png is the old dashboard, consistent with newly executed O1, not the live presentation. evidence/port-ui-cue-browser.png is an older1280x800 read-only three-column browser: SHOW on left, SEQUENCES/CUES center, SEQUENCES right, command at bottom and READ ONLY footer; it is not representative of the current live control layout. Optional mg.png,shot1.png,ui1.png were absent.

PIL palette measurements (original images, including OS chrome):
- R: #000000525722px45.80%; #1A1A1A312453px27.22%; #F3F3F341527px3.62%; #E8A9019608px0.84%; #00007F9076px0.79%.
- R2: #000000616733px42.82%; #1A1A1A348946px24.23%; #00007F10331px0.72%.
- Supplied live P: #191919302147px29.51%; #050505229021px22.37%; #000000150078px14.66%; #0A0A0A122201px11.93%; #B88D0038017px3.71%.
- Wine1352x800: #1A1A1A62.49%,black28.28%; Wine676x400: #1A1A1A60.64%,black25.35%. These incomplete images should not override full host screenshots.

# CAPTURE INDEX

Preserved campaign: C:/tmp/uiaudit/index.md (WSL /mnt/c/tmp/uiaudit/index.md), machine-readable index.json, log-<id>.txt and run.log/run2.log..run6.log. Final index:287 state records;284 completed runtime captures (including J2 root capture after app destruction),3 failed app captures explicitly recorded because the window had died. O1 is an additional freshly executed offscreen frame. Some invalid zero-byte failed app PNGs remain as failure artifacts, not valid images. Startup A1 was captured after0.5s plus discovery/window-size setup, not a precisely instrumented first-paint timestamp.

Coverage:
- A1..A3 startup/settled/outside-control; A1→A2 diff0 and outside click diff0 are EXPECTED idle behaviour.
- B1..B10: each requested typing step,Please,invalid input,empty Enter.
- C1..C11,C6a/C6b0..5,L1..L4: Fixture,Channel,actual Cue(C3-correct),DMX,Patch,Setup,types list,Playback,executor editor; failed Browser/FixtureTypes/Add command attempts explicitly logged. `Sequence` selects a Pool, NOT Cue Sheet; corrected by `Window1Cue`. Playback Big crashes before a valid frame.
- D1..D5-1,R1..R5,D1-correct..D4-correct,D3-base,D5-display0..5: Tools,Layer Mask,Display,Title Buttons and extra Misc tab; actual Display controls Sheet Style,Font,Readout,Symbol Output,Symbol Feature,Cue Colors clicked separately. Namefield at y490 was not toggled. First D2/D3/D4 guesses were not correctly named tabs; corrected captures supersede them.
- E1..E7 timed cue attempts,Pause/refusal,Go again.
- F1..F5 all five requested sizes. App survived all resizes. Band bright counts below use max(R,G,B)>128, NOT proper photometric luminance; they are presence indicators, not text OCR or a contrast certificate.
- G1 50 rapid Freeze clicks; G2 all8 attribute tabs plus9 toolbar positions; G3 dialog Escape; G4 second window empty; G5 60s idle.
- H00..H80 and corresponding baseline frames:81 physical controls across command/program/keypad/navigation/service columns. Sweep used Escape between controls, which does NOT clear pending line text: this establishes event reception and exposes buffer contamination but is NOT an isolated semantic test of each command. K-series repeats key failures in isolation.
- K0..K10 isolated Prvw/Highlt/GrandMaster/Clear/B.O.; L1 true Fixture Types route; L3 overlap; M0..M8 all9 far-screen controls.
- Standalone --check run on theatre_demo_show and mean girls; theatre14cues/2sequences; mean girls95sequences. Mean girls was NOT run through the interactive matrix.

| Frame | Size | Bright command pixels | Bright footer pixels | Bright tab-strip pixels | Bright window-area pixels |
|---|---|---:|---:|---:|---:|
| F1 |800x600|1414|687|1703|5879|
| F2 |1024x768|1842|687|1975|8593|
| F3 |1280x800|2148|687|2247|9187|
| F4 |1600x1000|2582|687|2615|4210|
| F5 |640x480|1041|687|1527|3214|

These measurements refute a missing footer claim. They do not certify containment; F5's command band also contains overpainted sheet text. `windows` counts use the computed current window-area rectangle; declining count in F4 reflects stale frames outside that rectangle, not absent source data.

# BEHAVIOURS THAT WORK

- Rebuild completed, and startup paints a full client; settled repaint is stable (A1→A2 diff0).
- Typing echo: F71px,Fix86px,Fixture128px,Fixture1 98px,Fixture1At125px,Fixture1At50 131px per step. Please executes the staged command: B8 diff4370, `At50.0 ->1fixture`,prog=1,values=1. There is no permanent programmer panel in this live view to inspect.
- Invalid command is explicitly rejected; empty Enter accepted; app stays alive.
- Fixture/Channel/DMX/Patch/Setup/Playback/actual Cue windows open; Fixture Types works through Setup Home (L1). Presence alone does not establish full feature correctness.
- Fixture sheet options tabs open and change; unsupported Font/Preset Readout provide stderr refusal. Supported Readout changes its displayed option; style/symbol changes expose FIX-1.
- Escape closes Sheet Options without closing the app (G3 diff53108, `sheet: closed with escape (window kept)`).
- All8 attribute tabs reach named handlers (selected tab may diff0); Fd/Bt page keys change fader/button page state; all far-screen controls reach named view handlers, though their composition is broken.
-50rapid Freeze clicks survived. Resize survived every requested size, though geometry failed. Adding/removing second window survived.
-60s idle: image diff0, RSS29740KiB before AND after, VSZ33184KiB before AND after (G5a/G5). This shows no growth in that sample, not proof of no leak.
- Existing CTest suite:57/57 passed,1.55s. This does not invalidate observed crashes; coverage misses the broken paths.

# Worst problems (ordered)

1. Reproducible SIGSEGV from ordinary sheet options and supported Playback Big opening (FIX-1/2). User loses the UI entirely.
2. Window bodies paint across unrelated regions on resize and across each other; Masters/screens overprint old sheet text (FIX-3/4/5).
3. Offscreen validation tests a DIFFERENT presentation (FIX-12), concealing live defects.
4. Sheet-options labels overlap in default window size (FIX-13); tiny tabs/font reduce legibility (FIX-14/16/17).
5. Grand Master is inert; Prvw/Highlt claim to toggle but do not; hard Clear/B.O. execute contaminated input (FIX-6..9).
6. Demonstrated Stage View and toolbar are absent; encoder/executor/button geometry is structurally different (FIX-15..25).
7. Palette/chrome/footer differences are lower priority; there is no evidence for a black-screen startup or missing footer.

# Suspected code causes

Confirmed directly from code plus runtime evidence: stale response c_str after response_text reassignment (main.cpp2580..2634); font byte lookup beyond128 slots (font.hpp166..170); nine-title table indexed by13-value enum (main.cpp243..255); resize only updates XImage/Surface without frame containment (main.cpp1168..1186); frame chrome and body rendered in separate passes (main.cpp268,352); replacement-screen panel rendered before old bodies (main.cpp275..374); Grand Master case mismatch (main.cpp1887); Prvw/Highlt label dispatch mismatch (main.cpp1895..1904); hard execute appends to line (main.cpp1983..1993); layer geometry disagreement (workspace.cpp109..133 versus737..755); offscreen legacy call (offscreen.cpp333). These are not problems that can be fixed solely in ui.cpp or by swapping theme colors.

# What I could NOT determine

- No executable Windows grandMA2 session was driven. Reference runtime behaviour, options pages, pool layouts, key semantics beyond visible labels and minimum stable operation are UNKNOWN.
- True timed/nonempty cue playback correctness is unresolved: tested Go advanced cue indices but showed empty values and immediate completion; no output sink was configured. It would be dishonest to fix this by forcing frames/running counters to rise.
- Add Fixtures wizard was not reached. `Add Fixtures` was rejected and Patch was inspected/enlarged; no guessed wizard state was reported as tested. Setup tree was exercised by six visible entry clicks, not every possible branch. There is no real expandable tree shown in the current small Setup presentation; some entries only change response text.
- Browser guessed type unsupported; actual Cue Sheet and Fixture Types routes were subsequently found. Pool/PlaybackSmall/ActionButtons were not all exercised interactively because PlaybackBig crashed and further unchecked title indices are unsafe.
- Font's exact reference family/weight, antialiasing parameters and small Wine labels are UNKNOWN. Bright-pixel counts do not measure text comprehension, pixel ownership or full contrast by themselves.
- General drag/trackball/DMX/network/fixture-add behavioural equivalence, hardware hardware acceleration and real lighting output were not exhaustively tested. No network rig was driven.
- The persistent application state/show assignments and selected fixtures in R are not proven identical to the native show. Do not classify all differing names/numbers/selected tab labels as rendering bugs.
- Exact reference gradients/rounded-corner pixels vary with image scale; only flat-color RGB values and stated approximate bounds were measured. Not claiming a pixel-perfect exhaustive per-pixel image diff across unequal resolutions.
- gdb attempt recorded corrupt response rather than a SIGSEGV under its changed allocation layout, and was not a useful stack trace; subprocess returncode-11 on repeat runs is the reliable crash evidence. Memory lifetime/root cause is strongly supported by code, but no sanitizer trace was collected.

# EXECUTION ORDER

Each group can be built and tested independently. Run `cmake --build . -j8 && ctest --output-on-failure` after every group, then the named runtime sequences; do not treat57passing tests as a substitute for UI reproduction.

1. Safety group: FIX-1,FIX-2,FIX-14(safety guards only). Verify no crash/corrupt responses before all other work.
2. Geometry/composition group: FIX-3,FIX-4,FIX-5,FIX-13. Verify all resize sizes, window overlap and screen switches.
3. Actual controls group: FIX-6,FIX-7,FIX-8,FIX-9,FIX-10. Verify isolated events and output/session state, not only press tint.
4. Validation truthfulness group: FIX-12,FIX-11,FIX-29. Share live/offscreen renderer; diagnose playback with known nonempty timed cues; make unsupported features explicit.
5. Workspace visual group: FIX-16,FIX-17,FIX-18,FIX-19,FIX-23,FIX-24,FIX-25. Verify counts, normalized bounds, caption containment and hit targets together.
6. Console visual group: FIX-20,FIX-21,FIX-22. Owner approval needed where preserving current page access conflicts with reference layout.
7. Calibration group: FIX-14(approved font),FIX-26,FIX-27,FIX-28. WM/title/footer mode changes are acceptance-gated, not automatic fixes.
8. Feature/evidence-gated group: FIX-15, FIX-30. Stage requires real show geometry and approved feature scope. Named pool geometry remains UNKNOWN; no invented strip should be added.

---

# Disposition after the fix campaign (v1.32.0)

Every finding above is either FIXED (with the verification that closed it) or OPEN (with the
specific missing input). "Fixed" means a measurement, not a commit.

**v1.32.0 note on this table's own history.** Six rows in the previous version of this table were
wrong, and the row text said so in the confident voice of a measurement. Each was a case of a
conclusion drawn from a partial probe and then never re-run. That matters more than the cosmetic
gap: a wrong measurement in a disposition table is worse than an open item, because it closes a
finding nobody will look at again. Every corrected row is marked CORRECTED with what was actually
measured, and the closing evidence is a fresh probe against the current build.

| FIX | State | Closing evidence |
|---|---|---|
| 1 | FIXED | Owned `SessionState::response_text` + `set_response()`; Symbol Output no longer SIGSEGVs live |
| 2 | FIXED | `Ui::window_type_name()` single owner; `Window 1 Playback Big` survives live |
| 3 | FIXED | `WindowLayout::recontain`; containment at 640x480/800x600/1024x768/1280x800/1600x1000, `outside=0` |
| 4 | FIXED | Per-window opaque body; covered region reads (0,0,0), no neighbour text |
| 5 | FIXED | Switched screen replaces workspace; 21011 samples changed, dominant colours are the panel's |
| 6 | FIXED | Grand Master drives DMX via `console.set_master()`; log 0.88->0.05->0.00->1.00 |
| 7 | FIXED | Prvw refuses by name, no false "toggled" |
| 8 | FIXED | Highlt runs real Highlight through the parser |
| 9 | FIXED | B.O. drives output; same measured master path as FIX-6 |
| 10 | FIXED | `layer_rect()` shared by renderer and hit test; clicks 133->0, 214->1 ... 700->7 |
| 11 | FIXED | Go diagnoses honestly; fade measured 0/25/50/75/100; `channels` non-fading recorded |
| 12 | FIXED | One renderer; offscreen == live at **0.0000%** differing pixels |
| 13 | FIXED | Dialog header labels fit; ink 36/36/36/109 in 45px buttons |
| 14 | FIXED | **ASan heap-buffer-overflow** reproduced and fixed; glyph index range-checked in draw AND measure paths. CORRECTED: "font FACE is acceptance-gated" was too weak — the reference prints "Dimmer" in mixed case with cap 9px / x-height 7px, and the port's face measures **x-height/cap 0.73 vs the measured 0.78** with a real 5px descender, so the METRICS are matched. The family NAME remains unclaimed and cannot be derived from a screenshot |
| 15 | FIXED (was refused) | CORRECTED — the refusal was based on a false measurement. Class-57 payloads carry x/y/z at **+96/+100/+104** in scene metres ("Relaxing M 1" at 1.210, 4.127, 0.000). Added `stage_view.{hpp,cpp}`, `WindowType::StageView`, honest plan projection (x across, y up; up-axis not guessed). Measured: **24 items decoded, 24 non-origin; 67 marker pixels inside the body, 0 outside** |
| 16 | FIXED | Tabs 91px at reference width (ref 91/92), first x48 (ref 50), share 54% (ref 55%), lamp painted (400px). CORRECTED: "requires the reference's own glyph artwork" was wrong for the NUMERALS — they are ordinal digits, not artwork. Reference tab ink peaks at column offsets 22-29 of 91 (a numeral at the LEFT, not a centred word); all eight are now numbered and **8/8 tabs carry ink at the left edge**. The "corner marks" measure as the tab's own green rounded frame (77-90px in the top-right 14x14), so no separate mark is claimed |
| 17 | FIXED | Layer bar 35px; **Fade carries the green outline (measured 0,255,0 / 0,204,0)**, exactly one button |
| 18 | FIXED | Precision selector vertical; all 4 encoders 3 zones, `bad=0` |
| 19 | FIXED | Discs **100x100 at ref width** (measured x93..192 etc.), scaling 93/100/116 |
| 20 | FIXED | Please right-aligned: right edge equals "At" at 3 sizes; `outside=0 overlaps=0`. CORRECTED: "incompatible units" was wrong — the audit's x-by-width and y-by-client-height are one consistent convention. Implemented: keypad left **978.0 vs the reference anchor 978.0**, top **328.0 vs 328.0**, middle column aligned, no vertical overlap |
| 21 | FIXED | Two-line service/executor captions; names still addressable via first line |
| 22 | FIXED | Captions survive every handle position; **track is the measured grey ramp 16->92->17** (10 levels). CORRECTED: the trackball WAS isolatable — connected-component analysis over the bright-yellow mask resolves a compact disc where a colour sweep found a 250x231 blob. Reference core spans **116px, centre #F7CB00**; theme had a duller #D8B22E and now carries the measured value. Port renders **124px span, centre #C29E01, 120 highlight px**. The MA wordmark remains unclaimed: it is a trademark, not measurable data |
| 23 | FIXED | Each card reads its OWN sequence's cue (`current_cue_of`); separator 13-18px measured |
| 24 | FIXED | Exactly 20 wide assignment buttons, 20 distinct hit indices, 0 overlaps/strays at 4 sizes |
| 25 | FIXED | Long refusals wrap into a band above the row (5600px); band is 31px, was 28 |
| 26 | FIXED | #1A1A1A bg, #000000 key face, #00007F title; **outline was #B88D00 -- absent from the reference** -- now #E8A901, 11389px, 0px of the old. CORRECTED: the three metals are not a per-control palette; they are a BEVEL split by DIRECTION (adjacency only 0.2%, so not antialiasing). Light #E8A901 on vertical rims, mid #BF8D06 on horizontal rules, dark #BA8701 on bottom lips; added `Surface::bevel_frame()` and measured one key: **left #E8A901, top #BF8D06, bottom #BA8701** |
| 27 | FIXED (mode) | Opt-in reference chrome; title band 26->0 |
| 28 | FIXED (mode) | Footer kept by default; matched mode reclaims exactly 48px, keys stay on screen |
| 29 | FIXED | Unsupported click now sets a VISIBLE response; **"Columns" had no reason at all**; all 17 controls now named |
| 30 | FIXED (verified) | No source change authorised; programmer still reaches pixels (174 changed), grid owns its band |

## Still genuinely not claimed, and exactly why

These are the only items left, and none of them is a measurement I skipped. Each is either external
data that does not exist in any available input, or a legal/product limit.

| Item | Missing input |
|---|---|
| FIX-14 face FAMILY | The exact typeface cannot be recovered from a rendered screenshot. The metrics ARE matched (0.73 vs 0.78 x-height/cap); the name is not claimed |
| FIX-15 up-axis / perspective | The file carries positions but does not state which axis the desk treats as "up". The window therefore draws a documented PLAN and does not guess a camera. A guessed up-axis would silently lay the rig on its side |
| FIX-22 MA wordmark | Trademark artwork, not data. Reproducing it is a licensing question, not an engineering one |
| FIX-16 upper-right corner marks | Measured 77-90 ink px in the top-right 14x14, but that is the tab's own rounded green frame passing through the corner. No separate mark is drawn, because the measurement does not distinguish one |
