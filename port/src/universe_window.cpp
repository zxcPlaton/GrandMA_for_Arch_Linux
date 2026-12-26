#include "gma2port/universe_window.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <bitset>
#include <utility>

namespace gma2port {
namespace {
int first_slot(const UniverseWindowState& st,PoolGridLayout g){
    return std::clamp(st.first_slot,1,std::max(1,kUniversePoolMax-std::max(1,g.slot_count())+1));
}
void label(Surface& s,Rect r,std::string text,std::uint32_t color,int font=10){
    if(r.empty()||r.w<3||r.h<3)return;
    font=std::min(font,r.h);
    while(!text.empty()&&stroke_text_width(text,font)>r.w){std::size_t pos=text.size()-1;
        while(pos>0&&(static_cast<unsigned char>(text[pos])&0xc0)==0x80)--pos;
        text.resize(pos);
    }
    if(!text.empty())s.stroke_text_line(r.x,r.y+(r.h-font)/2,text,color,font);
}
}
UniverseInventory universe_inventory(const PatchTable& patch){
    UniverseInventory result;
    std::map<std::uint16_t,std::bitset<512>> used;
    for(const auto& e:patch.entries()){
        if(!e.universe||!e.address||e.address>512||!e.footprint||e.footprint>513-e.address)continue;
        ++result[e.universe].fixtures;
        auto& bits=used[e.universe];
        for(unsigned n=e.address;n<unsigned(e.address)+e.footprint;++n)bits.set(n-1);
    }
    for(const auto& [u,bits]:used)result[u].patched_slots=bits.count();
    return result;
}
UniverseCard universe_window_card(int number,const UniverseWindowContext& ctx,const UniverseInventory& inventory){
    UniverseCard card;card.number=number;
    if(number<1||number>kUniversePoolMax)return card;
    card.selected=number==ctx.selected_universe;
    if(ctx.patch){
        const auto it=inventory.find(static_cast<std::uint16_t>(number));
        // No known patch is not evidence that native routing is disabled.
        card.usage=it==inventory.end()?UniverseUsage{}:it->second;
    }
    return card;
}
int universe_window_slot_at(Rect body,PoolGridShape shape,const UniverseWindowState& st,int x,int y){
    const auto g=pool_grid_layout(body,shape);
    const int cell=pool_grid_at(g,x,y),n=first_slot(st,g)+cell;
    return cell>=0&&n>=1&&n<=kUniversePoolMax?n:0;
}
void render_universe_window(Surface& s,const Theme& t,Rect body,const UniverseWindowState& state,
                            const UniverseWindowContext& ctx,PoolGridShape shape){
    if(body.empty())return;
    s.fill_rect(body.x,body.y,body.w,body.h,t.well);s.frame_rect(body.x,body.y,body.w,body.h,t.frame);
    const auto grid=pool_grid_layout(body,shape);const auto head=pool_grid_header(grid);
    if(!head.empty()){
        s.fill_rect(head.x,head.y,head.w,head.h,t.panel);
        s.frame_rect(head.x,head.y,head.w,head.h,t.frame);
        const int d=std::max(1,std::min({10,head.h-2,head.w/3}));
        if(head.w>=8&&head.h>=8)s.disc(static_cast<float>(head.x+2)+static_cast<float>(d)*.5f,
            static_cast<float>(head.y+2)+static_cast<float>(d)*.5f,static_cast<float>(d)*.45f,t.trackball);
        label(s,{head.x+d+4,head.y+1,std::max(0,head.w-d-5),std::min(head.h-2,13)},
              "Universes",t.text,10);
        if(head.h>=22)label(s,{head.x+2,head.y+13,head.w-4,std::min(12,head.h-13)},
            ctx.active_protocol?std::string(ctx.active_protocol)+" (desk)":"Output disabled",ctx.active_protocol?t.text:t.text_dim,9);
        if(head.h>=35)label(s,{head.x+2,head.y+25,head.w-4,head.h-26},
            "Native routes unknown",t.accent_dark,9);
    }
    const auto inventory=ctx.patch?universe_inventory(*ctx.patch):UniverseInventory{};
    const int first=first_slot(state,grid);
    for(int i=0;i<grid.slot_count();++i){
        const int n=first+i;if(n<1||n>kUniversePoolMax)break;
        const auto card=universe_window_card(n,ctx,inventory);
        const auto r=pool_grid_rect(grid,i);
        if(r.empty())continue;
        const bool patched=card.usage&&card.usage->patched_slots>0;
        s.fill_rect(r.x,r.y,r.w,r.h,patched?t.panel_dark:t.background);
        s.frame_rect(r.x,r.y,r.w,r.h,card.selected?0x00ff00:patched?t.text_dim:t.frame);
        label(s,{r.x+2,r.y+1,r.w-4,std::min(12,r.h-2)},std::to_string(n),patched?t.text:t.text_dim);
        if(r.h>=21){
            const auto text=!card.usage?"Patch unknown":patched?std::to_string(card.usage->patched_slots)+"/512":"No patch";
            label(s,{r.x+2,r.y+13,r.w-4,std::min(12,r.h-13)},text,!card.usage?t.accent_dark:patched?t.text:t.text_dim,9);
        }
        if(r.h>=34&&patched)label(s,{r.x+2,r.y+25,r.w-4,r.h-26},
            std::to_string(card.usage->fixtures)+" fixture(s)",t.text_dim,9);
    }
}
UniverseWindowAction universe_window_click(Rect body,PoolGridShape shape,
                    UniverseWindowState& state,const UniverseWindowContext&,int x,int y,int button,PendingVerb verb){
    if(!body.contains(x,y))return {};
    const auto grid=pool_grid_layout(body,shape);
    if(button==4||button==5){
        state.first_slot=std::clamp(first_slot(state,grid)+(button==5?1:-1)*std::max(1,grid.columns),
                                   1,std::max(1,kUniversePoolMax-std::max(1,grid.slot_count())+1));
        return {true,true,{},{}};
    }
    if(button!=1)return {};
    const int n=universe_window_slot_at(body,shape,state,x,y);
    if(n==0)return {true,true,{},{}};
    if(verb!=PendingVerb::None&&verb!=PendingVerb::Select)
        return {true,false,{},"Universe output/routing edits unavailable; patch and output unchanged"};
    return {true,true,static_cast<std::uint16_t>(n),"DMX monitor: Universe "+std::to_string(n)};
}
} // namespace gma2port

