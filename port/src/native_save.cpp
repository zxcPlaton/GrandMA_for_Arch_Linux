#include "gma2port/native_save.hpp"

#include "gma2/container.hpp"
#include "gma2/cue.hpp"
#include "gma2/cue_levels.hpp"
#include "gma2/record.hpp"
#include "gma2/tree.hpp"

#include <algorithm>
#include <cmath>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include <unistd.h>

namespace gma2port {

namespace {

constexpr std::uint32_t kSequenceClass = 93;
constexpr std::uint32_t kCueClass = 95;

struct Slot {
    std::size_t payload = 0;
    std::size_t end = 0;
    std::optional<std::string> name;
};

// Maps (sequence index, cue position) to the byte span of that cue's payload. Both numbers are
// 1-based and come from the same DFS the decoder uses, so a cue found here is the cue the
// decoder described -- which is the only way the levels can land in the right place.
std::map<std::pair<int, int>, Slot> cue_slots(gma2::Container& container) {
    std::map<std::pair<int, int>, Slot> out;
    const auto roots = gma2::build_tree(container);
    int sequence = 0;
    std::function<void(const gma2::TreeNode&)> walk = [&](const gma2::TreeNode& n) {
        if (n.record.class_id == kSequenceClass) {
            ++sequence;
            int position = 0;
            for (const auto& ch : n.children) {
                if (ch.record.class_id != kCueClass)
                    continue;
                ++position;
                Slot slot;
                slot.payload = ch.record.payload_offset;
                slot.end = ch.record.end_offset;
                slot.name = gma2::read_object_name(container, ch.record);
                out[{sequence, position}] = slot;
            }
        }
        for (const auto& child : n.children)
            walk(child);
    };
    for (const auto& r : roots)
        walk(r);
    return out;
}

bool same_optional(const std::optional<double>& a, const std::optional<double>& b) {
    if (a.has_value() != b.has_value())
        return false;
    if (!a)
        return true;
    return std::abs(*a - *b) < 1e-4;
}

} // namespace

std::string create_exclusive_temp_near(const std::string& target_path, std::string& error) {
    // mkstemp(3) creates a brand-new file with O_CREAT|O_EXCL at mode 0600, so it can never open a
    // file that already exists -- the documented failure of `target.tmp`, which destroyed an
    // operator's own foo.tmp and foo.show.gz.tmp (audit R3 P0-B). The template sits in the target's
    // own directory so rename(2) stays atomic on the same filesystem.
    const std::filesystem::path target(target_path);
    std::filesystem::path dir = target.parent_path();
    if (dir.empty())
        dir = ".";
    std::string stem = target.filename().string();
    if (stem.empty())
        stem = "show";
    // Keep the template short enough for NAME_MAX; mkstemp replaces the trailing XXXXXX.
    if (stem.size() > 64)
        stem.resize(64);
    std::string tmpl = (dir / ("." + stem + ".gma2port-XXXXXX")).string();
    // mkstemp needs a mutable buffer; no exceptions cross this boundary.
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    const int fd = ::mkstemp(buf.data());
    if (fd < 0) {
        error = std::string("cannot create a temporary file beside ") + target_path + ": " +
                std::strerror(errno);
        return {};
    }
    ::close(fd);
    return std::string(buf.data());
}

// Native save is deliberately conservative: it edits the existing container ONLY when every
// console value has a native representation, writes to a temporary file and replaces the
// target only after a semantic re-read proves every expected value landed. Anything the
// writer cannot express is refused BEFORE any byte is written, because a cheerful "Saved"
// over silently dropped data is worse than a refusal.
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

    if (cues.empty()) {
        error = "refusing to save an empty cue list over " + source_path;
        return false;
    }

    const auto slot_map = cue_slots(container);
    const auto roots = gma2::build_tree(container);
    const auto decoded = gma2::decode_cue_levels(container, roots);
    const auto sequences = gma2::read_sequences_from(container, roots);

