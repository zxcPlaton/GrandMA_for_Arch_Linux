#pragma once

#include "gma2/container.hpp"
#include "gma2port/pool.hpp"
#include "gma2port/stage_3d.hpp"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {

// Camera objects are virtual Stage viewpoints within the active user's
// profile, not camera feeds, physical DMX or a separate scene. The native
// controller/Step Through tail of class61 is not decoded; an imported
// perspective can be recalled, but its original control data is partial.
enum class CameraOrigin { Local, NativePerspective, NativeUnavailable, PortFactoryUnavailable };
struct CameraObject {
    int number=0;
    std::string name;
    std::optional<StageCamera> pose;
    CameraOrigin origin=CameraOrigin::Local;
    std::optional<std::uint32_t> native_type;
    std::optional<bool> step_through=true; // unknown for native until proven
    std::string diagnostic;
    bool operator==(const CameraObject&)const=default;
    [[nodiscard]] bool valid()const;
};
struct CameraResult {bool ok=false;std::string message;};

class CameraStore {
public:
    static constexpr int kMaxSlots=9999;
    [[nodiscard]] const std::map<int,CameraObject>& objects()const{return objects_;}
    [[nodiscard]] const CameraObject* find(int number)const;
    [[nodiscard]] int selected()const{return selected_;}
    [[nodiscard]] bool pool_complete()const{return pool_complete_;}
    [[nodiscard]] std::uint64_t revision()const{return revision_;}
    CameraResult replace(std::map<int,CameraObject>,int selected=0,bool complete=true);
    CameraResult select(int number);
    // Store is a real snapshot of the caller's active virtual Stage pose,
    // or of the selected camera if no Stage pose was supplied. It never
    // creates a fake feed or a fabricated viewpoint for an absent camera.
    CameraResult store(int number,std::optional<StageCamera> active_pose={},bool overwrite=false);
    CameraResult erase(int number);
    CameraResult copy(int from,int to,bool move=false);
    CameraResult label(int number,std::string name);
    CameraResult update_pose(int number,const StageCamera&);
    CameraResult set_step_through(int number,bool enabled);
    CameraResult step(int direction);
private:
    std::map<int,CameraObject> objects_;
    int selected_=0;
    bool pool_complete_=true;
    std::uint64_t revision_=0;
};

// Native Camera Pool is scoped to one explicitly chosen profile, as in the
// existing profile camera decoder. Numbering is the true sparse positional
// array, not the class ID or name. Unknown objects occupy their actual slot.
struct NativeCameraPool {
    std::map<int,CameraObject> objects;
    int selected=0;
    bool pool_complete=false;
    std::optional<std::uint32_t> source_default_index; // zero-based serialized index
    std::vector<std::string> diagnostics;
    std::size_t perspective_count=0,unavailable_count=0;
};
[[nodiscard]] NativeCameraPool decode_native_camera_pool(const gma2::Container&,unsigned profile_slot);
struct NativeCameraProfiles {
    std::map<unsigned,NativeCameraPool> profiles;
    bool complete=false; // profile collection framing, not each camera pool
};
[[nodiscard]] NativeCameraProfiles decode_native_camera_profiles(const gma2::Container&);
// Independent stock viewpoint construction from controlled geometric evidence.
[[nodiscard]] std::map<int,CameraObject> camera_factory_library();
[[nodiscard]] std::string camera_display_name(const CameraObject&);

// A Stage window's fixed camera number or Link Selected. The shared store is
// the pose authority; per-window rendering style is deliberately retained.
struct CameraLinkSettings {
    int fixed_slot=0; // 0=Link Selected, >0 fixed camera
    bool operator==(const CameraLinkSettings&)const=default;
    [[nodiscard]] bool valid()const{return fixed_slot>=0&&fixed_slot<=CameraStore::kMaxSlots;}
};
[[nodiscard]] int camera_link_slot(const CameraStore&,const CameraLinkSettings&);
[[nodiscard]] std::optional<StageCamera> camera_link_pose(const CameraStore&,const CameraLinkSettings&,bool wireframe);
CameraResult camera_link_update(CameraStore&,const CameraLinkSettings&,const StageCamera&);

struct CameraLinkChoice {int slot=0;std::string label;bool available=false;};
[[nodiscard]] std::vector<CameraLinkChoice> camera_link_choices(const CameraStore&);
struct CameraLinkMenuState {bool open=false;int scroll=0;};
struct CameraLinkMenuGeometry {Rect box,rows;int row_height=22;};
[[nodiscard]] CameraLinkMenuGeometry camera_link_menu_geometry(Rect frame,Rect anchor);
void render_camera_link_menu(Surface&,const Theme&,Rect frame,Rect anchor,const CameraStore&,const CameraLinkSettings&,const CameraLinkMenuState&);
struct CameraPoolAction {bool consumed=false,ok=true,keep_pending=false;std::string message;};
CameraPoolAction camera_link_menu_click(const CameraStore&,CameraLinkSettings&,CameraLinkMenuState&,Rect frame,Rect anchor,int x,int y,int button);

struct CameraPoolState {
    int first_slot=1;
    std::optional<int> copy_source;
    PendingVerb copy_verb=PendingVerb::None;
    std::uint64_t pending_revision=0;
    std::optional<int> pending_overwrite;
    std::optional<StageCamera> pending_pose;
    void cancel_transient(){copy_source.reset();copy_verb=PendingVerb::None;pending_revision=0;pending_overwrite.reset();pending_pose.reset();}
};
[[nodiscard]] int camera_pool_slot_at(Rect body,PoolGridShape,const CameraPoolState&,int x,int y);
void render_camera_pool(Surface&,const Theme&,Rect body,const CameraStore&,const CameraPoolState&,PoolGridShape={});
CameraPoolAction camera_pool_click(CameraStore&,CameraPoolState&,Rect body,PoolGridShape,int x,int y,int button,PendingVerb,
                                   std::optional<StageCamera> active_pose={});

} // namespace gma2port
