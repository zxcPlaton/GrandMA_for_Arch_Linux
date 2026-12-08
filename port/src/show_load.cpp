#include "gma2port/show_load.hpp"

#include <cmath>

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

} // namespace gma2port
