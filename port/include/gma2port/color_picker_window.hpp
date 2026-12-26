#pragma once
#include "gma2port/color_picker_ui.hpp"
#include "gma2port/color_picker_window_settings.hpp"
#include "gma2port/console.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {

// This is the permanent Create Basic Window Color Picker, not the existing
// temporary Special Dialog. Five documented pages share the actual color
// assignment backend; unavailable proprietary gel data is never invented.
struct RawColorTarget {
    int fixture=0;
    std::string profile;
    AttributeSlot slot;
    bool operator==(const RawColorTarget&)const=default;
};
struct RawColorFader {
    std::string name; // actual canonical attribute in the patched profiles
    std::vector<RawColorTarget> targets;
    std::optional<double> percent; // null for mixed/unstaged/unavailable
    bool writable=false;
    std::size_t selected_count=0; // show count, not a fictional all-fixture fader
};
struct ColorWindowModel {
    ColorPickerSelection primary;
    std::optional<ColorPickerHsb> uniform;
    std::vector<RawColorFader> raw;
};
[[nodiscard]] ColorWindowModel color_window_model(const Console&,const Programmer&);
[[nodiscard]] ColorPickerHsb color_window_predefined(std::size_t row,std::size_t column);

enum class ColorWindowMenu { Closed, Options, Linked, Page, Engine };
enum class ColorWindowDragKind { Idle, Palette, Brightness, Fader, Raw };
struct ColorWindowDrag {
    ColorWindowDragKind kind=ColorWindowDragKind::Idle;
    std::size_t index=0;
    ColorPickerSelection primary;
    std::string attribute;
    std::vector<RawColorTarget> targets;
    std::vector<int> selection;
    std::uint64_t load_revision=0;
};
struct ColorWindowState {
    ColorWindowSettings settings;
    ColorWindowMenu menu=ColorWindowMenu::Closed;
    std::size_t raw_first=0;
    ColorWindowDrag drag;
    // Keep an explicitly requested hue/saturation where optical RGB is
    // achromatic/black, but only while those exact fixtures and values agree.
    std::optional<ColorPickerHsb> last_request;
    ColorPickerSelection request_targets;
    std::uint64_t request_revision=0;
    std::string notice;
    bool notice_ok=true;
};
// Shared linked toolbar presentation. The normalized value drives the same
// physical dial position, while value_text retains the actual degree or
// percent unit (Hue is not an 8-bit DMX decimal). An available but unstaged
// or mixed color uses "--"; unavailable controls and dial four are blank.
struct ColorLinkedEncoder {
    const char* attribute="";
    bool available=false;
    std::optional<double> normalized;
    std::string value_text;
};
[[nodiscard]] std::optional<std::array<ColorLinkedEncoder,4>> color_picker_linked_encoders(
    const Console&,const Programmer&,const ColorWindowState&);
struct ColorWindowLayout {
    Rect frame,title,options,linked,page,engine,body,palette,brightness,q,notice;
    std::array<Rect,9> faders{},fader_labels{};
    std::array<Rect,10> readouts{};
    std::array<std::array<Rect,4>,12> predefined{};
    Rect raw_rows,raw_prev,raw_next;
    int raw_visible=0,font=10;
    std::array<Rect,5> menu_items{};
    [[nodiscard]] Rect raw_fader(std::size_t visible_index)const;
    [[nodiscard]] Rect raw_label(std::size_t visible_index)const;
};
[[nodiscard]] ColorWindowLayout color_window_layout(Rect frame,const ColorWindowState&);
void render_color_picker_window(Surface&,const Theme&,Rect frame,const Console&,const Programmer&,
                                const ColorWindowState&);
struct ColorWindowAction {bool consumed=false,ok=true;std::string message;};
ColorWindowAction color_picker_window_click(Console&,Programmer&,ColorWindowState&,Rect frame,int x,int y,int button);
ColorWindowAction color_picker_window_drag(Console&,Programmer&,ColorWindowState&,Rect frame,int x,int y);
void color_picker_window_release(ColorWindowState&);
void color_picker_window_cancel_transient(ColorWindowState&);
// Shared actual encoder action for the focused picker window. Caller dispatches
// the same semantic knob event as the ordinary Encoder Bar, not a synthetic
// click. No-linked or fourth encoder returns consumed=false.
ColorWindowAction color_picker_window_encoder_turn(Console&,Programmer&,ColorWindowState&,std::size_t encoder,double delta);
} // namespace gma2port
