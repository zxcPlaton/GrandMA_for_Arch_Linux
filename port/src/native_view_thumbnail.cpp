#include "gma2port/native_view_thumbnail.hpp"
#include "gma2port/console_view.hpp"
#include "gma2port/session_dispatch.hpp"
#include "gma2port/console.hpp"
#include "gma2port/font.hpp"
#include "gma2port/window_layout.hpp"
#include <map>
#include <memory>
namespace gma2port {
std::size_t rebuild_native_view_thumbnails(SessionState& session,const Ui& ui,const ShowSummary& summary,const Browser& browser){
    using Store=SessionState::UserViews;
    std::map<int,int> targets;
    for(int screen=1;screen<=6;++screen)for(int button=1;button<=Store::kButtons;++button){
        int id=session.user_views.button_id(screen,button);if(!id)continue;
        if(const auto* v=session.user_views.find(id)){int target=v->screens.count(screen)?screen:v->screens.begin()->first;targets.try_emplace(id,target);}
    }
    auto scratch=std::make_unique<SessionState>();
    scratch->console=session.console;scratch->programmer=session.programmer;scratch->executors=session.executors;
    scratch->camera_store=session.camera_store;scratch->form_store=session.form_store;scratch->timecode_store=session.timecode_store;
    scratch->selection_pools=session.selection_pools;scratch->selection_pool_state=session.selection_pool_state;
    scratch->selection_pool_context=session.selection_pool_context;
    scratch->plugin_store=session.plugin_store;scratch->agenda_store=session.agenda_store;scratch->agenda_clock=session.agenda_clock;
    scratch->pixel_mapper_store=session.pixel_mapper_store;scratch->image_store=session.image_store;scratch->channel_page_store=session.channel_page_store;
    scratch->group_master_store=session.group_master_store;scratch->special_master_inventory=session.special_master_inventory;scratch->native_master_assignments=session.native_master_assignments;
    // Deliberately omit device_store, sound_input, media_hub, live source identities and selected device context.
    scratch->fader_page=session.fader_page;scratch->button_page=session.button_page;
    scratch->active_attribute_tab=session.active_attribute_tab;
    scratch->channel_rows=session.channel_rows;scratch->universe=session.universe;scratch->user_views=session.user_views;
    // Renderer takes const state; previews do not dispatch commands or change live windows.
    std::size_t made=0;
    for(const auto& [id,screen]:targets){const auto* view=session.user_views.find(id);if(!view)continue;const auto& a=view->screens.at(screen);
        Surface canvas(960,screen==1?384:480);canvas.clear(ui.theme().background);
        scratch->windows=a.windows;scratch->focus_window=a.focus;scratch->window_pool_kind=a.pools;scratch->window_pool_grids=a.pool_grids;for(std::size_t i=0;i<a.windows.size();++i)scratch->restore_window_options(i,a.options[i]);
        scratch->screen_view=SessionState::view_for_public_screen(screen);scratch->sheet_options={};scratch->window_pool_scroll.fill(0);
        StageScreenSettings stage;stage.enabled=a.stage_3d;stage.scenery_visible=a.stage_scenery_visible;stage.camera.wireframe=a.stage_wireframe;
        if(a.stage_camera)stage.camera=*a.stage_camera;
        else if(stage.enabled&&scratch->console){const auto& geo=scratch->stage_preview.cached_geometry(summary.file,scratch->console->load_revision());const auto scene=stage_3d_scene(*scratch->console,{});if(stage.scenery_visible)stage_3d_fit(stage.camera,geo,scene);else stage_3d_fit(stage.camera,StageGeometry{},scene);}
        scratch->set_stage_settings(stage);
        for(std::size_t i=0;i<a.windows.size();++i){auto kind=a.windows[i];if(kind==SessionState::WindowType::Empty)continue;
            const auto q=a.frames[i].project({0,0,canvas.width(),canvas.height()});if(q.empty())continue;
            canvas.push_viewport(q.x,q.y,q.w,q.h);canvas.fill_rect(0,0,q.w,q.h,ui.theme().well);canvas.frame_rect(0,0,q.w,q.h,ui.theme().frame);
            const int title=std::min(18,q.h);canvas.fill_rect(1,1,std::max(0,q.w-2),std::max(0,title-1),ui.theme().panel_dark);
            auto label=std::string(Ui::window_type_name(static_cast<std::size_t>(kind)));while(!label.empty()&&stroke_text_width(label,10)>q.w-6)label.pop_back();if(title>11)canvas.stroke_text_line(3,3,label,ui.theme().text,10);
            if(render_stage5_window(canvas,ui.theme(),{0,0,q.w,q.h},{0,title,q.w,q.h-title},kind,*scratch,i)){}
            else if(render_stage6_window(canvas,ui.theme(),{0,0,q.w,q.h},{0,title,q.w,q.h-title},kind,*scratch,i,true)){}
            else if(const auto control=control_kind_of(kind);control&&scratch->console){render_control_window(canvas,ui.theme(),{0,0,q.w,q.h},*control,*scratch->console,scratch->programmer,make_control_context(*scratch,"",scratch->active_attribute_tab,scratch->active_value_layer));}
            else if(const auto system=system_kind_of(kind);system){static const SystemDiagnostics empty;render_system_window(canvas,ui.theme(),{0,0,q.w,q.h},*system,empty,scratch->system_windows[i]);}
            else if(kind==SessionState::WindowType::LayoutView&&scratch->console){render_layout_view(canvas,ui.theme(),{0,0,q.w,q.h},scratch->console->layouts(),*scratch->console,scratch->programmer,scratch->layout_windows[i],scratch->image_store);}
            else if(kind==SessionState::WindowType::ColorPicker&&scratch->console&&scratch->programmer){render_color_picker_window(canvas,ui.theme(),{0,0,q.w,q.h},*scratch->console,*scratch->programmer,scratch->color_windows[i]);}
            else if(const auto monitor=monitor_kind_of(kind);monitor&&scratch->console){render_monitor_window(canvas,ui.theme(),{0,0,q.w,q.h},*scratch->console,scratch->programmer,scratch->monitor_windows[i],*monitor,monitor_metadata(*scratch,summary));}
            else if(kind==SessionState::WindowType::Info&&scratch->console){render_info_window(canvas,ui.theme(),info_window_layout({0,0,q.w,q.h}),scratch->info_windows[i],info_presentation(*scratch,summary,i),scratch->console->info_notes());}
            else if(q.w>=kMinWindowW&&q.h>=kMinWindowH){SheetKind sheet;if(sheet_kind_of_window(static_cast<int>(kind),sheet))initialize_sheet_window(*scratch,i,sheet);ui.render_window(canvas,0,title,q.w,q.h-title,kind,summary,browser,*scratch,0,i);}
            canvas.pop_viewport(q.x,q.y,canvas.width(),canvas.height());
        }
        if(auto thumb=ViewThumbnail::capture(canvas,{0,0,canvas.width(),canvas.height()})){if(session.user_views.set_thumbnail(id,*thumb))++made;}
    }
    return made;
}
}
