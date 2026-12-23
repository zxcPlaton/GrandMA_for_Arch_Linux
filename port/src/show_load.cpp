#include "gma2port/show_load.hpp"

#include "gma2/container.hpp"
#include "gma2/tree.hpp"
#include "gma2port/presets.hpp"

#include <cmath>
#include <cstring>
#include <functional>
#include <map>

namespace gma2port {

namespace {
// Cue numbers come from the show's own order inside the sequence. Store them as
// 1,2,3... because the reader recovers the cue NAME but not a stored cue number,
// and inventing a numbering that contradicts the file would be worse than using
// position, which is at least the order an operator sees in the browser.
int cue_number_of(const gma2::CueEntry& cue) {
    return static_cast<int>(cue.position);
}

FadeTiming timing_of(const gma2::CueEntry& cue) {
    FadeTiming t;
    // Only the proven slots, and only for a canonical part body. A longer body
    // means 0x2c..0x38 hold something else -- measured in theatre_demo_show, where
    // 198..228-byte parts hold garbage floats there. When the reader refuses, the
    // timing stays unset and the console uses its default fade, which is honest.
    if (cue.timing.recovered) {
        if (cue.timing.in_fade)
            t.fade = cue.timing.in_fade;
        if (cue.timing.in_delay)
            t.delay = cue.timing.in_delay;
    }
    return t;
}
} // namespace

std::size_t load_cues_into(Console& console, const ShowSummary& summary) {
    std::size_t installed = 0;
    // Show sequences are numbered by their order in the show, the same number the
    // executor bank is assigned by. Using anything else would make an executor point
    // at a sequence the console has never heard of.
    int sequence = 0;
    for (const auto& seq : summary.hierarchy) {
        ++sequence;
        // Decoded levels for this sequence. Two gates apply before anything reaches a
        // cue:
        //
        //   1. the individual cue must be trusted. The decoder marks a cue untrusted
        //      when two of its records resolve to one address -- writing both would let
        //      the later win silently. Trust is per cue, not per show, so one broken cue
        //      no longer darkens 314 good ones.
        //   2. the value must lie in 0..100. The percent flag is NOT the test: colour
        //      records carry percentages without that bit set. Measured in mean girls:
        //      COLORHSB1/2/3, COLORHSBO and COLORRGB* all arrive with the flag clear and
        //      values in 0..100, and the old `if (!level.percent) continue;` below threw
        //      all 4144 of them away -- so colour from the show never reached the wire.
        //      Pan/tilt angles are in degrees, typically negative, and are still refused
        //      by the range check instead of being clamped onto a channel.
        const auto seq_it = summary.levels.find(static_cast<std::size_t>(sequence));
        for (const auto& cue : seq.cues) {
            StoredCue stored;
            stored.sequence = sequence;
            stored.number = cue_number_of(cue);
            stored.timing = timing_of(cue);
            if (cue.name)
                stored.label = *cue.name;

            if (seq_it != summary.levels.end()) {
                const std::size_t position = cue.position;
                for (const auto& decoded : seq_it->second) {
                    if (decoded.cue_position != position)
                        continue;
                    if (!decoded.trusted)
                        break;
                    for (const auto& level : decoded.levels) {
                        // Range, not flag: see the note above. -270 (a wheel or spin angle)
                        // is refused here; 65.82 (a real COLORRGB2 level) is kept.
                        //
                        // NaN is refused EXPLICITLY. Measured: surpriz carries 198 NaN
                        // levels and for_my_deepseek 14. They happen to be dropped today
                        // only because every comparison against NaN is false, so
                        // `nan < 0 || nan > 100` is false and the check passes -- and the
                        // NaN would then be cast to a uint8 channel value. Stating the
                        // test keeps the behaviour from resting on a comparison quirk.
                        if (!std::isfinite(level.value))
                            continue;
                        if (level.value < 0.0f || level.value > 100.0f)
                            continue;
                        // The decoder reports a 1-based DMX address. Levels from a show
                        // file are addresses, not fixture numbers, so they belong in
                        // `channels`, the map that bypasses the patch. Storing them in
                        // `values` made every show cue play dark: the console looked up
                        // address 50 as fixture 50, the patch had no fixture 50, and an
                        // empty frame went out. Measured before this fix:
                        // theatre_demo_show, Go cue 2, universe 1 nonzero = 0.
                        stored.channels[static_cast<int>(level.address)] =
                            static_cast<double>(level.value);
                    }
                    break;
                }
            }

            // Levels are written as raw channel values because the show gives DMX
            // addresses, not fixture attributes. A cue with timing and no picture is
            // still what gets stored when the show carried no levels for it.
            console.put_cue(stored);
            ++installed;
        }
    }
    return installed;
}

namespace {
constexpr std::uint32_t kFixtureClass = 45;
constexpr std::uint32_t kSubfixtureClass = 46;
constexpr std::uint32_t kChannelClass = 47;
constexpr std::uint32_t kChannelAttributeIndex = 36;
constexpr std::uint32_t kSubfixtureAddress = 32;
constexpr std::uint32_t kChannelAddress = 28;

std::uint32_t word_at(const std::vector<std::byte>& bytes, std::size_t at) {
    std::uint32_t v = 0;
    if (at + 4 <= bytes.size())
        std::memcpy(&v, bytes.data() + at, 4);
    return v;
}

bool is_dimmer_attribute(const std::string& name) {
    return name == "DIM" || name == "DIM2" || name == "DIMMER" || name == "INTENSITY";
}
} // namespace

std::size_t load_presets_into(Programmer& programmer, const ShowSummary& summary,
                              const PatchTable& patch) {
    if (summary.file.empty() || summary.file == "demo show")
        return 0;
    const auto container = gma2::read_container(summary.file);
    if (container.bytes.empty())
        return 0;
    const auto tree = gma2::build_tree(container);

    // Channel id -> (fixture number, attribute name). Same DFS ordering as the cue level decoder:
    // each class-47 channel in the tree walk is one id. Fixture number comes from the patch entry
    // sharing the fixture's start address, exactly like load_channel_attributes.
    std::map<std::uint32_t, std::pair<int, std::string>> channel_map;
    std::uint32_t next_channel_id = 0;
    std::function<void(const gma2::TreeNode&)> index_fixture = [&](const gma2::TreeNode& n) {
        if (n.record.class_id == kFixtureClass) {
            // Fixture identity comes from the patch, exactly like load_patch_from: the address is
            // the LOWEST channel address (+28, stored 0-based) in the fixture, never the subfixture
            // +32 word (measured: that carries the fixture number 177, not a DMX address) and never
            // the first channel the tree walk happened to visit (the walk order is not file order).
            std::uint32_t base = 0;
            bool found = false;
            std::function<void(const gma2::TreeNode&)> scan = [&](const gma2::TreeNode& m) {
                if (m.record.class_id == kChannelClass) {
                    const auto raw = word_at(container.bytes, m.record.payload_offset + kChannelAddress);
                    if (raw != 0xffffffffu) {
                        const std::uint32_t addr = raw + 1;
                        if (!found || addr < base) {
                            base = addr;
                            found = true;
                        }
                    }
                }
                for (const auto& y : m.children)
                    scan(y);
            };
            for (const auto& child : n.children)
                scan(child);
            int fixture = 0;
            if (found) {
                for (const auto& e : patch.entries()) {
                    if (e.address == static_cast<std::uint16_t>(base)) {
                        fixture = e.fixture;
                        break;
                    }
                }
            }
            std::function<void(const gma2::TreeNode&, int&)> count_channels =
                [&](const gma2::TreeNode& m, int& offset) {
                    if (m.record.class_id == kChannelClass) {
                        const auto idx =
                            word_at(container.bytes, m.record.payload_offset + kChannelAttributeIndex);
                        const std::string attr =
                            idx < summary.attribute_names.size() ? summary.attribute_names[idx]
                                                                : std::string();
                        if (fixture > 0)
                            channel_map.emplace(next_channel_id, std::make_pair(fixture, attr));
                        ++next_channel_id;
                        ++offset;
                        return;
                    }
                    for (const auto& y : m.children)
                        count_channels(y, offset);
                };
            int offset = 0;
            for (const auto& child : n.children)
                count_channels(child, offset);
            return;
        }
        for (const auto& child : n.children)
            index_fixture(child);
    };
    for (const auto& r : tree)
        index_fixture(r);

    std::map<int, Programmer::Preset> presets;
    std::map<int, std::string> labels;
    std::size_t installed = 0;
    std::function<void(const gma2::TreeNode&)> walk = [&](const gma2::TreeNode& n) {
        if (n.record.class_id == 62) {
            std::uint32_t type = 0;
            for (const auto& type_node : n.children) {
                if (type_node.record.class_id != 64)
                    continue;
                ++type;
                std::uint32_t slot = 0;
                for (const auto& p : type_node.children) {
                    if (p.record.class_id != 65)
                        continue;
                    ++slot;
                    const auto values = read_preset_values(
                        container.bytes.data(), container.bytes.size(),
                        static_cast<std::size_t>(p.record.payload_offset),
                        static_cast<std::size_t>(p.record.end_offset), type);
                    if (values.empty())
                        continue;
                    Programmer::Preset preset;
                    for (const auto& v : values) {
                        if (v.target_channel == 0) {
                            // Selection-relative dimmer preset: key 0 applies to every target.
                            preset.values[0] = v.percent;
                            continue;
                        }
                        const auto it = channel_map.find(v.target_channel);
                        if (it == channel_map.end())
                            continue; // unpatched channel: no fixture to land on, do not guess
                        const int fixture = it->second.first;
                        const std::string& attr = it->second.second;
                        if (attr.empty() || is_dimmer_attribute(attr))
                            preset.values[fixture] = v.percent;
                        else
                            preset.attributes[{fixture, attr}] = v.percent;
                    }
                    // A targeted preset whose channels were all unpatched is not installed.
                    if (preset.values.empty() && preset.attributes.empty())
                        continue;
                    if (!Programmer::preset_key_valid(static_cast<int>(type),
                                                      static_cast<int>(slot)))
                        continue; // beyond the representable address space: never install under a wrapped key
                    const int key = Programmer::preset_key(static_cast<int>(type),
                                                           static_cast<int>(slot));
                    presets[key] = std::move(preset);
                    const auto label = read_preset_label(
                        container.bytes.data(), container.bytes.size(),
                        static_cast<std::size_t>(p.record.payload_offset),
                        static_cast<std::size_t>(p.record.end_offset));
                    if (!label.empty())
                        labels[key] = label;
                    ++installed;
                }
            }
            return;
        }
        for (const auto& child : n.children)
            walk(child);
    };
    for (const auto& r : tree)
        walk(r);
    if (!presets.empty()) {
        programmer.set_presets(std::move(presets));
        programmer.set_preset_labels(std::move(labels));
    }
    return installed;
}

} // namespace gma2port
