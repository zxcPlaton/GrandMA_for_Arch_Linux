#pragma once
#include <cstddef>
namespace gma2port {
enum class SequenceSheetLink { Selected, NotLinked, LastGo };
enum class SequenceCueMode { Current, Previous, Next, Manual };
// Persistent display settings only. Runtime selection, editor, live cue and
// scrolling are deliberately not part of a saved View.
struct SequenceSheetSettings {
    SequenceSheetLink link=SequenceSheetLink::Selected;
    SequenceCueMode cue_mode=SequenceCueMode::Current;
    int executor_slot=-1;
    int manual_cue=0;
    bool tracking=false, cue_only=false, selection_only=false, auto_scroll=true, vertical=false;
    bool operator==(const SequenceSheetSettings&) const=default;
    [[nodiscard]] bool valid()const{
        return static_cast<int>(link)>=0&&static_cast<int>(link)<=2&&
            static_cast<int>(cue_mode)>=0&&static_cast<int>(cue_mode)<=3&&
            executor_slot>=-1&&executor_slot<=100000&&manual_cue>=0;
    }
};
}
