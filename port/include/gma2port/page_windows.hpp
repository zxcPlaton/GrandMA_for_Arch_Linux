#pragma once
#include "gma2port/executor.hpp"
#include "gma2port/pool.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace gma2port {

// PAGE and PAGC are separate native pools. In particular a Channel page
// is not made by a fixture's Channel ID or an executor Button page.
enum class PageWindowKind { Exec, Channel };
enum class PageCardState {
    NativeStored, LocalPage, PartialPage, Absent, Unknown
};
enum class PagePhysicalDomain : std::size_t { Fader=0, Button=1, XKey=2 };
struct PageDomainFacts {
    std::size_t available=0,assigned=0,unresolved_occupied=0,explicit_unassigned=0;
};
struct PageWindowContext {
    const ExecutorBank* bank=nullptr;
    std::size_t fader_page=0,button_page=0;
};
struct PageWindowState {int first_slot=1;};
struct PageCard {
    int number=0;
    PageCardState state=PageCardState::Unknown;
    // Empty native names have the observed display caption "Page N".
    // NativeStorage is not inferred from that caption or a local allocation.
    std::string label;
    bool fader_selected=false,button_selected=false;
    bool complete_physical_namespace=false;
    std::array<PageDomainFacts,3> domains{};
    [[nodiscard]] bool selectable()const{
        return state==PageCardState::NativeStored||state==PageCardState::LocalPage||
               state==PageCardState::PartialPage;
    }
};
inline constexpr int kPagePoolMax=999;
[[nodiscard]] PageCard page_window_card(PageWindowKind,int one_based,const PageWindowContext&);
[[nodiscard]] int page_window_slot_at(Rect body,PoolGridShape,const PageWindowState&,int x,int y);
void render_page_window(Surface&,const Theme&,Rect body,PageWindowKind,
                        const PageWindowState&,const PageWindowContext&,PoolGridShape={});

struct PageWindowAction {
    bool consumed=false,ok=true;
    std::optional<std::size_t> page; // zero-based physical page; caller uses set_desk_page
    std::string message;
};
// Wheel scroll is view-local; selects are actual desk page changes via caller.
// No store/delete/label operations on unknown native page data, no synthetic
// allocation or play activation simply because a tile was clicked.
[[nodiscard]] PageWindowAction page_window_click(Rect body,PoolGridShape,PageWindowKind,
                    PageWindowState&,const PageWindowContext&,int x,int y,int button,PendingVerb);
} // namespace gma2port

