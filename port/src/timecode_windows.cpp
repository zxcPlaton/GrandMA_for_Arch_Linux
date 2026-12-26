#include "gma2port/timecode_windows.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
namespace gma2port {
namespace {
constexpr std::int64_t min_visible=100,max_visible=TimecodeStore::max_tick;
std::int64_t span(const TimecodeWindowState& st){return std::clamp(st.visible_ticks,min_visible,max_visible);}
std::int64_t begin(const TimecodeWindowState& st){return std::clamp(st.view_start,std::int64_t{0},max_visible-span(st));}
void normalize(TimecodeWindowState& st){st.visible_ticks=span(st);st.view_start=begin(st);}
int first_slot(const TimecodeWindowLayout& l,TimecodeWindowKind k,const TimecodeWindowState& st){
    const int limit=static_cast<int>(k==TimecodeWindowKind::Slots?TimecodeStore::slot_count:TimecodeStore::max_objects);
    return std::clamp(st.first_slot,1,std::max(1,limit-std::max(1,l.visible_slots())+1));
}
void label(Surface& s,Rect r,std::string text,std::uint32_t color,int font=11,bool center=false){
    if(r.empty()||r.w<3||r.h<3)return;
    font=std::min(font,r.h);
    while(!text.empty()&&stroke_text_width(text,font)>r.w){
        std::size_t pos=text.size()-1;
        while(pos>0&&(static_cast<unsigned char>(text[pos])&0xc0)==0x80)--pos;
        text.resize(pos);
    }
    if(!text.empty())s.stroke_text_line(center?r.x+(r.w-stroke_text_width(text,font))/2:r.x,r.y+(r.h-font)/2,text,color,font);
}
void fill(Surface&s,Rect r,std::uint32_t color){if(!r.empty())s.fill_rect(r.x,r.y,r.w,r.h,color);}
void frame(Surface&s,Rect r,std::uint32_t color){if(!r.empty())s.frame_rect(r.x,r.y,r.w,r.h,color);}
Rect inset(Rect r,int n=2){return {r.x+n,r.y+n,std::max(0,r.w-2*n),std::max(0,r.h-2*n)};}
void button(Surface& s,const Theme& t,Rect r,const char* text,bool enabled,bool active=false){
    if(r.empty())return;
    fill(s,r,active?t.key_face_lit:t.panel_dark);frame(s,r,active?t.accent_dark:t.frame);
    label(s,inset(r),text,!enabled?t.text_dim:active?t.accent:t.text,10,true);
}
std::string object_caption(unsigned n,const TimecodeObject* o){
    if(o&&!o->name.empty())return o->name;
    return "Timecode "+std::to_string(n);
}
std::string source_caption(const TimecodeObject& o){
    if(o.source==TimecodeSource::Internal)return "Internal";
    if(o.source==TimecodeSource::SelectedSlot)return "Selected local slot";
    return "Local slot "+std::to_string(o.source_slot);
}
PoolGridShape default_shape(Rect body){
    if(body.w<20||body.h<34)return {};
    int c=std::clamp(body.w/86,1,128),r=std::clamp(body.h/55,1,128);
    r=std::min(r,4096/c);
    return {c,r};
}
int x_at(const Rect& r,std::int64_t first,std::int64_t width,std::int64_t tick){
    const auto relative=std::clamp(tick-first,std::int64_t{0},width);
    return r.x+static_cast<int>(relative*std::max(0,r.w-1)/width);
}
TimecodeWindowAction result(TimecodeResult r,bool keep=false){return {true,r.ok,keep,std::move(r.message)};}
void header(Surface& s,const Theme& t,Rect r,const std::string& text){
    fill(s,r,t.panel);frame(s,r,t.frame);
    if(r.w<8||r.h<8)return;
    const int d=std::max(1,std::min({10,r.h-2,r.w/3}));
    s.disc(static_cast<float>(r.x+2)+static_cast<float>(d)*.5f,
           static_cast<float>(r.y+2)+static_cast<float>(d)*.5f,static_cast<float>(d)*.45f,t.trackball);
    label(s,{r.x+d+4,r.y+1,std::max(0,r.w-d-5),std::min(r.h-2,14)},text,t.text,11);
}
void source_line(Surface&s,const Theme&t,Rect r,const TimecodeStore&store,unsigned slot){
    if(r.empty())return;
    const auto* c=store.clock(slot);
    const auto caption="Slot "+std::to_string(slot)+" local: "+(c?timecode_text(c->tick):"Unavailable");
    label(s,inset(r),caption,c&&c->generated?t.text:t.text_dim,10);
}
}
const char* timecode_transport_name(TimecodeTransport r){
    switch(r){case TimecodeTransport::Stopped:return "Stopped";case TimecodeTransport::Playing:return "Playing";
        case TimecodeTransport::Paused:return "Paused";case TimecodeTransport::Recording:return "Recording";}
    return "Unavailable";
}
std::string timecode_event_name(const TimecodeEvent&e){
    switch(e.action){case TimecodeAction::Go:return "Go";case TimecodeAction::GoBack:return "GoBack";
        case TimecodeAction::Off:return "Off";case TimecodeAction::Pause:return "Pause";
        case TimecodeAction::Goto:return "Goto "+std::to_string(e.cue);
        case TimecodeAction::Fader:return "Fader "+std::to_string(static_cast<int>(std::lround(e.fader*100.)))+"%";}
    return "Unavailable";
}
std::vector<TimecodeTrack> timecode_tracks(const TimecodeObject* o){
    std::vector<TimecodeTrack> tracks;
    if(!o||!o->events_known||o->native)return tracks;
    std::map<std::pair<unsigned,unsigned>,std::vector<std::size_t>> grouped;
    for(std::size_t i=0;i<o->events.size();++i){
        const auto&e=o->events[i];grouped[{e.page,e.executor}].push_back(i);
    }
    tracks.reserve(grouped.size());
    for(auto&[key,indices]:grouped)tracks.push_back({key.first,key.second,std::move(indices)});
    return tracks;
}
TimecodeWindowLayout timecode_window_layout(Rect body,TimecodeWindowKind kind,PoolGridShape shape){
    TimecodeWindowLayout l;l.body=body;
    if(body.empty())return l;
    if(kind!=TimecodeWindowKind::Timeline){
        // Native TCOD/TCSP first cell is a header. TCOD next two cells
        // are source info, never Timecode object slots.
        l.grid=pool_grid_layout(body,shape.valid()&&shape.columns?shape:default_shape(body));
        if(!l.grid.header_tile)return l;
        l.header=pool_grid_header(l.grid);l.first_physical=kind==TimecodeWindowKind::Pool?3:1;
        if(kind==TimecodeWindowKind::Pool){
            l.source_info={pool_grid_physical_rect(l.grid,1),pool_grid_physical_rect(l.grid,2)};
            const auto a=l.source_info[0],b=l.source_info[1];
            if(!a.empty()&&!b.empty()&&a.y==b.y){
                l.info_panel={a.x,a.y,b.x+b.w-a.x,a.h};
                l.source_info={Rect{l.info_panel.x+1,l.info_panel.y+1,l.info_panel.w-2,l.info_panel.h/2-1},
                    Rect{l.info_panel.x+1,l.info_panel.y+l.info_panel.h/2,l.info_panel.w-2,l.info_panel.h-l.info_panel.h/2-1}};
            }
        }
        return l;
    }
    if(body.w<96||body.h<72)return l;
    const int status_h=std::clamp(body.h/12,13,28),toolbar_h=std::clamp(body.h/10,16,30),
              ruler_h=std::clamp(body.h/12,14,24);
    l.status={body.x+1,body.y+1,body.w-2,status_h};
    l.toolbar={body.x+1,l.status.y+l.status.h+1,body.w-2,toolbar_h};
    std::array<Rect*,8> controls{&l.record,&l.play,&l.pause,&l.stop,&l.pan_left,&l.pan_right,&l.zoom_out,&l.zoom_in};
    for(std::size_t i=0;i<controls.size();++i){
        const auto n=static_cast<int>(i);
        const int left=l.toolbar.x+n*l.toolbar.w/8,right=l.toolbar.x+(n+1)*l.toolbar.w/8;
        *controls[i]={left+1,l.toolbar.y+1,std::max(0,right-left-2),l.toolbar.h-2};
    }
    const int left=std::clamp(body.w/4,45,std::min(190,body.w/2)),ruler_y=l.toolbar.y+l.toolbar.h+1;
    l.ruler={body.x+left+1,ruler_y,std::max(0,body.w-left-2),ruler_h};
    int content_y=ruler_y+ruler_h,content_h=std::max(0,body.y+body.h-content_y-1);
    l.track_names={body.x+1,content_y,left-1,content_h};
    l.tracks={l.ruler.x,content_y,l.ruler.w,content_h};
    l.row_h=std::clamp(body.h/10,18,29);l.visible_tracks=l.tracks.h/l.row_h;
    return l;
}
Rect timecode_window_card_rect(const TimecodeWindowLayout& l,int i){
    if(i<0||i>=l.visible_slots())return {};
    return pool_grid_physical_rect(l.grid,i+l.first_physical);
}
TimecodeSlotCardLayout timecode_slot_card_layout(Rect r){
    TimecodeSlotCardLayout l;l.frame=r;
    if(r.empty())return l;
    int top=std::max(1,r.h/2),indexh=std::min(13,top);
    l.index={r.x+2,r.y+1,std::max(0,r.w-4),indexh};
    l.clock={r.x+2,r.y+indexh+1,std::max(0,r.w-4),std::max(0,top-indexh-1)};
    l.label={r.x+1,r.y+top,r.w-2,std::max(0,r.h-top-1)};
    if(r.h>=42&&r.w>=48){
        // Measured lower selected tile is green. This small, explicitly
        // local generator button is the port's control, not an asserted
        // original remote LTC/MTC settings dialog.
        const int h=std::min(16,std::max(12,l.label.h/2));
        l.generator={l.label.x+1,l.label.y+l.label.h-h,l.label.w-2,h-1};
        l.label.h-=h;
    }
    return l;
}
unsigned timecode_window_slot_at(const TimecodeWindowLayout& l,TimecodeWindowKind kind,
                                 const TimecodeWindowState& st,int x,int y){
    if(kind==TimecodeWindowKind::Timeline)return 0;
    const int first=first_slot(l,kind,st);
    const unsigned max=kind==TimecodeWindowKind::Slots?TimecodeStore::slot_count:TimecodeStore::max_objects;
    for(int i=0;i<l.visible_slots();++i){
        const unsigned n=static_cast<unsigned>(first+i);
        if(n>max)break;
        if(timecode_window_card_rect(l,i).contains(x,y))return n;
    }
    return 0;
}
std::int64_t timecode_time_at(const TimecodeWindowLayout& l,const TimecodeWindowState& st,int x){
    if(l.ruler.empty())return begin(st);
    const int px=std::clamp(x-l.ruler.x,0,std::max(0,l.ruler.w-1));
    return begin(st)+static_cast<std::int64_t>(px)*span(st)/std::max(1,l.ruler.w-1);
}
void render_timecode_window(Surface& s,const Theme& t,Rect body,TimecodeWindowKind kind,
                           const TimecodeStore& store,const TimecodeWindowState& state,PoolGridShape shape){
    if(body.empty())return;
    fill(s,body,t.well);frame(s,body,t.frame);
    const auto l=timecode_window_layout(body,kind,shape);
    if(kind!=TimecodeWindowKind::Timeline){
        header(s,t,l.header,"Timecode");
        if(kind==TimecodeWindowKind::Slots&&l.header.h>=26)
            label(s,{l.header.x+2,l.header.y+14,l.header.w-4,l.header.h-15},"Local slots",t.text_dim,9);
        if(kind==TimecodeWindowKind::Pool){
            if(!l.info_panel.empty()){fill(s,l.info_panel,t.well);frame(s,l.info_panel,t.accent_dark);}
            else for(const auto r:l.source_info){fill(s,r,t.well);frame(s,r,t.accent_dark);}
            source_line(s,t,l.source_info[0],store,1);source_line(s,t,l.source_info[1],store,2);
            if(l.header.h>=26)label(s,{l.header.x+2,l.header.y+14,l.header.w-4,l.header.h-15},
                store.native_pool_complete()?"LTC/MTC unavailable":"Native pool unknown",t.accent_dark,9);
        }
        const int first=first_slot(l,kind,state);
        const unsigned limit=kind==TimecodeWindowKind::Slots?TimecodeStore::slot_count:TimecodeStore::max_objects;
        for(int i=0;i<l.visible_slots();++i){
            const auto n=static_cast<unsigned>(first+i);
            const auto r=timecode_window_card_rect(l,i);if(r.empty())continue;
            fill(s,r,t.background);frame(s,r,t.frame);
            if(n>limit)continue;
            if(kind==TimecodeWindowKind::Slots){
                const auto* c=store.clock(n);if(!c)continue;
                const auto tile=timecode_slot_card_layout(r);fill(s,inset(r,1),t.well);
                label(s,tile.index,std::to_string(n),t.text_dim,10);
                label(s,tile.clock,timecode_text(c->tick),c->generated?t.text:t.text_dim,10,true);
                fill(s,tile.label,n==store.selected_slot()?0x008f00:t.panel);
                label(s,inset(tile.label,1),"TC Slot "+std::to_string(n),t.text,10);
                button(s,t,tile.generator,c->generated?"Local Stop":"Local Start",true,c->generated);
                continue;
            }
            const auto* o=store.find(n);
            label(s,{r.x+2,r.y+1,r.w-4,std::min(12,r.h-2)},std::to_string(n),o?t.text:t.text_dim,10);
            if(!o){
                if(!store.native_pool_complete()&&r.h>=24)
                    label(s,{r.x+2,r.y+r.h/2,r.w-4,r.h-r.h/2-1},"?",t.accent_dark,9);
                continue;
            }
            if(r.h>=18){
                Rect lower{r.x+1,r.y+r.h/2,r.w-2,r.h-r.h/2-1};
                fill(s,lower,n==store.selected()?0x008f00:t.panel);
                label(s,inset(lower,1),object_caption(n,o),o->events_known?t.text:t.accent_dark,10);
            }
            if(r.h>=30){
                const auto* rt=store.runtime(n);
                std::string status=o->native||!o->events_known?"Native unavailable":rt?timecode_transport_name(rt->transport):"Unavailable";
                label(s,{r.x+2,r.y+12,r.w-4,std::max(0,r.h/2-12)},status,o->events_known?t.text_dim:t.accent_dark,9);
            }
            if(state.copy_source==n)frame(s,r,t.accent);
        }
        return;
    }
    if(l.status.empty())return;
    const auto selected=store.selected();
    const auto* o=store.find(selected);const auto* rt=store.runtime(selected);
    const bool local=o&&rt&&o->events_known&&!o->native;
    const bool is_play=local&&rt->transport==TimecodeTransport::Playing,
               is_paused=local&&rt->transport==TimecodeTransport::Paused,
               is_record=local&&rt->transport==TimecodeTransport::Recording,
               is_stop=local&&rt->transport==TimecodeTransport::Stopped;
    fill(s,l.status,t.title_blue);
    std::string title=!o?"Timecode View: no selected object":!local?"Timecode "+std::to_string(selected)+": native data unavailable":
        object_caption(selected,o)+" | "+timecode_text(rt->tick)+" | "+timecode_transport_name(rt->transport)+" | "+source_caption(*o);
    if(local&&!rt->error.empty())title+=" | "+rt->error;
    label(s,inset(l.status),std::move(title),t.title_blue_text,11);
    button(s,t,l.record,"Record",is_stop&&o->events.empty()&&o->source==TimecodeSource::Internal,is_record);
    button(s,t,l.play,"Go",local&&o->duration>0&&!is_record,is_play);
    button(s,t,l.pause,"Pause",is_play,is_paused);
    button(s,t,l.stop,"Stop",local&&!is_stop);
    button(s,t,l.pan_left,"<",begin(state)>0);button(s,t,l.pan_right,">",begin(state)+span(state)<max_visible);
    button(s,t,l.zoom_out,"Zoom -",span(state)<max_visible);button(s,t,l.zoom_in,"Zoom +",span(state)>min_visible);
    fill(s,l.ruler,t.panel_dark);frame(s,l.ruler,t.frame);
    fill(s,l.track_names,t.panel_dark);fill(s,l.tracks,t.well);frame(s,l.tracks,t.frame);
    // Empty and unknown-native timelines have no invented event tracks or
    // running cursor. A local ruler is just a view scale in centiseconds.
    const auto start=begin(state),width=span(state);
    const int divisions=std::clamp(l.ruler.w/105,1,10);
    for(int i=0;i<=divisions;++i){
        const auto tick=start+width*i/divisions;
        const int x=x_at(l.ruler,start,width,tick);
        fill(s,{x,l.ruler.y+l.ruler.h-5,1,5},t.text_dim);
        if(i<divisions)label(s,{x+2,l.ruler.y+1,std::max(0,l.ruler.w/divisions-3),l.ruler.h-6},
            timecode_text(tick),t.text_dim,9);
    }
    if(!local){
        label(s,inset(l.tracks,4),o?"Native timecode events unavailable":"No selected Timecode",o?t.accent_dark:t.text_dim,11,true);
        return;
    }
    const auto tracks=timecode_tracks(o);
    const auto visible=static_cast<std::size_t>(std::max(0,l.visible_tracks));
    const auto first=std::min(state.first_track,tracks.size()>visible?tracks.size()-visible:0);
    for(std::size_t i=0;i<visible&&first+i<tracks.size();++i){
        const auto& track=tracks[first+i];
        const int y=l.tracks.y+static_cast<int>(i)*l.row_h;
        Rect names{l.track_names.x,y,l.track_names.w,l.row_h},row{l.tracks.x,y,l.tracks.w,l.row_h};
        fill(s,names,t.panel_dark);frame(s,names,t.frame);
        fill(s,row,i%2?t.background:t.well);frame(s,row,t.frame);
        label(s,inset(names),"Exec "+std::to_string(track.page)+"."+std::to_string(track.executor),t.text,10);
        for(auto event_index:track.event_indices){
            const auto& e=o->events[event_index];
            if(e.tick<start)continue;
            if(e.tick>start+width)break;
            const int x=x_at(row,start,width,e.tick);
            const std::uint32_t color=e.action==TimecodeAction::Go||e.action==TimecodeAction::Goto?0x00b000:t.accent_dark;
            fill(s,{x,y+3,2,std::max(1,l.row_h-6)},color);
            label(s,{x+3,y+1,std::max(0,std::min(76,row.x+row.w-x-3)),l.row_h-2},timecode_event_name(e),color,9);
        }
    }
    if(tracks.empty())label(s,inset(l.tracks,3),"No authored events",t.text_dim,11,true);
    if(rt->tick>=start&&rt->tick<=start+width){
        const int x=x_at(l.tracks,start,width,rt->tick);
        fill(s,{x,l.tracks.y,1,l.tracks.h},0x00bfff);
        fill(s,{x,l.ruler.y,1,l.ruler.h},0x00bfff);
    }
}
TimecodeWindowAction timecode_window_click(TimecodeStore& store,TimecodeWindowState& st,
                    Rect body,PoolGridShape shape,TimecodeWindowKind kind,int x,int y,int button_id,PendingVerb verb){
    if(!body.contains(x,y))return {};
    const auto l=timecode_window_layout(body,kind,shape);
    if(verb!=PendingVerb::Copy)st.copy_source.reset();
    if(kind!=TimecodeWindowKind::Timeline){
        if(button_id==4||button_id==5){
            const int limit=static_cast<int>(kind==TimecodeWindowKind::Slots?TimecodeStore::slot_count:TimecodeStore::max_objects);
            st.first_slot=std::clamp(first_slot(l,kind,st)+(button_id==5?1:-1)*std::max(1,l.grid.columns),
                1,std::max(1,limit-std::max(1,l.visible_slots())+1));
            return {true,true,st.copy_source.has_value(),{}};
        }
        if(button_id!=1)return {};
        const auto n=timecode_window_slot_at(l,kind,st,x,y);
        if(!n)return {true,true,st.copy_source.has_value(),{}};
        if(kind==TimecodeWindowKind::Slots){
            if(verb!=PendingVerb::None&&verb!=PendingVerb::Select&&verb!=PendingVerb::Off)
                return {true,false,false,"External timecode inputs/settings unavailable"};
            const int i=static_cast<int>(n)-first_slot(l,kind,st);
            const auto tile=timecode_slot_card_layout(timecode_window_card_rect(l,i));
            if(verb==PendingVerb::Off)return result(store.stop_clock(n));
            if(verb==PendingVerb::None&&tile.generator.contains(x,y)){
                const auto* c=store.clock(n);
                return result(c&&c->generated?store.stop_clock(n):store.start_clock(n));
            }
            return result(store.select_clock(n));
        }
        switch(verb){
            case PendingVerb::None:case PendingVerb::Select:return result(store.select(n));
            case PendingVerb::Store:return result(store.store(n,""));
            case PendingVerb::Delete:return result(store.erase(n));
            case PendingVerb::Copy:
                if(!st.copy_source){
                    const auto* o=store.find(n);const auto* rt=store.runtime(n);
                    if(!o||o->native||!o->events_known||!rt||rt->transport!=TimecodeTransport::Stopped)
                        return {true,false,false,"Timecode copy source unavailable"};
                    st.copy_source=n;return {true,true,true,"Select destination Timecode"};
                }else{const auto from=*st.copy_source;st.copy_source.reset();return result(store.copy(from,n));}
            case PendingVerb::Off:
                if(const auto* o=store.find(n);o&&o->events_known&&!o->native)return result(store.stop(n));
                return {true,false,false,"Native/unknown Timecode cannot be played"};
            default:return {true,false,false,"Pending command unavailable on Timecode Pool"};
        }
    }
    if(l.status.empty())return {true,false,false,"Timecode View too small"};
    if(button_id==4||button_id==5){
        const auto tracks=timecode_tracks(store.find(store.selected()));
        const auto visible=static_cast<std::size_t>(std::max(0,l.visible_tracks));
        const auto max=tracks.size()>visible?tracks.size()-visible:0;
        const auto current=std::min(st.first_track,max);
        st.first_track=button_id==5?std::min(max,current+1):current?current-1:0;
        return {true,true,false,{}};
    }
    if(button_id!=1)return {};
    if(verb!=PendingVerb::None&&verb!=PendingVerb::Select)
        return {true,false,false,"Use Timecode transport or Timecode pool for object commands"};
    auto change_zoom=[&](bool in){
        normalize(st);const auto center=st.view_start+st.visible_ticks/2;
        st.visible_ticks=in?std::max(min_visible,st.visible_ticks/2):std::min(max_visible,st.visible_ticks*2);
        st.view_start=center-st.visible_ticks/2;normalize(st);
        return TimecodeWindowAction{true,true,false,"Timeline scale "+timecode_text(st.visible_ticks)};
    };
    if(l.zoom_in.contains(x,y))return change_zoom(true);
    if(l.zoom_out.contains(x,y))return change_zoom(false);
    if(l.pan_left.contains(x,y)||l.pan_right.contains(x,y)){
        normalize(st);const auto d=std::max<std::int64_t>(1,st.visible_ticks/2);
        st.view_start+=l.pan_left.contains(x,y)?-d:d;normalize(st);
        return {true,true,false,{}};
    }
    const auto n=store.selected();const auto* o=store.find(n);
    const bool local=o&&o->events_known&&!o->native;
    if(l.record.contains(x,y)||l.play.contains(x,y)||l.pause.contains(x,y)||l.stop.contains(x,y)||l.ruler.contains(x,y)){
        if(!local)return {true,false,false,"No executable authored Timecode selected"};
        if(l.record.contains(x,y))return result(store.record(n));
        if(l.play.contains(x,y))return result(store.play(n));
        if(l.pause.contains(x,y))return result(store.pause(n));
        if(l.stop.contains(x,y))return result(store.stop(n));
        return result(store.seek(n,std::min(o->duration,timecode_time_at(l,st,x))));
    }
    // A row click is inspection only. It never writes an event or runs it.
    return {true,true,false,{}};
}
} // namespace gma2port

