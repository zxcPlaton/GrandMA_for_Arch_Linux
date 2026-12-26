#pragma once

#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <array>
#include <compare>
#include <cstddef>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace gma2port {

// Typed object identity, NOT a window ID, display slot, translated caption or
// a single number shared by unrelated pools. New kinds append and the own-show
// codec uses stable tokens, never the numerical enum ordinal.
enum class InfoObjectKind {
    Invalid, Fixture, Channel, Group, Preset, Sequence, Cue, Macro, Effect,
    Timer, Executor, View, ExecutorPage, ChannelPage, Camera, Filter, Form, Image,
    Layout, Mask, Matricks, Timecode, TimecodeSlot, Universe, World, Plugin
};
struct InfoObjectKey {
    InfoObjectKind kind=InfoObjectKind::Invalid;
    int primary=0,secondary=0;
    auto operator<=>(const InfoObjectKey&) const=default;
    [[nodiscard]] bool valid() const;
};
[[nodiscard]] const char* info_object_kind_name(InfoObjectKind kind);
[[nodiscard]] std::optional<InfoObjectKind> info_object_kind_from_name(std::string_view name);

// Preset=(type,slot), Cue=(sequence,cue), Executor=(page,printed address),
// View=(profile,view slot). Other kinds have primary>0 and secondary==0.
// This component only stores validated keys. The show owner MUST also check
// that the corresponding real object exists before accepting a UI edit.
inline constexpr std::size_t kMaxInfoNoteBytes=16*1024;
inline constexpr std::size_t kMaxInfoNotes=4096;
inline constexpr std::size_t kMaxInfoTotalBytes=4*1024*1024;
[[nodiscard]] bool normalize_info_note(std::string_view text,std::string& normalized,
                                       std::string& error);

class InfoNoteStore {
public:
    using Notes=std::map<InfoObjectKey,std::string>;
    [[nodiscard]] const Notes& notes()const{return notes_;}
    [[nodiscard]] const std::string* find(const InfoObjectKey& key)const;
    [[nodiscard]] std::string_view text(const InfoObjectKey& key)const;
    [[nodiscard]] bool contains(const InfoObjectKey& key)const{return find(key)!=nullptr;}
    [[nodiscard]] std::size_t size()const{return notes_.size();}
    [[nodiscard]] std::size_t total_bytes()const{return bytes_;}
    bool set(const InfoObjectKey& key,std::string_view text,std::string& error);
    bool erase(const InfoObjectKey& key);
    // Explicit, type-scoped lifecycle helpers for real object operations.
    std::size_t erase_primary(InfoObjectKind kind,int primary);
    bool copy_note(const InfoObjectKey& from,const InfoObjectKey& to,bool replace,std::string& error);
    bool move_note(const InfoObjectKey& from,const InfoObjectKey& to,bool replace,std::string& error);
    void clear(){notes_.clear();bytes_=0;}
    bool operator==(const InfoNoteStore&)const=default;
private:
    Notes notes_;
    std::size_t bytes_=0;
};

// One bounded own-show record per note. The body is hex UTF-8, so a literal
// newline/quote/command remains text and cannot inject a new show record.
// Call the reader only for an entire line beginning with "info-note ".
// Duplicate keys, malformed data and forbidden controls fail without mutation.
bool write_info_notes(std::ostream& out,const InfoNoteStore& store,std::string& error);
bool read_info_note_record(std::string_view line,InfoNoteStore& store,std::string& error);

enum class InfoLink { Selected, LastGo, CurrentCue, NextCue, NotLinked };
[[nodiscard]] const char* info_link_label(InfoLink link);
struct InfoContext {
    // All values supplied by the actual Console. A selected EMPTY executor
    // provides sequence 0, not a fictional sequence or stale wrapper.
    int selected_sequence=0,current_cue=0,next_cue=0;
    std::optional<InfoObjectKey> last_go_object;
};

