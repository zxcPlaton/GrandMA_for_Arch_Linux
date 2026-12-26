#include "gma2port/setup_tree.hpp"
#include "gma2port/command_dialog.hpp"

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
    // The existing schedule route genuinely enforces Live mode restrictions.
    {"Patch only (Live)", true, kPatchLive, std::size(kPatchLive)},
    {"Playback & MIB Timing", false, nullptr, 0},
    {"Remote Inputs Setup", false, kRemoteInputs, std::size(kRemoteInputs)},
    // Auto Create builds groups/presets from existing show data. Not implemented.
    {"Auto Create", false, nullptr, 0},
    // Save and Load exist via Backup, not behind this dedicated menu tile.
    {"Import Export", false, nullptr, 0},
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
    // Per-sheet defaults, page linking and Store methods exist elsewhere;
    // these particular Setup subpanels are not yet implemented.
    {"Window Settings", false, kWindowSettings, std::size(kWindowSettings)},
    {"Grand Master & Misc Keys", false, kGrandMasterMisc, std::size(kGrandMasterMisc)},
    {"Oops Settings", false, nullptr, 0},
    {"Store Options", false, nullptr, 0},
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
    // Art-Net and sACN exist in the engine, but no dedicated Setup panel opens.
    {"Network Protocols", false, kNetworkProtocols, std::size(kNetworkProtocols)},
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
    if(w<=4 || h<=4) return l;
    const int pad=std::max(2,w*8/1114);
    l.grid_cols=(w-5*pad)/4>=kSetupMinColumnWidth?4:2;
    l.grid_rows=4/l.grid_cols;
    l.col_w=std::max(0,(w-pad*(l.grid_cols+1))/l.grid_cols);
    const int band_h=std::max(0,(h-pad*(l.grid_rows+1))/l.grid_rows);
    // Reference home has a 55px title and 11 rows on a 615px-tall body.
    // Share the height with all 11 entries at narrow dimensions, too.
    l.title_h=std::max(1,band_h*55/615);
    l.title_gap=std::max(1,band_h*9/615);
    l.col_h=std::max(0,band_h-l.title_h-l.title_gap);
    l.row_h=std::min(std::max(1,band_h*50/615),std::max(1,l.col_h/11));
    l.row_gap=std::max(1,l.row_h*7/50);
    l.col_y=y+pad+l.title_h+l.title_gap;
    for(int i=0;i<static_cast<int>(kSetupColumnCount);++i) {
        const int gc=i%l.grid_cols,gr=i/l.grid_cols;
        l.col_x[i]=x+pad+gc*(l.col_w+pad);
        l.col_y_of[i]=l.col_y+gr*(band_h+pad);
    }
    return l;
}

Rect setup_column_title_rect(const SetupLayout& l,std::size_t column) {
    if(column>=kSetupColumnCount||l.row_h<=0||l.col_w<=0)return {};
    return {l.col_x[column],l.col_y_of[column]-l.title_h-l.title_gap,l.col_w,l.title_h};
}

Rect setup_entry_rect(const SetupLayout& l,std::size_t column,std::size_t row) {
    if(column>=kSetupColumnCount||row>=kColumns[column].entry_count||l.row_h<=0)return {};
    const int offset=static_cast<int>(row)*l.row_h;
    if(offset+l.row_h>l.col_h)return {};
    return {l.col_x[column],l.col_y_of[column]+offset,l.col_w,std::max(1,l.row_h-l.row_gap)};
}

int setup_column_at(const SetupLayout& l,int px,int py) {
    if(l.row_h<=0||l.col_w<=0)return -1;
    for(std::size_t i=0;i<kSetupColumnCount;++i) {
        const auto title=setup_column_title_rect(l,i);
        if(px>=title.x && px<title.x+title.w && py>=title.y && py<l.col_y_of[i]+l.col_h)
            return static_cast<int>(i);
    }
    return -1;
}

int setup_entry_at(const SetupLayout& l,std::size_t column,int px,int py) {
    if(column>=kSetupColumnCount||l.row_h<=0) return -1;
    for(std::size_t i=0;i<kColumns[column].entry_count;++i)
        if(setup_entry_rect(l,column,i).contains(px,py))return static_cast<int>(i);
    return -1;
}

void draw_setup_tree(Surface& s,const Theme& t,const SetupLayout& l,
                     const std::array<std::string,kSetupColumnCount>& subtitles) {
    for(std::size_t c=0;c<kSetupColumnCount;++c) {
        const auto title=setup_column_title_rect(l,c);
        if(title.empty())continue;
        s.rounded_rect(title.x,title.y,title.w,title.h,std::max(1,title.h/10),t.background);
        s.rounded_frame(title.x,title.y,title.w,title.h,std::max(1,title.h/10),t.accent_dark);
        dialog_label(s,title,std::string(kColumns[c].title)+"\n"+subtitles[c],
                     c==0?t.accent:t.text_dim,std::clamp(title.h/3,7,24));
        for(std::size_t i=0;i<kColumns[c].entry_count;++i) {
            const auto r=setup_entry_rect(l,c,i);
            const auto& e=kColumns[c].entries[i];
            dialog_tile(s,r,e.label,t,e.implemented,false,false,true);
            if(!r.empty() && c==3 && i>=3) {
                // Both unavailable network configuration buttons have red rims
                // in the actual home screen without pretending to configure anything.
                s.rounded_frame(r.x,r.y,r.w,r.h,std::max(1,std::min(5,r.h/5)),0x801515);
            }
        }
    }
}

} // namespace gma2port
