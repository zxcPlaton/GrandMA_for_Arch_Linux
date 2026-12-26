#pragma once
#include "gma2port/attribute_calculator.hpp"
#include "gma2port/console.hpp"
#include "gma2port/surface.hpp"
#include <cstddef>
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {
// Exact declared attribute and feature context. A subattribute can own a
// separate set collection even when its function uses the same physical slot.
struct SmartAttributeKey {
    std::string feature,attribute,subattribute;
    auto operator<=>(const SmartAttributeKey&)const=default;
};
enum class SmartSymbols { None, Small, Big };
struct SmartWindowSettings {
    SmartAttributeKey preferred;
    SmartSymbols symbols=SmartSymbols::Small;
    bool operator==(const SmartWindowSettings&)const=default;
    [[nodiscard]] bool valid()const;
};
struct SmartTile {
    std::size_t calculator_row=0;
    std::string label,index_label,detail;
    bool applicable=false,staged=false;
};
struct SmartWindowModel {
    std::size_t preset_tab=0,selected_fixture_count=0;
    std::vector<std::string> features;
    std::vector<SmartAttributeKey> attributes;
    std::optional<SmartAttributeKey> chosen;
    NamedAttributeCalculator calculator;
    std::vector<SmartTile> tiles;
    std::string diagnostic;
};
[[nodiscard]] SmartWindowModel smart_window_model(const Console&,const Programmer&,
                                                  const SmartWindowSettings&,std::size_t preset_tab);
// Uses the exact shared named-set calculator transaction, including live
// selection/profile revalidation and the programmer's normal source tracking.
[[nodiscard]] Console::Result apply_smart_tile(Console&,Programmer&,const SmartWindowModel&,std::size_t tile);

enum class SmartMenu { Closed, Options, Symbols };
struct SmartWindowState {
    SmartWindowSettings settings;
    std::size_t tile_first=0,feature_first=0,attribute_first=0;
    SmartMenu menu=SmartMenu::Closed;
    std::string notice;
    bool notice_ok=true;
};
struct SmartWindowLayout {
    Rect frame,title,options,tile_area,feature_area,attribute_area,status;
    Rect tile_up,tile_down,feature_prev,feature_next,attribute_prev,attribute_next;
    Rect empty_tile,menu_delete,menu_close,menu_symbols;
    std::array<Rect,3> symbol_choices{};
    std::vector<Rect> tiles,features,attributes;
    std::size_t tile_first=0,feature_first=0,attribute_first=0;
    std::size_t tile_columns=1,tile_visible=0,feature_visible=0,attribute_visible=0;
    int font=12;
};
[[nodiscard]] SmartWindowLayout smart_window_layout(Rect frame,const SmartWindowModel&,const SmartWindowState&);
void render_smart_window(Surface&,const Theme&,Rect frame,const Console&,const Programmer&,
                         const SmartWindowState&,std::size_t preset_tab);
enum class SmartPending { None, Store, Other };
struct SmartWindowAction {bool consumed=false,ok=true,delete_window=false;std::string message;};
SmartWindowAction smart_window_click(Console&,Programmer&,SmartWindowState&,Rect frame,std::size_t preset_tab,
                                     int x,int y,int button,SmartPending pending=SmartPending::None);
void smart_window_cancel_transient(SmartWindowState&);
} // namespace gma2port
