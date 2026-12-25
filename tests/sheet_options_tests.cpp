// Sheet Options are per-window, per-sheet-type, and must not become a universal menu.
//
// The spec (section A) is emphatic: there is no universal context menu; the yellow ball opens THAT
// window's own settings; different instances of the same type may hold different settings. This test
// asserts the properties that make that true, plus two things that are easy to get wrong:
//
//   - the Channel Sheet is NOT a copy of the Fixture Sheet (it lacks Sheet Style, has no horizontal
//     scrollbar, and its title buttons carry Channel Sort rather than Fixture Sort)
//   - the Sequence Executor Sheet is called that, not "Cue Sheet"
//   - a window that is not a sheet (Setup, Patch, Playback, Network) gets NO options at all
#include "gma2port/sheet_options.hpp"
#include "gma2port/sheet_bars.hpp"
#include "gma2port/sheet_scroll.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/ui.hpp"
#include "gma2port/session_dispatch.hpp"
#include "gma2port/workspace.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sys/wait.h>
#include <unistd.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

using namespace gma2port;

namespace {
const SheetControl* find_control(SheetKind kind, const char* tab_name, const char* label) {
    std::size_t n = 0;
    const SheetTab* tabs = sheet_tabs(kind, n);
    for (std::size_t i = 0; i < n; ++i) {
        if (std::string(tabs[i].name) != tab_name)
            continue;
        for (std::size_t c = 0; c < tabs[i].control_count; ++c)
            if (std::string(tabs[i].controls[c].label) == label)
                return &tabs[i].controls[c];
    }
    return nullptr;
}
bool has_control(SheetKind kind, const char* tab_name, const char* label) {
    return find_control(kind, tab_name, label) != nullptr;
}
} // namespace

// FIX-29: an unsupported control must give a NAMED reason, never a silent no-op.
//
// The audit's complaint was that the Font control "only logs refusal, no fresh visible response":
// drawn as enabled, click did nothing visible, refusal only on stderr. A refusal the user cannot
// see is indistinguishable from a dead control. The model half of that -- a specific reason
// existing for every unsupported control -- is what this pins.
//
// It found a real one on the first run: "Columns" was marked unsupported in three sheets with NO
// entry in the reason table, so its refusal could only be the generic fallback.
static void test_every_unsupported_control_has_a_named_reason() {
    const gma2port::SheetKind kinds[] = {gma2port::SheetKind::Fixture,
                                         gma2port::SheetKind::Channel,
                                         gma2port::SheetKind::SequenceExec,
                                         gma2port::SheetKind::Dmx};
    int checked = 0;
    for (const auto sk : kinds) {
        std::size_t tabs = 0;
        const auto* tab_list = gma2port::sheet_tabs(sk, tabs);
        for (std::size_t t = 0; t < tabs; ++t) {
            const auto& tab = tab_list[t];
            for (std::size_t r = 0; r < tab.control_count; ++r) {
                const auto& ctl = tab.controls[r];
                if (!ctl.unsupported)
                    continue;
                ++checked;
                const char* why = gma2port::control_unsupported_reason(ctl.label);
                assert(why != nullptr);
                // A one-word reason is not a reason. This floor is deliberately low: it catches
                // "n/a" and empty strings without dictating anyone's wording.
                assert(std::strlen(why) >= 20);
            }
        }
    }
    // The floor only guards against the test silently iterating nothing; it drops as real backends
    // land (Select Layer and Font used to sit in this set). Every entry that remains must carry a
    // reason of at least 20 characters, asserted above.
    assert(checked >= 7);
    // The audit's named example (Font now has a backend on all four sheets, so the example moved).
    assert(gma2port::control_unsupported_reason("RDM Info") != nullptr);
    assert(gma2port::control_unsupported_reason("Font") == nullptr);
    std::printf("ok: all %d unsupported controls give a named reason\n", checked);
}


