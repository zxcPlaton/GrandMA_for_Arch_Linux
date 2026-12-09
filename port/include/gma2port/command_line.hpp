#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace gma2port {

// Editable command line, modelled on the grandMA2 command line.
//
// Deliberately free of X11: the console's command line is the main way it is
// used, so its editing rules are tested directly instead of via screenshots.
// Cursor is a byte index into `text()`; UTF-8 is passed through untouched, and
// movement steps over whole code points so a multibyte character can never be
// split in half by Backspace.
class CommandLine {
public:
    [[nodiscard]] const std::string& text() const { return text_; }
    [[nodiscard]] std::size_t cursor() const { return cursor_; }

    // Replaces the whole line and puts the cursor at the end.
    void set_text(std::string text);

    void insert(char c);
    void insert(const std::string& utf8);

    // Removes the code point before the cursor. At position 0 it is a no-op
    // rather than deleting from the end.
    void backspace();
    // Removes the code point at the cursor.
    void delete_forward();

    void move_left();
    void move_right();
    void move_home();
    void move_end();

    // History is the sequence of submitted lines, oldest first. Up walks back
    // toward older entries, Down toward newer; moving past the newest restores
    // the line that was being edited before history navigation began, which is
    // what consoles do and what users expect after an accidental Up.
    void submit(std::string line);
    [[nodiscard]] const std::vector<std::string>& history() const { return history_; }

    void history_prev();
    void history_next();

    void clear();
    [[nodiscard]] bool empty() const { return text_.empty(); }

private:
    static std::size_t prev_boundary(const std::string& s, std::size_t i);
    static std::size_t next_boundary(const std::string& s, std::size_t i);
    void reset_history_walk();

    std::string text_;
    std::size_t cursor_ = 0;
    std::vector<std::string> history_;

    // -1 means "not walking history". Otherwise an index into history_.
    long history_index_ = -1;
    // The line to restore when walking past the newest entry.
    std::string pending_;
};

} // namespace gma2port
