#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <unistd.h>
using namespace gma2port;
namespace {
Console::Result run(Console& c,Programmer& p,const std::string& text){const auto cmd=parse_command(text);const auto a=c.apply_programmer(cmd,p);const auto r=c.apply(cmd,p);return r.message.empty()?Console::Result{a.ok,a.message}:r;}
void yes(Console& c,Programmer& p,const std::string& text){auto r=run(c,p,text);if(!r.ok)std::cerr<<text<<": "<<r.message<<'\n';assert(r.ok);}
void no(Console& c,Programmer& p,const std::string& text){assert(!run(c,p,text).ok);}
void picture(Console& c,double a,double b){auto v=c.tick(1.,false);assert(std::abs(v.at(1)-a)<1e-8&&std::abs(v.at(2)-b)<1e-8);const auto f=c.dmx_frame(1);assert(f[10]==static_cast<unsigned>(std::lround(a*255./100.))&&f[11]==static_cast<unsigned>(std::lround(b*255./100.)));}
}
int main(){Console c;Programmer p;ExecutorBank bank;bank.new_show();c.set_executors(&bank);
 yes(c,p,"Patch Fixture 1 At Universe 1 Address 11 Type Dimmer");yes(c,p,"Patch Fixture 2 At Universe 1 Address 12 Type Dimmer");
 yes(c,p,"Fixture 1");yes(c,p,"Store Group 3");yes(c,p,"Fixture 1 + 2 At 80");
 yes(c,p,"Assign Group 3 At Executor 2.5");const auto slot=bank.display_slot(1,5);assert(slot&&bank.executors()[*slot].group_master==3&&bank.sequence_of(*slot)==0&&bank.fader(*slot)==1.);
 yes(c,p,"Label Group 3 \"Front master\"");assert(bank.executors()[*slot].label=="Front master");
 picture(c,80,80);assert(c.set_physical_fader(*slot,.5).ok);picture(c,40,80);
 no(c,p,"Assign Executor 225 Sequence 7");no(c,p,"Patch Fixture 1 At Universe 1 Address 21");no(c,p,"Delete Group 3");assert(c.select_executor_slot(*slot));no(c,p,"Store Cue 1");
 assert(c.stage6().group_masters.set_mode(bank,p,{2,5},GroupMasterMode::Additive).ok);c.sync_group_master_bank();assert(c.set_physical_fader(*slot,.9).ok);picture(c,90,80);
 const auto root=std::filesystem::temp_directory_path()/std::filesystem::path("gma2-stage6-master-"+std::to_string(getpid())+".show");std::filesystem::remove(root);
 yes(c,p,"Save "+root.string());SavedShow saved;std::string error;assert(load_show(root.string(),saved,error)&&saved.stage6&&saved.stage6->group_masters.find({2,5})->mode==GroupMasterMode::Additive);
 yes(c,p,"Load "+root.string());assert(bank.executors()[*slot].group_master==3&&bank.fader(*slot)==.9&&c.timer_exists(1));yes(c,p,"Fixture 1 + 2 At 80");picture(c,90,80);
 yes(c,p,"Assign Empty At Executor 225");assert(!c.stage6().group_masters.find({2,5})&&bank.executors()[*slot].group_master==0);picture(c,80,80);
 assert(c.frames_sent()==0);std::filesystem::remove(root);std::cout<<"Actual Group Master physical page2, level, patch/group/Store guards, additive mode, simulated DMX and own restore PASS\n";
}
