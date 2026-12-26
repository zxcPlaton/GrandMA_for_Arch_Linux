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
measured empty show, 67 in the controlled patched show. Subsequently each of
the 67 choices was actually created and stored in the authorized disposable
test show and its exported Widget type verified: 67 distinct discriminators
for this version. That is not a guarantee of other versions or corrupt data.

## First-wave routes

| Family | Actual implemented route | Native discriminator(s) | Known scope |
|---|---|---|---|
| Channel, DMX, Fixture | Existing real sheets | CHAN, DMX-space, OUTP | Uses decoded patch and programmer; unpatched fixture catalog, fine-resolution physical values and some native layer/options not complete. |
| Sequence Executor | Existing linked real cue metadata sheet | EXEC | Existing supported cue timing/name/internal Goto scope. Native cue decimals/parts and all source control assignments and metadata are not complete. Physical namespace decoding described below. |
| Sequence Content, Sequence Tracking | Actual stored/tracked matrix and stored-cue cell editing | FCON, TRAC | Shared backend, real selected/manual/last-Go link and current/previous/next/manual cue controls; raw values only relabeled on verified patch ownership. Native cue parts, preview layers, loaded-cue semantics and native per-window options still limited. |
| Group, Effects, Macros, Sequence, Timer, Views | Existing distinct object pools | GROU, ENGI, MACR, SEQU, TIMP, VIEW | Existing supported local object actions. Native object payload decoding and specialized editing still incomplete; no native effect/macro program is inferred. |
| Presets | All eleven typed pool variants | PRE FF and PRE 00–09 | Independently controlled slot identity, sparse holes retained; no address shift. Values are decoded only for independently verified encodings and mapped targets. |
| Action Buttons, Playback Big, Playback Small | Existing independent real local playback controls | BUTT, PLAY, WING | Measured source fader/button/X-key namespaces imported as distinct physical positions. Local supported actions only; native authored button/fader functions and priorities are not reconstructed. |
| Running Playbacks, Running Effects | Shared actual active local models and real local supported controls | EOFF, REFF | No fake native chasers/effects/timecode/preview outputs. Partial effect-layer operations explicitly refused. |
| Clock | System clock, real local timer or selected actual local Timecode generator | UHR-space | Timecode clock displays a value only while the selected local source is actually running; external/native signal remains unavailable. |
| Info | Object-owned note editor, selected/fixed/current/next/last-Go links | SINF | Strict 3.9.63.11 sequence and single-part cue native notes; exact 3.9.60.38 independently corroborated empty shapes only. Unsupported native note bodies are unknown, not empty. Own note persistence. Native note writes refused rather than destructively faked. |
| Sequence Info | Linked real cue-note list and editor | INFO | Uses same note store as Info; distinguish known empty/unknown. |
| Stage | Existing real decoded-fixture 2D and 3D preview | STGE | Unknown native camera fits actual known geometry, not fabricated scene. |
| Command Line | Existing real shared command feedback | CONS | Existing command history and supported actions. |

## Second-wave verified identities and backend work

The following registry identifiers were measured independently; they are not
guessed from title abbreviations. A known identifier does not enable its
native route when the actual object namespace is still missing. Timer Pool (TIMP) now has its own actual sparse grid, verified stock identity and controlled countdown settings; native unknown settings and alert/link semantics are not guessed. Native playback
windows require a verified complete physical namespace instead of the
button-only fallback.

| Tab | Verified type identifiers (menu order) |
|---|---|
| Sheets | CHAN, DMX-space, OUTP, FCON, EXEC, TRAC, RDMV |
| Pools | CAMP, ENGI, FILT, FORM, GROU, IMGP, LAYP, MACR, SFIL, MATX, PAGC, PAGE, SEQU, TCOD, TCSP, TIMP, VIEW, DMXP, WELT |
| Presets | PRE FF, PRE 00, PRE 01, PRE 02, PRE 03, PRE 04, PRE 05, PRE 06, PRE 07, PRE 08, PRE 09 |
| Playbacks | BUTT, PLAY, WING, REFF, EOFF |
| Other | AGEN, CITP, UHR-space, COLW, CFIL, CSEC, CBAR, EBAR, SINF, LAYO, EGRM, INFO, SMAR, STGE, TCDV, PMGE |
| System | CONS, STAT, HLPV, STAW, ENDP, PERF, SCRI, SOUN, DBUG |

## Additional measured routes and remaining subsystem work

