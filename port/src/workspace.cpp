// The working half of the console.
//
// Every band and every control rectangle is computed by a function in this file, and the renderer
// calls those same functions. Drawing and hit-testing cannot disagree because there is only one
// arithmetic path -- the earlier version computed the tabs twice and they responded where they were
// not painted.
#include "gma2port/workspace.hpp"

#include <cstring>
#include "gma2port/ui.hpp"
#include "gma2port/console_panel.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace gma2port {
namespace {

// The eight attribute groups on the desk, spelled out in full. They used to be abbreviated to a
// single letter because the stroke font had no lowercase, which is exactly the bug that made the
// interface unreadable.
const char* const kTabs[Workspace::kTabCount] = {"Dimmer", "Position", "Gobo",     "Color",
                                                 "Beam",   "Focus",    "Control", "Shapers"};

const char* const kLayers[Workspace::kLayerCount] = {"Value Layer", "Eff.Layer", "Value",
                                                     "Fade",        "Delay",     "Align Off",
                                                     "MAtricks",    "Special"};

// The bar under the tabs. The first entry is the group name and is drawn differently, which is why
// it is index 0 rather than a separate field.
const char* const kAttributeBar[] = {"Dimmer", "Value Layer", "Eff.Layer", "Value", "Fade",
                                     "Delay",  "Align Off",   "MAtricks",  "Special Dialog"};

constexpr std::size_t kAttrBarCount = sizeof(kAttributeBar) / sizeof(kAttributeBar[0]);

// Height of the tab strip and the layer strip, as fractions of the content height. Kept out of the
// band constants because they sit INSIDE the attribute band.
} // namespace

// ---------------------------------------------------------------------------------------------
// bands
// ---------------------------------------------------------------------------------------------

namespace {
Rect content_of(int width, int height, const Theme& t) {
    return ConsolePanel::workspace_rect(width, height, t);
}
// The measurements below are client-relative (no operating-system title).
// Coordinates in the reference define proportions, not a required resolution.
Rect rel(Rect b,int x,int y,int w,int h,int rw,int rh){
    const auto at=[](int v,int base,int ref){return static_cast<int>((static_cast<long long>(v)*base+ref/2)/ref);};
    return {b.x+at(x,b.w,rw),b.y+at(y,b.h,rh),
            at(x+w,b.w,rw)-at(x,b.w,rw),at(y+h,b.h,rh)-at(y,b.h,rh)};
}
Rect user_band(int w,int h,const Theme& t){
    auto r=content_of(w,h,t);
    if(t.expanded_workspace) {
        if(t.reference_chrome)r.w=t.user_grid_width(t.active_width(w,h));
        else if(!t.command_hosted_bank())r.w-=std::min(r.w/4,std::max(54,w*2/25));
    }
    return r;
}
Rect attr_band(int width, int height, const Theme& t) {
    if(t.numbered_playback()||t.external_screen())return {};
    if(t.encoder_screen())return rel(user_band(width,height,t),305,854,1055,257,1622,1111);
    if(t.expanded_workspace)return band_rect(content_of(width,height,t),0.78,0.22);
    if(t.reference_chrome)return rel(user_band(width,height,t),0,0,1114,326,1114,1111);
    return band_rect(content_of(width, height, t), 0.0, Theme::kAttrBand);
}
Rect window_band(int width, int height, const Theme& t) {
    if(t.external_screen()||t.external_playback())return user_band(width,height,t);
    if(t.expanded_workspace)return band_rect(user_band(width,height,t),0.0,t.reference_chrome?0.7309:0.74);
    if(t.reference_chrome)return rel(user_band(width,height,t),0,326,1114,409,1114,1111);
    return band_rect(content_of(width, height, t), Theme::kAttrBand, Theme::kWindowBand);
}
Rect command_band(int width, int height, const Theme& t) {
    if(t.numbered_playback()||t.external_screen())return {};
    if(t.encoder_screen())return rel(user_band(width,height,t),0,812,1622,42,1622,1111);
    if(t.expanded_workspace)return band_rect(content_of(width,height,t),0.74,0.04);
    if(t.reference_chrome)return rel(user_band(width,height,t),0,735,1114,41,1114,1111);
    return band_rect(content_of(width, height, t), Theme::kAttrBand + Theme::kWindowBand, Theme::kCommandBand);
}
Rect exec_band(int width, int height, const Theme& t) {
    if(t.expanded_workspace)return {};
    if(t.reference_chrome)return rel(user_band(width,height,t),0,776,1114,219,1114,1111);
    return band_rect(content_of(width, height, t),Theme::kAttrBand+Theme::kWindowBand+Theme::kCommandBand,Theme::kExecBand);
}
// Width of the reference's centre separator between the two executor banks. Scaled from the
// reference width and clamped so a narrow window still has live cells on both sides.
int executor_separator_w(int band_w) {
    if (band_w < 40)
        return 0;
    return std::max(2, std::min(10, band_w / 60));
}

Rect exec_key_band(int width, int height, const Theme& t) {
    if(t.expanded_workspace)return {};
    if(t.reference_chrome)return rel(user_band(width,height,t),0,995,1114,116,1114,1111);
    return band_rect(content_of(width, height, t),
                     Theme::kAttrBand + Theme::kWindowBand + Theme::kCommandBand +
                         Theme::kExecBand,
                     Theme::kExecKeyBand);
}

// Height of the tab strip and the layer strip, CALIBRATED from the reference rather than taken as
// a fraction of the attribute band. The old fractions produced 12px at both 1280x800 and 1600x950;
// the reference is ~41px and ~38px. Scaling by width (see Theme::kRefWidth) keeps the proportion at
// every size. They are still clamped to the band so a very short window cannot push the layers out
// of the workspace entirely.
int scaled_ref(int ref_px, int width, const Theme& t) {
    static_cast<void>(t); // the reference metrics are width-only by design
    return std::max(1, ref_px * width / Theme::kRefWidth);
}
int tab_strip_h(int width, int height, const Theme& t) {
    const Rect band = attr_band(width, height, t);
    const int want = scaled_ref(Theme::kRefTabH, width, t);
    // Leave at least a usable layer bar and one encoder row inside the band.
    const int ceiling = std::max(8, band.h - std::max(8, scaled_ref(Theme::kRefLayerH, width, t)) - 4);
    return std::max(8, std::min(want, ceiling));
}
int layer_strip_h(int width, int height, const Theme& t) {
    const Rect band = attr_band(width, height, t);
    const int want = scaled_ref(Theme::kRefLayerH, width, t);
    const int ceiling = std::max(8, band.h - tab_strip_h(width, height, t) - 4);
    return std::max(8, std::min(want, ceiling));
}

} // namespace

// ---------------------------------------------------------------------------------------------
// attribute tabs
// ---------------------------------------------------------------------------------------------

const char* Workspace::tab_label(std::size_t i) { return i < kTabCount ? kTabs[i] : ""; }

Rect Workspace::tab_rect(int width, int height, const Theme& t, std::size_t i) {
    if(i>=kTabCount || t.numbered_playback() || t.external_screen() || (t.reference_chrome&&!t.attribute_context))return {};
    if(t.encoder_screen())return rel(user_band(width,height,t),305+132*static_cast<int>(i),866,130,72,1622,1111);
    if(t.reference_chrome&&!t.expanded_workspace)return rel(user_band(width,height,t),56+132*static_cast<int>(i),2,129,55,1114,1111);
    if (i >= kTabCount)
        return Rect{};
    const Rect band = attr_band(width, height, t);
    const int strip_h = tab_strip_h(width, height, t);
    // FIX-16 residual: the reference has a LAMP block to the left of the first tab (measured at
    // x15..37 on a 1368px client) and the eight tabs occupy roughly 55% of the client, NOT the full
    // band. Drawing them across the whole band is why they read as a toolbar instead of a tab strip.
    // kRefLampMargin was already declared for this and never read -- a constant nothing consumes is
    // the same kind of lie as a control nothing reads.
    const int lamp = std::min(band.w / 3, scaled_ref(Theme::kRefLampMargin, width, t));
    const int usable = std::max(1, band.w - lamp);
    const int sw = usable / static_cast<int>(kTabCount);
    const int gap = std::max(1, sw / 40);
    return Rect{band.x + lamp + static_cast<int>(i) * sw + gap / 2, band.y + 1, sw - gap,
                strip_h - 2};
}

