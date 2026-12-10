#include "gma2port/setup_tree.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace gma2port {
namespace {

// ---- Column 1: Show ----------------------------------------------------------------------------
// Sub-lists are the confirmed children the spec lists for each entry.
const char* const kPatchFixtureSchedule[] = {"Layers",           "Fixtures",
                                             "Fixture Types",    "Fixture Positions",
                                             "DMX Profiles",     "RDM Devices",
                                             "Create Multi Patch", "Diagnostic"};
const char* const kPatchLive[] = {"Layers", "Fixtures", "DMX List", "Parameter List"};
const char* const kRemoteInputs[] = {"Analog Remotes", "MIDI Remotes", "DMX Remotes"};

const SetupEntry kShowEntries[] = {
    // Patch & Fixture Schedule is the EditSetup interface. This port HAS a patch table and a
    // fixture schedule, so it is implemented.
    {"Patch & Fixture Schedule", true, kPatchFixtureSchedule,
     std::size(kPatchFixtureSchedule)},
    // Live patch exists as a separate documented mode; the port's patch table is edited directly,
    // so advertised but not a separate mode yet.
    {"Patch only (Live)", false, kPatchLive, std::size(kPatchLive)},
    {"Playback & MIB Timing", false, nullptr, 0},
    {"Remote Inputs Setup", false, kRemoteInputs, std::size(kRemoteInputs)},
    // Auto Create builds groups/presets from existing show data. Not implemented.
    {"Auto Create", false, nullptr, 0},
    // Import Export: the port can Save and Load a show, so this is honest as implemented.
    {"Import Export", true, nullptr, 0},
    {"Cloning", false, nullptr, 0},
};

// ---- Column 2: Console -------------------------------------------------------------------------
const char* const kUserProfiles[] = {"Users", "User Profiles", "Login", "Import", "Export"};
const char* const kWingMonitor[] = {"External Screens", "Command Wing", "Fader Wings",
                                    "Executor Blocks"};

const SetupEntry kConsoleEntries[] = {
    {"Desk Lights", false, nullptr, 0},
    {"Screen Options", false, nullptr, 0},
    {"Local Settings", false, nullptr, 0},
    {"Global Settings", false, nullptr, 0},
    {"MIDI Show Control", false, nullptr, 0},
    {"Timecode", false, nullptr, 0},
    {"Date & Time", false, nullptr, 0},
    {"Software Update", false, nullptr, 0},
    {"User & Profiles Setup", false, kUserProfiles, std::size(kUserProfiles)},
    {"Edit Keyboard Shortcuts", false, nullptr, 0},
    {"Wing & Monitor Setup", false, kWingMonitor, std::size(kWingMonitor)},
};

// ---- Column 3: User ----------------------------------------------------------------------------
const char* const kWindowSettings[] = {"Fixture Sheet",
                                       "Channel Sheet",
                                       "Sequence Executor Sheet",
                                       "Sequence Content Sheet",
                                       "Sequence Tracking Sheet",
                                       "DMX Sheet"};
const char* const kGrandMasterMisc[] = {"Grand Master", "B.O.", "Link Fader & Button Page"};

const SetupEntry kUserEntries[] = {
    {"Defaults", false, nullptr, 0},
    // Window Settings is where per-type window defaults live. Save-to-Default now WRITES to
    // <XDG_CONFIG_HOME|~/.config>/gma2-port/sheet-defaults.txt and reads it back on the next run
    // (§A1), so the mechanism this entry stands for exists and the entry is no longer dimmed on
    // purpose. What is still missing is a dedicated editor here: the values are set from each
    // window's Sheet Options, not from this row.
    {"Window Settings", true, kWindowSettings, std::size(kWindowSettings)},
    // Link Fader & Button Page is real state in this port (session.link_fader_button_page), so this
    // entry is genuinely implemented.
    {"Grand Master & Misc Keys", true, kGrandMasterMisc, std::size(kGrandMasterMisc)},
    {"Oops Settings", false, nullptr, 0},
    // Store Options: the store METHODS are implemented (Overwrite/Merge/Remove/Release). The full
    // options dialog (Data Source, Use Selection) is not, so the entry is partly there. Marked
    // implemented because the documented methods work; the dialog is a separate remaining item.
    {"Store Options", true, nullptr, 0},
    {"Settings", false, nullptr, 0},
};

// ---- Column 4: Network -------------------------------------------------------------------------
const char* const kNetworkProtocols[] = {"Art-Net", "sACN",          "ETC-Net2",
                                         "KiNet1",  "Pathport",      "Shownet"};
const char* const kNetworkControl[] = {"Session", "Stations", "Create Session", "Connect",
                                       "Disconnect", "End Session"};
const char* const kNetworkConfig[] = {"Stations", "MA Devices"};

const SetupEntry kNetworkEntries[] = {
    {"MA Network Control", false, kNetworkControl, std::size(kNetworkControl)},
    {"MA Network Configuration", false, kNetworkConfig, std::size(kNetworkConfig)},
    // Network Protocols: Art-Net and sACN are genuinely implemented and verified on real UDP, so
    // this entry is implemented. The other four protocols are listed but not supported.
    {"Network Protocols", true, kNetworkProtocols, std::size(kNetworkProtocols)},
    {"CITP Network Configuration", false, nullptr, 0},
    {"PSN Network Configuration", false, nullptr, 0},
};

const SetupColumnData kColumns[kSetupColumnCount] = {
    {"Show", kShowEntries, std::size(kShowEntries)},
    {"Console", kConsoleEntries, std::size(kConsoleEntries)},
    {"User", kUserEntries, std::size(kUserEntries)},
    {"Network", kNetworkEntries, std::size(kNetworkEntries)},
};

} // namespace

