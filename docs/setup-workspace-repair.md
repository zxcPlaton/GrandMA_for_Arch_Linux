# Setup workspace: new-show entrypoint repair

Baseline f6ba797 used two incompatible UI paths. The Setup hardware key appended
text to the command line; the typed command only changed a legacy view flag that
the actual shared console renderer ignored. The default Setup cell was the fifth
cell, outside the three rendered cells. Opening a visible Setup window and pressing
Patch & Fixture Schedule then set the same tree page, not a fixture editor.

The shared console renderer now paints Setup onto the existing workspace area
as a modal view, without changing its underlying windows or frames. Clicking
the virtual Setup key dispatches Setup directly and preserves unfinished text.
Setup Home and the top Setup key return to the tree; X, Esc, or Setup Off
close the overlay. Patch & Fixture Schedule and Patch only (Live) open the
actual patch table; the Fixture Types button lists supported built-in profiles
and existing show definitions (read-only).

The supported independent-fixture subset uses the existing checked Patch command.
Add Fixture (command) prefills one suggested unused fixture number and the
current universe; the operator enters start address and optionally `Type DIMMER`,
`RGB`, `RGBW`, `WASH` or `SPOT`, then presses Please. The type/address/universe
columns prefill the same command for existing fixtures. Pending commands are
not overwritten by an editor action. A successful Patch updates the layer
membership immediately and a successful Load refreshes the projection.
Live refuses structural additions/type edits. Layer addition and deleting empty
layers are session-side operations; full layer transfers are refused here
rather than losing patch records. Fixture deletion uses the existing validated
transactional unpatch path. The full vendor fixture library, multi-fixture
wizard, arbitrary fixture types, persistent named layers, and original EditSetup
Yes/No deferred commit / show-upload protocol are not reconstructed here.
Existing independent Patch edits apply immediately; closing Setup is not
a vendor upload transaction. Other unavailable Setup panels report refusal.

Primary evidence:
- [Adding fixtures to the show, MA2 3.9](https://help2.malighting.com/grandMA2/en/help/key_patch_add_fixtures.html)
- [Working with Layers](https://help2.malighting.com/grandMA2/en/help/key_patch_layers.html)

Targeted tests: session-dispatch and console-layout executables pass; the
actual renderer displays the workspace overlay and preserves underlying windows.
Live synthetic X11 `gma2-port --new`, with no lighting output configured,
verified pending command retained, direct Setup click, Schedule navigation,
Add Fixture via the command field, patch address change, Fixture Types, close,
Store Cue and Save. The saved independent show contained the edited patch
at universe 1 address 12. This is native product-entrypoint behavior, not
an original onPC runtime comparison or real-console verification.
