#include "gma2port/media_preview.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <charconv>
#include <iomanip>
#include <limits>
#include <locale>
#include <set>
#include <sstream>

namespace gma2port {
namespace {
MediaPreviewResult yes(std::string s={}){return {true,std::move(s)};}
MediaPreviewResult no(std::string s){return {false,std::move(s)};}
bool name_ok(std::string_view s){return s.size()<=128&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});}
bool source_id(unsigned n){return n>0&&n<=9999;}
bool near_unit(double x){return std::isfinite(x)&&x>=0&&x<=1;}
bool valid_area_size(double n){return std::isfinite(n)&&n>=.001&&n<=10000.;}
std::size_t memory(const std::map<unsigned,MediaSource>& sources,unsigned excluding=0){
    std::size_t total=0;std::set<const ImageAsset*> seen;
    for(const auto& [n,s]:sources)if(n!=excluding&&s.frame&&s.frame->image&&seen.insert(s.frame->image.get()).second)total+=s.frame->image->memory_bytes();
    return total;
}
std::string kind_name(MediaSourceKind k){return k==MediaSourceKind::StillImage?"Still image":k==MediaSourceKind::AuthorizedLayer?"Layer":"Output";}
void text(Surface&s,Rect r,std::string label,std::uint32_t color,bool center=false){
    if(r.h<8||r.w<6)return;
    while(!label.empty()&&Surface::text_width(label,1)>r.w)label.pop_back();
    if(label.empty())return;
    if(center)s.text_centered(r.x,r.y+(r.h-7)/2,r.w,label,color,1);else s.text(r.x+1,r.y+(r.h-7)/2,label,color,1);
}
void key(Surface&s,const Theme&t,Rect r,std::string label,bool active=false,bool enabled=true){
    if(r.empty())return;
    s.fill_rect(r.x,r.y,r.w,r.h,active?t.tab_selected:t.panel_dark);s.frame_rect(r.x,r.y,r.w,r.h,t.frame);
    text(s,{r.x+2,r.y+1,std::max(0,r.w-4),std::max(0,r.h-2)},std::move(label),enabled?t.text:t.text_muted,true);
}
std::string source_name(const MediaSource* src){return !src?"No configured source":src->label+" "+kind_name(src->kind)+(src->kind==MediaSourceKind::StillImage?"":" "+std::to_string(src->stream));}
std::string rounded(double v,int precision=2){std::ostringstream o;o.imbue(std::locale::classic());o<<std::fixed<<std::setprecision(precision)<<v;return o.str();}
unsigned next_free(const auto& objects,unsigned limit){unsigned n=1;while(n<=limit&&objects.count(n))++n;return n<=limit?n:0;}
constexpr std::array<const char*,3> area_fields{{"Name","Width m","Height m"}};
constexpr std::array<const char*,7> output_fields{{"Name","X (0-1)","Y (0-1)","Width (0-1)","Height (0-1)","Pixel columns","Pixel rows"}};
std::string pixel_field_name(PixelEditKind k,unsigned i){return k==PixelEditKind::Area?area_fields.at(i):output_fields.at(i);}
std::string pixel_field_value(const PixelMapperWindowState& st,unsigned i){
    if(st.editing==PixelEditKind::Area){if(i==0)return st.draft_area.name;return rounded(i==1?st.draft_area.width_m:st.draft_area.height_m,3);}
    const auto& o=st.draft_output;
    switch(i){case 0:return o.name;case 1:return rounded(o.x,3);case 2:return rounded(o.y,3);case 3:return rounded(o.w,3);case 4:return rounded(o.h,3);case 5:return std::to_string(o.columns);case 6:return std::to_string(o.rows);default:return {};}
}
bool real_number(std::string_view s,double& v){if(s.empty())return false;auto r=std::from_chars(s.data(),s.data()+s.size(),v);return r.ec==std::errc{}&&r.ptr==s.data()+s.size()&&std::isfinite(v);}
void pixel_field_step(PixelMapperWindowState& st,unsigned i,int dir){
    if(st.editing==PixelEditKind::Area){
        if(i==1)st.draft_area.width_m=std::clamp(st.draft_area.width_m+dir*.1,.001,10000.);
        if(i==2)st.draft_area.height_m=std::clamp(st.draft_area.height_m+dir*.1,.001,10000.);
        return;
    }
    auto& o=st.draft_output;
    if(i==1)o.x=std::clamp(o.x+dir*.05,0.,std::max(0.,1-o.w));
    if(i==2)o.y=std::clamp(o.y+dir*.05,0.,std::max(0.,1-o.h));
    if(i==3)o.w=std::clamp(o.w+dir*.05,.001,std::max(.001,1-o.x));
    if(i==4)o.h=std::clamp(o.h+dir*.05,.001,std::max(.001,1-o.y));
    if(i==5)o.columns=static_cast<unsigned>(std::clamp(static_cast<int>(o.columns)+dir,1,static_cast<int>(std::min(256u,PixelMapperStore::max_pixels/o.rows))));
    if(i==6)o.rows=static_cast<unsigned>(std::clamp(static_cast<int>(o.rows)+dir,1,static_cast<int>(std::min(256u,PixelMapperStore::max_pixels/o.columns))));
}
bool valid_area(const PixelArea& a){
    if(!a.id||a.id>PixelMapperStore::max_areas||!name_ok(a.name)||!valid_area_size(a.width_m)||!valid_area_size(a.height_m)||a.outputs.size()>PixelMapperStore::max_outputs)return false;
    for(const auto& [n,o]:a.outputs)if(n!=o.id||!valid_pixel_output(o))return false;
    return true;
}
}
bool valid_media_image(const ImageAsset& a){
    return a.width&&a.height&&a.width<=kImageMaxDimension&&a.height<=kImageMaxDimension&&
           static_cast<std::size_t>(a.width)*a.height<=kImageMaxPixels&&
           a.rgba.size()==static_cast<std::size_t>(a.width)*a.height*4&&a.encoded_png.size()<=kImageMaxEncoded;
}
std::uint32_t media_pixel(const ImageAsset& a,unsigned x,unsigned y){
    if(x>=a.width||y>=a.height)return 0;
    const auto n=(static_cast<std::size_t>(y)*a.width+x)*4;
    if(n+3>=a.rgba.size())return 0;
    const auto alpha=static_cast<unsigned>(a.rgba[n+3]);const auto r=static_cast<unsigned>(a.rgba[n])*alpha/255,g=static_cast<unsigned>(a.rgba[n+1])*alpha/255,b=static_cast<unsigned>(a.rgba[n+2])*alpha/255;
    return (r<<16)|(g<<8)|b;
}
void render_media_image(Surface&s,Rect r,const ImageAsset&a){
    if(r.empty()||!valid_media_image(a))return;
    const double scale=std::min(static_cast<double>(r.w)/a.width,static_cast<double>(r.h)/a.height);
    const int w=std::max(1,static_cast<int>(a.width*scale)),h=std::max(1,static_cast<int>(a.height*scale)),bx=r.x+(r.w-w)/2,by=r.y+(r.h-h)/2;
    const int x0=std::max(0,bx),x1=std::min(s.width(),bx+w),y0=std::max(0,by),y1=std::min(s.height(),by+h);
    for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x)s.fill_rect(x,y,1,1,media_pixel(a,static_cast<unsigned>((static_cast<std::int64_t>(x-bx)*a.width)/w),static_cast<unsigned>((static_cast<std::int64_t>(y-by)*a.height)/h)));
}
const MediaSource* MediaFrameHub::find(unsigned n)const{auto p=sources_.find(n);return p==sources_.end()?nullptr:&p->second;}
MediaPreviewResult MediaFrameHub::set_local_image(unsigned id,std::string label,std::shared_ptr<const ImageAsset> image){
    if(!source_id(id)||!name_ok(label)||!image||!valid_media_image(*image)||(!find(id)&&sources_.size()>=max_sources)||memory(sources_,id)+image->memory_bytes()>kImagePoolMaxBytes)return no("Invalid or oversized local image source");
    MediaSource s{id,std::move(label),MediaSourceKind::StillImage,0,MediaFrame{std::move(image),0,0},{},++generation_};sources_.insert_or_assign(id,std::move(s));return {true,"Local still image configured",false,id};
}
MediaPreviewResult MediaFrameHub::add_local_image(std::string label,std::shared_ptr<const ImageAsset> image){
    if(!image||!valid_media_image(*image)||!name_ok(label))return no("Select an available decoded Image Pool object");
    for(const auto&[id,s]:sources_)if(s.kind==MediaSourceKind::StillImage&&s.label==label&&s.frame&&s.frame->image==image)return {true,"Selected existing local still image",false,id};
    if(sources_.size()>=max_sources)return no("Local source limit reached; remove a preview source first");
    unsigned id=1;while(sources_.count(id))++id;
    return set_local_image(id,std::move(label),std::move(image));
}
MediaPreviewResult MediaFrameHub::configure_provider(unsigned id,std::string label,MediaSourceKind kind,unsigned stream){
    if(!source_id(id)||!name_ok(label)||label.empty()||(kind!=MediaSourceKind::AuthorizedLayer&&kind!=MediaSourceKind::AuthorizedOutput)||stream==0||stream>9999||(!find(id)&&sources_.size()>=max_sources))return no("Invalid explicitly configured frame provider");
    sources_.insert_or_assign(id,MediaSource{id,std::move(label),kind,stream,{},{},++generation_});
    return yes("Local frame provider configured; CITP transport not implemented");
}
MediaPreviewResult MediaFrameHub::receive(unsigned id,MediaFrame frame){
    auto it=sources_.find(id);if(it==sources_.end()||it->second.kind==MediaSourceKind::StillImage||!frame.image||!valid_media_image(*frame.image)||frame.received_ms<0||!frame.sequence)return no("Frame source not configured or invalid decoded pixels");
    auto& s=it->second;
    if(s.frame&&(frame.sequence<=s.frame->sequence||frame.received_ms<=s.frame->received_ms))return no("Duplicate or backward frame receipt");
    if(memory(sources_,id)+frame.image->memory_bytes()>kImagePoolMaxBytes)return no("Preview frame memory limit");
    s.receipts.push_back(frame.received_ms);while(s.receipts.size()>120||frame.received_ms-s.receipts.front()>1000)s.receipts.pop_front();s.frame=std::move(frame);
    return yes("Actual frame received");
}
MediaPreviewResult MediaFrameHub::remove(unsigned n){return sources_.erase(n)?yes("Preview source removed"):no("No configured source");}
bool MediaFrameHub::fresh(unsigned id,std::int64_t now)const{
    const auto*s=find(id);if(!s||!s->frame||!s->frame->image)return false;
    return s->kind==MediaSourceKind::StillImage||(now>=s->frame->received_ms&&now-s->frame->received_ms<=stale_ms);
}
double MediaFrameHub::fps(unsigned id,std::int64_t now)const{
    const auto*s=find(id);if(!s||s->kind==MediaSourceKind::StillImage||!fresh(id,now)||s->receipts.size()<2)return 0;
    auto first=std::lower_bound(s->receipts.begin(),s->receipts.end(),now-1000);if(first==s->receipts.end())return 0;
    const auto count=std::distance(first,s->receipts.end());const auto elapsed=s->receipts.back()-*first;if(count<2||elapsed<=0)return 0;
    return 1000.*static_cast<double>(count-1)/static_cast<double>(elapsed);
}
CitpViewerLayout citp_viewer_layout(Rect frame,const CitpViewerState& st){
    CitpViewerLayout l;l.frame=frame;if(frame.w<180||frame.h<75)return l;
    l.header={frame.x+1,frame.y+1,frame.w-2,24};auto h=l.header;const int cw=std::min(108,std::max(62,h.w/4));
    l.options_key={h.x,h.y,24,h.h};l.transport={h.x+h.w-cw,h.y,cw,h.h};l.fps={l.transport.x-cw,h.y,cw-1,h.h};
    l.caption={h.x+25,h.y,std::max(0,l.fps.x-h.x-25),h.h};l.video={frame.x+1,h.y+h.h+1,frame.w-2,frame.h-h.h-3};
    if(st.options){const int w=std::min(l.video.w-8,520),height=std::min(l.video.h-8,300);if(w>=150&&height>=70){
        l.chooser={l.video.x+(l.video.w-w)/2,l.video.y+(l.video.h-height)/2,w,height};l.rows={l.chooser.x+3,l.chooser.y+22,w-6,height-49};
        l.target={l.chooser.x+3,l.chooser.y+height-24,w/3-5,21};l.use_image={l.chooser.x+w/3+1,l.chooser.y+height-24,w/3-3,21};l.close={l.chooser.x+2*w/3+1,l.chooser.y+height-24,w-2*w/3-4,21};}}
    return l;
}
void render_citp_viewer(Surface&s,const Theme&t,Rect frame,const MediaFrameHub& hub,const CitpViewerState& st,std::int64_t now){
    if(frame.empty())return;
    s.fill_rect(frame.x,frame.y,frame.w,frame.h,t.well);s.frame_rect(frame.x,frame.y,frame.w,frame.h,t.frame);
    const auto l=citp_viewer_layout(frame,st);if(l.header.empty()){text(s,frame,"CITP window too small",t.text_dim,true);return;}
    s.fill_rect(l.header.x,l.header.y,l.header.w,l.header.h,t.panel_dark);key(s,t,l.options_key,"O",st.options);
    const auto* src=hub.find(st.source);if(src&&src->generation!=st.source_generation)src=nullptr;
    text(s,l.caption,"CITP - "+source_name(src),t.text);
    key(s,t,l.fps,rounded(st.running&&src?hub.fps(st.source,now):0.,1)+" / "+std::to_string(st.requested_fps)+" FPS");
    key(s,t,l.transport,st.running?"Stop":"Start",st.running);
    auto image=src&&st.running&&hub.fresh(st.source,now)?src->frame->image:src&&!st.running&&st.held?st.held->image:nullptr;
    if(image)render_media_image(s,l.video,*image);
    else text(s,l.video,src?"No fresh decoded frame":"No source - CITP/MSEX transport unavailable",t.text_dim,true);
    if(image){text(s,{l.video.x+2,l.video.y+l.video.h-15,l.video.w-4,14},src&&src->kind==MediaSourceKind::StillImage?"LOCAL STILL IMAGE":st.running?"LOCAL AUTHORIZED FRAME":"PAUSED LOCAL FRAME",t.accent_dark);}
    if(st.options&&!l.chooser.empty()){
        s.fill_rect(l.chooser.x,l.chooser.y,l.chooser.w,l.chooser.h,t.panel);s.frame_rect(l.chooser.x,l.chooser.y,l.chooser.w,l.chooser.h,t.accent_dark);
        text(s,{l.chooser.x+3,l.chooser.y+1,l.chooser.w-6,20},"Configured local sources - no network discovery",t.text);
        const int rows=l.rows.h/l.row_h,first=std::clamp(st.first_source,0,std::max(0,static_cast<int>(hub.sources().size())-rows));auto it=hub.sources().begin();std::advance(it,first);
        for(int i=0;i<rows&&it!=hub.sources().end();++i,++it){const Rect r{l.rows.x,l.rows.y+i*l.row_h,l.rows.w,l.row_h-1};key(s,t,r,"",it->first==st.source);text(s,{r.x+2,r.y+1,r.w-4,r.h-2},source_name(&it->second)+(hub.fresh(it->first,now)?" - received":" - no frame"),t.text);}
        key(s,t,l.target,"Target "+std::to_string(st.requested_fps)+" FPS");key(s,t,l.use_image,"Use Image");key(s,t,l.close,"Close");
    }
}
MediaPreviewResult select_citp_source(CitpViewerState& st,const MediaFrameHub& hub,unsigned id){
    const auto* src=hub.find(id);if(!src)return no("No configured local source");
    st.source=id;st.source_generation=src->generation;st.running=false;st.held.reset();
    return {true,"Local source selected; press Start to view",false,id};
}
MediaPreviewResult citp_viewer_click(CitpViewerState& st,const MediaFrameHub& hub,Rect frame,std::int64_t now,int x,int y,int button){
    if(!frame.contains(x,y))return no("Outside CITP window");
    const auto l=citp_viewer_layout(frame,st);
    const auto fps_step=[&](){constexpr std::array<unsigned,5> allowed{5,10,15,20,30};auto it=std::upper_bound(allowed.begin(),allowed.end(),st.requested_fps);st.requested_fps=it==allowed.end()?allowed.front():*it;return yes("Local requested FPS; no protocol request transmitted");};
    if(st.options){
        if(button==4||button==5){st.first_source=std::clamp(st.first_source+(button==5?1:-1),0,std::max(0,static_cast<int>(hub.sources().size())-l.rows.h/l.row_h));return yes();}
        if(button!=1)return yes();
        if(l.close.contains(x,y)||l.options_key.contains(x,y)){st.options=false;return yes();}
        if(l.target.contains(x,y))return fps_step();
        if(l.use_image.contains(x,y))return {true,"Use the selected decoded Image Pool object",true,0};
        if(l.rows.contains(x,y)){const int index=st.first_source+(y-l.rows.y)/l.row_h;if(index>=0&&index<static_cast<int>(hub.sources().size())){auto it=hub.sources().begin();std::advance(it,index);return select_citp_source(st,hub,it->first);}}
        return yes();
    }
    if(button!=1)return yes();
    if(l.options_key.contains(x,y)){st.options=true;return yes();}
    if(l.fps.contains(x,y))return fps_step();
    if(l.transport.contains(x,y)){
        const auto* src=hub.find(st.source);if(src&&src->generation!=st.source_generation)src=nullptr;
        if(st.running){
            if(src&&hub.fresh(st.source,now))st.held=src->frame;else st.held.reset();
            st.running=false;return yes("Local preview stopped");
        }
        if(!src)return no("Choose a configured decoded frame source; CITP transport unavailable");
        st.running=true;st.held.reset();return yes("Local preview started");
    }
    return yes();
}
bool valid_pixel_output(const PixelOutput& o){
    constexpr double eps=1e-9;
    return o.id&&o.id<=PixelMapperStore::max_outputs&&name_ok(o.name)&&near_unit(o.x)&&near_unit(o.y)&&near_unit(o.w)&&near_unit(o.h)&&o.w>=.001&&o.h>=.001&&
           o.x+o.w<=1+eps&&o.y+o.h<=1+eps&&o.columns&&o.rows&&o.columns<=256&&o.rows<=256&&o.columns*o.rows<=PixelMapperStore::max_pixels;
}
const PixelArea* PixelMapperStore::area(unsigned n)const{auto p=areas_.find(n);return p==areas_.end()?nullptr:&p->second;}
const PixelOutput* PixelMapperStore::output(unsigned a,unsigned n)const{auto*p=area(a);if(!p)return nullptr;auto it=p->outputs.find(n);return it==p->outputs.end()?nullptr:&it->second;}
MediaPreviewResult PixelMapperStore::replace(std::map<unsigned,PixelArea> areas){
    std::size_t total=0;for(const auto&[n,a]:areas){if(a.id!=n||!valid_area(a))return no("Invalid local preview area");total+=a.outputs.size();if(total>4096)return no("Preview output budget");}
    areas_=std::move(areas);++revision_;return yes("Local pixel preview geometry restored");
}
MediaPreviewResult PixelMapperStore::add_area(unsigned n,std::string name,double w,double h){
    if(!n)n=next_free(areas_,max_areas);
    if(name.empty())name="Area "+std::to_string(n);
    PixelArea a{n,std::move(name),w,h,{}};
    if(area(n)||!valid_area(a))return no("Invalid or occupied local preview area");
    areas_.emplace(n,std::move(a));++revision_;return yes("Local Area "+std::to_string(n)+" added");
}
MediaPreviewResult PixelMapperStore::update_area(unsigned n,std::string name,double w,double h){
    auto it=areas_.find(n);if(it==areas_.end())return no("Local area missing");auto a=it->second;a.name=std::move(name);a.width_m=w;a.height_m=h;
    if(!valid_area(a))return no("Invalid area geometry");
    it->second=std::move(a);++revision_;return yes("Local area geometry edited");
}
MediaPreviewResult PixelMapperStore::erase_area(unsigned n){if(!areas_.erase(n))return no("Local area missing");++revision_;return yes("Deleted local area and preview outputs");}
MediaPreviewResult PixelMapperStore::add_output(unsigned n,PixelOutput o){
    auto it=areas_.find(n);if(it==areas_.end())return no("Select a local area");if(!o.id)o.id=next_free(it->second.outputs,max_outputs);if(o.name.empty())o.name="Output "+std::to_string(o.id);
    std::size_t total=0;for(const auto& [id,a]:areas_){(void)id;total+=a.outputs.size();}
    if(total>=4096||output(n,o.id)||!valid_pixel_output(o))return no("Invalid or occupied local output geometry");
    it->second.outputs.emplace(o.id,std::move(o));++revision_;return yes("Local preview output added");
}
MediaPreviewResult PixelMapperStore::update_output(unsigned n,PixelOutput o){
    auto it=areas_.find(n);if(it==areas_.end()||!output(n,o.id)||!valid_pixel_output(o))return no("Invalid local output geometry");
    it->second.outputs.insert_or_assign(o.id,std::move(o));++revision_;return yes("Local preview output edited");
}
MediaPreviewResult PixelMapperStore::erase_output(unsigned n,unsigned o){
    auto it=areas_.find(n);if(it==areas_.end()||!it->second.outputs.erase(o))return no("Local output missing");
    ++revision_;return yes("Local preview output deleted");
}
std::vector<std::uint32_t> sample_pixel_preview(const ImageAsset& image,const PixelOutput& o){
    if(!valid_media_image(image)||!valid_pixel_output(o))return {};
    std::vector<std::uint32_t> pixels;pixels.reserve(o.rows*o.columns);
    for(unsigned row=0;row<o.rows;++row)for(unsigned col=0;col<o.columns;++col){
        const auto nx=o.x+o.w*(col+.5)/o.columns,ny=o.y+o.h*(row+.5)/o.rows;
        const unsigned x=std::min(image.width-1,static_cast<unsigned>(nx*image.width)),y=std::min(image.height-1,static_cast<unsigned>(ny*image.height));
        pixels.push_back(media_pixel(image,x,y));
    }
    return pixels;
}
PixelRecordStatus PixelPreviewRecords::read(std::string_view line,std::string& error){
    auto bad=[&](std::string why){error=std::move(why);return PixelRecordStatus::Rejected;};
    if(line.size()>4096){if(line.starts_with("pixel-preview-"))return bad("Pixel preview record too long");return PixelRecordStatus::NotMine;}
    std::istringstream in{std::string(line)};in.imbue(std::locale::classic());std::string tag;in>>tag;
    if(tag!="pixel-preview-pool"&&tag!="pixel-preview-area"&&tag!="pixel-preview-output")return PixelRecordStatus::NotMine;
    auto done=[&](){in>>std::ws;return in.eof()&&!in.bad();};auto name=[&](std::string& n){in>>std::ws;return in.peek()=='"'&&bool(in>>std::quoted(n))&&name_ok(n);};
    if(tag=="pixel-preview-pool"){if(seen||!(in>>expected_)||expected_>PixelMapperStore::max_areas||!done())return bad("Invalid preview header");seen=true;return PixelRecordStatus::Accepted;}
    if(!seen)return bad("Preview data before header");
    if(tag=="pixel-preview-area"){
        PixelArea a;std::size_t count=0;if(data.areas.size()>=expected_||!(in>>a.id>>a.width_m>>a.height_m>>count)||count>PixelMapperStore::max_outputs||!name(a.name)||!done()||!valid_area(a)||data.areas.count(a.id))return bad("Invalid preview area");
        outputs_[a.id]=count;data.areas.emplace(a.id,std::move(a));return PixelRecordStatus::Accepted;
    }
    unsigned area=0;PixelOutput o;
    if(!(in>>area>>o.id>>o.x>>o.y>>o.w>>o.h>>o.columns>>o.rows)||!data.areas.count(area)||data.areas.at(area).outputs.size()>=outputs_.at(area)||
       data.areas.at(area).outputs.count(o.id)||!name(o.name)||!done()||!valid_pixel_output(o))return bad("Invalid preview output");
    data.areas.at(area).outputs.emplace(o.id,std::move(o));return PixelRecordStatus::Accepted;
}
bool PixelPreviewRecords::finish(std::string& error)const{
    if(data.areas.size()!=expected_){error="Truncated preview areas";return false;}
    for(const auto& [id,a]:data.areas)if(a.outputs.size()!=outputs_.at(id)){error="Truncated preview outputs";return false;}
    PixelMapperStore check;const auto r=check.replace(data.areas);error=r.ok?std::string{}:r.message;return r.ok;
}
bool write_pixel_preview_records(std::ostream& out,const SavedPixelPreview& saved,std::string& error){
    PixelMapperStore check;auto result=check.replace(saved.areas);if(!result.ok){error=result.message;return false;}
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::setprecision(std::numeric_limits<double>::max_digits10)<<"pixel-preview-pool "<<saved.areas.size()<<'\n';
    for(const auto& [id,a]:saved.areas){s<<"pixel-preview-area "<<id<<' '<<a.width_m<<' '<<a.height_m<<' '<<a.outputs.size()<<' '<<std::quoted(a.name)<<'\n';
        for(const auto& [n,o]:a.outputs)s<<"pixel-preview-output "<<id<<' '<<n<<' '<<o.x<<' '<<o.y<<' '<<o.w<<' '<<o.h<<' '<<o.columns<<' '<<o.rows<<' '<<std::quoted(o.name)<<'\n';}
    out<<s.str();if(!out){error="Preview write failed";return false;}error.clear();return true;
}
PixelMapperLayout pixel_mapper_layout(Rect frame,const PixelMapperWindowState& st,const PixelMapperStore& store){
    PixelMapperLayout l;l.frame=frame;if(frame.w<240||frame.h<120)return l;
    l.header={frame.x+1,frame.y+1,frame.w-2,24};auto h=l.header;const int cw=std::min(92,std::max(36,h.w/8));
    l.setup={h.x,h.y,cw-1,h.h};l.view={h.x+cw,h.y,cw-1,h.h};l.mode={h.x+2*cw,h.y,cw-1,h.h};l.areas_key={h.x+3*cw,h.y,cw-1,h.h};l.source_key={h.x+4*cw,h.y,cw-1,h.h};l.image_key={h.x+5*cw,h.y,cw-1,h.h};l.caption={h.x+6*cw,h.y,std::max(0,h.w-6*cw),h.h};
    Rect body{frame.x+1,h.y+h.h+1,frame.w-2,frame.h-h.h-3};
    if(st.areas_outputs){
        const int sw=std::min(220,std::max(100,body.w/3));l.sidebar={body.x,body.y,sw,body.h};const int half=body.h/2,rh=22;
        l.area_rows={body.x+1,body.y+14,sw-2,std::max(0,half-rh-15)};l.add_area={body.x+1,body.y+half-rh,sw/3-2,rh-1};l.edit_area={body.x+sw/3,body.y+half-rh,sw/3-1,rh-1};l.delete_area={body.x+2*sw/3,body.y+half-rh,sw-2*sw/3-1,rh-1};
        l.output_rows={body.x+1,body.y+half+14,sw-2,std::max(0,body.h-half-rh-15)};l.add_output={body.x+1,body.y+body.h-rh,sw/3-2,rh-1};l.edit_output={body.x+sw/3,body.y+body.h-rh,sw/3-1,rh-1};l.delete_output={body.x+2*sw/3,body.y+body.h-rh,sw-2*sw/3-1,rh-1};
        body.x+=sw+2;body.w-=sw+2;
    }
    l.canvas=body;
    if(const auto*a=store.area(st.area);a&&!st.grid){
        const auto scale=std::min((body.w-12)/a->width_m,(body.h-22)/a->height_m);
        if(scale>0){const int w=std::max(1,static_cast<int>(a->width_m*scale)),height=std::max(1,static_cast<int>(a->height_m*scale));l.area_rect={body.x+(body.w-w)/2,body.y+(body.h-height)/2,w,height};}
    }
    if(st.editing!=PixelEditKind::None){
        const int fields=st.editing==PixelEditKind::Area?3:7;
        const int w=std::min(frame.w-8,440),height=std::min(frame.h-8,fields*28+54);
        if(w>=180&&height>=fields*16+50){
            l.editor={frame.x+(frame.w-w)/2,frame.y+(frame.h-height)/2,w,height};const int row=(height-48)/fields;
            for(int i=0;i<fields;++i)l.fields.push_back({l.editor.x+3,l.editor.y+20+i*row,w-6,row-1});
            l.accept={l.editor.x+3,l.editor.y+height-24,w/2-5,21};l.cancel={l.editor.x+w/2+1,l.editor.y+height-24,w-w/2-4,21};
        }
    }
    return l;
}
Rect pixel_output_rect(const PixelMapperLayout& l,const PixelOutput& o){
    if(l.area_rect.empty()||!valid_pixel_output(o))return {};
    const auto a=l.area_rect;const int x=a.x+static_cast<int>(std::lround(o.x*a.w)),y=a.y+static_cast<int>(std::lround(o.y*a.h));
    return {x,y,std::max(1,a.x+static_cast<int>(std::lround((o.x+o.w)*a.w))-x),std::max(1,a.y+static_cast<int>(std::lround((o.y+o.h)*a.h))-y)};
}
void render_pixel_mapper(Surface&s,const Theme&t,Rect frame,const PixelMapperStore& store,const PixelMapperWindowState& st,const MediaFrameHub& hub,std::int64_t now){
    if(frame.empty())return;
    s.fill_rect(frame.x,frame.y,frame.w,frame.h,t.well);s.frame_rect(frame.x,frame.y,frame.w,frame.h,t.frame);
    const auto l=pixel_mapper_layout(frame,st,store);if(l.header.empty()){text(s,frame,"Pixel Mapper window too small",t.text_dim,true);return;}
    s.fill_rect(l.header.x,l.header.y,l.header.w,l.header.h,t.panel_dark);
    key(s,t,l.setup,"Setup",st.setup);key(s,t,l.view,st.grid?"Grid":"Graph");key(s,t,l.mode,st.move?"Move":"Select",st.move);key(s,t,l.areas_key,"Areas/Outputs",st.areas_outputs);
    key(s,t,l.source_key,st.source?"Source "+std::to_string(st.source):"Source -");key(s,t,l.image_key,"Use Image");text(s,l.caption,"LOCAL PREVIEW",t.accent);
    const auto*a=store.area(st.area);
    if(!l.sidebar.empty()){
        s.fill_rect(l.sidebar.x,l.sidebar.y,l.sidebar.w,l.sidebar.h,t.panel_dark);const auto half=l.sidebar.h/2;
        text(s,{l.sidebar.x+2,l.sidebar.y,l.sidebar.w-4,14},"Areas",t.text);text(s,{l.sidebar.x+2,l.sidebar.y+half,l.sidebar.w-4,14},"Outputs",t.text);
        const auto list=[&](const auto& items,Rect r,int scroll,unsigned selected){
            const int rows=r.h/l.row_h,first=std::clamp(scroll,0,std::max(0,static_cast<int>(items.size())-rows));auto it=items.begin();std::advance(it,first);
            for(int i=0;i<rows&&it!=items.end();++i,++it){Rect row{r.x,r.y+i*l.row_h,r.w,l.row_h-1};key(s,t,row,"",it->first==selected);text(s,{row.x+2,row.y+1,row.w-4,row.h-2},std::to_string(it->first)+" "+it->second.name,t.text);}
        };
        list(store.areas(),l.area_rows,st.area_scroll,st.area);if(a)list(a->outputs,l.output_rows,st.output_scroll,st.output);
        key(s,t,l.add_area,"Add",false,st.setup);key(s,t,l.edit_area,"Edit",false,st.setup&&a);key(s,t,l.delete_area,"Delete",false,st.setup&&a);key(s,t,l.add_output,"Add",false,st.setup&&a);key(s,t,l.edit_output,"Edit",false,st.setup&&store.output(st.area,st.output));key(s,t,l.delete_output,"Delete",false,st.setup&&store.output(st.area,st.output));
    }
    s.fill_rect(l.canvas.x,l.canvas.y,l.canvas.w,l.canvas.h,0x303030);
    if(!a){text(s,l.canvas,"No local Areas - VPU/device mapping unavailable",t.text_dim,true);return;}
    auto* src=hub.find(st.source);if(src&&src->generation!=st.source_generation)src=nullptr;
    const auto image=src&&hub.fresh(st.source,now)?src->frame->image:nullptr;
    if(st.grid){
        text(s,{l.canvas.x+2,l.canvas.y+1,l.canvas.w-4,16},a->name+" "+rounded(a->width_m)+" x "+rounded(a->height_m)+" m; local geometry",t.text);
        int y=l.canvas.y+20;
        for(const auto& [id,o]:a->outputs){if(y+18>l.canvas.y+l.canvas.h)break;const Rect r{l.canvas.x+1,y,l.canvas.w-2,17};key(s,t,r,"",st.output==id);text(s,r,std::to_string(id)+" "+o.name+"  "+rounded(o.x)+","+rounded(o.y)+" "+rounded(o.w)+"x"+rounded(o.h)+"  "+std::to_string(o.columns)+"x"+std::to_string(o.rows),t.text);y+=18;}
    }else if(!l.area_rect.empty()){
        const auto r=l.area_rect;s.fill_rect(r.x,r.y,r.w,r.h,0x464646);
        for(int i=0;i<=10;++i){s.fill_rect(r.x+i*(r.w-1)/10,r.y,1,r.h,0x606060);s.fill_rect(r.x,r.y+i*(r.h-1)/10,r.w,1,0x606060);}
        bool limited=false;
        if(image){
            // Preview sampling only; cap rendered mosaic work independently
            // of authored size. No destination bytes are sent to any device.
            std::size_t remaining=262144;
            for(const auto& [id,o]:a->outputs){
                const auto dest=pixel_output_rect(l,o);if(dest.empty())continue;
                const auto pixels=static_cast<std::size_t>(o.columns)*o.rows;if(pixels>remaining){limited=true;continue;}remaining-=pixels;
                const auto colors=sample_pixel_preview(*image,o);
                for(unsigned row=0;row<o.rows;++row)for(unsigned col=0;col<o.columns;++col){const int x=dest.x+static_cast<int>(col*dest.w/o.columns),y=dest.y+static_cast<int>(row*dest.h/o.rows),x2=dest.x+static_cast<int>((col+1)*dest.w/o.columns),y2=dest.y+static_cast<int>((row+1)*dest.h/o.rows);if(x2>x&&y2>y)s.fill_rect(x,y,x2-x,y2-y,colors[static_cast<std::size_t>(row)*o.columns+col]);}
                (void)id;
            }
        }
        for(const auto& [id,o]:a->outputs){
            const auto dest=pixel_output_rect(l,o);s.frame_rect(dest.x,dest.y,dest.w,dest.h,id==st.output?t.accent:t.frame);
            text(s,{dest.x+2,dest.y+1,dest.w-4,std::min(13,dest.h-2)},std::to_string(id)+" "+o.name,t.text);
        }
        text(s,{l.canvas.x+1,l.canvas.y+l.canvas.h-12,l.canvas.w-2,11},image?(limited?"LOCAL PREVIEW - sample budget reached":"LOCAL PIXEL PREVIEW - no device output"):"No fresh local frame - geometry only",t.text);
    }
    if(st.editing!=PixelEditKind::None&&!l.editor.empty()){
        s.fill_rect(l.editor.x,l.editor.y,l.editor.w,l.editor.h,t.panel);s.frame_rect(l.editor.x,l.editor.y,l.editor.w,l.editor.h,t.accent_dark);
        text(s,{l.editor.x+2,l.editor.y+1,l.editor.w-4,18},st.editing==PixelEditKind::Area?"Edit local Area":"Edit local preview Output",t.text,true);
        for(unsigned i=0;i<l.fields.size();++i){auto r=l.fields[i];Rect value{r.x+21,r.y,r.w-42,r.h};
            key(s,t,{r.x,r.y,20,r.h},"-");key(s,t,{r.x+r.w-20,r.y,20,r.h},"+");key(s,t,value,"",st.input_field==i);
            text(s,value,pixel_field_name(st.editing,i)+": "+(st.input_field==i?st.input:pixel_field_value(st,i)),t.text);
        }
        key(s,t,l.accept,"Apply");key(s,t,l.cancel,"Cancel");
    }

}
MediaPreviewResult select_pixel_source(PixelMapperWindowState& st,const MediaFrameHub& hub,unsigned id){
    if(!id){st.source=0;st.source_generation=0;return yes("No local frame source selected");}
    const auto*src=hub.find(id);if(!src)return no("No configured local source");
    st.source=id;st.source_generation=src->generation;return {true,"Local frame source selected; preview only",false,id};
}
MediaPreviewResult pixel_mapper_click(PixelMapperStore& store,PixelMapperWindowState& st,const MediaFrameHub& hub,Rect frame,int x,int y,int button){
    if(!frame.contains(x,y))return no("Outside pixel preview");
    const auto l=pixel_mapper_layout(frame,st,store);
    auto* a=store.area(st.area);
    if(st.editing!=PixelEditKind::None){
        if(st.edit_revision!=store.revision()||!st.setup){st.cancel_editor();return no("Preview geometry changed; edit canceled");}
        if(button!=1&&button!=3)return yes();
        if(l.editor.empty()||l.cancel.contains(x,y)){st.cancel_editor();return yes("Preview edit canceled");}
        if(l.accept.contains(x,y)){
            if(st.input_field){auto r=pixel_mapper_input(st,{},false,true,false);if(!r.ok)return r;}
            auto r=st.editing==PixelEditKind::Area?store.update_area(st.draft_area.id,st.draft_area.name,st.draft_area.width_m,st.draft_area.height_m):store.update_output(st.area,st.draft_output);
            if(r.ok)st.cancel_editor();
            return r;
        }
        for(unsigned i=0;i<l.fields.size();++i)if(l.fields[i].contains(x,y)){
            const auto r=l.fields[i];
            if(st.input_field&&*st.input_field!=i){auto result=pixel_mapper_input(st,{},false,true,false);if(!result.ok)return result;}
            if(x<r.x+20||x>=r.x+r.w-20){st.input_field.reset();st.input.clear();pixel_field_step(st,i,x<r.x+20?-1:1);return yes();}
            st.input_field=i;st.input=button==3?pixel_field_value(st,i):std::string{};return yes();
        }
        return yes();
    }
    if(button==4||button==5){const int dir=button==5?1:-1;
        if(l.area_rows.contains(x,y))st.area_scroll=std::clamp(st.area_scroll+dir,0,std::max(0,static_cast<int>(store.areas().size())-l.area_rows.h/l.row_h));
        if(a&&l.output_rows.contains(x,y))st.output_scroll=std::clamp(st.output_scroll+dir,0,std::max(0,static_cast<int>(a->outputs.size())-l.output_rows.h/l.row_h));
        return yes();
    }
    if(button!=1)return yes();
    if(l.setup.contains(x,y)){st.setup=!st.setup;return yes();}
    if(l.view.contains(x,y)){st.grid=!st.grid;return yes();}
    if(l.mode.contains(x,y)){st.move=!st.move;return yes();}
    if(l.areas_key.contains(x,y)){st.areas_outputs=!st.areas_outputs;return yes();}
    if(l.image_key.contains(x,y))return {true,"Use the selected decoded Image Pool object",true,0};
    if(l.source_key.contains(x,y)){
        const auto it=hub.sources().upper_bound(st.source);return select_pixel_source(st,hub,it==hub.sources().end()?0:it->first);
    }
    if(l.add_area.contains(x,y)){if(!st.setup)return no("Enable local Setup first");const auto n=next_free(store.areas(),PixelMapperStore::max_areas);if(!n)return no("Area limit");auto r=store.add_area(n);if(r.ok){st.area=n;st.output=0;}return r;}
    if(l.edit_area.contains(x,y)||l.edit_output.contains(x,y)){
        const bool output=l.edit_output.contains(x,y);const auto*o=store.output(st.area,st.output);
        if(!st.setup||!a||(output&&!o))return no("Enable local Setup and select geometry");
        st.editing=output?PixelEditKind::Output:PixelEditKind::Area;st.edit_revision=store.revision();
        if(output)st.draft_output=*o;else st.draft_area=*a;
        if(pixel_mapper_layout(frame,st,store).editor.empty()){st.cancel_editor();return no("Preview window too small for editor");}
        return yes();
    }
    if(l.delete_area.contains(x,y)){if(!st.setup||!a)return no("Enable Setup and select a local Area");auto r=store.erase_area(st.area);if(r.ok){st.area=store.areas().empty()?0:store.areas().begin()->first;st.output=0;}return r;}
    if(l.add_output.contains(x,y)){if(!st.setup||!a)return no("Enable Setup and select a local Area");PixelOutput o;o.id=next_free(a->outputs,PixelMapperStore::max_outputs);if(!o.id)return no("Output limit");auto r=store.add_output(st.area,o);if(r.ok)st.output=o.id;return r;}
    if(l.delete_output.contains(x,y)){if(!st.setup)return no("Enable Setup first");auto r=store.erase_output(st.area,st.output);if(r.ok)st.output=0;return r;}
    const auto row_id=[&](const auto& items,Rect r,int scroll)->unsigned{if(!r.contains(x,y))return 0;const int rows=r.h/l.row_h,index=std::clamp(scroll,0,std::max(0,static_cast<int>(items.size())-rows))+(y-r.y)/l.row_h;if(index<0||index>=static_cast<int>(items.size()))return 0;auto it=items.begin();std::advance(it,index);return it->first;};
    if(auto id=row_id(store.areas(),l.area_rows,st.area_scroll)){st.area=id;st.output=0;st.output_scroll=0;return yes();}
    if(a){if(auto id=row_id(a->outputs,l.output_rows,st.output_scroll)){st.output=id;return yes();}
        if(st.grid&&l.canvas.contains(x,y)){const int i=(y-l.canvas.y-20)/18;if(y>=l.canvas.y+20&&i>=0&&i<static_cast<int>(a->outputs.size())){auto it=a->outputs.begin();std::advance(it,i);st.output=it->first;}}
        else if(!st.grid){for(auto it=a->outputs.rbegin();it!=a->outputs.rend();++it)if(pixel_output_rect(l,it->second).contains(x,y)){st.output=it->first;return yes();}}
    }
    return yes();
}
MediaPreviewResult pixel_editor_set(PixelMapperWindowState& st,unsigned field,std::string_view value){
    if(st.editing==PixelEditKind::None)return no("Preview editor not open");
    if(field==0){if(!name_ok(value))return no("Invalid preview name");if(st.editing==PixelEditKind::Area)st.draft_area.name=std::string(value);else st.draft_output.name=std::string(value);return yes();}
    double f=0;if(!real_number(value,f))return no("Invalid numeric preview field");
    if(st.editing==PixelEditKind::Area){if((field!=1&&field!=2)||!valid_area_size(f))return no("Invalid area size");if(field==1)st.draft_area.width_m=f;else st.draft_area.height_m=f;return yes();}
    auto& o=st.draft_output;
    if(field>=1&&field<=4){if(!near_unit(f)||(field>=3&&f<.001))return no("Invalid normalized geometry");
        if(field==1)o.x=f;else if(field==2)o.y=f;else if(field==3)o.w=f;else o.h=f;return yes();}
    if((field!=5&&field!=6)||f<1||f>256||std::floor(f)!=f)return no("Invalid preview pixel count");
    if(field==5)o.columns=static_cast<unsigned>(f);else o.rows=static_cast<unsigned>(f);return yes();
}
MediaPreviewResult pixel_mapper_input(PixelMapperWindowState& st,std::string_view value,bool backspace,bool commit,bool cancel){
    if(st.editing==PixelEditKind::None||!st.input_field)return no("No preview input field");
    if(cancel){st.input_field.reset();st.input.clear();return yes("Preview input canceled");}
    if(backspace&&!st.input.empty())st.input.pop_back();
    if(!value.empty()){if(!name_ok(value)||st.input.size()+value.size()>128)return no("Invalid preview input");st.input+=value;}
    if(commit){auto r=pixel_editor_set(st,*st.input_field,st.input);if(r.ok){st.input_field.reset();st.input.clear();}return r;}
    return yes();
}
MediaPreviewResult pixel_mapper_drag(PixelMapperStore& store,PixelMapperWindowState& st,Rect frame,int x0,int y0,int x1,int y1,bool resize){
    if(st.editing!=PixelEditKind::None||!st.setup||!st.move||st.grid)return no("Enable Setup and Move in graph first");
    const auto l=pixel_mapper_layout(frame,st,store);const auto*o=store.output(st.area,st.output);
    if(!o||l.area_rect.empty()||!pixel_output_rect(l,*o).contains(x0,y0))return no("Select actual output geometry");
    auto next=*o;const auto dx=static_cast<double>(static_cast<std::int64_t>(x1)-x0)/l.area_rect.w,dy=static_cast<double>(static_cast<std::int64_t>(y1)-y0)/l.area_rect.h;
    if(resize){next.w=std::clamp(next.w+dx,.001,std::max(.001,1-next.x));next.h=std::clamp(next.h+dy,.001,std::max(.001,1-next.y));}
    else{next.x=std::clamp(next.x+dx,0.,std::max(0.,1-next.w));next.y=std::clamp(next.y+dy,0.,std::max(0.,1-next.h));}
    return store.update_output(st.area,std::move(next));
}
} // namespace gma2port
