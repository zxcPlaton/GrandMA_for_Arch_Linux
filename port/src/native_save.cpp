#include "gma2port/native_save.hpp"

#include "gma2/container.hpp"
#include "gma2/cue_levels.hpp"
#include "gma2/record.hpp"
#include "gma2/tree.hpp"

#include <algorithm>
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
                      NativeSaveReport& report, bool delete_missing) {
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

    // Deletions last: every surviving cue has already been written, and removing a record moves
    // every endpoint after it, which would invalidate the slot map the loop above was using.
    //
    // A cue is "deleted" when the file has it and the caller's list does not. Walking HIGH TO LOW
    // matters: each removal shifts the bytes after it, so a slot recorded before the change is
    // only still valid if nothing before it moved. The tree is rebuilt after every single removal
    // for the same reason -- the reader is the authority on where records are, and after a shift
    // its previous answer is simply wrong.
    if (delete_missing) {
        // Refuse a list that is clearly a fragment rather than a show.
        //
        // Measured failure: a test passed nine cues from sequence 6 with delete_missing=true and
        // this code removed 310 cues -- 314 became 4. The comment said the caller must pass the
        // whole show; nothing enforced it. A comment is not a guard, so the check is here: if the
        // caller names fewer than half the cues the file holds, treat the list as partial and
        // refuse to delete at all rather than erase what it did not mention.
        std::size_t in_file = 0;
        for (const auto& s2 : slots)
            (void)s2, ++in_file;
        if (!cues.empty() && cues.size() * 2 < in_file) {
            error = "refusing to delete: the caller named " + std::to_string(cues.size()) +
                    " cue(s) but the file holds " + std::to_string(in_file) +
                    ", so the list looks partial";
            return false;
        }
        // Which cues are missing, decided ONCE against the layout as it is now.
        //
        // Recomputing "the highest cue I do not want" on every pass was wrong, and measurably so:
        // deleting one cue shifted every later POSITION down by one, so cue number 6 slid into
        // position 6 and looked unwanted -- 5 cues were deleted where 1 was asked for, and
        // sequence 6 went from 9 cues to 4. Positions are not stable identities here.
        //
        // The targets are therefore fixed up front and removed HIGH TO LOW. A removal shifts only
        // the bytes after it, so every remaining target, being lower, keeps both its position and
        // its record span. Descending order is the whole correctness argument.
        struct Target {
            int sequence;
            int position;
        };
        std::vector<Target> targets;
        for (const auto& kv : slots) {
            const int seq = kv.first.first;
            const int pos = kv.first.second;
            bool wanted = false;
            for (const auto& cue : cues)
                if (cue.sequence == seq && cue.number == pos) {
                    wanted = true;
                    break;
                }
            if (!wanted)
                targets.push_back({seq, pos});
        }
        std::sort(targets.begin(), targets.end(), [](const Target& a, const Target& b) {
            return a.sequence != b.sequence ? a.sequence > b.sequence : a.position > b.position;
        });

        for (const Target& t : targets) {
            roots = gma2::build_tree(container);
            std::size_t header = 0, end = 0, count_off = 0, seq_header = 0;
            int sequence = 0;
            std::function<void(const gma2::TreeNode&)> walk = [&](const gma2::TreeNode& n) {
                if (n.record.class_id == kSequenceClass) {
                    ++sequence;
                    int position = 0;
                    for (const auto& ch : n.children) {
                        if (ch.record.class_id != kCueClass)
                            continue;
                        ++position;
                        if (sequence == t.sequence && position == t.position) {
                            header = ch.record.header_offset;
                            end = ch.record.end_offset;
                            seq_header = n.record.header_offset;
                            count_off = n.children.front().record.header_offset - 4;
                        }
                    }
                }
                for (const auto& k : n.children)
                    walk(k);
            };
            for (const auto& r : roots)
                walk(r);
            if (header == 0 || end <= header) {
                error = "deleted cue was located but its record span is unusable";
                return false;
            }
            std::string erase_error;
            if (!gma2::erase_cue_record(container, seq_header, count_off, header, end, erase_error)) {
                error = "cannot delete cue " + std::to_string(t.sequence) + "/" +
                        std::to_string(t.position) + ": " + erase_error;
                return false;
            }
            ++report.cues_deleted;
        }
        if (report.cues_deleted != 0) {
            // The deletions happened in memory after the first write, so the file on disk still
            // holds them. Writing again is the point, not an oversight.
            try {
                gma2::write_container(target_path, container);
            } catch (const std::exception& e) {
                error = std::string("cannot write the show after deleting cues: ") + e.what();
                return false;
            }
            // Re-read the final file and check that each removal actually took effect: a deletion
            // that silently did nothing is indistinguishable from a save that worked, unless the
            // decoder is asked.
            try {
                auto final_read = gma2::read_container(target_path);
                const auto f_roots = gma2::build_tree(final_read);
                const auto f_levels = gma2::decode_cue_levels(final_read, f_roots);
                std::size_t remaining = 0;
                for (const auto& s2 : f_levels.sequences)
                    remaining += s2.second.size();
                // The file must now hold exactly the cues the caller named -- not one more, not
                // one fewer. The first version compared `remaining + deleted` against the
                // caller's count, which is the same number twice: it rejected a correct save.
                if (remaining != cues.size()) {
                    error = "after deleting " + std::to_string(report.cues_deleted) +
                            " cue(s) the file holds " + std::to_string(remaining) +
                            " but the caller named " + std::to_string(cues.size());
                    return false;
                }
            } catch (const std::exception& e) {
                error = std::string("cannot read the show after deleting cues: ") + e.what();
                return false;
            }
        }
        // The picture is stale now; anything reading it below must see the final file.
        roots = gma2::build_tree(container);
        decoded = gma2::decode_cue_levels(container, roots);
    }


    return true;
}

} // namespace gma2port
