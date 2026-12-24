// The bridge between Surface and the stroke font.
//
// Surface declares stroke_text_line() so window code can draw real text without including the font
// header, and the font header itself includes Surface. Defining the two functions in their own
// translation unit is what breaks that cycle: the declaration lives in the class, the definition
// sees both headers.
#include "gma2port/font.hpp"
#include "gma2port/surface.hpp"

#include <map>
#include <tuple>
#include <limits>

namespace gma2port {

namespace {
struct GlyphRaster {
    int w = 0, h = 0;
    std::vector<std::uint8_t> alpha;
};

GlyphRaster rasterize(const Glyph& glyph, int height, float stroke_scale) {
    GlyphRaster mask;
    if (glyph.strokes.empty() || height <= 0)
        return mask;
    const float em = static_cast<float>(height);
    const float advance = glyph.advance * em;
    const float radius = std::max(0.55f, em * stroke_scale * 0.5f);
    float xmin = std::numeric_limits<float>::max(), xmax = -xmin;
    float ymax = xmax;
    for (const auto& stroke : glyph.strokes)
        for (const auto& [x, y] : stroke.points) {
            xmin = std::min(xmin, x); xmax = std::max(xmax, x);
            ymax = std::max(ymax, y);
        }
    if (xmin > xmax)
        return mask;
    // The points are defined on a normalized glyph canvas, whereas advance already expresses
    // spacing in em units. The old x*advance*0.92 applied both scales and pinched narrow letters.
    // Fill each advance with actual ink, reserving room for strokes and letter spacing. A single
    // vertical stroke (I/l) stays centered, rather than expanding into a rectangle.
    const float margin = std::min(advance * 0.5f, radius + 0.50f);
    const float span = std::max(0.0f, advance - 2.0f * margin);
    auto x_at = [&](float x) {
        return xmax - xmin < 0.0001f ? advance * 0.5f
                                     : margin + span * (x - xmin) / (xmax - xmin);
    };
    mask.w = std::max(1, static_cast<int>(std::ceil(advance)));
    // Let descenders extend past the capital box as before, but keep the cap top inside its row.
    mask.h = std::max(1, static_cast<int>(std::ceil(em * ymax + radius + 0.5f)));
    mask.alpha.assign(static_cast<std::size_t>(mask.w) * static_cast<std::size_t>(mask.h), 0);
    const auto segment = [&](float ax, float ay, float bx, float by) {
        const float dx = bx - ax, dy = by - ay;
        const float len2 = dx * dx + dy * dy;
        const float bbox = radius + 0.5f;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min(ax, bx) - bbox)));
        const int x1 = std::min(mask.w - 1, static_cast<int>(std::ceil(std::max(ax, bx) + bbox)));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min(ay, by) - bbox)));
        const int y1 = std::min(mask.h - 1, static_cast<int>(std::ceil(std::max(ay, by) + bbox)));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float py = static_cast<float>(y) + 0.5f;
                const float along = len2 > 0.0f
                    ? std::clamp(((px - ax) * dx + (py - ay) * dy) / len2, 0.0f, 1.0f)
                    : 0.0f;
                const float ex = px - (ax + along * dx), ey = py - (ay + along * dy);
                const float coverage = std::clamp(bbox - std::sqrt(ex * ex + ey * ey), 0.0f, 1.0f);
                auto& a = mask.alpha[static_cast<std::size_t>(y) * static_cast<std::size_t>(mask.w) + static_cast<std::size_t>(x)];
                a = std::max(a, static_cast<std::uint8_t>(std::lround(coverage * 255.0f)));
            }
        }
    };
    for (const auto& stroke : glyph.strokes) {
        const std::size_t n = stroke.points.size();
        const std::size_t last = stroke.closed ? n : (n > 0 ? n - 1 : 0);
        for (std::size_t i = 0; i < last; ++i) {
            const auto& a = stroke.points[i];
            const auto& b = stroke.points[(i + 1) % n];
            segment(x_at(a.first), a.second * em, x_at(b.first), b.second * em);
        }
    }
    return mask;
}
} // namespace

int stroke_text(Surface& surface, int x, int y, const std::string& text,
                std::uint32_t colour, int height, float stroke_scale) {
    if (height <= 0)
        return 0;
    const auto& font = stroke_font();
    const float em = static_cast<float>(height);
    // Reuse coverage (not colours) for normal on-screen sizes. Each pixel is blended once,
    // so crossing polyline joints do not acquire a patch of brighter/darker ink. Large one-off
    // labels avoid growing the on-screen cache. Cache is per thread; the software renderer is
    // deterministic in the live or offscreen path.
    using Key = std::tuple<int, int, std::size_t>;
    static thread_local std::map<Key, GlyphRaster> cache;
    const int weight = static_cast<int>(std::lround(std::clamp(stroke_scale, 0.02f, 0.5f) * 1000.0f));
    const float actual_scale = static_cast<float>(weight) / 1000.0f;
    float cursor = 0.0f;
    for (const unsigned char ch : text) {
        const std::size_t index = ch < font.size() && (ch == ' ' || !font[ch].strokes.empty())
                                      ? ch : kFallbackGlyphIndex;
        const Glyph& glyph = font[index];
        GlyphRaster local;
        const GlyphRaster* mask;
        if (height <= 64 && cache.size() < 8192) {
            const Key key{height, weight, index};
            auto it = cache.find(key);
            if (it == cache.end())
                it = cache.emplace(key, rasterize(glyph, height, actual_scale)).first;
            mask = &it->second;
        } else {
            local = rasterize(glyph, height, actual_scale);
            mask = &local;
        }
        const int left = x + static_cast<int>(std::floor(cursor));
        for (int yy = 0; yy < mask->h; ++yy)
            for (int xx = 0; xx < mask->w; ++xx) {
                const auto a = mask->alpha[static_cast<std::size_t>(yy) * static_cast<std::size_t>(mask->w) + static_cast<std::size_t>(xx)];
                if (a)
                    surface.put_blended(left + xx, y + yy, colour, a);
            }
        cursor += glyph.advance * em;
    }
    return static_cast<int>(cursor);
}

int Surface::stroke_text_line(int x, int y, const std::string& s, std::uint32_t c, int height) {
    return stroke_text(*this, x, y, s, c, height);
}

int Surface::stroke_text_line_centered(int x, int y, int w, const std::string& s,
                                       std::uint32_t c, int height) {
    const int tw = stroke_text_width(s, height);
    return stroke_text(*this, x + (w - tw) / 2, y, s, c, height);
}

} // namespace gma2port
