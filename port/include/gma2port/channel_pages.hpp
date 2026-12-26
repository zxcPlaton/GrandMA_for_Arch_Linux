#pragma once
#include "gma2/container.hpp"
#include "gma2port/patch.hpp"
#include "gma2port/pool.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <array>
#include <cstdint>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>

namespace gma2port {
inline constexpr unsigned kChannelPageMax=999, kChannelFaderCount=30;
// Native references are never logical channel IDs or wire addresses. Only a
// proven source record + canonical patch identity can bind a native ref.
enum class ChannelFaderKind { Empty, NativeUnresolved, NativeResolved, Local };
struct ChannelFaderBinding {
    ChannelFaderKind kind=ChannelFaderKind::Empty;
    std::uint32_t native_ref=0xffffffffu;
    int fixture=0; // canonical internal key, never raw native id
    unsigned channel_id=0; // independent logical ID, not DMX address
    bool operator==(const ChannelFaderBinding&)const=default;
};
struct ChannelPage {
    unsigned number=0;
    std::string name;
    bool native=false,bindings_known=true;
    std::array<ChannelFaderBinding,kChannelFaderCount> faders{};
    bool operator==(const ChannelPage&)const=default;
};
struct NativeChannelPages {
    enum class State { Missing,Unsupported,Corrupt,Ok } state=State::Missing;
    bool pool_complete=false;
    std::map<unsigned,ChannelPage> pages;
    std::size_t declared_pages=0,assigned=0,resolved=0,unresolved=0,unavailable_pages=0;
    std::string diagnostic;
};
// Direct root103 (NOT root101 child103 executor collection), class104 each
// exact 30 inline references. Native assignment identity is decoded only
// after independently validating raw class47 ownership and canonical patch.
[[nodiscard]] NativeChannelPages decode_native_channel_pages(const gma2::Container&,const PatchTable& freshly_loaded_patch);
struct ChannelPageResult {bool ok=false;std::string message;};
class ChannelPageStore {
public:
    [[nodiscard]] const std::map<unsigned,ChannelPage>& pages()const{return pages_;}
    [[nodiscard]] bool pool_complete()const{return complete_;}
    [[nodiscard]] unsigned selected()const{return selected_;} // 0 = no proven active page
    [[nodiscard]] const ChannelPage* find(unsigned page)const;
    void new_show();
    [[nodiscard]] ChannelPageResult restore(std::map<unsigned,ChannelPage>,bool complete,unsigned selected=0);
    [[nodiscard]] ChannelPageResult select(unsigned page);
    // Measured Store ChannelPage 2 fails before Store ChannelPage 1. Do not
    // synthesize missing lower pages when the operator stores a higher page.
    [[nodiscard]] ChannelPageResult store(unsigned page);
    [[nodiscard]] ChannelPageResult label(unsigned page,std::string name);
    // Explicit local assignment, validate unique logical Channel ID and an
    // actual mapped dimmer. Refuse unavailable/native unknown source pages.
    [[nodiscard]] ChannelPageResult assign(unsigned page,unsigned fader,unsigned channel_id,const PatchTable&);
    [[nodiscard]] ChannelPageResult unassign(unsigned page,unsigned fader);
    // Revalidate against CURRENT patch on every use. Stale/unpatched or
    // ambiguous logical IDs must not fall through to raw DMX. No output here.
    [[nodiscard]] std::optional<int> fixture_at(unsigned page,unsigned fader,const PatchTable&)const;
private:
    std::map<unsigned,ChannelPage> pages_;
    bool complete_=true;
    unsigned selected_=0;
};
struct ChannelPageWindowState {int first_slot=1;};
struct ChannelPageWindowAction {bool consumed=false,ok=true;std::string message;};
void render_channel_pages(Surface&,const Theme&,Rect,const ChannelPageStore&,const ChannelPageWindowState&,PoolGridShape={});
[[nodiscard]] ChannelPageWindowAction channel_page_click(ChannelPageStore&,ChannelPageWindowState&,Rect,PoolGridShape,int x,int y,int button,PendingVerb);
// Own show section, definitions and selected page only. No raw vendor blob or
// control/output state. Parse into a candidate and commit only if fully valid.
[[nodiscard]] bool write_channel_pages(std::ostream&,const ChannelPageStore&,std::string& error);
[[nodiscard]] bool read_channel_pages(std::istream&,ChannelPageStore&,std::string& error);
[[nodiscard]] bool read_channel_pages_after_header(std::istream&,const std::string& header,ChannelPageStore&,std::string& error);
} // namespace gma2port
