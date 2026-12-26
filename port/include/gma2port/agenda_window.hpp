#pragma once
#include "gma2/container.hpp"
#include "gma2port/timecode_store.hpp"
#include "gma2port/surface.hpp"
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gma2port {
struct AgendaDate {int year=1970,month=1,day=1;bool operator==(const AgendaDate&)const=default;};
struct AgendaClock {AgendaDate date;int second=0;bool operator==(const AgendaClock&)const=default;};
enum class AgendaRepeat {None,Daily,Weekly,Monthly,Annually};
struct AgendaDefinition {
    AgendaDate first,last;
    int second=0;
    AgendaRepeat repeat=AgendaRepeat::None;
    TimecodeEvent event; // actual local executor operation, never native CMD
    std::string info;
    bool operator==(const AgendaDefinition&)const=default;
};
struct AgendaObject {
    unsigned slot=0;
    std::optional<AgendaDefinition> local; // native occupied slot, unknown body
    bool operator==(const AgendaObject&)const=default;
};
struct AgendaResult {bool ok=false;std::string message;};
[[nodiscard]] bool agenda_date_valid(AgendaDate);
[[nodiscard]] std::string agenda_date_text(AgendaDate);
[[nodiscard]] std::string agenda_time_text(int second);
[[nodiscard]] bool valid_agenda_definition(const AgendaDefinition&);
[[nodiscard]] bool agenda_occurs(const AgendaDefinition&,AgendaDate);

struct NativeAgenda {
    std::map<unsigned,AgendaObject> objects;
    bool complete=false;
    std::string diagnostic;
};
[[nodiscard]] NativeAgenda decode_native_agenda(const gma2::Container&);

class AgendaStore {
public:
    static constexpr unsigned max_objects=4096;
    [[nodiscard]] const std::map<unsigned,AgendaObject>& objects()const{return objects_;}
    [[nodiscard]] bool complete()const{return complete_;}
    [[nodiscard]] bool running()const{return running_;}
    [[nodiscard]] std::uint64_t revision()const{return revision_;}
    [[nodiscard]] const std::string& diagnostic()const{return diagnostic_;}
    [[nodiscard]] const AgendaObject* find(unsigned)const;
    AgendaResult replace(std::map<unsigned,AgendaObject>,bool complete=true);
    AgendaResult add(AgendaDefinition,unsigned requested=0);
    AgendaResult edit(unsigned,AgendaDefinition);
    AgendaResult erase(unsigned);
    AgendaResult start(AgendaClock);
    AgendaResult stop();
    [[nodiscard]] std::optional<TimecodeEvent> test(unsigned)const;
    using Dispatch=std::function<TimecodeResult(const TimecodeEvent&)>;
    void observe(AgendaClock,const Dispatch&);
private:
    std::map<unsigned,AgendaObject> objects_;
    bool complete_=true,running_=false;
    std::optional<std::int64_t> highwater_;
    std::uint64_t revision_=0;
    std::string diagnostic_;
};
struct SavedAgenda {std::map<unsigned,AgendaObject> objects;bool complete=true;bool operator==(const SavedAgenda&)const=default;};
enum class AgendaRecordStatus {NotMine,Accepted,Rejected};
struct AgendaRecords {
    bool seen=false;
    SavedAgenda data;
    AgendaRecordStatus read(std::string_view,std::string& error);
    [[nodiscard]] bool finish(std::string& error)const;
private:
    std::size_t expected_=0;
};
bool write_agenda_records(std::ostream&,const SavedAgenda&,std::string& error);

enum class AgendaMode{Week,Month,Year,Day};
enum class AgendaField{First,Last,Time,Repeat,Page,Executor,Action,Value,Info,Count};
struct AgendaWindowState {
    AgendaMode mode=AgendaMode::Week;
    std::optional<AgendaDate> date; // absent: follows today's date on first display
    bool all=false;
    unsigned selected=0;
    int scroll=0;
    bool editing=false;
    unsigned edit_slot=0;
    std::uint64_t edit_revision=0;
    AgendaDefinition draft;
    std::optional<AgendaField> input_field;
    std::string input;
    void cancel_transient(){editing=false;input_field.reset();input.clear();}
};
struct AgendaDayCell {Rect rect;AgendaDate date;};
struct AgendaWindowLayout {
    Rect frame,header,list_button,prev,next,today,mode,running,caption,calendar;
    std::vector<AgendaDayCell> days;
    Rect add,erase,edit,test,rows,editor,accept,cancel;
    std::vector<Rect> fields;
    int row_h=22;
};
[[nodiscard]] AgendaWindowLayout agenda_window_layout(Rect frame,const AgendaWindowState&,AgendaClock);
[[nodiscard]] std::vector<unsigned> agenda_visible_appointments(const AgendaStore&,const AgendaWindowState&,AgendaClock);
void render_agenda_window(Surface&,const Theme&,Rect,const AgendaStore&,const AgendaWindowState&,AgendaClock);
struct AgendaWindowAction {bool consumed=false,ok=true;std::optional<TimecodeEvent> test_event;std::string message;};
AgendaWindowAction agenda_window_click(AgendaStore&,AgendaWindowState&,Rect,AgendaClock,int x,int y,int button);
AgendaResult agenda_editor_set(AgendaWindowState&,AgendaField,std::string_view);
// Parent routes text/backspace/Return/Escape only when input_field exists.
AgendaWindowAction agenda_window_input(AgendaWindowState&,std::string_view text,bool backspace=false,bool commit=false,bool cancel=false);
}
