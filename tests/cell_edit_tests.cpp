// Per-cell editing by type (§B1–B3), the executor editor's actions, and the DMX overlap rule.
//
// Section B bans a universal Delete/Copy/Move/Label/Trigger/Timing menu and replaces it with
// type-appropriate cell editors plus commands. This test pins the type->editor mapping, because a
// generic text box on a timing cell would accept words where a number belongs.
#include "gma2port/cell_edit.hpp"
#include "gma2port/command.hpp"
#include "gma2port/console.hpp"
#include "gma2port/output.hpp"
#include "gma2port/programmer.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

using namespace gma2port;

int main() {
    // --- the documented columns, in order --------------------------------------------------
    // §A4 lists twenty columns. Eleven are implemented; the other nine (Snap Percent, MIB, CMD Delay,
    // Loop, Ltime, Lcount, Path, I.Fade, I.Delay) are NOT, because the cue class in the property schema
    // carries none of them and drawing them would be invention. Mode is the one that could be added
    // honestly: StoredCue::block already says whether a cue is a block cue.
    {
        const char* const want[] = {"Number",   "Name",  "Trig",      "Trig Time", "Fade",
                                    "Out Fade", "Delay", "Out Delay", "CMD", "Info",
                                    "Mode"};
        assert(kCueColumnCount == 11);
        for (std::size_t i = 0; i < kCueColumnCount; ++i) {
            assert(std::string(cue_column_name(cue_column_at(i))) == want[i]);
            assert(std::string(cue_column_heading(cue_column_at(i))) == want[i]);
        }
        // Mode is a choice, not free text: the two words this port can actually mean.
        assert(cue_column_editor(CueColumn::Mode) == CellEditor::Choice);
        // And it is not a timing column, so Hide Timing Countdown must not blank it.
        assert(!cue_column_is_timing(CueColumn::Mode));
        std::printf("ok: the implemented cue columns are present in order, Mode included\n");
    }

    // --- each cell type gets the editor its type calls for ---------------------------------
    {
        assert(cue_column_editor(CueColumn::Number) == CellEditor::Number);
        assert(cue_column_editor(CueColumn::Name) == CellEditor::Text);
        assert(cue_column_editor(CueColumn::Trig) == CellEditor::Choice);
        assert(cue_column_editor(CueColumn::TrigTime) == CellEditor::Time);
        assert(cue_column_editor(CueColumn::Fade) == CellEditor::Time);
        assert(cue_column_editor(CueColumn::OutFade) == CellEditor::Time);
        assert(cue_column_editor(CueColumn::Delay) == CellEditor::Time);
        assert(cue_column_editor(CueColumn::OutDelay) == CellEditor::Time);
        assert(cue_column_editor(CueColumn::Cmd) == CellEditor::Command);
        assert(cue_column_editor(CueColumn::Info) == CellEditor::Text);
        std::printf("ok: every column maps to its documented editor type\n");
    }

    // --- Trig offers exactly Go / Time / Follow -------------------------------------------
    {
        assert(kTriggerChoiceCount == 3);
        assert(std::string(trigger_choice_name(0)) == "Go");
        assert(std::string(trigger_choice_name(1)) == "Time");
        assert(std::string(trigger_choice_name(2)) == "Follow");
        assert(trigger_choice_from_name("Go") == 0);
        assert(trigger_choice_from_name("time") == 1);
        assert(trigger_choice_from_name("FOLLOW") == 2);
        // An unknown word is refused rather than defaulting to Go: a wrong trigger fires a cue at the
        // wrong moment, which is very visible on stage.
        assert(trigger_choice_from_name("Goto") == -1);
        assert(trigger_choice_from_name("") == -1);
        std::printf("ok: Trig is Go/Time/Follow and an unknown trigger is refused\n");
    }

    // --- Trig Time is only editable when the trigger needs it -----------------------------
    {
        CueCellValues v;
        v.trigger = "Go";
        v.trigger_time = "2";
        const auto go_cell = cue_cell(v, CueColumn::TrigTime);
        assert(go_cell.editor == CellEditor::Time);
        assert(!go_cell.editable); // meaningless while the trigger is Go

        v.trigger = "Time";
        const auto time_cell = cue_cell(v, CueColumn::TrigTime);
        assert(time_cell.editable);

        v.trigger = "Follow";
        assert(cue_cell(v, CueColumn::TrigTime).editable);
        std::printf("ok: Trig Time is editable only for Time/Follow triggers\n");
    }

    // --- a whole row has ten cells and the values come through ----------------------------
    {
        CueCellValues v;
        v.number = 7;
        v.name = "Scene 7";
        v.trigger = "Go";
        v.fade = "3";
        v.out_fade = "1.5";
        v.delay = "0.5";
        v.out_delay = "2";
        v.cmd = "Go Sequence 4";
        v.info = "note";
        const auto row = cue_row_cells(v);
        assert(row.size() == kCueColumnCount);
        assert(row[0].text == "7");
        assert(row[1].text == "Scene 7");
        assert(row[2].text == "Go");
        assert(row[2].choice == 0);
        assert(row[4].text == "3");
        assert(row[5].text == "1.5");
        assert(row[8].text == "Go Sequence 4");
        assert(row[9].text == "note");
        std::printf("ok: a cue row carries all ten values through to its cells\n");
    }

    // --- the executor editor's six actions ------------------------------------------------
    {
        assert(kExecutorEditorActionCount == 6);
        const char* const want[] = {"Edit Previous Cue", "Edit Current Cue", "Edit Next Cue",
                                    "Cmd Disable",       "Test Cmd",         "Label"};
        for (std::size_t i = 0; i < kExecutorEditorActionCount; ++i)
            assert(std::string(executor_editor_action_name(i)) == want[i]);
        std::printf("ok: the executor editor has its six documented actions\n");
    }

    // --- Fixture Sheet selection ----------------------------------------------------------
    {
        assert(fixture_sheet_click_selects(101));
        assert(!fixture_sheet_click_selects(0));  // no fixture
        assert(!fixture_sheet_click_selects(-1)); // refused, not treated as fixture 0
        std::printf("ok: a fixture id selects, an absent one does not\n");
    }

    // --- Patch columns and their editors --------------------------------------------------
    {
        const char* const want[] = {"FixID", "ChaID", "Name", "Fixture Type", "Patch"};
        assert(kPatchColumnCount == 5);
        for (std::size_t i = 0; i < kPatchColumnCount; ++i)
            assert(std::string(patch_column_heading(static_cast<PatchColumn>(i))) == want[i]);
        assert(patch_column_editor(PatchColumn::FixID) == CellEditor::Number);
        assert(patch_column_editor(PatchColumn::ChaID) == CellEditor::Number);
        assert(patch_column_editor(PatchColumn::Name) == CellEditor::Text);
        assert(patch_column_editor(PatchColumn::FixtureType) == CellEditor::Choice);
        std::printf("ok: the five documented Patch columns have typed editors\n");
    }

    // --- the wizard's seven fields --------------------------------------------------------
    {
        assert(kWizardFieldCount == 7);
        const char* const want[] = {"Fixture Type", "Library Type", "Quantity", "Fixture ID",
                                    "Channel ID",   "Start Address", "Apply"};
        for (std::size_t i = 0; i < kWizardFieldCount; ++i)
            assert(std::string(wizard_field_name(i)) == want[i]);
        std::printf("ok: Add Fixtures wizard fields match the documentation\n");
    }

    // --- DMX overlap is checked, and the colliding range is named -------------------------
    {
        std::vector<DmxRange> existing = {
            DmxRange{1, 101, 4}, // 101..104
            DmxRange{1, 201, 2}, // 201..202
            DmxRange{2, 101, 4}, // universe 2: does not collide with universe 1
        };
        // Adjacent, not overlapping.
        assert(!dmx_overlaps(DmxRange{1, 105, 2}, existing));
        // Exactly on the first range.
        assert(dmx_overlaps(DmxRange{1, 101, 1}, existing));
        assert(dmx_first_collision(DmxRange{1, 101, 1}, existing) == 0);
        // Partially inside the first range.
        assert(dmx_overlaps(DmxRange{1, 103, 5}, existing));
        // Straddling both.
        assert(dmx_overlaps(DmxRange{1, 100, 110}, existing));
        assert(dmx_first_collision(DmxRange{1, 100, 110}, existing) == 0);
        // The second range on its own.
        assert(dmx_first_collision(DmxRange{1, 202, 1}, existing) == 1);
        // Universe 2 collides only with the universe-2 fixture.
        assert(dmx_first_collision(DmxRange{2, 101, 1}, existing) == 2);
        // A footprint running past the end does not pretend to overlap the NEXT universe.
        assert(!dmx_overlaps(DmxRange{1, 512, 4}, std::vector<DmxRange>{}));
        // No fixtures at all.
        assert(!dmx_overlaps(DmxRange{1, 1, 1}, std::vector<DmxRange>{}));
        std::printf("ok: DMX overlap is detected, named, and respects the universe\n");
    }

    // --- ten columns tile the sheet without gaps or overlap --------------------------------
    {
        const auto l = cue_column_layout(100, 50, 600, 300);
        // Contiguous: each column starts where the previous ended.
        for (std::size_t i = 1; i < kCueColumnCount; ++i)
            assert(l.x[i] == l.x[i - 1] + l.w[i - 1]);
        // Inside the sheet.
        assert(l.x[0] >= 100);
        assert(l.x[kCueColumnCount - 1] + l.w[kCueColumnCount - 1] <= 701);
        // Every column has room for at least a glyph.
        for (std::size_t i = 0; i < kCueColumnCount; ++i)
            assert(l.w[i] > 3);
        std::printf("ok: ten columns tile the sheet contiguously and stay inside it\n");
    }

    // --- A4 Display Font: row and header heights follow the chosen size ---------------------
    {
        const auto base = cue_column_layout(0, 0, 600, 300, 12);
        const auto big = cue_column_layout(0, 0, 600, 300, 22);
        assert(base.row_h == 14 && base.header_h == 14);
        assert(big.row_h == 24 && big.header_h == 24);
        // Column x/w are unaffected: the font only changes vertical metrics.
        for (std::size_t i = 0; i < kCueColumnCount; ++i)
            assert(base.x[i] == big.x[i] && base.w[i] == big.w[i]);
        // The default argument still yields the classic 14px row.
        assert(cue_column_layout(0, 0, 600, 300).row_h == 14);
        std::printf("ok: Sequence Executor row/header heights follow the Display Font\n");
    }

    // --- the hit test agrees with the layout ----------------------------------------------
    // The renderer and the click handler must not disagree about which column a point is in; that
    // is how an editor opens on the wrong cell.
    {
        const auto l = cue_column_layout(10, 20, 500, 200);
        for (std::size_t i = 0; i < kCueColumnCount; ++i) {
            const int probe = l.x[i] + l.w[i] / 2;
            assert(cue_column_at_point(l, 20, probe, 20 + l.header_h + 2) == static_cast<int>(i));
        }
        // The header is not a cell.
        assert(cue_column_at_point(l, 20, 100, 20 + 1) == -1);
        // A row index comes from the same geometry.
        assert(cue_row_at_point(l, 10, 20, 100, 20 + l.header_h + 2) == 0);
        assert(cue_row_at_point(l, 10, 20, 100, 20 + l.header_h + l.row_h + 2) == 1);
        // Left of the sheet and right of the last column are refused, not clamped to row 0.
        assert(cue_row_at_point(l, 10, 20, 5, 40) == -1);
        assert(cue_row_at_point(l, 10, 20, 900, 40) == -1);
        std::printf("ok: column and row hits match the drawn geometry, edges refused\n");
    }

    // --- a narrow sheet shows fewer columns -----------------------------------------------
    {
        assert(cue_visible_columns(1000) == kCueColumnCount);
        assert(cue_visible_columns(500) == kCueColumnCount);
        assert(cue_visible_columns(300) == 8);
        assert(cue_visible_columns(200) == 5);
        assert(cue_visible_columns(100) == 2);
        // Monotonic: a wider sheet never shows fewer columns.
        for (int w = 60; w < 900; w += 10)
            assert(cue_visible_columns(w + 10) >= cue_visible_columns(w));
        std::printf("ok: a narrow sheet drops columns instead of drawing 2px ones\n");
    }

    // --- an ABSENT time is empty, not 0.0 -------------------------------------------------
    // 0.0 is a real instant time; drawing it for a value the show never stored would claim a fade
    // that does not exist.
    {
        assert(format_time(std::nullopt).empty());
        assert(format_time(0.0) == "0.0");
        assert(format_time(2.0) == "2.0");
        assert(format_time(1.5) == "1.5");
        assert(format_time(0.25) == "0.25");
        assert(format_time(12.125) == "12.125");
        std::printf("ok: an absent fade is drawn empty and a real zero is '0.0'\n");
    }

    // (the summary line is printed once, at the end: a second "all passed" here reported success for
    // the half of the file that had already run, which is the kind of green that proves nothing)
    // --- Fixture Sheet row geometry (§B2) ---------------------------------------------------
    // A click selects the fixture under the pointer, so the row the click resolves must be the row
    // the renderer drew. Both use fixture_sheet_layout().
    {
        const auto l = fixture_sheet_layout(300, 200);
        assert(l.rows_top == 300 + l.header_h);
        assert(l.max_rows > 0);
        // The header is not a row.
        assert(fixture_row_at_point(l, 300, 50, 300) == -1);
        assert(fixture_row_at_point(l, 300, 50, l.rows_top - 1) == -1);
        // First row, and the boundary between row 0 and row 1.
        assert(fixture_row_at_point(l, 300, 50, l.rows_top) == 0);
        assert(fixture_row_at_point(l, 300, 50, l.rows_top + l.row_h - 1) == 0);
        assert(fixture_row_at_point(l, 300, 50, l.rows_top + l.row_h) == 1);
        // The horizontal axis does not matter: the whole row selects the fixture.
        assert(fixture_row_at_point(l, 300, 2, l.rows_top) == 0);
        assert(fixture_row_at_point(l, 300, 4000, l.rows_top) == 0);
        // Below the last drawn row is empty space, NOT another fixture.
        const int last = l.rows_top + l.max_rows * l.row_h;
        assert(fixture_row_at_point(l, 300, 50, last) == -1);
        // A window too short for even one row reports zero rows rather than a phantom one.
        const auto tiny = fixture_sheet_layout(300, 5);
        assert(tiny.max_rows == 0);
        assert(fixture_row_at_point(tiny, 300, 50, tiny.rows_top) == -1);
        std::printf("ok: Fixture Sheet rows hit-test from the same layout the renderer draws\n");
    }

    // --- Fixture Sheet, Vertical style (§A2 row 54) ------------------------------------------
    {
        const auto v = fixture_vertical_layout(100, 300, 300, 200);
        assert(v.rows_top == 300 + v.header_h);
        assert(v.max_cols == (300 - v.label_w) / v.col_w);
        assert(v.max_rows > 0);
        // Column geometry: first fixture column starts right of the label column.
        assert(fixture_vertical_column_x(v, 100, 0) == 100 + v.label_w);
        assert(fixture_vertical_column_x(v, 100, 1) == 100 + v.label_w + v.col_w);
        // Clicking the first fixture column selects fixture 0, the second selects fixture 1.
        const int x0 = fixture_vertical_column_x(v, 100, 0) + 2;
        const int x1 = fixture_vertical_column_x(v, 100, 1) + 2;
        const int mid_y = v.rows_top + v.row_h;
        assert(fixture_column_at_point(v, 100, 300, 300, 200, x0, 300 + 2, 5) == 0);
        assert(fixture_column_at_point(v, 100, 300, 300, 200, x1, mid_y, 5) == 1);
        // Label column, outside the window, and a column beyond the fixture count are refused.
        assert(fixture_column_at_point(v, 100, 300, 300, 200, 110, mid_y, 5) == -1);
        assert(fixture_column_at_point(v, 100, 300, 300, 200, x0, 299, 5) == -1);
        assert(fixture_column_at_point(v, 100, 300, 300, 200, x0, 500, 5) == -1);
        const int far = fixture_vertical_column_x(v, 100, v.max_cols - 1) + 2;
        assert(fixture_column_at_point(v, 100, 300, 300, 200, far, mid_y, 1) == -1);
        // A window too narrow for one column reports none rather than a phantom column.
        const auto narrow = fixture_vertical_layout(100, 300, 60, 200);
        assert(narrow.max_cols == 0);
        assert(fixture_column_at_point(narrow, 100, 300, 60, 200, 100 + 80 + 2, mid_y, 5) == -1);
        // §A2 Display Columns: a positive override caps the fixture columns (manual: Columns is
        // only used in Fixture Sheet when Vertical Sheet Style). The window still limits them.
        const auto capped = fixture_vertical_layout(100, 300, 300, 200, 2);
        assert(capped.max_cols == 2);
        assert(capped.max_cols < v.max_cols);
        assert(fixture_vertical_layout(100, 300, 300, 200, 0).max_cols == v.max_cols);
        assert(fixture_vertical_layout(100, 300, 300, 200, 100).max_cols == v.max_cols);
        std::printf("ok: Vertical Fixture Sheet layout maps fixture columns to hit tests\n");
    }

    // --- Hide Timing Countdown (§A4) ----------------------------------------------------------
    {
        // Timing columns are Fade / Out Fade / Delay / Out Delay / Trig Time; the identifiers are not.
        assert(cue_column_is_timing(CueColumn::Fade));
        assert(cue_column_is_timing(CueColumn::OutFade));
        assert(cue_column_is_timing(CueColumn::Delay));
        assert(cue_column_is_timing(CueColumn::OutDelay));
        assert(cue_column_is_timing(CueColumn::TrigTime));
        assert(!cue_column_is_timing(CueColumn::Number));
        assert(!cue_column_is_timing(CueColumn::Name));
        assert(!cue_column_is_timing(CueColumn::Trig));
        assert(!cue_column_is_timing(CueColumn::Cmd));
        assert(!cue_column_is_timing(CueColumn::Info));

        // Switch OFF: every cell is drawn, timing or not.
        for (std::size_t i = 0; i < kCueColumnCount; ++i)
            assert(cue_cell_visible(false, cue_column_at(i)));

        // Switch ON: timing values go, and EVERYTHING ELSE STAYS. A column that disappeared would
        // renumber the row and put a click on Name into Cmd.
        for (std::size_t i = 0; i < kCueColumnCount; ++i) {
            const auto col = cue_column_at(i);
            const bool shown = cue_cell_visible(true, col);
            assert(shown == !cue_column_is_timing(col));
            if (!cue_column_is_timing(col))
                assert(shown); // never hide a non-timing cell
        }
    }
    // --- Autoscroll (§A4) ---------------------------------------------------------------------
    {
        // Switch OFF: the operator's scroll is returned unchanged, whatever the playhead is doing.
        for (std::size_t cur = 0; cur < 20; cur += 3)
            for (std::size_t man = 0; man < 10; man += 3)
                assert(cue_autoscroll_start(false, cur, 5, man) == man);

        // Switch ON, current cue ABOVE the window: bring it to the top of the view.
        assert(cue_autoscroll_start(true, 2, 5, 8) == 2);
        // Already inside the window: DO NOT move. This is the difference between autoscroll and
        // "jump to the playhead" -- the operator keeps the context they were reading.
        assert(cue_autoscroll_start(true, 8, 5, 5) == 5);
        assert(cue_autoscroll_start(true, 9, 5, 5) == 5);
        assert(cue_autoscroll_start(true, 5, 5, 5) == 5);
        // Just below the window: scroll by the MINIMUM, so the cue lands on the last visible row
        // rather than at the top.
        assert(cue_autoscroll_start(true, 10, 5, 5) == 6);
        assert(cue_autoscroll_start(true, 13, 5, 5) == 9);
        // A zero-height view cannot show anything: keep the scroll instead of dividing by nothing.
        assert(cue_autoscroll_start(true, 10, 0, 4) == 4);
        std::printf("ok: Autoscroll moves only as far as needed, and never when switched off\n");
    }

    // §A2/A3/A4/A5 Title Buttons all name Set1-Set10, so the mechanism is TEN sets. It was five, and
    // the click path refused Set6..Set10 with "not a Sequence Executor Sheet set" -- a limit the prompt
    // does not contain.
    {
      assert(gma2port::kCueColumnSetCount == 10);
      // Set1 is the full sheet and is the only one the spec lets this port claim as verified.
      assert(gma2port::cue_column_set(0).verified);
      for (std::size_t s = 1; s < gma2port::kCueColumnSetCount; ++s) {
        assert(!gma2port::cue_column_set(s).verified);
        // Every set keeps Number and Name: a cue sheet that cannot say which cue it is, is not one.
        assert(gma2port::cue_column_in_set(s, gma2port::CueColumn::Number));
        assert(gma2port::cue_column_in_set(s, gma2port::CueColumn::Name));
      }
      // A set never INVENTS a column: every column it shows is one the port decoded and the spec names.
      for (std::size_t s = 0; s < gma2port::kCueColumnSetCount; ++s) {
        std::size_t shown = 0;
        for (std::size_t c = 0; c < gma2port::kCueColumnCount; ++c)
          if (gma2port::cue_column_in_set(s, gma2port::cue_column_at(c)))
            ++shown;
        assert(shown <= gma2port::kCueColumnCount);
        assert(shown >= 2); // Number and Name at the very least
      }
      // Set2 carries timing but NOT the command column; Set4 carries the command column. If they came
      // out identical the sets would be cosmetic.
      assert(gma2port::cue_column_in_set(1, gma2port::CueColumn::Fade));
      assert(!gma2port::cue_column_in_set(1, gma2port::CueColumn::Cmd));
      assert(gma2port::cue_column_in_set(3, gma2port::CueColumn::Cmd));
      // Ten sets are only worth having if they DIFFER. Two sets admitting the same columns would be a
      // decorative duplicate -- the "fake menu" the prompt forbids -- so distinctness is asserted over
      // the whole membership vector, not a spot check.
      for (std::size_t a = 0; a < gma2port::kCueColumnSetCount; ++a) {
        for (std::size_t b = a + 1; b < gma2port::kCueColumnSetCount; ++b) {
          bool differs = false;
          for (std::size_t c = 0; c < gma2port::kCueColumnCount && !differs; ++c) {
            const auto col = gma2port::cue_column_at(c);
            if (gma2port::cue_column_in_set(a, col) != gma2port::cue_column_in_set(b, col))
              differs = true;
          }
          assert(differs);
        }
      }
      // Set6 is fades, Set7 is delays: adjacent numbers must not be aliases.
      assert(gma2port::cue_column_in_set(5, gma2port::CueColumn::Fade));
      assert(!gma2port::cue_column_in_set(5, gma2port::CueColumn::Delay));
      assert(gma2port::cue_column_in_set(6, gma2port::CueColumn::Delay));
      assert(!gma2port::cue_column_in_set(6, gma2port::CueColumn::Fade));
      // A set's visible count never exceeds what the width allows, and never exceeds the full sheet.
      const std::size_t full = gma2port::cue_visible_columns(1000);
      for (std::size_t s = 0; s < gma2port::kCueColumnSetCount; ++s)
        assert(gma2port::cue_visible_columns(s, 1000) <= full);
      // An out-of-range index falls back to EVERYTHING, so a bad index cannot blank the sheet.
      assert(gma2port::cue_column_in_set(99, gma2port::CueColumn::Cmd));
      std::printf("ok: Set1-Set10 narrow the sheet, never invent a column, keep Number/Name, and all "
                  "ten differ\n");
    }

    // --- an UNKNOWN trigger is blank, never "Go" --------------------------------------------
    // A cue read from a show file has no trigger: the cue class carries no such property and the part
    // bodies contain no trigger word. The struct used to DEFAULT to "Go", which meant every cue in every
    // show silently claimed to be hand-fired. This pins the two halves of the honest answer.
    {
        CueCellValues blank;
        assert(blank.trigger.empty());
        assert(!cue_cell(blank, CueColumn::Trig).editable ||
               cue_cell(blank, CueColumn::Trig).text.empty());
        assert(cue_cell(blank, CueColumn::Trig).text.empty());
        // No trigger means no trigger time to edit -- a time without a trigger is meaningless.
        assert(!cue_cell(blank, CueColumn::TrigTime).editable);

        // A console that has never heard of the cue also answers blank rather than guessing.
        assert(cue_trigger_from_console(nullptr, 1, 1).empty());
        Console con{std::shared_ptr<OutputSink>{}};
        assert(cue_trigger_from_console(&con, 1, 1).empty());

        // And when the console DOES hold the cue, its own trigger comes through unchanged.
        // An empty programmer is refused by Store (`Store: programmer is empty, nothing to store`),
        // which is correct behaviour and not something to work around: stage a value first.
        Programmer prog;
        Console c2{std::shared_ptr<OutputSink>{}};
        assert(prog.apply(parse_command("Fixture 1 At Full", {})).ok);
        const auto stored = c2.apply(parse_command("Store Cue 1", {}), prog);
        assert(stored.ok);
        assert(cue_trigger_from_console(&c2, 1, 1) == "Go");
        std::printf("ok: an unknown trigger is blank, and a known one comes from the console\n");
    }

    // --- Mode says what the cue IS, and is blank when the port does not know ------------------
    // §A4 lists Mode. Of the nine missing columns this is the only one whose data the port already
    // holds (StoredCue::block), so it is the only one that could be added without inventing anything.
    {
        CueCellValues unknown;
        assert(unknown.mode.empty()); // a cue read from the file has no decoded block flag
        assert(cue_cell(unknown, CueColumn::Mode).text.empty());

        CueCellValues normal;
        normal.mode = "Normal";
        assert(cue_cell(normal, CueColumn::Mode).text == "Normal");
        assert(cue_cell(normal, CueColumn::Mode).editor == CellEditor::Choice);

        // A block cue stored by this port reports Block; a normal one reports Normal. Both come from
        // the console, not from a constant.
        Console c3{std::shared_ptr<OutputSink>{}};
        Programmer p3;
        assert(p3.apply(parse_command("Fixture 1 At Full", {})).ok);
        assert(c3.apply(parse_command("Store Cue 1", {}), p3).ok);
        const auto* sc = c3.find_cue(1, 1);
        assert(sc != nullptr);
        assert(!sc->block); // stored normally, so the mode is Normal and NOT Block
        std::printf("ok: Mode is blank when unknown and reports the cue's real block flag\n");
    }

    {
        // §A2 Fixture Sort and the choice-name helpers. The manual's wording is what is pinned here:
        // "The selected fixtures are displayed first in the sheets and they are displayed in the
        // selection order" -- NOT sheet order, which is the whole reason the sort is worth having.
        const std::vector<int> numbers{1, 2, 3, 4};

        // Selection order 4 then 2 => 4 first, then 2, then the untouched 1 and 3 in ORIGINAL order.
        const std::vector<int> sel{4, 2};
        const auto order = gma2port::fixture_sort_order(numbers.size(), sel, numbers);
        assert(order.size() == 4);
        assert(numbers[order[0]] == 4);
        assert(numbers[order[1]] == 2);
        assert(numbers[order[2]] == 1);
        assert(numbers[order[3]] == 3);

        // Order is SELECTION order, not numeric order: 3 then 1 must come out 3, 1.
        const std::vector<int> sel2{3, 1};
        const auto o2 = gma2port::fixture_sort_order(numbers.size(), sel2, numbers);
        assert(numbers[o2[0]] == 3);
        assert(numbers[o2[1]] == 1);

        // An empty selection is the identity permutation -- an unsorted sheet looks unchanged.
        const auto o3 = gma2port::fixture_sort_order(numbers.size(), {}, numbers);
        for (std::size_t i = 0; i < numbers.size(); ++i)
            assert(o3[i] == i);

        // A selected number that is not in the sheet is SKIPPED, not invented as a row.
        const std::vector<int> sel4{99, 2};
        const auto o4 = gma2port::fixture_sort_order(numbers.size(), sel4, numbers);
        assert(o4.size() == 4);
        assert(numbers[o4[0]] == 2);

        // The documented choice names. These are what the dialog prints, so a renumbering of the
        // enum without these changing would make the sheet claim a different feature.
        using FD = gma2port::FixtureDisplay;
        assert(std::strcmp(gma2port::symbol_output_name(FD::SymbolOutput::None), "None") == 0);
        assert(std::strcmp(gma2port::symbol_output_name(FD::SymbolOutput::Auto), "Auto") == 0);
        assert(std::strcmp(gma2port::symbol_output_name(FD::SymbolOutput::ValueLayer), "Value Layer") == 0);
        assert(std::strcmp(gma2port::symbol_output_name(FD::SymbolOutput::OutputLayer), "Output Layer") == 0);
        assert(std::strcmp(gma2port::symbol_output_name(FD::SymbolOutput::DmxLayer), "DMX Layer") == 0);
        assert(std::strcmp(gma2port::cue_colors_name(FD::CueColors::Off), "Off") == 0);
        assert(std::strcmp(gma2port::cue_colors_name(FD::CueColors::On), "On") == 0);
        assert(std::strcmp(gma2port::cue_colors_name(FD::CueColors::MyExec), "My Exec") == 0);
        // §A2 Cue Colors (manual key_ws_colors_cue): cyan = altered in the active cue, magenta =
        // tracked from a selected executor. A value in the active cue is Altered even when it is
        // also tracked; otherwise a tracked-only value is Tracked; otherwise Normal.
        const std::map<int, double> active{{1, 50.0}};
        const std::map<int, double> tracked{{1, 50.0}, {2, 80.0}};
        assert(gma2port::cue_color_role(active, tracked, 1) == gma2port::CueColorRole::Altered);
        assert(gma2port::cue_color_role(active, tracked, 2) == gma2port::CueColorRole::Tracked);
        assert(gma2port::cue_color_role(active, tracked, 3) == gma2port::CueColorRole::Normal);
        assert(gma2port::cue_color_role({}, {}, 1) == gma2port::CueColorRole::Normal);
        assert(gma2port::cue_color_role(active, tracked, 0) == gma2port::CueColorRole::Normal);
        std::printf("ok: Fixture Sort is selection order and the choice names match the manual\n");
    }

    // §A2 Display Fixture ID / Channel ID: the manual's own combination rule
    // (key_of_sheet_options_display). Same id -> one number even with both switches on; two different
    // ids with both on -> "FixtureID:ChannelID"; either alone prints that id; an id the show did not
    // carry is "-", never a fabricated number; both switches off keep the dense row number.
    {
        using gma2port::fixture_sheet_id_text;
        assert(fixture_sheet_id_text(101, 101, 101, false, false) == "101");
        assert(fixture_sheet_id_text(3, 667, 91, false, false) == "3");
        assert(fixture_sheet_id_text(3, 667, 91, true, true) == "667:91");
        assert(fixture_sheet_id_text(3, 101, 101, true, true) == "101");
        assert(fixture_sheet_id_text(3, 667, 91, true, false) == "667");
        assert(fixture_sheet_id_text(3, 667, 91, false, true) == "91");
        assert(fixture_sheet_id_text(3, 0, 0, true, true) == "-");
        assert(fixture_sheet_id_text(3, 0, 0, true, false) == "-");
        assert(fixture_sheet_id_text(3, 0, 0, false, true) == "-");
        assert(fixture_sheet_id_text(3, 667, 0, true, true) == "667");
        assert(fixture_sheet_id_text(3, 0, 91, true, true) == "91");
        std::printf("ok: Fixture ID/Channel ID text follows the manual's colon rule\n");
    }

    std::printf("all cell edit tests passed\n");
    return 0;
}
