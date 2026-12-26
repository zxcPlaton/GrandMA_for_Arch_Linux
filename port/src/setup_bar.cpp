#include "gma2port/setup_bar.hpp"

#include <algorithm>

namespace gma2port {

namespace {
// The bar's own items, in the order §A7 lists them. The yellow X is last and is pushed right.
const char* const kLabels[kSetupBarCount] = {
    "Setup", "Tools", "Setup Home", "Backup", "Change Screen", "X"
};
// Measured header: title fills left half; actual controls clustered on
// the right. All six boundaries scale together and never overlap.
constexpr int kBoundaries[kSetupBarCount+1] = {0,565,677,797,911,1012,1114};
} // namespace

const char* setup_bar_label(SetupBarItem item) {
    switch (item) {
    case SetupBarItem::Setup:
        return kLabels[0];
    case SetupBarItem::Tools:
        return kLabels[1];
    case SetupBarItem::SetupHome:
        return kLabels[2];
    case SetupBarItem::Backup:
        return kLabels[3];
    case SetupBarItem::ChangeScreen:
        return kLabels[4];
    case SetupBarItem::Close:
        return kLabels[5];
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

int setup_bar_height(int bar_w) {
    return std::max(kSetupBarHeight,static_cast<int>(static_cast<long long>(std::max(0,bar_w))*51/1114));
}

SetupBarRect setup_bar_rect(int bar_x, int bar_y, int bar_w, std::size_t index) {
    if(index>=kSetupBarCount || bar_w<=0) return {};
    auto at=[&](int n){return static_cast<int>((static_cast<long long>(n)*bar_w+557)/1114);};
    const int left=at(kBoundaries[index]),right=at(kBoundaries[index+1]);
    // Keep an actual gap at ordinary widths, without making tiny windows
    // lose their close control.
    const int gap=(index+1<kSetupBarCount && bar_w>=200 && right-left>2)?2:0;
    return {bar_x+left,bar_y,std::max(0,right-left-gap),setup_bar_height(bar_w)};
}

int setup_bar_at(int bar_x, int bar_y, int bar_w, int px, int py) {
    if(py<bar_y || py>=bar_y+setup_bar_height(bar_w)) return -1;
    for(std::size_t i=kSetupBarCount;i-- > 0;) {
        const auto r=setup_bar_rect(bar_x,bar_y,bar_w,i);
        if(r.w>0 && px>=r.x && px<r.x+r.w) return static_cast<int>(i);
    }
    return -1;
}

SetupBarRect setup_content_rect(int x,int y,int w,int h) {
    const int top=setup_bar_height(w-2)+3;
    return {x+1,y+top,std::max(0,w-2),std::max(0,h-top-1)};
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
