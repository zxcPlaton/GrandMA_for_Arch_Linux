# Native MA2 3.9 basic-window compatibility

This is a work-in-progress compatibility inventory, not a claim that every
window, option, or proprietary subsystem is emulated. The application must
preserve unknown imported window geometry and identify the actual native type
instead of showing a lookalike or silently dropping the window.

Evidence: [MA2 3.9 Windows](https://help.malighting.com/grandMA2/en/help/key_windows.html),
[fixture attributes and preset types](https://help.malighting.com/grandMA2/en/help/key_adv_fixture_attribute_encoder_grouping.html),
[cue content and tracking](https://help.malighting.com/grandMA2/en/help/key_cs_cue_content.html),
[Info](https://help.malighting.com/grandMA2/en/help/key_ws_info.html).
The 3.9.63.11 onPC Create Basic Window menu was also inspected in a disposable
synthetic show. There are 56 fixed menu items across non-preset tabs, plus
Dynamic and 10 patch-dependent preset variants: 57 visible choices in the
measured empty show, 67 in the controlled patched show. This count is menu
choices, not a count of unique serialized classes.

## First-wave routes

| Family | Actual implemented route | Native discriminator(s) | Known scope |
|---|---|---|---|
| Channel, DMX, Fixture | Existing real sheets | CHAN, DMX-space, OUTP | Uses decoded patch and programmer; unpatched fixture catalog, fine-resolution physical values and some native layer/options not complete. |
| Sequence Executor | Existing linked real cue metadata sheet | EXEC | Existing supported cue timing/name/internal Goto scope. Native cue decimals/parts, all metadata and executor namespaces are not complete. |
| Sequence Content, Sequence Tracking | Actual stored/tracked matrix and stored-cue cell editing | FCON, TRAC | Shared backend, real selected/manual/last-Go link and current/previous/next/manual cue controls; raw values only relabeled on verified patch ownership. Native cue parts, preview layers, loaded-cue semantics and native per-window options still limited. |
| Group, Effects, Macros, Sequence, Timer, Views | Existing distinct object pools | GROU, ENGI, MACR, SEQU, timer ID pending, VIEW | Existing supported local object actions. Native object payload decoding and specialized editing still incomplete; no native effect/macro program is inferred. |
| Presets | All eleven typed pool variants | PRE FF and PRE 00–09 | Independently controlled slot identity, sparse holes retained; no address shift. Values are decoded only for independently verified encodings and mapped targets. |
| Action Buttons, Playback Big, Playback Small | Existing independent real local playback controls | pending controlled mapping | Fader/native namespace and full assignment/function data are not complete. |
| Running Playbacks, Running Effects | Shared actual active local models and real local supported controls | pending controlled mapping | No fake native chasers/effects/timecode/preview outputs. Partial effect-layer operations explicitly refused. |
| Clock | System clock and real local timer | UHR-space | Timecode clock explicitly unavailable without an actual engine; no invented clock digits. |
| Info | Object-owned note editor, selected/fixed/current/next/last-Go links | SINF | Strict 3.9.63.11 sequence and single-part cue native notes; unsupported native note bodies are unknown, not empty. Own note persistence. Native note writes refused rather than destructively faked. |
| Sequence Info | Linked real cue-note list and editor | INFO | Uses same note store as Info; distinguish known empty/unknown. |
| Stage | Existing real decoded-fixture 2D and 3D preview | STGE | Unknown native camera fits actual known geometry, not fabricated scene. |
| Command Line | Existing real shared command feedback | pending controlled mapping | Existing command history and supported actions. |

## Other confirmed menu items / implementation work still required

| Exact menu item(s) | Actual subsystem required |
|---|---|
| RDM | Actual discovered or imported RDM devices and operations (no fake discovered devices). |
| Camera Pool (CAMP) | Sparse camera objects and actual Stage camera selection/store/recall. |
| Filters (FILT), Masks (SFIL), MAtricks | Actual persisted filter/mask and selection-transformation objects; shared programmer filtering. |
| Forms (FORM) | Actual form objects and sampled curve editing/recall with shared effect engine. |
| Images (IMGP) | Actual image object data and verified format decode; no bundled proprietary media. |
| Layout Pool (LAYP), Layout View (LAYO) | 2D layout object ownership, real fixtures/actions, element geometry and selectable linked/fixed layout; separate from 3D Stage. |
| Pages Channel, Pages Exec | Native page identity and actual executor assignment namespaces. |
| Timecode Pool, Timecode Slots Pool, Timecode View | Real timecode data, transport and timeline; no running timer impersonating timecode. |
| Universes | Actual configured/patched universes and enabled protocol state. |
| Worlds | Actual persisted fixture membership and world-based view/selection filtering. |
| Agenda | Actual event model and safe command scheduling; no invented events. |
| CITP Video Viewer, VPU Pixel Mapper View | Real local media data/mapping and optional authorized service connection; no fabricated video or network devices. |
| Color Picker (COLW) | Actual shared fixture color engine/raw attributes, selected-fixture and linked encoder behavior; vendor calibration/gel catalog not inferred. |
| Command Filter | Actual persisted command attribute-selection/filter controls, not a label. |
| Command Section (CSEC) | Selected executor cue strip, Master/XFade, Program/Exec Time actual controls. It is not the physical keyboard or Command Overlay. |
| Command Wing Bar (CBAR) | Actual assigned faders/buttons 1–6 / 101–106, shared hardware command/backend. |
| Encoder Bar (EBAR) | Actual selected feature/layer/encoder values and shared encoder actions. |
| Masters (EGRM) | Group/Speed/Rate/Playback master families, underlying control model required. |
| Smart | Actual selected fixture's supported attribute/channel-set controls. |
| Desk Status | Real station/session/diagnostics state. |
| Help | Original independent help/navigation content, without redistribution of protected vendor manual/assets. |
| Message Center | Actual runtime message history and severity/filter controls. |
| Network Dimmer | Real discovered/authorized dimmer devices and settings, explicit unavailable network state. |
| Performance, System Monitor | Actual measured local performance/system data. |
| Plugins | Actual plugin object/runtime and explicit execution safety; never execute imported unknown code on render/import. |
| Sound Input | Actual input device/engine with explicit authorization and unavailable state if no enabled input. |

Each future route needs verified native identity (where applicable),
real data and interaction, responsive common rendering/hit geometry,
own-format and View persistence, independent fresh-profile/multi-host tests,
and native import tests on synthetic independent layouts. Unknown or corrupt
future encodings cannot honestly be guaranteed by a catalogue of one version.

## External display geometry

Original controlled Extern 1/2 screens had a 15x10 grid in both windowed and
maximized mode. The serialized layout holds integer occupied cell rectangles
but no independently verified original author canvas size. For arbitrary
profiles the port keeps each raw rectangle and uses a profile-wide virtual
minimum of the controlled baseline and all occupied extents; this is a geometry
notice, not an unsupported-window-content diagnostic. Explicit independently
known source sizes may be supplied per external screen. A malformed display
must not discard other valid physical screens in the same View.
