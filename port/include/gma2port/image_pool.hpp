#pragma once
#include "gma2/container.hpp"
#include "gma2port/pool.hpp"
#include "gma2port/surface.hpp"
#include "gma2port/theme.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gma2port {
// Decoded local pixels, not a path or a vendor asset catalogue. Metadata and
// ancillary profiles are never executed/decompressed. Raw PNG is kept for
// explicit own-format persistence, never emitted to a device or network.
struct ImageAsset {
    unsigned width=0,height=0;
    std::vector<std::uint8_t> rgba;
    std::vector<std::byte> encoded_png;
    [[nodiscard]] std::size_t memory_bytes()const{return rgba.size()+encoded_png.size();}
};
inline constexpr unsigned kImageMaxDimension=4096;
inline constexpr std::size_t kImageMaxPixels=4u*1024u*1024u,
    kImageMaxEncoded=8u*1024u*1024u,kImagePoolMaxBytes=64u*1024u*1024u;
struct ImageDecodeResult {
    std::shared_ptr<const ImageAsset> asset;
    std::string diagnostic;
};
[[nodiscard]] ImageDecodeResult decode_image_png(std::span<const std::byte>);
struct ImagePoolObject {
    unsigned slot=0;
    std::string name;
    bool native=false; // native records remain read-only in this port
    std::shared_ptr<const ImageAsset> asset;
    std::string diagnostic; // unavailable body, never fake image
    bool locked=false; // local user lock; imported native identity is independently immutable
};
struct NativeImagePool {
    enum class State { Missing,Unsupported,Corrupt,Ok } state=State::Missing;
    std::map<unsigned,ImagePoolObject> objects;
    std::size_t decoded=0,unavailable=0;
    std::string diagnostic;
};
[[nodiscard]] NativeImagePool decode_native_images(const gma2::Container&);
struct ImagePoolResult {bool ok=false;std::string message;};
class ImagePoolStore {
public:
    static constexpr unsigned max_objects=9999;
    [[nodiscard]] const auto& objects()const{return objects_;}
    [[nodiscard]] const ImagePoolObject* find(unsigned)const;
    [[nodiscard]] unsigned selected()const{return selected_;}
    [[nodiscard]] bool pool_complete()const{return pool_complete_;}
    [[nodiscard]] std::size_t memory_bytes()const;
    void reset(){*this=ImagePoolStore{};}
    [[nodiscard]] ImagePoolResult restore(std::map<unsigned,ImagePoolObject>,bool complete,unsigned selected=0);
    // Explicit, caller-selected local image only. No path is retained or
    // followed during rendering/loading. Malformed files never replace data.
    [[nodiscard]] ImagePoolResult import_file(unsigned,const std::filesystem::path&);
    [[nodiscard]] ImagePoolResult import_png(unsigned,std::string name,std::span<const std::byte>);
    [[nodiscard]] ImagePoolResult select(unsigned);
    [[nodiscard]] ImagePoolResult label(unsigned,std::string);
    [[nodiscard]] ImagePoolResult set_locked(unsigned,bool);
    [[nodiscard]] ImagePoolResult erase(unsigned);
    [[nodiscard]] ImagePoolResult copy(unsigned from,unsigned to);
private:
    std::map<unsigned,ImagePoolObject> objects_;
    unsigned selected_=0;
    bool pool_complete_=true;
};
struct ImagePoolWindowState {int first_slot=1;std::optional<unsigned> copy_source;void cancel_transient(){copy_source.reset();}};
[[nodiscard]] unsigned image_pool_slot_at(Rect body,PoolGridShape,const ImagePoolWindowState&,int x,int y);
void render_image_pool(Surface&,const Theme&,Rect,const ImagePoolStore&,const ImagePoolWindowState&,PoolGridShape={});
struct ImagePoolAction {
    bool consumed=false,ok=true,keep_pending=false;
    std::optional<unsigned> request_import; // explicit caller file picker only
    std::string message;
};
[[nodiscard]] ImagePoolAction image_pool_click(ImagePoolStore&,ImagePoolWindowState&,Rect,PoolGridShape,
                                             int x,int y,int button,PendingVerb);
} // namespace gma2port