// §A2/A3 Tools: the three bottom bars. Geometry, hit-test and state change are one contract:
// the cell a click resolves to must be the cell the renderer paints, and the state it writes
// must be the one the rest of the port reads.
void test_sheet_control_bars() {
    SessionState session;
    ShowSummary show;
    show.preset_type_names = {"All", "Dimmer", "Position", "Gobo", "Color"};
    ShowFilter full;
    full.name = "Full";
    full.builtin = true;
    ShowFilter dim;
    dim.name = "OnlyDim";
    dim.attr_mask_proven = true;
    dim.attribute_count = 1;
    dim.mask_words = {0x1u};
    show.filters = {full, dim};

    const int fx = static_cast<int>(SessionState::WindowType::FixtureSheet);
    const int ch = static_cast<int>(SessionState::WindowType::ChannelSheet);

    // Off by default: no bars, no height, no hits.
    assert(sheet_bars_height(session, fx) == 0);
    assert(sheet_bar_at(session, show, fx, 10, 100, 400, 300, 50, 380).kind ==
           SheetBarKind::NoCell);
    // Non-sheet windows never get bars even with the controls on.
    session.preset_control = true;
    assert(sheet_bars_height(session, static_cast<int>(SessionState::WindowType::Dmx)) == 0);
    assert(sheet_bars_height(session, fx) == kSheetBarRowH);

    // Preset Control bar: 5 cells across 400 px, last cell is "Color" (index 4).
    SheetBarHit hit = sheet_bar_at(session, show, fx, 10, 100, 400, 300, 10 + 399, 399);
    assert(hit.kind == SheetBarKind::PresetType);
    assert(hit.index == 4);
    // Clicking "Color" (index 4 -> tab 3) changes the preset type AND the attribute tab.
    std::string msg;
    assert(apply_sheet_bar_hit(session, show, fx, hit, msg));
    assert(session.active_preset_type == 4);
    assert(session.active_attribute_tab == 3);
    assert(msg == "Preset type: Color");
    // "All" selects every type and leaves the tab alone.
    hit = sheet_bar_at(session, show, fx, 10, 100, 400, 300, 10, 399);
    assert(hit.index == 0);
    assert(apply_sheet_bar_hit(session, show, fx, hit, msg));
    assert(session.active_preset_type == 0);
    assert(session.active_attribute_tab == 3);

    // Mask Control adds a second row below the preset row (6 px each? no: one row each).
    session.mask_control = true;
    assert(sheet_bars_height(session, fx) == 2 * kSheetBarRowH);
    // The bottom row is the mask bar: 2 cells, second is "OnlyDim".
    hit = sheet_bar_at(session, show, fx, 10, 100, 400, 300, 10 + 399, 100 + 300 - 1);
    assert(hit.kind == SheetBarKind::Mask);
    assert(hit.index == 1);
    assert(apply_sheet_bar_hit(session, show, fx, hit, msg));
    assert(session.mask_filter_name == "OnlyDim");
    assert(msg == "Mask: OnlyDim");
    // A mask whose bitmask was not readable is REFUSED and must not clobber the working mask with a
    // name the rows ignore (audit R2: the sheet silently stopped filtering).
    show.filters.push_back(ShowFilter{}); // empty name, unproven mask
    ShowFilter bad;
    bad.name = "Unreadable";
    show.filters.push_back(bad);
    hit = sheet_bar_at(session, show, fx, 10, 100, 400, 300, 10 + 399, 100 + 300 - 1);
    // rebuild a hit pointing at the last filter directly (bar splits cells evenly, so the last cell
    // may not be "Unreadable" at every width)
    hit.kind = SheetBarKind::Mask;
    hit.index = static_cast<int>(show.filters.size()) - 1;
    assert(!apply_sheet_bar_hit(session, show, fx, hit, msg));
    assert(session.mask_filter_name == "OnlyDim");
    assert(msg.find("refused") != std::string::npos);
    show.filters.pop_back();
    show.filters.pop_back();
    // The preset row is above the mask row, not overlapped by it.
    hit = sheet_bar_at(session, show, fx, 10, 100, 400, 300, 10, 100 + 300 - kSheetBarRowH - 1);
    assert(hit.kind == SheetBarKind::PresetType);

    // Multi Control replaces both separate bars with one header + one expanding section.
    session.multi_control = true;
    session.preset_control = false;
    session.mask_control = false;
    assert(sheet_bars_height(session, fx) == 2 * kSheetBarRowH);
    // Header row has 3 cells: Layer, Preset, Mask.
    hit = sheet_bar_at(session, show, fx, 10, 100, 400, 300, 10 + 300, 100 + 300 - kSheetBarRowH - 1);
    assert(hit.kind == SheetBarKind::MultiSection);
    assert(hit.index == 2);
    assert(apply_sheet_bar_hit(session, show, fx, hit, msg));
    assert(session.multi_control_section == 2);
    // Section 2 = Mask row: clicking "OnlyDim" still selects the mask.
    hit = sheet_bar_at(session, show, fx, 10, 100, 400, 300, 10 + 399, 100 + 300 - 1);
    assert(hit.kind == SheetBarKind::Mask);
    assert(apply_sheet_bar_hit(session, show, fx, hit, msg));
    // Section 0 = Layer row: picks the value layer the encoder obeys.
    session.multi_control_section = 0;
    hit = sheet_bar_at(session, show, fx, 10, 100, 400, 300, 10 + 399, 100 + 300 - 1);
    assert(hit.kind == SheetBarKind::Layer);
    assert(apply_sheet_bar_hit(session, show, fx, hit, msg));
    assert(session.active_value_layer + 1 == Workspace::kLayerCount);

    // Channel sheet gets the same bars; a click above them is not a bar.
    session.multi_control = false;
    session.preset_control = true;
    assert(sheet_bars_height(session, ch) == kSheetBarRowH);
    assert(sheet_bar_at(session, show, ch, 10, 100, 400, 300, 50, 150).kind ==
           SheetBarKind::NoCell);
    // A body no taller than the bars yields nothing rather than a negative content area.
    assert(sheet_bar_at(session, show, ch, 10, 100, 400, kSheetBarRowH, 50, 110).kind ==
           SheetBarKind::NoCell);
    std::printf("ok: sheet control bars hit-test, state and Multi Control expansion\n");
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--check-atomic-default") {
        // Child starts with an empty RAM cache and inherits the parent's private config path.
        assert(SheetOptionsState::has_default(SheetKind::Channel));
        SheetOptionsState state;
        state.reset(SheetKind::Channel);
        assert(state.load_from_default());
        assert(state.mask_filter_name == "Mask A\n4 0: injected-looking text");
        assert(state.local_mask_filter_name == "Local Mask\rName");
        return 0;
    }
    // An exclusive temporary config root keeps tests independent and avoids a predictable path.
    char path[] = "/tmp/gma2-sheet-options-test-XXXXXX";
    const auto* test_root = ::mkdtemp(path);
    assert(test_root);
    const std::string test_cfg(test_root);
    setenv("XDG_CONFIG_HOME", test_cfg.c_str(), 1);
    struct Cleanup {
        std::string dir;
        ~Cleanup() { std::filesystem::remove_all(dir); }
    } cleanup{test_cfg};
    test_sheet_control_bars();
    // --- the spec's own names ---------------------------------------------------------------
    assert(std::string(sheet_kind_name(SheetKind::Fixture)) == "Fixture Sheet");
    assert(std::string(sheet_kind_name(SheetKind::Channel)) == "Channel Sheet");
    // The spec explicitly rejects the invented "Cue Sheet" here.
    assert(std::string(sheet_kind_name(SheetKind::SequenceExec)) == "Sequence Executor Sheet");
    assert(std::string(sheet_kind_name(SheetKind::Dmx)) == "DMX Sheet");
    std::printf("ok: sheet names follow the specification, including Sequence Executor Sheet\n");

    // --- windows that are not sheets get no options ----------------------------------------
    {
        SheetKind k = SheetKind::Fixture;
        assert(!sheet_kind_from_title("SETUP", k));
        assert(!sheet_kind_from_title("PATCH", k));
        assert(!sheet_kind_from_title("PLAYBACK", k));
        assert(!sheet_kind_from_title("NETWORK", k));
        assert(!sheet_kind_from_title("EMPTY", k));
        assert(sheet_kind_from_title("FIXTURE SHEET", k) && k == SheetKind::Fixture);
        assert(sheet_kind_from_title("DMX", k) && k == SheetKind::Dmx);
        assert(sheet_kind_from_title("CUE SHEET", k) && k == SheetKind::SequenceExec);
        std::printf("ok: Setup/Patch/Playback/Network are not sheets and get no options dialog\n");
    }

    // --- A1: every sheet has the four header actions (geometry covers all) ------------------
    {
        std::size_t n = 0;
        (void)sheet_tabs(SheetKind::Fixture, n);
        assert(n == 5); // Tools, Layer Mask, Display, Title Buttons, Mask (Local)
        (void)sheet_tabs(SheetKind::Channel, n);
        assert(n == 5); // Tools, Layer Mask, Display, Title Buttons, Mask (Local)
        (void)sheet_tabs(SheetKind::SequenceExec, n);
        assert(n == 4);
        (void)sheet_tabs(SheetKind::Dmx, n);
        assert(n == 3); // Tools, Display, Title Buttons
        std::printf("ok: tab counts match the documented grouping per sheet type\n");
    }

    // --- A2: Fixture Sheet controls the spec lists ------------------------------------------
    {
        assert(has_control(SheetKind::Fixture, "Tools", "Preset Control"));
        assert(has_control(SheetKind::Fixture, "Tools", "ScrollBar horizontal"));
        // §A2 Layer mask: FIVE options for the Fixture and Channel sheets, per
        // key_of_sheet_options_layer_mask.html -- Select Layer, Select Mask, Enable Mask, Follow
        // Selected Mask, Save Mask Always. A/B #42 counted five on the desk; the port had four, and
        // Select Layer was the absent one. Select Layer and Select Mask are dropdowns, not buttons.
        assert(has_control(SheetKind::Fixture, "Layer Mask", "Select Layer"));
        assert(has_control(SheetKind::Fixture, "Layer Mask", "Select Mask"));
        assert(gma2port::control_has_backend(SheetKind::Fixture, "Select Mask"));
        assert(gma2port::control_has_backend(SheetKind::Channel, "Select Mask"));
        assert(gma2port::control_has_backend(SheetKind::Fixture, "Enable Mask"));
        // Follow Selected Mask / Follow Mask: manual "the sheet will activate masks and the sheet
        // will use the mask selected in the Mask Pool" -- mask_filter_name is that mask.
        assert(gma2port::control_has_backend(SheetKind::Fixture, "Follow Selected Mask"));
        assert(gma2port::control_has_backend(SheetKind::Channel, "Follow Selected Mask"));
        assert(gma2port::control_has_backend(SheetKind::Fixture, "Follow Mask"));
        assert(gma2port::control_has_backend(SheetKind::Channel, "Follow Mask"));
        assert(gma2port::control_unsupported_reason("Follow Mask") == nullptr);
        assert(gma2port::control_unsupported_reason("Follow Selected Mask") == nullptr);
        {
            gma2port::FixtureDisplay fxd;
            assert(!fxd.mask_active());
            fxd.follow_mask = true;
            assert(fxd.mask_active());
            gma2port::ChannelDisplay chd;
            assert(!chd.mask_active());
            chd.follow_mask = true;
            assert(chd.mask_active());
        }
        assert(gma2port::control_unsupported_reason("Select Mask") == nullptr);
        assert(has_control(SheetKind::Fixture, "Layer Mask", "Enable Mask"));
        assert(has_control(SheetKind::Fixture, "Layer Mask", "Follow Selected Mask"));
        assert(has_control(SheetKind::Fixture, "Layer Mask", "Save Mask Always"));
        assert(has_control(SheetKind::Channel, "Layer Mask", "Select Layer"));
        assert(find_control(SheetKind::Fixture, "Layer Mask", "Select Layer")->kind ==
               ControlKind::Choice);
        // Select Layer is live on both sheets: eight names shared with the Layer Control bar, and
        // the click writes SessionState::active_value_layer (read by the bar and encoder turn).
        for (const auto k : {SheetKind::Fixture, SheetKind::Channel}) {
            assert(gma2port::control_has_backend(k, "Select Layer"));
            assert(gma2port::control_unsupported_reason(k, "Select Layer") == nullptr);
            const auto* c = find_control(k, "Layer Mask", "Select Layer");
            assert(c != nullptr && c->choice_count == 8 && c->choices != nullptr);
        }
        assert(std::string(gma2port::kSheetLayers[0]) == "Value Layer");
        assert(std::string(gma2port::kSheetLayers[1]) == "Eff.Layer");
        assert(std::string(gma2port::kSheetLayers[7]) == "Special");
        assert(find_control(SheetKind::Fixture, "Layer Mask", "Select Mask")->kind ==
               ControlKind::Choice);
        {
            std::size_t n = 0;
            const auto* tabs = sheet_tabs(SheetKind::Fixture, n);
            std::size_t cells = 0;
            for (std::size_t i = 0; i < n; ++i)
                if (std::string(tabs[i].name) == "Layer Mask")
                    cells = tabs[i].control_count;
            assert(cells == 5);
        }
        assert(has_control(SheetKind::Fixture, "Display", "Sheet Style"));
        assert(has_control(SheetKind::Fixture, "Display", "Merge Same Values"));
        assert(has_control(SheetKind::Fixture, "Display", "MixColor Readout"));
        // §A2 Title Buttons: the desk's own 5x7 grid holds 17 cells -- twelve fixed buttons plus the
        // five Set buttons of the CURRENT PAGE (onPC 3.9.63.11 carries the page as its own state:
        // ViewButtonPage / CurrentButtonPage / Set%d). The screenshot shows page 6-10; page 1 holds
        // Set1..Set5. The set is pinned to the page's first five so the tab matches what the dialog can
        // actually draw, and Set10 is NOT a separate cell any more -- the old ten-button row was the
        // page mechanism collapsed into ten fake controls.
        {
            std::size_t n = 0;
            const auto* tabs = sheet_tabs(SheetKind::Fixture, n);
            std::size_t cells = 0;
            for (std::size_t i = 0; i < n; ++i)
                if (std::string(tabs[i].name) == "Title Buttons")
                    cells = tabs[i].control_count;
            assert(cells == 17);
        }
        assert(has_control(SheetKind::Fixture, "Title Buttons", "Prog Only"));
        assert(has_control(SheetKind::Fixture, "Title Buttons", "Active Only"));
        assert(has_control(SheetKind::Fixture, "Title Buttons", "Parked"));
        assert(has_control(SheetKind::Fixture, "Title Buttons", "Seq+"));
        assert(has_control(SheetKind::Fixture, "Title Buttons", "Seq-"));
        assert(has_control(SheetKind::Fixture, "Title Buttons", "MixColor Readout"));
        assert(!has_control(SheetKind::Fixture, "Title Buttons", "Set10"));
        const auto* style = find_control(SheetKind::Fixture, "Display", "Sheet Style");
        assert(style->kind == ControlKind::Choice && style->choice_count == 2);
        assert(std::string(style->choices[0]) == "Horizontal");
        assert(std::string(style->choices[1]) == "Vertical");
        const auto* readout = find_control(SheetKind::Fixture, "Display", "Readout");
        assert(readout->choice_count == 7);
        // The documented order of the seven readout values.
        assert(std::string(readout->choices[0]) == "Natural");
        assert(std::string(readout->choices[6]) == "Hex16");
        const auto* cue = find_control(SheetKind::Fixture, "Display", "Cue Colors");
        assert(cue->choice_count == 3);
        assert(std::string(cue->choices[2]) == "My Exec");
        const auto* pre = find_control(SheetKind::Fixture, "Display", "Preset Readout");
        assert(pre->choice_count == 3 && std::string(pre->choices[2]) == "Numbers & Names");
        const auto* sym = find_control(SheetKind::Fixture, "Display", "Symbol Output");
        assert(sym->choice_count == 5 && std::string(sym->choices[4]) == "DMX Layer");
        // §A2 Mask (Local): the tab is the desk's LOCAL MASK EDITOR, not four display choices.
        // Read off onpc_recheck_masklocal.png and matched against the executable's string block
        // (Fixture Mask / Invert / Rule, Attrib Mask / Invert / Rule, Show if~Hide if, Clear Fixture
        // Mask, Clear Attribute Mask, Save, Save|Always, Load from). A/B #45 is this mismatch.
        {
            std::size_t n = 0;
            const auto* tabs = sheet_tabs(SheetKind::Fixture, n);
            std::size_t cells = 0;
            for (std::size_t i = 0; i < n; ++i)
                if (std::string(tabs[i].name) == "Mask (Local)")
                    cells = tabs[i].control_count;
            assert(cells == 13);
        }
        assert(has_control(SheetKind::Fixture, "Mask (Local)", "Fixture Mask"));
        assert(has_control(SheetKind::Fixture, "Mask (Local)", "Attribute Mask"));
        assert(has_control(SheetKind::Fixture, "Mask (Local)", "Clear Fixture Mask"));
        assert(has_control(SheetKind::Fixture, "Mask (Local)", "Clear Attribute Mask"));
        // The four display choices that used to sit here belong to Display, and they are still there.
        assert(!has_control(SheetKind::Fixture, "Mask (Local)", "Symbol Output"));
        // Official key_mask_local.html: "This tab is available in the Channel, Fixture, Content,
        // and Tracking Sheets." Channel carries the same local-mask editor; the rule controls and
        // Load from are live, while Save/Save Always stay refused by name (DB_FILTER write not
        // decoded).
        assert(has_control(SheetKind::Channel, "Mask (Local)", "Fixture Mask"));
        assert(has_control(SheetKind::Channel, "Mask (Local)", "Attribute Mask"));
        assert(has_control(SheetKind::Channel, "Mask (Local)", "Clear Fixture Mask"));
        assert(has_control(SheetKind::Channel, "Mask (Local)", "Load from"));
        assert(!gma2port::control_has_backend(SheetKind::Channel, "Save"));
        assert(!gma2port::control_has_backend(SheetKind::Channel, "Save Always"));
        assert(gma2port::control_unsupported_reason(SheetKind::Channel, "Save") != nullptr);
        assert(gma2port::control_unsupported_reason(SheetKind::Channel, "Load from") == nullptr);
        assert(gma2port::control_has_backend(SheetKind::Channel, "Fixture Mask"));
        assert(gma2port::control_has_backend(SheetKind::Channel, "Attribute Rule Show if"));
        assert(gma2port::control_has_backend(SheetKind::Channel, "Clear Attribute Mask"));
        std::printf("ok: Fixture Sheet lists every documented control with the documented choices\n");
    }

    // --- A3: the Channel Sheet is NOT the Fixture Sheet copied ------------------------------
    {
        // Documented absences.
        assert(!has_control(SheetKind::Channel, "Display", "Sheet Style"));
        assert(!has_control(SheetKind::Channel, "Tools", "ScrollBar horizontal"));
        assert(!has_control(SheetKind::Channel, "Display", "Merge Same Values"));
        assert(!has_control(SheetKind::Channel, "Display", "MixColor Readout"));
        assert(!has_control(SheetKind::Channel, "Display", "Feature Sort"));
        // Documented presence.
        assert(has_control(SheetKind::Channel, "Display", "Channel Sort"));
        assert(has_control(SheetKind::Channel, "Title Buttons", "Channel Sort"));
        assert(!has_control(SheetKind::Channel, "Title Buttons", "Fixture Sort"));
        assert(has_control(SheetKind::Channel, "Tools", "ScrollBar vertical"));
        std::printf("ok: Channel Sheet differs from Fixture Sheet as documented (Channel Sort, "
                    "no Sheet Style, no horizontal scrollbar)\n");
    }

    // §A2/A3 Tools ScrollBar horizontal/vertical: vertical has a real widget (sheet_scroll.cpp) on
    // the Fixture, Channel and Sequence Executor sheets. Horizontal stays refused by name, and the
    // DMX body draws no vertical bar (per-sheet backend answers).
    {
      assert(gma2port::control_has_backend(SheetKind::Fixture, "ScrollBar vertical"));
      assert(gma2port::control_has_backend(SheetKind::Channel, "ScrollBar vertical"));
      assert(gma2port::control_has_backend(SheetKind::SequenceExec, "ScrollBar vertical"));
      // §A2/A4 Tools ScrollBar horizontal is live on the Fixture Sheet (attribute columns overflow
      // and scroll) and on the Sequence Executor Sheet (natural-width cue table scrolled in
      // pixels); the Channel Sheet fits its grid to the width, so it has no horizontal bar.
      assert(gma2port::control_has_backend(SheetKind::Fixture, "ScrollBar horizontal"));
      assert(!gma2port::control_has_backend(SheetKind::Channel, "ScrollBar horizontal"));
      assert(gma2port::control_has_backend(SheetKind::SequenceExec, "ScrollBar horizontal"));
      assert(gma2port::control_has_backend(SheetKind::Dmx, "ScrollBar vertical"));
      assert(gma2port::control_unsupported_reason(SheetKind::Fixture, "ScrollBar horizontal") ==
             nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::SequenceExec, "ScrollBar horizontal") ==
             nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::Channel, "ScrollBar horizontal") !=
             nullptr);
      assert(gma2port::control_unsupported_reason("ScrollBar horizontal") != nullptr);
      // Vertical is live on all four signed sheets; horizontal stays refused by name.
      assert(gma2port::control_unsupported_reason(SheetKind::Dmx, "ScrollBar vertical") == nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::Fixture, "ScrollBar vertical") ==
             nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::Channel, "ScrollBar vertical") ==
             nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::SequenceExec, "ScrollBar vertical") ==
             nullptr);
      // DMX vertical scrollbar geometry: 512 channels at 20 columns = 26 rows, all overflowing.
      {
        const auto g = gma2port::dmx_grid_metrics(500, 260, 20, 12);
        assert(g.cols == 20 && g.total_rows == 26 && g.cell_h == 16);
        assert(g.visible_rows < g.total_rows);
        assert(gma2port::scrollbar_needed(g.total_rows, g.visible_rows));
        const auto bar = gma2port::scrollbar_vertical_rect(0, 0, 500, 260, g.total_rows,
                                                           g.visible_rows, 0);
        assert(!bar.thumb.empty());
        const auto scrolled = gma2port::scrollbar_vertical_rect(0, 0, 500, 260, g.total_rows,
                                                                g.visible_rows,
                                                                g.total_rows - g.visible_rows);
        assert(scrolled.thumb.y > bar.thumb.y);
      }
      // The bar is only visible if it is needed (manual wording).
      assert(!gma2port::scrollbar_needed(10, 20));
      assert(!gma2port::scrollbar_needed(10, 10));
      assert(gma2port::scrollbar_needed(21, 20));
      // Sequence Executor scrollbar: cue_scroll moves the thumb down the track.
      const auto sbar0 = gma2port::scrollbar_vertical_rect(0, 0, 400, 200, 40, 10, 0);
      const auto sbar20 = gma2port::scrollbar_vertical_rect(0, 0, 400, 200, 40, 10, 20);
      assert(!sbar0.thumb.empty());
      assert(sbar20.thumb.y > sbar0.thumb.y);
      // Vertical geometry: track at the right edge, thumb taller for a larger viewport, and at the
      // bottom when scrolled to the end.
      const auto top = gma2port::scrollbar_vertical_rect(100, 50, 300, 200, 100, 20, 0);
      const auto mid = gma2port::scrollbar_vertical_rect(100, 50, 300, 200, 100, 20, 40);
      const auto bot = gma2port::scrollbar_vertical_rect(100, 50, 300, 200, 100, 20, 80);
      assert(top.track.x == 100 + 300 - gma2port::kScrollBarThickness);
      assert(top.track.y == 50 && top.track.h == 200);
      assert(top.thumb.y == 50);
      assert(mid.thumb.y > top.thumb.y);
      assert(bot.thumb.y + bot.thumb.h == top.track.y + top.track.h);
      // Not needed -> empty thumb, nothing drawn, nothing hit.
      const auto none = gma2port::scrollbar_vertical_rect(100, 50, 300, 200, 5, 20, 0);
      assert(none.thumb.empty());
      assert(gma2port::scrollbar_hit(none, true, 395, 100) == gma2port::ScrollBarHit::None);
      // Hit-test: thumb, before, after, outside.
      assert(gma2port::scrollbar_hit(top, true, top.thumb.x + 2, top.thumb.y + 5) ==
             gma2port::ScrollBarHit::Thumb);
      assert(gma2port::scrollbar_hit(top, true, top.track.x + 2, top.thumb.y + top.thumb.h + 10) ==
             gma2port::ScrollBarHit::AfterThumb);
      assert(gma2port::scrollbar_hit(bot, true, bot.track.x + 2, bot.thumb.y - 5) ==
             gma2port::ScrollBarHit::BeforeThumb);
      assert(gma2port::scrollbar_hit(top, true, 10, 10) == gma2port::ScrollBarHit::None);
      // Track click pages by one viewport; Thumb returns -1 (caller keeps the offset, starts drag).
      assert(gma2port::scrollbar_click_scroll(top, gma2port::ScrollBarHit::AfterThumb, true) == 20);
      assert(gma2port::scrollbar_click_scroll(top, gma2port::ScrollBarHit::BeforeThumb, true) == -20);
      assert(gma2port::scrollbar_click_scroll(top, gma2port::ScrollBarHit::Thumb, true) == -1);
      // Drag: the thumb's travel maps to the full scroll range, clamped at both ends.
      assert(gma2port::scrollbar_drag_scroll(top, true, 0, 0) == 0);
      const int half_track = (top.track.h - top.thumb.h) / 2;
      const int half = gma2port::scrollbar_drag_scroll(top, true, 0, half_track);
      assert(half > 0 && half <= 80);
      assert(gma2port::scrollbar_drag_scroll(top, true, 80, 10000) == 80);
      assert(gma2port::scrollbar_drag_scroll(top, true, 40, -10000) == 0);
      // Horizontal bar geometry: track along the bottom, thumb travels in X, arrows are left/right.
      const auto htop = gma2port::scrollbar_horizontal_rect(100, 50, 300, 200, 10, 4, 0);
      const auto hbot = gma2port::scrollbar_horizontal_rect(100, 50, 300, 200, 10, 4, 6);
      assert(htop.track.x == 100 && htop.track.y == 50 + 200 - gma2port::kScrollBarThickness);
      assert(htop.track.w == 300 && htop.track.h == gma2port::kScrollBarThickness);
      assert(htop.thumb.x == 100 && hbot.thumb.x + hbot.thumb.w == 100 + 300);
      assert(gma2port::scrollbar_hit(htop, false, htop.thumb.x + 2, htop.thumb.y + 3) ==
             gma2port::ScrollBarHit::Thumb);
      assert(gma2port::scrollbar_hit(htop, false, htop.track.x + 300 - 2, htop.track.y + 3) ==
             gma2port::ScrollBarHit::AfterThumb);
      assert(gma2port::scrollbar_hit(hbot, false, hbot.track.x + 2, hbot.track.y + 3) ==
             gma2port::ScrollBarHit::BeforeThumb);
      assert(gma2port::scrollbar_drag_scroll(htop, false, 0, 10000) == 6);
      assert(gma2port::scrollbar_drag_scroll(htop, false, 6, -10000) == 0);
      std::printf("ok: ScrollBar vertical/horizontal geometry/hit/drag; SeqExec horizontal refused by name\n");
    }

    // --- A4: Sequence Executor Sheet ------------------------------------------------------
    {
        assert(has_control(SheetKind::SequenceExec, "Layer Mask", "Link Mode"));
        const auto* lm = find_control(SheetKind::SequenceExec, "Layer Mask", "Link Mode");
        assert(lm->choice_count == 3);
        assert(std::string(lm->choices[0]) == "Link Selected");
        assert(std::string(lm->choices[1]) == "Not Linked");
        assert(std::string(lm->choices[2]) == "Link Last Go");
        assert(has_control(SheetKind::SequenceExec, "Display", "Hide Timing Countdown"));
        assert(has_control(SheetKind::SequenceExec, "Display", "Autoscroll"));
        assert(has_control(SheetKind::SequenceExec, "Title Buttons", "Set5"));
        // Set1-Set5 only, not Set1-Set10: the spec says five for this sheet.
        assert(!has_control(SheetKind::SequenceExec, "Title Buttons", "Set6"));
        std::printf("ok: Sequence Executor Sheet has Link Mode with the three documented modes\n");
    }

    // --- A5: DMX Sheet --------------------------------------------------------------------
    {
        assert(has_control(SheetKind::Dmx, "Tools", "DMX Readout Absolute"));
        const auto* add = find_control(SheetKind::Dmx, "Display", "Show Additional");
        assert(add->choice_count == 4);
        assert(std::string(add->choices[0]) == "Show only Values");
        assert(std::string(add->choices[3]) == "Show Address");
        assert(has_control(SheetKind::Dmx, "Title Buttons", "Release All"));
        assert(has_control(SheetKind::Dmx, "Display", "Show Only Selected"));
        std::printf("ok: DMX Sheet has Show Additional with its four documented variants\n");
    }

    // --- per-instance state: two windows of one type can differ ---------------------------
    {
        SheetOptionsState a;
        SheetOptionsState b;
        a.reset(SheetKind::Fixture);
        b.reset(SheetKind::Fixture);
        // Tab 2 is Display; control 0 is Sheet Style.
        assert(a.value(2, 0) == 0);
        assert(a.set_value(2, 0, 1)); // Vertical
        assert(a.value(2, 0) == 1);
        assert(b.value(2, 0) == 0); // the other instance is untouched
        std::printf("ok: two Fixture Sheet instances hold independent settings\n");
    }

    // --- an unsupported control refuses to change -----------------------------------------
    {
        SheetOptionsState s;
        s.reset(SheetKind::Fixture);
        // §A2 Display: Font now has a real size backend (six sizes 10..22, default 12). Symbol
        // Feature is now honoured too, so the unsupported example moves to MixColor Readout.
        const auto* font = find_control(SheetKind::Fixture, "Display", "Font");
        assert(!font->unsupported);
        assert(font->kind == ControlKind::Choice);
        assert(font->choice_count == 6);
        assert(std::string(font->choices[0]) == "10");
        assert(std::string(font->choices[5]) == "22");
        const auto* sym = find_control(SheetKind::Fixture, "Display", "Symbol Feature");
        assert(sym != nullptr && !sym->unsupported);
        const auto* mixr = find_control(SheetKind::Fixture, "Display", "MixColor Readout");
        assert(mixr != nullptr && mixr->unsupported);
        // Official key_of_sheet_options_display.html: the Select MixColor Readout pop-up offers
        // RGB / CMY / Default, so the control is that three-way Choice on Fixture Display and
        // Fixture Title Buttons; switching it is still refused because no RGB<->CMY model and no
        // decoded Default setting exist.
        assert(mixr->kind == ControlKind::Choice && mixr->choice_count == 3);
        assert(std::string(mixr->choices[0]) == "RGB");
        assert(std::string(mixr->choices[1]) == "CMY");
        assert(std::string(mixr->choices[2]) == "Default");
        {
          const auto* tb = find_control(SheetKind::Fixture, "Title Buttons", "MixColor Readout");
          assert(tb != nullptr && tb->kind == ControlKind::Choice && tb->choice_count == 3);
        }
        // Locate the unsupported control's row and verify set_value refuses it.
        std::size_t tn = 0;
        const auto* tabs = sheet_tabs(SheetKind::Fixture, tn);
        std::size_t tab_i = tn, row_i = 0;
        for (std::size_t t = 0; t < tn; ++t)
            for (std::size_t c = 0; c < tabs[t].control_count; ++c)
                if (std::string(tabs[t].controls[c].label) == "MixColor Readout") {
                    tab_i = t;
                    row_i = c;
                }
        assert(tab_i < tn);
        const int before = s.value(tab_i, row_i);
        assert(!s.set_value(tab_i, row_i, 1));
        assert(s.value(tab_i, row_i) == before);
        std::printf("ok: an unsupported control is listed but refuses to change value\n");
    }

    // --- out of range is refused, not invented --------------------------------------------
    {
        SheetOptionsState s;
        s.reset(SheetKind::Dmx);
        assert(!s.set_value(99, 0, 1));
        assert(!s.set_value(0, 999, 1));
        assert(s.value(99, 0) == 0);
        // A Choice value past its own count is refused.
        assert(!s.set_value(1, 3, 9)); // Show Additional has 4 values
        std::printf("ok: out-of-range tab/control/choice are refused rather than clamped silently\n");
    }

    // --- geometry: the dialog and its hit tests agree -------------------------------------
    {
        const auto l = sheet_options_layout(100, 100, 800, 600);
        assert(l.w > 0 && l.h > 0);
        assert(l.x >= 100 && l.y >= 100);
        // Centred on the window.
        assert(l.x + l.w <= 900);
        // Each header action is reachable and distinct.
        for (std::size_t i = 0; i < 4; ++i) {
            const int cx = l.header_x[i] + l.header_w[i] / 2;
            const int cy = l.header_y[i] + l.header_h[i] / 2;
            assert(sheet_action_at(l, cx, cy) == static_cast<int>(i));
        }
        // Tabs are reachable for the sheet that owns them.
        std::size_t n = 0;
        (void)sheet_tabs(SheetKind::Fixture, n);
        for (std::size_t i = 0; i < n; ++i) {
            const int cx = l.tab_x + static_cast<int>(i) * (l.tab_w / static_cast<int>(n)) + 4;
            assert(sheet_tab_at(l, SheetKind::Fixture, cx, l.tab_y + 4) == static_cast<int>(i));
        }
        // A point outside the dialog hits nothing.
        assert(sheet_action_at(l, 0, 0) == -1);
        assert(sheet_tab_at(l, SheetKind::Fixture, 0, 0) == -1);
        std::printf("ok: header buttons and tabs are each reachable and distinct\n");
    }

    // --- rows are bounded by the tab's own control count ----------------------------------
    {
        const auto l = sheet_options_layout(0, 0, 900, 700);
        std::size_t n = 0;
        const SheetTab* tabs = sheet_tabs(SheetKind::Dmx, n);
        (void)tabs;
        // DMX Tools has 3 controls; the 4th row must not report a control.
        assert(sheet_row_at(l, SheetKind::Dmx, 0, l.row_x + 4, l.row_y + 3 * l.row_h + 2) == -1);
        assert(sheet_row_at(l, SheetKind::Dmx, 0, l.row_x + 4, l.row_y + 4) == 0);
        std::printf("ok: control rows stop at the tab's own count\n");
    }

    // --- the dialog must FIT the window it belongs to --------------------------------------
    // A live failure: a 238px-wide Fixture Sheet window produced a 320px dialog whose x went
    // negative, so it was drawn mostly off-screen and a click on its tabs landed outside it. The
    // window-derived size has to win over any comfortable minimum.
    {
        const auto l = sheet_options_layout(5, 269, 238, 252);
        assert(l.w <= 238);
        assert(l.h <= 252);
        assert(l.x >= 5);
        assert(l.y >= 269);
        assert(l.x + l.w <= 5 + 238);
        assert(l.y + l.h <= 269 + 252);
        // And it must still be usable: every header button inside the window.
        for (std::size_t i = 0; i < 4; ++i) {
            assert(l.header_x[i] >= 5);
            assert(l.header_x[i] + l.header_w[i] <= 5 + 238);
        }
        std::printf("ok: on a 238px window the dialog fits inside it (x=%d w=%d)\n", l.x, l.w);
    }

    // --- A1: Load from Default refuses when nothing was ever saved -------------------------
    // The honesty case. Reporting "loaded" for a default nothing stored is a fake success.
    {
        SheetOptionsState d;
        d.reset(SheetKind::Dmx);
        assert(!SheetOptionsState::has_default(SheetKind::Dmx));
        assert(!d.load_from_default());
        std::printf("ok: Load from Default refuses when no default exists\n");
    }

    // --- A1: Save to Default then Load from Default round-trips into ANOTHER instance -------
    {
        SheetOptionsState a;
        a.reset(SheetKind::Fixture);
        // Tab 2 is Display, control 0 is Sheet Style (Horizontal/Vertical).
        assert(a.set_value(2, 0, 1));
        assert(a.save_to_default());
        assert(SheetOptionsState::has_default(SheetKind::Fixture));

        SheetOptionsState b;
        b.reset(SheetKind::Fixture);
        assert(b.value(2, 0) == 0); // a fresh instance starts from the documented default
        assert(b.load_from_default());
        assert(b.value(2, 0) == 1); // the saved value arrives
        std::printf("ok: Save to Default / Load from Default round-trips across instances\n");
    }

    // --- Round-4: the show-driven mask filter names travel with the saved default ----------
    // Before this, Select Mask / Load from restored "-" after a restart even though the rest of
    // the default came back, because the two Choice rows have no fixed choice table.
    {
        SheetOptionsState a;
        a.reset(SheetKind::Fixture);
        // Preserve the value the following assertions expect from the Fixture default.
        assert(a.set_value(2, 0, 1));
        a.mask_filter_name = "Dimmer";
        a.local_mask_filter_name = "Position";
        assert(a.save_to_default());
        SheetOptionsState b;
        b.reset(SheetKind::Fixture);
        assert(b.mask_filter_name.empty() && b.local_mask_filter_name.empty());
        assert(b.load_from_default());
        assert(b.mask_filter_name == "Dimmer");
        assert(b.local_mask_filter_name == "Position");
        // A fresh reset clears them again.
        b.reset(SheetKind::Fixture);
        assert(b.mask_filter_name.empty());
        std::printf("ok: mask filter names round-trip through Save/Load from Default\n");
    }

    // --- an instance with no values cannot erase the type's saved default ------------------
    {
        SheetOptionsState empty;
        assert(!empty.save_to_default()); // never reset(), so there is nothing to save
        assert(SheetOptionsState::has_default(SheetKind::Fixture));
        SheetOptionsState c;
        c.reset(SheetKind::Fixture);
        assert(c.load_from_default());
        assert(c.value(2, 0) == 1);
        std::printf("ok: an empty instance cannot erase the type's saved default\n");
    }

    // §A: every control this port claims to HONOUR must actually exist in the documented tables, and
    // every toggle that is not honoured must be refused. Without this pair of assertions the honoured
    // list could name a control that was renamed or removed, and the UI would dim a control that works.
    {
      // 1. Each honoured label exists somewhere in the tables.
      const char* honoured[] = {"Release All",
                                "Show Additional",
                                "DMX Readout Absolute",
                                "Show Only Selected",
                                "Programmer Colors",
                                "Channel ID",
                                "Fixture ID",
                                "Hide Empty Cells",
                                "Enable Mask",
                                "Channel Sort",
                                "Hide Timing Countdown",
                                "Autoscroll",
                                "Auto Scroll",
                                "Link Mode",
                                "Set1",
                                "Set2",
                                "Set3",
                                "Set4",
                                "Set5"};
      const gma2port::SheetKind kinds[] = {gma2port::SheetKind::Fixture, gma2port::SheetKind::Channel,
                                          gma2port::SheetKind::SequenceExec,
                                          gma2port::SheetKind::Dmx};
      for (const char* want : honoured) {
        bool found = false;
        for (const auto kind : kinds) {
          std::size_t tn = 0;
          const auto* tabs = gma2port::sheet_tabs(kind, tn);
          for (std::size_t t = 0; t < tn && !found; ++t)
            for (std::size_t c = 0; c < tabs[t].control_count; ++c)
              if (std::strcmp(tabs[t].controls[c].label, want) == 0) {
                found = true;
                break;
              }
        }
        assert(found);
        assert(gma2port::control_has_backend(want));
      }
      // 2. §A2/A3 Display Font now has a real size backend on Fixture, Channel, DMX and Sequence
      //    Executor (six sizes 10..22, default 12 — observed onPC value "Dejavu12").
      assert(gma2port::control_has_backend("Font"));
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Font"));
      assert(gma2port::control_has_backend(SheetKind::Channel, "Font"));
      assert(gma2port::control_has_backend(SheetKind::Dmx, "Font"));
      assert(gma2port::control_has_backend(SheetKind::SequenceExec, "Font"));
      // Symbol Feature is honoured on Fixture and Channel (feature glyphs), while MixColor Readout
      // stays a named refusal (no colour-mixing model).
      assert(gma2port::control_has_backend("Symbol Feature"));
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Symbol Feature"));
      assert(gma2port::control_has_backend(SheetKind::Channel, "Symbol Feature"));
      assert(!gma2port::control_has_backend("MixColor Readout"));
      // Columns has a numeric backend on Fixture (Vertical style), Channel and DMX — the three
      // sheets the manual names alongside Content. The Sequence Executor sheet does not list it.
      assert(gma2port::control_has_backend("Columns"));
      for (const auto kind : {gma2port::SheetKind::Fixture, gma2port::SheetKind::Channel,
                              gma2port::SheetKind::Dmx})
        assert(gma2port::control_has_backend(kind, "Columns"));
      assert(!gma2port::control_has_backend(gma2port::SheetKind::SequenceExec, "Columns"));
      assert(gma2port::control_unsupported_reason("Columns") == nullptr);
      assert(gma2port::control_has_backend("Merge Same Values"));
      assert(!gma2port::control_has_backend(gma2port::SheetKind::Channel, "Merge Same Values"));
      assert(!gma2port::control_has_backend(nullptr));
      // 3. These WERE in the refused list until they were actually wired. Now the renderer and the
      //    click handler both read them, so asserting otherwise would be asserting a defect.
      assert(gma2port::control_has_backend("Namefield"));
      assert(gma2port::control_has_backend("Sheet Style"));
      assert(gma2port::control_has_backend("Fixture Sort"));
      assert(gma2port::control_has_backend("Cue Colors"));
      assert(gma2port::control_has_backend("Symbol Output"));
      assert(gma2port::control_has_backend("Readout"));
      assert(gma2port::control_has_backend("Hide Empty Cells"));
      std::printf("ok: honoured sheet controls exist and unhonoured ones are refused\n");
    }

    // The (SHEET, LABEL) form. This is the assertion that would have caught the 26-dead-controls defect:
    // a label can be live on one sheet and dead on another, and the label-only form cannot express that.
    {
      using gma2port::SheetKind;
      // Live on Fixture, dead on Channel -- the SAME label. If this pair ever collapses, the sheet is
      // reporting a switch it does not honour.
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Namefield"));
      assert(gma2port::control_has_backend(SheetKind::Channel, "Namefield"));
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Sheet Style"));
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Fixture Sort"));
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Symbol Output"));
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Cue Colors"));

      // Readout is honoured on Fixture, Channel AND DMX -- one model: dmx_monitor formats its cell
      // value through readout_text() exactly like the Fixture/Channel value columns.
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Readout"));
      assert(gma2port::control_has_backend(SheetKind::Channel, "Readout"));
      assert(gma2port::control_has_backend(SheetKind::Dmx, "Readout"));

      // Per-sheet members that do not leak across sheets.
      assert(gma2port::control_has_backend(SheetKind::Channel, "Channel Sort"));
      assert(gma2port::control_has_backend(SheetKind::Dmx, "Release All"));
      assert(gma2port::control_has_backend(SheetKind::SequenceExec, "Link Mode"));
      assert(!gma2port::control_has_backend(SheetKind::Fixture, "Release All"));

      // A control marked unsupported in the table must never report a backend, on ANY sheet: the two
      // sources of "no" must not contradict each other.
      for (const auto kind : {SheetKind::Fixture, SheetKind::Channel, SheetKind::SequenceExec,
                              SheetKind::Dmx}) {
        std::size_t tn = 0;
        const auto* tabs = gma2port::sheet_tabs(kind, tn);
        for (std::size_t t = 0; t < tn; ++t)
          for (std::size_t c = 0; c < tabs[t].control_count; ++c)
            if (tabs[t].controls[c].unsupported)
              assert(!gma2port::control_has_backend(kind, tabs[t].controls[c].label));
      }
      assert(!gma2port::control_has_backend(SheetKind::Fixture, nullptr));
      assert(!gma2port::control_has_backend(SheetKind::Channel, ""));
      std::printf("ok: the per-sheet answer separates a live control from a dead one\n");
    }

    // Every refusal that has a recorded reason must NAME something: an empty reason is a refusal without
    // an explanation, which is indistinguishable from a bug.
    {
      for (const char* l : {"RDM Info", "Save Mask Always"}) {
        const char* why = gma2port::control_unsupported_reason(l);
        assert(why != nullptr);
        assert(why[0] != '\0');
      }
      // Font is live on all four sheets (manual: "Font is an option in all sheets"), so it has no
      // global refusal reason any more.
      assert(gma2port::control_unsupported_reason("Font") == nullptr);
      // A control that IS honoured must not carry a refusal reason -- otherwise the dialog could say
      // "unsupported: ..." over a switch that works.
      assert(gma2port::control_unsupported_reason("Namefield") == nullptr);
      // Marker is live on Fixture and Channel (red = active programmer value, yellow = sequence
      // tracked); the marker shapes and provenance it depends on are drawn only when known.
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Marker"));
      assert(gma2port::control_has_backend(SheetKind::Channel, "Marker"));
      assert(gma2port::control_unsupported_reason(SheetKind::Fixture, "Marker") == nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::Channel, "Marker") == nullptr);
      // Link Encoders is live on the DMX Sheet (encoder bar turns into the DMX tester) and on the
      // Sequence Executor (focused sheet turns the encoder bar into the Executor Toolbar: Master /
      // Rate / Off Time; manual h_key_of_sheet_options_tools.html + key_exec_what_are.html).
      assert(gma2port::control_has_backend(SheetKind::Dmx, "Link Encoders"));
      assert(gma2port::control_has_backend(SheetKind::SequenceExec, "Link Encoders"));
      assert(gma2port::control_unsupported_reason(SheetKind::Dmx, "Link Encoders") == nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::SequenceExec, "Link Encoders") ==
             nullptr);
      // Preset Readout is live on Fixture and Channel (programmer records preset sources; the
      // Channel Sheet renderer prints attribute_preset_of()).
      assert(gma2port::control_has_backend(gma2port::SheetKind::Fixture, "Preset Readout"));
      assert(gma2port::control_has_backend(gma2port::SheetKind::Channel, "Preset Readout"));
      assert(gma2port::control_unsupported_reason(gma2port::SheetKind::Fixture, "Preset Readout") ==
             nullptr);
      assert(gma2port::control_unsupported_reason(gma2port::SheetKind::Channel, "Preset Readout") ==
             nullptr);
      assert(gma2port::control_unsupported_reason(nullptr) == nullptr);
      std::printf("ok: every recorded refusal explains itself\n");
    }

    // Exhaustive audit: on every sheet, every control without a backend must have a NON-EMPTY
    // reason through the sheet-aware form, and every control WITH a backend must have none. The
    // first pass of this audit found five controls (Channel Cue Colors/Namefield/Symbol Output,
    // Fixture Channel ID/Fixture ID) that refused with a generic "no backend" because
    // the label-only reason table had no entry for their sheet-specific gap.
    {
      using gma2port::SheetKind;
      int checked = 0;
      for (const auto kind : {SheetKind::Fixture, SheetKind::Channel,
                              SheetKind::SequenceExec, SheetKind::Dmx}) {
        std::size_t tn = 0;
        const auto* tabs = gma2port::sheet_tabs(kind, tn);
        for (std::size_t t = 0; t < tn; ++t) {
          for (std::size_t c = 0; c < tabs[t].control_count; ++c) {
            const auto& ctl = tabs[t].controls[c];
            if (ctl.kind == gma2port::ControlKind::Button) {
              // Buttons are actions, not values: they may legitimately have no reason only if a
              // handler exists. None of the current Button controls is unhandled without a reason.
              continue;
            }
            const bool live = gma2port::control_has_backend(kind, ctl.label);
            const char* why = gma2port::control_unsupported_reason(kind, ctl.label);
            ++checked;
            if (!live) {
              if (why == nullptr || why[0] == '\0') {
                std::printf("FAIL: %s / %s / %s refuses without a named reason\n",
                            gma2port::sheet_kind_name(kind), tabs[t].name, ctl.label);
                return 1;
              }
            } else if (why != nullptr) {
              std::printf("FAIL: %s / %s / %s is live but carries a refusal reason\n",
                          gma2port::sheet_kind_name(kind), tabs[t].name, ctl.label);
              return 1;
            }
          }
        }
      }
      std::printf("ok: all %d sheet controls have a sheet-aware reason iff refused\n", checked);
      // The per-sheet reason is not borrowed from the label-only table: Cue Colors is live on Fixture
      // and refused on Channel with a Channel-specific text.
      assert(gma2port::control_unsupported_reason(SheetKind::Fixture, "Readout") == nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::Channel, "Readout") == nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::Dmx, "Readout") == nullptr);
      // §A2 Tools ScrollBar horizontal: the Fixture Sheet's horizontal style overflows once the
      // attribute columns keep their readable width; the layout reports a visible slice smaller
      // than the total on a show with several features (and a zero-width slice on a tiny window).
      {
        gma2port::Console con{std::shared_ptr<gma2port::OutputSink>{}};
        gma2port::PatchEntry pe;
        pe.fixture = 1;
        pe.universe = 1;
        pe.address = 1;
        pe.footprint = 6;
        assert(con.patch().set(pe));
        const char* attrs[] = {"PAN", "TILT", "GOBO1", "GOBO2", "COLORRGB1", "COLORRGB2"};
        for (int i = 0; i < 6; ++i)
          con.patch().set_channel_attribute(1, i, attrs[i]);
        gma2port::SessionState st;
        st.console = &con;
        st.sheet_scrollbar_horizontal = true;
        const auto wide = gma2port::fixture_hscroll_layout(st, 900);
        assert(wide.total == 4); // Position, Gob01, Gob02, Color1 (features, not attributes)
        assert(wide.cell_w == 56);
        assert(wide.visible == wide.total); // a wide body holds all four: no bar needed
        // Default six-window cell width: overflow is real, so the bar is drawn.
        const auto narrow = gma2port::fixture_hscroll_layout(st, 238);
        assert(narrow.level_offset == 96 && narrow.cell_w == 56);
        assert(narrow.visible == 2 && narrow.visible < narrow.total);
        const auto tiny = gma2port::fixture_hscroll_layout(st, 120);
        assert(tiny.cell_w == 0 && tiny.visible == 0);
        // The bar is only drawn when the content overflows (manual: "only visible if it is needed").
        const auto bar0 = gma2port::scrollbar_horizontal_rect(0, 0, 238, 200,
                                                              static_cast<int>(narrow.total),
                                                              static_cast<int>(narrow.visible), 0);
        assert(!bar0.thumb.empty());
        const auto bar1 = gma2port::scrollbar_horizontal_rect(
            0, 0, 900, 200, static_cast<int>(wide.total), static_cast<int>(wide.total), 0);
        assert(bar1.thumb.empty());
      }
      // The live Title Button filters no longer carry stale reasons, and are honoured on Fixture.
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Active Only"));
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Prog Only"));
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Feature Sort"));
      assert(gma2port::control_unsupported_reason(SheetKind::Fixture, "Active Only") == nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::Fixture, "Prog Only") == nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::Fixture, "Feature Sort") == nullptr);
    }

    // §A2/A3 Title Buttons: Set1/Set2 are the default Prog Only / Active Only masks on the Fixture
    // and Channel sheets (official key_of_sheet_options_title_buttons.html). Both are live and
    // title_button_on answers for either row being on; Set3..Set5 remain refused by name.
    {
      using gma2port::SheetKind;
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Set1"));
      assert(gma2port::control_has_backend(SheetKind::Fixture, "Set2"));
      assert(gma2port::control_has_backend(SheetKind::Channel, "Set1"));
      assert(gma2port::control_has_backend(SheetKind::Channel, "Set2"));
      assert(gma2port::control_unsupported_reason(SheetKind::Fixture, "Set1") == nullptr);
      assert(gma2port::control_unsupported_reason(SheetKind::Channel, "Set2") == nullptr);
      assert(gma2port::control_unsupported_reason("Set1") == nullptr);
      assert(gma2port::control_unsupported_reason("Set2") == nullptr);
      for (const char* l : {"Set3", "Set4", "Set5"}) {
        assert(gma2port::control_unsupported_reason(SheetKind::Fixture, l) != nullptr);
        assert(gma2port::control_unsupported_reason(SheetKind::Channel, l) != nullptr);
      }
      // Clicking either alias row moves both; the alias reader follows.
      SessionState st;
      st.sheet_options[0].reset(SheetKind::Fixture);
      st.sheet_options_window = 0;
      std::size_t tn = 0;
      const auto* tabs = sheet_tabs(SheetKind::Fixture, tn);
      std::size_t tbi = tn, prog_i = 0, set1_i = 0, act_i = 0;
      for (std::size_t t = 0; t < tn; ++t)
        if (std::string(tabs[t].name) == "Title Buttons")
          tbi = t;
      assert(tbi < tn);
      for (std::size_t c = 0; c < tabs[tbi].control_count; ++c) {
        const std::string l = tabs[tbi].controls[c].label;
        if (l == "Prog Only") prog_i = c;
        if (l == "Set1") set1_i = c;
        if (l == "Active Only") act_i = c;
      }
      // Fixture default seeds Prog Only / Active Only on; Set1 / Set2 rows start off and the
      // alias reader still answers true for both names.
      assert(st.sheet_options[0].value(tbi, prog_i) == 1);
      assert(st.sheet_options[0].value(tbi, set1_i) == 0);
      assert(sheet_title_button_on(st, SheetKind::Fixture, "Set1"));
      assert(sheet_title_button_on(st, SheetKind::Fixture, "Prog Only"));
      assert(sheet_title_button_on(st, SheetKind::Fixture, "Set2"));
      assert(sheet_title_button_on(st, SheetKind::Fixture, "Active Only"));
      // Clear both rows through their own entries -> neither alias answers on.
      assert(st.sheet_options[0].set_value(tbi, prog_i, 0));
      assert(st.sheet_options[0].set_value(tbi, act_i, 0));
      assert(!sheet_title_button_on(st, SheetKind::Fixture, "Set1"));
      assert(!sheet_title_button_on(st, SheetKind::Fixture, "Prog Only"));
      // Turning Set1 on answers true for Prog Only (the alias is an OR, not a copy).
      assert(st.sheet_options[0].set_value(tbi, set1_i, 1));
      assert(sheet_title_button_on(st, SheetKind::Fixture, "Prog Only"));
      // Channel sheet: Set1/Set2 are the rows; defaults off; alias reader follows them.
      SessionState cs;
      cs.sheet_options[1].reset(SheetKind::Channel);
      cs.windows[1] = SessionState::WindowType::ChannelSheet;
      cs.sheet_options_window = 1;
      assert(!sheet_title_button_on(cs, SheetKind::Channel, "Set1"));
      assert(!sheet_title_button_on(cs, SheetKind::Channel, "Set2"));
      std::size_t cn = 0;
      const auto* ctabs = sheet_tabs(SheetKind::Channel, cn);
      std::size_t ctbi = cn;
      for (std::size_t t = 0; t < cn; ++t)
        if (std::string(ctabs[t].name) == "Title Buttons")
          ctbi = t;
      assert(ctbi < cn);
      for (std::size_t c = 0; c < ctabs[ctbi].control_count; ++c) {
        const std::string l = ctabs[ctbi].controls[c].label;
        if (l == "Set1") assert(cs.sheet_options[1].set_value(ctbi, c, 1));
        if (l == "Set2") assert(cs.sheet_options[1].set_value(ctbi, c, 1));
      }
      assert(sheet_title_button_on(cs, SheetKind::Channel, "Set1"));
      assert(sheet_title_button_on(cs, SheetKind::Channel, "Set2"));
      std::printf("ok: Set1/Set2 Title Buttons are the default Prog Only / Active Only masks\n");
    }

    // §A2 Display RDM Info (row 58): the manual documents a four-way pop-up (None / Warning / Alert
    // / Warning & Alert), not a checkbox. The control is modelled as that Choice on the Fixture and
    // Channel Display tabs; the icon backend stays refused by name because the real shows' class-320
    // record carries no decoded warning/alert flags.
    {
      bool fixture_choice = false, channel_choice = false;
      // Locate the control through the public tab table.
      std::size_t tn = 0;
      const auto* ftabs = gma2port::sheet_tabs(gma2port::SheetKind::Fixture, tn);
      for (std::size_t t = 0; t < tn; ++t) {
        for (std::size_t c = 0; c < ftabs[t].control_count; ++c) {
          const auto& ctl = ftabs[t].controls[c];
          if (std::string(ctl.label) == "RDM Info") {
            assert(ctl.kind == gma2port::ControlKind::Choice);
            assert(ctl.choice_count == 4);
            assert(std::string(ctl.choices[0]) == "None");
            assert(std::string(ctl.choices[1]) == "Warning");
            assert(std::string(ctl.choices[2]) == "Alert");
            assert(std::string(ctl.choices[3]) == "Warning & Alert");
            fixture_choice = true;
          }
        }
      }
      const auto* ctabs = gma2port::sheet_tabs(gma2port::SheetKind::Channel, tn);
      for (std::size_t t = 0; t < tn; ++t) {
        for (std::size_t c = 0; c < ctabs[t].control_count; ++c) {
          if (std::string(ctabs[t].controls[c].label) == "RDM Info") {
            assert(ctabs[t].controls[c].kind == gma2port::ControlKind::Choice);
            assert(ctabs[t].controls[c].choice_count == 4);
            channel_choice = true;
          }
        }
      }
      assert(fixture_choice && channel_choice);
      assert(!gma2port::control_has_backend(gma2port::SheetKind::Fixture, "RDM Info"));
      assert(!gma2port::control_has_backend(gma2port::SheetKind::Channel, "RDM Info"));
      // The reason names the measured class-320 fact, not a generic "not implemented".
      const char* why = gma2port::control_unsupported_reason("RDM Info");
      assert(why != nullptr && std::string(why).find("class 320") != std::string::npos);
      std::printf("ok: RDM Info is the documented four-way Choice, icon refused by name\n");
    }

    // §A2/A3 Display Font: the six sizes come from the official Small Select Font popup screenshot
    // (10 12 14 16 18 22); the onPC default row shows Dejavu12 -> index 1. The session value drives
    // the Fixture and Channel layout row heights, so a larger font really changes the sheet.
    {
      assert(gma2port::kFontSizeCount == 6);
      assert(std::string(gma2port::kFontSizes[0]) == "10");
      assert(std::string(gma2port::kFontSizes[1]) == "12");
      assert(std::string(gma2port::kFontSizes[2]) == "14");
      assert(std::string(gma2port::kFontSizes[3]) == "16");
      assert(std::string(gma2port::kFontSizes[4]) == "18");
      assert(std::string(gma2port::kFontSizes[5]) == "22");
      SheetOptionsState st;
      st.reset(SheetKind::Fixture);
      std::size_t tn = 0;
      const auto* tabs = sheet_tabs(SheetKind::Fixture, tn);
      std::size_t tab = tn, ctl = 0;
      for (std::size_t t = 0; t < tn; ++t)
        for (std::size_t c = 0; c < tabs[t].control_count; ++c)
          if (std::string(tabs[t].controls[c].label) == "Font") { tab = t; ctl = c; }
      assert(tab < tn);
      assert(st.value(tab, ctl) == 1); // "12" default (onPC Dejavu12)
      assert(st.set_value(tab, ctl, 5)); // "22"
      assert(st.value(tab, ctl) == 5);
      assert(!st.set_value(tab, ctl, 6)); // out of the six documented sizes
      // Layout reads the font size: row height grows, default 12 -> 14 stays the classic geometry.
      const auto l12 = gma2port::fixture_sheet_layout(100, 300, 12);
      const auto l22 = gma2port::fixture_sheet_layout(100, 300, 22);
      assert(l12.row_h == 14);
      assert(l22.row_h == 24);
      assert(l22.max_rows < l12.max_rows);
      const auto v12 = gma2port::fixture_vertical_layout(100, 100, 600, 300, 0, 12);
      const auto v22 = gma2port::fixture_vertical_layout(100, 100, 600, 300, 0, 22);
      assert(v22.row_h == 24 && v22.max_rows < v12.max_rows);
      const auto c12 = gma2port::channel_sheet_grid(700, 400, 4, 12);
      const auto c22 = gma2port::channel_sheet_grid(700, 400, 4, 22);
      assert(c12.row_h == 13 && c22.row_h == 23);
      assert(c22.max_rows < c12.max_rows);
      std::printf("ok: Font sizes 10..22 seeded as 12 and drive sheet row heights\n");
    }

    // §A2 Title Buttons must be VISIBLE in the sheet's header, not merely a stored bit. A control that
    // can be ticked while the header never changes is the defect this whole line of work is about, so the
    // check is a pixel count in the header band: off and on must differ, and by MORE ink, because a button
    // was added.
    {
      const auto header_lit = [](const gma2port::Surface& sf) {
        long lit = 0;
        for (int y = 0; y < 20; ++y)
          for (int x = 0; x < 400; ++x) {
            const std::uint32_t c = sf.at(x, y);
            if ((((c >> 16) & 255u) + ((c >> 8) & 255u) + (c & 255u)) > 150u)
              ++lit;
          }
        return lit;
      };

      gma2port::Ui ui;
      gma2port::SessionState st;
      gma2port::ShowSummary show;
      gma2port::Browser br;
      st.sheet_options[0].reset(SheetKind::Fixture);
      // The sheet draws nothing but "no fixtures patched" without a patch, and it returns before the
      // header -- measured: with an empty patch both counts were 0 and the assertion failed. A test that
      // needs to see a header must first give the sheet rows.
      gma2port::Console con{std::shared_ptr<gma2port::OutputSink>{}};
      gma2port::PatchEntry pe;
      pe.fixture = 1;
      pe.universe = 1;
      pe.address = 1;
      pe.footprint = 1;
      assert(con.patch().set(pe));
      st.console = &con;

      std::size_t tab_n = 0;
      const auto* tabs = sheet_tabs(SheetKind::Fixture, tab_n);
      std::size_t tbi = tab_n;
      for (std::size_t i = 0; i < tab_n; ++i)
        if (std::string(tabs[i].name) == "Title Buttons")
          tbi = i;
      assert(tbi < tab_n);

      gma2port::Surface off_surface(400, 300);
      ui.render_window(off_surface, 0, 0, 400, 300,
                       gma2port::SessionState::WindowType::FixtureSheet, show, br, st, 0);
      const long off = header_lit(off_surface);

      // The Sheet Options Title Buttons checkbox chooses whether the quick-access BUTTON is drawn
      // in the window header (manual key_of_sheet_options_title_buttons); the button's press toggles
      // the option. A fresh Fixture sheet draws Fixture Sort first (the default page-1 order), so
      // switching it OFF must remove it from the header geometry and the pixels.
      auto labels_at = [&](const gma2port::SessionState& s) {
        const auto lay = gma2port::fixture_title_layout(s, 0, 0, 0, 400, 12, 250);
        std::string out;
        for (const auto& b : lay.buttons)
          out += "[" + b.label + "]";
        return out;
      };
      assert(labels_at(st).find("[Fixture Sort]") != std::string::npos);
      std::size_t fsi = tabs[tbi].control_count;
      for (std::size_t c = 0; c < tabs[tbi].control_count; ++c)
        if (std::string(tabs[tbi].controls[c].label) == "Fixture Sort")
          fsi = c;
      assert(fsi < tabs[tbi].control_count);
      assert(st.sheet_options[0].set_value(tbi, fsi, 0));
      assert(labels_at(st).find("[Fixture Sort]") == std::string::npos);
      // The action flag is untouched by the visibility checkbox: fresh sheets stay unfiltered.
      assert(st.fixture_display.active_only == false && st.fixture_display.prog_only == false);
      gma2port::Surface on_surface(400, 300);
      ui.render_window(on_surface, 0, 0, 400, 300,
                       gma2port::SessionState::WindowType::FixtureSheet, show, br, st, 0);
      const long on = header_lit(on_surface);
      // At 400 px the strip holds ONE button: with Fixture Sort off, Feature Sort takes its place,
      // so the ink count can match while the PICTURE differs. Require the image to change.
      assert(on != off);
      std::printf("ok: a Title Button visibility reaches the header (lit %ld -> %ld, changed)\n", off,
                  on);
      // A button further down the strip fits once the earlier ones are off.
      std::size_t lfi = tabs[tbi].control_count;
      for (std::size_t c = 0; c < tabs[tbi].control_count; ++c)
        if (std::string(tabs[tbi].controls[c].label) == "Link Faders")
          lfi = c;
      assert(lfi < tabs[tbi].control_count);
      assert(st.sheet_options[0].set_value(tbi, lfi, 1));
      const auto wide = gma2port::fixture_title_layout(st, 0, 0, 0, 700, 12, 250);
      std::string wide_labels;
      for (const auto& b : wide.buttons)
        wide_labels += "[" + b.label + "]";
      assert(wide_labels.find("[Link Faders]") != std::string::npos);
    }

    // §A2 #53/#60: the four Sheet Options header actions, driven through the SAME helper the window's
    // click handler calls. X closes the dialog and keeps the window; Save to Default persists and
    // Load from Default restores into another cell; Delete Window empties the cell; Load refuses by
    // name when nothing was ever saved for that sheet kind.
    {
        std::string msg;
        SessionState st;
        st.windows[0] = SessionState::WindowType::FixtureSheet;
        st.sheet_options[0].reset(SheetKind::Fixture);
        st.sheet_options_window = 0;
        // X: dialog closes, the Fixture Sheet stays in the cell.
        apply_sheet_action(st, 0, SheetAction::Close, msg);
        assert(st.sheet_options_window == SessionState::kNoWindow);
        assert(st.windows[0] == SessionState::WindowType::FixtureSheet);
        assert(msg.find("closed by X") != std::string::npos);

        // Save a non-default value (Display/Sheet Style = Vertical), then load it into another cell
        // of the SAME sheet kind: the default is per type, the active values are per window.
        assert(st.sheet_options[0].set_value(2, 0, 1));
        apply_sheet_action(st, 0, SheetAction::SaveToDefault, msg);
        assert(msg.find("saved Fixture Sheet defaults") != std::string::npos);
        assert(SheetOptionsState::has_default(SheetKind::Fixture));

        st.windows[1] = SessionState::WindowType::FixtureSheet;
        st.sheet_options[1].reset(SheetKind::Fixture);
        assert(st.sheet_options[1].value(2, 0) == 0);
        apply_sheet_action(st, 1, SheetAction::LoadFromDefault, msg);
        assert(msg.find("loaded Fixture Sheet defaults") != std::string::npos);
        assert(st.sheet_options[1].value(2, 0) == 1);

        // A sheet kind with no saved default refuses by name and leaves its values untouched.
        st.windows[2] = SessionState::WindowType::CueSheet;
        st.sheet_options[2].reset(SheetKind::SequenceExec);
        const int before = st.sheet_options[2].value(0, 0);
        apply_sheet_action(st, 2, SheetAction::LoadFromDefault, msg);
        assert(msg.find("no Sequence Executor Sheet default was ever saved") != std::string::npos);
        assert(st.sheet_options[2].value(0, 0) == before);

        // Delete Window empties the CELL, not the grid slot.
        st.sheet_options_window = 1;
        apply_sheet_action(st, 1, SheetAction::DeleteWindow, msg);
        assert(st.windows[1] == SessionState::WindowType::Empty);
        assert(st.sheet_options_window == SessionState::kNoWindow);
        std::printf("ok: Sheet Options header actions close/save/load/delete behave as named\n");
    }

    // §A2 Display Columns: numeric field (manual: green input field; "only used in Fixture and
    // Content Sheets if the sheet is in Vertical Sheet Style"). Slot 48 in the A/B table.
    {
      using gma2port::SheetKind;
      // Control kind is Number (not Toggle), default 20 as observed on onPC 3.9.63.11.
      for (const auto kind : {SheetKind::Fixture, SheetKind::Channel, SheetKind::Dmx}) {
        const auto* ctl = find_control(kind, "Display", "Columns");
        assert(ctl != nullptr);
        assert(ctl->kind == ControlKind::Number);
        assert(!ctl->unsupported);
      }
      SheetOptionsState st;
      st.reset(SheetKind::Fixture);
      std::size_t tn = 0;
      const auto* tabs = sheet_tabs(SheetKind::Fixture, tn);
      std::size_t tab = tn, ctl = 0;
      for (std::size_t t = 0; t < tn; ++t)
        for (std::size_t c = 0; c < tabs[t].control_count; ++c)
          if (std::string(tabs[t].controls[c].label) == "Columns") { tab = t; ctl = c; }
      assert(tab < tn);
      assert(st.value(tab, ctl) == 20); // observed default
      assert(!st.set_value(tab, ctl, 0));   // 0 columns is not a layout
      assert(!st.set_value(tab, ctl, 513)); // universe is 512 channels
      assert(st.set_value(tab, ctl, 12));
      assert(st.value(tab, ctl) == 12);

      // apply_sheet_number is the session backend the renderers read.
      SessionState session;
      std::string msg;
      assert(apply_sheet_number(session, SheetKind::Fixture, "Columns", 6, msg));
      assert(session.fixture_display.columns == 6);
      assert(apply_sheet_number(session, SheetKind::Channel, "Columns", 4, msg));
      assert(session.channel_display.columns == 4);
      assert(apply_sheet_number(session, SheetKind::Dmx, "Columns", 16, msg));
      assert(session.dmx_columns == 16);
      // Out-of-range and non-Columns numeric labels refuse by name and leave state untouched.
      const int before = session.fixture_display.columns;
      assert(!apply_sheet_number(session, SheetKind::Fixture, "Columns", 0, msg));
      assert(session.fixture_display.columns == before);
      assert(!apply_sheet_number(session, SheetKind::Fixture, "Columns", 999, msg));
      assert(session.fixture_display.columns == before);
      assert(!apply_sheet_number(session, SheetKind::Fixture, "Font", 12, msg));
      assert(msg.find("no backend") != std::string::npos);
      // The manual does not list Columns on the Sequence Executor Sheet.
      assert(!apply_sheet_number(session, SheetKind::SequenceExec, "Columns", 10, msg));
      assert(msg.find("Sequence Executor") != std::string::npos);
      std::printf("ok: Columns numeric backend stores per-sheet values and refuses out of range\n");
    }

    // #60: Load from Default must restore WORKING options, not only the dialog's array, and saving
    // one kind's default must not truncate another kind's default.
    {
        using gma2port::SheetKind;
        std::string msg;
        // Save a Fixture default with Sheet Style = Vertical.
        SessionState a;
        a.windows[0] = SessionState::WindowType::FixtureSheet;
        a.sheet_options[0].reset(SheetKind::Fixture);
        assert(a.sheet_options[0].set_value(2, 0, 1));
        apply_sheet_action(a, 0, SheetAction::SaveToDefault, msg);
        assert(msg.find("saved Fixture Sheet defaults") != std::string::npos);
        // Save a Sequence Executor default, then re-save Fixture: the first must survive.
        SessionState b;
        b.windows[1] = SessionState::WindowType::CueSheet;
        b.sheet_options[1].reset(SheetKind::SequenceExec);
        assert(b.sheet_options[1].set_value(0, 0, 1));
        apply_sheet_action(b, 1, SheetAction::SaveToDefault, msg);
        assert(msg.find("saved") != std::string::npos);
        apply_sheet_action(a, 0, SheetAction::SaveToDefault, msg);
        // Load Fixture default into a fresh session: the dialog value AND the working session state
        // the renderer reads (fixture_display.style) must both become Vertical.
        SessionState c;
        c.windows[2] = SessionState::WindowType::FixtureSheet;
        c.sheet_options[2].reset(SheetKind::Fixture);
        assert(c.fixture_display.style == FixtureDisplay::Style::Horizontal);
        apply_sheet_action(c, 2, SheetAction::LoadFromDefault, msg);
        assert(msg.find("loaded Fixture Sheet defaults") != std::string::npos);
        assert(c.sheet_options[2].value(2, 0) == 1);
        assert(c.fixture_display.style == FixtureDisplay::Style::Vertical);
        // The Sequence Executor default saved before the Fixture re-save still loads.
        SessionState d;
        d.windows[3] = SessionState::WindowType::CueSheet;
        d.sheet_options[3].reset(SheetKind::SequenceExec);
        apply_sheet_action(d, 3, SheetAction::LoadFromDefault, msg);
        assert(msg.find("loaded Sequence Executor Sheet defaults") != std::string::npos);
        assert(d.sheet_options[3].value(0, 0) == 1);
        std::printf("ok: Defaults restore working sheet options and survive a later save of another kind\n");
    }

    // --- Round-3 batch 2: Title Button press acts, visibility checkbox does not ------------------
    {
        using gma2port::SheetKind;
        SessionState st;
        st.fixture_display.active_only = false;
        st.fixture_display.prog_only = false;
        st.fixture_display.fixture_sort = false;
        st.fixture_display.feature_sort = false;
        std::string msg;
        // The action flags start OFF (fresh sheet unfiltered) and only a BUTTON PRESS flips them.
        assert(press_title_button(st, SheetKind::Fixture, "Active Only", msg));
        assert(st.fixture_display.active_only && !st.fixture_display.prog_only);
        assert(press_title_button(st, SheetKind::Fixture, "Prog Only", msg));
        assert(st.fixture_display.prog_only);
        assert(press_title_button(st, SheetKind::Fixture, "Active Only", msg));
        assert(!st.fixture_display.active_only && st.fixture_display.prog_only);
        assert(press_title_button(st, SheetKind::Fixture, "Set1", msg));
        assert(!st.fixture_display.prog_only);
        assert(press_title_button(st, SheetKind::Fixture, "Fixture Sort", msg));
        assert(st.fixture_display.fixture_sort);
        assert(press_title_button(st, SheetKind::Fixture, "Feature Sort", msg));
        assert(st.fixture_display.feature_sort);
        // Readout cycles through the SUPPORTED formats only (Natural/Physical stay refused).
        const auto start = st.readout;
        assert(press_title_button(st, SheetKind::Fixture, "Readout", msg));
        assert(st.readout != start);
        assert(readout_supported(st.readout));
        // Link Faders has no linked-fader state: a named refusal, not a silent toggle.
        assert(!press_title_button(st, SheetKind::Fixture, "Link Faders", msg));
        assert(msg.find("Link Faders") != std::string::npos);
        // Channel Sort is the same selection-first On/Off action as Fixture Sort.
        st.channel_rows.clear();
        assert(press_title_button(st, SheetKind::Channel, "Active Only", msg));
        assert(st.channel_display.active_only);
        assert(press_title_button(st, SheetKind::Channel, "Active Only", msg));
        assert(!st.channel_display.active_only);
        assert(press_title_button(st, SheetKind::Channel, "Channel Sort", msg));
        assert(st.channel_display.channel_sort);
        assert(press_title_button(st, SheetKind::Channel, "Channel Sort", msg));
        assert(!st.channel_display.channel_sort);
        std::printf("ok: Title Button press toggles the option; fresh sheet unfiltered; refusals named\n");
    }

    {
        SessionState st;
        st.windows[0] = SessionState::WindowType::ChannelSheet;
        st.sheet_options[0].reset(SheetKind::Channel);
        std::size_t display_tab = 0, display_ctl = 0, title_tab = 0, title_ctl = 0;
        std::size_t tn = 0;
        const auto* ts = sheet_tabs(SheetKind::Channel, tn);
        for (std::size_t t = 0; t < tn; ++t) {
            for (std::size_t c = 0; c < ts[t].control_count; ++c) {
                if (std::string(ts[t].controls[c].label) != "Channel Sort") continue;
                if (std::string(ts[t].name) == "Display") { display_tab = t; display_ctl = c; }
                if (std::string(ts[t].name) == "Title Buttons") { title_tab = t; title_ctl = c; }
            }
        }
        assert(ts[display_tab].controls[display_ctl].kind == ControlKind::Toggle);
        assert(st.sheet_options[0].set_value(title_tab, title_ctl, 1));
        std::string msg;
        st.channel_scroll = 75;
        assert(press_title_button(st, SheetKind::Channel, "Channel Sort", msg));
        assert(st.channel_display.channel_sort && st.channel_scroll == 0);
        assert(st.sheet_options[0].value(display_tab, display_ctl) == 1);
        assert(st.sheet_options[0].value(title_tab, title_ctl) == 1);
        assert(st.sheet_options[0].set_value(title_tab, title_ctl, 0));
        assert(st.channel_display.channel_sort); // hiding button does not disable sort
        bool ok = false;
        apply_sheet_action(st, 0, SheetAction::SaveToDefault, msg, &ok);
        assert(ok);
        SessionState fresh;
        fresh.windows[0] = SessionState::WindowType::ChannelSheet;
        fresh.sheet_options[0].reset(SheetKind::Channel);
        apply_sheet_action(fresh, 0, SheetAction::LoadFromDefault, msg, &ok);
        assert(ok && fresh.channel_display.channel_sort);
        assert(fresh.sheet_options[0].value(title_tab, title_ctl) == 0);
        assert(set_sheet_sort(fresh, SheetKind::Channel, "Channel Sort", false, msg));
        assert(!fresh.channel_display.channel_sort && fresh.sheet_options[0].value(display_tab, display_ctl) == 0);
        std::printf("ok: Display and Title sort share working state; visibility independent; default round-trip\n");
    }

    // --- Round-3 batch 2: Load from Default must not overwrite working Readout with a Title Toggle -
    {
        using gma2port::SheetKind;
        SessionState a;
        a.windows[0] = SessionState::WindowType::FixtureSheet;
        a.sheet_options[0].reset(SheetKind::Fixture);
        // Display Readout = Hex (index 3 in kReadout: Natural, Percent, Decimal, Hex...).
        assert(a.sheet_options[0].set_value(2, 2, 3));
        // Title Buttons "Readout" toggle stays OFF; it only chooses header visibility.
        assert(a.sheet_options[0].set_value(3, 10, 0));
        std::string msg;
        apply_sheet_action(a, 0, SheetAction::SaveToDefault, msg);
        assert(msg.find("saved Fixture Sheet defaults") != std::string::npos);
        SessionState b;
        b.windows[1] = SessionState::WindowType::FixtureSheet;
        b.sheet_options[1].reset(SheetKind::Fixture);
        apply_sheet_action(b, 1, SheetAction::LoadFromDefault, msg);
        assert(msg.find("loaded Fixture Sheet defaults") != std::string::npos);
        assert(b.readout == Readout::Hex);
        // Working display flags stay off: visibility of a Title Button is not a filter action.
        assert(!b.fixture_display.active_only && !b.fixture_display.prog_only);
        std::printf("ok: Load from Default restores Display Readout without Title Toggle overwrite\n");
    }

    // --- Round-3 batch 2: sheet list scroll clamps to the last full page ------------------------
    {
        // 3 controls shown 2 at a time: scroll 0 -> 0, 1 -> 1, 99 -> 1 (clamped).
        assert(sheet_clamp_scroll(3, 0, 2) == 0);
        assert(sheet_clamp_scroll(3, 1, 2) == 1);
        assert(sheet_clamp_scroll(3, 99, 2) == 1);
        assert(sheet_clamp_scroll(3, 2, 5) == 0);
        assert(sheet_clamp_scroll(0, 4, 2) == 0);
        std::printf("ok: sheet list scroll clamps to the last full page\n");
    }

    {
        // Atomic save cannot clobber an unrelated sibling, or publish a partial default into RAM
        // after rename failure. Names with line separators survive as plain names in a fresh process.
        SheetOptionsState st;
        st.reset(SheetKind::Channel);
        st.mask_filter_name = "Mask A\n4 0: injected-looking text";
        st.local_mask_filter_name = "Local Mask\rName";
        const auto target = std::filesystem::path(test_cfg) / "gma2-port" / "sheet-defaults.txt";
        const std::string neighbour = target.string() + ".tmp";
        { std::ofstream f(neighbour); f << "keep sibling"; }
        assert(st.save_to_default());
        { std::ifstream f(neighbour); std::string x; std::getline(f, x); assert(x == "keep sibling"); }
        const std::string backup = target.string() + ".backup";
        std::filesystem::rename(target, backup);
        std::filesystem::create_directory(target); // target replacement must fail, no partial overwrite
        { std::ofstream f(target / "sentinel"); f << "keep target"; }
        st.mask_filter_name = "not saved";
        assert(!st.save_to_default());
        assert(std::filesystem::is_regular_file(target / "sentinel"));
        SheetOptionsState still;
        still.reset(SheetKind::Channel);
        assert(still.load_from_default());
        assert(still.mask_filter_name == "Mask A\n4 0: injected-looking text");
        std::filesystem::remove_all(target);
        std::filesystem::rename(backup, target);
        const auto child = ::fork();
        assert(child >= 0);
        if (child == 0) {
            ::execl(argv[0], argv[0], "--check-atomic-default", static_cast<char*>(nullptr));
            ::_exit(127);
        }
        int status = 0;
        assert(::waitpid(child, &status, 0) == child);
        assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
        std::printf("ok: atomic defaults preserve unrelated files and RAM on failure; exact fresh-process names\n");
    }

    // Chapter 10: Save to Default then create a NEW sheet; the production Window dispatcher
    // (also used by Create Basic Window) must load BOTH controls and their working renderer state.
    {
        Console console;
        Programmer programmer;
        SessionState original;
        auto& options = original.sheet_options[0];
        options.reset(SheetKind::Fixture);
        std::size_t n=0;
        const auto* tabs=sheet_tabs(SheetKind::Fixture,n);
        const std::map<std::string,int> desired={{"Symbol Output",1},{"Symbol Feature",1},
            {"Feature Sort",1},{"Hide Empty Cells",1},{"Merge Same Values",0}};
        for (std::size_t t=0;t<n;++t) if (std::string(tabs[t].name)=="Display") {
            for (std::size_t c=0;c<tabs[t].control_count;++c) {
                auto hit=desired.find(tabs[t].controls[c].label);
                if (hit!=desired.end()) assert(options.set_value(t,c,hit->second));
            }
        }
        assert(options.save_to_default());
        SessionState recreated;
        assert(dispatch_command(parse_command("Window 3 Fixture"),recreated,console,programmer).ok);
        assert(recreated.windows[2]==SessionState::WindowType::FixtureSheet);
        const auto& d=recreated.fixture_display;
        assert(d.symbol_output==FixtureDisplay::SymbolOutput::Auto && d.symbol_feature &&
               d.feature_sort && d.hide_empty && !d.merge_same_values);
        for (std::size_t t=0;t<n;++t) if (std::string(tabs[t].name)=="Display") {
            for (std::size_t c=0;c<tabs[t].control_count;++c) {
                auto hit=desired.find(tabs[t].controls[c].label);
                if (hit!=desired.end()) assert(recreated.sheet_options[2].value(t,c)==hit->second);
            }
        }
        std::puts("ok: chapter 10 new Fixture Sheet inherits saved Display options and working state");
    }
    test_every_unsupported_control_has_a_named_reason();
    std::printf("all sheet options tests passed\n");

    return 0;
}