| Exact menu item(s) | Actual subsystem required |
|---|---|
| RDM (RDMV) | Actual bounded typed device snapshot, filter/sort/selection and parameter/sensor presentation; no configured backend means unavailable, not fabricated zero discovered devices. No hardware discovery/write transport in this port. |
| Camera Pool (CAMP) | Actual sparse per-profile camera objects, real perspective recall and selected/fixed Stage linkage. Local pose Store/Copy/Move/Delete/Label and analytic factory perspectives; native orthographic/controller fields unavailable, known native viewpoint inspection is local and does not mutate the source camera. |
| Filters (FILT), Masks (SFIL), MAtricks (MATX) | Actual sparse per-profile masks and MAtricks, global filters; controlled filter attribute/layer grammar, actual Store/Update/At filtering with active values and preset links, Mask Follow evaluated on verified fixture/attribute facts. Unknown native rules and complex MAtricks remain non-executable; Reset and verified/authored Interleave ordered selection are implemented through the shared programmer, with other transforms guarded. |
| Forms (FORM) | Actual sparse source objects/ordered raw graph point metadata, seven guarded analytic approximations of verified stock identities, genuine editable local curves applied to the selected supported scalar effect, exact own-format segment persistence. Unknown native forms are not reconstructed from names. |
| Images (IMGP) | Actual sparse native class290/291 PNG objects, strict bounded 8-bit noninterlaced PNG decode with CRC and real pixels, explicit local PNG import, unlocked local Copy/Label/Delete and Lock/Unlock. Immutable native source identities. Local Layout Image reference and missing asset identity preserved; no vendor media bundled. |
| Layout Pool (LAYP), Layout View (LAYO) | Actual sparse 2D objects, shared fixture selection, geometry editing, pan/zoom, fixed/selected linked View and own persistence now implemented. Native 3.9.63.11 fixture-layout geometry and paired class237 Selected/Fixed1 link measured; unknown/missing native links explicitly unbound. Actual authored local Image object reference is independent; unknown native style/shape/old-version objects remain explicit partial/unavailable and cannot be overwritten. |
| Pages Exec (PAGE) | Actual sparse source page names/positions and real physical Fader/Button page selection from shared executor bank. Null pages remain absent; native page mutations not inferred. |
| Pages Channel (PAGC) | Independently controlled direct root103 class104 named positional pages: exact 30 raw refs per page, independent selection and authored logical Channel→ChannelFader assignment, native raw ref owner unresolved where not uniquely verified. No executor-page alias or invented native fader routing. |
| Timecode Pool (TCOD), Timecode Slots Pool (TCSP), Timecode View (TCDV) | Actual authorable local typed physical-executor events, explicit local Record/Go/Pause/Stop, eight local generator slots and read-only timeline; own persistence restores stopped. Native pool framing and sparse identity retained where verified; native event bodies, external LTC/MTC and MA session distribution unimplemented. Never play imported unknown events. |
| Universes (DMXP) | Actual unique occupied DMX addresses and fixture counts from shared patch; choosing a universe updates the monitor only. Native authored per-universe routing and licensing unverified, live protocol displayed separately, no sender activation. |
| Worlds (WELT) | Actual source slot inventory and decoded definitions, genuine Full and authored fixture-only/all-attribute scope in the integrated test candidate. Shared selection/edit/Store/Clear/Mask/Fixture/Channel/Sequence parameter/Stage/Layout paths enforce scope; exact end-to-end gates required before release. Unknown or attribute-restricted worlds remain guarded, not reconstructed. |
| Agenda (AGEN) | Actual local civil calendar, typed supported physical executor event Edit/Test/explicit schedule start; safe clock observation with no catch-up/replay. Own restore stopped. Unknown native schedule bodies retained inert; no arbitrary script/action reconstruction. |
| CITP Video Viewer (CITP), VPU Pixel Mapper View (PMGE) | Explicit selected decoded Image source or typed receive-only frame cache; genuine local preview/freshness/FPS and authored area/output geometry sampled from actual pixels. No claimed MSEX/VPU proprietary transport, hardware or physical DMX mapping. Runtime source disconnected on show load; native mapping unknown. |
| Color Picker (COLW) | Real permanent window using shared declared fixture color engine, HSB/Faders/Raw/Predefined and linked encoder turns. Vendor calibration/gel/Q/wheel mappings not inferred; unavailable modes explicitly refuse. |
| Command Filter (CFIL) | Real temporary/called/permanent filter state, actual attribute and layer controls, Store Filter and Select creates a validated local object; unsupported layer/operation semantics refused, previous programmer values preserved. |
| Command Section (CSEC) | Actual selected-executor cue strip, shared master, and local supported Go/Back/Off commands. Manual XFade/time controls still unavailable, explicitly identified; not the physical keyboard or Command Overlay. |
| Command Wing Bar (CBAR) | Implemented assigned physical faders/buttons 1–6 / 101–106 using shared hardware command/backend and exact native position identity. Native authored function controls remain unverified. |
| Encoder Bar (EBAR) | Implemented actual selected feature/layer/encoder values and shared encoder actions, linked permanent Color Picker and shared selection. Unsupported special controls explicitly refuse. |
| Masters (EGRM) | Genuine local Group Master on actual independent physical fader, Positive/Negative/Additive, Full/Zero, Locate noncurrent page, real intensity arbitration before grand master; native Group/Special target identities and raw controls preserved but source modes unavailable. Speed/Rate/Playback families display actual measured/native inventory; proprietary links and individual/bulk special-master runtime unavailable. |
| Smart (SMAR) | Actual selected fixture's declared feature/attribute/subattribute channel sets using shared calculator and Command Filter; mixed, ambiguous or unknown fixture mappings refused without mutation. Vendor symbols/type editing not replicated. |
| Desk Status (STAT) | Implemented actual local process memory/disk/CPU and shared executor/output status. Proprietary MA network/session hardware counters not fabricated. |
| Help (HLPV) | Original project-written local command reference, searchable/navigation/history, contextual Help keyword and own View persistence; no proprietary manual or assets bundled. |
| Message Center (STAW) | Implemented bounded runtime command/result journal, selectable detail and per-window filters. No fabricated native network messages. |
| Network Dimmer (ENDP) | Actual typed hierarchy/status/error/property/consumption presentation from authorized snapshots, honest no configured/disconnected backend; hardware/network commands explicitly unavailable. |
| Performance (PERF), System Monitor (DBUG) | Implemented measured app frame/tick timings, local process sample and timestamped shared diagnostic journal; Pause is view-local. Not a replica of unavailable MA hardware telemetry. |
| Plugins (SCRI) | Measured locked LUA factory identity or actual sparse native plugin metadata. Explicit local bounded inert Lua text import, copy/delete/select, own persistence. No isolated Lua/MA runtime; no imported or local code is automatically executed. |
| Sound Input (SOUN) | Explicit chosen local PCM WAV source, actual bounded sample analysis, gain/fade/RMS/spectrum/learned or measured tempo, real Start/Stop. No microphone, speaker playback, hardware/session input transport, automatic file access or fake signal. |

