#pragma once

#include "gma2/container.hpp"
#include "gma2port/effect.hpp"
#include "gma2port/pool.hpp"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {

enum class FormOrigin { Local, PortFactoryApproximation, NativeFactoryApproximation, NativeUnavailable, PortFactoryUnavailable };
enum class FormPointMode { Linear, Step };
struct FormPoint {
    float phase=0,value=.5f;
    bool operator==(const FormPoint&)const=default;
};
// Exact serialized native point geometry in source order. The flags and
// multi-graph interpolation are opaque; these points are display/evidence,
// never implicitly sorted or converted to EffectCurveSegments.
struct NativeFormPoint {float x=0,y=0;std::uint32_t opaque_flag=0;bool operator==(const NativeFormPoint&)const=default;};
struct NativeFormGraph {std::string name;std::vector<NativeFormPoint> points;bool operator==(const NativeFormGraph&)const=default;};
struct FormObject {
    int number=0;
    std::string name;
    FormOrigin origin=FormOrigin::Local;
    std::vector<gma2::EffectCurveSegment> curve; // actual scalar engine input
    std::vector<FormPoint> points; // only actual locally authored points
    std::vector<NativeFormGraph> native_graphs; // proven source point records, not usable segments
    FormPointMode point_mode=FormPointMode::Linear;
    std::string engine_alias; // existing factory name only when exact equivalent
    std::string diagnostic;
    [[nodiscard]] bool available()const{return !curve.empty();}
    [[nodiscard]] bool locked()const{return origin!=FormOrigin::Local;}
    [[nodiscard]] bool valid()const;
    bool operator==(const FormObject&)const;
};
struct FormResult {bool ok=false;std::string message;};
[[nodiscard]] std::optional<std::vector<gma2::EffectCurveSegment>> form_curve_from_points(const std::vector<FormPoint>&,FormPointMode);
[[nodiscard]] bool valid_form_curve(const std::vector<gma2::EffectCurveSegment>&);

class FormStore {
public:
    static constexpr int kMaxSlots=9999;
    static constexpr std::size_t kMaxPoints=256,kMaxSegments=1024;
    [[nodiscard]] const std::map<int,FormObject>& objects()const{return objects_;}
    [[nodiscard]] const FormObject* find(int number)const;
    [[nodiscard]] int selected()const{return selected_;}
    [[nodiscard]] bool pool_complete()const{return pool_complete_;}
    [[nodiscard]] std::uint64_t revision()const{return revision_;}
    FormResult replace(std::map<int,FormObject>,int selected=0,bool complete=true);
    FormResult select(int number);
    FormResult store_points(int number,std::vector<FormPoint>,FormPointMode,bool overwrite=false);
    FormResult store_curve(int number,std::vector<gma2::EffectCurveSegment>,std::string alias={},bool overwrite=false);
    FormResult erase(int number);
    FormResult copy(int from,int to,bool move=false);
    FormResult label(int number,std::string name);
    // Real selected scalar authored Effect: replacing its curve does not
    // restart a stopped effect. Custom curve application requires a caller
    // that can persist the exact segment vector in the own-show writer.
    FormResult apply_to_effect(EffectEngine&,int effect_number,int form_number,bool allow_custom=false);
private:
    std::map<int,FormObject> objects_;
    int selected_=0;
    bool pool_complete_=true;
    std::uint64_t revision_=0;
};

// Origin-aware local library from actual supported port curve factories,
// using original stock slots only where independently established. Native
// custom graph data is never reconstructed from a name alone.
[[nodiscard]] std::map<int,FormObject> form_factory_library();

struct NativeForms {
    std::map<int,FormObject> objects;
    bool pool_complete=false;
    std::vector<std::string> diagnostics;
    std::size_t approximated=0,unavailable=0;
};
[[nodiscard]] NativeForms decode_native_forms(const gma2::Container&);

struct FormPoolState {
    int first_slot=1;
    std::optional<int> copy_source;
    PendingVerb copy_verb=PendingVerb::None;
    std::uint64_t pending_revision=0;
    int edit_slot=0; // 0=closed
    FormPointMode draft_mode=FormPointMode::Linear;
    std::vector<FormPoint> draft_points;
    void cancel_transient(){copy_source.reset();copy_verb=PendingVerb::None;pending_revision=0;edit_slot=0;draft_points.clear();}
};
struct FormEditorGeometry {
    Rect box,graph,linear,step,new_graph,apply,cancel;
};
[[nodiscard]] FormEditorGeometry form_editor_geometry(Rect body);
[[nodiscard]] int form_pool_slot_at(Rect body,PoolGridShape,const FormPoolState&,int x,int y);
void render_form_pool(Surface&,const Theme&,Rect body,const FormStore&,const FormPoolState&,PoolGridShape={});
struct FormPoolAction {
    bool consumed=false,ok=true,keep_pending=false;
    int apply_slot=0; // actual curve recall requested; caller routes to selected Effect
    std::string message;
};
FormPoolAction form_pool_click(FormStore&,FormPoolState&,Rect body,PoolGridShape,int x,int y,int button,PendingVerb);

} // namespace gma2port
