// Pool semantics (§B4): a cell responds to the CURRENT hardware command, and a pool is not a uniform
// row of Go buttons.
//
// The spec's Group Pool example is the model:
//   click existing group -> select its fixtures; Store+cell -> store; Delete+cell -> delete;
//   Copy+source+target -> copy; Move+source+target -> move; Edit+cell -> edit.
// "Не реализовывай все пулы как одинаковый набор кнопок Go."
#include "gma2port/pool.hpp"
#include "gma2port/show_summary.hpp"
#include "gma2/record.hpp"
#include "gma2port/programmer.hpp"
// The pixel test renders a pool window, so it needs the renderer and the session state.
#include "gma2port/browser.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/ui.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using namespace gma2port;

namespace {
using Bytes=std::vector<std::byte>;
void put(Bytes&b,std::uint64_t n,unsigned width=4){for(unsigned i=0;i<width;++i)b.push_back(static_cast<std::byte>((n>>(i*8U))&255U));}
void finish(Bytes&b,std::size_t p){for(unsigned i=0;i<8;++i)b.at(p+i)=static_cast<std::byte>((b.size()>>(8*i))&255);}
std::size_t start(Bytes&b,unsigned cls,unsigned padding){put(b,cls);auto p=b.size();put(b,0,8);b.resize(b.size()+padding);return p;}
gma2::Container effect_fixture(bool malformed=false){
    Bytes b;for(char c:std::string("MA DATA"))b.push_back(static_cast<std::byte>(c));b.push_back({});put(b,0x03093f0b);
    auto collect=start(b,79,24);put(b,1);auto pool=start(b,80,24);put(b,131);
    for(int i=1;i<=131;++i){
        if(i!=5&&i!=77&&i!=129){put(b,0);continue;}
        auto item=start(b,malformed&&i==77?82:81,48);
        std::string name=i==129?"":"Synthetic effect";put(b,name.size());for(char c:name)b.push_back(static_cast<std::byte>(c));finish(b,item);
    }
    finish(b,pool);finish(b,collect);return {gma2::parse_header(b),b,false};
}
}
int main() {
    {
        auto c=effect_fixture();std::vector<gma2::TreeNode> roots;
        for(const auto&r:gma2::index_show_roots(c))roots.push_back({r,{}});
        auto items=decode_effect_pool(c,roots);
        assert(items.size()==131&&items[0].name.empty()&&items[4].number=="5"&&items[4].name=="Synthetic effect");
        assert(items[76].number=="77"&&items[76].name==items[4].name); // duplicate name, distinct slot
        assert(items[128].number=="129"&&!items[128].name.empty()&&items[129].name.empty()); // occupied, unreadable label
        auto bad=effect_fixture(true);roots.clear();for(const auto&r:gma2::index_show_roots(bad))roots.push_back({r,{}});
        assert(decode_effect_pool(bad,roots).empty());
        assert(is_grid_pool(PoolKind::Effect)&&base_pool_kind(PoolKind::Effect)==PoolKind::Effect);
    }

    // --- the pool kinds and their parser keywords -------------------------------------------
    {
        assert(std::string(pool_kind_name(PoolKind::Group)) == "Group");
        assert(std::string(pool_kind_keyword(PoolKind::Group)) == "group");
        assert(std::string(pool_kind_keyword(PoolKind::Preset)) == "preset");
        assert(std::string(pool_kind_keyword(PoolKind::Sequence)) == "sequence");
        // Window spellings resolve to a distinct kind for every pool: the offscreen replay and
        // the live window share this table, so `Window 1 Group` / `Window 1 Macro` cannot both
        // open a default-kind Pool window with identical pixels.
        PoolKind k;
        assert(pool_kind_from_name("Group", k) && k == PoolKind::Group);
        assert(pool_kind_from_name("GROUPS", k) && k == PoolKind::Group);
        assert(pool_kind_from_name("macro", k) && k == PoolKind::Macro);
        assert(pool_kind_from_name("Effects", k) && k == PoolKind::Effect);
        assert(pool_kind_from_name("Timer", k) && k == PoolKind::Timer);
        assert(pool_kind_from_name("Preset", k) && k == PoolKind::Preset);
        assert(pool_kind_from_name("Sequence", k) && k == PoolKind::Sequence);
        assert(pool_kind_from_name("FixturePool", k) && k == PoolKind::Fixture);
        assert(!pool_kind_from_name("Stage View", k));
        assert(!pool_kind_from_name("", k));
        std::printf("ok: pool kinds carry real parser keywords\n");
    }

    // --- ONLY a sequence pool has a Go -----------------------------------------------------
    // A group, preset, macro, effect, fixture and timer have no playhead. A pool that drew Go on all of
    // them is exactly the uniform fake the spec forbids.
    {
        assert(pool_kind_has_go(PoolKind::Sequence));
        assert(!pool_kind_has_go(PoolKind::Group));
        assert(!pool_kind_has_go(PoolKind::Preset));
        assert(!pool_kind_has_go(PoolKind::Macro));
        assert(!pool_kind_has_go(PoolKind::Effect));
        assert(!pool_kind_has_go(PoolKind::Fixture));
        assert(!pool_kind_has_go(PoolKind::Timer));
        std::printf("ok: only the sequence pool offers Go\n");
    }

    // --- pending verbs parse, case-insensitively -------------------------------------------
    {
        assert(pending_verb_from_word("Store") == PendingVerb::Store);
        assert(pending_verb_from_word("DELETE") == PendingVerb::Delete);
        assert(pending_verb_from_word("copy") == PendingVerb::Copy);
        assert(pending_verb_from_word("move") == PendingVerb::Move);
        assert(pending_verb_from_word("edit") == PendingVerb::Edit);
        assert(pending_verb_from_word("update") == PendingVerb::Update);
        assert(pending_verb_from_word("off") == PendingVerb::Off);
        assert(pending_verb_from_word("") == PendingVerb::None);
        assert(pending_verb_from_word("frobnicate") == PendingVerb::None);
        std::printf("ok: the eight pending verbs are recognised, unknown words are not\n");
    }

    // --- the Group Pool example from the spec, action by action ----------------------------
    {
        // click an existing group -> select
        auto r = pool_click(PoolKind::Group, PendingVerb::None, true);
        assert(r.action == PoolAction::Select);
        // Store + cell -> store (works even into an empty cell: it creates one)
        r = pool_click(PoolKind::Group, PendingVerb::Store, false);
        assert(r.action == PoolAction::Store);
        // Delete + cell -> delete
        r = pool_click(PoolKind::Group, PendingVerb::Delete, true);
        assert(r.action == PoolAction::Delete);
        // Copy + source -> takes a source and waits for a target
        r = pool_click(PoolKind::Group, PendingVerb::Copy, true);
        assert(r.action == PoolAction::Copy);
        assert(r.expects_target);
        // Move + source -> same contract
        r = pool_click(PoolKind::Group, PendingVerb::Move, true);
        assert(r.action == PoolAction::Move);
        assert(r.expects_target);
        // Edit + cell -> edit
        r = pool_click(PoolKind::Group, PendingVerb::Edit, true);
        assert(r.action == PoolAction::Edit);
        std::printf("ok: the Group Pool follows the documented six interactions\n");
    }

    // --- acting on an EMPTY cell refuses with a reason, never a silent success -------------
    {
        auto r = pool_click(PoolKind::Group, PendingVerb::None, false);
        assert(r.action == PoolAction::Refused);
        assert(r.reason != nullptr && std::strlen(r.reason) > 0);

        r = pool_click(PoolKind::Group, PendingVerb::Delete, false);
        assert(r.action == PoolAction::Refused);
        r = pool_click(PoolKind::Group, PendingVerb::Copy, false);
        assert(r.action == PoolAction::Refused);
        r = pool_click(PoolKind::Group, PendingVerb::Move, false);
        assert(r.action == PoolAction::Refused);
        r = pool_click(PoolKind::Group, PendingVerb::Edit, false);
        assert(r.action == PoolAction::Refused);
        std::printf("ok: an empty cell refuses select/delete/copy/move/edit with a reason\n");
    }

    // --- Update and Off do NOT apply everywhere --------------------------------------------
    // This is the anti-uniformity rule: a pool that accepted every verb would be the same buttons
    // pretending to be different pools.
    {
        // Update applies to presets and cues...
        assert(pool_click(PoolKind::Preset, PendingVerb::Update, true).action == PoolAction::Edit);
        assert(pool_click(PoolKind::Sequence, PendingVerb::Update, true).action == PoolAction::Edit);
        // ...and not to a group or a macro.
        assert(pool_click(PoolKind::Group, PendingVerb::Update, true).action == PoolAction::Refused);
        assert(pool_click(PoolKind::Macro, PendingVerb::Update, true).action == PoolAction::Refused);

        // Off applies to a sequence (an executor can be released), not to a group.
        assert(pool_click(PoolKind::Sequence, PendingVerb::Off, true).action == PoolAction::Select);
        assert(pool_click(PoolKind::Group, PendingVerb::Off, true).action == PoolAction::Refused);
        std::printf("ok: Update and Off are refused outside the pools they belong to\n");
    }

    // --- a macro cell RUNS on a plain click ------------------------------------------------
    {
        const auto r = pool_click(PoolKind::Macro, PendingVerb::None, true);
        assert(r.action == PoolAction::Select); // recall/run, not "select for editing"
        std::printf("ok: a macro cell runs on a plain click\n");
    }

    // --- every action has a name -----------------------------------------------------------
    {
        assert(std::string(pool_action_name(PoolAction::Select)) == "Select");
        assert(std::string(pool_action_name(PoolAction::Refused)) == "Refused");
        std::printf("ok: pool actions are named for tracing\n");
    }

    // --- §A1: a relabelled element shows its NEW name in the pool --------------------------
    // `Label Group 1 "Front"` used to succeed and leave the pool showing the old name, because the
    // label lived in the Programmer and the pool read only the show. A command that reports success
    // and changes nothing visible is the "stored but never read" defect in its most misleading form.
    {
        gma2port::Programmer prog;
        assert(prog.group_label(1).empty());
        prog.label_group(1, "Front");
        assert(prog.group_label(1) == "Front");
        // A group the operator never relabelled still answers empty, so the renderer knows to fall
        // back to the name the show carries instead of drawing a blank.
        assert(prog.group_label(2).empty());
        // Relabelling twice replaces rather than concatenates -- the mistake the cell editor made
        // once, producing "H/L + PresetNEW".
        prog.label_group(1, "Back");
        assert(prog.group_label(1) == "Back");
        std::printf("ok: a relabelled group reports its new label, and only that group\n");
    }

    // --- §A1: a preset label REACHES THE SCREEN ---------------------------------------------
    // The label existing in the Programmer is not the same claim as the label appearing in the pool.
    // Rendering the pool twice and comparing pixels catches the case the model test cannot: a correct
    // store that the renderer never reads. Measured 92 changed pixels.
    {
        gma2port::ShowSummary show;
        gma2port::PoolItem it;
        it.number = "1.2";
        it.name = "oldName";
        show.presets.push_back(it);

        gma2port::Programmer prog;
        gma2port::SessionState st;
        st.programmer = &prog;
        st.pool_kind = gma2port::PoolKind::Preset;

        gma2port::Browser br;
        gma2port::Ui ui;
        gma2port::Surface before(400, 300);
        ui.render_window(before, 0, 0, 400, 300, gma2port::SessionState::WindowType::Pool, show,
                         br, st, 0);

        prog.label_preset(gma2port::Programmer::preset_key(1, 2), "red");
        gma2port::Surface after(400, 300);
        ui.render_window(after, 0, 0, 400, 300, gma2port::SessionState::WindowType::Pool, show, br,
                         st, 0);

        long changed = 0;
        for (int y = 0; y < 300; ++y)
            for (int x = 0; x < 400; ++x)
                if (before.at(x, y) != after.at(x, y))
                    ++changed;
        assert(changed > 0);
        std::printf("ok: a labelled preset changes the pool's pixels (%ld px)\n", changed);
    }

    // Actual effect-card renderer: a native hole must match the empty grid, but
    // a structurally occupied native record paints its own card and warning.
    {
        ShowSummary empty,occupied;
        occupied.effects={{"1","",false},{"2","Synthetic card",false}};
        SessionState st;st.window_pool_kind[0]=PoolKind::Effect;
        Browser br;Ui ui;Surface a(400,300),b(400,300);
        ui.render_window(a,0,0,400,300,SessionState::WindowType::Pool,empty,br,st,0,0);
        ui.render_window(b,0,0,400,300,SessionState::WindowType::Pool,occupied,br,st,0,0);
        const auto grid=pool_grid_layout({0,0,400,300});
        const auto count_diff=[&](Rect r){int n=0;for(int y=r.y;y<r.y+r.h;++y)for(int x=r.x;x<r.x+r.w;++x)n+=a.at(x,y)!=b.at(x,y);return n;};
        assert(count_diff(pool_grid_rect(grid,0))==0);
        assert(count_diff(pool_grid_rect(grid,1))>0);
    }

    // --- #23: two Pool WINDOWS of different kinds must NOT show the same content -------------
    {
        gma2port::ShowSummary show;
        gma2port::PoolItem g;
        g.number = "1";
        g.name = "All";
        show.groups.push_back(g);
        gma2port::PoolItem m;
        m.number = "1";
        m.name = "Setup";
        show.macros.push_back(m);
        gma2port::Browser br;
        gma2port::Ui ui;
        gma2port::SessionState st;
        // Window cell 0 = Group pool, cell 1 = Macro pool. Before per-cell kinds both showed
        // whichever session-wide kind was set last, so the two surfaces were pixel-identical.
        st.window_pool_kind[0] = gma2port::PoolKind::Group;
        st.window_pool_kind[1] = gma2port::PoolKind::Macro;
        st.pool_kind = gma2port::PoolKind::Macro;
        assert(st.pool_kind_for(0) == gma2port::PoolKind::Group);
        assert(st.pool_kind_for(1) == gma2port::PoolKind::Macro);
        assert(st.pool_kind_for(gma2port::SessionState::kNoWindow) == gma2port::PoolKind::Macro);
        // Per-window scroll and selection: the two Pool windows do not share them (audit R3 §4.4).
        st.window_pool_scroll[0] = 3;
        st.window_pool_selected[0] = 3;
        assert(st.pool_scroll_for(0) == 3 && st.pool_scroll_for(1) == 0);
        assert(st.pool_selected_for(0) == 3 && st.pool_selected_for(1) == -1);
        assert(st.pool_scroll_for(gma2port::SessionState::kNoWindow) == 0);
        assert(st.pool_selected_for(gma2port::SessionState::kNoWindow) == -1);
        gma2port::Surface s0(400, 300), s1(400, 300);
        ui.render_window(s0, 0, 0, 400, 300, gma2port::SessionState::WindowType::Pool, show, br,
                         st, 0, 0);
        ui.render_window(s1, 0, 0, 400, 300, gma2port::SessionState::WindowType::Pool, show, br,
                         st, 0, 1);
        long diff = 0;
        for (int y = 0; y < 300; ++y)
            for (int x = 0; x < 400; ++x)
                if (s0.at(x, y) != s1.at(x, y))
                    ++diff;
        assert(diff > 0);
        std::printf("ok: two pool windows of different kinds differ (%ld px)\n", diff);
    }
    // --- #35: a show-defined macro that the port cannot run refuses by name; a stored one runs -
    {
        gma2port::Console con{std::shared_ptr<gma2port::OutputSink>{}};
        gma2port::Programmer prog;
        gma2port::ShowSummary show;
        // Class-89 macros from the show are listed in the pool but carry no commands the port
        // can execute: running one must refuse, never answer success without running.
        const auto r0 = con.run_macro(1, prog);
        assert(!r0.ok);
        assert(r0.message.find("does not exist") != std::string::npos);
        // A macro stored through the command line runs its body.
        const auto store = con.apply(
            gma2port::parse_command("Macro 5 \"Fixture 1 At 50\"", show.attribute_names), prog);
        assert(store.ok);
        const auto run = con.run_macro(5, prog);
        assert(run.ok);
        assert(run.message.find("ran 1 command") != std::string::npos);
        // An empty macro cell is not clickable.
        const auto click = gma2port::pool_click(gma2port::PoolKind::Macro, gma2port::PendingVerb::None,
                                                false);
        assert(click.action == gma2port::PoolAction::Refused);
        std::printf("ok: macro click refuses when unrun and runs a stored macro\n");
    }

    std::printf("all pool tests passed\n");
    return 0;
}
