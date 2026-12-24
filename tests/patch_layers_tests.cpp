#include <algorithm>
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

  // ---- §A6: the FIXTURES bar acts on the SELECTION --------------------------------------------
  // "Для Fixtures соответствующие операции должны относиться к выбранным приборам." Four things can
  // go wrong and none of them shows in a screenshot: acting on every fixture instead of the selection,
  // a Copy that unpatches (a Cut in disguise), a Paste that claims success while doing nothing, and a
  // button painted where it is not hit-tested.
  {
    using gma2port::PatchFixtureButton;
    const char* want[] = {"Delete Fixture", "Cut Fixture", "Copy Fixture", "Paste Fixture"};
    check(gma2port::kPatchFixtureBarCount == 4, "the fixture bar has the four corresponding operations");
    for (std::size_t i = 0; i < gma2port::kPatchFixtureBarCount; ++i)
      check(std::strcmp(gma2port::patch_fixture_button_label(gma2port::patch_fixture_button(i)),
                        want[i]) == 0,
            "each fixture button reports its label in order");

    // Geometry: centre of each resolves to itself, and the rects are distinct.
    const int bx = 40, by = 500, bw = 900;
    std::set<std::string> seen;
    for (std::size_t i = 0; i < gma2port::kPatchFixtureBarCount; ++i) {
      const auto r = gma2port::patch_fixture_rect(bx, by, bw, i);
      check(r.w > 0 && r.h > 0, "every fixture button has a non-empty rect");
      seen.insert(std::to_string(r.x) + "," + std::to_string(r.w));
      check(gma2port::patch_fixture_at(bx, by, bw, r.x + r.w / 2, r.y + r.h / 2) ==
                static_cast<int>(i),
            "the centre of each fixture button resolves to itself");
    }
    check(seen.size() == gma2port::kPatchFixtureBarCount, "all four fixture rects are distinct");
    check(gma2port::patch_fixture_at(bx, by, bw, bx + 5, by - 1) == -1,
          "above the fixture bar is not a button");

    // An EMPTY selection is refused by name, not quietly applied to the whole patch.
    {
      gma2port::PatchFixtureClipboard clip;
      int removed_calls = 0;
      const auto res = gma2port::patch_fixtures_apply(
          {}, PatchFixtureButton::Delete, clip, [&](const std::vector<int>&) {
            ++removed_calls;
            return std::pair{true, std::string("removed")};
          });
      check(!res.ok, "a fixture operation on an empty selection refuses");
      check(removed_calls == 0, "an empty selection unpatched nothing");
      check(res.reason.find("nothing selected") != std::string::npos,
            "the refusal names the selection as the reason");
    }

    // Copy must NOT unpatch -- that would be a Cut.
    {
      gma2port::PatchFixtureClipboard clip;
      int removed_calls = 0;
      const auto res = gma2port::patch_fixtures_apply(
          {1, 2}, PatchFixtureButton::Copy, clip, [&](const std::vector<int>&) {
            ++removed_calls;
            return std::pair{true, std::string("removed")};
          });
      check(res.ok, "Copy succeeds on a selection");
      check(removed_calls == 0, "Copy unpatched nothing");
      check(clip.fixtures == std::vector<int>({1, 2}), "Copy keeps the selection on the clipboard");
      check(!clip.is_cut, "Copy is not marked as a cut");
    }

    // Delete validates the entire selection before committing.
    {
      gma2port::PatchFixtureClipboard clip;
      std::vector<int> gone;
      const auto apply = [&](const std::vector<int>& ids) {
        if (std::find(ids.begin(), ids.end(), 99) != ids.end())
          return std::pair{false, std::string("fixture 99 not patched")};
        gone = ids;
        return std::pair{true, std::string("removed")};
      };
      const auto refused = gma2port::patch_fixtures_apply({1, 2, 99}, PatchFixtureButton::Delete, clip, apply);
      check(!refused.ok && gone.empty() && refused.removed.empty() &&
            refused.refused.size() == 3, "Delete refuses the whole selection");
      const auto accepted = gma2port::patch_fixtures_apply({1, 2}, PatchFixtureButton::Delete, clip, apply);
      check(accepted.ok && gone == std::vector<int>({1, 2}), "Delete commits one complete batch");
    }

    // Cut cannot discard full patch records into a number-only clipboard.
    {
      gma2port::PatchFixtureClipboard clip;
      clip.fixtures = {99};
      clip.is_cut = false;
      int calls = 0;
      const auto res = gma2port::patch_fixtures_apply(
          {7, 8}, PatchFixtureButton::Cut, clip, [&](const std::vector<int>&) {
              ++calls; return std::pair{true, std::string("removed")};
          });
      check(!res.ok && calls == 0, "Cut refuses before unpatching anything");
      check(clip.fixtures == std::vector<int>({99}) && !clip.is_cut, "Cut refusal preserves clipboard");
    }

    // Paste with no duplicate-patch operation REFUSES rather than silently renumbering real fixtures.
    {
      gma2port::PatchFixtureClipboard clip;
      clip.fixtures = {3, 4};
      int removed_calls = 0;
      const auto res = gma2port::patch_fixtures_apply(
          {1}, PatchFixtureButton::Paste, clip, [&](const std::vector<int>&) {
            ++removed_calls;
            return std::pair{true, std::string("removed")};
          });
      check(!res.ok, "Paste refuses instead of claiming a change it cannot make");
      check(removed_calls == 0, "Paste unpatched nothing");
      check(res.reason.find("duplicate-patch") != std::string::npos,
            "the Paste refusal names what is missing");
      // An EMPTY clipboard refuses too, and for a different reason.
      gma2port::PatchFixtureClipboard empty;
      const auto res2 = gma2port::patch_fixtures_apply(
          {1}, PatchFixtureButton::Paste, empty, [](const std::vector<int>&) { return std::pair{true, std::string("removed")}; });
      check(!res2.ok && res2.reason.find("empty") != std::string::npos,
            "Paste on an empty clipboard refuses with its own reason");
    }
  }

  // §B3: "Различай полноценный Patch & Fixture Schedule и Patch only (Live). Live позволяет
  // изменять допустимые свойства без перестройки всей структуры шоу." The distinction must live in the
  // MODEL, not in a caption: Live refuses every structural button and Full allows them.
  {
    check(gma2port::kPatchBarCount == 7, "the layer bar still has seven buttons to gate");
    for (std::size_t i = 0; i < gma2port::kPatchBarCount; ++i) {
      const auto b = gma2port::patch_bar_button(i);
      check(!gma2port::patch_bar_allowed(gma2port::PatchMode::Live, b),
            "every layer-bar button is refused in Patch only (Live)");
      check(gma2port::patch_bar_allowed(gma2port::PatchMode::Full, b),
            "every layer-bar button is allowed in Patch & Fixture Schedule");
    }
    // A mode whose two values print the same is a mode nobody can read off the screen.
    check(std::strcmp(gma2port::patch_mode_name(gma2port::PatchMode::Full),
                      gma2port::patch_mode_name(gma2port::PatchMode::Live)) != 0,
          "the two patch modes have different names");

    // The Fixtures bar is the discriminating case. Copy/Paste touch only the clipboard, so they are
    // NOT structural and must survive into Live; refusing them too would be an over-refusal that makes
    // Live useless rather than safe. Delete/Cut unpatch real fixtures and must not.
    check(gma2port::patch_fixture_allowed(gma2port::PatchMode::Live,
                                         gma2port::PatchFixtureButton::Copy),
          "Copy stays available in Live (it changes no show structure)");
    check(gma2port::patch_fixture_allowed(gma2port::PatchMode::Live,
                                         gma2port::PatchFixtureButton::Paste),
          "Paste stays available in Live (it changes no show structure)");
    check(!gma2port::patch_fixture_allowed(gma2port::PatchMode::Live,
                                          gma2port::PatchFixtureButton::Delete),
          "Delete is refused in Live (it unpatches real fixtures)");
    check(!gma2port::patch_fixture_allowed(gma2port::PatchMode::Live,
                                          gma2port::PatchFixtureButton::Cut),
          "Cut is refused in Live (it unpatches real fixtures)");
    check(gma2port::patch_fixture_allowed(gma2port::PatchMode::Full,
                                         gma2port::PatchFixtureButton::Delete),
          "Delete is allowed in Patch & Fixture Schedule");
  }

  if (failures == 0)
    std::printf("ok: the layer bar has seven hit-tested buttons and its Cut/Copy/Paste change the "
                "model, not just the picture\n");
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