    // File timing per (sequence, cue): the writer cannot rewrite timings, so an operator's
    // change has to be refused rather than silently discarded.
    std::map<std::pair<int, int>, gma2::CueTiming> file_timing;
    for (const auto& seq : sequences) {
        int sn = 0;
        for (const auto& cue : seq.cues) {
            ++sn;
            file_timing[{static_cast<int>(seq.position), sn}] = cue.timing;
        }
    }

    auto picture_of = [&](int sequence, int number) -> const gma2::CueLevels* {
        const auto seq = decoded.sequences.find(static_cast<std::size_t>(sequence));
        if (seq == decoded.sequences.end())
            return nullptr;
        for (const auto& p : seq->second)
            if (p.cue_position == static_cast<std::size_t>(number))
                return &p;
        return nullptr;
    };

    // ---------------------------------------------------------------------------------------
    // Preflight: every reason to refuse is found BEFORE the container is touched.
    // ---------------------------------------------------------------------------------------
    std::size_t in_file = 0;
    for (const auto& kv : slot_map) {
        static_cast<void>(kv);
        ++in_file;
    }
    if (delete_missing && cues.size() * 2 < in_file) {
        error = "refusing to delete: the caller named " + std::to_string(cues.size()) +
                " cue(s) but the file holds " + std::to_string(in_file) +
                ", so the list looks partial";
        return false;
    }

    std::size_t expected_written = 0;
    for (const auto& cue : cues) {
        if (!cue.preset_links.empty()) { error="native Save cannot encode authored preset links"; return false; }
        const std::string id = std::to_string(cue.sequence) + "/" + std::to_string(cue.number);
        if (!cue.values.empty()) {
            error = "cue " + id + " carries " + std::to_string(cue.values.size()) +
                    " fixture level(s); the native writer only writes channel records it can "
                    "address through the show, so fixture-keyed levels are not representable";
            return false;
        }
        if (!cue.attributes.empty()) {
            error = "cue " + id + " carries " + std::to_string(cue.attributes.size()) +
                    " attribute level(s); the native writer does not convert fixture attributes";
            return false;
        }
        if (cue.block) {
            error = "cue " + id + " is a block cue; the block flag has no recovered native slot";
            return false;
        }
        const auto slot = slot_map.find({cue.sequence, cue.number});
        if (slot == slot_map.end()) {
            error = "cue " + id +
                    " is not present in the source show; the native writer does not create new "
                    "cue records (their payload layout is not fully recovered)";
            ++report.cues_not_in_file;
            return false;
        }
        const std::string file_name = slot->second.name.value_or(std::string());
        if (cue.label != file_name) {
            error = "cue " + id + " label '" + cue.label +
                    "' differs from the show's cue name; renaming a cue natively is not supported";
            return false;
        }
        const auto ft = file_timing.find({cue.sequence, cue.number});
        const gma2::CueTiming file_t = ft == file_timing.end() ? gma2::CueTiming{} : ft->second;
        if (file_t.recovered) {
            if (!same_optional(cue.timing.fade, file_t.in_fade) ||
                !same_optional(cue.timing.delay, file_t.in_delay) ||
                !same_optional(cue.timing.out_fade,file_t.out_fade) ||
                !same_optional(cue.timing.out_delay,file_t.out_delay)) {
                error = "cue " + id +
                        " timing differs from the show; writing native cue timing is not supported";
                return false;
            }
        } else if (cue.timing.fade.has_value() || cue.timing.delay.has_value() ||
                   cue.timing.out_fade.has_value() || cue.timing.out_delay.has_value() ||
                   cue.timing.trigger_time.has_value() || cue.timing.trigger != CueTrigger::Go) {
            error = "cue " + id +
                    " carries timing the source show does not expose; writing native cue timing "
                    "is not supported";
            return false;
        }
        if (cue.timing.trigger_time.has_value() || cue.timing.trigger != CueTrigger::Go) {
            error = "cue " + id +
                    " carries a trigger the native format does not expose; refusing";
            return false;
        }
        const gma2::CueLevels* picture = picture_of(cue.sequence, cue.number);
        if (picture == nullptr) {
            error = "cue " + id + " has no decodable level picture in the source show";
            return false;
        }
        if (!picture->trusted) {
            if (!cue.channels.empty()) {
                error = "cue " + id +
                        " is untrusted in the source show; its levels cannot be written honestly";
                return false;
            }
            continue; // untouched untrusted cue: no expected writes, file keeps its bytes
        }
        ++expected_written;
        for (const auto& [address, percent] : cue.channels) {
            if (!std::isfinite(percent) || percent < 0.0 || percent > 100.0) {
                error = "cue " + id + " address " + std::to_string(address) +
                        " has a level outside 0..100 and cannot be written";
                return false;
            }
            bool found = false;
            for (const auto& level : picture->levels)
                if (static_cast<int>(level.address) == address) {
                    found = true;
                    break;
                }
            if (!found) {
                error = "cue " + id + " address " + std::to_string(address) +
                        " has no level record in the source cue; the native writer does not insert "
                        "new level records";
                ++report.levels_missing;
                return false;
            }
        }
        // A representable level in the file that the console does not hold would survive the
        // save, making the saved cue disagree with the console. Refuse instead of hiding it.
        for (const auto& level : picture->levels) {
            if (!std::isfinite(level.value) || level.value < 0.0f || level.value > 100.0f)
                continue; // never loaded into the console, so not a console value to compare
            if (cue.channels.find(static_cast<int>(level.address)) == cue.channels.end()) {
                error = "cue " + id + " address " + std::to_string(level.address) +
                        " is present in the show but absent from the console cue; the native "
                        "writer cannot remove level records";
                return false;
            }
        }
    }

