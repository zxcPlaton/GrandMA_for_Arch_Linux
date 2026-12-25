#include "gma2port/sheet_options.hpp"
#include "gma2port/native_save.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

namespace gma2port {

// ---------------------------------------------------------------------------------------------
// The documented control tables (spec section A2..A5).
//
// The order inside each tab follows the specification's own list. The spec states that the exact
// order of some controls inside some tabs still needs a screenshot cross-check, so this is the
// documentation's order, not a claimed pixel match.
//
// `unsupported` marks a control this port cannot honour yet. It is LISTED (a user must be able to
// see it exists) but cannot be toggled, and nothing pretends to apply it.
// ---------------------------------------------------------------------------------------------

// ---- A2: Fixture Sheet ------------------------------------------------------------------------
// Official popup_select-font_v3-3.png: six rows, 10 12 14 16 18 22. The onPC 3.9.63.11 Sheet Options
// Display tab shows "Dejavu12" as the current Font value (evidence/ab-function-test.md row 47).
const char* const kSheetLayers[] = {"Value Layer", "Eff.Layer", "Value",      "Fade",
                                    "Delay",       "Align Off", "MAtricks",   "Special"};
const std::size_t kSheetLayerCount = sizeof(kSheetLayers) / sizeof(kSheetLayers[0]);

const char* const kFontSizes[] = {"10", "12", "14", "16", "18", "22"};
const std::size_t kFontSizeCount = std::size(kFontSizes);

// Official 3.9 help "Display — RDM Info": "RDM Info is an option in Channel, and Fixture sheets.
// The RDM info is a small RDM icon that will be displayed next to the fixture name or ID. Tapping
// the button opens the small Select RDM Info pop-up ... The options are: None ... Warning: The
// yellow RDM warning icon is displayed in the sheet. Alert: The red RDM alert icon is displayed in
// the sheet. Warning & Alert: Both icons ...". A Choice of four values, not a checkbox: the old
// Toggle could not represent Warning vs Alert vs both.
const char* const kRdmInfo[] = {"None", "Warning", "Alert", "Warning & Alert"};

namespace {

const char* const kReadout[] = {"Natural", "Percent",  "Decimal", "Hex",
                                "Physical", "Decimal16", "Hex16"};
const char* const kPresetReadout[] = {"Names", "Numbers", "Numbers & Names"};
const char* const kSymbolOutput[] = {"None", "Auto", "Value Layer", "Output Layer", "DMX Layer"};
const char* const kCueColors[] = {"Off", "On", "My Exec"};
// Official key_of_sheet_options_display.html ("MixColor Readout"): the small Select MixColor Readout
// pop-up offers RGB / CMY / Default ("the default selected in the setup — User Settings"). A
// three-way Choice, not a Toggle. The readout itself stays refused by name: the port groups
// COLORMIX*/COLORHSBO* into the MixColor column but has no decoded RGB<->CMY conversion model and
// no decoded Default MixColor Readout setting in DB_USER_SETTINGS (property-schema.tsv has no such
// field), so switching the choice cannot change a cell truthfully.
const char* const kMixColorReadout[] = {"RGB", "CMY", "Default"};
const char* const kSheetStyle[] = {"Horizontal", "Vertical"};

const SheetControl kFixtureTools[] = {
    {"Preset Control", ControlKind::Toggle, nullptr, 0, false},
    {"Layer Control", ControlKind::Toggle, nullptr, 0, false},
    {"Mask Control", ControlKind::Toggle, nullptr, 0, false},
    {"Multi Control", ControlKind::Toggle, nullptr, 0, false},
    // §A2 Tools: ScrollBar toggles. Vertical has a real widget (sheet_scroll.cpp) on the Fixture
    // Sheet when rows overflow; horizontal scrolls the attribute columns that do not fit at the
    // readable cell width (fixture_hscroll_layout + scrollbar_horizontal_rect).
    {"ScrollBar horizontal", ControlKind::Slider, nullptr, 0, false},
    {"ScrollBar vertical", ControlKind::Slider, nullptr, 0, false},
};

// The five documented Layer mask options for the CHANNEL and FIXTURE sheets, in the manual's own
// order. `key_of_sheet_options_layer_mask.html` (fetched, HTTP 200) names Select Layer and Select Mask
// as options "in Channel, Fixture, Content, and Tracking sheets"; Enable Mask, Follow Selected Mask and
// Save Mask Always carry the same four-sheet list. That is the five the A/B test (#42) counted on the
// desk, and the port only ever had four -- Select Layer was the missing one.
//
// Select Layer and Select Mask are DROPDOWNS in the manual ("This is a drop down list that allows you
// to select one of the data layers" / "one of the six predefined masks"), not buttons. The port listed
// Select Mask as a Button, which is the wrong control for a list of six.
// Select Layer is wired: its eight names are kSheetLayers (the Layer Control bar's own labels) and a
// click cycles SessionState::active_value_layer, which the Layer Control bar highlights and the
// encoder turn reads (`Workspace::layer_encoder_command`). Select Mask stays refused on its own list
// until the show's filter names are plumbed per window -- the click path fills `mask_filter_name`.
//
// Select Mask still refuses, but no longer because the filters are unknown. They ARE read
// (`gma2port::read_filters`, names and 96-bit masks from all 35 shows), which is why the reason changed
// from "not decoded" to "read but not applied". The list itself is not drawn: a Choice with an empty
// `choices` array cannot render a value, and the click handler indexes `choices[next]` -- so making this
// control clickable before the show's labels are plumbed into a per-window list would dereference a null
// array. The honest state until that plumbing exists is refused-with-the-real-reason, not a crash.
const SheetControl kFixtureLayerMask[] = {
    {"Select Layer", ControlKind::Choice, kSheetLayers, kSheetLayerCount, false},
    {"Select Mask", ControlKind::Choice, nullptr, 0, false},
    {"Enable Mask", ControlKind::Toggle, nullptr, 0, false},
    {"Follow Selected Mask", ControlKind::Toggle, nullptr, 0, false},
    {"Save Mask Always", ControlKind::Toggle, nullptr, 0, false},
};

const SheetControl kFixtureDisplay[] = {
    {"Sheet Style", ControlKind::Choice, kSheetStyle, 2, false},
    {"Font", ControlKind::Choice, kFontSizes, 6, false},
    {"Readout", ControlKind::Choice, kReadout, 7, false},
    {"Symbol Output", ControlKind::Choice, kSymbolOutput, 5, false},
    {"Symbol Feature", ControlKind::Toggle, nullptr, 0, false},
    {"Cue Colors", ControlKind::Choice, kCueColors, 3, false},
    {"Namefield", ControlKind::Toggle, nullptr, 0, false},
    {"Channel ID", ControlKind::Toggle, nullptr, 0, false},
    {"Fixture ID", ControlKind::Toggle, nullptr, 0, false},
    // Official manual (key_of_sheet_options_display): "Columns is an option in Channel, DMX,
    // Fixture, and Content sheets. Tapping the green input field allows you to set a number of
    // columns in the sheets. The column number is only used in Fixture and Content Sheets if the
    // sheet is in Vertical Sheet Style." A numeric field, not a checkbox.
    {"Columns", ControlKind::Number, nullptr, 0, false},
    {"Feature Sort", ControlKind::Toggle, nullptr, 0, false},
    {"Fixture Sort", ControlKind::Toggle, nullptr, 0, false},
    {"Marker", ControlKind::Toggle, nullptr, 0, false},
    {"Preset Readout", ControlKind::Choice, kPresetReadout, 3, false},
    {"Hide Empty Cells", ControlKind::Toggle, nullptr, 0, false},
    {"Merge Same Values", ControlKind::Toggle, nullptr, 0, false},
    {"MixColor Readout", ControlKind::Choice, kMixColorReadout, 3, true},
    // Display: RDM Info is the documented four-way pop-up (None/Warning/Alert/Warning & Alert).
    {"RDM Info", ControlKind::Choice, kRdmInfo, 4, true},
};

// The desk's Title Buttons tab, measured cell by cell on a 1552x928 onPC 3.9.63.11 screenshot
// (`onpc_recheck_titlebuttons.png`): a 5x7 grid with exactly 17 filled cells.
//
// The 17 are TWELVE fixed buttons plus FIVE Set buttons showing the CURRENT PAGE. That is not an
// interpretation: the executable carries the page mechanism as its own state
// (`ViewButtonPage`, `CurrentButtonPage`, `DB_VIEW_BUTTON_PAGE`, and the label `Set%d`), and the
// screenshot happens to show page 6-10 while page 1-5 is where a fresh show starts. The port used to
// list Set1..Set10 as ten separate buttons -- the page collapsed into a fake ten-button row -- and was
// missing five named controls entirely: Prog Only, Active Only, Parked, Seq+, Seq- and MixColor Readout
// (six named, five of them absent from the old list because "Readout" was already there separately).
//
// Page size is five, and the list below holds the FIXED buttons plus the five slots of page 1. Paging
// itself is not modelled here, and that loses nothing today: every Set button on this sheet is refused
// with a reason (the fixture and channel sheets draw a fixed column list, so a set has nothing to
// switch), so page 2 would show five buttons that say the same thing as page 1.
const SheetControl kFixtureTitleButtons[] = {
    {"Fixture Sort", ControlKind::Toggle, nullptr, 0, false},
    {"Feature Sort", ControlKind::Toggle, nullptr, 0, false},
    {"Link Faders", ControlKind::Toggle, nullptr, 0, false},
    {"Enable Mask", ControlKind::Toggle, nullptr, 0, false},
    {"Follow Mask", ControlKind::Toggle, nullptr, 0, false},
    // Prog Only / Active Only / Parked are FILTERS over what the sheet shows, so they only mean
    // something if the sheet can say where a value came from -- the same question Cue Colors answers.
    {"Prog Only", ControlKind::Toggle, nullptr, 0, false},
    {"Active Only", ControlKind::Toggle, nullptr, 0, false},
    {"Parked", ControlKind::Toggle, nullptr, 0, false},
    {"Seq+", ControlKind::Button, nullptr, 0, false},
    {"Seq-", ControlKind::Button, nullptr, 0, false},
    {"Readout", ControlKind::Toggle, nullptr, 0, false},
    {"MixColor Readout", ControlKind::Choice, kMixColorReadout, 3, true},
    {"Set1", ControlKind::Toggle, nullptr, 0, false},
    {"Set2", ControlKind::Toggle, nullptr, 0, false},
    {"Set3", ControlKind::Toggle, nullptr, 0, false},
    {"Set4", ControlKind::Toggle, nullptr, 0, false},
    {"Set5", ControlKind::Toggle, nullptr, 0, false},
};

// The desk's LOCAL MASK editor -- not four display choices.
//
// The list below is read off the dialog itself in onPC 3.9.63.11 (`onpc_recheck_masklocal.png`), and
// the strings behind it are in the executable in one block: `Fixture Mask`, `Invert`, `Rule`,
// `Attrib Mask`, `Invert`, `Rule`, then `Show if~Hide if` for the four rows, and at the bottom
// `Clear Fixture Mask`, `Clear Attribute Mask`, `Save`, `Save|Always`, `Loaded: %s`, `Load from:`.
//
// So the tab is a 2x4 RULE MATRIX -- two subject columns (Fixture, Attribute) by four rows
// (Show if / Hide if x normal / inverted) -- plus the actions. The port had four DISPLAY settings here
// (Readout, Preset Readout, Symbol Output, Cue Colors), which is the Display tab's content copied into
// a tab that in reality edits a mask. That mismatch is #45 in the A/B table.
//
// The rule values live in DB_FILTER (class 68) / DB_FILTER_POOL (66). Those ARE decoded now --
// `filters.cpp` reads every filter's label and its 96-bit mask across 35 shows -- but the mask's BIT
// ORDER is not established: `Minus Position` sets a bit the port cannot name, so applying it would hide
// the wrong fixtures. Every entry therefore still refuses, and `filter_application_gap` carries the
// reason. The matrix is LISTED without pretending to apply, which is the honest state: the data is
// read, the mapping is not proven.
const SheetControl kFixtureMaskLocal[] = {
    {"Fixture Mask", ControlKind::Toggle, nullptr, 0, false},
    {"Fixture Invert", ControlKind::Toggle, nullptr, 0, false},
    {"Fixture Rule Show if", ControlKind::Toggle, nullptr, 0, false},
    {"Fixture Rule Hide if", ControlKind::Toggle, nullptr, 0, false},
    {"Attribute Mask", ControlKind::Toggle, nullptr, 0, false},
    {"Attribute Invert", ControlKind::Toggle, nullptr, 0, false},
    {"Attribute Rule Show if", ControlKind::Toggle, nullptr, 0, false},
    {"Attribute Rule Hide if", ControlKind::Toggle, nullptr, 0, false},
    {"Clear Fixture Mask", ControlKind::Button, nullptr, 0, false},
    {"Clear Attribute Mask", ControlKind::Button, nullptr, 0, false},
    {"Save", ControlKind::Button, nullptr, 0, true},
    {"Save Always", ControlKind::Toggle, nullptr, 0, true},
    {"Load from", ControlKind::Choice, nullptr, 0, false},
};

const SheetTab kFixtureTabs[] = {
    {"Tools", kFixtureTools, std::size(kFixtureTools)},
    {"Layer Mask", kFixtureLayerMask, std::size(kFixtureLayerMask)},
    {"Display", kFixtureDisplay, std::size(kFixtureDisplay)},
    {"Title Buttons", kFixtureTitleButtons, std::size(kFixtureTitleButtons)},
    {"Mask (Local)", kFixtureMaskLocal, std::size(kFixtureMaskLocal)},
};

// ---- A3: Channel Sheet ------------------------------------------------------------------------
// Channel Sheet: no horizontal scrollbar, Sheet Style, Feature Sort, Merge Same Values or MixColor
// Readout. Display and Title Buttons use Channel Sort (the same selection order as Fixture Sort). Copying the Fixture list would have been wrong in a
// way that looks tidy.
const SheetControl kChannelTools[] = {
    {"Preset Control", ControlKind::Toggle, nullptr, 0, false},
    {"Layer Control", ControlKind::Toggle, nullptr, 0, false},
    {"Mask Control", ControlKind::Toggle, nullptr, 0, false},
    {"Multi Control", ControlKind::Toggle, nullptr, 0, false},
    // §A3 Tools: vertical scrollbar widget (sheet_scroll.cpp) when channel rows overflow.
    {"ScrollBar vertical", ControlKind::Slider, nullptr, 0, false},
};

// Same five as the Fixture sheet: the manual names Channel in the option list for every one of them.
// The filters behind Select Mask are read but not applied here either, for the same reason stated above.
// The two tabs differ elsewhere (no Sheet Style, no horizontal scrollbar) -- they do NOT differ here,
// and inventing a difference is how "looks tidy" becomes "is wrong".
const SheetControl kChannelLayerMask[] = {
    {"Select Layer", ControlKind::Choice, kSheetLayers, kSheetLayerCount, false},
    {"Select Mask", ControlKind::Choice, nullptr, 0, false},
    {"Enable Mask", ControlKind::Toggle, nullptr, 0, false},
    {"Follow Selected Mask", ControlKind::Toggle, nullptr, 0, false},
    {"Save Mask Always", ControlKind::Toggle, nullptr, 0, false},
};

const SheetControl kChannelDisplay[] = {
    {"Font", ControlKind::Choice, kFontSizes, 6, false},
    {"Readout", ControlKind::Choice, kReadout, 7, false},
    {"Symbol Output", ControlKind::Choice, kSymbolOutput, 5, false},
    {"Symbol Feature", ControlKind::Toggle, nullptr, 0, false},
    {"Cue Colors", ControlKind::Choice, kCueColors, 3, false},
    {"Namefield", ControlKind::Toggle, nullptr, 0, false},
    {"Channel ID", ControlKind::Toggle, nullptr, 0, false},
    {"Fixture ID", ControlKind::Toggle, nullptr, 0, false},
    {"Columns", ControlKind::Number, nullptr, 0, false},
    {"Channel Sort", ControlKind::Toggle, nullptr, 0, false},
    {"Marker", ControlKind::Toggle, nullptr, 0, false},
    {"Preset Readout", ControlKind::Choice, kPresetReadout, 3, false},
    {"Hide Empty Cells", ControlKind::Toggle, nullptr, 0, false},
    // Display: RDM Info is the documented four-way pop-up (None/Warning/Alert/Warning & Alert).
    {"RDM Info", ControlKind::Choice, kRdmInfo, 4, true},
};

const SheetControl kChannelTitleButtons[] = {
    {"Channel Sort", ControlKind::Toggle, nullptr, 0, false},
    {"Link Faders", ControlKind::Toggle, nullptr, 0, false},
    {"Enable Mask", ControlKind::Toggle, nullptr, 0, false},
    {"Follow Mask", ControlKind::Toggle, nullptr, 0, false},
    {"Readout", ControlKind::Toggle, nullptr, 0, false},
    {"Set1", ControlKind::Toggle, nullptr, 0, false},
    {"Set2", ControlKind::Toggle, nullptr, 0, false},
    {"Set3", ControlKind::Toggle, nullptr, 0, false},
    {"Set4", ControlKind::Toggle, nullptr, 0, false},
    {"Set5", ControlKind::Toggle, nullptr, 0, false},
};

// §A3 Mask (Local): official key_mask_local.html -- "Mask (local) ... This tab is available in the
// Channel, Fixture, Content, and Tracking Sheets. It is used to define a local mask for a specific
// sheet." Same rule matrix and actions as the Fixture Sheet's tab (kFixtureMaskLocal); the Channel
// renderer applies LocalMaskRules via local_mask_kept_rows() and the click handler accepts
// Load from / Clear / rule toggles for the Channel sheet.
const SheetTab kChannelTabs[] = {
    {"Tools", kChannelTools, std::size(kChannelTools)},
    {"Layer Mask", kChannelLayerMask, std::size(kChannelLayerMask)},
    {"Display", kChannelDisplay, std::size(kChannelDisplay)},
    {"Title Buttons", kChannelTitleButtons, std::size(kChannelTitleButtons)},
    {"Mask (Local)", kFixtureMaskLocal, std::size(kFixtureMaskLocal)},
};

// ---- A4: Sequence Executor Sheet --------------------------------------------------------------
const char* const kLinkMode[] = {"Link Selected", "Not Linked", "Link Last Go"};

const SheetControl kSeqTools[] = {
    // §A4 Tools ScrollBar horizontal: live on the Sequence Executor Sheet (natural-width cue table
    // scrolled in pixels by cue_hscroll + scrollbar_horizontal_rect in ui.cpp / main.cpp).
    {"ScrollBar horizontal", ControlKind::Slider, nullptr, 0, false},
    // §A3 Tools: vertical scrollbar widget on the Sequence Executor Sheet when cue rows overflow.
    {"ScrollBar vertical", ControlKind::Slider, nullptr, 0, false},
};

const SheetControl kSeqLayerMask[] = {
    {"Link Mode", ControlKind::Choice, kLinkMode, 3, false},
};

const SheetControl kSeqDisplay[] = {
    // Font is an option in ALL sheets (manual). cue_column_layout() reads the chosen size for the
    // Sequence Executor Sheet's header and row heights, so it is live here.
    {"Font", ControlKind::Choice, kFontSizes, 6, false},
    {"Cue Color Columns", ControlKind::Toggle, nullptr, 0, false},
    {"Autoscroll", ControlKind::Toggle, nullptr, 0, false},
    {"Hide Timing Countdown", ControlKind::Toggle, nullptr, 0, false},
};

const SheetControl kSeqTitleButtons[] = {
    {"Auto Scroll", ControlKind::Toggle, nullptr, 0, false},
    {"Link Mode", ControlKind::Toggle, nullptr, 0, false},
    {"Link Encoders", ControlKind::Toggle, nullptr, 0, false},
    {"Hide Timing Countdown", ControlKind::Toggle, nullptr, 0, false},
    {"Set1", ControlKind::Toggle, nullptr, 0, false},
    {"Set2", ControlKind::Toggle, nullptr, 0, false},
    {"Set3", ControlKind::Toggle, nullptr, 0, false},
    {"Set4", ControlKind::Toggle, nullptr, 0, false},
    {"Set5", ControlKind::Toggle, nullptr, 0, false},
};

const SheetTab kSeqTabs[] = {
    {"Tools", kSeqTools, std::size(kSeqTools)},
    {"Layer Mask", kSeqLayerMask, std::size(kSeqLayerMask)},
    {"Display", kSeqDisplay, std::size(kSeqDisplay)},
    {"Title Buttons", kSeqTitleButtons, std::size(kSeqTitleButtons)},
};

// ---- A5: DMX Sheet ----------------------------------------------------------------------------
const char* const kShowAdditional[] = {"Show only Values", "Show IDs", "Show Attributes",
                                       "Show Address"};

const SheetControl kDmxTools[] = {
    // §A5 Tools ScrollBar vertical: the 512-channel grid overflows the body and dmx_monitor /
    // dmx_channel_at_in / the renderer's scrollbar share dmx_grid_metrics().
    {"ScrollBar vertical", ControlKind::Slider, nullptr, 0, false},
    {"Link Encoders", ControlKind::Toggle, nullptr, 0, false},
    {"DMX Readout Absolute", ControlKind::Toggle, nullptr, 0, false},
};

const SheetControl kDmxDisplay[] = {
    // Manual: Font is an option in all sheets. dmx_cell_rect() reads the chosen size (cell height
    // font+4, glyph scale 2 at >= 18), so it is live here.
    {"Font", ControlKind::Choice, kFontSizes, 6, false},
    {"Readout", ControlKind::Choice, kReadout, 7, false},
    {"Columns", ControlKind::Number, nullptr, 0, false},
    {"Show Additional", ControlKind::Choice, kShowAdditional, 4, false},
    {"Show Only Selected", ControlKind::Toggle, nullptr, 0, false},
    {"Programmer Colors", ControlKind::Toggle, nullptr, 0, false},
};

const SheetControl kDmxTitleButtons[] = {
    {"Release All", ControlKind::Button, nullptr, 0, false},
    {"Link Encoders", ControlKind::Toggle, nullptr, 0, false},
    {"Show Additional", ControlKind::Toggle, nullptr, 0, false},
    {"Show Only Selected", ControlKind::Toggle, nullptr, 0, false},
    {"Programmer Colors", ControlKind::Toggle, nullptr, 0, false},
};

const SheetTab kDmxTabs[] = {
    {"Tools", kDmxTools, std::size(kDmxTools)},
    {"Display", kDmxDisplay, std::size(kDmxDisplay)},
    {"Title Buttons", kDmxTitleButtons, std::size(kDmxTitleButtons)},
};

} // namespace

// ---------------------------------------------------------------------------------------------

const SheetTab* sheet_tabs(SheetKind kind, std::size_t& count) {
    switch (kind) {
    case SheetKind::Fixture:
        count = std::size(kFixtureTabs);
        return kFixtureTabs;
    case SheetKind::Channel:
        count = std::size(kChannelTabs);
        return kChannelTabs;
    case SheetKind::SequenceExec:
        count = std::size(kSeqTabs);
        return kSeqTabs;
    case SheetKind::Dmx:
        count = std::size(kDmxTabs);
        return kDmxTabs;
    }
    count = 0;
    return nullptr;
}

bool control_has_backend(const char* label) {
    if (label == nullptr)
        return false;
    // Exactly the controls whose value a renderer or handler READS. A literal list rather than an
    // inferred one, so adding a control without wiring it fails sheet_options_tests.cpp instead of
    // shipping a switch that lies. "Live on AT LEAST ONE sheet" is what this form answers; the
    // per-sheet question is control_has_backend(SheetKind, label) below.
    static const char* const kHonoured[] = {
        // "Columns" now has a numeric backend on Fixture (Vertical style), Channel and DMX.
        "Columns",
        "Release All",           // A5 DMX: releases the programmer
        "Show Additional",       // A5 DMX readout variant
        "DMX Readout Absolute",  // A5 DMX
        "Show Only Selected",    // A5 DMX
        "Programmer Colors",     // A5 DMX
        "Channel ID",            // A3 Channel Sheet column
        "Fixture ID",            // A3 Channel Sheet column
        "Hide Empty Cells",      // A3 Channel Sheet filter
        "Enable Mask",           // A3 Layer Mask filter
        "Channel Sort",          // A3 column ordering
        "Hide Timing Countdown", // A4 Sequence Executor Sheet
        "Autoscroll",            // A4 Sequence Executor Sheet
        "Auto Scroll",           // A4 Title Buttons name for the same switch
        "Link Mode",             // A4 which executor the sheet follows
        "Set1", "Set2", "Set3", "Set4", "Set5", // A4 column sets
        // §A2 Fixture Sheet. Before this, all 48 of its controls were dead; every entry below is now
        // READ by the renderer, which is the only thing that makes membership here honest.
        "Sheet Style",    // A2 Horizontal/Vertical fixture list
        "Namefield",      // A2 draw the fixture name
        "Fixture Sort",  // A2 selected first, in selection order (documented)
        "Cue Colors",    // A2 colour a value by its source
        "Symbol Output", // A2 the intensity square beside the name
        "Feature Sort",  // A2 fixture order by the earliest attribute feature the fixture drives
        // §A2 Title Buttons: both row filters are implemented (fixture_row_filter + the renderer's
        // Active/Prog pass) and the Fixture Sheet defaults draw them ON, so refusing a click on
        // their checkbox was a dead switch over a live backend.
        "Prog Only",
        "Active Only",
        "Merge Same Values", // A2 Fixture Sheet attribute cell merge (attribute_cell merge_same)
        "Symbol Feature",    // A2/A3 feature glyphs (dimmer bar / position cross / colour square / gobo)
        // §A2/A3 Tools: the three sheet bottom bars, drawn by sheet_bars.cpp and clicked through
        // apply_sheet_bar_hit -- a real backend, not a decorative toggle.
         "Preset Control", "Mask Control", "Multi Control", "Font", "ScrollBar vertical",
         // Readout is documented for Fixture, Channel and Sequence Executor sheets. ONE model
        // (gma2port/readout.hpp) drives all three, so one entry covers them.
        "Readout"
    };
    for (const char* name : kHonoured)
        if (std::strcmp(name, label) == 0)
            return true;
    return false;
}

// The (sheet, label) answer. Each list below was READ OFF the renderer, not guessed from the spec:
// these are the reads that actually exist in port/src/ui.cpp and port/src/main.cpp. A control that is
// absent from its sheet's list is REFUSED AT THE CLICK SITE, which is the only way a dead switch stops
// pretending -- the measured defect was 26 of the Channel Sheet's 33 controls flipping while nothing
// on screen changed.
//
// `Readout`, `Namefield`, `Cue Colors` and `Symbol Output` are deliberately NOT in the Channel list:
// the Fixture Sheet's renderer reads them, the Channel Sheet's does not. This asymmetry is the whole
// reason the pair form exists.
bool control_has_backend(SheetKind sheet, const char* label) {
    if (label == nullptr)
        return false;
    static const char* const kFixture[] = {
        "Sheet Style", "Namefield", "Fixture Sort", "Cue Colors", "Symbol Output",
        "Feature Sort", "Prog Only", "Active Only", "Merge Same Values", "Preset Readout",
        "Symbol Feature", "Channel ID", "Fixture ID",
        // §A2 Title Buttons: the manual assigns Prog Only / Active Only as the default masks of the
        // Set1 / Set2 title buttons on Channel and Fixture sheets. Set1/Set2 are therefore aliases
        // of that same row-filter backend (they read/write the same mask state). Set3..Set5 keep
        // their default Parked / Seq+ / Seq- masks, which this port has no data for.
        "Set1", "Set2",
        "Readout", "Hide Empty Cells", "Enable Mask", "Follow Selected Mask", "Follow Mask",
        "Select Mask", "Select Layer", "Marker",
        "Fixture Mask", "Fixture Invert", "Fixture Rule Show if", "Fixture Rule Hide if",
        "Attribute Mask", "Attribute Invert", "Attribute Rule Show if", "Attribute Rule Hide if",
        "Clear Fixture Mask", "Clear Attribute Mask", "Layer Control",
        "Preset Control", "Mask Control", "Multi Control", "Columns", "Font",
        "ScrollBar vertical", "Load from",
        // §A2 Tools ScrollBar horizontal: horizontal style scrolls the attribute columns that do
        // not fit (fixture_hscroll_layout + scrollbar_horizontal_rect in ui.cpp / main.cpp).
        "ScrollBar horizontal"
    };
    static const char* const kChannel[] = {
        "Channel ID", "Fixture ID", "Hide Empty Cells", "Enable Mask", "Follow Selected Mask",
        "Follow Mask", "Select Mask", "Select Layer", "Marker", "Channel Sort",
         "Layer Control", "Preset Control", "Mask Control", "Multi Control", "Columns", "Font",
         "ScrollBar vertical",
         // The Channel Sheet's value column is a raw DMX byte, formatted through the SAME readout model
        // the Fixture Sheet uses. Documented for both sheets, wired for both.
        "Readout",
        // §A3 Display: Namefield (fixture name from the patch table), Cue Colors (cue_color_role),
        // Symbol Output (intensity square), Preset Readout (attribute_preset_of) are all wired in
        // the Channel Sheet renderer and click handler -- documented for Channel by the manual.
        "Namefield", "Cue Colors", "Symbol Output", "Preset Readout", "Symbol Feature",
        // Channel title buttons expose the masks through Set1/Set2 directly (Prog Only / Active
        // Only are the defaults of those buttons on the Channel Sheet).
        "Set1", "Set2",
        // §A3 Mask (Local): the Channel Sheet has the same local-mask rule matrix as the Fixture
        // Sheet (official key_mask_local.html names Channel first), and the renderer/click handler
        // already apply LocalMaskRules and Load from on Channel. Save/Save Always stay refused by
        // name (DB_FILTER write not decoded) through the reason table.
        "Fixture Mask", "Fixture Invert", "Fixture Rule Show if", "Fixture Rule Hide if",
        "Attribute Mask", "Attribute Invert", "Attribute Rule Show if", "Attribute Rule Hide if",
        "Clear Fixture Mask", "Clear Attribute Mask", "Load from"
    };
    // §A4 Set1-Set5, read by the cue sheet's column filter (ui.cpp reads cue_column_in_set with
    // session.cue_column_set). The set buttons on the FIXTURE and CHANNEL sheets are deliberately NOT
    // here: neither renderer consults a column set, so a Set there would be a switch that lies. That
    // asymmetry is measured, not stylistic -- see the note in kFixture above.
    static const char* const kSequenceExec[] = {
        "Hide Timing Countdown", "Autoscroll", "Auto Scroll", "Link Mode",
        // §A4 Display Font: cue_column_layout reads sheet_font_size for header and row heights.
        "Font",
        "Set1", "Set2", "Set3", "Set4", "Set5",
        "Link Encoders",
        "ScrollBar vertical",
        // §A4 Tools ScrollBar horizontal: the cue table keeps natural column widths and scrolls in
        // pixels (cue_column_layout(..., scroll_px, true), cue_hscroll_content_width, cue_hscroll).
        "ScrollBar horizontal"
    };
    static const char* const kDmx[] = {
        // Columns sets the DMX monitor's grid width (SessionState::dmx_columns, read by
        // dmx_cell_rect and dmx_channel_at). Font sets the cell height/glyph scale the same way.
        // ScrollBar vertical moves SessionState::dmx_scroll, read by dmx_monitor and the hit test.
        "Columns", "Font", "ScrollBar vertical", "Release All", "Show Additional",
        "DMX Readout Absolute", "Show Only Selected", "Programmer Colors", "Link Encoders",
        // §A5 Display Readout: dmx_monitor formats the cell value through readout_text().
        "Readout"
    };
    const char* const* list = nullptr;
    std::size_t n = 0;
    switch (sheet) {
    case SheetKind::Fixture:
        list = kFixture;
        n = std::size(kFixture);
        break;
    case SheetKind::Channel:
        list = kChannel;
        n = std::size(kChannel);
        break;
    case SheetKind::SequenceExec:
        list = kSequenceExec;
        n = std::size(kSequenceExec);
        break;
    case SheetKind::Dmx:
        list = kDmx;
        n = std::size(kDmx);
        break;
    }
    for (std::size_t i = 0; i < n; ++i)
        if (std::strcmp(list[i], label) == 0)
            return true;
    return false;
}

// WHY a control is refused. Grouped by the ACTUAL missing thing, because the same label can be refused
// for different reasons on different sheets, and because "the port cannot read this" and "the show has
// no such data" are different statements that an operator deserves to tell apart.
const char* control_unsupported_reason(const char* label) {
    if (label == nullptr)
        return nullptr;
    struct Entry {
        const char* label;
        const char* reason;
    };
    static const Entry kReasons[] = {
        // --- gaps in the SHOW DATA, which would stay gaps in onPC too ---
        // Measured on the real shows as well as the two demo shows: class 320 exists on the four real
        // shows as ONE 12,420-byte record with no printable run of 4+ bytes (so no RDM strings to
        // decode), and the demo shows carry no class-320 record at all. The absence is measured, not
        // assumed for the demo files only.
        // Manual: RDM Info draws a yellow warning / red alert icon next to the fixture name or ID
        // from the fixture's RDM data. Measured on the four real shows: class 320 exists as ONE
        // 12,420-byte record with 0 printable runs >= 4 bytes and no decoded per-fixture warning or
        // alert flags, so no icon can be drawn truthfully; the four documented choices
        // (None/Warning/Alert/Warning & Alert) are modelled, the icon backend is not.
        {"RDM Info",
         "RDM Info needs per-fixture RDM warning/alert flags; class 320 carries one 12420-byte record with 0 printable strings on the real shows checked, so no RDM icon backend exists"},
        // Manual key_of_sheet_options_display.html: MixColor Readout selects how the MixColor
        // attributes are presented (RGB / CMY / Default). Measured: the real shows do carry MixColor
        // attributes (mean girls has `MixColor=1`; attribute_columns.cpp maps COLORMIX*/COLORHSBO* to
        // the MixColor column), but there is no RGB<->CMY conversion model or user-setting default in
        // this port, so the readout choice cannot change a cell truthfully.
        {"MixColor Readout",
         "the manual's RGB/CMY/Default choice is listed, but changing it is refused by name: the "
         "port has no RGB<->CMY MixColor conversion model and DB_USER_SETTINGS has no decoded "
         "Default MixColor Readout field in evidence/property-schema.tsv"},
        // Manual key_of_sheet_options_display.html: "Cue Color Columns is an option in Executor and
        // Tracking sheets. The Appearance keyword can be used to give a color to individual cues.
        // This option changes how this color is displayed in the sheets." The port decodes cue level
        // values (CueLevels) and has no Appearance / cue-colour field in evidence/property-schema.tsv
        // or the class-53 decoder, so there is no cue colour to place in number/name/info columns.
        {"Cue Color Columns",
         "needs per-cue Appearance colour data; the show's cue records carry no decoded colour field "
         "and the Appearance command is not modelled, so only level is decoded"},
        // Manual h_key_of_sheet_options_tools.html: "With this option it is possible to turn on or
        // off the horizontal scroll bar at the bottom of the sheet. The scroll bar is only visible if
        // it is needed." Both Fixture and Sequence Executor layouts fit the sheet width (fixture
        // attribute columns are sized by attribute_fit_cell_width; cue_column_layout divides the
        // window width), so the port has no horizontal overflow for a bar to scroll.
        // Manual h_key_of_sheet_options_tools.html: "The scroll bar is only visible if it is needed."
        // On the Fixture Sheet the horizontal bar now scrolls overflow attribute columns
        // (fixture_hscroll_layout). The Sequence Executor's cue columns are still fitted to the
        // sheet width by cue_column_layout, so on that sheet there is no overflow to scroll.
        {"ScrollBar horizontal",
         "the Channel Sheet fits its columns to the sheet width (channel_sheet_grid), so there is "
         "no scrolled content for a horizontal bar to move; the Fixture and Sequence Executor "
         "sheets have live horizontal bars"},
        // Font has a real size backend on all four sheets (sheet_font_size in SessionState, read by
        // fixture_sheet_layout/fixture_vertical_layout/channel_sheet_grid, dmx_cell_rect and
        // cue_column_layout).
        // Preset Control, Mask Control and Multi Control now have a real backend (sheet_bars.cpp):
        // their reasons were removed, because an honoured control with a refusal reason would make
        // the dialog contradict itself.
// Mask (Local) rows are implemented in memory: LocalMaskRules is read by both sheets and applied
// with the Select Mask filter; the rule values are NOT written back into the show (Save/Load
// below refuse by name because DB_FILTER write layout is not decoded).
        {"Save", "filter objects are read-only here; writing one back into a show is not implemented"},
        {"Save Always", "filter objects are read-only here; writing one back into a show is not implemented"},
        // Manual key_of_sheet_options_layer_mask.html: "If the sheet has a local mask loaded from
        // the mask pool and this mask is not locked, then you can activate the Save Mask Always
        // function if you want changes made in the local settings to be saved back into the mask in
        // the pool." Mask (Local) edits are in-memory (LocalMaskRules); DB_FILTER write bytes are
        // not decoded, so there is no pool object to write back into.
        {"Save Mask Always",
         "saves the local mask back into the mask object in the pool; DB_FILTER write bytes are not "
         "decoded here, so filter objects stay read-only"},
        // Manual key_of_sheet_options_title_buttons.html: "Link Faders is available in Channel and
        // Fixture Sheets. When Link Faders are active, the selected fixtures and the currently
        // selected feature is used for the Dynamic Channel Pages." Manual ch_pages.html: the fader
        // row is switched to ChannelFaders (static pages from a Channel Pool / dynamic pages filled
        // by selected fixtures and attributes). The port's bottom row always draws executors
        // 201.. and has no channel-page or fader reassignment model.
        {"Link Faders",
         "needs Dynamic Channel Pages: the port's fader row always shows executors 201.., with no "
         "ChannelFader page model to repopulate from the selected fixtures and feature"},
        // §A2 Title Buttons: the desk's own 17 cells include these, and each needs a piece of model this
        // port does not have. Named individually because "not supported" without the missing piece is
        // indistinguishable from a bug -- and because the measured defect this replaces was exactly that:
        // five desk controls missing from the tab while ten fake ones (Set1..Set10 as separate buttons)
        // stood in their place.
        // Feature Sort / Prog Only / Active Only were stale refusals: their backends
        // (feature_sort_order, fixture_row_filter, the renderer's Active/Prog pass) exist and the
        // Fixture Sheet defaults them ON. Removed so the dialog cannot contradict the picture.
        // Official key_of_sheet_options_title_buttons.html: on Channel/Fixture sheets Prog Only,
        // Active Only, Parked, Seq+ and Seq- are the DEFAULT MASKS assigned to the Set1..Set5 title
        // buttons ("This is the Set3/Set4/Set5 button with a default assigned mask"). Prog Only and
        // Active Only have real row-filter backends; the remaining three depend on data this port
        // does not carry (parked values from the show, sequence start/stop flags on channels), so
        // they refuse by name instead of pretending to be sequence navigation.
        {"Parked", "Title Button Set3 default mask: needs parked values from the show; parking is not read or written here"},
        {"Seq+", "Title Button Set4 default mask: needs sequence start flags on channels; no sequence context is modelled"},
        {"Seq-", "Title Button Set5 default mask: needs sequence stop flags on channels; no sequence context is modelled"},
        // Official key_of_sheet_options_title_buttons.html: on Channel/Fixture sheets the Set
        // buttons "function as masks that can be toggled On or Off. The first 5 set buttons have a
        // default loaded mask, but can be changed" -- the defaults are the named Prog Only / Active
        // Only / Parked / Seq+ / Seq- buttons already listed. Reassigning an arbitrary show mask to a
        // Set button needs mask storage per title button, which this port does not model; on the
        // Sequence Executor sheet Set1..Set5 are live column sets.
        // Set1/Set2 are live on Fixture and Channel as the default Prog Only / Active Only masks
        // (and on Sequence Executor as column sets), so no sheet refuses them by name any more.
        {"Set3", "Title Button Set3: default Parked mask is not modelled (no parked values); arbitrary per-Set mask assignment is not modelled"},
        {"Set4", "Title Button Set4: default Seq+ mask is not modelled (no sequence context); arbitrary per-Set mask assignment is not modelled"},
        {"Set5", "Title Button Set5: default Seq- mask is not modelled (no sequence context); arbitrary per-Set mask assignment is not modelled"},
    };
    for (const auto& e : kReasons)
        if (std::strcmp(e.label, label) == 0)
            return e.reason;
    return nullptr;
}

const char* control_unsupported_reason(SheetKind sheet, const char* label) {
    if (label == nullptr)
        return nullptr;
    // A live control has no refusal reason on this sheet. Returning another sheet's reason over a
    // working switch is the contradiction this form exists to prevent.
    if (control_has_backend(sheet, label))
        return nullptr;
    // No per-sheet gap remains: the one override (Link Encoders on the Sequence Executor) is now a
    // live control (Executor Toolbar: Master / Rate / Off Time), so the sheet-less reason table is
    // the only source left. Kept as a function so future per-sheet gaps have one place to go.
    return control_unsupported_reason(label);
}

const char* sheet_kind_name(SheetKind kind) {
    switch (kind) {    case SheetKind::Fixture:
        return "Fixture Sheet";    case SheetKind::Channel:
        return "Channel Sheet";
    case SheetKind::SequenceExec:
        // The spec explicitly rejects the invented name "Cue Sheet" for this window.
        return "Sequence Executor Sheet";
    case SheetKind::Dmx:
        return "DMX Sheet";
    }
    return "";
}

bool sheet_kind_of_window(int window_type, SheetKind& out) {
    // The window-type enum's own numbering, as Ui::window_type_name() reports it: Empty=0,
    // FixtureSheet=1, ChannelSheet=2, CueSheet=3, Playback=4, Setup=5, Patch=6, Dmx=7, ... A switch on
    // the ENUM values rather than on a title string, so a renamed title cannot change which kind a
    // window gets its defaults from.
    switch (window_type) {
    case 1: // FixtureSheet
        out = SheetKind::Fixture;
        return true;
    case 2: // ChannelSheet
        out = SheetKind::Channel;
        return true;
    case 3: // CueSheet
        out = SheetKind::SequenceExec;
        return true;
    case 7: // Dmx
        out = SheetKind::Dmx;
        return true;
    default:
        // Setup, Patch, Playback, Pool, Stage View and the empty cell are NOT sheets: no options
        // dialog, and therefore no defaults to seed.
        return false;
    }
}

bool sheet_kind_from_title(const std::string& title, SheetKind& out) {
    // Match the titles the window renderer uses. Setup/Patch/Playback/Network/Empty are NOT sheets
    // and deliberately have no match: giving them a generic options dialog would be the very
    // universal menu the spec forbids.
    if (title == "FIXTURE SHEET") {
        out = SheetKind::Fixture;
        return true;
    }
    if (title == "CHANNEL SHEET") {
        out = SheetKind::Channel;
        return true;
    }
    if (title == "CUE SHEET" || title == "SEQUENCE EXECUTOR SHEET") {
        out = SheetKind::SequenceExec;
        return true;
    }
    if (title == "DMX") {
        out = SheetKind::Dmx;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------
// per-instance state
// ---------------------------------------------------------------------------------------------

void SheetOptionsState::reset(SheetKind kind) {
    std::size_t n = 0;
    (void)sheet_tabs(kind, n);
    kind_ = kind;
    tab_count_ = std::min(n, kMaxTabs);
    values_ = {};
    active_tab = 0;
    mask_filter_name.clear();
    local_mask_filter_name.clear();

    // Font default: onPC 3.9.63.11 showed "Dejavu12" in the Display tab Font row, i.e. the 12 size
    // (index 1 in kFontSizes). Seeded so the dialog reads 12 before any click.
    {
        std::size_t tn = 0;
        const SheetTab* tabs = sheet_tabs(kind, tn);
        for (std::size_t t = 0; t < tn; ++t)
            for (std::size_t c = 0; c < tabs[t].control_count; ++c)
                if (std::string(tabs[t].controls[c].label) == "Font")
                    set_value(t, c, 1);
    }
    // Documented default for Columns: the onPC 3.9.63.11 Sheet Options field was observed showing
    // 20 (evidence/ab-function-test.md row 48), and the manual describes it as a numeric input
    // field, not a checkbox. Seeded for the three sheet kinds whose Display tab carries it.
    {
        std::size_t tn = 0;
        const SheetTab* tabs = sheet_tabs(kind, tn);
        for (std::size_t t = 0; t < tn; ++t)
            for (std::size_t c = 0; c < tabs[t].control_count; ++c)
                if (std::string(tabs[t].controls[c].label) == "Columns" &&
                    tabs[t].controls[c].kind == ControlKind::Number)
                    set_value(t, c, 20);
    }

    // Documented defaults. Where the documentation does not fix a default, the first listed value
    // is used, which is what a fresh window shows for Readout ("Natural") and Link Mode
    // ("Link Selected"). Toggles start off; a toggle this port cannot honour also stays off, which
    // is honest: nothing is applied.
    if (kind == SheetKind::SequenceExec) {
        // Link Mode is the FIRST control of tab index 1 (Layer Mask).
        set_value(1, 0, 0); // Link Selected
    }
    // A name column is visible on the actual default Fixture Sheet. Keep the dialog's
    // default in sync with the renderer; otherwise saving one unrelated option hides names.
    if (kind == SheetKind::Fixture) {
        std::size_t n = 0;
        const auto* tabs = sheet_tabs(kind, n);
        for (std::size_t t = 0; t < n; ++t)
            if (std::string(tabs[t].name) == "Display")
                for (std::size_t c = 0; c < tabs[t].control_count; ++c)
                    if (std::string(tabs[t].controls[c].label) == "Namefield" ||
                        std::string(tabs[t].controls[c].label) == "Marker" ||
                        std::string(tabs[t].controls[c].label) == "Preset Readout") set_value(t,c,1);
    }
    // §A2: a fresh Fixture Sheet on the desk shows FIVE title buttons in its header -- measured on
    // the same screenshot, in the same default state, that A/B #12 compared against: Readout Natural,
    // Active Only, Prog Only, Feature Sort, Fixture Sort. The port showed NONE, which is why the
    // recheck recorded `fixture-title-buttons: (none)` against a desk that draws five.
    //
    // Only the two whose values this port READS are switched on: Fixture Sort (the fixture list puts
    // selects first, in selection order) and Readout (the value formatter). Active Only, Prog Only and
    // Feature Sort need per-cell provenance/feature data the decoder does not carry, so they stay
    // listed and OFF rather than drawn as headers that change nothing -- turning them on to match a
    // count would be exactly the decorative-control defect this project keeps finding.
    if (kind == SheetKind::Fixture) {
        std::size_t n = 0;
        const auto* tabs = sheet_tabs(kind, n);
        std::size_t tbi = n;
        for (std::size_t i = 0; i < n; ++i)
            if (std::string(tabs[i].name) == "Title Buttons")
                tbi = i;
        if (tbi < n) {
            const auto& tb = tabs[tbi];
            for (std::size_t c = 0; c < tb.control_count; ++c) {
                const std::string label = tb.controls[c].label;
                // Feature Sort joins them: the ordering backend exists now (`feature_sort_order`), so
                // this is a switch that changes the picture rather than a decorative tick. The comment
                // above used to keep it off for lack of feature data; that reason is gone.
                // All five of the desk's default title buttons are on now. Each one is READ: Readout by the
                // value formatter, Fixture Sort by the selection-first ordering, Feature Sort by
                // `feature_sort_order`, and Active Only / Prog Only by the row filter in the Fixture Sheet.
                if (label == "Fixture Sort" || label == "Readout" || label == "Feature Sort" ||
                    label == "Active Only" || label == "Prog Only")
                    set_value(tbi, c, 1);
            }
        }
    }
}

int SheetOptionsState::value(std::size_t tab, std::size_t control) const {
    if (tab >= tab_count_ || tab >= kMaxTabs || control >= kMaxControls)
        return 0;
    return values_[tab][control];
}

bool SheetOptionsState::set_value(std::size_t tab, std::size_t control, int v) {
    if (tab >= tab_count_ || tab >= kMaxTabs || control >= kMaxControls)
        return false;
    std::size_t n = 0;
    const SheetTab* tabs = sheet_tabs(kind_, n);
    if (tabs == nullptr || tab >= n)
        return false;
    const SheetTab& t = tabs[tab];
    if (control >= t.control_count)
        return false;
    const SheetControl& c = t.controls[control];
    // An unsupported control must not change: accepting the value would let the UI show a setting
    // that the engine never applies.
    if (c.unsupported)
        return false;
    if (c.kind == ControlKind::Choice) {
        if (v < 0 || static_cast<std::size_t>(v) >= c.choice_count)
            return false;
    } else if (c.kind == ControlKind::Toggle) {
        if (v < 0 || v > 1)
            return false;
    } else if (c.kind == ControlKind::Number) {
        // 1..512: the DMX universe is 512 channels, so more columns than channels cannot be shown
        // and zero columns is not a layout. Out-of-range input is refused, not silently clamped.
        if (v < 1 || v > 512)
            return false;
    }
    values_[tab][control] = v;
    return true;
}

// ---------------------------------------------------------------------------------------------
// per-type defaults (§A1)
// ---------------------------------------------------------------------------------------------

namespace {

// One saved default per sheet TYPE. A fixed array indexed by SheetKind, with a "set" flag so an
// unsaved kind is distinguishable from one whose saved values happen to be all zero -- reporting
// "loaded" when nothing was ever saved is exactly the fake success the spec forbids.
struct SavedDefault {
    bool present = false;
    std::size_t tab_count = 0;
    std::array<std::array<int, SheetOptionsState::kMaxControls>, SheetOptionsState::kMaxTabs> values{};
    std::string mask_filter_name;
    std::string local_mask_filter_name;
};

// An accessor rather than a global object: a global would need an out-of-line definition and this
// keeps the state in one place without a static-init order question.
SavedDefault& saved(SheetKind kind) {
    static std::array<SavedDefault, 4> all{};
    const std::size_t i = static_cast<std::size_t>(kind);
    return all[i < all.size() ? i : 0];
}

} // namespace

// §A1 persistence: the saved defaults used to die with the process, so "Save to Default" survived
// exactly until the next restart -- which makes it a setting, not a default. They now live in a small
// text file in the user's config directory.
//
// The static above is only the in-process cache; the FILE is what carries a default across restarts.
// A missing, unreadable or malformed file yields "no default saved" rather than a guess: reporting a
// default that was never written is the fake success the spec forbids.
namespace {

std::string defaults_path() {
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x != nullptr && *x != '\0')
        return std::string(x) + "/gma2-port/sheet-defaults.txt";
    if (const char* h = std::getenv("HOME"); h != nullptr && *h != '\0')
        return std::string(h) + "/.config/gma2-port/sheet-defaults.txt";
    return {}; // no home: persistence is unavailable, and the caller is told
}

// Names can originate in native show data, so encode their bytes instead of inserting a raw
// string into the line-based config. A label with a newline must not inject a second config row.
std::string hex_name(const std::string& name) {
    constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(name.size() * 2);
    for (const unsigned char c : name) {
        out.push_back(digits[c >> 4]);
        out.push_back(digits[c & 15]);
    }
    return out;
}

bool unhex_name(const std::string& hex, std::string& out) {
    if (hex.size() % 2 != 0)
        return false;
    const auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::string value;
    value.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        const int hi = nibble(hex[i]), lo = nibble(hex[i + 1]);
        if (hi < 0 || lo < 0)
            return false;
        value.push_back(static_cast<char>((hi << 4) | lo));
    }
    out = std::move(value);
    return true;
}

// One line per kind: "kind tab_count v0 v1 ...". Write an exclusive sibling and close it
// successfully before the atomic rename so failure preserves any previously saved defaults.
bool write_defaults() {
    const auto path = defaults_path();
    if (path.empty())
        return false;
    const auto slash = path.find_last_of('/');
    if (slash != std::string::npos) {
        std::error_code ec;
        std::filesystem::create_directories(path.substr(0, slash), ec);
        if (ec)
            return false;
    }
    std::string error;
    const auto temporary = create_exclusive_temp_near(path, error);
    if (temporary.empty())
        return false;
    const auto remove_temp = [&temporary] {
        std::error_code ec;
        std::filesystem::remove(temporary, ec);
    };
    std::ofstream f(temporary, std::ios::trunc);
    if (!f) {
        remove_temp();
        return false;
    }
    for (std::size_t k = 0; k < 4; ++k) {
        const SavedDefault& d = saved(static_cast<SheetKind>(k));
        if (!d.present)
            continue;
        f << k << ' ' << d.tab_count;
        for (std::size_t t = 0; t < d.tab_count; ++t)
            for (std::size_t c = 0; c < SheetOptionsState::kMaxControls; ++c)
                f << ' ' << d.values[t][c];
        f << '\n';
        // Readers still recognize legacy mask/lmask lines; new saves are unambiguous.
        if (!d.mask_filter_name.empty())
            f << "maskhex " << k << ' ' << hex_name(d.mask_filter_name) << '\n';
        if (!d.local_mask_filter_name.empty())
            f << "lmaskhex " << k << ' ' << hex_name(d.local_mask_filter_name) << '\n';
    }
    f.close();
    if (!f) {
        remove_temp();
        return false;
    }
    std::error_code replace_error;
    std::filesystem::rename(temporary, path, replace_error);
    if (replace_error) {
        remove_temp();
        return false;
    }
    return true;
}

// Reads whatever is on disk into the cache once per process, so a fresh run behaves as if the save
// had just happened.
void read_defaults_once() {
    static bool done = false;
    if (done)
        return;
    done = true;
    const auto path = defaults_path();
    if (path.empty())
        return;
    std::ifstream f(path);
    if (!f)
        return;
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("mask ", 0) == 0 || line.rfind("lmask ", 0) == 0 ||
            line.rfind("maskhex ", 0) == 0 || line.rfind("lmaskhex ", 0) == 0) {
            std::istringstream ms(line);
            std::string tag;
            std::size_t mk = 0;
            if ((ms >> tag >> mk) && mk < 4) {
                std::string rest;
                std::getline(ms, rest);
                if (!rest.empty() && rest.front() == ' ')
                    rest.erase(0, 1);
                const bool local = tag == "lmask" || tag == "lmaskhex";
                const bool hex = tag == "maskhex" || tag == "lmaskhex";
                std::string name = rest;
                if (hex && !unhex_name(rest, name))
                    continue;
                SavedDefault& md = saved(static_cast<SheetKind>(mk));
                if (md.present) {
                    if (local)
                        md.local_mask_filter_name = name;
                    else
                        md.mask_filter_name = name;
                }
            }
            continue;
        }
        std::istringstream is(line);
        std::size_t k = 0;
        std::size_t tabs = 0;
        if (!(is >> k >> tabs) || k >= 4 || tabs > SheetOptionsState::kMaxTabs)
            continue; // malformed line: ignore it rather than trust a partial default
        SavedDefault d;
        d.present = true;
        d.tab_count = tabs;
        bool ok = true;
        for (std::size_t t = 0; t < tabs && ok; ++t)
            for (std::size_t c = 0; c < SheetOptionsState::kMaxControls; ++c)
                if (!(is >> d.values[t][c]))
                    ok = false;
        // A line that did not carry every value is not a default: drop it instead of keeping the part
        // it did provide.
        if (ok)
            saved(static_cast<SheetKind>(k)) = d;
    }
}

} // namespace

