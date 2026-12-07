#include "gma2port/show_load.hpp"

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
        // cue, and both exist because the level encoding is only partly proven:
        //
        //   1. summary.levels_reliable must be true. The channel field the decoder uses
        //      as an address is NOT an absolute DMX address: the theatre show has 386
        //      channels resolving to 52 distinct values. Writing those would put several
        //      channels on one output and let the last record win.
        //   2. only percent records are taken. The others are pan/tilt angles in
        //      degrees, and -44.28 in a dimmer is a different kind of wrong than dark.
        const bool use_levels = summary.levels_reliable;
        const auto seq_it = summary.levels.find(static_cast<std::size_t>(sequence));
        for (const auto& cue : seq.cues) {
            StoredCue stored;
            stored.sequence = sequence;
            stored.number = cue_number_of(cue);
            stored.timing = timing_of(cue);
            if (cue.name)
                stored.label = *cue.name;

            if (use_levels && seq_it != summary.levels.end()) {
                const std::size_t position = cue.position;
                for (const auto& decoded : seq_it->second) {
                    if (decoded.cue_position != position)
                        continue;
                    for (const auto& level : decoded.levels) {
                        if (!level.percent)
                            continue;
                        if (level.value < 0.0f || level.value > 100.0f)
                            continue;
                        // Address 0 is the first DMX channel; the port's channel
                        // namespace is 1-based like the wire, so this is the one place
                        // that converts.
                        stored.values[static_cast<int>(level.address) + 1] =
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

} // namespace gma2port
