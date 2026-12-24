// Shared fixture catalog row geometry and command encoding. No guessing
// from display names: only the registry's canonical ID can select a type.
#pragma once
#include "gma2port/fixture_profile.hpp"
#include "gma2port/patch.hpp"
#include "gma2port/setup_bar.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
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

// A plain read-only inspection, never a conversion of natural/physical values
// into programmer values. All channel positions below are zero-based offsets.
inline std::string fixture_catalog_number(double value) {
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    return result.ec == std::errc{} ? std::string(buffer, result.ptr) : "unavailable";
}

inline std::vector<std::string> fixture_catalog_detail_rows(const FixtureProfile& profile) {
    std::vector<std::string> rows{
        fixture_catalog_label(profile),
        "ID: " + profile.name,
        "Read only - declared channel metadata, not a value mapping"
    };
    if (profile.imported)
        rows.push_back("Source: " + profile.source);
    const auto describe = [&](const FixtureChannelSemantics& semantics, const std::optional<std::uint32_t>& default_dmx) {
        const auto append_text = [&](const std::string& field, const std::string& value) {
            if (!value.empty())
                rows.push_back(field + ": " + value);
        };
        if (default_dmx)
            rows.push_back("  Default raw DMX: " + std::to_string(*default_dmx));
        append_text("  Feature", semantics.feature);
        append_text("  Preset", semantics.preset);
        for (const auto& function : semantics.functions) {
            const auto prefix = "  Function #" + std::to_string(function.index);
            rows.push_back(prefix + (function.name.empty() ? "" : ": " + function.name));
            append_text("    Attribute", function.attribute);
            append_text("    Subattribute", function.subattribute);
            append_text("    Feature", function.feature);
            append_text("    Preset", function.preset);
            if (function.has_dmx)
                rows.push_back("    DMX24: " + std::to_string(function.min_dmx_24) + " .. " +
                               std::to_string(function.max_dmx_24));
            if (function.has_natural)
                rows.push_back("    Natural: " + fixture_catalog_number(function.natural_from) + " .. " +
                               fixture_catalog_number(function.natural_to));
            if (function.has_physical)
                rows.push_back("    Physical: " + fixture_catalog_number(function.physical_from) + " .. " +
                               fixture_catalog_number(function.physical_to));
            for (const auto& set : function.sets)
                rows.push_back("    Set #" + std::to_string(set.index) +
                               " | DMX raw " + std::to_string(set.from_dmx) + " .. " +
                               std::to_string(set.to_dmx) +
                               (set.name.empty() ? "" : " | " + set.name));
        }
    };
    if (profile.virtual_dimmer) {
        rows.push_back("Logical dimmer: virtual DIM (no physical DMX slot)");
        if (profile.imported) describe(profile.virtual_dimmer_semantics, profile.virtual_dimmer_default);
    }
    for (const auto& slot : profile.slots) {
        const int fine = slot.is_16bit ? (slot.fine_offset >= 0 ? slot.fine_offset :
                                                        static_cast<int>(slot.offset) + 1) : -1;
        rows.push_back("Slot: " + slot.name + " | coarse offset " + std::to_string(slot.offset) +
                       (fine >= 0 ? " | fine offset " + std::to_string(fine) : " | no fine") +
                       (slot.ultra_offset >= 0 ? " | ultra offset " + std::to_string(slot.ultra_offset) : ""));
        describe(slot.semantics, slot.default_dmx);
    }
    return rows;
}

inline std::vector<std::string> fixture_catalog_detail_rows(const std::string& profile_id) {
    if (const auto* profile = find_profile(profile_id))
        return fixture_catalog_detail_rows(*profile);
    return {"Selected profile is no longer available"};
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

// A candidate span uses a physical footprint, not a decoded-attribute count.
// Ignore the edited fixture itself, but never another fixture's reservation.
inline bool fixture_catalog_span_fits(const PatchTable& patch, int universe, int address,
                                      int width, int ignore_fixture = 0) {
    if (universe < 1 || universe > 65535 || width < 1 || width > 512 ||
        address < 1 || address > 513 - width)
        return false;
    return std::none_of(patch.entries().begin(), patch.entries().end(),
        [&](const PatchEntry& entry) {
            return (ignore_fixture <= 0 || entry.fixture != ignore_fixture) && entry.universe == universe &&
                   address < entry.address + entry.footprint &&
                   entry.address < address + width;
        });
}

// First free span is only a suggestion; Console validates the explicit
// command on Please. Existing imported fixtures can reserve more than known
// slots, so a same-type edit must retain their entire physical footprint.
inline int fixture_catalog_first_address(const PatchTable& patch, int universe, int width,
                                         int ignore_fixture = 0) {
    if (universe < 1 || width < 1 || width > 512)
        return 0;
    for (int address = 1; address <= 513 - width; ++address)
        if (fixture_catalog_span_fits(patch, universe, address, width, ignore_fixture))
            return address;
    return 0;
}

struct FixtureCatalogPatchPlan {
    int universe = 0;
    int address = 0; // zero means no compatible span
    int footprint = 0;
    bool same_type = false;
    int previous_address = 0;
    int previous_footprint = 0;
};

inline FixtureCatalogPatchPlan fixture_catalog_patch_plan(const PatchTable& patch, int fixture,
                                                           int requested_universe,
                                                           const FixtureProfile& profile) {
    FixtureCatalogPatchPlan plan;
    plan.universe = requested_universe;
    plan.footprint = profile.footprint();
    if (const auto* previous = patch.find(fixture)) {
        plan.universe = previous->universe;
        plan.previous_address = previous->address;
        plan.previous_footprint = previous->footprint;
        plan.same_type = fixture_catalog_fold(patch.type_of(fixture)) ==
                         fixture_catalog_fold(profile.name);
        if (plan.same_type) {
            // Refuse inconsistent existing metadata rather than proposing a
            // resize on what the operator intended as an identity/no-op edit.
            if (previous->footprint < profile.footprint())
                return plan;
            plan.footprint = previous->footprint;
        }
        if (fixture_catalog_span_fits(patch, plan.universe, previous->address,
                                      plan.footprint, fixture))
            plan.address = previous->address;
        else if (!plan.same_type)
            plan.address = fixture_catalog_first_address(patch, plan.universe,
                                                         plan.footprint, fixture);
    } else {
        plan.address = fixture_catalog_first_address(patch, plan.universe, plan.footprint);
    }
    return plan;
}

inline std::string fixture_catalog_patch_command(int fixture, int universe, int address,
                                                  const FixtureProfile& profile,
                                                  int footprint = 0,
                                                  bool retain_type = false) {
    // Canonical XML IDs are encoded without quote/control characters. Refuse
    // other names that cannot be represented by the command tokenizer.
    if (!footprint)
        footprint = profile.footprint();
    if (fixture < 1 || universe < 1 || universe > 65535 ||
        footprint < 1 || footprint > 512 || address < 1 || address > 513 - footprint ||
        footprint < profile.footprint() ||
        (!profile.imported && !retain_type && footprint != profile.footprint()) ||
        profile.name.empty() ||
        profile.name.find_first_of("\"\r\n") != std::string::npos)
        return {};
    std::string line = "Patch Fixture " + std::to_string(fixture) + " At Universe " +
                       std::to_string(universe) + " Address " + std::to_string(address);
    if (profile.imported)
        line += " Footprint " + std::to_string(footprint);
    // Same canonical profile: omit the redundant type token, so a stored
    // spelling difference cannot accidentally be interpreted as replacement.
    if (!retain_type)
        line += " Type \"" + profile.name + "\"";
    return line;
}

} // namespace gma2port
