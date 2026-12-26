#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>
using namespace gma2port;
namespace {
Console::Result run(Console& c,Programmer& p,const std::string& text){
 const auto cmd=parse_command(text);auto a=c.apply_programmer(cmd,p);auto r=c.apply(cmd,p);
 return r.message.empty()?Console::Result{a.ok,a.message}:r;
}
void yes(Console& c,Programmer& p,const std::string& text){auto r=run(c,p,text);if(!r.ok)std::cerr<<text<<": "<<r.message<<'\n';assert(r.ok);}
void no(Console& c,Programmer& p,const std::string& text){auto r=run(c,p,text);assert(!r.ok);}
}
int main(){
 Console c;Programmer p;
 assert(c.camera_pool().objects().size()==12&&c.camera_pool().selected()==0&&c.form_pool().objects().size()==23);
 assert(c.camera_pool().select(1).ok&&c.camera_pool().selected()==1);
 StageCamera a;a.target={.25f,3.5f,-1.25f};a.yaw=45;a.pitch=25;a.distance=12.5f;
 assert(c.camera_pool().store(13,a).ok&&c.camera_pool().select(13).ok);
 auto all=c.snapshot_camera_profiles();
 auto other=camera_factory_library();other.erase(2);all.profiles.emplace(3,SavedCameraPool{other,4,true});
 assert(c.restore_camera_forms(all,c.snapshot_form_pool()).ok&&c.set_camera_profile(3).ok);
 assert(!c.camera_pool().find(13)&&c.camera_pool().selected()==4);
 assert(c.camera_pool().store(26,a).ok&&c.camera_pool().select(26).ok);
 assert(c.set_camera_profile(1).ok&&c.camera_pool().selected()==13&&!c.camera_pool().find(26));
 assert(c.form_pool().store_points(31,{{0,.2f},{.4f,.9f},{1,.35f}},FormPointMode::Linear).ok);
 yes(c,p,"Patch Fixture 11 At Universe 1 Address 11 Type Dimmer");
 yes(c,p,"Effect 77 Fixture 11 Period 2 Base 50 Width 80");
 yes(c,p,"Off Effect 77");
 assert(c.apply_form_to_effect(77,31).ok&&!c.effects().active(77));
 const auto before=c.snapshot_effect_curves();
 assert(before.at(77).source_form==31&&c.effects().find(77)->form=="Custom"&&
        before.at(77).curve.size()==c.form_pool().find(31)->curve.size());
 const double sampled=EffectEngine::sample(*c.effects().find(77),.21345);
 assert(c.form_pool().erase(31).ok); // snapshot remains valid, form provenance not a live link
 assert(c.snapshot_effect_curves()==before);
 const auto path=std::filesystem::temp_directory_path()/("gma2port-camera-form-"+std::to_string(getpid())+".show");
 const auto malformed=path.string()+".bad";
 yes(c,p,"Save "+path.string());SavedShow saved;std::string error;assert(load_show(path.string(),saved,error));
 assert(saved.camera_profiles==c.snapshot_camera_profiles()&&saved.forms==c.snapshot_form_pool()&&saved.effect_curves==before);
 c.new_show(p);assert(c.camera_pool().objects().size()==12&&!c.camera_pool().find(13)&&c.effects().effects().empty());
 yes(c,p,"Load "+path.string());
 assert(c.snapshot_effect_curves()==before&&!c.effects().active(77)&&EffectEngine::sample(*c.effects().find(77),.21345)==sampled);
 assert(c.camera_pool().selected()==13&&c.set_camera_profile(3).ok&&c.camera_pool().selected()==26);
 assert(c.set_camera_profile(1).ok&&!c.camera_pool().find(26));
 // Malformed exact curve cannot be silently replaced by Lfo.
 std::ifstream in(path);std::string content((std::istreambuf_iterator<char>(in)),{});
 auto loc=content.find("effect-curve 77 ");assert(loc!=std::string::npos);auto end=content.find('\n',loc);assert(end!=std::string::npos);
 content.erase(loc,end-loc+1);std::ofstream out(malformed);out<<content;out.close();
 no(c,p,"Load "+malformed);assert(c.snapshot_effect_curves()==before&&!c.effects().active(77));
 yes(c,p,"Effect 77 Form Sin");assert(c.snapshot_effect_curves().at(77).source_form==0);
 // Unreadable native sources do not inherit local stock objects.
 c.mark_native_camera_forms_unavailable();assert(c.camera_pool().objects().empty()&&!c.camera_pool().pool_complete()&&!c.form_pool().pool_complete());
 assert(!c.set_camera_profile(3).ok&&c.camera_pool().objects().empty()&&!c.camera_pool().pool_complete());
 assert(!c.camera_pool().store(1,a).ok);
 assert(c.frames_sent()==0);
 std::filesystem::remove(path);std::filesystem::remove(malformed);
 std::cout<<"Console Camera profiles, Forms custom exact stopped effect, native missing data and transactional Save/Load PASS\n";
}