int Workspace::tab_at(int width, int height, const Theme& t, int px, int py) {
    for (std::size_t i = 0; i < kTabCount; ++i) {
        const Rect r = tab_rect(width, height, t, i);
        if (!r.empty() && r.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

Rect Workspace::attribute_bar_rect(int width, int height, const Theme& t) {
    if(t.numbered_playback()||t.external_screen())return {};
    if(t.encoder_screen())return rel(user_band(width,height,t),305,946,1055,79,1622,1111);
    if(t.reference_chrome&&!t.expanded_workspace)return rel(user_band(width,height,t),56,62,1055,55,1114,1111);
    const Rect band = attr_band(width, height, t);
    const int tab_h = tab_strip_h(width, height, t);
    const int bar_h = layer_strip_h(width, height, t);
    return Rect{band.x + 1, band.y + tab_h + 1, band.w - 2, bar_h};
}

std::size_t Workspace::kAttributeBarCount() { return kAttrBarCount; }

const char* Workspace::attribute_bar_label(std::size_t i) {
    return i < kAttrBarCount ? kAttributeBar[i] : "";
}

// ---------------------------------------------------------------------------------------------
// layer buttons
// ---------------------------------------------------------------------------------------------

const char* Workspace::layer_label(std::size_t i) { return i < kLayerCount ? kLayers[i] : ""; }

// The group-name cell at the left of the attribute bar. It is NOT a layer button: a click there must
// not select a layer. Exposed so the hit test can recognise it as deliberately inert instead of
// letting the click fall through to layer 0.
Rect Workspace::layer_name_rect(int width, int height, const Theme& t) {
    if(t.encoder_screen())return rel(user_band(width,height,t),305,946,173,79,1622,1111);
    if(t.reference_chrome&&!t.expanded_workspace)return rel(user_band(width,height,t),58,62,173,55,1114,1111);
    const Rect bar = attribute_bar_rect(width, height, t);
    if (bar.empty())
        return Rect{};
    const int name_w = std::max(60, bar.w / 8);
    return Rect{bar.x, bar.y, name_w, bar.h};
}

Rect Workspace::layer_rect(int width, int height, const Theme& t, std::size_t i) {
    if(t.numbered_playback() || t.external_screen() || i>=kLayerCount)return {};
    if(t.encoder_screen() || (t.reference_chrome&&!t.expanded_workspace)){
        constexpr int starts[]{324,411,546,636,723,851,939,1029};
        constexpr int widths[]{83,84,84,83,83,84,85,82};
        const auto desk=user_band(width,height,t);
        return t.encoder_screen()?rel(desk,starts[i]+247,946,widths[i],79,1622,1111):
                                  rel(desk,starts[i],62,widths[i],55,1114,1111);
    }
    if (i >= kLayerCount)
        return Rect{};
    const Rect bar = attribute_bar_rect(width, height, t);
    if (bar.empty())
        return Rect{};
    // The SAME geometry the renderer uses: a fixed name cell, then eight equal buttons across the
    // REST. The old version divided the WHOLE bar by eight and ignored the name cell, so every button
    // sat ~17px left of where it was painted -- measured as clicking the painted Value Layer selecting
    // Eff.Layer, plus one painted button with no hit target at all. Two copies of one formula is how a
    // control gets drawn in one place and clickable in another.
    const int name_w = std::max(60, bar.w / 8);
    const int rest = bar.w - name_w;
    const int bw = rest / static_cast<int>(kLayerCount);
    return Rect{bar.x + name_w + static_cast<int>(i) * bw, bar.y, bw - 1, bar.h};
}

int Workspace::layer_at(int width, int height, const Theme& t, int px, int py) {
    for (std::size_t i = 0; i < kLayerCount; ++i) {
        const Rect r = layer_rect(width, height, t, i);
        if (!r.empty() && r.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

std::string Workspace::layer_encoder_command(std::size_t layer, int direction, int step,
                                             const char* attr, std::string& reason) {
    reason.clear();
    // Indices follow kLayers: 0 Value Layer, 1 Eff.Layer, 2 Value, 3 Fade, 4 Delay, 5 Align Off,
    // 6 MAtricks, 7 Special.
    if (layer == 0 || layer == 2)
        return std::string("At ") + (direction < 0 ? "-" : "+") + std::to_string(step) + " " +
               attr;
    switch (layer) {
    case 1:
        reason = "Eff.Layer: no effect selected — author one with `Effect n Fixture ...`";
        break;
    case 3:
        reason = "Fade layer: no measured encoder increment for seconds (use `Fade s`)";
        break;
    case 4:
        reason = "Delay layer: no measured encoder increment for seconds (use `Delay s`)";
        break;
    case 5:
        reason = "Align Off: alignment encoders have no backend in this port";
        break;
    case 6:
        reason = "MAtricks: matrices have no backend in this port";
        break;
    case 7:
        reason = "Special: special dialog encoders have no backend in this port";
        break;
    default:
        reason = "unknown layer: no encoder backend";
        break;
    }
    return {};
}

const char* Workspace::effect_layer_encoder_name(std::size_t knob) {
    static const char* const kNames[] = {"Form", "Low", "High", "Width"};
    return knob < kEffectLayerEncoders ? kNames[knob] : "";
}

int Workspace::effect_layer_encoder_value(std::size_t knob, const Effect* effect) {
    if (effect == nullptr)
        return 0;
    if (knob == 0) {
        const std::size_t idx = effect_form_index(effect->form);
        return idx < effect_form_count()
                   ? static_cast<int>(idx * 255 / std::max<std::size_t>(1, effect_form_count() - 1))
                   : 0;
    }
    double pct = 0.0;
    if (knob == 1)
        pct = effect_low(*effect);
    else if (knob == 2)
        pct = effect_high(*effect);
    else if (knob == 3)
        pct = effect->width;
    return std::clamp(static_cast<int>(pct * 255.0 / 100.0 + 0.5), 0, 255);
}

std::string Workspace::effect_layer_encoder_command(int effect_number, std::size_t knob,
                                                    int direction, int step, const Effect* effect,
                                                    std::string& reason) {
    reason.clear();
    if (effect == nullptr) {
        reason = "Eff.Layer: no effect selected — author one with `Effect n Fixture ...`";
        return {};
    }
    const std::string number = std::to_string(effect_number);
    if (knob == 0) {
        const std::size_t count = effect_form_count();
        const std::size_t idx = effect_form_index(effect->form);
        std::size_t next = 0;
        if (idx >= count)
            next = direction > 0 ? 0 : count - 1;
        else
            next = (idx + count + (direction > 0 ? 1 : count - 1)) % count;
        return "Effect " + number + " Form " + effect_form_at(next);
    }
    if (knob == 1) {
        const double cur = effect_low(*effect);
        const double high = effect_high(*effect);
        const double next = std::clamp(cur + direction * step, 0.0, high);
        if (next == cur) {
            reason = "Eff.Layer Low is already at High (" + std::to_string(high) + ")";
            return {};
        }
        char buf[48];
        std::snprintf(buf, sizeof buf, "Effect %s Low %.2f", number.c_str(), next);
        return buf;
    }
    if (knob == 2) {
        const double cur = effect_high(*effect);
        const double low = effect_low(*effect);
        const double next = std::clamp(cur + direction * step, low, 100.0);
        if (next == cur) {
            reason = "Eff.Layer High is already at Low (" + std::to_string(low) + ")";
            return {};
        }
        char buf[48];
        std::snprintf(buf, sizeof buf, "Effect %s High %.2f", number.c_str(), next);
        return buf;
    }
    if (knob == 3) {
        const double cur = effect->width;
        const double next = std::clamp(cur + direction * step, 0.0, 100.0);
        if (next == cur) {
            reason = "Eff.Layer Width is already at its limit";
            return {};
        }
        char buf[48];
        std::snprintf(buf, sizeof buf, "Effect %s Width %.2f", number.c_str(), next);
        return buf;
    }
    reason = "Eff.Layer: unknown encoder";
    return {};
}

// ---------------------------------------------------------------------------------------------
// encoders
// ---------------------------------------------------------------------------------------------

namespace {
// The encoder band is whatever vertical room is left in the attribute band below the two strips.
Rect encoder_zone(int width, int height, const Theme& t) {
    const Rect band = attr_band(width, height, t);
    const Rect bar = Workspace::attribute_bar_rect(width, height, t);
    const int top = bar.y + bar.h + 2;
    const int bottom = band.y + band.h;
    return Rect{band.x, top, band.w, bottom > top ? bottom - top : 0};
}
} // namespace

Rect Workspace::encoder_rect(int width, int height, const Theme& t, std::size_t i) {
    if(t.numbered_playback() || t.external_screen() || t.encoder_screen() || i>=kEncoderCount)return {};
    if(t.reference_chrome&&!t.expanded_workspace){
        const auto desk=user_band(width,height,t);
        const auto box=rel(desk,118+static_cast<int>(i)*264,180,140,140,1114,1111);
        const int d=std::min(box.w,box.h);
        return {box.x+(box.w-d)/2,box.y+(box.h-d)/2,d,d};
    }
    if (i >= kEncoderCount)
        return Rect{};
    const Rect zone = encoder_zone(width, height, t);
    if (zone.empty())
        return Rect{};
    // The knob gets the lower part of the zone; the label panel sits above it.
    const int label_h = std::max(12, zone.h / 4);
    const int knob_h = std::max(0, zone.h - label_h - 2);
    const int col_w = zone.w / static_cast<int>(kEncoderCount);

    // The knob is a circle, so it is sized by the smaller of the two dimensions it has room for.
    // FIX-19: cap the disc at the reference diameter. Sizing it purely from the space left over
    // (min(knob_h, col_w - 8)) made it 141px at 1280x800 and 174px at 1600x950 where the reference
    // is ~100px -- the knobs dominated the panel and pushed the labels off. The cap scales with
    // width like the other reference metrics, and the smaller of cap / available space still wins
    // so a cramped window shrinks the disc rather than overflowing it.
    const int cap = scaled_ref(Theme::kRefEncoderD, width, t);
    const int diameter = std::max(0, std::min({knob_h, col_w - 8, cap}));
    const int cx = zone.x + static_cast<int>(i) * col_w + col_w / 2;
    const int cy = zone.y + label_h + 2 + knob_h / 2;
    return Rect{cx - diameter / 2, cy - diameter / 2, diameter, diameter};
}

int Workspace::encoder_at(int width, int height, const Theme& t, int px, int py) {
    for (std::size_t i = 0; i < kEncoderCount; ++i) {
        const Rect r = encoder_rect(width, height, t, i);
        if (r.empty())
            continue;
        // Circular test: a square bounding box would let the knob swallow the gap beside it, which
        // is how an encoder eats another encoder's click at small sizes.
        const double cx = static_cast<double>(r.x) + r.w / 2.0;
        const double cy = static_cast<double>(r.y) + r.h / 2.0;
        const double dx = px - cx;
        const double dy = py - cy;
        const double radius = static_cast<double>(std::min(r.w, r.h)) / 2.0;
        if (dx * dx + dy * dy <= radius * radius)
            return static_cast<int>(i);
    }
    return -1;
}

int Workspace::encoder_direction(int width, int height, const Theme& t, int px, int py) {
    const int i = encoder_at(width, height, t, px, py);
    if (i < 0)
        return 0;
    const Rect r = encoder_rect(width, height, t, static_cast<std::size_t>(i));
    return px < r.x + r.w / 2 ? -1 : 1;
}

Rect Workspace::encoder_label_rect(int width, int height, const Theme& t, std::size_t i) {
    if(t.numbered_playback() || t.external_screen() || i>=kEncoderCount)return {};
    if(t.encoder_screen())return rel(user_band(width,height,t),305+static_cast<int>(i)*265,1028,260,76,1622,1111);
    if(t.reference_chrome&&!t.expanded_workspace)return rel(user_band(width,height,t),58+static_cast<int>(i)*264,122,257,53,1114,1111);
    if (i >= kEncoderCount)
        return Rect{};
    const Rect zone = encoder_zone(width, height, t);
    if (zone.empty())
        return Rect{};
    const int label_h = std::max(12, zone.h / 4);
    const int col_w = zone.w / static_cast<int>(kEncoderCount);
    const int gap = std::max(1, col_w / 16);
    return Rect{zone.x + static_cast<int>(i) * col_w + gap, zone.y, col_w - 2 * gap, label_h};
}

Rect Workspace::encoder_precision_rect(int width, int height, const Theme& t, std::size_t i) {
    if(t.numbered_playback() || t.external_screen() || i>=kEncoderCount)return {};
    if(t.encoder_screen())return rel(user_band(width,height,t),490+static_cast<int>(i)*265,1028,75,76,1622,1111);
    if(t.reference_chrome&&!t.expanded_workspace)return rel(user_band(width,height,t),243+static_cast<int>(i)*264,122,72,53,1114,1111);
    // The Normal/Fine/Ultra switch lives in the label panel, right-aligned, so it travels with the
    // attribute it applies to instead of floating in a strip of its own.
    const Rect label = encoder_label_rect(width, height, t, i);
    if (label.empty())
        return Rect{};
    const int sw = std::max(24, label.w * 2 / 5);
    return Rect{label.x + label.w - sw - 1, label.y + 1, sw, label.h - 2};
}

int Workspace::encoder_precision_at(int width, int height, const Theme& t, int px, int py) {
    for (std::size_t i = 0; i < kEncoderCount; ++i) {
        const Rect r = encoder_precision_rect(width, height, t, i);
        if (r.empty() || !r.contains(px, py))
            continue;
        // FIX-18: the reference stacks Normal / Fine / Ultra VERTICALLY in one right-aligned
        // selector; the old code divided the selector into three columns. Three vertical zones,
        // each its own non-overlapping hit rectangle, is what the audit asks to verify.
        const int third = std::max(1, r.h / 3);
        const int which = (py - r.y) / third;
        return static_cast<int>(i) * 10 + std::min(2, std::max(0, which));
    }
    return -1;
}

// ---------------------------------------------------------------------------------------------
// the window area
// ---------------------------------------------------------------------------------------------

Rect Workspace::window_area_rect(int width, int height, const Theme& t) {
    const Rect band = window_band(width, height, t);
    return Rect{band.x + 1, band.y + 1, band.w - 2, band.h - 2};
}

Rect Workspace::view_button_rect(int width,int height,const Theme& t,int slot) {
    if(t.command_hosted_bank())return {};
    if(t.reference_chrome && t.expanded_workspace && slot>=1 && slot<=10){
        const int aw=t.active_width(width,height),x=t.user_grid_width(aw),right=t.view_rail_right(aw);
        const int top=t.title_bar,total=height-top-t.status_bar;
        const int count=t.external_screen()?10:11;
        const int y=top+total*(slot-1)/count,y2=top+total*slot/count;
        return {x+2,y+1,std::max(0,right-x-4),std::max(0,y2-y-2)};
    }
    if(!t.expanded_workspace||slot<1||slot>10)return {};
    const auto band=window_band(width,height,t);
    const auto host=content_of(width,height,t);
    const int top=band.y+(slot-1)*band.h/10,bottom=band.y+slot*band.h/10;
    return {band.x+band.w+2,top+1,host.w-band.w-4,std::max(0,bottom-top-2)};
}

Rect Workspace::numbered_strip_rect(int w,int h,const Theme& t){
    if(!t.numbered_playback() && !t.encoder_screen())return {};
    const auto host=user_band(w,h,t);
    if(t.external_playback())return host;
    return band_rect(host,t.encoder_screen()?854./1111.:.7309,
                          t.encoder_screen()?257./1111.:.2691);
}

int Workspace::numbered_executor_number(const Theme& t,std::size_t cell){
    if(!t.numbered_playback() || cell>=30)return 0;
    const bool high=t.external_playback()?t.extern_playback_bank==2:t.workspace_screen==3;
    return (high?16:1)+static_cast<int>(cell%15)+(cell>=15?100:0);
}
// Observed three groups of five: 0/497/993 in a 1462-wide working
// area. Gaps are structural; neither paint nor hit testing uses them.
namespace {
Rect numbered_column(Rect host,std::size_t cell) {
    if(host.empty()||cell>=30)return {};
    int n=int(cell%15),group=n/5;
    const int gap=std::max(1,int(std::lround(host.w*.0234)));
    const int edge=std::max(1,int(std::lround(host.w*.004)));
    const int avail=std::max(0,host.w-edge-2*gap);
    int x=host.x+group*gap+avail*n/15,x2=host.x+group*gap+avail*(n+1)/15;
    return {x+1,host.y,std::max(0,x2-x-2),host.h};
}
int reference_executor_title(Rect r,bool full_bank,bool numbered) {
    return std::clamp(full_bank?r.h*51/100:(numbered?r.h*27/100:r.h/5),1,std::max(1,r.h));
}
}
Rect Workspace::numbered_executor_rect(int w,int h,const Theme& t,std::size_t cell) {
    if(!numbered_executor_number(t,cell))return {};
    auto host=user_band(w,h,t);auto col=numbered_column(host,cell);
    if(col.empty())return {};
    const bool button=cell>=15;
    auto band=t.external_playback()?rel(host,0,button?633:20,1,button?73:77,1,789):
                band_rect(host,button?.902:.751,button?.098:.127);
    return {col.x,band.y+1,col.w,std::max(0,band.h-2)};
}
Rect Workspace::external_executor_rect(int w,int h,const Theme& t,std::size_t cell,ExternalExecutorPart part) {
    if(!t.external_playback()||cell>=30)return {};
    if((part==ExternalExecutorPart::ButtonKey)!=(cell>=15))return {};
    const auto host=user_band(w,h,t);const auto col=numbered_column(host,cell);
    int y=0,hh=0;
    switch(part){
    case ExternalExecutorPart::UpperKey1:y=123;hh=72;break;
    case ExternalExecutorPart::UpperKey2:y=196;hh=72;break;
    case ExternalExecutorPart::Track:y=303;hh=232;break;
    case ExternalExecutorPart::LowerKey:y=538;hh=71;break;
    case ExternalExecutorPart::ButtonKey:y=717;hh=72;break;
    }
    const auto band=rel(host,0,y,1,hh,1,789);
    return {col.x,band.y,col.w,band.h};
}

Rect Workspace::screen2_rect(int w,int h,const Theme& t,Screen2Control c){
    if(!t.encoder_screen())return {};
    const auto uf=user_band(w,h,t);
    switch(c){
      case Screen2Control::SelectedMaster:return rel(uf,6,957,136,148,1622,1111);
      case Screen2Control::XFade:return rel(uf,155,957,69,148,1622,1111);
      case Screen2Control::Select:return rel(uf,224,991,68,39,1622,1111);
      case Screen2Control::GoBack:return rel(uf,224,1030,68,37,1622,1111);
      case Screen2Control::Go:return rel(uf,224,1067,68,38,1622,1111);
      case Screen2Control::ProgramTime:return rel(uf,1366,862,127,243,1622,1111);
      case Screen2Control::ExecTime:return rel(uf,1495,862,125,243,1622,1111);
      default:return {};
    }
}
Workspace::Screen2Hit Workspace::screen2_hit(int w,int h,const Theme& t,int x,int y){
    if(!t.encoder_screen())return {};
    for(const auto control:{Screen2Control::SelectedMaster,Screen2Control::XFade,Screen2Control::Select,
        Screen2Control::GoBack,Screen2Control::Go,Screen2Control::ProgramTime,Screen2Control::ExecTime}){
        const auto q=screen2_rect(w,h,t,control);
        if(!q.empty()&&q.contains(x,y))return {control,-1,std::clamp(1.-double(y-q.y)/std::max(1,q.h-1),0.,1.)};
    }
    for(std::size_t i=0;i<kEncoderCount;++i){
        const auto r=encoder_label_rect(w,h,t,i),mode=encoder_precision_rect(w,h,t,i);
        if(!r.empty()&&r.contains(x,y)&&!mode.contains(x,y))return {Screen2Control::EncoderLabel,static_cast<int>(i),0};
    }
    return {};
}

Rect Workspace::window_title_rect(int width, int height, const Theme& t, std::size_t index,
                                  std::size_t count) {
    if (count == 0 || index >= count)
        return Rect{};
    const Rect area = window_area_rect(width, height, t);
    if (area.empty())
        return Rect{};
    const int col_w = area.w / static_cast<int>(count);
    const int gap = std::max(1, col_w / 60);
    const int title_h = std::max(12, std::min(24, area.h / 12));
    return Rect{area.x + static_cast<int>(index) * col_w + gap, area.y, col_w - 2 * gap, title_h};
}

Rect Workspace::window_body_rect(int width, int height, const Theme& t, std::size_t index,
                                 std::size_t count) {
    const Rect title = window_title_rect(width, height, t, index, count);
    if (title.empty())
        return Rect{};
    const Rect area = window_area_rect(width, height, t);
    const int bottom = area.y + area.h;
    return Rect{title.x, title.y + title.h + 1, title.w, bottom - (title.y + title.h + 1)};
}

// The yellow ball on a window title. Same geometry as the disc the title renderer draws: a circle of
// side min(10, h-4) starting 3px from the left edge, vertically centred.
Rect Workspace::window_options_ball_rect(int width, int height, const Theme& t, std::size_t index,
                                         std::size_t count) {
    const Rect title = window_title_rect(width, height, t, index, count);
    if (title.empty())
        return Rect{};
    const int dot = std::max(6, std::min(10, title.h - 4));
    return Rect{title.x + 3, title.y + (title.h - dot) / 2, dot, dot};
}

int Workspace::window_options_ball_at(int width, int height, const Theme& t, std::size_t count,
                                      int px, int py) {
    for (std::size_t i = 0; i < count; ++i) {
        const Rect ball = window_options_ball_rect(width, height, t, i, count);
        if (!ball.empty() && ball.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

int Workspace::window_at(int width, int height, const Theme& t, std::size_t count, int px, int py) {
    for (std::size_t i = 0; i < count; ++i) {
        const Rect body = window_body_rect(width, height, t, i, count);
        if (body.empty())
            continue;
        // The whole column counts as the window, title included, so a click on a title focuses it.
        const Rect title = window_title_rect(width, height, t, i, count);
        if (body.contains(px, py) || title.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

// ---------------------------------------------------------------------------------------------
// the command line
// ---------------------------------------------------------------------------------------------

Rect Workspace::command_rect(int width, int height, const Theme& t) {
    if(t.numbered_playback()||t.external_screen())return {};
    const Rect band = command_band(width, height, t);
    if(band.empty())return {};
    return Rect{band.x + 1, band.y, band.w - 2, std::max(20, band.h)};
}
Rect Workspace::command_status_plus_rect(int w,int h,const Theme& t){
    const auto cmd=command_rect(w,h,t);
    if(cmd.empty())return {};
    const int ww=std::max(16,t.reference_chrome?cmd.h*5/3:cmd.h-8);
    return {cmd.x+cmd.w-ww-2,cmd.y+2,ww,std::max(0,cmd.h-4)};
}

// ---------------------------------------------------------------------------------------------
// the executor grid
// ---------------------------------------------------------------------------------------------

Rect Workspace::executor_cell_rect(int width, int height, const Theme& t, std::size_t i) {
    if (i >= kExecutorCells)
        return Rect{};
    const Rect band = exec_band(width, height, t);
    if (band.empty())
        return Rect{};
    const int col = static_cast<int>(i % kExecutorCols);
    const int row = static_cast<int>(i / kExecutorCols);
    const int cw = band.w / static_cast<int>(kExecutorCols);
    const int ch = band.h / static_cast<int>(kExecutorRows);
    const int gap = std::max(1, std::min(4, cw / 24));
    // FIX-23: the reference splits the grid into two banks with a centre separator. The separator is
    // not painted ON a cell -- it takes its own column out of the two centre cells, so the column
    // count still holds and no cell is left straddling the divide.
    const int sep = t.reference_chrome ? std::max(5,band.w*35/1114) : executor_separator_w(band.w);
    const bool left_half = col < static_cast<int>(kExecutorCols) / 2;
    Rect cell{band.x + col * cw + gap, band.y + row * ch + gap, cw - 2 * gap, ch - 2 * gap};
    if (sep > 0) {
        if (left_half)
            cell.w -= sep / 2;
        else
            cell.x += sep - sep / 2, cell.w -= sep / 2;
    }
    if (cell.w < 1)
        return Rect{};
    return cell;
}

int Workspace::executor_cell_at(int width, int height, const Theme& t, int px, int py) {
    for (std::size_t i = 0; i < kExecutorCells; ++i) {
        const Rect r = executor_cell_rect(width, height, t, i);
        if (!r.empty() && r.contains(px, py))
            return static_cast<int>(i);
    }
    return -1;
}

// Which of a Mini Executor's three zones was clicked.
//
// The keys below the grid are checked FIRST because they are drawn below the cell, not inside it:
// a click there must not also count as a click on the cell body. The title is then the top band and
// the middle is everything between, which is the split the desk uses.
Workspace::ExecutorHit Workspace::executor_hit(int width, int height, const Theme& t, int px,
                                               int py) {
    if(t.numbered_playback()){
        for(std::size_t i=0;i<30;++i){
            const auto r=numbered_executor_rect(width,height,t,i);
            const auto number=numbered_executor_number(t,i);
            const bool fader=i<15;
            if(t.external_playback()){
                using P=ExternalExecutorPart;
                for(auto p:{P::UpperKey1,P::UpperKey2,P::Track,P::LowerKey,P::ButtonKey}){
                    const auto q=external_executor_rect(width,height,t,i,p);
                    if(q.empty()||!q.contains(px,py))continue;
                    const auto zone=p==P::Track?ExecutorZone::Fader:
                          (p==P::ButtonKey?ExecutorZone::Key:ExecutorZone::UnsupportedKey);
                    const int thumb_half=std::max(1,q.h*34/232);
                    const double level=std::clamp(double(q.y+q.h-thumb_half-1-py)/
                                                        std::max(1,q.h-thumb_half-1),0.,1.);
                    return {static_cast<int>(i),zone,0,number,fader,level};
                }
            }
            if(r.empty()||!r.contains(px,py))continue;
            const int title=reference_executor_title(r,t.external_playback(),true);
            const bool footer=!t.external_playback()&&py>=r.y+(3*r.h)/4;
            const auto z=py<r.y+title?ExecutorZone::Title:
                  (footer?(fader?ExecutorZone::Fader:ExecutorZone::Key):ExecutorZone::Middle);
            return {static_cast<int>(i),z,0,number,fader,
                    std::clamp(double(px-r.x)/std::max(1,r.w-1),0.,1.)};
        }
        return {};
    }
    for (std::size_t i = 0; i < kExecutorCells; ++i) {
        const Rect kr = executor_key_rect(width, height, t, i, 0);
        if (!kr.empty() && kr.contains(px, py))
            return ExecutorHit{static_cast<int>(i), ExecutorZone::Key, 0,201+static_cast<int>(i),false};
    }
    for (std::size_t i = 0; i < kExecutorCells; ++i) {
        const Rect r = executor_cell_rect(width, height, t, i);
        if (r.empty() || !r.contains(px, py))
            continue;
        // The title band is the top fifth of the cell, with a floor so a short cell still has a
        // clickable title instead of a zero-height one.
        const int title_h = t.reference_chrome?std::max(1,r.h/5):std::max(10,r.h/5);
        if (py < r.y + title_h)
            return ExecutorHit{static_cast<int>(i), ExecutorZone::Title, 0,201+static_cast<int>(i),false};
        return ExecutorHit{static_cast<int>(i), ExecutorZone::Middle, 0,201+static_cast<int>(i),false};
    }
    return ExecutorHit{};
}

Rect Workspace::executor_key_rect(int width, int height, const Theme& t, std::size_t i,
                                  std::size_t key) {
    if (i >= kExecutorCells || key > 0)
        return Rect{};
    const Rect cell = executor_cell_rect(width, height, t, i);
    const Rect band = exec_key_band(width, height, t);
    if (cell.empty() || band.empty())
        return Rect{};
    // FIX-24: the reference has ONE wide assignment button per executor, not a pair of half-width
    // Go/Off keys. Drawing forty keys under twenty cards was the audit's complaint, and the pair was
    // also why the bottom strip looked nothing like the reference. The backend Off capability is not
    // deleted -- it is simply no longer a permanently visible key here.
    const int ch = band.h / 2;
    return Rect{cell.x, band.y + static_cast<int>(i / kExecutorCols) * ch, cell.w, ch - 1};
}

// ---------------------------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------------------------

namespace {

void draw_tab(Surface& s, const Rect& r, const Theme& t, const char* label, bool active,
              int number) {
    if (r.empty())
        return;
    const int radius = std::min(4, std::min(r.w, r.h) / 2);
    // Black face with a light GREEN hairline for every tab; the chosen one gets a grey-green fill
    // and a yellow label. That is the arrangement on the desk, and the earlier solid green fill was
    // wrong in both colour and weight.
    s.rounded_rect(r.x, r.y, r.w, r.h, radius, active ? t.tab_selected : 0x000000);
    s.rounded_frame(r.x, r.y, r.w, r.h, radius, t.tab_outline, 1);

    // FIX-16 residual: the reference tabs are NUMBERED, and the number sits at the LEFT edge --
    // measured on evidence/host-onpc-reference-load.png, the horizontal ink profile of every tab
    // peaks at column offsets 22-29 of 91, i.e. a numeral near the left, not a centred word. Drawing
    // only the centred attribute name left all eight tabs unnumbered, which is what the audit saw.
    // The number is the tab's ORDINAL (1..8), which is structure, not invented show content.
    const std::string text = label;
    int th = std::max(9, std::min(Theme::kKeyTextH, r.h - 4));
    const int num_w = number > 0 ? stroke_text_width(std::to_string(number), th) : 0;
    const int name_room = r.w - num_w - (number > 0 ? 10 : 6);
    while (th > 8 && stroke_text_width(text, th) > name_room)
        --th;
    int x = r.x + (r.w - (stroke_text_width(text, th) + num_w + (number > 0 ? 4 : 0))) / 2;
    if (number > 0) {
        const std::string num = std::to_string(number);
        stroke_text(s, x, r.y + (r.h - th) / 2, num, active ? t.key_text_lit : t.text_dim, th);
        x += stroke_text_width(num, th) + 4;
    }
    stroke_text(s, x, r.y + (r.h - th) / 2, text, active ? t.key_text_lit : t.text, th);
}

void draw_bar_button(Surface& s, const Rect& r, const Theme& t, const char* label, bool active,
                     bool is_title) {
    if (r.empty())
        return;
    if (is_title) {
        if(t.reference_chrome){s.rounded_rect(r.x,r.y,r.w,r.h,4,0x000000);
                               s.rounded_frame(r.x,r.y,r.w,r.h,4,0xB68C00,1);}
        else s.fill_rect(r.x,r.y,r.w,r.h,t.panel_dark);
        stroke_text(s,r.x+3,r.y+(r.h-11)/2,label,t.accent,11);
        return;
    }
    const int radius = std::min(4, std::min(r.w, r.h) / 2);
    s.rounded_rect(r.x,r.y,r.w,r.h,radius,active?(t.reference_chrome?0x545500u:t.tab_selected):t.key_face);
    // FIX-17 residual: the reference gives the Fade layer control a GREEN outline while its
    // neighbours are gold. Measured on evidence/host-onpc-reference-load.png in the layer band
    // (y77..115): green-dominant pixels (0,255,0)x57 and (0,204,0)x49, alongside gold
    // (232,169,1)x318 and (186,135,1)x237. The port drew every layer button gold, so Fade was
    // indistinguishable from its neighbours. Only the Fade button carries the green; the exact
    // shades are the reference's own antialiased edge, so the documented semantic colours are used.
    const bool is_fade = label != nullptr && std::strcmp(label, "Fade") == 0;
    // FIX-26 residual: a bevelled rim. The reference separates the three metal values by DIRECTION
    // (light sides, mid top rule, dark bottom lip), not by element; one colour all the way round is
    // what flattened its raised look.
    if(t.reference_chrome && label && std::strcmp(label,"Eff.Layer")==0)
        s.rounded_frame(r.x,r.y,r.w,r.h,radius,0x76528B,1);
    else if (is_fade)
        s.rounded_frame(r.x, r.y, r.w, r.h, radius, t.tab_green_lit, 1);
    else
        s.bevel_frame(r.x, r.y, r.w, r.h, radius, t.accent_dark, Theme::kRefMetalDark,
                      Theme::kRefMetalMid, 1);
    if(t.reference_chrome){
        const std::string word=label?label:"";
        std::vector<std::string> lines;
        if(word=="Value Layer")lines={"Value","Layer"};
        else if(word=="Eff.Layer"){lines={"Effect","Layer"};if(!t.attribute_context)lines.push_back("1 of 3");}
        else if(word=="Align Off")lines={"Align","Off"};
        else if(word=="Special Dialog")lines={"Special","Dialog"};
        else lines={word};
        int fs=std::max(5,std::min(15,r.h/(int(lines.size())+1)));
        for(auto& line:lines)while(fs>5&&stroke_text_width(line,fs)>r.w-4)--fs;
        int y=r.y+(r.h-int(lines.size())*fs)/2;
        for(auto& line:lines){stroke_text_centered(s,r.x,y,r.w,line,active?0xE5E500:
                                  (word=="Special Dialog"&&!t.attribute_context?0x565656:0x999999),fs);y+=fs;}
        return;
    }
    const std::string text = label;
    int th = std::max(8, std::min(Theme::kSmallLabelH + 2, r.h - 4));
    while (th > 7 && stroke_text_width(text, th) > r.w - 4)
        --th;
    const int tw = stroke_text_width(text, th);
    stroke_text(s, r.x + (r.w - tw) / 2, r.y + (r.h - th) / 2, text,
                active ? t.key_text_lit : t.key_text, th);
}

// An encoder: gold rim, dark inner cap, radial gradient, two concentric rings and four small
// triangular pointers. This is the control that most said "not a console" when it was a flat grey
// disc with a dot on it.
void draw_encoder(Surface& s, const Rect& r, const Theme& t, int value, bool active) {
    if (r.empty())
        return;
    const float cx = static_cast<float>(r.x) + static_cast<float>(r.w) / 2.0f;
    const float cy = static_cast<float>(r.y) + static_cast<float>(r.h) / 2.0f;
    const float radius = static_cast<float>(std::min(r.w, r.h)) / 2.0f;

    s.disc(cx, cy, radius, 0x0A0A0A);
    s.ring(cx, cy, radius, 2.0f, active ? t.accent : t.accent_dark);

    const float inner = radius * 0.80f;
    // Radial gradient: brighter in the middle so the cap reads as raised.
    const int steps = std::max(6, static_cast<int>(radius));
    for (int i = steps; i >= 1; --i) {
        const float f = static_cast<float>(i) / static_cast<float>(steps);
        const std::uint32_t c = blend(0x050505, 0x4A4A4A, static_cast<int>(230.0f * (1.0f - f)));
        s.disc(cx, cy, inner * f, c);
    }
    s.ring(cx, cy, inner, 1.0f, t.accent_dim);
    s.ring(cx, cy, inner * 0.62f, 1.0f, 0x3A3A3A);
    s.ring(cx, cy, inner * 0.30f, 1.0f, 0x2A2A2A);

    // The value as an arc is not available in this primitive set, so the ring's lit quadrant is
    // drawn as a short thick arc made of segments -- it still shows "where the knob is".
    const int segs = 24;
    const int lit = value * segs / 255;
    for (int i = 0; i < lit; ++i) {
        const double a0 = -1.5707963 + (static_cast<double>(i) / segs) * 6.2831853;
        const double a1 = -1.5707963 + (static_cast<double>(i + 1) / segs) * 6.2831853;
        s.thick_line(cx + static_cast<float>(std::cos(a0)) * (inner + 1.5f),
                     cy + static_cast<float>(std::sin(a0)) * (inner + 1.5f),
                     cx + static_cast<float>(std::cos(a1)) * (inner + 1.5f),
                     cy + static_cast<float>(std::sin(a1)) * (inner + 1.5f), 2.0f, t.accent);
    }

    // Four small pointers at the cardinal points.
    const float base = radius * 0.98f;
    const float tip = radius * 0.86f;
    const float half = radius * 0.10f;
    for (int i = 0; i < 4; ++i) {
        const float dx = i == 0 ? 0.0f : (i == 1 ? 1.0f : (i == 2 ? 0.0f : -1.0f));
        const float dy = i == 0 ? -1.0f : (i == 1 ? 0.0f : (i == 2 ? 1.0f : 0.0f));
        const float px = -dy, py = dx;
        s.thick_line(cx + px * half + dx * tip, cy + py * half + dy * tip, cx + dx * base,
                     cy + dy * base, 1.0f, t.accent);
        s.thick_line(cx - px * half + dx * tip, cy - py * half + dy * tip, cx + dx * base,
                     cy + dy * base, 1.0f, t.accent);
        s.thick_line(cx + px * half + dx * tip, cy + py * half + dy * tip, cx - px * half + dx * tip,
                     cy - py * half + dy * tip, 1.0f, t.accent);
    }
}

void draw_encoder_label(Surface& s, const Rect& r, const Rect& precision, const Theme& t,
                        const char* name, const std::string& value, int mode, bool mixed) {
    if (r.empty())
        return;
    s.fill_rect(r.x, r.y, r.w, r.h, 0x0A0A0A);
    s.frame_rect(r.x, r.y, r.w, r.h, t.accent_dark);

    // The reference gives each encoder a gray, two-line attribute/readout tile and a
    // separate black three-mode precision panel on the right. Bound text to its tile,
    // instead of drawing a centered one-line label through the precision selector.
    const int tile_right = precision.empty() ? r.x + r.w - 1 : precision.x;
    const Rect tile{r.x + 1, r.y + 1, std::max(0, tile_right - r.x - 1), std::max(0, r.h - 2)};
    if (!tile.empty()) {
        const bool two_rows = tile.h >= 17;
        const int title_h = two_rows ? tile.h / 2 : tile.h;
        const Rect title{tile.x, tile.y, tile.w, title_h};
        s.fill_rect(title.x, title.y, title.w, title.h, t.reference_chrome&&(!name||!*name)?0x000000:0x424242);
        auto fit = [](const std::string& text, const Rect& cell) {
            int h = std::min(Theme::kKeyTextH, cell.h - 2);
            while (h > 5 && stroke_text_width(text, h) > cell.w - 4) --h;
            return h;
        };
        const std::string label = name != nullptr ? name : "";
        const int th = fit(label, title);
        if (th >= 5 && stroke_text_width(label, th) <= title.w - 2)
            stroke_text_centered(s, title.x, title.y + (title.h - th) / 2, title.w, label, t.accent, th);
        if (two_rows) {
            const Rect readout{tile.x, title.y + title.h, tile.w, tile.h - title.h};
            s.fill_rect(readout.x, readout.y, readout.w, readout.h, t.reference_chrome&&value.empty()?0x000000:t.panel_dark);
            s.fill_rect(readout.x, readout.y, readout.w, 1, t.frame);
            const int vh = fit(value, readout);
            if (vh >= 5 && stroke_text_width(value, vh) <= readout.w - 2)
                stroke_text_centered(s, readout.x, readout.y + (readout.h - vh) / 2,
                                     readout.w, value, mixed ? t.warn : t.text, vh);
        }
    }

    if (!precision.empty()) {
        // Normal / Fine / Ultra, drawn as three zones with the current one lit.
        // Stacked vertically, as on the desk: one right-aligned selector holding all three.
        static const char* const modes[3] = {"Normal", "Fine", "Ultra"};
        static const char* const short_modes[3] = {"N", "F", "U"};
        const int third = std::max(1, precision.h / 3);
        for (int i = 0; i < 3; ++i) {
            const int zy = precision.y + i * third;
            const int zh = (i == 2) ? std::max(1, precision.h - 2 * third) : third;
            const bool on = (mode == i);
            s.fill_rect(precision.x, zy, precision.w, zh, t.reference_chrome?0x000000:(on?t.accent_dim:0x000000));
            if(!t.reference_chrome)s.frame_rect(precision.x,zy,precision.w,zh,on?t.accent:t.accent_dim);
            // Use the full word when it fits, otherwise the desk's single letter. A label that does
            // not fit its own box is an overlap, not a label.
            const char* label = modes[i];
            int fh = std::max(5, std::min(Theme::kKeyTextH, zh - 1));
            if (stroke_text_width(label, fh) > precision.w - 4)
                label = short_modes[i];
            while (fh > 6 && stroke_text_width(label, fh) > precision.w - 2)
                --fh;
            if (fh <= zh && stroke_text_width(label, fh) <= precision.w - 2)
                stroke_text(s, precision.x + (precision.w - stroke_text_width(label, fh)) / 2,
                            zy + (zh - fh) / 2, label, on ? t.key_text_lit : t.text_dim, fh);
        }
    }
}

void draw_window_title(Surface& s, const Rect& r, const Theme& t, const char* label, bool focused) {
    if (r.empty())
        return;
    // Saturated navy, not pale grey-blue.
    s.fill_rect(r.x, r.y, r.w, r.h, t.title_blue);
    s.frame_rect(r.x, r.y, r.w, r.h, focused ? t.accent_dark : 0x24466E);

    // The little yellow round indicator every grandMA2 window title carries on its left.
    const int dot = std::max(6, std::min(10, r.h - 4));
    s.disc(static_cast<float>(r.x + 3 + dot / 2), static_cast<float>(r.y + r.h / 2),
           static_cast<float>(dot) / 2.0f, t.accent);
    s.ring(static_cast<float>(r.x + 3 + dot / 2), static_cast<float>(r.y + r.h / 2),
           static_cast<float>(dot) / 2.0f, 1.0f, t.accent_dark);

    const std::string text = label != nullptr ? label : "";
    int th = std::max(9, std::min(Theme::kKeyTextH, r.h - 4));
    const int avail = r.w - dot - 12;
    while (th > 8 && stroke_text_width(text, th) > avail)
        --th;
    stroke_text(s, r.x + dot + 8, r.y + (r.h - th) / 2, text, t.title_blue_text, th);
}

void draw_executor(Surface& s, const Rect& r, const Theme& t, const Workspace::ExecutorView& e) {
    if (r.empty())
        return;
    // The title band's colour is the executor's STATE, as on the desk: black normal, green
    // selected, orange pinned, red assign menu, dark red sequence editor. Colour is how an operator
    // reads five different facts without a label. The values live in ONE function so a test can assert
    // the five are distinct AND that Selected is actually green -- the spec names that colour.
    std::uint32_t title_bg = 0x0A0A0A;
    std::uint32_t title_fg = t.text;
    Workspace::executor_title_colours(e.state, title_bg, title_fg);

    if(t.reference_chrome){
        // Empty cards have a grey, numbered header over empty divisions.
        // Selection changes only its own header, never the object's label.
        const bool numbered=t.numbered_playback();
        const int title_h=reference_executor_title(r,t.external_playback(),numbered);
        const auto top=e.state==Workspace::ExecutorState::Normal?(numbered?0x404040u:0x373737u):
                       (e.state==Workspace::ExecutorState::Selected?(numbered?0x00F500u:0x00DC00u):title_bg);
        const auto bottom=e.state==Workspace::ExecutorState::Normal?(numbered?0x313131u:0x303030u):
                          (e.state==Workspace::ExecutorState::Selected&&numbered?0x00C100u:top);
        s.fill_rect(r.x,r.y,r.w,r.h,t.background);
        s.frame_rect(r.x,r.y,r.w,r.h,0x444444);
        s.gradient_rect(r.x+1,r.y+1,std::max(0,r.w-2),std::max(0,title_h-1),
                        top,bottom);
        if(e.state==Workspace::ExecutorState::Selected||(numbered&&e.state==Workspace::ExecutorState::Normal))title_fg=0x101010;
        const int th=std::max(4,std::min({numbered?std::max(6,r.w/7):15,title_h-2,r.w/3}));
        auto label=[&](const char* str,int y,int hh,std::uint32_t color){
            if(!str || !*str || hh<=3 || r.w<=4)return;
            std::string text=str;int fs=std::max(4,std::min(hh,th));
            while(text.size()>1&&stroke_text_width(text,fs)>r.w-4)text.pop_back();
            stroke_text(s,r.x+3,y,text,color,fs);
        };
        label(e.number,numbered?r.y+2:r.y+std::max(0,(title_h-th)/2),title_h-1,title_fg);
        if(numbered){
            const int bands=t.external_playback()?3:6;
            for(int p=0;p<bands;++p)s.fill_rect(r.x+1,r.y+title_h+(r.h-title_h)*p/bands,r.w-2,1,0x373737);
            if(!t.external_playback()){
                const int y=r.y+title_h+(r.h-title_h)/2;
                s.fill_rect(r.x+r.w*2/5,y,1,r.y+r.h-y-1,0x373737);
            }
        }else for(int p:{2,4,6})s.fill_rect(r.x+1,r.y+r.h*p/8,r.w-2,1,0x343434);
        label(e.label,r.y+title_h+2,r.h/4-3,t.text);
        label(e.cue,r.y+r.h/2+2,r.h/4-3,e.running?t.accent:t.text_dim);
        if(!e.native_button_only && e.label && *e.label){
            const int bar=std::clamp(e.level,0,100)*std::max(0,r.w-4)/100;
            s.fill_rect(r.x+2,r.y+3*r.h/4+2,bar,std::max(1,r.h/16),t.accent_dark);
        }
        return;
    }
    const int radius = std::min(4, std::min(r.w, r.h) / 2);
    s.rounded_rect(r.x, r.y, r.w, r.h, radius, 0x0A0A0A);
    s.rounded_frame(r.x, r.y, r.w, r.h, radius, e.running ? t.accent : t.accent_dark, 1);

    // The title band is its own zone: it opens the Assign Menu, so it has to be visibly separate
    // from the cue information below it.
    const int title_h = std::max(10, r.h / 5);
    s.fill_rect(r.x + 1, r.y + 1, r.w - 2, title_h - 1, title_bg);

    const std::string num = e.number != nullptr ? e.number : "";
    int num_h = std::min(13, title_h - 1);
    if (num_h < 8)
        num_h = 8;
    stroke_text(s, r.x + 3, r.y + (title_h - num_h) / 2, num, title_fg, num_h);

    const std::string label = e.label != nullptr ? e.label : "";
    if (!label.empty()) {
        int th = 11;
        while (th > 8 && stroke_text_width(label, th) > r.w - 6)
            --th;
        stroke_text(s, r.x + 3, r.y + title_h + 1, label, t.text_dim, th);
    }

    const std::string cue = e.cue != nullptr ? e.cue : "";
    if (!cue.empty()) {
        // The active cue is shown on a blue band, which is what the desk does: the cue number in
        // white on blue is the one thing you look at while a sequence runs.
        const int cue_y = r.y + title_h + 13;
        if (cue_y + 11 < r.y + r.h - 4) {
            s.fill_rect(r.x + 1, cue_y, r.w - 2, 11, t.title_blue);
            stroke_text(s, r.x + 3, cue_y + 1, cue, t.title_blue_text, 9);
        }
    }

    const int bar_h = std::max(4, r.h / 12);
    const int bar_y = r.y + r.h - bar_h - 2;
    s.fill_rect(r.x + 2, bar_y, r.w - 4, bar_h, 0x000000);
    const int lit = e.native_button_only?0:(r.w - 4) * std::max(0, std::min(100, e.level)) / 100;
    s.fill_rect(r.x + 2, bar_y, lit, bar_h, t.accent_dark);
}

} // namespace

// The attribute a knob addresses. These are the console's own group names; the earlier table used
// contractions like "DIM" and "P/T SPD" only because the stroke font had no lowercase, which is
// no longer true.
const char* Workspace::encoder_attribute(std::size_t attribute_group, std::size_t knob) {
    static const char* const names[8][4] = {
        {"Dimmer", "Dimmer 2", "Curve", "NonDim"},
        {"Pan", "Tilt", "P/T Speed", "Spin"},
        {"Gobo 1", "Gobo 2", "Rotate", "Index"},
        {"Red", "Green", "Blue", "White"},
        {"Zoom", "Focus", "Iris", "Frost"},
        {"Focus", "Zoom", "Auto", "Track"},
        {"Speed", "Rate", "Shape", "Random"},
        {"Blade", "Rotate", "Frost", "Prism"}};
    if (attribute_group >= 8 || knob >= 4)
        return "";
    return names[attribute_group][knob];
}

// Reads an encoder's value from the programmer.
//
// Three cases matter and each is handled honestly:
//   - no selection            -> value 0, not mixed. The knob does not invent a fixture.
//   - none of them have it    -> value 0. Substituting some other DMX channel would be a lie.
//   - they disagree            -> mixed = true, so the label shows "--" instead of one of them.
std::string Workspace::encoder_value_text(const EncoderView& view) {
    if (view.mixed)
        return "--";
    if(!view.value_text_override.empty())return view.value_text_override;
    return readout_text(view.readout, view.value);
}

Workspace::EncoderView Workspace::encoder_view(const Programmer& programmer,
                                               std::size_t attribute_group, std::size_t knob,
                                               int precision) {
    EncoderView view;
    view.attribute = encoder_attribute(attribute_group, knob);
    view.precision = precision;
    const std::string want = view.attribute;
    if (want.empty() || programmer.selection().empty())
        return view;

    int found = 0;
    int highest = 0;
    bool mixed = false;
    for (const int fixture : programmer.selection()) {
        double value = -1.0;
        // Dimmer is the fixture's intensity; the show may also carry it as an attribute. Either is
        // the programmer's own state, and the attribute entry wins when both exist because that is
        // the more specific one.
        if (want == "Dimmer") {
            const auto it = programmer.raw_values().find(fixture);
            if (it != programmer.raw_values().end())
                value = it->second;
            else {
                // A RELEASED level still prints. Measured on real grandMA2 onPC: the second Clear
                // leaves 37.0 visible in the cell while dimming it, so dropping the number entirely
                // would make this port look like it stepped further than the desk did. Released
                // values never reach DMX (they are not in raw_values), so this is display only.
                const auto rit = programmer.released_values().find(fixture);
                if (rit != programmer.released_values().end())
                    value = rit->second;
            }
        }
        const auto ait = programmer.attributes().find({fixture, want});
        if (ait != programmer.attributes().end())
            value = ait->second;
        else {
            // The programmer stores attribute names LOWERCASED ("red", not "Red" -- what
            // `At Red Full` writes). The encoder's label is the console's capitalised spelling, so a
            // case-sensitive lookup found nothing and every colour knob read zero. Matching on the
            // lowercased name is what makes the two agree instead of renaming one of them.
            std::string lower = want;
            for (char& ch : lower)
                ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            const auto lit = programmer.attributes().find({fixture, lower});
            if (lit != programmer.attributes().end())
                value = lit->second;
        }
        if (value < 0.0)
            continue;
        const int v = static_cast<int>(value * 255.0 / 100.0 + 0.5);
        if (found == 0) {
            highest = v;
        } else if (v != highest) {
            mixed = true;
            if (v > highest)
                highest = v;
        }
        ++found;
    }
    view.value = found > 0 ? highest : 0;
    view.mixed = mixed;
    return view;
}

void Workspace::executor_title_colours(ExecutorState state, std::uint32_t& bg,
                                      std::uint32_t& fg) {
    // Defaults are the NORMAL title: near-black with the theme's text colour. Every other state
    // overrides both, so no state ever renders as "normal but with a stray tint".
    bg = 0x0A0A0A;
    fg = 0xEDEDED;
    switch (state) {
    case ExecutorState::Selected:
        // The spec names this one: "Green — выбранный". Green must dominate the channel order, which
        // is what makes a grey "selected" title wrong even though it is also "not normal".
        bg = 0x1E5A22;
        fg = 0xCFFFD0;
        break;
    case ExecutorState::Pinned:
        // Orange, as documented for a fixed executor.
        bg = 0xB06000;
        fg = 0xFFF0D0;
        break;
    case ExecutorState::AssignOpen:
        bg = 0x8A1414;
        fg = 0xFFD5D5;
        break;
    case ExecutorState::EditorOpen:
        // Dark red, deliberately dimmer than AssignOpen so the two dialogs are distinguishable.
        bg = 0x4A0C0C;
        fg = 0xFFC0C0;
        break;
    case ExecutorState::Normal:
        break;
    }
}

void Workspace::render_numbered_executors(Surface& s,int w,int h,const Theme& t,
        const ExecutorView* cells,int fader_page,int button_page){
    if(!t.numbered_playback()||!cells)return;
    const auto host=user_band(w,h,t);
    const bool full=t.external_playback();
    for(int row=0;row<2;++row){
        const auto header=full?rel(host,0,row?612:0,1,18,1,789):
                          band_rect(host,row?.878:.7309,row?.024:.0201);
        s.rounded_rect(header.x,header.y,header.w,header.h,3,0x333333);
        s.rounded_frame(header.x,header.y,header.w,header.h,3,0x515151,1);
        const int lo=numbered_executor_number(t,15*row);
        const auto title=std::string(row?"Button ":"Fader ")+std::to_string((row?button_page:fader_page)+1)
                  +" ("+std::to_string(lo)+" .. "+std::to_string(lo+14)+")";
        const int font=std::max(5,std::min(13,header.h*3/5));
        if(header.w>10&&header.h>4)stroke_text_centered(s,header.x,header.y+(header.h-font)/2,header.w,title,0xC2C2C2,font);
        for(int n=0;n<15;++n){const auto i=static_cast<std::size_t>(15*row+n);
            draw_executor(s,numbered_executor_rect(w,h,t,i),t,cells[i]);
        }
    }
    if(!full)return;
    using P=ExternalExecutorPart;
    const auto key=[&](Rect q,const char* text,bool enabled){
        if(q.empty())return;
        const int rad=std::min(4,std::min(q.w,q.h)/2);
        s.rounded_rect(q.x,q.y,q.w,q.h,rad,0x000000);
        s.rounded_frame(q.x,q.y,q.w,q.h,rad,0x535353,1);
        int fs=std::max(6,std::min(13,q.w/5));
        while(fs>5&&stroke_text_width(text,fs)>q.w-4)--fs;
        stroke_text_centered(s,q.x,q.y+(q.h-fs)/2,q.w,text,enabled?0xB5B5B5:0x656565,fs);
    };
    for(std::size_t i=0;i<15;++i){
        for(auto p:{P::UpperKey1,P::UpperKey2,P::LowerKey})
            key(external_executor_rect(w,h,t,i,p),"Empty",false);
        const auto q=external_executor_rect(w,h,t,i,P::Track);
        if(!q.empty()){
            const bool assigned=cells[i].label&&*cells[i].label;
            const int thumb_h=std::max(4,q.h*66/232),half=thumb_h/2;
            const int travel=std::max(1,q.h-half-1);
            const int pos=std::clamp(cells[i].level,0,100);
            const int cy=q.y+travel-(assigned?travel*pos/100:0);
            const int tw=std::max(4,q.w/6),cx=q.x+q.w/2;
            // Each track and thumb has a true normalized model level. Empty
            // slots sit at zero irrespective of an unused bank fader default.
            s.rounded_frame(cx-tw/2,q.y,tw,travel+1,std::min(5,tw/2),0x565656,1);
            const int yy=std::clamp(cy-half,q.y,q.y+q.h-thumb_h);
            s.rounded_rect(q.x,yy,q.w,thumb_h,std::min(4,thumb_h/2),0x000000);
            s.rounded_frame(q.x,yy,q.w,thumb_h,std::min(4,thumb_h/2),0x616161,1);
            s.fill_rect(q.x+1,yy+half,q.w-2,std::max(1,thumb_h/24),0x8B8B8B);
        }
        const auto& button=cells[i+15];
        const bool assigned=button.label&&*button.label;
        key(external_executor_rect(w,h,t,i+15,P::ButtonKey),
            assigned&&button.button_label?button.button_label:"Empty",assigned);
    }
}

void Workspace::render_screen2_status(Surface& s,int w,int h,const Theme& t,
                  double selected_master,bool default_times){
    if(!t.encoder_screen())return;
    const auto host=user_band(w,h,t);
    const auto panel=[&](const Rect& q,std::uint32_t color=0x000000u,std::uint32_t border=0x535353u){
        if(!q.empty()){
            const int rad=std::min(5,std::min(q.w,q.h)/2);
            s.rounded_rect(q.x,q.y,q.w,q.h,rad,color);
            s.rounded_frame(q.x,q.y,q.w,q.h,rad,border,1);
        }
    };
    const auto text=[&](const Rect& q,const std::string& str,double pos,std::uint32_t color,int cap=13){
        int th=std::min({cap,std::max(4,q.h*3/5),std::max(4,q.w/3)});
        while(th>4&&stroke_text_width(str,th)>q.w-4)--th;
        if(!q.empty()&&stroke_text_width(str,th)<=q.w-2)
            stroke_text_centered(s,q.x,q.y+int(std::max(0,q.h-th)*pos),q.w,str,color,th);
    };
    const auto title=[&](Rect q,const char* name){
        text(q,name,.5,0x959595);
        s.fill_rect(q.x,q.y+q.h-1,q.w,1,0x5D5D5D);
    };
    const auto value_tile=[&](Rect q,const std::string& val){
        panel(q,0x004000,0x008800);text(q,val,.5,0x9CC49C,13);
    };
    auto segment=rel(host,6,862,286,91,1622,1111);
    panel(segment,0x1A1A1A,0x414141);
    s.gradient_rect(segment.x+2,segment.y+2,segment.w-4,std::max(1,segment.h*2/5-2),0x414141,0x343434);
    for(int p:{2,3,4})s.fill_rect(segment.x+1,segment.y+segment.h*p/5,std::max(0,segment.w-2),1,0x3B3B3B);
    auto master=screen2_rect(w,h,t,Screen2Control::SelectedMaster);
    panel(master);const int mtitle=std::max(9,master.h*24/100);
    title({master.x,master.y,master.w,mtitle},"Master");
    char value[32];std::snprintf(value,sizeof value,"%.1f %%",std::clamp(selected_master,0.,1.)*100.0);
    const int value_h=std::max(8,master.h*29/100);
    value_tile({master.x+3,master.y+master.h-value_h-2,master.w-6,value_h},value);
    const auto xf=rel(host,155,957,137,148,1622,1111);panel(xf);
    const auto xfl=screen2_rect(w,h,t,Screen2Control::XFade);
    const int xftitle=std::max(9,xf.h*24/100);
    title({xf.x,xf.y,xf.w,xftitle},"XFade");
    value_tile({xfl.x+3,xfl.y+xfl.h-value_h-2,xfl.w-6,value_h},default_times?"0.0 %":"--");
    for(auto c:{Screen2Control::Select,Screen2Control::GoBack,Screen2Control::Go}){
        auto q=screen2_rect(w,h,t,c);s.frame_rect(q.x,q.y,q.w,q.h,0x525252);
        text(q,c==Screen2Control::Select?"Select":(c==Screen2Control::GoBack?"GoBack":"Go"),.5,0x959595);
    }
    for(auto c:{Screen2Control::ProgramTime,Screen2Control::ExecTime}){
        const auto q=screen2_rect(w,h,t,c);panel(q,0x000000,0x888888);
        const int head=std::max(9,q.h*15/100),middle=q.y+q.h*57/100;
        title({q.x,q.y,q.w,head},c==Screen2Control::ProgramTime?"Program Time":"Exec Time");
        const int split=q.x+q.w/2;
        s.fill_rect(split,q.y+head,1,q.h-head,0x888888);
        s.fill_rect(split,middle,q.x+q.w-split,1,0x888888);
        const auto right=Rect{split+2,q.y+head,q.x+q.w-split-3,middle-q.y-head};
        const auto lower=Rect{split+2,middle,q.x+q.w-split-3,q.y+q.h-middle};
        text(right,"Manual",.37,0x8B8B8B,11);text(right,"XFade",.59,0x8B8B8B,11);
        text(lower,"Set",.34,0x959595,12);text(lower,"Time",.58,0x959595,12);
        const int marker=std::max(2,q.w/10);
        s.fill_rect(q.x+q.w-marker-5,q.y+head+1,marker,marker,0x7F7F7F);
        s.fill_rect(q.x+q.w-marker-5,middle+1,marker,marker,0x7F7F7F);
        value_tile({q.x+3,q.y+q.h-value_h-2,split-q.x-7,value_h},default_times?"0.0 s":"--");
    }
}
void Workspace::render(Surface& s, int width, int height, const Theme& t, std::size_t active_tab,
                       std::size_t active_layer, const EncoderView* encoders,
                       std::size_t encoder_count, const std::string& command_text,
                       const std::string& response, bool response_ok,
                       const ExecutorView* executors, std::size_t exec_count,
                       const char* const* window_titles, std::size_t window_count,
                       std::size_t focused_window, const Rect* window_frames, bool show_layers,const char* command_prompt, bool attribute_context, bool offline_status,std::size_t command_caret) {
    // A window draws at its own frame when one was supplied, so a window the user dragged stays
    // where it was put. With no frames the even grid is used, which keeps every existing offscreen
    // screenshot byte-identical.
    const auto frame_of = [&](std::size_t i) -> Rect {
        if (window_frames != nullptr && !window_frames[i].empty())
            return window_frames[i];
        const Rect t_ = window_title_rect(width, height, t, i, window_count);
        if (t_.empty())
            return Rect{};
        const Rect area = window_area_rect(width, height, t);
        return Rect{t_.x, area.y, t_.w, area.y + area.h - area.y};
    };
    const Rect content = content_of(width, height, t);
    s.fill_rect(0, t.title_bar, content.w, content.h, t.background);

    // --- attribute tabs ---------------------------------------------------------------
    // FIX-16 residual: draw the lamp block the reference has to the left of the first tab. Without
    // it the 47px margin is just an empty gap, which looks like a layout bug rather than a feature.
    // Only the block is claimed -- the reference lamp's exact graphic/label is not copied.
    {
        const Rect first = tab_rect(width, height, t, 0);
        const int lamp_w = (!t.expanded_workspace&&t.reference_chrome) ? content.w*51/1114 : (first.x-content.x-2);
        if (lamp_w>8 && !t.expanded_workspace && (first.h>8 || t.reference_chrome)) {
            // Observed in evidence/host-onpc.png: the left indicator is a small rounded
            // golden lamp, not a hollow horizontal button. This is a geometric rendering
            // of that appearance, not an added clickable control or vendor bitmap.
            const int d = t.reference_chrome ? std::max(3,std::min(content.w*33/1114,content.h*33/1111)) :
                                     std::max(4,std::min(lamp_w-6,first.h*3/5));
            const float radius = static_cast<float>(d) / 2.0f;
            const float cx = static_cast<float>(content.x) + static_cast<float>(lamp_w) / 2.0f;
            const float cy = t.reference_chrome ? static_cast<float>(content.y+content.h*25/1111) :
                                     static_cast<float>(first.y)+static_cast<float>(first.h)/2.0f;
            for (int step = 10; step >= 1; --step) {
                const float f = static_cast<float>(step) / 10.0f;
                s.disc(cx, cy, radius * f, blend(0x584000, t.trackball, 255 - step * 19));
            }
            s.disc(cx - radius * 0.23f, cy - radius * 0.28f, radius * 0.27f,
                   blend(t.trackball, 0xFFFFFF, 160));
        }
    }
    for (std::size_t i = 0; i < kTabCount; ++i)
        draw_tab(s, tab_rect(width, height, t, i), t, kTabs[i], i == active_tab,
                 static_cast<int>(i) + 1);

    // --- the attribute bar: group name, then the buttons ------------------------------
    // Layer Control Off removes this row entirely (measured on the desk: On->Off drops the lower
    // row and the table gains the space).
    const Rect bar = attribute_bar_rect(width, height, t);
    if (show_layers && !bar.empty()) {
        // The group name takes a fixed share on the left, then the eight buttons divide the rest --
        // now taken from layer_name_rect()/layer_rect() rather than recomputed here, so the painted
        // button and the clickable button are the same rectangle by construction.
        const Rect name_cell = layer_name_rect(width, height, t);
        draw_bar_button(s,name_cell,t,attribute_context&&active_tab<kTabCount?kTabs[active_tab]:"",false,
                        true);
        for (std::size_t i = 0; i < kLayerCount; ++i) {
            const bool on = i==active_layer || (t.reference_chrome && active_layer==0 && i==2);
            draw_bar_button(s, layer_rect(width, height, t, i), t, kAttributeBar[i + 1], on, false);
        }
    } else if(active_tab==3) {
        draw_bar_button(s, layer_rect(width,height,t,7),t,"Special Dialog",false,false);
    }

    // --- encoders ---------------------------------------------------------------------
    for (std::size_t i = 0; i < kEncoderCount; ++i) {
        const EncoderView view = i < encoder_count ? encoders[i] : EncoderView{};
        draw_encoder_label(s, encoder_label_rect(width, height, t, i),
                           encoder_precision_rect(width,height,t,i),t,attribute_context?view.attribute:"",
                           attribute_context?encoder_value_text(view):"",view.precision,view.mixed);
        draw_encoder(s, encoder_rect(width, height, t, i), t, view.value, view.precision > 0);
    }

    // --- working windows --------------------------------------------------------------
    // Dots mark intersections, not cell contents: 9x3 on Command; 15x7
    // on the measured numbered screens. Window frames cover the dots normally.
    if(t.workspace_screen>=1&&t.workspace_screen<=6&&!t.external_playback()){
        const auto area=window_area_rect(width,height,t);
        const int cols=t.external_screen()?15:(t.expanded_workspace?16:10);
        const int rows=t.external_screen()?10:(t.expanded_workspace?8:4);
        if(!area.empty())for(int y=1;y<rows;++y)for(int x=1;x<cols;++x){
            int px=area.x+(area.w*x+cols/2)/cols,py=area.y+(area.h*y+rows/2)/rows;
            if(area.w/cols>=50){
                const int v=std::clamp(area.w/cols,50,100);
                const auto edge=blend(t.background,0x939393,v*2);
                s.fill_rect(px-1,py,3,1,edge);s.fill_rect(px,py-1,1,3,edge);
                const auto corner=blend(t.background,0x939393,v);
                s.put(px-1,py-1,corner);s.put(px-1,py+1,corner);
                s.put(px+1,py-1,corner);s.put(px+1,py+1,corner);
            }
            s.fill_rect(px,py,1,1,0x8A8A8A);
        }
    }
    for (std::size_t i = 0; !t.external_playback()&&i < window_count; ++i) {
        const Rect f = frame_of(i);
        if (f.empty())
            continue;
        const int th = window_frames?std::min(18,f.h):std::max(12,std::min(24,f.h/12));
        draw_window_title(s, Rect{f.x, f.y, f.w, th}, t,
                          window_titles != nullptr ? window_titles[i] : "", i == focused_window);
        // The body is filled dark here; render_window() paints the contents over it.
        const Rect body{f.x, f.y + th + 1, f.w, f.h - th - 1};
        if (!body.empty()) {
            s.fill_rect(body.x, body.y, body.w, body.h, t.well);
            s.frame_rect(body.x, body.y, body.w, body.h, t.frame);
        }
    }

    // --- the command line -------------------------------------------------------------
    const Rect cmd = command_rect(width, height, t);
    if (!cmd.empty()) {
        if(t.reference_chrome)s.gradient_rect(cmd.x,cmd.y,cmd.w,cmd.h,0x015049,0x006159);
        else s.fill_rect(cmd.x, cmd.y, cmd.w, cmd.h, t.command_teal);
        s.frame_rect(cmd.x, cmd.y, cmd.w, cmd.h, t.accent_dark);

        const int dot=std::max(3,t.reference_chrome?cmd.h*79/100:std::max(8,std::min(14,cmd.h-12)));
        const float cx=static_cast<float>(cmd.x+4+dot/2),cy=static_cast<float>(cmd.y+cmd.h/2);
        if(t.reference_chrome){
            for(int step=10;step>=1;--step){const float f=float(step)/10.f;
                s.disc(cx,cy,dot*.5f*f,blend(0x655000,0xFFDA26,255-step*20));}
            s.disc(cx-dot*.12f,cy-dot*.14f,dot*.13f,0xFFE04A);
        }else s.disc(cx,cy,dot*.5f,t.accent);

        // The prompt, then the typed command. The text is fitted, never clipped: a command line
        // that loses characters is worse than one that shrinks them.
        const std::string prompt = command_prompt;
        int th = std::max(11, std::min(Theme::kKeyTextH, cmd.h - 8));
        const int prompt_w = stroke_text_width(prompt, th);
        int x = cmd.x + dot + 8;
        // FIX-25: the reference prompt is GREY on the teal face, not bright cyan. The cyan
        // was the typed text's colour leaking onto the prompt, which made the two
        // indistinguishable at a glance.
        stroke_text(s, x, cmd.y + (cmd.h - th) / 2, prompt, t.text_dim, th);
        x += prompt_w;

        const Rect plus=command_status_plus_rect(width,height,t);
        const int plus_w=plus.w;
        const int avail = cmd.x + cmd.w - plus_w - 6 - x;
        std::string shown = command_text;
        while (th > 9 && stroke_text_width(shown, th) > avail)
            --th;
        // Keep the shared cursor visible even when the editor has moved away
        // from the tail. The floating command overlay reads the same byte index.
        const auto cursor=std::min(command_caret,command_text.size());
        std::size_t shown_start=0;
        while (shown.size() > 1 && stroke_text_width(shown, th) > avail) {
            if(shown_start<cursor){shown.erase(shown.begin());++shown_start;}
            else shown.pop_back();
        }
        stroke_text(s, x, cmd.y + (cmd.h - th) / 2, shown, t.text, th);

        // The cursor and rendered right edge are distinct while editing.
        const int caret_x = x + stroke_text_width(shown.substr(0,std::min(cursor-shown_start,shown.size())), th) + 1;
        const int text_end_x=x+stroke_text_width(shown,th)+1;
        if (caret_x < cmd.x + cmd.w - plus_w - 2)
            s.fill_rect(caret_x, cmd.y + 4, 2, cmd.h - 8,t.reference_chrome?t.accent:t.text);

        // Status on the right, then the '+' button at the very edge.
        //
        // FIX-25: this used to be `if (rx > caret_x + 6) draw(...)`. A response wider than the
        // space left of the caret -- which is EVERY long refusal, and refusals are the text that
        // matters most -- was simply not drawn. No truncation mark, no ellipsis: the message
        // vanished, so a user who typed an unsupported command saw nothing at all. The inline slot
        // is kept for short status, and anything that does not fit is wrapped into a reserved
        // response band above the command row, where its whole text stays readable.
        const std::uint32_t resp_colour = response_ok ? t.ok : t.warn;
        constexpr int kRespH = 11;
        bool drew_inline = false;
        if (!response.empty()) {
            const int rw = stroke_text_width(response, kRespH);
            const int rx = cmd.x + cmd.w - plus_w - 8 - rw;
            if (rx > text_end_x + 6) {
                stroke_text(s, rx, cmd.y + (cmd.h - kRespH) / 2, response, resp_colour, kRespH);
                drew_inline = true;
            }
        }
        if (!response.empty() && !drew_inline) {
            // Wrap into the band above the command line. It is claimed from the workspace area,
            // not painted over a window: geometry stays positive and contained.
            const int avail_w = cmd.w - 12;
            std::vector<std::string> lines;
            std::string current_line;
            for (std::size_t ci = 0; ci < response.size(); ++ci) {
                const char c = response[ci];
                std::string candidate = current_line + c;
                if (stroke_text_width(candidate, kRespH) > avail_w && !current_line.empty()) {
                    lines.push_back(current_line);
                    current_line = std::string(1, c);
                } else {
                    current_line = candidate;
                }
            }
            if (!current_line.empty())
                lines.push_back(current_line);
            // Keep the most recent lines that fit in the band; older ones are counted, not
            // silently dropped -- the user is told how many lines are above the fold.
            int max_lines = std::max(1, (cmd.y - content.y) / (kRespH + 2));
            std::size_t first = 0;
            std::size_t hidden = 0;
            if (lines.size() > static_cast<std::size_t>(max_lines)) {
                hidden = lines.size() - static_cast<std::size_t>(max_lines);
                first = hidden;
            }
            int ry = cmd.y - 3 - static_cast<int>(lines.size() - first) * (kRespH + 2);
            if (ry < content.y)
                ry = content.y;
            const Rect band{cmd.x, ry, cmd.w, cmd.y - ry};
            if (!band.empty()) {
                s.fill_rect(band.x, band.y, band.w, band.h, t.background);
                s.frame_rect(band.x, band.y, band.w, band.h, resp_colour);
            }
            if (hidden > 0) {
                const std::string more = "+" + std::to_string(hidden) + " more";
                stroke_text(s, cmd.x + 3, ry + 1, more, t.text_dim, kRespH - 1);
                ry += kRespH + 2;
            }
            for (std::size_t li = first; li < lines.size(); ++li) {
                if (ry + kRespH > cmd.y)
                    break;
                stroke_text(s, cmd.x + 3, ry + 1, lines[li], resp_colour, kRespH);
                ry += kRespH + 2;
            }
        }
        // A red disconnected symbol only when no output or incoming monitor
        // is configured; do not imply a failed device when the rig is live.
        if(t.reference_chrome&&offline_status&&response.empty()&&command_text.empty()){
            int u=std::max(1,cmd.h/14),cx=cmd.x+cmd.w-plus_w-11*u,cy=cmd.y+cmd.h/2;
            if(cx>caret_x+7*u){
                s.thick_line(cx-5*u,cy+u,cx-3*u,cy-u,u*1.f,0xD43B32);
                s.thick_line(cx-2*u,cy+u,cx,cy-u,u*1.f,0xD43B32);
                s.thick_line(cx-5*u,cy-2*u,cx,cy+3*u,u*1.f,0xD43B32);
                s.thick_line(cx+3*u,cy-u,cx+5*u,cy+2*u,u*1.f,0xD43B32);
                s.thick_line(cx+6*u,cy+u,cx+8*u,cy-u,u*1.f,0xD43B32);
            }
        }

        s.rounded_rect(plus.x, plus.y, plus.w, plus.h, 4, t.key_face);
        s.rounded_frame(plus.x, plus.y, plus.w, plus.h, 4, t.accent_dark, 1);
        // Shared rectangle: the adapter can route the actual plus click or
        // visibly refuse a control whose native behavior is not verified.
        int plus_h = std::max(10, plus.h - 2);
        while (plus_h > 9 && stroke_text_width("+", plus_h) > plus.w - 2)
            --plus_h;
        stroke_text_centered(s, plus.x, plus.y + (plus.h - plus_h) / 2, plus.w, "+", t.accent,
                             plus_h);
    }

    // --- executor cells ---------------------------------------------------------------
    for (std::size_t i = 0; i < kExecutorCells; ++i) {
        ExecutorView view;
        if (i < exec_count)
            view = executors[i];
        draw_executor(s, executor_cell_rect(width, height, t, i), t, view);
    }

    // --- the centre separator between the two banks (FIX-23) --------------------------
    {
        const Rect band = exec_band(width, height, t);
        const int sep=band.empty()?0:(t.reference_chrome?std::max(5,band.w*35/1114):executor_separator_w(band.w));
        if (sep > 0) {
            const int sx = band.x + band.w / 2 - sep / 2;
            s.fill_rect(sx, band.y + 1, sep, band.h - 2, 0x000000);
            if(t.reference_chrome){
              const auto text="Button "+std::to_string(t.button_page_number);
              // Rotate the rendered glyphs, do not rotate the entire surface.
              int fs=std::max(5,std::min(13,sep-2));int tw=stroke_text_width(text,fs);
              if(tw>0 && tw<band.h-2){
                Surface label(tw+2,fs+3);label.clear(0);stroke_text(label,1,1,text,t.text_dim,fs);
                for(int yy=0;yy<label.height();++yy)for(int xx=0;xx<label.width();++xx)
                  if(auto v=label.data()[static_cast<std::size_t>(yy*label.width()+xx)];v)
                    s.fill_rect(sx+(sep-label.height())/2+yy,band.y+(band.h+tw)/2-xx,1,1,v);
              }
            }else s.fill_rect(sx+sep/2,band.y+1,1,band.h-2,t.accent_dark);
        }
    }

    // --- executor keys ----------------------------------------------------------------
    // FIX-24: one wide assignment button per executor, as the reference draws them. The label is
    // the executor's ASSIGNED FUNCTION when it has one and "Empty" when it does not -- an empty
    // button that read "Go" would claim a cue is ready to start when nothing is assigned.
    for (std::size_t i = 0; i < kExecutorCells; ++i) {
        const Rect r = executor_key_rect(width, height, t, i, 0);
        if (r.empty())
            continue;
        ExecutorView view;
        if (i < exec_count)
            view = executors[i];
        const std::string assigned = view.button_label != nullptr ? view.button_label : "";
        const bool live = !assigned.empty();
        const std::string text = live ? assigned : "Empty";
        const int radius = std::min(3, std::min(r.w, r.h) / 2);
        s.rounded_rect(r.x, r.y, r.w, r.h, radius, t.key_face);
        // A quiet outline for an unassigned cell: the old accent frame made all twenty look active.
        s.rounded_frame(r.x, r.y, r.w, r.h, radius, live ? t.accent_dark : t.frame, 1);
        int th = std::max(8, std::min(12, r.h - 2));
        while (th > 7 && stroke_text_width(text, th) > r.w - 4)
            --th;
        stroke_text_centered(s, r.x, r.y + (r.h - th) / 2, r.w, text,
                             live ? t.key_text : t.text_dim, th);
        // The inset assignment mark: a small filled pip in the corner of an assigned button.
        if (live) {
            const int pip = std::max(2, std::min(4, r.h / 4));
            s.fill_rect(r.x + 2, r.y + 2, pip, pip, t.accent);
        }
    }
}
void switch_screen_view(SessionState& session, SessionState::ScreenView to) {
  using SV = SessionState::ScreenView;
  auto idx = [](SV v) { return static_cast<std::size_t>(v); };
  const std::size_t n = SessionState::kScreenViewCount;
  if (idx(to) >= n)
    return;
  if (!session.view_windows_ready) {
    // Seed independent working layouts; factory starts empty on every internal screen.
    for (std::size_t v = 0; v < n; ++v) {
      session.view_windows[v].fill(SessionState::WindowType::Empty);
      session.view_focus[v] = SessionState::kNoWindow;
      session.screen_pool_kinds[v].fill(PoolKind::Preset);
      session.screen_pool_grids[v]={};session.screen_native_types[v]={};session.screen_native_data[v]={};session.screen_native_data_verified[v]={};session.screen_native_geometry[v]={};session.screen_sequence_windows[v]={};session.screen_info_windows[v]={};session.screen_monitor_windows[v]={};session.screen_layout_pools[v]={};session.screen_layout_windows[v]={};session.screen_color_windows[v]={};session.screen_system_windows[v]={};session.screen_stage5_windows[v]={};session.screen_stage6_windows[v]={};
    }
    session.view_windows[idx(session.screen_view)] = session.windows;
    session.view_focus[idx(session.screen_view)] = session.focus_window;
    session.screen_pool_kinds[idx(session.screen_view)]=session.window_pool_kind;
    session.screen_pool_grids[idx(session.screen_view)]=session.window_pool_grids;
    session.screen_native_types[idx(session.screen_view)]=session.window_native_types;session.screen_native_data[idx(session.screen_view)]=session.window_native_data;session.screen_native_data_verified[idx(session.screen_view)]=session.window_native_data_verified;session.screen_native_geometry[idx(session.screen_view)]=session.window_native_geometry;
    session.screen_sequence_windows[idx(session.screen_view)]=session.sequence_windows;
    session.screen_info_windows[idx(session.screen_view)]=session.info_windows;session.screen_monitor_windows[idx(session.screen_view)]=session.monitor_windows;session.screen_layout_pools[idx(session.screen_view)]=session.layout_pools;session.screen_layout_windows[idx(session.screen_view)]=session.layout_windows;session.screen_color_windows[idx(session.screen_view)]=session.color_windows;session.screen_system_windows[idx(session.screen_view)]=session.system_windows;session.screen_stage5_windows[idx(session.screen_view)]=session.stage5_windows;session.screen_stage6_windows[idx(session.screen_view)]=session.stage6_windows;
    session.screen_sheet_options[idx(session.screen_view)]=session.sheet_options;
    session.screen_stage_settings[idx(session.screen_view)]=session.stage_settings();
    session.view_windows_ready = true;
  }
  if (session.screen_view == to) return; // a repeated screen key must not restore stale state
  {
    // Save where we are leaving.
    const std::size_t from = idx(session.screen_view);
    if (from < n) {
      session.view_windows[from] = session.windows;
      session.view_focus[from] = session.focus_window;
      session.screen_pool_kinds[from]=session.window_pool_kind;
      session.screen_pool_grids[from]=session.window_pool_grids;
      session.screen_native_types[from]=session.window_native_types;session.screen_native_data[from]=session.window_native_data;session.screen_native_data_verified[from]=session.window_native_data_verified;session.screen_native_geometry[from]=session.window_native_geometry;
      for(auto& d:session.sequence_windows){d.editing.reset();d.edit_buffer.clear();}
      session.screen_sequence_windows[from]=session.sequence_windows;
      for(auto& d:session.info_windows){info_blur_editor(d);d.link_menu_open=false;}
      session.screen_info_windows[from]=session.info_windows;
      for(auto& d:session.monitor_windows)if(d.editor!=MonitorEditor::Closed||d.options_open||d.chooser_open){const auto scroll=d.scroll;monitor_cancel_transient(d);d.scroll=scroll;}
      session.screen_monitor_windows[from]=session.monitor_windows;
      for(auto& d:session.layout_pools)d.cancel_transient();
      for(auto& d:session.layout_windows)d.cancel_transient();
      for(auto& d:session.color_windows)color_picker_window_cancel_transient(d);
      session.screen_layout_pools[from]=session.layout_pools;session.screen_layout_windows[from]=session.layout_windows;session.screen_color_windows[from]=session.color_windows;
      for(auto& state:session.system_windows)state.open_filter=-1;
      session.screen_system_windows[from]=session.system_windows;
      for(auto& state:session.stage5_windows)state.cancel_transient();
      session.screen_stage5_windows[from]=session.stage5_windows;
      for(auto& state:session.stage6_windows)state.cancel_transient();
      session.screen_stage6_windows[from]=session.stage6_windows;
      session.screen_sheet_options[from]=session.sheet_options;
      session.screen_stage_settings[from]=session.stage_settings();
    }
  }
  session.basic_window_menu_open=false;
  session.sheet_options_window=SessionState::kNoWindow;
  session.screen_view = to;
  // Restore where we are going.
  session.windows = session.view_windows[idx(to)];
  session.focus_window = session.view_focus[idx(to)];
  session.window_pool_kind=session.screen_pool_kinds[idx(to)];
  session.window_pool_grids=session.screen_pool_grids[idx(to)];
  session.window_native_types=session.screen_native_types[idx(to)];session.window_native_data=session.screen_native_data[idx(to)];session.window_native_data_verified=session.screen_native_data_verified[idx(to)];session.window_native_geometry=session.screen_native_geometry[idx(to)];
  session.sequence_windows=session.screen_sequence_windows[idx(to)];
  session.info_windows=session.screen_info_windows[idx(to)];session.monitor_windows=session.screen_monitor_windows[idx(to)];session.layout_pools=session.screen_layout_pools[idx(to)];session.layout_windows=session.screen_layout_windows[idx(to)];session.color_windows=session.screen_color_windows[idx(to)];session.system_windows=session.screen_system_windows[idx(to)];session.stage5_windows=session.screen_stage5_windows[idx(to)];session.stage6_windows=session.screen_stage6_windows[idx(to)];
  session.sheet_options=session.screen_sheet_options[idx(to)];
  session.set_stage_settings(session.screen_stage_settings[idx(to)]);
  session.window_pool_scroll.fill(0);
  session.window_pool_selected.fill(-1);
}

} // namespace gma2port
