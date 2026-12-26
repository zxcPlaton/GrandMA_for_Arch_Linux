#include "gma2port/image_pool.hpp"
#include "gma2port/native_executor_import.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <zlib.h>

namespace gma2port {
namespace {
using Bytes=std::span<const std::byte>;
constexpr std::array<unsigned char,8> signature{137,80,78,71,13,10,26,10};
constexpr unsigned chunk_cap=4096;
unsigned byte(Bytes b,std::size_t i){return std::to_integer<unsigned char>(b[i]);}
std::uint32_t be32(Bytes b,std::size_t i){
    return (static_cast<std::uint32_t>(byte(b,i))<<24)|(static_cast<std::uint32_t>(byte(b,i+1))<<16)|
           (static_cast<std::uint32_t>(byte(b,i+2))<<8)|static_cast<std::uint32_t>(byte(b,i+3));
}
unsigned be16(Bytes b,std::size_t i){return (byte(b,i)<<8)|byte(b,i+1);}
bool type_is(Bytes b,std::size_t p,const char* s){return byte(b,p)==static_cast<unsigned char>(s[0])&&
    byte(b,p+1)==static_cast<unsigned char>(s[1])&&byte(b,p+2)==static_cast<unsigned char>(s[2])&&
    byte(b,p+3)==static_cast<unsigned char>(s[3]);}
bool alpha_ascii(unsigned x){return (x>=65&&x<=90)||(x>=97&&x<=122);}
bool dims(unsigned w,unsigned h){return w&&h&&w<=kImageMaxDimension&&h<=kImageMaxDimension&&std::size_t(w)*h<=kImageMaxPixels;}
ImageDecodeResult fail(std::string msg){return {{},std::move(msg)};}
int paeth(int a,int b,int c){
    const int p=a+b-c,pa=std::abs(p-a),pb=std::abs(p-b),pc=std::abs(p-c);
    return pa<=pb&&pa<=pc?a:pb<=pc?b:c;
}
bool valid_name(const std::string& n){return n.size()<=128&&std::none_of(n.begin(),n.end(),[](unsigned char c){return c<32||c==127;});}
bool valid_slot(unsigned n){return n>=1&&n<=ImagePoolStore::max_objects;}
ImagePoolResult ok(std::string msg){return {true,std::move(msg)};}
ImagePoolResult bad(std::string msg){return {false,std::move(msg)};}
}
ImageDecodeResult decode_image_png(Bytes b){
    // Strict bounded 8-bit, noninterlaced PNG using the project's existing
    // zlib dependency. No platform image plugin or ancillary codec executes.
    if(b.size()<8||b.size()>kImageMaxEncoded||
       !std::equal(signature.begin(),signature.end(),b.begin(),[](auto a,std::byte c){return a==std::to_integer<unsigned char>(c);}))
        return fail("Unsupported image format or encoded size (PNG only)");
    unsigned w=0,h=0,color=0,channels=0,chunks=0;
    bool ihdr=false,seen_idat=false,idat_ended=false,iend=false,seen_plte=false,seen_trns=false;
    std::vector<std::uint8_t> compressed,palette,alpha;
    std::optional<unsigned> transparent_gray;
    std::optional<std::array<unsigned,3>> transparent_rgb;
    std::size_t p=8;
    while(p<b.size()){
        if(++chunks>chunk_cap||b.size()-p<12)return fail("Invalid PNG chunk framing");
        const auto n=static_cast<std::size_t>(be32(b,p));
        if(n>b.size()-p-12)return fail("Truncated PNG chunk");
        const std::size_t t=p+4,body=t+4,end=body+n;
        for(std::size_t i=0;i<4;++i)if(!alpha_ascii(byte(b,t+i)))return fail("Invalid PNG chunk type");
        if(byte(b,t+2)&32u)return fail("Invalid PNG reserved chunk bit");
        const auto expected=be32(b,end);
        uLong crc=crc32(0L,Z_NULL,0);
        crc=crc32(crc,reinterpret_cast<const Bytef*>(b.data()+t),static_cast<uInt>(n+4));
        if(crc!=expected)return fail("PNG checksum mismatch");
        if(!ihdr&&!type_is(b,t,"IHDR"))return fail("PNG IHDR must be first");
        if(seen_idat&&!type_is(b,t,"IDAT"))idat_ended=true;
        if(type_is(b,t,"IHDR")){
            if(ihdr||n!=13)return fail("Invalid PNG IHDR");
            w=be32(b,body);h=be32(b,body+4);
            const auto depth=byte(b,body+8);color=byte(b,body+9);
            if(!dims(w,h)||depth!=8||byte(b,body+10)!=0||byte(b,body+11)!=0||byte(b,body+12)!=0)
                return fail("Unsupported PNG dimensions/depth/interlace");
            channels=color==0||color==3?1u:color==2?3u:color==4?2u:color==6?4u:0u;
            if(!channels)return fail("Unsupported PNG color type");
            ihdr=true;
        }else if(type_is(b,t,"PLTE")){
            if(seen_plte||seen_idat||seen_trns||color==0||color==4||n==0||n>768||n%3)
                return fail("Invalid PNG palette");
            palette.reserve(n);
            for(std::size_t i=0;i<n;++i)palette.push_back(static_cast<std::uint8_t>(byte(b,body+i)));
            seen_plte=true;
        }else if(type_is(b,t,"tRNS")){
            if(seen_trns||seen_idat)return fail("Invalid PNG transparency order");
            if(color==3){
                if(!seen_plte||!n||n>palette.size()/3)return fail("Invalid palette transparency");
                for(std::size_t i=0;i<n;++i)alpha.push_back(static_cast<std::uint8_t>(byte(b,body+i)));
            }else if(color==0){
                if(n!=2||be16(b,body)>255)return fail("Invalid grayscale transparency");
                transparent_gray=be16(b,body);
            }else if(color==2){
                if(n!=6)return fail("Invalid RGB transparency");
                std::array<unsigned,3> c{be16(b,body),be16(b,body+2),be16(b,body+4)};
                if(*std::max_element(c.begin(),c.end())>255)return fail("Invalid RGB transparency sample");
                transparent_rgb=c;
            }else return fail("Unexpected PNG transparency chunk");
            seen_trns=true;
        }else if(type_is(b,t,"IDAT")){
            if(idat_ended||(color==3&&!seen_plte)||n>kImageMaxEncoded-compressed.size())
                return fail("Invalid PNG data order/size");
            seen_idat=true;
            const auto* begin=reinterpret_cast<const std::uint8_t*>(b.data()+body);
            compressed.insert(compressed.end(),begin,begin+n);
        }else if(type_is(b,t,"IEND")){
            if(n!=0||!seen_idat||end+4!=b.size())return fail("PNG IEND not exact");
            iend=true;break;
        }else if(type_is(b,t,"acTL")||type_is(b,t,"fcTL")||type_is(b,t,"fdAT")){
            return fail("Animated PNG unsupported");
        }else if(!(byte(b,t)&32u)){
            return fail("Unsupported critical PNG chunk");
        }
        // Ancillary metadata (ICC, pHYs, text etc.) is checksum-validated
        // then ignored, never evaluated or inflated.
        p=end+4;
    }
    if(!iend||!ihdr||compressed.empty())return fail("Incomplete PNG");
    const auto stride=static_cast<std::size_t>(w)*channels,expected=(stride+1)*h;
    std::vector<std::uint8_t> filtered(expected+1);
    z_stream stream{};
    stream.next_in=reinterpret_cast<Bytef*>(compressed.data());stream.avail_in=static_cast<uInt>(compressed.size());
    stream.next_out=reinterpret_cast<Bytef*>(filtered.data());stream.avail_out=static_cast<uInt>(filtered.size());
    if(inflateInit(&stream)!=Z_OK)return fail("PNG decoder unavailable");
    const int res=inflate(&stream,Z_FINISH);
    const bool exact=res==Z_STREAM_END&&stream.total_out==expected&&stream.total_in==compressed.size();
    inflateEnd(&stream);
    if(!exact)return fail("PNG compressed stream size mismatch");
    auto asset=std::make_shared<ImageAsset>();asset->width=w;asset->height=h;
    asset->rgba.resize(static_cast<std::size_t>(w)*h*4);
    for(unsigned y=0;y<h;++y){
        const auto off=static_cast<std::size_t>(y)*(stride+1);
        const auto filter=filtered[off];if(filter>4)return fail("Unsupported PNG row filter");
        auto* row=filtered.data()+off+1;
        const auto* previous=y?filtered.data()+off-stride:nullptr;
        for(std::size_t x=0;x<stride;++x){
            const int a=x>=channels?row[x-channels]:0,up=previous?previous[x]:0,
                c=previous&&x>=channels?previous[x-channels]:0;
            const int predictor=filter==1?a:filter==2?up:filter==3?(a+up)/2:filter==4?paeth(a,up,c):0;
            row[x]=static_cast<std::uint8_t>(static_cast<int>(row[x])+predictor);
        }
        for(unsigned x=0;x<w;++x){
            const auto* sample=row+static_cast<std::size_t>(x)*channels;
            auto* dst=asset->rgba.data()+(static_cast<std::size_t>(y)*w+x)*4;
            if(color==0||color==4){
                dst[0]=dst[1]=dst[2]=sample[0];
                dst[3]=color==4?sample[1]:transparent_gray&&sample[0]==*transparent_gray?0:255;
            }else if(color==3){
                const auto idx=sample[0];
                if(std::size_t(idx)*3+2>=palette.size())return fail("PNG palette index out of range");
                for(std::size_t i=0;i<3;++i)dst[i]=palette[std::size_t(idx)*3+i];
                dst[3]=idx<alpha.size()?alpha[idx]:255;
            }else{
                dst[0]=sample[0];dst[1]=sample[1];dst[2]=sample[2];
                dst[3]=color==6?sample[3]:transparent_rgb&&(*transparent_rgb)[0]==sample[0]&&
                     (*transparent_rgb)[1]==sample[1]&&(*transparent_rgb)[2]==sample[2]?0:255;
            }
        }
    }
    asset->encoded_png.assign(b.begin(),b.end());
    return {std::move(asset),{}};
}

NativeImagePool decode_native_images(const gma2::Container& source){
    using namespace native_executor_detail;
    NativeImagePool out;
    try{
        const auto roots=gma2::index_show_roots(source);
        const Record* root=nullptr;
        for(const auto& r:roots)if(r.class_id==290){
            if(root){out.state=NativeImagePool::State::Corrupt;out.diagnostic="Duplicate native Images pool";return out;}
            root=&r;
        }
        if(!root)return out;
        const auto v=gma2::parse_header(source.bytes);
        if(v.major!=3||v.minor!=9||v.legacy_encoding||!((v.patch==63&&v.build==11)||(v.patch==60&&v.build==38))){
            out.state=NativeImagePool::State::Unsupported;out.diagnostic="Unverified native image version";return out;
        }
        Reader rd(source);
        auto records=rd.children(*root,24,291,ImagePoolStore::max_objects);
        if(!records){out.state=NativeImagePool::State::Corrupt;out.diagnostic="Invalid native image pool framing";return out;}
        std::size_t used=0;
        for(std::size_t i=0;i<records->size();++i){
            const auto& q=(*records)[i];if(!q.class_id)continue;
            ImagePoolObject object;object.slot=static_cast<unsigned>(i+1);object.native=true;
            object.diagnostic="Native image body unavailable";
            auto name=rd.name(q,32);
            if(name){
                object.name=*name;
                const auto base=36+name->size();
                const auto w=rd.field(q,base+4),h=rd.field(q,base+8);
                // Independently measured class291 header in exact stock
                // synthetic and both authorized source versions. Thumbnail
                // bytes ignored; actual PNG is a separate length field.
                constexpr std::size_t thumbnail=16384;
                const auto lp=base+16+thumbnail,png=lp+4;
                const auto n=rd.field(q,lp);
                if(rd.is(q,base,1)&&w&&h&&dims(*w,*h)&&rd.is(q,base+12,thumbnail)&&
                   n&&*n<=kImageMaxEncoded&&rd.has(q,png,*n)&&rd.size(q)-png-*n==20&&
                   rd.is(q,png+*n+8,0)&&rd.is(q,png+*n+12,0)&&rd.is(q,png+*n+16,0)){
                    const auto pixels=static_cast<std::size_t>(*w)*(*h)*4;
                    if(pixels+*n>kImagePoolMaxBytes-used)object.diagnostic="Native image pool pixel budget exceeded";
                    else{
                        const auto image=decode_image_png(std::span<const std::byte>(source.bytes).subspan(q.payload_offset+png,*n));
                        if(image.asset&&image.asset->width==*w&&image.asset->height==*h){
                            object.asset=image.asset;used+=image.asset->memory_bytes();object.diagnostic.clear();
                        }else object.diagnostic=image.asset?"Native image dimensions disagree":image.diagnostic;
                    }
                }
            }
            if(object.asset)++out.decoded;else ++out.unavailable;
            out.objects.emplace(object.slot,std::move(object));
        }
        out.state=NativeImagePool::State::Ok;
        if(out.unavailable)out.diagnostic="Some native image bodies are unavailable; exact slots retained";
        return out;
    }catch(const std::exception&){out.objects.clear();out.decoded=out.unavailable=0;out.state=NativeImagePool::State::Corrupt;out.diagnostic="Unreadable native image collection";return out;}
}
const ImagePoolObject* ImagePoolStore::find(unsigned n)const{auto p=objects_.find(n);return p==objects_.end()?nullptr:&p->second;}
std::size_t ImagePoolStore::memory_bytes()const{
    std::size_t used=0;
    for(const auto& [n,o]:objects_){(void)n;if(o.asset)used+=o.asset->memory_bytes();}
    return used;
}
ImagePoolResult ImagePoolStore::restore(std::map<unsigned,ImagePoolObject> objects,bool complete,unsigned selected){
    if(selected&&!objects.count(selected))return bad("Invalid Images selection");
    std::size_t used=0;
    for(auto&[n,o]:objects){
        if(!valid_slot(n)||o.slot!=n||!valid_name(o.name)||(!o.native&&!o.asset)||(o.native&&o.locked))
            return bad("Invalid Image object");
        if(o.asset){
            // Revalidate the actual encoded bytes and construct canonical
            // decoded pixels; do not trust caller-supplied pixel dimensions.
            if(o.asset->memory_bytes()>kImagePoolMaxBytes-used)return bad("Image pool pixel budget exceeded");
            auto decoded=decode_image_png(o.asset->encoded_png);
            if(!decoded.asset||decoded.asset->memory_bytes()>kImagePoolMaxBytes-used)return bad("Invalid saved Image data");
            o.asset=std::move(decoded.asset);used+=o.asset->memory_bytes();o.diagnostic.clear();
        }
    }
    objects_=std::move(objects);selected_=selected;pool_complete_=complete;return ok("Restored Images pool");
}
ImagePoolResult ImagePoolStore::import_png(unsigned n,std::string name,Bytes png){
    if(!pool_complete_)return bad("Native image slot availability unknown");
    if(!valid_slot(n)||find(n)||!valid_name(name))return bad("Image destination invalid or occupied");
    auto decoded=decode_image_png(png);if(!decoded.asset)return bad(decoded.diagnostic);
    if(decoded.asset->memory_bytes()>kImagePoolMaxBytes-memory_bytes())return bad("Image pool pixel budget exceeded");
    ImagePoolObject o;o.slot=n;o.name=std::move(name);o.asset=std::move(decoded.asset);
    objects_.emplace(n,std::move(o));return ok("Imported local PNG");
}
ImagePoolResult ImagePoolStore::import_file(unsigned n,const std::filesystem::path& path){
    if(!pool_complete_||!valid_slot(n)||find(n))return bad("Image destination invalid or occupied");
    std::error_code ec;
    // Refuse device/FIFO/directory and symbolic links rather than following
    // an unexpected path. The path is never opened until this explicit API.
    if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(path,ec))||ec)return bad("Choose a regular local PNG file");
    auto size=std::filesystem::file_size(path,ec);
    if(ec||size==0||size>kImageMaxEncoded)return bad("Image file size unsupported");
    std::ifstream f(path,std::ios::binary);
    if(!f)return bad("Cannot open selected local image");
    std::vector<std::byte> data(static_cast<std::size_t>(size));
    if(!f.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(data.size()))||f.peek()!=std::char_traits<char>::eof())
        return bad("Image file changed or is unreadable");
    auto name=path.stem().string();if(!valid_name(name))name="Image "+std::to_string(n);
    return import_png(n,std::move(name),data);
}
ImagePoolResult ImagePoolStore::select(unsigned n){
    if(!find(n))return bad("Image slot empty or unavailable");
    selected_=n;return ok("Selected Image "+std::to_string(n));
}
ImagePoolResult ImagePoolStore::label(unsigned n,std::string name){
    auto it=objects_.find(n);
    if(it==objects_.end()||it->second.native||it->second.locked||!valid_name(name))return bad("Image is unavailable, locked or read-only");
    it->second.name=std::move(name);return ok("Labeled local Image");
}
ImagePoolResult ImagePoolStore::set_locked(unsigned n,bool locked){
    auto it=objects_.find(n);
    if(it==objects_.end()||it->second.native)return bad("Native/absent Image is not unlockable or editable");
    it->second.locked=locked;return ok(locked?"Locked local Image":"Unlocked local Image");
}
ImagePoolResult ImagePoolStore::erase(unsigned n){
    auto it=objects_.find(n);
    if(it==objects_.end()||it->second.native||it->second.locked)return bad("Image is unavailable, locked or read-only");
    objects_.erase(it);if(selected_==n)selected_=0;return ok("Deleted local Image");
}
ImagePoolResult ImagePoolStore::copy(unsigned f,unsigned t){
    const auto* source=find(f);
    if(!pool_complete_||!source||source->native||!source->asset||!valid_slot(t)||find(t))
        return bad("Image source/destination unavailable or read-only");
    if(source->asset->memory_bytes()>kImagePoolMaxBytes-memory_bytes())return bad("Image pool pixel budget exceeded");
    auto o=*source;o.slot=t;o.locked=false;objects_.emplace(t,std::move(o));return ok("Copied local Image");
}

