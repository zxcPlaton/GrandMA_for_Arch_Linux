#include "gma2port/native_view_projection.hpp"
#include "gma2port/native_view_thumbnail.hpp"
#include <memory>
#include <set>
#include <cassert>
#include <iostream>
using namespace gma2port;
using W=SessionState::WindowType;
NativeViewWidget widget(unsigned display,std::uint32_t t,int x,int y,int c,int r){return {t,display,false,false,x,y,r,c,{},false};}
void catalog_identity_tests(){
    // Every native-supported menu item resolves through the *same* command
    // route as manual creation. Distinct pool kinds may share WindowType::Pool
    // but their actual object routes cannot collapse into one generic pool.
    std::set<std::uint32_t> seen;
    NativeProfile profile;profile.slot=1;profile.name="Registry";
    NativeViewPage page;page.slot=1;profile.pages.emplace(1,page);
    unsigned slot=1;std::size_t stage6_notices=0,layout_notices=0;
    const auto all_expected_notices=[&](const auto& diagnostics){return diagnostics.size()==stage6_notices+layout_notices&&std::all_of(diagnostics.begin(),diagnostics.end(),[](const auto& d){return d.find("Native window options unavailable; local presentation defaults")!=std::string::npos||d.find("LAYO native link unavailable; explicitly choose a Layout")!=std::string::npos;});};
    for(std::size_t tab=0;tab<static_cast<std::size_t>(BasicWindowTab::Count);++tab){
      for(const auto& entry:basic_window_items(static_cast<BasicWindowTab>(tab))){
        if(!entry.native_type)continue;
        assert(seen.insert(entry.native_type).second);
        assert(basic_window_from_native_type(entry.native_type)==&entry);
        assert(entry.type&&entry.native_ready);
        W expected;assert(Ui::window_type_from_name(entry.type,expected));
        NativeView v;v.slot=slot;v.name="Registry "+std::to_string(slot);v.display_mask=2;
        v.widgets={widget(1,entry.native_type,2,1,7,3)};profile.views.emplace(slot,v);
        if(stage6_native_kind(entry.native_type)!=Stage6NativeKind::None)++stage6_notices;
        if(entry.native_type==0x4c41594fu)++layout_notices;
        auto projected=project_native_profile(profile,1);
        assert(all_expected_notices(projected.diagnostics));const auto* view=projected.views.find(slot);
        assert(view&&view->screens.at(2).windows[0]==expected);
        const auto& a=view->screens.at(2);assert((a.frames[0]==ViewFrame{2./16,1./8,7./16,3./8}));
        if(is_stage6_grid_pool(expected))assert((a.pool_grids[0]==PoolGridShape{7,3}));
        if(stage6_native_kind(entry.native_type)!=Stage6NativeKind::None)assert(a.options[0].stage6==Stage6PersistentOptions{}&&!a.options[0].native_data_semantics_verified);
        if(expected==W::Pool){PoolKind pool;assert(pool_kind_from_name(entry.type,pool));assert(a.pools[0]==pool);if(is_grid_pool(pool)||pool==PoolKind::Timer)assert((a.pool_grids[0]==PoolGridShape{7,3}));}
        ++slot;
      }
    }
    assert(seen.size()==67&&slot==68&&stage6_notices==11&&layout_notices==1&&!basic_window_from_native_type(0)&&!basic_window_from_native_type(0x54455354));
    NativeProjectionOptions fallback;fallback.native_physical_available=false;
    const auto packed=project_native_profile(profile,1,fallback);
    for(const auto& [id,v]:profile.views)if(v.widgets[0].type==0x57494e47u||v.widgets[0].type==0x504c4159u||v.widgets[0].type==0x42555454u)
        assert(packed.views.find(static_cast<int>(id))->screens.at(2).windows[0]==W::UnsupportedImported);
    NativeProfile stage6;stage6.slot=1;stage6.name="Opaque instance data";stage6.pages.emplace(1,page);
    unsigned s6=1;const std::array<std::uint32_t,4> opaque{7,0xffffffffu,12,34};
    for(auto raw:seen)if(stage6_native_kind(raw)!=Stage6NativeKind::None){NativeView v;v.slot=s6;v.name="Opaque stage6";v.display_mask=2;
      auto w=widget(1,raw,0,0,7,3);w.data_words=opaque;w.data_semantics_verified=true;v.widgets={w};stage6.views.emplace(s6++,v);}
    auto stage6_projected=project_native_profile(stage6,1);assert(stage6_projected.diagnostics.size()==11);
    for(const auto& [id,v]:stage6_projected.views.views()){(void)id;const auto& o=v.screens.at(2).options[0];assert(o.native_data==opaque&&!o.native_data_semantics_verified&&o.stage6==Stage6PersistentOptions{});}
    NativeProfile layout;layout.slot=1;layout.name="Measured class237 layout links";layout.pages.emplace(1,page);
    constexpr std::array<std::uint32_t,9> selected_words{24,63536,0,0xffffffffu,191,2,0,0,0};
    for(unsigned n=1;n<=4;++n){NativeView v;v.slot=n;v.name="Layout link";v.display_mask=2;auto w=widget(1,0x4c41594fu,0,0,7,3);
      NativeLayoutWidgetSettings d;d.raw_words=selected_words;d.raw_target=selected_words[3];d.link=NativeLayoutWidgetSettings::Link::Selected;
      if(n==2){(*d.raw_words)[3]=0;d.raw_target=0;d.fixed_slot=1;d.link=NativeLayoutWidgetSettings::Link::Fixed;}
      if(n==3){(*d.raw_words)[3]=91;d.raw_target=91;d.link=NativeLayoutWidgetSettings::Link::UnknownFixed;}
      if(n==4){(*d.raw_words)[4]=555;d.link=NativeLayoutWidgetSettings::Link::Unavailable;}
      w.layout_settings=d;v.widgets={w};layout.views.emplace(n,v);}
    auto layout_projected=project_native_profile(layout,1);assert(layout_projected.diagnostics.size()==2);
    for(unsigned n=1;n<=4;++n){const auto& option=layout_projected.views.find(static_cast<int>(n))->screens.at(2).options[0];
      assert(option.layout.linked_layout==(n==1?0:n==2?1:-1));assert(option.stage6.native_layout.raw_words==layout.views.at(n).widgets[0].layout_settings->raw_words);
      assert(option.stage6.native_layout.valid());}
    NativeProfile links;links.slot=1;links.name="Info links";links.pages.emplace(1,page);
    for(unsigned mode:{0u,1u,3u}){
      NativeView v;v.slot=mode+1;v.name="Info mode";v.display_mask=2;auto w=widget(1,0x53494e46u,0,0,5,4);
      w.data_words=std::array<std::uint32_t,4>{5,mode,12,0};w.data_semantics_verified=true;v.widgets={w};links.views.emplace(v.slot,v);
    }
    const auto info=project_native_profile(links,1);
    const auto option=[&](int n){return info.views.find(n)->screens.at(2).options[0];};
    assert(option(1).info_link==InfoLink::Selected&&option(2).info_link==InfoLink::NotLinked&&!option(2).info_target&&option(4).info_link==InfoLink::CurrentCue);
    assert(option(2).native_data&&(*option(2).native_data)[1]==1&&option(2).native_data_semantics_verified);
    assert(info.diagnostics.size()==1&&info.diagnostics[0].find("fixed object reference unavailable")!=std::string::npos);

    // Empty reserved records are affirmative source settings, not window
    // types or missing physical clients. Nonempty unverified displays retain
    // explicit refusal, and unknown discriminators retain their raw suffix.
    NativeView empty;empty.display_mask=64;empty.slot=7;profile.displays.emplace(7,empty);
    empty.display_mask=128;empty.slot=8;profile.displays.emplace(8,empty);
    auto clean=project_native_profile(profile,1);assert(all_expected_notices(clean.diagnostics)&&clean.working.empty());
    NativeView nonempty=empty;nonempty.widgets={widget(7,0x53544745,0,0,2,2)};
    profile.displays.insert_or_assign(8,nonempty);auto invalid=project_native_profile(profile,1);
    assert(invalid.diagnostics.size()==stage6_notices+layout_notices+1&&std::any_of(invalid.diagnostics.begin(),invalid.diagnostics.end(),[](const auto& d){return d.find("display 7 has unverified nonphysical destination")!=std::string::npos;})&&!invalid.working.count(8));
    NativeView unknown;unknown.slot=999;unknown.name="Unknown raw type";unknown.display_mask=2;
    unknown.widgets={widget(1,0x505245fe,0,0,2,2)};profile.views.emplace(999,unknown);
    auto refused=project_native_profile(profile,1);assert(refused.views.find(999)->screens.at(2).windows[0]==W::UnsupportedImported);
    assert(std::any_of(refused.diagnostics.begin(),refused.diagnostics.end(),[](const auto& d){return d.find("PRE\\xFE")!=std::string::npos;}));
}
int main(){catalog_identity_tests();NativeProfile p;p.slot=9;p.name="Independent";p.camera_collection_present=true;StageCamera camera;camera.wireframe=true;camera.fov_radians=1.f;p.default_camera=camera;NativeView v;v.slot=9;v.name="Asymmetric";v.display_mask=6;v.widgets={widget(1,0x53544745,3,2,7,3),widget(1,0x54455354,10,2,6,6),widget(2,0x4348414e,0,0,16,8)};p.views.emplace(9,v);NativeView v2;v2.slot=3;v2.name="Other";v2.display_mask=1;v2.widgets={widget(0,0x444d5820,0,0,10,4)};p.views.emplace(3,v2);NativeView bad=v;bad.slot=10;bad.widgets.front().x=15;p.views.emplace(10,bad);NativeView ext=v;ext.slot=11;ext.display_mask=16;ext.widgets={widget(4,0x53544745,0,0,5,5)};p.views.emplace(11,ext);NativeViewPage page;page.slot=2;page.buttons.emplace(8,NativeViewButton{8,127,0xffffffff,9,8});page.buttons.emplace(20,NativeViewButton{20,127,0xffffffff,3,2});page.buttons.emplace(21,NativeViewButton{21,127,0xffffffff,10,9});p.pages.emplace(2,page);NativeView dense;dense.slot=17;dense.name="More than six, sparse position";dense.display_mask=2;for(int i=0;i<12;++i)dense.widgets.push_back(widget(1,0x47524f55,i%4*4,i/4*2,4,2));p.views.emplace(17,dense);NativeView explicit_empty;explicit_empty.slot=4;explicit_empty.name="Explicitly empty working display";explicit_empty.display_mask=8;p.displays.emplace(4,explicit_empty);auto q=project_native_profile(p,2);assert(q.working.count(4)==1&&q.working.count(1)==0&&q.working.count(2)==0&&std::all_of(q.working.at(4).windows.begin(),q.working.at(4).windows.end(),[](auto w){return w==W::Empty;}));assert(q.views.views().size()==5&&q.buttons==3&&q.geometry_notices.size()==1);auto a=q.views.find(9);assert(a&&a->screens.size()==2);const auto& screen=a->screens.at(2);assert(screen.windows[0]==W::StageView&&screen.windows[1]==W::UnsupportedImported&&screen.stage_3d&&screen.stage_scenery_visible&&screen.stage_wireframe&&screen.stage_camera==camera);assert((screen.frames[0]==ViewFrame{3./16,2./8,7./16,3./8}));assert(a->screens.at(3).windows[0]==W::ChannelSheet);assert(q.views.find(3)->screens.at(1).windows[0]==W::Dmx);assert(q.views.button_id(2,8)==9&&q.views.button_id(3,10)==3&&q.views.button_id(4,1)==10);assert(q.views.find(10)&&q.views.find(10)->screens.size()==1&&q.views.find(10)->screens.count(3));assert(q.views.find(11));const auto& extarr=q.views.find(11)->screens.at(5);assert(extarr.windows[0]==W::StageView);assert((extarr.frames[0]==ViewFrame{0,0,5./15,5./10}));assert((extarr.options[0].native_geometry==NativeCellGeometry{0,0,5,5,15,10,NativeCanvasAuthority::VirtualMinimum}));NativeProjectionOptions exact;exact.external_grids[0]=NativeGridSize{10,6};auto eq=project_native_profile(p,2,exact);assert(eq.options_valid&&eq.geometry_notices.empty()&&(eq.views.find(11)->screens.at(5).options[0].native_geometry==NativeCellGeometry{0,0,5,5,10,6,NativeCanvasAuthority::Explicit}));assert((eq.views.find(11)->screens.at(5).frames[0]==ViewFrame{0,0,.5,5./6}));exact.external_grids[0]=NativeGridSize{4,4};auto rejected=project_native_profile(p,2,exact);assert(!rejected.options_valid&&rejected.views.views().empty());assert(parse_native_grid_size("24x14")==std::optional<NativeGridSize>({24,14})&&!parse_native_grid_size("0x8")&&!parse_native_grid_size("16x8extra"));assert(q.views.find(17)&&q.views.find(17)->screens.at(2).windows[11]==W::Pool&&q.views.find(17)->screens.at(2).pool_grids[11].columns==4);assert(project_native_profile(p,7).buttons==0);for(const auto body:{Rect{0,0,640,350},Rect{5,17,1184,637}}){const auto grid=pool_grid_layout(body,{13,7});assert(grid.slot_count()==90);auto header=pool_grid_header(grid);assert(pool_grid_at(grid,header.x+header.w/2,header.y+header.h/2)==-1);for(int i=0;i<grid.slot_count();++i){auto rect=pool_grid_rect(grid,i);assert(pool_grid_at(grid,rect.x+rect.w/2,rect.y+rect.h/2)==i);}}auto ui_state=std::make_unique<SessionState>();ui_state->user_views=q.views;const auto initial_windows=ui_state->windows;Ui ui;ShowSummary summary;Browser browser;assert(rebuild_native_view_thumbnails(*ui_state,ui,summary,browser)==3);auto first=ui_state->user_views.find(3)->thumbnail,second=ui_state->user_views.find(9)->thumbnail;assert(first&&second&&first!=second&&std::set<std::uint16_t>(second->pixels.begin(),second->pixels.end()).size()>2&&ui_state->windows==initial_windows&&!ui_state->user_views.find(17)->thumbnail);std::cout<<"Native projection variation, responsive grid, local thumbnail and refusal checks passed\n";}