bool SheetOptionsState::save_to_default() {
    if (tab_count_ == 0)
        return false; // nothing to save; a caller must not report success
    // #60: read the file BEFORE writing. write_defaults() writes every kind that is `present`, so
    // saving Fixture defaults before any Load/read truncated the defaults other kinds had saved in
    // an earlier run (and in this process, the in-memory cache of other kinds stayed empty too).
    read_defaults_once();
    // Write FIRST, commit the RAM cache only when the file on disk actually changed (audit R3 §4.3):
    // the old order updated the cache before write_defaults() failed, so a later Load reported success
    // from a default that was never saved and would not survive the next process.
    const SavedDefault previous = saved(kind_);
    SavedDefault& d = saved(kind_);
    d.present = true;
    d.tab_count = tab_count_;
    d.values = values_;
    d.mask_filter_name = mask_filter_name;
    d.local_mask_filter_name = local_mask_filter_name;
    if (!write_defaults()) {
      saved(kind_) = previous;
      return false;
    }
    return true;
}

bool SheetOptionsState::load_from_default() {
    // Load AFTER reading the file, so a default saved in an earlier run is available here.
    read_defaults_once();
    const SavedDefault& d = saved(kind_);
    if (!d.present)
        return false; // no default was ever saved: "loaded" would be a lie
    values_ = d.values;
    mask_filter_name = d.mask_filter_name;
    local_mask_filter_name = d.local_mask_filter_name;
    return true;
}

