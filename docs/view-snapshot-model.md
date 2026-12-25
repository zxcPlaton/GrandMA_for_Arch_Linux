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
The header is now **format 3**, including one `stage_3d` flag on each stored
screen and an optional 36×20 RGB565 preview captured from the actual workspace
before the Store dialog opens. The pixels are only for the button: recall restores
the saved working windows, not a screenshot. Format 2 is read without a thumbnail;
format 1 also keeps its original Plan default. The profile filename is stable.
Named own-format shows use per-show scopes under the same configuration folder. Unknown format versions and invalid booleans
are refused without partially replacing the model.

Each active screen keeps independent Stage mode, camera and gesture/display
settings in memory. A stored View snapshot persists only Stage's 3D/Plan mode
alongside window types and geometry, not camera orbit/pan/zoom, Decor or Plan
fit settings. Recall rebuilds a fresh fit camera for a saved 3D view and
respects the simulation-only output guard. Multiple Stage windows on the
same screen currently share that screen's viewport. Plan on an independent
show without imported native geometry reports that distinction instead of
pretending its unsaved file was unreadable.

View pages and complete window-specific option serialization remain separate work.
Store defaults to the next free View name. Typing in the selected name field replaces
the suggestion. Double Assign and the same view button rename the existing View.

## Native show profile import

For the guarded grandMA2 `.show.gz` reader, see [native profile import](native-view-import.md). A native load starts from its selected embedded profile and View Button page, not the anonymous desk profile. `Save As` to an own-format `.show` stores the ViewStore in that show's named local scope, permitting recall after reopening. The old six-cell v1/v2/v3 local profile format is retained; the new build also understands explicitly unsupported imported rectangles and the View Pool type. Older executables may decline a file containing these new enum values rather than silently substituting another window.