struct InfoWindowState {
    InfoLink link=InfoLink::Selected;
    std::optional<InfoObjectKey> manual_target;
    bool pick_armed=false,link_menu_open=false,editor_focused=false;
    // Keep an edit bound to the exact displayed data object. A linking or
    // show change invalidates focus instead of writing to a new object.
    std::optional<InfoObjectKey> observed_target,editing_target;
    std::size_t caret=0,scroll_row=0,scroll_column=0;
    std::optional<std::size_t> selection_anchor;
    bool operator==(const InfoWindowState&)const=default;
};
[[nodiscard]] std::optional<InfoObjectKey> resolve_info_target(const InfoWindowState& state,
                                                             const InfoContext& context);
void info_sync_target(InfoWindowState& state,std::optional<InfoObjectKey> actual);
void info_set_link(InfoWindowState& state,InfoLink link);
void info_arm_pick(InfoWindowState& state);
void info_cancel_pick(InfoWindowState& state);
bool info_accept_pick(InfoWindowState& state,const InfoObjectKey& key);

// Actual object metadata supplied by integration. A missing object cannot be
// edited. For a native show whose notes are not decoded, notes_available=false
// advertises that uncertainty and blocks writes, instead of implying no note.
struct InfoPresentation {
    std::optional<InfoObjectKey> key;
    std::string title; // real object identity/name, complete title if known
    bool object_exists=false;
    bool notes_available=true,editable=true;
    std::string notice; // actual unresolved source metadata, not a fictional note
    [[nodiscard]] bool writable()const{return key&&key->valid()&&object_exists&&notes_available&&editable;}
};

struct InfoWindowLayout {
    Rect frame,title,options_ball,info,link,body,text,vscroll,hscroll,resize_grip;
    std::array<Rect,5> link_choices{};
    int font_height=10,char_width=7,line_height=13;
    std::size_t visible_rows=0,visible_columns=0;
    [[nodiscard]] bool valid()const{return !frame.empty()&&!text.empty();}
};
// Full window/frame, including title; do not pass only the body underneath
// another generic title. All coordinates derive from the measured 600x200
// 3.9 documentation, scale down for small widgets, and drive paint and hits.
[[nodiscard]] InfoWindowLayout info_window_layout(Rect frame);
enum class InfoHitKind { None, Title, Options, Pick, Link, LinkChoice, Text,
                         VerticalScroll, HorizontalScroll, Resize };
struct InfoWindowHit {
    InfoHitKind kind=InfoHitKind::None;
    int link_choice=-1;
    std::size_t caret=0;
    double fraction=0.;
};
[[nodiscard]] InfoWindowHit info_window_hit(const InfoWindowLayout& layout,
                                          const InfoWindowState& state,
                                          std::string_view note,int x,int y);
void info_scroll(InfoWindowState& state,const InfoWindowLayout& layout,
                 std::string_view note,int rows,int columns=0);
void info_scroll_to(InfoWindowState& state,const InfoWindowLayout& layout,
                    std::string_view note,InfoHitKind kind,double fraction);
bool info_focus_editor(InfoWindowState& state,const InfoNoteStore& notes,
                       const InfoPresentation& target,const InfoWindowLayout& layout,
                       std::size_t caret);
void info_blur_editor(InfoWindowState& state);
enum class InfoEditKey { Insert, Enter, Backspace, Delete, Left, Right, Up, Down,
                         Home, End, PageUp, PageDown, SelectAll, Escape };
struct InfoEditResult{bool consumed=false,changed=false,ok=true;std::string message;};
InfoEditResult info_edit_key(InfoWindowState& state,InfoNoteStore& notes,
                             const InfoPresentation& target,const InfoWindowLayout& layout,
                             InfoEditKey action,std::string_view text={},bool extend_selection=false);

void render_info_window(Surface& surface,const Theme& theme,const InfoWindowLayout& layout,
                        const InfoWindowState& state,const InfoPresentation& target,
                        const InfoNoteStore& notes);
} // namespace gma2port
