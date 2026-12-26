#pragma once

#include "gma2port/pool.hpp"
#include "gma2port/programmer.hpp"
#include "gma2port/surface.hpp"
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {

class Console;
class ImagePoolStore;
struct ImageAsset;

// Layout is an authored 2D object, independent of Stage (3D), patch positions,
// programmer values, and the saved screen arrangement. This model does not
// interpret any raw MA binary fields; only a verified native decoder may
// supply resolved references/geometry. See LayoutCompleteness below.
enum class LayoutElementKind { Fixture, RawChannel, Text, Rectangle, Unresolved, Image };
enum class LayoutCompleteness { Complete, Partial, Unavailable };

struct LayoutElement {
    std::uint32_t element_id=0; // stable inside this layout, not a fixture ID
    LayoutElementKind kind=LayoutElementKind::Fixture;
    // Fixture is a resolved internal fixture key. RawChannel is U1 raw DMX,
    // ONLY when that namespace is actually in use by the programmer.
    // Image is a local authored Image Pool slot, no programmer target.
    // Unknown native references must be Unresolved, never a guessed ID.
    int target=0;
    int display_id=0; // optional confirmed author-facing ID
    double x=0,y=0,width=1,height=1; // center and extent in layout units
    std::string label; // actual text/name, or native diagnostic for Unresolved
    std::uint32_t fill=0x303030,outline=0x808080,text_color=0xffffff;
    bool show_id=true;
    bool operator==(const LayoutElement&)const=default;
    [[nodiscard]] bool valid()const;
};

struct LayoutObject {
    int number=0;
    std::string name;
    std::vector<LayoutElement> elements; // correct paint/selection order
    std::uint32_t background=0;
    bool marker_visible=true;
    double grid_x=1,grid_y=1,snap_x=.5,snap_y=.5;
    bool snap=true;
    // Partial layouts may show only verified elements. Unavailable layouts
    // are not empty. Refuse editing either until their meaning is decoded;
    // do not silently discard unknown geometry or references.
    LayoutCompleteness completeness=LayoutCompleteness::Complete;
    std::size_t unknown_items=0;
    std::string diagnostic;
    bool operator==(const LayoutObject&)const=default;
    [[nodiscard]] bool valid()const;
};

struct LayoutResult {bool ok=false;std::string message;};
enum class LayoutStoreMethod { CreateOnly, Merge, Overwrite };

class LayoutStore {
public:
    static constexpr int kMaxLayouts=9999;
    static constexpr std::size_t kMaxElements=4096;
    [[nodiscard]] const std::map<int,LayoutObject>& objects()const{return objects_;}
    [[nodiscard]] const LayoutObject* find(int number)const;
    [[nodiscard]] int selected()const{return selected_;}
    [[nodiscard]] bool pool_complete()const{return pool_complete_;}
    [[nodiscard]] std::uint64_t revision()const{return revision_;}
    // New/own show: pool_complete true. For native sources without proven
    // pool framing, false distinguishes an unknown slot from a known empty slot.
    LayoutResult replace(std::map<int,LayoutObject> objects,int selected=0,bool pool_complete=true);
    LayoutResult select(int number);
    LayoutResult store(int number,const Programmer&,const PatchTable&,LayoutStoreMethod=LayoutStoreMethod::CreateOnly);
    LayoutResult erase(int number);
    LayoutResult copy(int from,int to,bool move=false);
    LayoutResult label(int number,std::string name);
    // Geometry-edit API and supported locally authored text/rectangle elements.
    // Reject invalid or stale IDs transactionally; never touch programmer/patch.
    LayoutResult insert_element(int number,LayoutElement);
    LayoutResult move_elements(int number,const std::vector<std::uint32_t>& ids,double dx,double dy);
    LayoutResult resize_elements(int number,const std::vector<std::uint32_t>& ids,double dw,double dh);
    LayoutResult erase_elements(int number,const std::vector<std::uint32_t>& ids);
private:
    std::map<int,LayoutObject> objects_;
    int selected_=0;
    bool pool_complete_=true;
    std::uint64_t revision_=0;
};

enum class LayoutTool { Select, Move };
struct LayoutViewSettings {
    int linked_layout=0; // -1=unknown native link, 0=Link Selected, >0 fixed slot
    bool auto_fit=true;
    // Camera center in layout coordinates; zoom is pixels/unit per shorter
    // canvas extent, so resizing a screen preserves the same world view.
    double center_x=0,center_y=0,zoom=1;
    LayoutTool tool=LayoutTool::Select;
    bool operator==(const LayoutViewSettings&)const=default;
    [[nodiscard]] bool valid()const;
};

enum class LayoutDragMode { None, SelectBox, Pan, SetupMove };
struct LayoutViewState {
    LayoutViewSettings settings;
    // Setup is transient; setup selection is independent of the programmer and
    // never persisted as part of a named View. Keep stable element IDs.
    bool setup=false,link_menu=false;
    int link_scroll=0,bound_layout=0;
    std::uint64_t bound_revision=0;
    std::vector<std::uint32_t> setup_selection;
    LayoutDragMode drag=LayoutDragMode::None;
    int start_x=0,start_y=0,last_x=0,last_y=0;
    double drag_scale=1,drag_center_x=0,drag_center_y=0;
    int drag_layout=0;
    std::uint64_t drag_revision=0;
    bool additive=false;
    std::optional<std::uint32_t> hit_at_press;
    unsigned pending_image_slot=0;
    std::shared_ptr<const ImageAsset> pending_image_asset; // transient explicit captured selection
    void cancel_transient();
};

struct LayoutWindowGeometry {
    Rect frame,title,canvas,notice,zoom_bar;
    Rect layer_label,edit,frame_tool,setup,link,move_select,zoom_fit,zoom_in,zoom_out;
    Rect menu,menu_rows;
    int menu_row_height=22;
};
[[nodiscard]] LayoutWindowGeometry layout_window_geometry(Rect frame,const LayoutViewState&);
[[nodiscard]] int layout_view_number(const LayoutStore&,const LayoutViewState&);

struct LayoutTransform {
    Rect canvas;
    double center_x=0,center_y=0,pixels_per_unit=1;
    [[nodiscard]] std::pair<double,double> world(int px,int py)const;
    [[nodiscard]] Rect project(const LayoutElement&)const;
};
[[nodiscard]] LayoutTransform layout_transform(Rect canvas,const LayoutObject*,const LayoutViewSettings&);
[[nodiscard]] std::optional<std::uint32_t> layout_hit(const LayoutObject&,const LayoutTransform&,int x,int y);
[[nodiscard]] std::vector<std::uint32_t> layout_lasso(const LayoutObject&,const LayoutTransform&,Rect);
// Intensity from the same final software DMX picture as the monitor, not
// from guessed fixture values. Unknown/unresolved targets return no value.
[[nodiscard]] std::optional<double> layout_element_intensity(const Console&,const LayoutElement&);

enum class LayoutPointerPhase { Press, Motion, Release, WheelUp, WheelDown };
struct LayoutWindowAction {bool consumed=false,ok=true;std::string message;};
// Caller must route motion/release after a consumed press to this same
// window until drag==None; this is ordinary pointer capture, not a separate
// hardware or output path. Ctrl/additive preserves selection order.
LayoutWindowAction layout_view_pointer(LayoutStore&,Console&,Programmer&,LayoutViewState&,Rect frame,
                                       LayoutPointerPhase,int x,int y,int button=1,bool additive=false,const ImagePoolStore* images=nullptr);
void render_layout_view(Surface&,const Theme&,Rect frame,const LayoutStore&,const Console&,const Programmer*,const LayoutViewState&,const ImagePoolStore* images=nullptr);

struct LayoutPoolState {
    int first_slot=1;
    std::optional<int> copy_source;
    PendingVerb copy_verb=PendingVerb::None;
    std::optional<int> pending_store;
    std::uint64_t pending_revision=0;
    ObjectKind pending_kind=ObjectKind::None;
    std::vector<int> pending_selection;
    void cancel_transient(){copy_source.reset();copy_verb=PendingVerb::None;pending_store.reset();pending_revision=0;pending_kind=ObjectKind::None;pending_selection.clear();}
};
struct LayoutPoolAction {
    bool consumed=false,ok=true,keep_pending=false;
    std::string message;
    // Edit Layout selects the object; caller can open its existing Layout View
    // in Setup. No pretend dialog if the caller does not implement that route.
    bool request_setup=false;
};
[[nodiscard]] int layout_pool_slot_at(Rect body,PoolGridShape,const LayoutPoolState&,int x,int y);
void render_layout_pool(Surface&,const Theme&,Rect body,const LayoutStore&,const LayoutPoolState&,PoolGridShape={});
LayoutPoolAction layout_pool_click(LayoutStore&,const Programmer&,const PatchTable&,LayoutPoolState&,Rect body,
                                   PoolGridShape,int x,int y,int button,PendingVerb,const Console* access=nullptr);

} // namespace gma2port
