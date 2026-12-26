#pragma once
#include "gma2port/image_pool.hpp"
#include <cstdint>
#include <deque>
#include <functional>
#include <iosfwd>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gma2port {
// Explicit in-process preview input, not a discovery, network, camera,
// media-server or output protocol. A caller must choose each authorized
// provider and supply real decoded pixels with actual receipt timestamps.
enum class MediaSourceKind {StillImage,AuthorizedLayer,AuthorizedOutput};
struct MediaFrame {
    std::shared_ptr<const ImageAsset> image;
    std::uint64_t sequence=0;
    std::int64_t received_ms=0; // monotonic, same clock supplied by caller
};
struct MediaSource {
    unsigned id=0;
    std::string label;
    MediaSourceKind kind=MediaSourceKind::StillImage;
    unsigned stream=0;
    std::optional<MediaFrame> frame;
    std::deque<std::int64_t> receipts;
    std::uint64_t generation=0;
};
struct MediaPreviewResult {bool ok=false;std::string message;bool request_image=false;unsigned source=0;};
class MediaFrameHub {
public:
    static constexpr unsigned max_sources=32;
    static constexpr std::int64_t stale_ms=2000;
    [[nodiscard]] const std::map<unsigned,MediaSource>& sources()const{return sources_;}
    [[nodiscard]] const MediaSource* find(unsigned)const;
    MediaPreviewResult set_local_image(unsigned,std::string,std::shared_ptr<const ImageAsset>);
    // Explicit user-selected decoded Image Pool object. Allocates/reuses a
    // local provider ID; no file lookup, device access or auto-activation.
    MediaPreviewResult add_local_image(std::string,std::shared_ptr<const ImageAsset>);
    MediaPreviewResult configure_provider(unsigned,std::string,MediaSourceKind,unsigned stream);
    MediaPreviewResult receive(unsigned,MediaFrame);
    MediaPreviewResult remove(unsigned);
    [[nodiscard]] bool fresh(unsigned,std::int64_t now)const;
    [[nodiscard]] double fps(unsigned,std::int64_t now)const;
    void clear(){sources_.clear();}
private:
    std::map<unsigned,MediaSource> sources_;
    std::uint64_t generation_=0;
};
[[nodiscard]] bool valid_media_image(const ImageAsset&);
[[nodiscard]] std::uint32_t media_pixel(const ImageAsset&,unsigned x,unsigned y);
void render_media_image(Surface&,Rect,const ImageAsset&);

struct CitpViewerState {
    unsigned source=0,requested_fps=15;
    std::uint64_t source_generation=0;
    bool running=false,options=false;
    int first_source=0;
    std::optional<MediaFrame> held;
    void reset(){*this=CitpViewerState{};}
};
struct CitpViewerLayout {Rect frame,header,options_key,fps,transport,caption,video,chooser,rows,target,use_image,close;int row_h=24;};
[[nodiscard]] CitpViewerLayout citp_viewer_layout(Rect,const CitpViewerState&);
void render_citp_viewer(Surface&,const Theme&,Rect,const MediaFrameHub&,const CitpViewerState&,std::int64_t now);
MediaPreviewResult citp_viewer_click(CitpViewerState&,const MediaFrameHub&,Rect,std::int64_t now,int x,int y,int button);
MediaPreviewResult select_citp_source(CitpViewerState&,const MediaFrameHub&,unsigned);