Each route needs verified native identity (where applicable),
real data and interaction, responsive common rendering/hit geometry,
own-format and View persistence, independent fresh-profile/multi-host tests,
and native import tests on synthetic independent layouts. Unknown or corrupt
future encodings cannot honestly be guaranteed by a catalogue of one version.

## Verified physical executor records and stored window data

Controlled original MA2 3.9.63.11 data established the distinct physical
namespaces 1–30, 101–130 and 201–220, the 220-entry positional page,
source sequence references, separate sparse named pages, and the difference
between removed null positions and present unassigned records. The same
full record framing was independently corroborated in 3.9.60.38. The port
retains actual sparse page presence, all source target identities, unresolved
occupied records, and high page numbers without aliasing the three banks.
Own Save/Load preserves this metadata. Ambiguous source formats retain the
conservative button-only fallback, not invented assignments. Local supported
button/fader semantics are labeled as local; native authored function,
priority, control/timing settings and other assigned object classes are not
inferred. Unknown physical positions are retained as source metadata only,
not actionable slots. Page/Executor command syntax is still the port's
integer convention; dotted native command syntax is not claimed.

For verified native Widget framing the four stored raw Data words are
retained in View persistence. Only measured SINF link modes are applied:
Selected, Not Linked and Current Cue. Controlled fixed pool/cue Info widgets
have identical values, so the fixed object target remains an explicit
unresolved link rather than selecting a different object or faking notes.
Unverified old-version options stay opaque. Window creation and native
route availability are not evidence of full proprietary device semantics.

## External display geometry

Original controlled Extern 1/2 screens had a 15x10 grid in both windowed and
maximized mode. The serialized layout holds integer occupied cell rectangles
but no independently verified original author canvas size. For arbitrary
profiles the port keeps each raw rectangle and uses a profile-wide virtual
minimum of the controlled baseline and all occupied extents; this is a geometry
notice, not an unsupported-window-content diagnostic. Explicit independently
known source sizes may be supplied per external screen. A malformed display
must not discard other valid physical screens in the same View.

## Integrated Stage6 candidate status

All 67 exact observed Widget IDs now have distinct native and manual creation
routes in the local development checkpoint, and all remaining families above
use independent actual models or clearly labelled unavailable hardware/source
semantics. The exact integrated build and real X11 catalog/interaction gates
are still in progress at the time of this source checkpoint, so this is not a
release, a pixel-identical claim, or certification of original hardware.

Per-window presentation now persists in version 9 of the local View store,
retaining old versions and verified/opaque native settings; live external
provider identities, media frames, waveforms, device telemetry, editor drafts
and transport state are not persisted in Views. The local show format
contains checked Stage6 object sections, source provenance and sparse holes;
load/new resets runtime providers and Agenda/Timecode to stopped. Native
changes outside the existing native writer's verified scope refuse native
Save rather than silently destroying source data; independent local Save is
explicit. Actual original-author canvas size on ambiguous external profiles,
undecoded native event/assignment bodies, proprietary hardware/network
services, and unsupported future IDs remain explicit limitations.
