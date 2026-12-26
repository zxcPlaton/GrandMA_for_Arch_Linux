#pragma once
#include "gma2port/view_store.hpp"
#include "gma2port/stage6_window_state_io.hpp"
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
inline constexpr std::size_t kMaxLineBytes = 4096;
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
    data << "GMA2PORT_VIEWS 9 " << C << ' ' << S << ' ' << Store::kButtons << '\n';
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
                     << f.x << ' ' << f.y << ' ' << f.w << ' ' << f.h << ' ' << arr.pool_grids[cell].columns << ' ' << arr.pool_grids[cell].rows;
                const auto& option=arr.options[cell];const auto& seq=option.sequence;
                data << ' ' << option.native_type << ' ' << static_cast<int>(seq.link) << ' ' << static_cast<int>(seq.cue_mode)
                     << ' ' << seq.executor_slot << ' ' << seq.manual_cue << ' ' << seq.tracking << ' ' << seq.cue_only
                     << ' ' << seq.selection_only << ' ' << seq.auto_scroll << ' ' << seq.vertical
                     << ' ' << static_cast<int>(option.info_link) << ' ' << (option.info_target?1:0);
                if(option.info_target)data << ' ' << static_cast<int>(option.info_target->kind) << ' ' << option.info_target->primary << ' ' << option.info_target->secondary;
                const auto& geo=option.native_geometry;
                data << ' ' << geo.x << ' ' << geo.y << ' ' << geo.columns << ' ' << geo.rows << ' ' << geo.canvas_columns << ' ' << geo.canvas_rows << ' ' << static_cast<int>(geo.authority);
                const auto& m=option.monitor;
                data << ' ' << static_cast<int>(m.clock_mode) << ' ' << static_cast<int>(m.clock_readout)
                     << ' ' << m.clock_offset_minutes << ' ' << m.timer_number << ' ' << std::quoted(m.clock_label)
                     << ' ' << static_cast<int>(m.playback_tab) << ' ' << m.font_size
                     << ' ' << static_cast<int>(m.effect_mode) << ' ' << static_cast<int>(m.sequence_link)
                     << ' ' << m.my_playbacks << ' ' << m.preview_playbacks << ' ' << m.link_encoders
                     << ' ' << m.off_mode << ' ' << m.show_info << ' ' << m.follow_selection
                     << ' ' << m.show_executor_effects << ' ' << m.show_pool_effects
                     << ' ' << m.auto_scroll << ' ' << m.show_empty;
                const auto& layout=option.layout;const auto& color=option.color;
                data << ' ' << layout.linked_layout << ' ' << layout.auto_fit << ' ' << layout.center_x << ' ' << layout.center_y
                     << ' ' << layout.zoom << ' ' << static_cast<int>(layout.tool)
                     << ' ' << static_cast<int>(color.page) << ' ' << static_cast<int>(color.linked) << ' ' << static_cast<int>(color.engine)
                     << ' ' << color.hide_labels;
                for(const auto& filter:option.system.filters)data << ' ' << std::quoted(filter);
                data << ' ' << option.system.performance_draw << ' ' << bool(option.native_data) << ' ' << option.native_data_semantics_verified;
                if(option.native_data)for(auto word:*option.native_data)data << ' ' << word;
                const auto& aux=option.stage5;
                data << ' ' << std::quoted(aux.smart.preferred.feature) << ' ' << std::quoted(aux.smart.preferred.attribute)
                     << ' ' << std::quoted(aux.smart.preferred.subattribute) << ' ' << static_cast<int>(aux.smart.symbols)
                     << ' ' << std::quoted(aux.help.topic) << ' ' << aux.camera_link.fixed_slot << ' ' << aux.selection_row_height
                     << ' ' << aux.timecode_view_start << ' ' << aux.timecode_visible_ticks;
                if(!write_stage6_window_options(data,option.stage6))return {false,"Invalid stage6 window settings"};
                data << '\n';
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
           tag!="GMA2PORT_VIEWS"||(version<1||version>9)||cells==0||cells>C||screens!=S||buttons!=Store::kButtons)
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
                    if(!(row>>tag>>index>>window>>pool>>f.x>>f.y>>f.w>>f.h)||(version>=4&&!(row>>arr.pool_grids[cell].columns>>arr.pool_grids[cell].rows))||!arr.pool_grids[cell].valid()||
                       tag!="cell"||index!=cell||!f.valid()||
                       !valid_enum<W>(window,valid_window)||!valid_enum<P>(pool,valid_pool))
                        return reader.error("invalid cell, geometry or enum");
                    if(version>=5){
                        auto& opt=arr.options[cell];auto& seq=opt.sequence;
                        int sl=0,cm=0,tr=0,co=0,sel=0,as=0,vert=0,il=0,has_target=0;
                        auto bit=[](int n){return n==0||n==1;};
                        if(!(row>>opt.native_type>>sl>>cm>>seq.executor_slot>>seq.manual_cue>>tr>>co>>sel>>as>>vert>>il>>has_target)||
                            !bit(tr)||!bit(co)||!bit(sel)||!bit(as)||!bit(vert)||!bit(has_target)||sl<0||sl>2||cm<0||cm>3||il<0||il>4)
                            return reader.error("invalid window options");
                        seq.link=static_cast<SequenceSheetLink>(sl);seq.cue_mode=static_cast<SequenceCueMode>(cm);
                        seq.tracking=tr;seq.cue_only=co;seq.selection_only=sel;seq.auto_scroll=as;seq.vertical=vert;opt.info_link=static_cast<InfoLink>(il);
                        if(has_target){InfoObjectKey key;int kind=0;if(!(row>>kind>>key.primary>>key.secondary)||kind<=0||kind>static_cast<int>(InfoObjectKind::Plugin))return reader.error("invalid Info link target");key.kind=static_cast<InfoObjectKind>(kind);opt.info_target=key;}
                        auto& geo=opt.native_geometry;int authority=0;
                        if(!(row>>geo.x>>geo.y>>geo.columns>>geo.rows>>geo.canvas_columns>>geo.canvas_rows>>authority)||authority<0||authority>3)return reader.error("invalid native cell geometry");
                        geo.authority=static_cast<NativeCanvasAuthority>(authority);
                        auto& m=opt.monitor;int clock=0,readout=0,playback=0,effect=0,link=0;
                        if(!(row>>clock>>readout>>m.clock_offset_minutes>>m.timer_number>>std::quoted(m.clock_label)
                             >>playback>>m.font_size>>effect>>link
                             >>m.my_playbacks>>m.preview_playbacks>>m.link_encoders>>m.off_mode>>m.show_info
                             >>m.follow_selection>>m.show_executor_effects>>m.show_pool_effects>>m.auto_scroll>>m.show_empty))
                            return reader.error("invalid monitor window options");
                        m.clock_mode=static_cast<MonitorClockMode>(clock);m.clock_readout=static_cast<MonitorClockReadout>(readout);
                        m.playback_tab=static_cast<MonitorPlaybackTab>(playback);m.effect_mode=static_cast<MonitorEffectMode>(effect);
                        m.sequence_link=static_cast<MonitorSequenceLink>(link);
                        if(version>=6){
                            auto& layout=opt.layout;auto& color=opt.color;int tool=0,page=0,linked=0,engine=0;
                            if(!(row>>layout.linked_layout>>layout.auto_fit>>layout.center_x>>layout.center_y>>layout.zoom>>tool>>page>>linked>>engine>>color.hide_labels))
                                return reader.error("invalid Layout/Color window options");
                            layout.tool=static_cast<LayoutTool>(tool);color.page=static_cast<ColorWindowPage>(page);color.linked=static_cast<ColorWindowLink>(linked);color.engine=static_cast<ColorWindowEngine>(engine);
                        }
                        if(version>=7){
                            for(auto& filter:opt.system.filters)if(!(row>>std::quoted(filter)))return reader.error("invalid System window filter");
                            bool has_data=false;
                            if(!(row>>opt.system.performance_draw>>has_data>>opt.native_data_semantics_verified))return reader.error("invalid System/native window metadata");
                            if(has_data){std::array<std::uint32_t,4> words{};for(auto& word:words)if(!(row>>word))return reader.error("invalid raw native window data");opt.native_data=words;}
                        }
                        if(version>=8){
                            auto& aux=opt.stage5;int symbols=0;
                            auto quoted_field=[&](std::string& value){row>>std::ws;return row.peek()=='"'&&bool(row>>std::quoted(value));};
                            if(!quoted_field(aux.smart.preferred.feature)||!quoted_field(aux.smart.preferred.attribute)||
                               !quoted_field(aux.smart.preferred.subattribute)||!(row>>symbols)||symbols<0||symbols>2||
                               !quoted_field(aux.help.topic)||!(row>>aux.camera_link.fixed_slot>>aux.selection_row_height>>
                                    aux.timecode_view_start>>aux.timecode_visible_ticks))
                                return reader.error("invalid stage5 window settings");
                            aux.smart.symbols=static_cast<SmartSymbols>(symbols);
                        }
                        if(version>=9&&!read_stage6_window_options(row,opt.stage6))return reader.error("invalid stage6 window settings");
                        if(!opt.valid())return reader.error("invalid window options");
                    }
                    if(!finished(row))return reader.error("trailing cell data");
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