bool SheetOptionsState::has_default(SheetKind kind) {
    read_defaults_once();
    return saved(kind).present;
}

// ---------------------------------------------------------------------------------------------
// geometry
// ---------------------------------------------------------------------------------------------

SheetOptionsLayout sheet_options_layout(int wx, int wy, int ww, int wh) {
    SheetOptionsLayout l;
    // Two thirds of the window it belongs to, clamped so it stays readable on a small window and
    // does not swallow a large one.
    // Fit inside the window it belongs to. The earlier `max(320, min(ww-16, 720))` let the minimum
    // WIN: on a 238px-wide window body the dialog became 320 wide and its x went negative, so it
    // was drawn mostly off-screen (a live click on its buttons landed outside the window). The
    // window-derived size must win, with the floor applied only as a lower bound that cannot exceed
    // what the window offers.
    const int avail_w = std::max(120, ww - 16);
    const int avail_h = std::max(100, wh - 16);
    l.w = std::min(720, avail_w);
    l.h = std::min(520, avail_h);
    l.x = wx + (ww - l.w) / 2;
    l.y = wy + (wh - l.h) / 2;
    // Never leave the window, even if the window is tiny.
    l.x = std::max(wx, l.x);
    l.y = std::max(wy, l.y);

    // Header: four buttons across the top, then a tab strip.
    const int pad = 8;
    const int btn_h = 22;
    const int btn_w = (l.w - pad * 5) / 4;
    for (std::size_t i = 0; i < 4; ++i) {
        l.header_x[i] = l.x + pad + static_cast<int>(i) * (btn_w + pad);
        l.header_y[i] = l.y + pad;
        l.header_w[i] = btn_w;
        l.header_h[i] = btn_h;
    }
    l.tab_x = l.x + pad;
    l.tab_y = l.y + pad + btn_h + pad;
    l.tab_w = l.w - pad * 2;
    l.tab_h = 24;

    l.row_x = l.x + pad;
    l.row_y = l.tab_y + l.tab_h + pad;
    l.row_w = l.w - pad * 2;
    l.row_h = 22;
    return l;
}

