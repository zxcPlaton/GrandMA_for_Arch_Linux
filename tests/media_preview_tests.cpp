#include "gma2port/media_preview.hpp"
#include <cassert>
#include <cmath>
#include <array>
#include <zlib.h>
#include <iostream>
#include <sstream>
using namespace gma2port;
namespace {
std::shared_ptr<const ImageAsset> image(){
 // Independently generated two-by-two RGBA PNG: no source files or
 // vendor assets. Use production ImageAsset decoder, not a mock feed.
 std::vector<std::byte> png;
 const auto put=[&](unsigned n){png.push_back(std::byte(n&255u));};
 const auto be=[&](std::uint32_t n){put(n>>24);put(n>>16);put(n>>8);put(n);};
 for(unsigned n:std::array<unsigned,8>{137,80,78,71,13,10,26,10})put(n);
 const auto chunk=[&](const char* type,const std::vector<std::uint8_t>& payload){
   be(static_cast<std::uint32_t>(payload.size()));const auto at=png.size();
   for(int i=0;i<4;++i)put(static_cast<unsigned char>(type[i]));
   for(auto v:payload)put(v);
   const auto crc=crc32(0,reinterpret_cast<const Bytef*>(png.data()+at),static_cast<uInt>(4+payload.size()));be(crc);
 };
 chunk("IHDR",{0,0,0,2,0,0,0,2,8,6,0,0,0});
 const std::array<std::uint8_t,18> raw{0,255,0,0,255,0,255,0,255,0,0,0,255,255,255,255,255,128};
 std::vector<std::uint8_t> compressed(compressBound(raw.size()));uLongf size=compressed.size();assert(compress2(compressed.data(),&size,raw.data(),raw.size(),9)==Z_OK);compressed.resize(size);
 chunk("IDAT",compressed);chunk("IEND",{});
 auto result=decode_image_png(png);assert(result.asset);return result.asset;
}

std::pair<int,int> center(Rect r){assert(!r.empty());return {r.x+r.w/2,r.y+r.h/2};}
MediaPreviewResult citp(CitpViewerState& st,const MediaFrameHub& h,Rect f,std::int64_t now,Rect r){auto[x,y]=center(r);return citp_viewer_click(st,h,f,now,x,y,1);}
MediaPreviewResult pixel(PixelMapperStore& s,PixelMapperWindowState& st,const MediaFrameHub& h,Rect f,Rect r){auto[x,y]=center(r);return pixel_mapper_click(s,st,h,f,x,y,1);}
}
int main(){
 auto img=image();assert(valid_media_image(*img)&&media_pixel(*img,0,0)==0xff0000&&media_pixel(*img,1,1)==0x808080);
 MediaFrameHub hub;assert(!hub.receive(2,{img,1,100}).ok);
 assert(hub.set_local_image(1,"Synthetic still",img).ok&&hub.fresh(1,10000)&&hub.fps(1,10000)==0);
 assert(hub.configure_provider(2,"Authorized synthetic frames",MediaSourceKind::AuthorizedLayer,3).ok);
 assert(!hub.fresh(2,100)&&hub.receive(2,{img,1,100}).ok&&hub.receive(2,{img,2,200}).ok&&hub.receive(2,{img,3,300}).ok);
 assert(std::abs(hub.fps(2,300)-10)<1e-8&&!hub.receive(2,{img,3,350}).ok&&!hub.receive(2,{img,4,250}).ok&&!hub.fresh(2,2401));
 auto bad=std::make_shared<ImageAsset>();bad->width=bad->height=4096;assert(!hub.receive(2,{bad,4,400}).ok);
 CitpViewerState viewer;Rect frame{0,0,640,420};Theme theme;Surface s(640,420);
 auto l=citp_viewer_layout(frame,viewer);assert(!citp(viewer,hub,frame,400,l.transport).ok);
 assert(citp(viewer,hub,frame,400,l.options_key).ok);l=citp_viewer_layout(frame,viewer);
 auto request=citp(viewer,hub,frame,400,l.use_image);assert(request.ok&&request.request_image&&!viewer.running&&viewer.source==0);
 auto still=hub.add_local_image("Synthetic still",img);assert(still.ok&&still.source==1);
 assert(select_citp_source(viewer,hub,still.source).ok&&viewer.source==1&&!viewer.running);
 assert(citp(viewer,hub,frame,400,{l.rows.x,l.rows.y+l.row_h,l.rows.w,l.row_h}).ok&&viewer.source==2);
 assert(citp(viewer,hub,frame,400,l.close).ok);l=citp_viewer_layout(frame,viewer);
 assert(citp(viewer,hub,frame,400,l.transport).ok&&viewer.running);
 render_citp_viewer(s,theme,frame,hub,viewer,400);const auto [cx,cy]=center(l.video);assert(s.at(cx-20,cy-20)==0xff0000);
 assert(citp(viewer,hub,frame,400,l.transport).ok&&!viewer.running&&viewer.held);
 assert(hub.configure_provider(2,"Different explicit provider",MediaSourceKind::AuthorizedOutput,1).ok);
 render_citp_viewer(s,theme,frame,hub,viewer,400);assert(s.at(cx-20,cy-20)!=0xff0000); // stale selected generation cannot leak prior pixels
 PixelMapperStore store;PixelMapperWindowState st;l={};auto pl=pixel_mapper_layout(frame,st,store);
 assert(!pixel(store,st,hub,frame,pl.add_area).ok);
 assert(pixel(store,st,hub,frame,pl.setup).ok&&pixel(store,st,hub,frame,pl.add_area).ok&&st.area==1);
 pl=pixel_mapper_layout(frame,st,store);assert(pixel(store,st,hub,frame,pl.edit_area).ok&&st.editing==PixelEditKind::Area);
 pl=pixel_mapper_layout(frame,st,store);assert(pixel(store,st,hub,frame,pl.fields[1]).ok&&st.input_field==1);
 assert(pixel_mapper_input(st,"2.5",false,true,false).ok&&pixel_editor_set(st,2,"2.5").ok);
 assert(pixel(store,st,hub,frame,pl.accept).ok&&store.area(1)->width_m==2.5&&store.area(1)->height_m==2.5);
 pl=pixel_mapper_layout(frame,st,store);assert(pixel(store,st,hub,frame,pl.add_output).ok&&st.output==1);
 assert(pixel(store,st,hub,frame,pl.edit_output).ok&&st.editing==PixelEditKind::Output);
 pl=pixel_mapper_layout(frame,st,store);assert(pixel_editor_set(st,5,"2").ok&&pixel_editor_set(st,6,"2").ok);
 assert(!pixel_editor_set(st,6,"257").ok);assert(pixel(store,st,hub,frame,pl.accept).ok&&st.editing==PixelEditKind::None);
 pl=pixel_mapper_layout(frame,st,store);
 auto o=*store.output(1,1);assert(o.columns==2&&o.rows==2);
 auto colors=sample_pixel_preview(*img,o);assert((colors==std::vector<std::uint32_t>{0xff0000,0x00ff00,0x0000ff,0x808080}));
 auto pixel_request=pixel(store,st,hub,frame,pl.image_key);assert(pixel_request.ok&&pixel_request.request_image&&st.source==0);
 assert(select_pixel_source(st,hub,still.source).ok&&st.source==1);
 render_pixel_mapper(s,theme,frame,store,st,hub,500);
 auto rect=pixel_output_rect(pl,o);assert(s.at(rect.x+rect.w/4,rect.y+rect.h/4)==0xff0000);
 assert(pixel(store,st,hub,frame,pl.mode).ok&&st.move);
 auto [px,py]=center(rect);assert(pixel_mapper_drag(store,st,frame,px,py,px-rect.w/2,py-rect.h/2,true).ok);
 o=*store.output(1,1);assert(std::abs(o.w-.5)<.01&&std::abs(o.h-.5)<.01);
 auto reduced=pixel_output_rect(pl,o);auto [rx,ry]=center(reduced);
 assert(pixel_mapper_drag(store,st,frame,rx,ry,rx+rect.w/4,ry+rect.h/4).ok);
 o=*store.output(1,1);assert(std::abs(o.x-.25)<.01&&std::abs(o.y-.25)<.01);
 auto invalid=o;invalid.rows=257;assert(!store.update_output(1,invalid).ok&&*store.output(1,1)==o);
 SavedPixelPreview saved{store.areas()};std::string err;std::ostringstream out;assert(write_pixel_preview_records(out,saved,err));
 PixelPreviewRecords records;std::istringstream input(out.str());std::string line;while(std::getline(input,line))assert(records.read(line,err)==PixelRecordStatus::Accepted);
 assert(records.finish(err)&&records.data==saved);
 PixelPreviewRecords incomplete;assert(incomplete.read("pixel-preview-pool 1",err)==PixelRecordStatus::Accepted&&!incomplete.finish(err));
 pl=pixel_mapper_layout(frame,st,store);assert(pixel(store,st,hub,frame,pl.delete_output).ok&&!store.output(1,1));assert(pixel(store,st,hub,frame,pl.delete_area).ok&&store.areas().empty());
 std::cout<<"Media preview: explicit real frames and measured FPS/no stale source, local area/output geometry and actual RGB sampling, strict own persistence PASS\n";
}