namespace {
PoolGridLayout grid_layout(Rect body,PoolGridShape shape){
    if(shape.valid()&&shape.columns>0)return pool_grid_layout(body,shape);
    if(body.w<20||body.h<34)return {};
    int c=std::clamp(body.w/88,1,128),r=std::min(std::clamp(body.h/76,1,128),4096/c);
    return pool_grid_layout(body,{c,r});
}
int first(const ImagePoolWindowState& st,PoolGridLayout g){
    return std::clamp(st.first_slot,1,std::max(1,static_cast<int>(ImagePoolStore::max_objects)-std::max(1,g.slot_count())+1));
}
void text(Surface&s,Rect r,std::string value,std::uint32_t color,int font=10){
    if(r.empty()||r.w<3||r.h<3)return;
    font=std::min(font,r.h);
    while(!value.empty()&&stroke_text_width(value,font)>r.w){
        std::size_t pos=value.size()-1;
        while(pos>0&&(static_cast<unsigned char>(value[pos])&0xc0)==0x80)--pos;
        value.resize(pos);
    }
    if(!value.empty())s.stroke_text_line(r.x,r.y+(r.h-font)/2,value,color,font);
}
void lock(Surface&s,Rect r){
    if(r.w<16||r.h<16)return;
    const int x=r.x+r.w-12,y=r.y+3;
    s.frame_rect(x+2,y,6,6,0xc04040);
    s.fill_rect(x,y+5,10,7,0xa83131);
}
void preview(Surface&s,Rect r,const ImageAsset& asset){
    if(r.empty()||!dims(asset.width,asset.height)||
       asset.rgba.size()!=static_cast<std::size_t>(asset.width)*asset.height*4)return;
    const double scale=std::min(static_cast<double>(r.w)/asset.width,static_cast<double>(r.h)/asset.height);
    const int w=std::clamp(static_cast<int>(asset.width*scale),1,r.w),
              h=std::clamp(static_cast<int>(asset.height*scale),1,r.h);
    const int x0=r.x+(r.w-w)/2,y0=r.y+(r.h-h)/2;
    // Thumbnail samples actual decoded pixels. Transparent pixels are
    // composited over the measured black well; no fallback vendor icon.
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const auto sx=static_cast<std::size_t>(x)*asset.width/static_cast<std::size_t>(w),
                   sy=static_cast<std::size_t>(y)*asset.height/static_cast<std::size_t>(h);
        const auto* p=asset.rgba.data()+(sy*asset.width+sx)*4;
        const auto a=static_cast<unsigned>(p[3]);
        const auto red=static_cast<std::uint32_t>((static_cast<unsigned>(p[0])*a+127)/255),
                   green=static_cast<std::uint32_t>((static_cast<unsigned>(p[1])*a+127)/255),
                   blue=static_cast<std::uint32_t>((static_cast<unsigned>(p[2])*a+127)/255);
        s.set(x0+x,y0+y,(red<<16)|(green<<8)|blue);
    }
}
ImagePoolAction action(ImagePoolResult r,bool pending=false){return {true,r.ok,pending,{},std::move(r.message)};}
}
unsigned image_pool_slot_at(Rect body,PoolGridShape shape,const ImagePoolWindowState& st,int x,int y){
    const auto g=grid_layout(body,shape);const int i=pool_grid_at(g,x,y),n=first(st,g)+i;
    return i>=0&&n>=1&&n<=static_cast<int>(ImagePoolStore::max_objects)?static_cast<unsigned>(n):0;
}
void render_image_pool(Surface& s,const Theme& t,Rect body,const ImagePoolStore& store,const ImagePoolWindowState& st,PoolGridShape shape){
    if(body.empty())return;
    s.fill_rect(body.x,body.y,body.w,body.h,t.well);s.frame_rect(body.x,body.y,body.w,body.h,t.frame);
    const auto g=grid_layout(body,shape);const auto head=pool_grid_header(g);
    if(!head.empty()){
        s.fill_rect(head.x,head.y,head.w,head.h,t.panel);s.frame_rect(head.x,head.y,head.w,head.h,t.frame);
        const int d=std::max(1,std::min({10,head.h-2,head.w/3}));
        if(head.w>=8&&head.h>=8)s.disc(static_cast<float>(head.x+2)+static_cast<float>(d)*.5f,
            static_cast<float>(head.y+2)+static_cast<float>(d)*.5f,static_cast<float>(d)*.45f,t.trackball);
        text(s,{head.x+d+4,head.y+1,std::max(0,head.w-d-5),std::min(head.h-2,14)},"Images",t.text,11);
        if(head.h>=28&&!store.pool_complete())text(s,{head.x+2,head.y+15,head.w-4,head.h-16},"Source unknown",t.accent_dark,9);
    }
    const int start=first(st,g);
    for(int i=0;i<g.slot_count();++i){
        const auto n=static_cast<unsigned>(start+i);if(!valid_slot(n))break;
        const auto r=pool_grid_rect(g,i);if(r.empty())continue;
        const auto* o=store.find(n);
        s.fill_rect(r.x,r.y,r.w,r.h,o?t.well:t.background);
        s.frame_rect(r.x,r.y,r.w,r.h,st.copy_source==n?t.accent:store.selected()==n?0x00b000:o?t.text_dim:t.frame);
        text(s,{r.x+2,r.y+1,std::max(0,r.w-4),std::min(12,r.h-2)},std::to_string(n),t.text_dim,10);
        if(!o){if(!store.pool_complete()&&r.h>=24)text(s,{r.x+2,r.y+r.h/2,r.w-4,r.h-r.h/2-1},"?",t.accent_dark,9);continue;}
        if(o->native||o->locked)lock(s,r);
        const int label_h=std::min(18,std::max(0,r.h/3));
        Rect image{r.x+2,r.y+15,std::max(0,r.w-4),std::max(0,r.h-label_h-17)};
        if(o->asset)preview(s,image,*o->asset);
        else text(s,image,"Unavailable",t.accent_dark,9);
        if(label_h>=8){
            const Rect lower{r.x+1,r.y+r.h-label_h-1,r.w-2,label_h};
            s.fill_rect(lower.x,lower.y,lower.w,lower.h,t.panel);
            text(s,{lower.x+2,lower.y,lower.w-4,lower.h},
                o->name.empty()?"Image "+std::to_string(n):o->name,o->asset?t.text:t.accent_dark,10);
        }
    }
}
ImagePoolAction image_pool_click(ImagePoolStore& store,ImagePoolWindowState& st,Rect body,PoolGridShape shape,
                                 int x,int y,int button,PendingVerb verb){
    if(!body.contains(x,y))return {};
    const auto g=grid_layout(body,shape);
    if(verb!=PendingVerb::Copy)st.copy_source.reset();
    if(button==4||button==5){
        st.first_slot=std::clamp(first(st,g)+(button==5?1:-1)*std::max(1,g.columns),
                1,std::max(1,static_cast<int>(ImagePoolStore::max_objects)-std::max(1,g.slot_count())+1));
        return {true,true,st.copy_source.has_value(),{},{}};
    }
    if(button!=1)return {};
    const auto n=image_pool_slot_at(body,shape,st,x,y);if(!n)return {true,true,st.copy_source.has_value(),{},{}};
    switch(verb){
        case PendingVerb::None:case PendingVerb::Select:return action(store.select(n));
        case PendingVerb::Store:
            if(!store.pool_complete()||store.find(n))return {true,false,false,{},"Image destination unavailable or occupied"};
            return {true,true,true,n,"Choose a local PNG file to import"};
        case PendingVerb::Delete:return action(store.erase(n));
        case PendingVerb::Copy:
            if(!st.copy_source){
                const auto* o=store.find(n);
                if(!o||o->native||!o->asset)return {true,false,false,{},"Image source unavailable or read-only"};
                st.copy_source=n;return {true,true,true,{},"Select destination Image"};
            }else{
                const auto f=*st.copy_source;st.cancel_transient();return action(store.copy(f,n));
            }
        default:return {true,false,false,{},"Image operation unavailable"};
    }
}
} // namespace gma2port

