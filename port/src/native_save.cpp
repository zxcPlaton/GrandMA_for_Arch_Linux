#include "gma2port/native_save.hpp"

#include "gma2/container.hpp"
#include "gma2/cue_levels.hpp"
#include "gma2/record.hpp"
#include "gma2/tree.hpp"

#include <functional>

namespace gma2port {

namespace {

constexpr std::uint32_t kSequenceClass = 93;
constexpr std::uint32_t kCueClass = 95;

struct Slot {
    std::size_t payload = 0;
    std::size_t end = 0;
};

// Maps (sequence index, cue position) to the byte span of that cue's payload. Both numbers are
// 1-based and come from the same DFS the decoder uses, so a cue found here is the cue the
// decoder described -- which is the only way the levels can land in the right place.
std::map<std::pair<int, int>, Slot> cue_slots(gma2::Container& container) {
    std::map<std::pair<int, int>, Slot> out;
    const auto roots = gma2::build_tree(container);
    int sequence = 0;
    // Recursive, like decode_cue_levels. A top-level-only walk found no sequence 95 at all on
    // a real show -- the sequences that carry pictures are nested deeper -- so the cue was
    // reported "not in the file" while the same cue's 294 levels were compared and all
    // mismatched. The two walks must agree or the numbers describe different shows.
    std::function<void(const gma2::TreeNode&)> walk = [&](const gma2::TreeNode& n) {
        if (n.record.class_id == kSequenceClass) {
            ++sequence;
            int position = 0;
            for (const auto& ch : n.children) {
                if (ch.record.class_id != kCueClass)
                    continue;
                ++position;
                out[{sequence, position}] = {ch.record.payload_offset, ch.record.end_offset};
            }
        }
        for (const auto& child : n.children)
            walk(child);
    };
    for (const auto& r : roots)
        walk(r);
    return out;
}

} // namespace

bool save_show_native(const std::string& source_path, const std::string& target_path,
                      const std::vector<StoredCue>& cues, std::string& error,
                      NativeSaveReport& report) {
    report = NativeSaveReport{};

    gma2::Container container;
    try {
        container = gma2::read_container(source_path);
    } catch (const std::exception& e) {
        error = std::string("cannot read the source show: ") + e.what();
        return false;
    }

    const auto slots = cue_slots(container);
    const auto roots = gma2::build_tree(container);
    const auto decoded = gma2::decode_cue_levels(container, roots);

    for (const auto& cue : cues) {
        const auto slot = slots.find({cue.sequence, cue.number});
        if (slot == slots.end()) {
            // The file has no such cue. Adding a record needs an insertion, which the native
            // writer cannot do yet, so this is reported instead of invented.
            ++report.cues_not_in_file;
            continue;
        }

        const auto seq = decoded.sequences.find(static_cast<std::size_t>(cue.sequence));
        if (seq == decoded.sequences.end())
            continue;

        const gma2::CueLevels* picture = nullptr;
        for (const auto& p : seq->second)
            if (p.cue_position == static_cast<std::size_t>(cue.number)) {
                picture = &p;
                break;
            }
        if (picture == nullptr)
            continue;

        // Only levels the cue already carries can be written. A record for a channel this cue
        // never mentions would have to be inserted, and the id is not derivable from the DMX
        // address alone -- the decoder's picture is the only honest mapping.
        for (const auto& level : picture->levels) {
            const auto ch = cue.channels.find(static_cast<int>(level.address));
            if (ch == cue.channels.end())
                continue;
            const auto written = gma2::write_cue_level(container, slot->second.payload,
                                                       slot->second.end, level.id,
                                                       static_cast<float>(ch->second));
            report.levels_written += written;
            if (written == 0)
                ++report.levels_missing;
        }
        ++report.cues_written;
    }

    try {
        gma2::write_container(target_path, container);
    } catch (const std::exception& e) {
        error = std::string("cannot write the show: ") + e.what();
        return false;
    }

    // Read the result back and compare the levels, because a writer that reports success on
    // bytes nobody can decode would be worse than refusing.
    try {
        auto reread = gma2::read_container(target_path);
        const auto rr_roots = gma2::build_tree(reread);
        const auto rr_levels = gma2::decode_cue_levels(reread, rr_roots);
        for (const auto& cue : cues) {
            const auto seq = rr_levels.sequences.find(static_cast<std::size_t>(cue.sequence));
            if (seq == rr_levels.sequences.end())
                continue;
            for (const auto& p : seq->second) {
                if (p.cue_position != static_cast<std::size_t>(cue.number))
                    continue;
                for (const auto& level : p.levels) {
                    const auto ch = cue.channels.find(static_cast<int>(level.address));
                    if (ch == cue.channels.end())
                        continue;
                    const double want = ch->second;
                    if (std::abs(level.value - want) > 0.01)
                        ++report.levels_wrong_after_write;
                    else
                        ++report.levels_verified;
                }
            }
        }
    } catch (const std::exception& e) {
        error = std::string("cannot read back the written show: ") + e.what();
        return false;
    }

    return true;
}

} // namespace gma2port