struct PixelOutput {
    unsigned id=0;
    std::string name;
    double x=0,y=0,w=1,h=1; // normalized rectangle of physical area
    unsigned columns=8,rows=8; // preview pixels ONLY, no DMX mapping
    bool operator==(const PixelOutput&)const=default;
};
struct PixelArea {
    unsigned id=0;
    std::string name;
    double width_m=1,height_m=1;
    std::map<unsigned,PixelOutput> outputs;
    bool operator==(const PixelArea&)const=default;
};
struct SavedPixelPreview {std::map<unsigned,PixelArea> areas;bool operator==(const SavedPixelPreview&)const=default;};
class PixelMapperStore {
public:
    static constexpr unsigned max_areas=128,max_outputs=128,max_pixels=16384;
    [[nodiscard]] const std::map<unsigned,PixelArea>& areas()const{return areas_;}
    [[nodiscard]] const PixelArea* area(unsigned)const;
    [[nodiscard]] const PixelOutput* output(unsigned,unsigned)const;
    [[nodiscard]] std::uint64_t revision()const{return revision_;}
    MediaPreviewResult replace(std::map<unsigned,PixelArea>);
    MediaPreviewResult add_area(unsigned, std::string name={},double width=1,double height=1);
    MediaPreviewResult update_area(unsigned,std::string,double width,double height);
    MediaPreviewResult erase_area(unsigned);
    MediaPreviewResult add_output(unsigned area,PixelOutput);
    MediaPreviewResult update_output(unsigned area,PixelOutput);
    MediaPreviewResult erase_output(unsigned area,unsigned output);
private:
    std::map<unsigned,PixelArea> areas_;
    std::uint64_t revision_=0;
};
[[nodiscard]] bool valid_pixel_output(const PixelOutput&);
[[nodiscard]] std::vector<std::uint32_t> sample_pixel_preview(const ImageAsset&,const PixelOutput&);
enum class PixelRecordStatus {NotMine,Accepted,Rejected};
struct PixelPreviewRecords {
    bool seen=false;SavedPixelPreview data;
    PixelRecordStatus read(std::string_view,std::string&);
    [[nodiscard]] bool finish(std::string&)const;
private:
    std::size_t expected_=0;
    std::map<unsigned,std::size_t> outputs_;
};
bool write_pixel_preview_records(std::ostream&,const SavedPixelPreview&,std::string&);
enum class PixelEditKind {None,Area,Output};
struct PixelMapperWindowState {
    unsigned area=0,output=0,source=0;
    std::uint64_t source_generation=0;
    bool setup=false,grid=false,areas_outputs=true,move=false;
    int area_scroll=0,output_scroll=0;
    PixelEditKind editing=PixelEditKind::None;
    std::uint64_t edit_revision=0;
    PixelArea draft_area;
    PixelOutput draft_output;
    std::optional<unsigned> input_field;
    std::string input;
    void cancel_editor(){editing=PixelEditKind::None;input_field.reset();input.clear();}
    void reset(){*this=PixelMapperWindowState{};}
};
struct PixelMapperLayout {
    Rect frame,header,setup,view,mode,areas_key,source_key,image_key,caption,sidebar,area_rows,output_rows,add_area,edit_area,delete_area,add_output,edit_output,delete_output,canvas,area_rect,editor,accept,cancel;
    std::vector<Rect> fields;
    int row_h=21;
};
[[nodiscard]] PixelMapperLayout pixel_mapper_layout(Rect,const PixelMapperWindowState&,const PixelMapperStore&);
[[nodiscard]] Rect pixel_output_rect(const PixelMapperLayout&,const PixelOutput&);
void render_pixel_mapper(Surface&,const Theme&,Rect,const PixelMapperStore&,const PixelMapperWindowState&,const MediaFrameHub&,std::int64_t now);
MediaPreviewResult pixel_mapper_click(PixelMapperStore&,PixelMapperWindowState&,const MediaFrameHub&,Rect,int x,int y,int button);
MediaPreviewResult select_pixel_source(PixelMapperWindowState&,const MediaFrameHub&,unsigned);
// Actual Setup drag translates/resizes selected output in normalized area
// coordinates. Input uses an explicit begin/end gesture, not a fake click.
MediaPreviewResult pixel_mapper_drag(PixelMapperStore&,PixelMapperWindowState&,Rect,int x0,int y0,int x1,int y1,bool resize=false);
MediaPreviewResult pixel_editor_set(PixelMapperWindowState&,unsigned field,std::string_view value);
MediaPreviewResult pixel_mapper_input(PixelMapperWindowState&,std::string_view text,bool backspace=false,bool commit=false,bool cancel=false);
}
