// The bridge between Surface and the stroke font.
//
// Surface declares stroke_text_line() so window code can draw real text without including the font
// header, and the font header itself includes Surface. Defining the two functions in their own
// translation unit is what breaks that cycle: the declaration lives in the class, the definition
// sees both headers.
#include "gma2port/font.hpp"
#include "gma2port/surface.hpp"

namespace gma2port {

int Surface::stroke_text_line(int x, int y, const std::string& s, std::uint32_t c, int height) {
    return stroke_text(*this, x, y, s, c, height);
}

int Surface::stroke_text_line_centered(int x, int y, int w, const std::string& s,
                                       std::uint32_t c, int height) {
    const int tw = stroke_text_width(s, height);
    return stroke_text(*this, x + (w - tw) / 2, y, s, c, height);
}

} // namespace gma2port
