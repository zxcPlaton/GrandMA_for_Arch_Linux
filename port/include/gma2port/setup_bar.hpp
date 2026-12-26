#pragma once
// §A7: the Setup header bar.
//
// Setup is a special console dialog, not an ordinary sheet, and its top bar carries six fixed
// elements (Setup, Tools, Setup Home, Backup, Change Screen, the yellow X). The bar is modelled here
// rather than drawn inline for the reason this project keeps rediscovering: a control that is painted
// by one expression and hit-tested by another drifts, and then a press lands on a box nobody drew.
//
// Only the parts with a real backend do anything. The rest REFUSE BY NAME, because a button that
// silently ignores a press is the decorative control the spec rejects.
#include <cstddef>
#include <string>

namespace gma2port {

enum class SetupBarItem {
    Setup,
    Tools,
    SetupHome,
    Backup,
    ChangeScreen,
    Close,
};

constexpr std::size_t kSetupBarCount = 6;

// The label drawn on the item, always in full.
const char* setup_bar_label(SetupBarItem item);
SetupBarItem setup_bar_item(std::size_t index);

// One element's rectangle, in window-local coordinates. The bar is a single horizontal strip at the
// top of the Setup window; the last item is pushed to the RIGHT edge because the yellow X sits there
// on the desk and a header whose X wanders with the label widths is a header operators misclick.
struct SetupBarRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

constexpr int kSetupBarHeight = 20; // minimum for narrow diagnostic windows
int setup_bar_height(int bar_w);

SetupBarRect setup_bar_rect(int bar_x, int bar_y, int bar_w, std::size_t index);

// Which item is under (px, py), or -1. Uses the same geometry the renderer draws with.
int setup_bar_at(int bar_x, int bar_y, int bar_w, int px, int py);

// The Setup page below the common top bar. The Schedule toolbar and patch
// table share these exact rectangles in rendering and hit-testing.
inline constexpr int kSetupScheduleToolbarHeight = 24;
SetupBarRect setup_content_rect(int x, int y, int w, int h);
SetupBarRect setup_schedule_button_rect(SetupBarRect content, std::size_t index);
SetupBarRect setup_schedule_table_rect(SetupBarRect content);

} // namespace gma2port