const SetupColumnData* setup_columns(std::size_t& count) {
    count = kSetupColumnCount;
    return kColumns;
}

const char* setup_column_title(std::size_t column) {
    if (column >= kSetupColumnCount)
        return "";
    return kColumns[column].title;
}

const SetupEntry* setup_entry(const char* label) {
    if (label == nullptr)
        return nullptr;
    for (std::size_t c = 0; c < kSetupColumnCount; ++c) {
        for (std::size_t i = 0; i < kColumns[c].entry_count; ++i) {
            if (std::strcmp(kColumns[c].entries[i].label, label) == 0)
                return &kColumns[c].entries[i];
        }
    }
    return nullptr;
}

SetupLayout setup_layout(int x, int y, int w, int h) {
    SetupLayout l;
    l.x = x;
    l.y = y;
    l.w = w;
    l.h = h;
    const int pad = 6;
    l.title_h = 20;
    l.row_h = 18;

    // Four columns in a row only when the width can actually hold them. Each needs about
    // kSetupMinColumnWidth for its labels; otherwise the grid folds to 2x2 so every label stays
    // inside its own column instead of running across its neighbours.
    const int four_w = (w - pad * 5) / static_cast<int>(kSetupColumnCount);
    if (four_w >= kSetupMinColumnWidth) {
        l.grid_cols = 4;
        l.grid_rows = 1;
    } else {
        l.grid_cols = 2;
        l.grid_rows = 2;
    }
    l.col_w = (w - pad * (l.grid_cols + 1)) / l.grid_cols;
    // Each grid ROW of columns gets its own vertical band, so a folded column has room for its
    // entries rather than sharing one short strip with three others.
    const int band_top = y + 4;
    const int band_h = (h - 8 - pad * (l.grid_rows - 1)) / l.grid_rows;
    l.col_h = band_h - l.title_h - 2;
    l.col_y = band_top + l.title_h + 2;
    for (int i = 0; i < static_cast<int>(kSetupColumnCount); ++i) {
        const int gc = i % l.grid_cols;
        const int gr = i / l.grid_cols;
        l.col_x[i] = x + pad + gc * (l.col_w + pad);
        l.col_y_of[i] = band_top + gr * (band_h + pad) + l.title_h + 2;
    }
    return l;
}

int setup_column_at(const SetupLayout& l, int px, int py) {
    for (std::size_t i = 0; i < kSetupColumnCount; ++i) {
        // The column's own vertical extent, which in a folded grid is its band's list area.
        const int top = l.col_y_of[i] - l.title_h - 2;
        const int bottom = l.col_y_of[i] + l.col_h;
        if (py < top || py >= bottom)
            continue;
        if (px >= l.col_x[i] && px < l.col_x[i] + l.col_w)
            return static_cast<int>(i);
    }
    return -1;
}

int setup_entry_at(const SetupLayout& l, std::size_t column, int px, int py) {
    if (column >= kSetupColumnCount)
        return -1;
    if (px < l.col_x[column] || px >= l.col_x[column] + l.col_w)
        return -1;
    // A click on the column's TITLE is not an entry.
    const int rel = py - l.col_y_of[column];
    if (rel < 0 || py >= l.col_y_of[column] + l.col_h)
        return -1;
    const int idx = rel / l.row_h;
    if (idx < 0 || static_cast<std::size_t>(idx) >= kColumns[column].entry_count)
        return -1;
    return idx;
}

} // namespace gma2port