int sheet_action_at(const SheetOptionsLayout& l, int px, int py) {
    for (std::size_t i = 0; i < 4; ++i) {
        if (px >= l.header_x[i] && px < l.header_x[i] + l.header_w[i] && py >= l.header_y[i] &&
            py < l.header_y[i] + l.header_h[i])
            return static_cast<int>(i);
    }
    return -1;
}

int sheet_tab_at(const SheetOptionsLayout& l, SheetKind kind, int px, int py) {
    if (py < l.tab_y || py >= l.tab_y + l.tab_h)
        return -1;
    std::size_t n = 0;
    const SheetTab* tabs = sheet_tabs(kind, n);
    if (tabs == nullptr || n == 0)
        return -1;
    const int tab_w = l.tab_w / static_cast<int>(n);
    if (px < l.tab_x || px >= l.tab_x + tab_w * static_cast<int>(n))
        return -1;
    const int idx = (px - l.tab_x) / tab_w;
    if (idx < 0 || static_cast<std::size_t>(idx) >= n)
        return -1;
    return idx;
}

int sheet_row_at(const SheetOptionsLayout& l, SheetKind kind, std::size_t tab, int px, int py,
                 int scroll) {
    if (px < l.row_x || px >= l.row_x + l.row_w)
        return -1;
    const int rel = py - l.row_y;
    if (rel < 0)
        return -1;
    const int idx = rel / l.row_h + (scroll > 0 ? scroll : 0);
    std::size_t n = 0;
    const SheetTab* tabs = sheet_tabs(kind, n);
    if (tabs == nullptr || tab >= n)
        return -1;
    if (static_cast<std::size_t>(idx) >= tabs[tab].control_count)
        return -1;
    return idx;
}

int sheet_visible_rows(const SheetOptionsLayout& l, int host_h) {
    // How many rows FIT. The dialog is capped by the window it belongs to, so a tab with more controls
    // than this had its tail drawn nowhere and still painted by the renderer -- fourteen Display rows
    // in eight slots meant Hide Empty Cells and RDM Info could never be clicked.
    const int bottom = l.y + std::min(l.h, std::max(0, host_h));
    const int avail = bottom - l.row_y;
    if (avail <= 0)
        return 0;
    return avail / l.row_h;
}

int sheet_clamp_scroll(std::size_t control_count, std::size_t row_scroll, int visible_rows) {
    // First control row actually shown. The list never scrolls past its last full page: the renderer
    // clamps to this same value, so the painted top row and the clicked row cannot disagree.
    if (control_count == 0)
        return 0;
    if (visible_rows <= 0)
        return 0;
    const std::size_t visible = static_cast<std::size_t>(visible_rows);
    if (control_count <= visible)
        return 0;
    const std::size_t last = control_count - visible;
    return static_cast<int>(row_scroll > last ? last : row_scroll);
}

} // namespace gma2port
