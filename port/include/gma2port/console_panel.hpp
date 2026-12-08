#pragma once
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <cstddef>
#include <string>

namespace gma2port {

// The physical console surface on the right of the screen.
//
// This is not a sidebar of buttons. On a grandMA2 onPC the right-hand 42% of the screen IS the
// desk: rows of hardware keys in the same places a finger expects them, the numeric keypad under
// them, the trackball, and the grand master fader. An operator who knows the desk reaches for a
// position, not for a menu -- which is why the layout is data, and why the keys are grouped by
// what they do to a command rather than by how they can be fitted into a grid.
//
// Every key here sends TEXT TO THE COMMAND LINE, exactly like typing it. That is the rule this
// project has followed from the first function key, and it is what keeps a key from being a
// decoration: if the command line cannot express it, the key cannot do it.
class ConsolePanel {
public:
    // What a key does when pressed. The kinds are distinct because the window has to treat them
    // differently, not because the user sees a difference.
    enum class KeyKind {
        Text,     // inserts `text` into the command line ("Fixture ", "Store ")
        Execute,  // inserts `text` and submits it immediately ("Clear", "Go", "Black")
        Toggle,   // flips a boolean in the session (Blind, Freeze, Highlight)
        Page,     // steps the executor page by `number`
    };

    struct Key {
        const char* label;  // drawn on the face
        const char* text;   // what it puts into the command line
        KeyKind kind;
        int number;         // page delta for KeyKind::Page, otherwise unused
        // Grouping is by row for drawing, and by meaning for behaviour. The row index is what the
        // layout uses; keeping it in the table means a key cannot be drawn twice or forgotten.
        int row;
        int col;
        int span;    // columns this key occupies (the trackball uses more than one)
        int rowspan; // rows it occupies; 1 for an ordinary key
    };

    static const Key* keys();
    static std::size_t key_count();

    // Rows in the hardware panel, and their relative heights. A row's height is a weight, so the
    // pad, the keypad and the trackball keep their proportions at any window size.
    static int row_count();
    static int row_weight(int row);

    // Where the whole panel sits. The workspace takes the rest.
    static Rect console_rect(int width, int height, const Theme& t);
    static Rect workspace_rect(int width, int height, const Theme& t);

    // Rect of key `index`. Empty when the panel is too small to hold it, so a drawn key always
    // exists and a hit test can never report a key nobody painted.
    static Rect key_rect(int width, int height, const Theme& t, std::size_t index);
    // Which key is at this point, or kNoKey.
    static std::size_t key_at(int width, int height, const Theme& t, int px, int py);
    static constexpr std::size_t kNoKey = static_cast<std::size_t>(-1);

    // The trackball, the grand master and the keypad's own number keys are laid out as part of the
    // key table, but the window needs to know which is which to give them different behaviour.
    static bool key_is_trackball(std::size_t index);
    static bool key_is_grand_master(std::size_t index);

    // Draws the panel: the black desk, the gold-outlined keys, the trackball, the fader, and the
    // labels. `pressed` is the index currently held, or kNoKey.
    static void render(Surface& s, int width, int height, const Theme& t, std::size_t pressed,
                       bool shift_layer, bool blind, bool freeze, bool highlight);
};

} // namespace gma2port
