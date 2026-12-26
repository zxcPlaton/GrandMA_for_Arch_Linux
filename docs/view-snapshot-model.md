# Native view snapshot model

The independent header-only `gma2port::ViewStore<WindowT, PoolT, Cells, Screens=8>`
is a value model for the official grandMA2 3.9 Store View workflow. See
https://help2.malighting.com/grandMA2/en/help/key_ws_work_with_views.html
and the Quick Start Guide section 03. It has no GUI, show I/O, network, or vendor
dependency. The owning UI chooses window/pool enums and stable numbered screen
keys (1..Screens); it may choose six numbered screens or include its own
additional workspaces. Button slots are one-based 1..10 per screen.

Integration:
- Capture a `Store::Arrangement` for every selected screen: copy the stable
  `windows` and per-cell `pools`, set `focus` (or `Store::kNoFocus`),
  create each `frames[i]` with `ViewFrame::capture(frame,area)`.
  Frames are normalized to the old workspace area, and empty frames stay empty.
- `Store::ScreenSet` is a map of selected numbered screens to arrangements.
  For Store→V1 call `store_button(screen,1,name,screens)` (returns optional
  new pool ID). Occupied buttons refuse until the caller requests replacement;
  this creates a new pool ID and leaves the old view in the pool. To explicitly
  overwrite an existing shared view, use `store_view(id,name,screens,true)`.
- `recall_button(screen,slot)` returns a view or null. Copy each saved screen's
  arrangement into that screen only; leave other screens unchanged. Convert
  each normalized frame with `project(current_area)` and pass it through the
  existing WindowLayout geometry containment. No programmer/cue/patch state
  should be changed. The UI can redraw focus and pool state independently.
- `create_view(name,screens)` allocates the next free pool position;
  `store_view(id,name,screens)` writes a chosen empty position;
  `assign_button(screen,slot,id)` references an existing pool view.
  `rename_view` changes the shared view name without changing its layout.
- `unassign_button` removes only the assignment. `delete_view` removes the
  shared pool object and every referencing button. `clear` resets the store.
  Invalid input leaves the model unchanged. Existing views remain independent
  of subsequent edits because snapshots own their values.

The desk serializes snapshots and button references transactionally in the
user-profile file `gma2port/views-v1.txt` under `XDG_CONFIG_HOME` (or `~/.config`).
The header is now **format 4**, including per-screen Stage mode, scenery,
wireframe and optional validated camera, and per-cell pool grid shape. The
optional 36×20 RGB565 preview captured from the actual workspace before the
Store dialog opens remains separate from the arrangement. Native imported
button views render previews from their projected layout and loaded show data,
not a recovered vendor bitmap. Recall restores the working windows, not a
screenshot. Formats 1–3 remain readable: absent fields have compatible
defaults, and the previous shorter cell count is accepted. Format 2 has no
thumbnail; format 1 keeps its original Plan default. The profile filename is
stable. Named own-format shows use per-show scopes under the same configuration
folder. Unknown format versions and invalid fields are refused without
partially replacing the model.

Each active screen keeps independent Stage mode, camera and gesture/display
settings. The new snapshot persists supported camera and visibility state
in addition to window types, geometry and pool grid. Missing camera in a
legacy own-format view retains the previous fresh-fit behavior. Multiple Stage
windows on the same screen currently share that screen's viewport; individual
native camera overrides are not decoded. All paths respect the simulation-only
output guard.

View pages and complete window-specific option serialization remain separate work.
Store defaults to the next free View name. Typing in the selected name field replaces
the suggestion. Double Assign and the same view button rename the existing View.

## Native show profile import

For the guarded grandMA2 `.show.gz` reader, see [native profile import](native-view-import.md). A native load starts from its selected embedded profile and View Button page, not the anonymous desk profile. `Save As` to an own-format `.show` stores the ViewStore in that show's named local scope, permitting recall after reopening. The old six-cell v1/v2/v3 local profile files remain readable; version 4 accommodates the confirmed internal layout capacity, unsupported rectangles, pool grids and Stage state. Older executables may decline a file containing these new enum values rather than silently substituting another window.

The active working arrangement is a separate `working-v1.txt` sidecar in the
same scope as `views-v1.txt`. Its single reserved record carries the six screen
arrangements and the known current View Button page; it is never imported as
a normal View Pool entry. Fresh anonymous profiles and named shows without a
sidecar start from the measured empty factory workspace. A user-created working
window survives normal restarts without a named Store View; Backup New with
Keep Profiles captures the working arrangement and stored Views for the new
show, while Clear Profiles resets only the new scope. Native Load is
source-authoritative: explicitly empty displays are restored as empty, absent
displays retain the factory arrangement, and failed/Skip profile import cannot
inherit another show's windows. Save As to an independent show captures both
the working arrangement and the imported named Views.
