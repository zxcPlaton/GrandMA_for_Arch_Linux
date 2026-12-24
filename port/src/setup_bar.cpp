#include "gma2port/setup_bar.hpp"

#include <algorithm>

namespace gma2port {

namespace {
// The bar's own items, in the order §A7 lists them. The yellow X is last and is pushed right.
struct Def {
    const char* label;
    int width;
    bool right_aligned;
};

const Def kDefs[kSetupBarCount] = {
    {"Setup", 60, false},
    {"Tools", 60, false},
    {"Setup Home", 92, false},
    {"Backup", 66, false},
    {"Change Screen", 110, false},
    {"X", 26, true},
};
} // namespace

const char* setup_bar_label(SetupBarItem item) {
    switch (item) {
    case SetupBarItem::Setup:
        return kDefs[0].label;
    case SetupBarItem::Tools:
        return kDefs[1].label;
    case SetupBarItem::SetupHome:
        return kDefs[2].label;
    case SetupBarItem::Backup:
        return kDefs[3].label;
    case SetupBarItem::ChangeScreen:
        return kDefs[4].label;
    case SetupBarItem::Close:
        return kDefs[5].label;
    }
    return "";
}

SetupBarItem setup_bar_item(std::size_t index) {
    switch (index) {
    case 0:
        return SetupBarItem::Setup;
    case 1:
        return SetupBarItem::Tools;
    case 2:
        return SetupBarItem::SetupHome;
    case 3:
        return SetupBarItem::Backup;
    case 4:
        return SetupBarItem::ChangeScreen;
    default:
        return SetupBarItem::Close;
    }
}

SetupBarRect setup_bar_rect(int bar_x, int bar_y, int bar_w, std::size_t index) {
    SetupBarRect out;
    out.y = bar_y;
    out.h = kSetupBarHeight;
    if (index >= kSetupBarCount) {
        out.x = -1;
        out.y = -1;
        out.w = 0;
        out.h = 0;
        return out;
    }
    const auto& def = kDefs[index];
    if (def.right_aligned) {
        // The X sits at the RIGHT edge; a narrow window must not push it off-screen, so clamp the
        // width to what is available rather than letting it start before the left edge.
        const int w = std::min(def.width, std::max(0, bar_w));
        out.w = w;
        out.x = bar_x + std::max(0, bar_w - w);
        return out;
    }
    int x = bar_x;
    for (std::size_t i = 0; i < index; ++i)
        x += kDefs[i].right_aligned ? 0 : kDefs[i].width;
    // A window narrower than the sum of the labels would put this rect past the bar. Returning an
    // EMPTY rect (x = -1) is what makes it unreachable by both the renderer and the hit test; clamping
    // only the WIDTH left x beyond the right edge, which the geometry test caught.
    const int avail = bar_x + bar_w - x;
    if (avail <= 0) {
        out.x = -1;
        out.y = -1;
        out.w = 0;
        out.h = 0;
        return out;
    }
    out.x = x;
    out.w = std::min(def.width, avail);
    return out;
}

int setup_bar_at(int bar_x, int bar_y, int bar_w, int px, int py) {
    if (py < bar_y || py >= bar_y + kSetupBarHeight)
        return -1;
    // Right-aligned items are checked first: when the window is narrow, the X overlaps the last
    // left-aligned label, and the X must win because it is drawn on top.
    for (std::size_t i = kSetupBarCount; i-- > 0;) {
        const auto r = setup_bar_rect(bar_x, bar_y, bar_w, i);
        if (r.w <= 0)
            continue;
        if (px >= r.x && px < r.x + r.w)
            return static_cast<int>(i);
    }
    return -1;
}

SetupBarRect setup_content_rect(int x, int y, int w, int h) {
    const int top = kSetupBarHeight + 3;
    return {x + 1, y + top, std::max(0, w - 2), std::max(0, h - top - 1)};
}

SetupBarRect setup_schedule_button_rect(SetupBarRect content, std::size_t index) {
    if (index >= 2)
        return {};
    const int x = content.x + 4 + static_cast<int>(index) * 146;
    return {x, content.y + 3, std::max(0, std::min(142, content.x + content.w - x - 4)),
            std::max(0, std::min(18, content.h - 3))};
}

SetupBarRect setup_schedule_table_rect(SetupBarRect content) {
    return {content.x, content.y + kSetupScheduleToolbarHeight, content.w,
            std::max(0, content.h - kSetupScheduleToolbarHeight)};
}

} // namespace gma2port
