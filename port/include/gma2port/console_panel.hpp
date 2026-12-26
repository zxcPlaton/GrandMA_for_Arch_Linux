#pragma once
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <cstddef>
#include <string>
#include <vector>

namespace gma2port {

// The physical console surface on the right of the screen.
//
// It is NOT one uniform grid. The desk is a set of functional islands -- the command block, the
// programming block, the numeric keypad, the navigation cluster, the trackball, the grand master
// and the two service columns -- each laid out where a finger already expects it. The earlier
// version was a single 12-column grid, and that is why it read as a spreadsheet: a grid is a
// spreadsheet, and a desk is not.
//
// Every key still only sends TEXT TO THE COMMAND LINE, which has been this project's rule from the
// first function key: if the command line cannot express it, the key cannot do it.
class ConsolePanel {
public:
    enum class KeyKind {
        Text,    // inserts `text` into the command line
        Execute, // inserts `text` and submits it
        Toggle,  // flips a session flag
        Fader,   // a continuous control (the grand master); it sends nothing, it IS a level
        // A screen switch or a page command. These are NOT device commands and must never be fed
        // to the command parser as text: `Masters ` reached the parser and came back "unknown
        // command: Masters", which is what a button that only types text looks like when it is
        // actually a view switch.
        Screen, // switches the ACTIVE VIEW (Masters, Extern, Screen N, Command Overlay)
        Page,   // steps the executor page (Fd Pg+ / Bt Pg+)
    };

    // The functional islands. A key belongs to one, and a block's rectangle is laid out on its own
    // terms, which is what keeps the keypad from being stretched to match the key rows.
    enum class Block {
        Command,   // Blind/Freeze/Prvw ... Store/Backg/User/List
        Program,   // Tools/Setup/Backup ... Channel/Fixture/Group
        Numpad,    // 0-9 Thru If At + - . and Please
        Nav,       // Full/Highlt/Solo and Up/Prev/Set/Next/Down
        Right,     // CMD, Shortcut, Delete, Copy, Move, B.O., Grand Master
        Far,       // Masters, Extern, executor pages, screens, command overlay
        Trackball, // the yellow ball
    };

    struct Key {
        const char* label;  // drawn on the face, always in full
        const char* text;   // what it puts into the command line
        KeyKind kind;
        Block block;
        int row;   // row inside the block
        int col;   // column inside the block
        int span;  // columns spanned (Please spans two)
    };

    static const Key* keys();
    static std::size_t key_count();

    // Grid each block is divided into. Rowspan is not used: every key is one cell of its block's
    // grid, except Please, which spans two columns.
    static int block_rows(Block b);
    static int block_cols(Block b);

    static Rect console_rect(int width, int height, const Theme& t);
    static Rect workspace_rect(int width, int height, const Theme& t);
    // Contents of the console: the area the blocks are laid out in, below the title bar.
    static Rect console_content_rect(int width, int height, const Theme& t);
    // The rectangle a whole block occupies.
    static Rect block_rect(int width, int height, const Theme& t, Block b);

    static Rect key_rect(int width, int height, const Theme& t, std::size_t index);
    static Rect window_move_rect(int width,int height,const Theme& t);
    static std::size_t key_at(int width, int height, const Theme& t, int px, int py);
    static constexpr std::size_t kNoKey = static_cast<std::size_t>(-1);
    // Command Overlay is a floating, independently placed presentation of
    // selected physical keys. The ordinary desk and workspace geometry never
    // depend on whether it is open. The same rectangles drive paint and hits.
    static Rect overlay_rect(int width,int height,const Theme& t);
    static CommandOverlayPlacement overlay_placement_at(int width,int height,const Theme& t,int desired_x,int desired_y);
    static Rect overlay_title_rect(int width,int height,const Theme& t);
    static Rect overlay_close_rect(int width,int height,const Theme& t);
    static Rect overlay_command_rect(int width,int height,const Theme& t);
    static Rect overlay_plus_rect(int width,int height,const Theme& t);
    static Rect overlay_key_rect(int width,int height,const Theme& t,std::size_t key);
    static std::size_t overlay_key_at(int width,int height,const Theme& t,int px,int py);
    // U1..U4 are visible on the original but their assignment/action is not
    // decoded. Return 1..4 for a named refusal, never alias a User 1/2 key.
    static int overlay_user_key_at(int width,int height,const Theme& t,int px,int py);


    static bool key_is_trackball(std::size_t index);
    static bool key_is_grand_master(std::size_t index);
    // Shared fader geometry: the painted track, pointer-to-level map and tests use the same path.
    static Rect grand_master_track_rect(const Rect& face);
    static int grand_master_level_at(const Rect& face, int py);
    static int grand_master_text_height(const Rect& face);
    // Index of the key whose label matches exactly, or kNoKey. Used by tools that address a key by
    // what it says rather than by where it sits.
    static std::size_t find(const char* label);

    // How a caption is fitted into a face. Returns the lines to draw and the height actually used.
    // Public because the renderer and the geometry audit must share ONE fitting rule: two copies of
    // it is how a label gets drawn differently from the way the test measured it.
    struct LabelLayout {
        std::vector<std::string> lines;
        int height = 0;
    };
    static LabelLayout fit_label(const std::string& text, int face_w, int face_h);

    // `grand_master` is the fader's LEVEL, 0..100. It used to be hard-coded to 100 inside render(),
    // so the fader drew full whatever the session held -- measured: a click set `Grand Master 0%` in
    // the model and the repaint differed by 0 pixels. A control whose value nothing reads is a switch
    // that lies, and here the lie was inside the drawing code.
    static void render(Surface& s, int width, int height, const Theme& t, std::size_t pressed,
                       bool shift_layer, bool blind, bool freeze, bool highlight,
                       int grand_master = 100, bool preview = false, bool solo = false,
                       bool fixture_keyword = false);
    static void render_overlay(Surface& s,int width,int height,const Theme& t,std::size_t pressed,
                               bool blind,bool freeze,bool highlight,bool preview,bool solo,
                               bool fixture_keyword,const std::string& command_text,std::size_t caret,
                               const std::string& response,bool response_ok,bool offline_status);
};

} // namespace gma2port
