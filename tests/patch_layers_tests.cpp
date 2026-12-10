// §A6: the Patch & Fixture Schedule's bottom bar and its layer model.
//
// Two things can go wrong here and neither shows in a screenshot: a bar whose buttons are painted at one
// place and hit-tested at another, and a layer operation that changes the picture without changing the
// model (or claims success while doing nothing). Every case asserts one of those, never "it ran".
#include "gma2port/patch_layers.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
  if (!condition) {
    std::printf("FAIL: %s\n", what);
    ++failures;
  }
}

} // namespace

int main() {
  // The seven buttons §A6 lists, in order. A renamed or missing label means the bar is a different set
  // of controls than the one the spec describes.
  {
    const char* want[] = {"Add Layer", "Delete Layer", "Cut Layer",   "Copy Layer",
                          "Paste Layer", "Export Layer", "Diagnostic"};
    check(gma2port::kPatchBarCount == 7, "the layer bar has the seven documented buttons");
    for (std::size_t i = 0; i < gma2port::kPatchBarCount; ++i)
      check(std::strcmp(gma2port::patch_bar_label(gma2port::patch_bar_button(i)), want[i]) == 0,
            "each bar button reports its documented label in order");
  }
  // Distinct, non-overlapping rectangles; the centre of each resolves back to itself.
  {
    const int bx = 40, by = 500, bw = 900;
    std::set<std::string> seen;
    for (std::size_t i = 0; i < gma2port::kPatchBarCount; ++i) {
      const auto r = gma2port::patch_bar_rect(bx, by, bw, i);
      check(r.w > 0 && r.h > 0, "every bar button has a non-empty rect on a wide bar");
      check(r.x >= bx && r.x + r.w <= bx + bw, "every bar button lies inside the bar");
      seen.insert(std::to_string(r.x) + "," + std::to_string(r.y) + "," + std::to_string(r.w));
      const int hit = gma2port::patch_bar_at(bx, by, bw, r.x + r.w / 2, r.y + r.h / 2);
      check(hit == static_cast<int>(i), "the centre of each bar button resolves to itself");
    }
    check(seen.size() == gma2port::kPatchBarCount, "all seven bar rects are distinct");
    check(gma2port::patch_bar_at(bx, by, bw, bx + 10, by - 2) == -1, "above the bar is not a button");
  }
  // A bar too narrow for all its buttons gives the FIRST button what room there is and reports the rest
  // as empty -- never a rect outside the window. An own-test mistake is recorded here: I first asserted
  // that NO button was reachable at 40px, and the code said otherwise. The code is right: a clipped
  // first button is still a button the operator can see and press; the ones past the edge are not.
  {
    const auto first = gma2port::patch_bar_rect(0, 0, 40, 0);
    check(first.w == 40, "a narrow bar clips the first button to the room there is");
    for (std::size_t i = 1; i < gma2port::kPatchBarCount; ++i) {
      const auto r = gma2port::patch_bar_rect(0, 0, 40, i);
      check(r.w == 0, "no later button is given a rect outside a narrow bar");
    }
    check(gma2port::patch_bar_at(0, 0, 40, 5, 5) == 0, "the clipped first button is still pressable");
    check(gma2port::patch_bar_at(0, 0, 40, 150, 5) == -1,
          "a point past a narrow bar is not a button");
  }
  // A flat patch table becomes ONE layer holding every fixture: the honest reading of a show that
  // carries no decodable layer structure.
  {
    auto layers = gma2port::patch_layers_from({1, 2, 3, 4});
    check(layers.layers.size() == 1, "a flat patch yields exactly one layer");
    check(layers.layers[0].fixtures == std::vector<int>({1, 2, 3, 4}),
          "the default layer holds every patched fixture, in patch order");
    check(layers.active == 0, "the default layer is the active one");
    const auto empty = gma2port::patch_layers_from({});
    check(empty.layers.size() == 1, "an empty patch still yields one (empty) layer to select");
  }
  // Add Layer: creates and SELECTS a new empty layer, so the next operation targets it.
  {
    auto layers = gma2port::patch_layers_from({1, 2});
    std::string why;
    check(gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::AddLayer, why),
          "Add Layer reports a change");
    check(layers.layers.size() == 2, "Add Layer appends a layer");
    check(layers.active == 1, "the new layer becomes active");
    check(layers.layers[1].fixtures.empty(), "the new layer starts empty, not a copy of another");
    check(!why.empty(), "Add Layer says what it did");
  }
  // Delete Layer refuses on the last layer -- deleting it would leave the bar with no target.
  {
    auto layers = gma2port::patch_layers_from({1});
    std::string why;
    check(!gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::DeleteLayer, why),
          "Delete Layer refuses when only one layer remains");
    check(layers.layers.size() == 1, "the refusal did not remove the last layer");
    check(why.find("at least one") != std::string::npos, "the refusal states the reason");
  }
  // Cut empties its source; Copy leaves it. A Cut that behaved like a Copy would leave two layers
  // claiming the same fixtures.
  {
    auto layers = gma2port::patch_layers_from({5, 6, 7});
    std::string why;
    check(gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::CopyLayer, why),
          "Copy Layer succeeds");
    check(layers.layers[0].fixtures.size() == 3, "Copy Layer does not empty the source");
    check(gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::CutLayer, why),
          "Cut Layer succeeds");
    check(layers.layers[0].fixtures.empty(), "Cut Layer EMPTIES the source layer");
    check(layers.clipboard == std::vector<int>({5, 6, 7}), "Cut Layer keeps what it took");
  }
  // Paste into the active layer, and Paste with an empty clipboard refuses with a reason.
  {
    auto layers = gma2port::patch_layers_from({1, 2});
    std::string why;
    check(!gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::PasteLayer, why),
          "Paste with an empty clipboard refuses");
    check(why.find("empty") != std::string::npos, "the Paste refusal states the reason");
    check(gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::CopyLayer, why), "copy");
    check(gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::AddLayer, why), "add");
    check(gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::PasteLayer, why),
          "Paste into the new layer succeeds");
    check(layers.layers[1].fixtures == std::vector<int>({1, 2}),
          "the paste landed in the ACTIVE layer with the copied fixtures");
    // Pasting the same list twice must not duplicate: a layer listing fixture 1 twice would be a rig
    // with two of the same fixture.
    check(gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::PasteLayer, why), "paste2");
    check(layers.layers[1].fixtures == std::vector<int>({1, 2}),
          "pasting the same fixtures again does not duplicate them");
  }
  // The two buttons with no backend refuse BY NAME and change nothing.
  {
    auto layers = gma2port::patch_layers_from({1});
    const auto before = layers.layers[0].fixtures;
    std::string why;
    check(!gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::ExportLayer, why),
          "Export Layer reports no change");
    check(why.find("not implemented") != std::string::npos, "Export Layer names the reason");
    check(!gma2port::patch_layers_apply(layers, gma2port::PatchBarButton::Diagnostic, why),
          "Diagnostic reports no change");
    check(layers.layers[0].fixtures == before, "a refused button changed nothing");
  }
  // The Layers column geometry: rows resolvable, and a point outside the column is not a layer.
  {
    const auto lay = gma2port::patch_layer_layout(10, 100, 500, 300);
    check(lay.w > 0 && lay.max_rows > 0, "the Layers column has room for rows");
    const int first = gma2port::patch_layer_at(lay, 3, lay.x + 4, lay.rows_top + 2);
    check(first == 0, "the first layer row resolves to layer 0");
    check(gma2port::patch_layer_at(lay, 3, lay.x + lay.w + 5, lay.rows_top + 2) == -1,
          "a point right of the column is not a layer");
    check(gma2port::patch_layer_at(lay, 1, lay.x + 4, lay.rows_top + lay.row_h * 2 + 2) == -1,
          "a row past the last layer resolves to nothing");
  }

  if (failures == 0)
    std::printf("ok: the layer bar has seven hit-tested buttons and its Cut/Copy/Paste change the "
                "model, not just the picture\n");
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
