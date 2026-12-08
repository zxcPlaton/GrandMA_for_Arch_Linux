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

// Where a cue would be appended inside its sequence, and which payload to copy.
//
// Adding a cue is the one write that needs an INSERTION: the record is four bytes of id, eight
// bytes of absolute endpoint and the payload, so every endpoint after it moves. insert_cue_record
// does that with the reader's own tree as the authority on which endpoints exist.
struct SeqGeometry {
    std::size_t header = 0;
    std::size_t payload = 0;
    std::size_t count_offset = 0;
    std::size_t end = 0;
    std::size_t first_cue_payload = 0;
    std::size_t first_cue_end = 0;
    bool has_first_cue = false;
};

// Maps (sequence index, cue position) to the byte span of that cue's payload. Both numbers are
// 1-based and come from the same DFS the decoder uses, so a cue found here is the cue the
// decoder described -- which is the only way the levels can land in the right place.
std::map<std::pair<int, int>, Slot> cue_slots(gma2::Container& container,
                                              std::map<int, SeqGeometry>* geometry = nullptr) {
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
            if (geometry != nullptr && !n.children.empty()) {
                SeqGeometry g;
                g.header = n.record.header_offset;
                g.payload = n.record.payload_offset;
                g.count_offset = n.children.front().record.header_offset - 4;
                g.end = n.record.end_offset;
                for (const auto& ch : n.children)
                    if (ch.record.class_id == kCueClass) {
                        g.first_cue_payload = ch.record.payload_offset;
                        g.first_cue_end = ch.record.end_offset;
                        g.has_first_cue = true;
                        break;
                    }
                (*geometry)[sequence] = g;
            }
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

    std::map<int, SeqGeometry> geometry;
    auto slots = cue_slots(container, &geometry);
    auto roots = gma2::build_tree(container);
    auto decoded = gma2::decode_cue_levels(container, roots);

    for (const auto& cue : cues) {
        auto slot = slots.find({cue.sequence, cue.number});
        if (slot == slots.end()) {
            // The file has no such cue: append a record to its sequence.
            //
            // The payload is copied from the sequence's FIRST cue and then overwritten level by
            // level below. Inventing a payload from scratch is not an option -- a cue carries
            // timings, flags and name fields whose layout is only partially recovered, and a
            // bare template reads back at best as a malformed cue. Copying then rewriting keeps
            // everything recovered intact and leaves the levels to the code that already knows
            // how to address them.
            //
            // A sequence with no cue at all cannot be extended yet: there is no payload to copy
            // and no verified empty-cue layout, so it is reported, not guessed.
            const auto g = geometry.find(cue.sequence);
            if (g == geometry.end() || !g->second.has_first_cue) {
                ++report.cues_not_in_file;
                continue;
            }
            std::vector<std::byte> payload(
                container.bytes.begin() + static_cast<std::ptrdiff_t>(g->second.first_cue_payload),
                container.bytes.begin() + static_cast<std::ptrdiff_t>(g->second.first_cue_end));
            std::string insert_error;
            if (!gma2::insert_cue_record(container, g->second.header, g->second.payload,
                                         g->second.count_offset, g->second.end, kCueClass, payload,
                                         insert_error)) {
                error = "cannot add cue " + std::to_string(cue.sequence) + "/" +
                        std::to_string(cue.number) + ": " + insert_error;
                return false;
            }
            ++report.cues_added;
            // The tree and the slot map are now stale: every endpoint after the insertion moved.
            // Re-reading is the only way to keep writing to the right place.
            geometry.clear();
            slots = cue_slots(container, &geometry);
            // The decoder's picture of the show is stale too, not just the slot map. Without
            // this refresh the new cue was found but had no decoded levels, so the loop took
            // the `picture == nullptr` branch and every level of the added cue was silently
            // skipped -- save reported success with levels_written=0.
            roots = gma2::build_tree(container);
            decoded = gma2::decode_cue_levels(container, roots);
            slot = slots.find({cue.sequence, cue.number});
            if (slot == slots.end())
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
