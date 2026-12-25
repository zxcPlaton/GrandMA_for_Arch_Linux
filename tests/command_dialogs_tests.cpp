// Command dialogs build their lists from the CURRENT show, and an incomplete command is not an
// unknown command.
//
// The spec (section C) is explicit on both points:
//   - "Содержимое списков формируется из текущего состояния шоу, а не из статических примеров."
//   - "Нажатие Store, Copy, Move или Delete само по себе не должно немедленно приводить к ошибке
//      парсера об отсутствии аргументов."
//
// So this test asserts that an EMPTY show yields EMPTY lists (no invented sample rows), and that the
// same lists fill in when the show gains the objects.
#include "gma2port/command.hpp"
#include "gma2port/command_dialogs.hpp"
#include <set>
#include "gma2port/console.hpp"
#include "gma2port/programmer.hpp"
#include <array>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using namespace gma2port;

namespace {
const std::vector<std::string> kNoAttrs;
void run(Programmer& p, Console& c, const std::string& text) {
    const auto cmd = parse_command(text, kNoAttrs);
    assert(cmd.kind != CommandKind::Invalid);
    (void)p.apply(cmd);
    (void)c.apply(cmd, p);
}
} // namespace

int main() {
    // --- every documented assignable type is named ------------------------------------------
    {
        assert(std::string(assign_type_name(AssignType::Empty)) == "Empty");
        assert(std::string(assign_type_name(AssignType::Sequence)) == "Sequence");
        assert(std::string(assign_type_name(AssignType::GroupMaster)) == "Group Master");
        assert(std::string(assign_type_name(AssignType::SpecialMaster)) == "Special Master");
        assert(std::string(assign_type_name(AssignType::Effect)) == "Effect");
        assert(std::string(assign_type_name(AssignType::Macro)) == "Macro");
        assert(std::string(assign_type_name(AssignType::Timer)) == "Timer");
        assert(kAssignTypeCount == 7);
        std::printf("ok: all seven documented assignable types are named\n");
    }

    // --- an EMPTY show gives EMPTY lists ----------------------------------------------------
    {
        Console c;
        Programmer p;
        for (std::size_t i = 0; i < kAssignTypeCount; ++i) {
            const auto list = assign_choices(static_cast<AssignType>(i), &c, &p);
            // Empty type is always empty; the rest have nothing in a fresh show either.
            assert(list.empty());
        }
        std::printf("ok: an empty show yields empty assign lists, no invented rows\n");
    }

    // --- sequences appear once the show has cues -------------------------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Sequence 3 Cue 1");
        run(p, c, "Fixture 1 At 60");
        run(p, c, "Store Sequence 3 Cue 2");
        run(p, c, "Store Sequence 7 Cue 1");
        const auto list = assign_choices(AssignType::Sequence, &c, &p);
        assert(list.size() == 2); // sequences 3 and 7, NOT four cues
        assert(list[0].number == 3);
        assert(list[1].number == 7);
        std::printf("ok: Sequence list has the show's two sequences (3, 7), not its cues\n");
    }

    // --- groups appear from the programmer ------------------------------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 Thru 4 At 50");
        run(p, c, "Store Group 2");
        const auto list = assign_choices(AssignType::GroupMaster, &c, &p);
        assert(list.size() == 1);
        assert(list[0].number == 2);
        assert(list[0].label.find("4") != std::string::npos); // "(4)" fixture count
        std::printf("ok: Group list comes from the programmer's real groups\n");
    }

    // --- macros appear --------------------------------------------------------------------
    {
        Console c;
        Programmer p;
        c.append_macro(5, "Clear");
        c.append_macro(5, "Fixture 1 At 50");
        const auto list = assign_choices(AssignType::Macro, &c, &p);
        assert(list.size() == 1);
        assert(list[0].number == 5);
        std::printf("ok: Macro list comes from the console's real macros\n");
    }

    // --- "Empty" always offers nothing -----------------------------------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Group 1");
        const auto list = assign_choices(AssignType::Empty, &c, &p);
        assert(list.empty());
        std::printf("ok: \"Empty\" offers nothing even in a populated show\n");
    }

    // --- button functions are the documented six -------------------------------------------
    {
        assert(kButtonFunctionCount == 6);
        assert(std::string(button_function_name(ButtonFunction::Go)) == "Go");
        assert(std::string(button_function_name(ButtonFunction::GoBack)) == "GoBack");
        assert(std::string(button_function_name(ButtonFunction::Pause)) == "Pause");
        assert(std::string(button_function_name(ButtonFunction::Off)) == "Off");
        assert(std::string(button_function_name(ButtonFunction::Toggle)) == "Toggle");
        assert(std::string(button_function_name(ButtonFunction::Flash)) == "Flash");
        std::printf("ok: the six documented button functions are named\n");
    }

    // --- Update is inactive with nothing staged, active when a cue could change ------------
    {
        Console c;
        Programmer p;
        assert(!build_update_menu(&c, &p).active);
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Cue 1");
        // Stage a new value on the same fixture: the cue could be updated.
        run(p, c, "Fixture 1 At 30");
        const auto m = build_update_menu(&c, &p);
        assert(m.active);
        assert(m.cues.size() == 1);
        assert(m.cues[0].number == 1);
        std::printf("ok: Update lights only when a cue would actually change\n");
    }

    // --- Update menu's Preset and Effect areas come from real state ------------------------
    {
        Console c;
        Programmer p;
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Preset 4");
        const auto m = build_update_menu(&c, &p);
        assert(m.presets.size() == 1);
        assert(m.presets[0].number == 4);
        std::printf("ok: Update's Preset area lists the programmer's real preset 4\n");
    }

    // --- a null console/programmer is handled, not crashed ---------------------------------
    {
        const auto m = build_update_menu(nullptr, nullptr);
        assert(!m.active);
        assert(m.cues.empty());
        assert(assign_choices(AssignType::Sequence, nullptr, nullptr).empty());
        std::printf("ok: a null console/programmer yields empty menus, no crash\n");
    }

    // Actual Update action targets sequence 2, where the cue numbers repeat.
    {
        Console c; Programmer p; UpdateOptions uo; StoreOptions so;
        run(p,c,"Fixture 1 At 25");
        run(p,c,"Store Sequence 1 Cue 1");
        run(p,c,"Store Sequence 2 Cue 1");
        run(p,c,"Clear"); run(p,c,"Clear"); run(p,c,"Clear");
        run(p,c,"Fixture 2 At 30");
        run(p,c,"Store Sequence 2 Cue 2");
        run(p,c,"Clear"); run(p,c,"Clear"); run(p,c,"Clear");
        c.select_executor_sequence(2);
        run(p,c,"Goto Cue 1 Time 0");
        c.tick(0,false);
        assert(c.current_sequence()==2 && c.current_cue()==1);
        run(p,c,"Fixture 1 At 80");
        const auto rows=dialog_rows(DialogKind::Update,&c,&p,uo,so);
        uo.tracking=UpdateTracking::CueOnly;
        const auto it=std::find_if(rows.begin(),rows.end(),[](const auto& r){
            return r.update_sequence==2 && r.update_cue==1;
        });
        assert(it!=rows.end());
        auto cmd=update_dialog_command(*it,uo);
        assert(cmd.cue_only && cmd.update_original_only && cmd.error.empty());
        const auto result=c.apply(cmd,p);
        assert(result.ok);
        auto cue=[&](int sequence,int number)->const StoredCue& {
            return *std::find_if(c.cues().begin(),c.cues().end(),[&](const auto& x){
                return x.sequence==sequence&&x.number==number;
            });
        };
        assert(cue(1,1).values.at(1)==25);
        assert(cue(2,1).values.at(1)==80);
        assert(cue(2,2).values.at(1)==25);
        assert(cue(2,2).values.at(2)==30);
        run(p,c,"Clear"); run(p,c,"Clear"); run(p,c,"Clear");
        c.tick(1,false);
        assert(c.output_values().at(1)==80);
        run(p,c,"Goto Cue 2 Time 0");
        c.tick(2,false);
        assert(c.output_values().at(1)==25 && c.output_values().at(2)==30);
        assert(parse_command("Update Sequence 2 Cue 1 /CueOnly").cue_only);
        // Add New Content with no explicit prior parameter cannot be
        // restored by a zero: refuse without changing either cue.
        run(p,c,"Fixture 3 At 100");
        uo.original_only=false;
        cmd=update_dialog_command(*it,uo);
        assert(!c.apply(cmd,p).ok);
        assert(!cue(2,1).values.count(3) && !cue(2,2).values.count(3));
        std::printf("ok: actual Cue Only Update action addresses exact sequence and shields successor; absent-state refusal atomic\n");
    }

    // --- Store Options names ---------------------------------------------------------------
    {
        assert(kStoreDataSourceCount == 3);
        assert(std::string(store_data_source_name(StoreDataSource::Prog)) == "Prog.");
        assert(std::string(store_data_source_name(StoreDataSource::Output)) == "Output");
        assert(std::string(store_data_source_name(StoreDataSource::DmxIn)) == "DMX In");
        assert(kStoreUseSelectionCount == 5);
        assert(std::string(store_use_selection_name(StoreUseSelection::Active)) == "Active");
        assert(std::string(store_use_selection_name(StoreUseSelection::AllForSelected)) ==
               "All for selected");
        assert(std::string(store_use_selection_name(StoreUseSelection::ActiveForSelected)) ==
               "Active for selected");
        assert(std::string(store_use_selection_name(StoreUseSelection::All)) == "All");
        assert(std::string(store_use_selection_name(StoreUseSelection::Look)) == "Look");
        std::printf("ok: Store Options has the three data sources and five selection modes\n");
    }

    // --- Update filters ---------------------------------------------------------------------
    {
        assert(std::string(preset_filter_name(PresetFilter::Selective)) == "Selective");
        assert(std::string(preset_filter_name(PresetFilter::Global)) == "Global");
        assert(std::string(preset_filter_name(PresetFilter::Universal)) == "Universal");
        assert(std::string(preset_filter_name(PresetFilter::PresetTypeDefault)) ==
               "Preset Type Default");
        assert(std::string(executor_filter_name(ExecutorFilter::SelectedExecutorOnly)) ==
               "Selected Executor only");
        assert(std::string(executor_filter_name(ExecutorFilter::ExecutorsCalledByMe)) ==
               "Executors Called By Me");
        assert(std::string(executor_filter_name(ExecutorFilter::LastCalledExecutorOnly)) ==
               "Last called Executor only");
        assert(std::string(executor_filter_name(ExecutorFilter::AllPossibleExecutors)) ==
               "All possible Executors");
        assert(std::string(update_tracking_name(UpdateTracking::TrackingUpdate)) ==
               "Tracking update");
        assert(std::string(update_tracking_name(UpdateTracking::CueOnly)) == "Update Cue Only");
        assert(std::string(update_tracking_name(UpdateTracking::TrackingShield)) ==
               "Update Tracking Shield");
        std::printf("ok: Update Menu's three filter sets are all documented values\n");
    }

    // --- Delete Cue dialog modes -----------------------------------------------------------
    {
        assert(std::string(delete_cue_mode_name(DeleteCueMode::Normal)) == "Normal");
        assert(std::string(delete_cue_mode_name(DeleteCueMode::CueOnly)) == "Cue Only");
        std::printf("ok: Delete Cue offers Normal and Cue Only\n");
    }

    // --- an incomplete command is not an unknown command -----------------------------------
    {
        for (const char* v : {"Store", "Copy", "Move", "Delete", "Update", "Goto", "Label",
                              "Assign", "Select", "Off"}) {
            assert(verb_awaits_arguments(v));
        }
        // ...and case does not matter.
        assert(verb_awaits_arguments("STORE"));
        assert(verb_awaits_arguments("store"));
        // A command that is genuinely unknown is NOT a waiting verb.
        assert(!verb_awaits_arguments("Frobnicate"));
        assert(!verb_awaits_arguments("Go")); // Go takes no required argument
        assert(!verb_awaits_arguments("Clear"));
        std::printf("ok: Store/Copy/Move/Delete await arguments; unknown verbs do not\n");
    }

    // --- a dialog fits its own host, never outside it ---------------------------------------
    // The Sheet Options dialog once came out 320px wide inside a 238px window at x=-36, because a
    // comfortable minimum overrode the host size. The same rule is pinned here.
    {
        for (const auto& host : {std::array<int, 4>{0, 0, 238, 252}, std::array<int, 4>{497, 269, 238, 252},
                                 std::array<int, 4>{13, 257, 222, 228},
                                 std::array<int, 4>{0, 0, 900, 500}}) {
            const auto l = dialog_layout(host[0], host[1], host[2], host[3]);
            assert(l.x >= host[0]);
            assert(l.y >= host[1]);
            assert(l.x + l.w <= host[0] + host[2]);
            assert(l.y + l.h <= host[1] + host[3]);
            assert(l.max_rows >= 0);
        }
        // A real 238px cell must still yield usable rows, not zero.
        const auto small = dialog_layout(0, 0, 238, 252);
        assert(small.max_rows > 0);
        std::printf("ok: a dialog stays inside its host at four real window sizes\n");
    }

    // --- the four dialogs are titled as documented ------------------------------------------
    {
        assert(std::string(dialog_kind_title(DialogKind::Assign)) == "Assign Menu");
        assert(std::string(dialog_kind_title(DialogKind::Update)) == "Update Menu");
        assert(std::string(dialog_kind_title(DialogKind::StoreOptions)) == "Store Options");
        assert(std::string(dialog_kind_title(DialogKind::DeleteCue)) == "Delete Cue");
        assert(std::string(dialog_kind_title(DialogKind::Closed)).empty());
        std::printf("ok: the four command dialogs carry their documented titles\n");
    }

    // --- dialog rows come from live state, and an empty show invents nothing ----------------
    {
        Console c;
        Programmer p;
        UpdateOptions uo;
        StoreOptions so;
        // An empty show: the Assign object list must have no object rows at all.
        const auto a = dialog_rows(DialogKind::Assign, &c, &p, uo, so);
        // 7 type rows + the "Objects in show" heading + an honest "none in this show" line. The
        // count changed when the empty state started SAYING it was empty; what must stay true is
        // that no OBJECT row is invented, which the label scan below checks.
        assert(a.size() == kAssignTypeCount + 2);
        for (const auto& r : a)
            assert(r.label.find("Sequence ") == std::string::npos);
        bool said_empty = false;
        for (const auto& r : a)
            if (r.heading && r.label == "none in this show")
                said_empty = true;
        assert(said_empty);

        // Populate and the object row appears.
        run(p, c, "Fixture 1 At 50");
        run(p, c, "Store Sequence 9 Cue 1");
        const auto a2 = dialog_rows(DialogKind::Assign, &c, &p, uo, so);
        bool found = false;
        for (const auto& r : a2)
            if (r.label == "Sequence 9")
                found = true;
        assert(found);
        std::printf("ok: Assign rows list the show's real objects, and none when it is empty\n");

        // §C2: choosing a TYPE must change the object list. Before this, the list was hard-wired to
        // Sequence, so the other six type rows were selectable and did nothing.
        for (std::size_t i = 0; i < kAssignTypeCount; ++i) {
            const auto t = static_cast<AssignType>(i);
            const auto rows = dialog_rows(DialogKind::Assign, &c, &p, uo, so, t);
            // Exactly the chosen type is marked selected -- not always Sequence.
            std::size_t selected = 0;
            std::string selected_label;
            for (const auto& r : rows)
                if (r.selected) {
                    ++selected;
                    selected_label = r.label;
                }
            assert(selected == 1);
            assert(selected_label == assign_type_name(t));
            // And the heading names the chosen type, so the list cannot silently stay on Sequence.
            bool named = false;
            for (const auto& r : rows)
                if (r.heading && r.label.find(assign_type_name(t)) != std::string::npos &&
                    r.label.find("Objects in show") != std::string::npos)
                    named = true;
            assert(named);
        }
        std::printf("ok: choosing an Assign type changes the selected row and the object list\n");
    }

    // --- Update dialog shows exactly the three documented areas -----------------------------
    {
        Console c;
        Programmer p;
        UpdateOptions uo;
        StoreOptions so;
        const auto r = dialog_rows(DialogKind::Update, &c, &p, uo, so);
        bool cue = false, preset = false, effect = false;
        for (const auto& row : r) {
            if (row.heading && row.label == "Cue") cue = true;
            if (row.heading && row.label == "Preset") preset = true;
            if (row.heading && row.label == "Effect") effect = true;
        }
        assert(cue && preset && effect);
        std::printf("ok: Update Menu carries the Cue, Preset and Effect areas\n");
    }

    // --- Store Options and Delete Cue rows reflect the model --------------------------------
    {
        Console c;
        Programmer p;
        UpdateOptions uo;
        StoreOptions so;
        const auto s = dialog_rows(DialogKind::StoreOptions, &c, &p, uo, so);
        // §C1: five original rows plus the two "Дополнительные настройки" -- Cue Only and Tracking
        // Shield. The test previously pinned 5, which was the count while those two were missing
        // from the dialog AND dead on Command; pinning the smaller number would have kept them gone.
        assert(s.size() == 7);
        assert(s[0].label == "Data Source");
        assert(s[0].value == "Prog.");
        assert(s[5].label == "Cue Only");
        assert(s[5].value == "Off");
        assert(s[6].label == "Tracking Shield");
        assert(s[6].value == "Off");
        // The rows must show what the model says, not a fixed "Off".
        {
            StoreOptions on = so;
            on.cue_only = true;
            on.tracking_shield = true;
            const auto rows_on = dialog_rows(DialogKind::StoreOptions, &c, &p, uo, on);
            assert(rows_on.size() == 7);
            assert(rows_on[5].value == "On");
            assert(rows_on[6].value == "On");
        }
        const auto d = dialog_rows(DialogKind::DeleteCue, &c, &p, uo, so);
        assert(d.size() == 3); // heading + Normal + Cue Only
        assert(d[1].label == "Normal");
        assert(d[2].label == "Cue Only");
        assert(d[1].selected && !d[2].selected);
        // None draws nothing.
        assert(dialog_rows(DialogKind::Closed, &c, &p, uo, so).empty());
        std::printf("ok: Store Options and Delete Cue rows mirror their models\n");
    }

    // --- a row must DO something (§C) ------------------------------------------------------
    {
        Console c;
        Programmer p;
        UpdateOptions uo;
        StoreOptions so;
        const auto urows = dialog_rows(DialogKind::Update, &c, &p, uo, so);
        std::size_t tr = urows.size(), oi = urows.size(), hd = urows.size();
        for (std::size_t i = 0; i < urows.size(); ++i) {
            if (urows[i].label == "Tracking") tr = i;
            if (urows[i].label == "Original content only") oi = i;
            if (urows[i].heading) hd = i;
        }
        assert(tr < urows.size() && oi < urows.size() && hd < urows.size());

        // An option row CYCLES its value and keeps the dialog open.
        const auto before = uo.tracking;
        const auto a1 = activate_dialog_row(DialogKind::Update, urows, tr, uo, so);
        assert(uo.tracking != before);
        assert(a1.effect == DialogEffect::Redraw);
        assert(!a1.message.empty());

        // A switch row toggles.
        const bool ob = uo.original_only;
        (void)activate_dialog_row(DialogKind::Update, urows, oi, uo, so);
        assert(uo.original_only != ob);

        // A heading is not a choice, and neither is a row that does not exist.
        const auto hres = activate_dialog_row(DialogKind::Update, urows, hd, uo, so);
        assert(hres.effect == DialogEffect::NoOp);
        assert(hres.message.empty());
        assert(activate_dialog_row(DialogKind::Update, urows, urows.size() + 5, uo, so).effect ==
               DialogEffect::NoOp);

        // Store Options rows cycle the store model.
        const auto srows = dialog_rows(DialogKind::StoreOptions, &c, &p, uo, so);
        const auto sd = so.data_source;
        const auto sres = activate_dialog_row(DialogKind::StoreOptions, srows, 0, uo, so);
        assert(so.data_source != sd);
        assert(sres.effect == DialogEffect::Redraw);

        // Delete method completes the choice and closes.
        const auto drows = dialog_rows(DialogKind::DeleteCue, &c, &p, uo, so);
        const auto dres = activate_dialog_row(DialogKind::DeleteCue, drows, 1, uo, so);
        assert(dres.effect == DialogEffect::Close);
        assert(!dres.message.empty());
        std::printf("ok: dialog rows activate, cycle options and refuse headings\n");
    }

    // --- §C2: the Assign Menu's four header buttons exist, are laid out, and are clickable --------
    {
        // Exactly the four the spec lists, in its order, and no invented ones.
        assert(dialog_header_button_count(DialogKind::Assign) == 4);
        assert(std::string(dialog_header_button_label(DialogKind::Assign, 0)) ==
               "Save Default Assignment");
        assert(std::string(dialog_header_button_label(DialogKind::Assign, 1)) ==
               "Load Default Assignment");
        assert(std::string(dialog_header_button_label(DialogKind::Assign, 2)) == "Change Screen");
        assert(std::string(dialog_header_button_label(DialogKind::Assign, 3)) == "Close");
        // Out of range is nullptr, not a wrapped entry.
        assert(dialog_header_button_label(DialogKind::Assign, 4) == nullptr);

        // Dialogs whose headers the spec does NOT describe must offer none: inventing buttons is the
        // thing §A and §D forbid.
        for (auto k : {DialogKind::Update, DialogKind::StoreOptions, DialogKind::DeleteCue,
                       DialogKind::Closed})
            assert(dialog_header_button_count(k) == 0);

        // Layout: four distinct, non-overlapping buttons inside the dialog, none clipped by its edge.
        const auto lay = dialog_layout(0, 0, 600, 400);
        std::set<int> xs;
        for (std::size_t i = 0; i < 4; ++i) {
            const auto r = dialog_header_button_rect(lay, i);
            assert(r.w > 0 && r.h > 0);
            assert(r.x >= lay.x && r.x + r.w <= lay.x + lay.w);
            xs.insert(r.x);
            // Round trip: each button answers itself at its own centre.
            assert(dialog_header_button_at(lay, DialogKind::Assign, r.x + r.w / 2,
                                           r.y + r.h / 2) == static_cast<int>(i));
        }
        assert(xs.size() == 4); // four buttons that share one x are one button

        // A point outside every button is not a button click, and a dialog with no header buttons
        // answers nothing even where they would be.
        assert(dialog_header_button_at(lay, DialogKind::Assign, lay.x + lay.w / 2,
                                       lay.y + lay.h - 4) == -1);
        assert(dialog_header_button_at(lay, DialogKind::Update, lay.x + 6,
                                       lay.header_buttons_top + 4) == -1);
        std::printf("ok: the Assign Menu has the four documented header buttons, laid out and "
                    "clickable\n");
    }

    std::printf("all command dialog tests passed\n");
    return 0;
}
