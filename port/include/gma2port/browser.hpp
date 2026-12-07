#pragma once
#include "gma2/cue.hpp"
#include <cstddef>
#include <string>
#include <vector>

namespace gma2port {

// One visible line in the cue browser. A row is either a sequence header or one
// of that sequence's cues; `indent` records the nesting so the renderer does not
// need to know anything about the show structure.
struct BrowserRow {
    std::string key;                // "3" for a sequence, "3.7" for cue 7
    std::string label;              // recovered name, or an explicit placeholder
    int indent = 0;
    bool is_sequence = false;
    std::size_t sequence_index = 0; // 0-based into the source list
    std::size_t cue_index = 0;      // 0-based inside that sequence
};

// Flattened, filtered, scrollable view of the show's cue hierarchy.
//
// Deliberately free of X11 and of pixel drawing: the window code only asks this
// for rows, tells it the visible height and moves the selection. That keeps the
// navigation rules testable without a display.
class Browser {
public:
    // Rebuilds from the recovered show tree. Selection and scroll reset to the
    // top, because they referred to rows that no longer exist.
    void load(const std::vector<gma2::SequenceEntry>& sequences);

    // Case-insensitive substring filter over both key and label. An empty filter
    // shows everything. Filtering hides rows; it never changes show data, and it
    // resets the selection to the first match so the cursor stays meaningful.
    void set_filter(std::string filter);
    [[nodiscard]] const std::string& filter() const { return filter_; }

    [[nodiscard]] const std::vector<BrowserRow>& rows() const { return visible_; }
    [[nodiscard]] std::size_t selection() const { return selection_; }
    [[nodiscard]] std::size_t scroll() const { return scroll_; }
    [[nodiscard]] const BrowserRow* selected_row() const;

    // The underlying show record for the selected row, or nullptr when the
    // selection is a sequence header. The detail strip needs the record itself
    // (size, parts) and must not re-derive it from a label string.
    [[nodiscard]] const gma2::CueEntry* selected_cue() const;

    // Cue count of the whole show, regardless of the current filter.
    [[nodiscard]] std::size_t cue_count() const { return cue_count_; }
    [[nodiscard]] std::size_t sequence_count() const { return sequences_.size(); }

    // Keyboard steps. Both clamp instead of wrapping, so holding a key at the
    // end of the list cannot silently jump back to the top.
    void move(int delta);
    void move_page(int page_rows);
    void set_selection(std::size_t index);

    // Scrolls just enough to keep the selected row inside the window of
    // `visible_rows` rows that starts at scroll(). The renderer is the only
    // component that knows the viewport height, so it calls this.
    void ensure_visible(int visible_rows);

private:
    void rebuild();

    std::vector<gma2::SequenceEntry> sequences_;
    std::vector<BrowserRow> visible_;
    std::string filter_;
    std::size_t selection_ = 0;
    std::size_t scroll_ = 0;
    std::size_t cue_count_ = 0;
};

} // namespace gma2port
