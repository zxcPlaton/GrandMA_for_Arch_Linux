#pragma once
#include "gma2port/console.hpp"
#include "gma2port/sequence_sheet_settings.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>
namespace gma2port {
enum class SequenceWindowKind { Content, Tracking };
enum class SequenceValueOrigin { Empty, Stored, Tracked, Blocked };
struct SequenceCellTarget {
    int sequence=0,cue=0;
    CueParameterKey parameter;
    bool operator==(const SequenceCellTarget&)const=default;
};
struct SequenceCellValue {std::optional<double> percent;SequenceValueOrigin origin=SequenceValueOrigin::Empty;};
struct SequenceSheetState {
    SequenceSheetSettings settings;
    std::size_t row=0,column=0;
    bool choosing_executor=false,replace_edit=true;
    std::optional<SequenceCellTarget> selected,editing;
    std::string edit_buffer;
    unsigned long previous_click=0;
};
struct SequenceAxis {
    std::string label;
    int cue=0,fixture=0;
    bool raw=false;
    std::string attribute;
    CueParameterKey parameter;
};
struct SequenceMatrix {
    SequenceWindowKind kind=SequenceWindowKind::Content;
    int executor=-1,sequence=0,cue=0,active_cue=0;
    bool vertical=false,include_tracking=false;
    std::string title,notice;
    std::vector<SequenceAxis> rows,columns;
    std::vector<int> assigned_executors;
    // A native stored DMX value may be displayed under a positively resolved
    // fixture/attribute. Editing must still address the exact stored channel.
    std::map<std::pair<std::size_t,std::size_t>,CueParameterKey> content_targets;
    bool content_exact_only=false;
    [[nodiscard]] std::optional<SequenceCellTarget> target(std::size_t row,std::size_t column)const;
};
// Pure view of the same stored cues and tracked_picture the playback engine
// uses. No fake live levels, no changing the programmer to inspect a cue.
[[nodiscard]] SequenceMatrix sequence_matrix(const Console&,const Programmer*,const SequenceSheetState&,SequenceWindowKind);
[[nodiscard]] SequenceCellValue sequence_cell_value(const Console&,const SequenceMatrix&,const SequenceCellTarget&,const CuePicture& tracking_picture);
struct SequenceSheetGeometry {
    Rect body,caption,header,rows;
    std::array<Rect,8> controls{};
    int label_width=0,column_width=80,row_height=18,visible_rows=0,visible_columns=0;
    [[nodiscard]] Rect cell(int row,int column)const;
};
[[nodiscard]] SequenceSheetGeometry sequence_sheet_geometry(Rect body);
void render_sequence_window(Surface&,const Theme&,Rect,const Console&,const Programmer*,const SequenceSheetState&,SequenceWindowKind);
struct SequenceSheetAction {bool consumed=false,ok=true;std::string message;};
SequenceSheetAction sequence_window_click(Console&,const Programmer*,SequenceSheetState&,SequenceWindowKind,
                                         Rect,int x,int y,int button,bool horizontal_scroll,unsigned long timestamp);
enum class SequenceEditKey { Insert, Backspace, Delete, Enter, Escape };
SequenceSheetAction sequence_window_edit_key(Console&,SequenceSheetState&,SequenceEditKey,std::string_view text={});
}
