#include "gma2port/page_windows.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <utility>

namespace gma2port {
namespace {
constexpr std::array<std::pair<int,int>,3> ranges{{{1,30},{101,130},{201,220}}};
constexpr std::size_t idx(PagePhysicalDomain d){return static_cast<std::size_t>(d);}
std::string caption(int n){return "Page "+std::to_string(n);}
bool in_range(int number){return number>=1&&number<=kPagePoolMax;}
int first_slot(const PageWindowState& st,PoolGridLayout g){
    return std::clamp(st.first_slot,1,std::max(1,kPagePoolMax-std::max(1,g.slot_count())+1));
}
void label(Surface& s,Rect r,std::string text,std::uint32_t color,int font=10){
    if(r.empty()||r.w<3||r.h<3)return;
    font=std::min(font,r.h);
    while(!text.empty()&&stroke_text_width(text,font)>r.w){
        std::size_t pos=text.size()-1;
        while(pos>0&&(static_cast<unsigned char>(text[pos])&0xc0)==0x80)--pos;
        text.resize(pos);
    }
    if(!text.empty())s.stroke_text_line(r.x,r.y+(r.h-font)/2,text,color,font);
}
void page_label(Surface& s,Rect r,std::string value,std::uint32_t color){
    if(r.empty())return;
    // Wrap an authored long label when a measured native tile is narrow.
    // Avoid splitting UTF-8 byte sequences arbitrarily.
    constexpr int font=9;
    if(r.h<font*2||stroke_text_width(value,font)<=r.w){label(s,r,std::move(value),color,font);return;}
    std::size_t cut=0;
    for(std::size_t n=1;n<=value.size();++n){
        if(n<value.size()&&(static_cast<unsigned char>(value[n])&0xc0)==0x80)continue;
        if(stroke_text_width(value.substr(0,n),font)>r.w)break;
        cut=n;
    }
    if(cut==0){label(s,r,std::move(value),color,font);return;}
    auto word=value.rfind(' ',cut);
    if(word!=std::string::npos&&word>0)cut=word;
    auto first=value.substr(0,cut),second=value.substr(cut);
    while(!second.empty()&&second.front()==' ')second.erase(second.begin());
    label(s,{r.x,r.y,r.w,font},std::move(first),color,font);
    label(s,{r.x,r.y+font,r.w,font},std::move(second),color,font);
}
void draw_header(Surface& s,const Theme& t,Rect r,PageWindowKind k,bool partial){
    if(r.empty())return;
    s.fill_rect(r.x,r.y,r.w,r.h,t.panel);
    s.frame_rect(r.x,r.y,r.w,r.h,t.frame);
    const int d=std::max(1,std::min({10,r.h-2,r.w/3}));
    if(r.w>=8&&r.h>=8)s.disc(static_cast<float>(r.x+2)+static_cast<float>(d)*.5f,
        static_cast<float>(r.y+2)+static_cast<float>(d)*.5f,static_cast<float>(d)*.45f,t.trackball);
    const std::string title=k==PageWindowKind::Exec?"Exec":"Channel";
    const auto text=k==PageWindowKind::Channel?"Channel ?":partial?"Exec ?":title;
    label(s,{r.x+d+4,r.y+1,std::max(0,r.w-d-5),std::min(r.h-2,14)},text,t.text,11);
    if(k==PageWindowKind::Channel&&r.h>=30)
        label(s,{r.x+2,r.y+15,r.w-4,r.h-16},"Source unavailable",t.accent_dark,9);
    else if(partial&&r.h>=30)label(s,{r.x+2,r.y+15,r.w-4,r.h-16},"Data partial",t.accent_dark,9);
}
void fact(const ExecutorBank& bank,std::size_t i,PageDomainFacts& f){
    if(i>=bank.size())return;
    const auto& e=bank.executors()[i];
    ++f.available;
    if(e.sequence>0)++f.assigned;
    else if(e.native_occupied)++f.unresolved_occupied;
    else if(e.native_record_present)++f.explicit_unassigned;
}
}
PageCard page_window_card(PageWindowKind kind,int number,const PageWindowContext& ctx){
    PageCard out;out.number=number;
    if(!in_range(number)||kind==PageWindowKind::Channel||!ctx.bank)return out;
    const auto& bank=*ctx.bank;
    const auto page=static_cast<std::size_t>(number-1);
    out.fader_selected=ctx.fader_page==page;
    out.button_selected=ctx.button_page==page;
    const auto addressing=bank.addressing();
    if(addressing==ExecutorAddressing::NativePhysical){
        auto it=bank.page_labels().find(page);
        if(it==bank.page_labels().end()){out.state=PageCardState::Absent;return out;}
        out.state=PageCardState::NativeStored;
        out.label=it->second.empty()?caption(number):it->second;
        out.complete_physical_namespace=true;
        for(std::size_t d=0;d<ranges.size();++d)
            for(int n=ranges[d].first;n<=ranges[d].second;++n)
                if(auto i=bank.display_slot(page,n))fact(bank,*i,out.domains[d]);
        return out;
    }
    if(addressing==ExecutorAddressing::Physical){
        // A local allocation only reserves controls; it isn't a stored
        // named object. Page1 is the actual factory page. Other local
        // tiles become present only when an authored control exists.
        bool present=page==0&&bank.size()>0;
        out.complete_physical_namespace=page<bank.size()/ExecutorBank::kPhysicalPageSize;
        for(std::size_t d=0;d<ranges.size();++d)
            for(int n=ranges[d].first;n<=ranges[d].second;++n)
                if(auto i=bank.display_slot(page,n)){fact(bank,*i,out.domains[d]);present|=bank.has_saved_slot(*i);}
        out.state=present?PageCardState::LocalPage:PageCardState::Absent;
        if(present)out.label=caption(number);
        return out;
    }
    // Previous own legacy banks and conservative NativeButtons imports
    // are not proof of full physical page identity or fader/button aliases.
    // A native-fallback page is only evidenced by an actual saved record.
    bool present=false;
    auto& xkeys=out.domains[idx(PagePhysicalDomain::XKey)];
    for(int n=201;n<=220;++n){
        auto i=bank.display_slot(page,n);
        if(!i)continue;
        fact(bank,*i,xkeys);
        const auto& e=bank.executors()[*i];
        present|=addressing==ExecutorAddressing::Legacy||e.native_record_present||e.native_occupied||e.sequence>0;
    }
    if(present){out.state=PageCardState::PartialPage;out.label=caption(number);}
    // Otherwise identity is unknown, not a proved vacant native slot.
    return out;
}
int page_window_slot_at(Rect body,PoolGridShape shape,const PageWindowState& st,int x,int y){
    const auto g=pool_grid_layout(body,shape);
    const int cell=pool_grid_at(g,x,y);
    const int n=first_slot(st,g)+cell;
    return cell>=0&&in_range(n)?n:0;
}
void render_page_window(Surface& s,const Theme& t,Rect body,PageWindowKind kind,
                        const PageWindowState& state,const PageWindowContext& ctx,PoolGridShape shape){
    if(body.empty())return;
    s.fill_rect(body.x,body.y,body.w,body.h,t.well);
    s.frame_rect(body.x,body.y,body.w,body.h,t.frame);
    const auto grid=pool_grid_layout(body,shape);
    const bool partial=kind==PageWindowKind::Channel||!ctx.bank||!ctx.bank->physical_addressing();
    draw_header(s,t,pool_grid_header(grid),kind,partial);
    const int first=first_slot(state,grid);
    for(int i=0;i<grid.slot_count();++i){
        const int n=first+i;if(!in_range(n))break;
        const auto card=page_window_card(kind,n,ctx);
        const auto r=pool_grid_rect(grid,i);
        if(r.empty())continue;
        const bool present=card.selectable();
        s.fill_rect(r.x,r.y,r.w,r.h,present?t.well:t.background);
        s.frame_rect(r.x,r.y,r.w,r.h,present?t.text_dim:t.frame);
        if(present&&r.h>=15){
            const int mid=r.y+r.h/2;
            s.fill_rect(r.x+1,mid,std::max(0,r.w-2),std::max(0,r.y+r.h-mid-1),t.panel);
            page_label(s,{r.x+3,mid+1,std::max(0,r.w-6),std::max(0,r.y+r.h-mid-2)},
                       card.label,card.state==PageCardState::PartialPage?t.accent_dark:t.text);
        }
        const int nh=std::min(12,std::max(0,r.h-2));
        label(s,{r.x+2,r.y+1,std::max(0,r.w-4),nh},std::to_string(card.number),present?t.text:t.text_dim);
        if(card.state==PageCardState::Unknown&&r.h>=24)
            label(s,{r.x+3,r.y+r.h/2,r.w-6,r.h-r.h/2-2},"?",t.accent_dark,9);
        if(kind==PageWindowKind::Exec&&(card.fader_selected||card.button_selected)){
            // Measured BOTH selected marker is green FB (not a green fill).
            // F/B are separate local selection halves, derived from actual state.
            std::string mark=card.fader_selected?(card.button_selected?"FB":"F"):"B";
            const int mw=stroke_text_width(mark,9);
            label(s,{r.x+r.w-3-mw,r.y+1,mw,nh},std::move(mark),0x00ff00,9);
        }
    }
}
PageWindowAction page_window_click(Rect body,PoolGridShape shape,PageWindowKind kind,
                    PageWindowState& state,const PageWindowContext& ctx,int x,int y,int button,PendingVerb verb){
    if(!body.contains(x,y))return {};
    const auto grid=pool_grid_layout(body,shape);
    if(button==4||button==5){
        state.first_slot=std::clamp(first_slot(state,grid)+(button==5?1:-1)*std::max(1,grid.columns),
                                   1,std::max(1,kPagePoolMax-std::max(1,grid.slot_count())+1));
        return {true,true,{},{}};
    }
    if(button!=1)return {};
    const auto n=page_window_slot_at(body,shape,state,x,y);
    if(n==0)return {true,true,{},{}};
    if(kind==PageWindowKind::Channel)return {true,false,{},"Channel page data unavailable; cannot select or edit"};
    if(verb!=PendingVerb::None&&verb!=PendingVerb::Select)
        return {true,false,{},"Page pool Store/Edit/Delete/Copy are not implemented; source is unchanged"};
    const auto card=page_window_card(kind,n,ctx);
    if(!card.selectable()){
        if(card.state==PageCardState::Unknown)return {true,false,{},"Page identity unavailable in this source"};
        if(ctx.bank&&ctx.bank->addressing()==ExecutorAddressing::Physical)
            return {true,false,{},"Page is not stored; use Page n and assign local controls"};
        return {true,false,{},"Native page is not stored"};
    }
    return {true,true,static_cast<std::size_t>(n-1),
        "Page "+std::to_string(n)+(card.state==PageCardState::PartialPage?" (partial namespace)":"")};
}
} // namespace gma2port

