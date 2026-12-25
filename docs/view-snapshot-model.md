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

The model is deliberately in-memory; persistent user-profile/show view
serialization and view-page support are separate work. Thumbnail images are
not synthesized; render the stored layout if/when the UI supports thumbnails.
