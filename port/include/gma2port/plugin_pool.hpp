#pragma once
#include "gma2/container.hpp"
#include "gma2port/pool.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <filesystem>
#include <map>
#include <optional>
#include <string>
namespace gma2port {
// No imported plug-in is executed. The current portable build has no
// isolated Lua runtime / MA API. A user may import and inspect explicitly
// chosen local script text; it remains inert, not a substitute Macro.
struct PluginPoolObject { unsigned slot=0;std::string name;bool native=false,locked=false;std::optional<std::string> source;std::string diagnostic;bool operator==(const PluginPoolObject&)const=default;};
struct PluginPoolResult {bool ok=false;std::string message;};
struct NativePluginPool {enum class State{Missing,Unsupported,Corrupt,Ok} state=State::Missing;std::map<unsigned,PluginPoolObject> objects;std::string diagnostic;};
[[nodiscard]] NativePluginPool decode_native_plugins(const gma2::Container&);
class PluginPoolStore {
public:
 static constexpr unsigned max_slots=9999;static constexpr std::size_t max_source=256*1024,max_pool_bytes=16*1024*1024;
 [[nodiscard]] const std::map<unsigned,PluginPoolObject>& objects()const{return objects_;}
 [[nodiscard]] const PluginPoolObject* find(unsigned)const;
 [[nodiscard]] unsigned selected()const{return selected_;}
 [[nodiscard]] bool complete()const{return complete_;}
 PluginPoolResult restore(std::map<unsigned,PluginPoolObject>,bool complete,unsigned selected=0);
 PluginPoolResult select(unsigned);
 PluginPoolResult import_file(unsigned,const std::filesystem::path& explicitly_chosen_file);
 PluginPoolResult put_local(unsigned,std::string name,std::string source,bool replace=false);
 PluginPoolResult erase(unsigned);
 PluginPoolResult copy(unsigned from,unsigned to);
 PluginPoolResult label(unsigned,std::string name);
 [[nodiscard]] PluginPoolResult run(unsigned)const;
private:
 std::map<unsigned,PluginPoolObject> objects_;unsigned selected_=0;bool complete_=true;
};
struct PluginPoolWindowState {int first_slot=1;std::optional<unsigned> copy_source;};
struct PluginPoolAction {bool consumed=false,ok=true,keep_pending=false;std::optional<unsigned> request_import;std::string message;};
void render_plugin_pool(Surface&,const Theme&,Rect body,const PluginPoolStore&,const PluginPoolWindowState&,PoolGridShape={});
PluginPoolAction plugin_pool_click(PluginPoolStore&,PluginPoolWindowState&,Rect body,PoolGridShape,int,int,int,PendingVerb);
}
