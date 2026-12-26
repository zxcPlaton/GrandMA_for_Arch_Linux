#pragma once
#include "gma2port/info_window.hpp"
#include "gma2port/surface.hpp"
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace gma2port {
// Independent project reference. No bundled vendor manual text, screenshots,
// web engine, network use or execution of a displayed command.
struct HelpTopic {
    std::string_view id,section,title,keywords,body;
};
[[nodiscard]] const std::vector<HelpTopic>& local_help_topics();
[[nodiscard]] std::vector<std::size_t> local_help_search(std::string_view query);
struct HelpWindowSettings {
    std::string topic="start";
    bool operator==(const HelpWindowSettings&)const=default;
    [[nodiscard]] bool valid()const;
};
struct HelpWindowState {
    HelpWindowSettings settings;
    std::string query,notice;
    std::size_t caret=0,tree_scroll=0,body_scroll=0,history_position=0;
    bool search_open=false,search_focus=false,select_all=false;
    std::vector<std::size_t> history;
};
[[nodiscard]] std::size_t help_window_current_topic(const HelpWindowState&);
// Opens exact local topic or search results from Help, Help Fixture,
// Help "search words", or "Store /?". No command is executed.
void help_window_open_query(HelpWindowState&,std::string_view raw);
struct HelpWindowLayout {
    Rect frame,title,options,tree,article,search,search_close,tree_up,tree_down,article_up,article_down;
    std::array<Rect,6> toolbar{}; // search, English, previous/next topic, history back/forward
    int font=12,row_height=20;
    [[nodiscard]] std::size_t tree_rows()const;
    [[nodiscard]] std::size_t article_rows()const;
    [[nodiscard]] Rect tree_row(std::size_t i)const;
    [[nodiscard]] Rect article_row(std::size_t i)const;
};
[[nodiscard]] HelpWindowLayout help_window_layout(Rect frame,const HelpWindowState&);
void render_help_window(Surface&,const Theme&,Rect frame,const HelpWindowState&);
struct HelpWindowAction {bool consumed=false,ok=true;std::string message;};
HelpWindowAction help_window_click(HelpWindowState&,Rect frame,int x,int y,int button);
HelpWindowAction help_window_edit_key(HelpWindowState&,InfoEditKey,std::string_view text={});
void help_window_cancel_transient(HelpWindowState&);
} // namespace gma2port
