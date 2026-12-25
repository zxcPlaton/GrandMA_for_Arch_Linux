#pragma once
#include "gma2port/view_store.hpp"
#include <iomanip>
#include <istream>
#include <locale>
#include <ostream>
#include <set>
#include <sstream>
#include <type_traits>

namespace gma2port {

struct ViewStoreIoResult {
    bool ok = false;
    std::string message;
};

namespace view_store_io_detail {
inline constexpr std::size_t kMaxFileBytes = 64u * 1024u * 1024u;
inline constexpr std::size_t kMaxLineBytes = 1024;
inline bool valid_label(const std::string& value) {
    if (value.empty() || value.size() > 128) return false;
    for (unsigned char c : value) if (c < 32 || c == 127) return false;
    return true;
}
inline bool finished(std::istringstream& line) {
    line >> std::ws;
    return !line.bad() && line.eof();
}
inline std::istringstream fields(const std::string& line) {
    std::istringstream stream(line);
    stream.imbue(std::locale::classic());
    return stream;
}
template<class E,class Valid>
bool valid_enum(int v,Valid& valid) {
    return std::in_range<std::underlying_type_t<E>>(v) && valid(v);
}
template<class E,class Valid>
bool enum_number(E value,Valid& valid,int& number) {
    const auto raw=static_cast<std::underlying_type_t<E>>(value);
    if (!std::in_range<int>(raw)) return false;
    number=static_cast<int>(raw);
    return valid_enum<E>(number,valid);
}
// A hostile newline-free file cannot allocate more than one bounded line.
struct LineReader {
    std::istream& source;
    std::size_t bytes=0, line=0;
    std::string text;
    bool read() {
        text.clear();
        for (;;) {
            const auto v=source.get();
            if (v==std::istream::traits_type::eof()) {
                if (source.eof() && !source.bad() && !text.empty()) { ++line; return true; }
                return false;
            }
            if (++bytes > kMaxFileBytes) return false;
            const auto c=static_cast<char>(v);
            if (c=='\n') { ++line; return true; }
            if (text.size()>=kMaxLineBytes || c=='\0') return false;
            text.push_back(c);
        }
    }
    ViewStoreIoResult error(const std::string& why) const {
        return {false,"View store near line "+std::to_string(line+1)+": "+why};
    }
    bool eof() {
        return source.peek()==std::istream::traits_type::eof() && source.eof() && !source.bad();
    }
};
} // namespace view_store_io_detail

// The file records only stored view snapshots and button references, never
// patch/selection/programmer/playback state. The enum validators accept ints:
// use a switch or a min/max predicate appropriate to the app's current enum.
template<class W,class P,std::size_t C,std::size_t S,class ValidW,class ValidP>
ViewStoreIoResult write_view_store(std::ostream& out,const ViewStore<W,P,C,S>& store,
                                  ValidW valid_window,ValidP valid_pool) {
    using namespace view_store_io_detail;
    using Store=ViewStore<W,P,C,S>;
    // Stage before writing so an invalid model doesn't overwrite a stream.
    // The caller should write a temporary file and atomically replace its
    // destination only on success (flush/close must also succeed).
    std::ostringstream data;
    data.imbue(std::locale::classic());
    data << std::setprecision(std::numeric_limits<double>::max_digits10);
    data << "GMA2PORT_VIEWS 4 " << C << ' ' << S << ' ' << Store::kButtons << '\n';
    for (const auto& [id,view]:store.views()) {
        if(id<=0||id>Store::kMaxViews||id!=view.id||!valid_label(view.name)||
           view.screens.empty()||view.screens.size()>S)return {false,"Invalid stored view"};
        data << "view " << id << ' ' << std::quoted(view.name) << ' ' << view.screens.size() << '\n';
        for(const auto& [screen,arr]:view.screens) {
            if(screen<=0||static_cast<std::size_t>(screen)>S||!arr.valid())
                return {false,"Invalid view arrangement"};
            data << "screen " << screen << ' ';
            if(arr.focus==Store::kNoFocus)data << -1; else data << arr.focus;
            data << ' ' << (arr.stage_3d ? 1 : 0) << ' ' << (arr.stage_scenery_visible?1:0) << ' ' << (arr.stage_wireframe?1:0) << ' ' << (arr.stage_camera?1:0);
            if(arr.stage_camera){const auto& c=*arr.stage_camera;data<<' '<<c.target.x<<' '<<c.target.y<<' '<<c.target.z<<' '<<c.yaw<<' '<<c.pitch<<' '<<c.distance<<' '<<c.roll<<' '<<c.fov_radians<<' '<<(c.wireframe?1:0);}
            data << '\n';
            for(std::size_t cell=0;cell<C;++cell) {
                int window=0,pool=0;
                if(!enum_number(arr.windows[cell],valid_window,window)||
                   !enum_number(arr.pools[cell],valid_pool,pool))return {false,"Unknown view cell enum"};
                const auto& f=arr.frames[cell];
                data << "cell " << cell << ' ' << window << ' ' << pool << ' '
                     << f.x << ' ' << f.y << ' ' << f.w << ' ' << f.h << ' ' << arr.pool_grids[cell].columns << ' ' << arr.pool_grids[cell].rows << '\n';
            }
        }
        if(view.thumbnail){
            constexpr char digits[]="0123456789abcdef";
            data<<"thumbnail RGB565 36 20\n";
            for(int y=0;y<ViewThumbnail::height;++y){
                for(int x=0;x<ViewThumbnail::width;++x){
                    const auto v=view.thumbnail->pixels[static_cast<std::size_t>(y*ViewThumbnail::width+x)];
                    for(int shift=12;shift>=0;shift-=4)data<<digits[(v>>shift)&15];
                }
                data<<'\n';
            }
        }
        data << "endview\n";
        if(!data || data.tellp()>static_cast<std::streamoff>(kMaxFileBytes))
            return {false,"View store exceeds file limit"};
    }
    for(std::size_t screen=1;screen<=S;++screen)
        for(int slot=1;slot<=Store::kButtons;++slot)
            if(const int id=store.button_id(static_cast<int>(screen),slot);id)
                data << "button " << screen << ' ' << slot << ' ' << id << '\n';
    data << "end\n";
    if(!data||data.tellp()>static_cast<std::streamoff>(kMaxFileBytes))
        return {false,"View store exceeds file limit"};
    try { out << data.str(); }
    catch (const std::ios_base::failure&) { return {false,"Cannot write view store"}; }
    return out.good()?ViewStoreIoResult{true,{}}:ViewStoreIoResult{false,"Cannot write view store"};
}

template<class W,class P,std::size_t C,std::size_t S,class ValidW,class ValidP>
ViewStoreIoResult read_view_store(std::istream& in,ViewStore<W,P,C,S>& store,
                                 ValidW valid_window,ValidP valid_pool) {
    using namespace view_store_io_detail;
    using Store=ViewStore<W,P,C,S>;
    Store staged;
    LineReader reader{in,0,0,{}};
    try {
        if(!reader.read())return reader.error("missing header");
        auto header=fields(reader.text);
        std::string tag;
        int version=0,buttons=0;
        std::size_t cells=0,screens=0;
        if(!(header>>tag>>version>>cells>>screens>>buttons)||!finished(header)||
           tag!="GMA2PORT_VIEWS"||(version<1||version>4)||cells==0||cells>C||screens!=S||buttons!=Store::kButtons)
            return reader.error("unsupported format or layout dimensions");
        std::set<std::pair<int,int>> assignments;
        bool seen_button=false;
        while(reader.read()) {
            auto line=fields(reader.text);
            if(!(line>>tag))return reader.error("missing record");
            if(tag=="end") {
                if(!finished(line)||!reader.eof())return reader.error("trailing data after end");
                store=std::move(staged);
                return {true,{}};
            }
            if(tag=="button") {
                seen_button=true;
                int screen=0,slot=0,id=0;
                if(!(line>>screen>>slot>>id)||!finished(line)||
                   !assignments.emplace(screen,slot).second||!staged.assign_button(screen,slot,id))
                    return reader.error("invalid, duplicate or dangling button assignment");
                continue;
            }
            if(tag!="view"||seen_button)return reader.error("unknown record or view after assignments");
            int id=0;
            std::string name;
            std::size_t count=0;
            if(!(line>>id))return reader.error("invalid view ID");
            line>>std::ws;
            // std::quoted also accepts bare words; this grammar intentionally doesn't.
            if(line.peek()!='"'||!(line>>std::quoted(name)>>count)||!finished(line)||
               id<=0||id>Store::kMaxViews||staged.find(id)||!valid_label(name)||count==0||count>S)
                return reader.error("invalid or duplicate view");
            typename Store::ScreenSet set;
            for(std::size_t i=0;i<count;++i) {
                if(!reader.read())return reader.error("truncated screen");
                auto record=fields(reader.text);
                int screen=0;
                long long focus=-2;
                int stage_3d=0,decor=0,wireframe=0,has_camera=0;
                if(!(record>>tag>>screen>>focus)||(version>=2&&!(record>>stage_3d))||
                   (version>=4&&!(record>>decor>>wireframe>>has_camera))||
                   (stage_3d!=0&&stage_3d!=1)||(decor!=0&&decor!=1)||(wireframe!=0&&wireframe!=1)||(has_camera!=0&&has_camera!=1)||tag!="screen"||
                   screen<=0||static_cast<std::size_t>(screen)>S||set.count(screen)||
                   focus< -1||(focus>=0&&static_cast<unsigned long long>(focus)>=cells))
                    return reader.error("invalid or duplicate screen");
                typename Store::Arrangement arr;
                arr.focus=focus<0?Store::kNoFocus:static_cast<std::size_t>(focus);
                arr.stage_3d=stage_3d==1;arr.stage_scenery_visible=decor==1;arr.stage_wireframe=wireframe==1;
                if(has_camera){StageCamera c;int wire=0;if(!(record>>c.target.x>>c.target.y>>c.target.z>>c.yaw>>c.pitch>>c.distance>>c.roll>>c.fov_radians>>wire)||(wire!=0&&wire!=1))return reader.error("invalid camera");c.wireframe=wire==1;if(!valid_stage_camera(c))return reader.error("invalid camera");arr.stage_camera=c;}
                if(!finished(record))return reader.error("trailing screen data");
                // Older local snapshots kept only their declared six cells (or
                // another smaller capacity). Unused expanded cells remain empty.
                for(std::size_t cell=0;cell<cells;++cell) {
                    if(!reader.read())return reader.error("truncated cell");
                    auto row=fields(reader.text);
                    std::size_t index=0;
                    int window=0,pool=0;
                    auto& f=arr.frames[cell];
                    if(!(row>>tag>>index>>window>>pool>>f.x>>f.y>>f.w>>f.h)||(version>=4&&!(row>>arr.pool_grids[cell].columns>>arr.pool_grids[cell].rows))||!arr.pool_grids[cell].valid()||!finished(row)||
                       tag!="cell"||index!=cell||!f.valid()||
                       !valid_enum<W>(window,valid_window)||!valid_enum<P>(pool,valid_pool))
                        return reader.error("invalid cell, geometry or enum");
                    arr.windows[cell]=static_cast<W>(window);
                    arr.pools[cell]=static_cast<P>(pool);
                }
                set.emplace(screen,std::move(arr));
            }
            if(!reader.read())return reader.error("truncated view");
            std::optional<ViewThumbnail> thumb;
            if(version>=3 && reader.text=="thumbnail RGB565 36 20"){
                thumb.emplace();
                for(int y=0;y<ViewThumbnail::height;++y){
                    if(!reader.read()||reader.text.size()!=4u*ViewThumbnail::width)return reader.error("invalid thumbnail row");
                    for(int x=0;x<ViewThumbnail::width;++x){
                        unsigned value=0;
                        for(int i=0;i<4;++i){
                            const char ch=reader.text[static_cast<std::size_t>(x*4+i)];
                            int nibble=ch>='0'&&ch<='9'?ch-'0':ch>='a'&&ch<='f'?ch-'a'+10:-1;
                            if(nibble<0)return reader.error("invalid thumbnail color");
                            value=(value<<4u)|static_cast<unsigned>(nibble);
                        }
                        thumb->pixels[static_cast<std::size_t>(y*ViewThumbnail::width+x)]=static_cast<std::uint16_t>(value);
                    }
                }
                if(!reader.read())return reader.error("truncated view after thumbnail");
            }
            if(reader.text!="endview"||!staged.store_view(id,name,std::move(set)))
                return reader.error("invalid or truncated view terminator");
            if(thumb)staged.set_thumbnail(id,std::move(*thumb));
        }
        return reader.error("missing end record, unreadable file or input limit exceeded");
    } catch (const std::ios_base::failure&) { return reader.error("input stream failure"); }
}

} // namespace gma2port
