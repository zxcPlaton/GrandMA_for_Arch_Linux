#pragma once
// §A6: the Patch & Fixture Schedule's bottom button bar.
//
// The spec lays the interface out as: Layers on the left, the selected layer's Fixtures on the right,
// specialised sections further right, and a BOTTOM BAR whose buttons depend on which table is active.
// For the Layers table it names seven buttons:
//
//   Add Layer, Delete Layer, Cut Layer, Copy Layer, Paste Layer, Export Layer, Diagnostic
//
// and says that for Fixtures "соответствующие операции должны относиться к выбранным приборам". It also
// says not to invent a separate right-click menu on the Patch title, which this port never had.
//
// The bar is modelled here rather than drawn inline for the reason this project keeps rediscovering: a
// control painted by one expression and hit-tested by another drifts, and then a press lands on a box
// nobody drew.
//
// HONESTY: this port does not decode named LAYERS from the show file. It therefore holds exactly one
// layer, named "Default", containing every patched fixture -- which is what the show's flat patch table
// really is. Add Layer creates a second empty layer, so the operator can see the mechanism work; the
// other buttons refuse by name where they have no backend, per "не имитируй её выполнение".
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace gma2port {

enum class PatchBarButton {
    AddLayer,
    DeleteLayer,
    CutLayer,
    CopyLayer,
    PasteLayer,
    ExportLayer,
    Diagnostic,
};

constexpr std::size_t kPatchBarCount = 7;

const char* patch_bar_label(PatchBarButton button);
PatchBarButton patch_bar_button(std::size_t index);

constexpr int kPatchBarHeight = 22;

struct PatchBarRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

// One button's rectangle along the bottom bar, in window-local coordinates. A button that does not fit
// yields an EMPTY rect (w == 0) so neither the renderer nor the hit test can place one outside the
// window.
PatchBarRect patch_bar_rect(int bar_x, int bar_y, int bar_w, std::size_t index);

// Which bar button is under (px, py), or -1.
int patch_bar_at(int bar_x, int bar_y, int bar_w, int px, int py);

// ---- the FIXTURES bar -------------------------------------------------------------------------
//
// §A6: "Для Fixtures соответствующие операции должны относиться к выбранным приборам."
//
// The spec lists button NAMES for the Layers table and only says "the corresponding operations" for
// Fixtures. So this bar carries exactly the layer operations that HAVE a fixture meaning -- Delete,
// Cut, Copy, Paste -- and not Add/Export/Diagnostic, which correspond to nothing about a fixture.
// Inventing fixture-specific names the spec never gives is what this port refuses to do.
//
// Every one of them acts on the SELECTION, never on "all fixtures", because that is the sentence the
// spec actually wrote.
enum class PatchFixtureButton { Delete, Cut, Copy, Paste };
constexpr std::size_t kPatchFixtureBarCount = 4;

const char* patch_fixture_button_label(PatchFixtureButton button);
PatchFixtureButton patch_fixture_button(std::size_t index);
PatchBarRect patch_fixture_rect(int bar_x, int bar_y, int bar_w, std::size_t index);
int patch_fixture_at(int bar_x, int bar_y, int bar_w, int px, int py);

// A fixture clipboard, separate from the layer clipboard: one holds fixture numbers, the other holds a
// layer's members. Sharing one would let a Cut on the Layers table paste into the Fixtures table.
struct PatchFixtureClipboard {
    std::vector<int> fixtures;
    bool is_cut = false;
};

// Applies a Fixtures-bar button to `selection`, the programmer's currently selected fixtures.
//
// `remove` is called for each fixture the operation must unpatch. It is a callback rather than a
// PatchTable& so this model stays testable without a console, and so the ONE place that owns the patch
// table remains the caller. Delete and Cut call it; Copy and Paste never do -- a Copy that unpatched
// would be a Cut.
struct PatchFixtureApply {
    std::vector<int> removed;
    std::vector<int> refused; // selected fixtures the patch table did not have
    bool ok = false;
    std::string reason;
};
PatchFixtureApply patch_fixtures_apply(const std::vector<int>& selection, PatchFixtureButton button,
                                       PatchFixtureClipboard& clipboard,
                                       const std::function<bool(int)>& remove);

// ---- the layer model -------------------------------------------------------------------------

// One layer. A layer is a named set of fixture numbers; the port's only real layer is built from the
// patch table, so its members are actual fixtures rather than invented ids.
struct PatchLayer {
    std::string name;
    std::vector<int> fixtures;
};

// The Layers table state. `active` is an index into `layers` and is always valid because
// `patch_layers_reset` leaves at least one layer.
struct PatchLayers {
    std::vector<PatchLayer> layers;
    std::size_t active = 0;
    // The Cut/Copy clipboard: the fixture list taken from a layer, or empty. Paste appends it to the
    // active layer, which is what the desk's layer clipboard does.
    std::vector<int> clipboard;
    bool clipboard_is_cut = false;
};

// Builds the default state: one layer holding every fixture the patch table carries, in patch order.
// An empty patch yields one EMPTY layer, not zero layers, so the Layers column always has a row to
// select and the bar always has a target.
PatchLayers patch_layers_from(const std::vector<int>& fixture_numbers);

// Applies one bar button and reports what happened. Returns true when the state changed. `reason`
// receives a sentence for the operator either way -- a button that silently does nothing is what the
// spec rejects.
bool patch_layers_apply(PatchLayers& layers, PatchBarButton button, std::string& reason);

// Geometry of the Layers column, drawn left of the fixture table.
struct PatchLayerLayout {
    int x = 0;
    int y = 0;
    int w = 0;
    int row_h = 13;
    int rows_top = 0;
    int max_rows = 0;
};

PatchLayerLayout patch_layer_layout(int panel_x, int panel_y, int panel_w, int panel_h);

// Row index of the layer under (px, py), or -1.
int patch_layer_at(const PatchLayerLayout& layout, std::size_t layer_count, int px, int py);

// ---- §B3: Patch only (Live) ------------------------------------------------------------------
//
// "Различай полноценный Patch & Fixture Schedule и Patch only (Live). Live позволяет изменять
// допустимые свойства без перестройки всей структуры шоу."
//
// So Live is NOT a second patch table. It is the same table with the STRUCTURAL operations removed: no
// Add/Delete/Cut/Copy/Paste of layers or fixtures, because those rebuild the show's structure. What Live
// keeps is editing a fixture's own properties -- address, type, inversion -- which changes what a light
// does without changing what the show is made of.
//
// The split is a property of the MODE, expressed once and asked by both the renderer and the click
// handler, so a bar cannot draw a button the mode refuses.
enum class PatchMode { Full, Live };
const char* patch_mode_name(PatchMode m);

// True when this bar button is allowed in `mode`. In Live every structural button is refused; in Full
// every button is allowed to try (the ones without a backend then refuse by name, which is a different
// and honest answer).
bool patch_bar_allowed(PatchMode mode, PatchBarButton button);

// Same rule for the Fixtures bar.
bool patch_fixture_allowed(PatchMode mode, PatchFixtureButton button);

} // namespace gma2port
