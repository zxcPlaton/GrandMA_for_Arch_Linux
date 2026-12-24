// Shared fixture catalog row geometry and command encoding. No guessing
// from display names: only the registry's canonical ID can select a type.
#pragma once
#include "gma2port/fixture_profile.hpp"
#include "gma2port/patch.hpp"
#include "gma2port/setup_bar.hpp"
#include <algorithm>
#include <cctype>
#include <limits>
#include <string>
#include <vector>

namespace gma2port {

inline std::string fixture_catalog_label(const FixtureProfile& profile) {
    std::string label = profile.imported
        ? profile.manufacturer + " / " + profile.display_name + " / " + profile.mode
        : profile.name;
    return label + " [" + (profile.imported ? "XML, known " : "") +
           std::to_string(profile.footprint()) + " ch]";
}

inline std::string fixture_catalog_fold(std::string text) {
    for (char& ch : text)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return text;
}

inline std::vector<const FixtureProfile*> fixture_catalog_profiles(const std::string& query) {
    std::vector<const FixtureProfile*> rows;
    const auto needle = fixture_catalog_fold(query);
    for (const auto& profile : all_profiles()) {
        const auto haystack = fixture_catalog_fold(fixture_catalog_label(profile) + " " +
                                                    profile.name + " " + profile.source);
        if (needle.empty() || haystack.find(needle) != std::string::npos)
            rows.push_back(&profile);
    }
    return rows;
}

struct FixtureCatalogEntry {
    const FixtureProfile* profile = nullptr; // null: decoded native type, read-only
    std::string label;
};

inline std::vector<FixtureCatalogEntry> fixture_catalog_entries(
    const std::string& query, const std::vector<std::string>& show_types) {
    std::vector<FixtureCatalogEntry> rows;
    for (const auto* p : fixture_catalog_profiles(query))
        rows.push_back({p, fixture_catalog_label(*p)});
    const auto needle = fixture_catalog_fold(query);
    for (const auto& show_type : show_types)
        if (needle.empty() || fixture_catalog_fold(show_type).find(needle) != std::string::npos)
            rows.push_back({nullptr, "Show type (read only): " + show_type});
    return rows;
}

struct FixtureCatalogLayout {
    SetupBarRect back, filter, diagnostics, previous, next;
    int rows_x = 0, rows_y = 0, rows_w = 0, row_h = 16, visible = 0;
};

inline FixtureCatalogLayout fixture_catalog_layout(SetupBarRect content) {
    FixtureCatalogLayout l;
    const int left = content.x + 4, top = content.y + 3;
    const int right = content.x + content.w - 4;
    l.back = {left, top, std::min(106, std::max(0, content.w / 5)), 18};
    int cursor = right;
    const auto right_button = [&](int wanted) {
        const int room = std::max(0, cursor - (l.back.x + l.back.w + 3));
        const int width = std::min(wanted, room);
        cursor -= width;
        const SetupBarRect rect{cursor, top, width, 18};
        cursor -= width > 0 ? 3 : 0;
        return rect;
    };
    l.next = right_button(26);
    l.previous = right_button(26);
    l.diagnostics = right_button(102);
    const int filter_x = l.back.x + l.back.w + 3;
    l.filter = {filter_x, top, std::max(0, cursor - filter_x), 18};
    l.rows_x = left;
    l.rows_y = content.y + 43;
    l.rows_w = std::max(0, content.w - 8);
    l.visible = std::max(0, (content.y + content.h - l.rows_y - 4) / l.row_h);
    return l;
}

inline int fixture_catalog_row_at(const FixtureCatalogLayout& layout, int px, int py) {
    if (px < layout.rows_x || px >= layout.rows_x + layout.rows_w ||
        py < layout.rows_y || py >= layout.rows_y + layout.visible * layout.row_h)
        return -1;
    return (py - layout.rows_y) / layout.row_h;
}

inline int fixture_catalog_scroll(int scroll, int delta, std::size_t total, int visible) {
    const auto capped = std::min(total, static_cast<std::size_t>(std::numeric_limits<int>::max()));
    return std::clamp(scroll + delta, 0, std::max(0, static_cast<int>(capped) - visible));
}

// First free span is just a suggested address; the command is still explicit
// and is validated by Console on Please. Imported profiles describe known
// slots only: a larger user-specified physical footprint may be necessary.
inline int fixture_catalog_first_address(const PatchTable& patch, int universe, int width) {
    if (universe < 1 || width < 1 || width > 512)
        return 0;
    for (int address = 1; address <= 513 - width; ++address) {
        const bool overlaps = std::any_of(patch.entries().begin(), patch.entries().end(),
            [&](const PatchEntry& entry) {
                return entry.universe == universe && address < entry.address + entry.footprint &&
                       entry.address < address + width;
            });
        if (!overlaps)
            return address;
    }
    return 0;
}

inline std::string fixture_catalog_patch_command(int fixture, int universe, int address,
                                                  const FixtureProfile& profile) {
    // Canonical XML IDs are encoded without quote/control characters. Refuse
    // other names that cannot be represented by the command tokenizer.
    if (fixture < 1 || universe < 1 || address < 1 || profile.name.empty() ||
        profile.name.find_first_of("\"\r\n") != std::string::npos)
        return {};
    std::string line = "Patch Fixture " + std::to_string(fixture) + " At Universe " +
                       std::to_string(universe) + " Address " + std::to_string(address);
    if (profile.imported)
        line += " Footprint " + std::to_string(profile.footprint());
    return line + " Type \"" + profile.name + "\"";
}

} // namespace gma2port
