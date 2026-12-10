#include "gma2port/edit_fixture.hpp"

#include "gma2port/ui.hpp"

#include <algorithm>

namespace gma2port {

namespace {
const char* const kHeaderLabels[kEditFixtureHeaderCount] = {"Previous", "Next", "X"};
constexpr int kHeaderButtonW = 64;
constexpr int kHeaderButtonH = 16;
} // namespace

const char* edit_fixture_header_label(std::size_t index) {
    if (index >= kEditFixtureHeaderCount)
        return "";
    return kHeaderLabels[index];
}

EditFixtureHeaderRect edit_fixture_header_rect(int popup_x, int popup_y, int popup_w,
                                               std::size_t index) {
    EditFixtureHeaderRect out;
    if (index >= kEditFixtureHeaderCount)
        return out;
    const int avail = popup_w - 12;
    if (avail < kHeaderButtonW)
        return out; // does not fit: empty, so nothing can be drawn or pressed outside
    // Previous and Next sit at the LEFT (they walk the fixture list); the X is pushed RIGHT, as the
    // close control is on every dialog in this port.
    if (index == kEditFixtureHeaderCount - 1) {
        out.x = popup_x + popup_w - kHeaderButtonW - 4;
    } else {
        out.x = popup_x + 6 + static_cast<int>(index) * (kHeaderButtonW + 4);
    }
    out.y = popup_y + 22;
    out.w = kHeaderButtonW;
    out.h = kHeaderButtonH;
    return out;
}

int edit_fixture_header_at(int popup_x, int popup_y, int popup_w, int mx, int my) {
    for (std::size_t i = kEditFixtureHeaderCount; i-- > 0;) {
        const auto r = edit_fixture_header_rect(popup_x, popup_y, popup_w, i);
        if (r.w <= 0)
            continue;
        if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h)
            return static_cast<int>(i);
    }
    return -1;
}

EditFixtureModel edit_fixture_model(const SessionState& session, int fixture) {
    EditFixtureModel out;
    if (fixture <= 0 || session.console == nullptr)
        return out;
    // The patch table is REAL data: universe, address and footprint are what the show file carries.
    // They are read-only here because changing an address is a Patch operation, not a property edit.
    const auto& entries = session.console->patch().entries();
    const auto it = std::find_if(entries.begin(), entries.end(),
                                 [&](const PatchEntry& e) { return e.fixture == fixture; });
    if (it == entries.end())
        return out;
    out.modules.emplace_back("Address",
                             EditFixtureField{"U" + std::to_string(it->universe) + " A" +
                                                  std::to_string(it->address),
                                              false});
    out.modules.emplace_back("Footprint",
                             EditFixtureField{std::to_string(it->footprint) + " ch", false});
    // Attribute values come from the PROGRAMMER, which is the only place this port holds live
    // levels. A fixture with nothing staged has no attribute rows, and the dialog then shows an
    // empty bottom table instead of inventing zeros -- 0% is a real value and must not be faked.
    if (session.programmer != nullptr) {
        // Attribute values come from the PROGRAMMER, which is the only place this port holds live
        // levels. raw_values() is keyed by the patch's CHANNEL index (1-based, in patch order), so the
        // channel for this fixture's offset j is (this entry's start channel + j) -- and the patch
        // table ALREADY owns that mapping through channel_attribute_of(fixture, offset), which is what
        // the Channel Sheet uses. Guessing the mapping here would show another fixture's levels.
        for (int off = 0; off < static_cast<int>(it->footprint); ++off) {
            const std::string attr = session.console->patch().channel_attribute_of(fixture, off);
            if (attr.empty())
                continue; // this channel drives nothing the show names
            out.attributes.emplace_back(attr, EditFixtureField{"", false});
        }
    }
    return out;
}

} // namespace gma2port