    // Deletion targets, decided once against the layout as it is now. Positions are not stable
    // identities after an insertion/removal, so the targets are fixed up front and removed HIGH
    // TO LOW: a removal shifts only bytes after it.
    struct Target {
        int sequence;
        int position;
    };
    std::vector<Target> targets;
    if (delete_missing) {
        for (const auto& kv : slot_map) {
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
    }

    // ---------------------------------------------------------------------------------------
    // Apply the edits in memory. Every step below must succeed; the target file is still
    // untouched at this point.
    // ---------------------------------------------------------------------------------------
    auto slots_now = slot_map;
    for (const auto& cue : cues) {
        const auto slot = slots_now.find({cue.sequence, cue.number});
        if (slot == slots_now.end())
            continue;
        const gma2::CueLevels* picture = picture_of(cue.sequence, cue.number);
        if (picture == nullptr || !picture->trusted)
            continue;
        for (const auto& level : picture->levels) {
            const auto ch = cue.channels.find(static_cast<int>(level.address));
            if (ch == cue.channels.end())
                continue;
            const auto written = gma2::write_cue_level(container, slot->second.payload,
                                                       slot->second.end, level.id,
                                                       static_cast<float>(ch->second));
            report.levels_written += written;
            if (written == 0) {
                ++report.levels_missing;
                error = "cue " + std::to_string(cue.sequence) + "/" +
                        std::to_string(cue.number) + " address " +
                        std::to_string(level.address) + " could not be written";
                return false;
            }
        }
        ++report.cues_written;
    }

    for (const Target& t : targets) {
        auto roots_now = gma2::build_tree(container);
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
        for (const auto& r : roots_now)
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

    // ---------------------------------------------------------------------------------------
    // Write a temporary file, verify it by re-reading, and only then replace the target.
    // The temp name is exclusive and unpredictable: never `target + ".tmp"`, which can be a file
    // the operator owns (audit R3 P0-B).
    // ---------------------------------------------------------------------------------------
    std::string temp_error;
    const std::string temp_path = create_exclusive_temp_near(target_path, temp_error);
    if (temp_path.empty()) {
        error = temp_error;
        return false;
    }
    auto remove_temp = [&] {
        std::error_code ec;
        std::filesystem::remove(temp_path, ec);
    };
    try {
        gma2::write_container(temp_path, container);
    } catch (const std::exception& e) {
        remove_temp();
        error = std::string("cannot write the show: ") + e.what();
        return false;
    }

    bool verified = true;
    try {
        const auto reread = gma2::read_container(temp_path);
        const auto rr_roots = gma2::build_tree(reread);
        const auto rr_levels = gma2::decode_cue_levels(reread, rr_roots);
        const auto rr_sequences = gma2::read_sequences_from(reread, rr_roots);

        std::size_t remaining = 0;
        for (const auto& s2 : rr_levels.sequences)
            remaining += s2.second.size();
        if (delete_missing && remaining != cues.size()) {
            error = "after writing, the file holds " + std::to_string(remaining) +
                    " cue(s) but the caller named " + std::to_string(cues.size());
            verified = false;
        }
        // Check names and timing survived for every named cue (the writer must not have moved
        // or rewritten anything outside the level value slots).
        std::map<std::pair<int, int>, gma2::CueTiming> rr_timing;
        for (const auto& seq : rr_sequences) {
            int sn = 0;
            for (const auto& cue : seq.cues) {
                ++sn;
                rr_timing[{static_cast<int>(seq.position), sn}] = cue.timing;
            }
        }
        // After deletions, a surviving cue's position in the file is its order among the
        // cues that remain in its sequence, not the number the console still prints (cue
        // numbers are positional in the native container). Compute that mapping once.
        std::map<std::pair<int, int>, int> new_position;
        {
            std::map<int, std::vector<int>> by_seq;
            for (const auto& cue : cues)
                by_seq[cue.sequence].push_back(cue.number);
            for (auto& [seq_no, nums] : by_seq) {
                std::sort(nums.begin(), nums.end());
                int pos = 0;
                for (const int n : nums)
                    new_position[{seq_no, n}] = ++pos;
            }
        }
        for (const auto& cue : cues) {
            const int lookup_position = new_position[{cue.sequence, cue.number}];
            const auto seq = rr_levels.sequences.find(static_cast<std::size_t>(cue.sequence));
            const gma2::CueLevels* picture = nullptr;
            if (seq != rr_levels.sequences.end())
                for (const auto& p : seq->second)
                    if (p.cue_position == static_cast<std::size_t>(lookup_position)) {
                        picture = &p;
                        break;
                    }
            if (picture == nullptr) {
                error = "cue " + std::to_string(cue.sequence) + "/" +
                        std::to_string(cue.number) + " is missing after writing";
                verified = false;
                continue;
            }
            const auto ft = file_timing.find({cue.sequence, cue.number});
            const auto rt = rr_timing.find({cue.sequence, cue.number});
            if (ft != file_timing.end() && rt != rr_timing.end() &&
                (ft->second.recovered != rt->second.recovered ||
                 !same_optional(ft->second.in_fade, rt->second.in_fade) ||
                 !same_optional(ft->second.in_delay, rt->second.in_delay))) {
                error = "cue timing changed while writing cue " + std::to_string(cue.sequence) +
                        "/" + std::to_string(cue.number);
                verified = false;
            }
            for (const auto& [address, want] : cue.channels) {
                bool found = false;
                for (const auto& level : picture->levels)
                    if (static_cast<int>(level.address) == address) {
                        found = true;
                        if (std::abs(level.value - want) > 0.01)
                            ++report.levels_wrong_after_write;
                        else
                            ++report.levels_verified;
                        break;
                    }
                if (!found) {
                    ++report.levels_missing;
                    error = "cue " + std::to_string(cue.sequence) + "/" +
                            std::to_string(cue.number) + " address " + std::to_string(address) +
                            " is missing after writing";
                    verified = false;
                }
            }
        }
        if (report.cues_written != expected_written) {
            error = "wrote " + std::to_string(report.cues_written) + " cue(s) but expected " +
                    std::to_string(expected_written);
            verified = false;
        }
        if (report.levels_wrong_after_write != 0) {
            error = std::to_string(report.levels_wrong_after_write) +
                    " level(s) did not match after writing";
            verified = false;
        }
    } catch (const std::exception& e) {
        remove_temp();
        error = std::string("cannot read back the written show: ") + e.what();
        return false;
    }
    if (!verified) {
        remove_temp();
        return false;
    }

    try {
        std::filesystem::rename(temp_path, target_path);
    } catch (const std::exception& e) {
        remove_temp();
        error = std::string("cannot replace the target show: ") + e.what();
        return false;
    }
    return true;
}

} // namespace gma2port
