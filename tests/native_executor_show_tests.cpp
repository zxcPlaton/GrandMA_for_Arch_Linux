#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <unistd.h>
using namespace gma2port;
int main(){
    ExecutorBank bank;
    const auto stride=ExecutorBank::kPhysicalPageSize;
    const auto high=288*stride;
    std::vector<Executor> slots(289*stride);
    for(std::size_t i=0;i<slots.size();++i)slots[i].number=static_cast<int>(i+1);
    auto assigned=[&](std::size_t i,int seq,std::uint32_t id){
        auto& e=slots[i];e.sequence=seq;e.label="Synthetic sequence "+std::to_string(seq);
        e.native_record_present=true;e.native_occupied=true;e.native_target_class=93;e.native_target_id=id;
    };
    assigned(0,1,3);assigned(100,2,20);assigned(200,3,300);assigned(high,4,0xf0000123u);
    slots[1].native_record_present=true;slots[1].native_target_id=0xffffffffu;
    slots[101].native_record_present=true;slots[101].native_occupied=true;slots[101].native_target_class=98;slots[101].native_target_id=0xc0000042u;slots[101].label="Native target (unsupported)";
    bank.restore_slots(std::move(slots),ExecutorAddressing::NativePhysical);
    assert(bank.set_page_labels({{0,""},{288,"Synthetic high page"}}));
    assert(bank.display_slot(0,1)==0&&bank.display_slot(0,101)==100&&bank.display_slot(0,201)==200);
    assert(bank.display_slot(288,1)==high&&!bank.display_slot(1,1)&&!bank.display_slot(0,31));
    assert(bank.command_slot(bank.command_number(high))==high&&bank.command_slot(31)==ExecutorBank::kInvalidSlot);
    Console c;Programmer p;c.set_executors(&bank);
    for(int seq=1;seq<=4;seq++){StoredCue cue;cue.sequence=seq;cue.number=1;cue.values[seq]=12.5*seq;c.put_cue(cue);}
    assert(!c.press_executor(101,true).ok&&!c.press_executor(1,true).ok);
    assert(c.select_executor_slot(101));
    assert(p.apply(parse_command("Fixture 1 At 50")).ok);
    const auto count=c.cues().size();
    assert(!c.apply(parse_command("Store Cue 2"),p).ok&&c.cues().size()==count&&bank.executors()[101].native_occupied&&bank.sequence_of(101)==0);
    const auto temp=std::filesystem::temp_directory_path()/("gma2port-native-executor-show-"+std::to_string(getpid())+".show");
    const auto bad=temp.string()+".bad";
    assert(c.apply(parse_command("Save "+temp.string()),p).ok);
    SavedShow saved;std::string err;assert(load_show(temp,saved,err));
    assert(saved.executor_addressing==ExecutorAddressing::NativePhysical&&saved.native_executor_page_span==289&&saved.native_executor_pages.size()==2);
    assert(saved.native_executor_pages.at(288)=="Synthetic high page"&&saved.executors.size()==6);
    auto invalid=saved;invalid.executors.front().number=31;
    assert(!save_show(bad,invalid,err));
    auto reloaded=make_saved_bank(saved);assert(reloaded.size()==289*stride&&reloaded.display_slot(288,1)==high&&reloaded.sequence_of(high)==4);
    assert(reloaded.executors()[high].native_target_id==0xf0000123u&&!reloaded.executors()[high].native_controls_verified);
    assert(reloaded.executors()[1].native_record_present&&!reloaded.executors()[1].native_occupied);
    assert(reloaded.executors()[101].native_occupied&&reloaded.executors()[101].sequence==0&&reloaded.executors()[101].native_target_class==98);
    assert(c.apply(parse_command("Load "+temp.string()),p).ok&&bank.page_labels()==saved.native_executor_pages&&bank.sequence_of(high)==4&&c.frames_sent()==0);
    std::ifstream in(temp);std::string data((std::istreambuf_iterator<char>(in)),{});
    const auto header=data.find("executor-native-page 289");assert(header!=std::string::npos);auto end=data.find('\n',header);
    data.insert(end+1,data.substr(header,end-header+1));std::ofstream out(bad);out<<data;out.close();
    assert(!c.apply(parse_command("Load "+bad),p).ok&&bank.sequence_of(high)==4);
    // Previous native-buttons addressing remains distinct and exact.
    std::vector<Executor> old(30);
    for(std::size_t i=0;i<old.size();++i)old[i].number=static_cast<int>(i+1);
    old[0].sequence=1;old[0].native_record_present=true;old[0].native_occupied=true;old[0].native_target_class=93;old[0].native_target_id=3;
    bank.restore_slots(std::move(old),ExecutorAddressing::NativeButtons);
    assert(c.apply(parse_command("Save "+temp.string()),p).ok&&load_show(temp,saved,err));
    reloaded=make_saved_bank(saved);assert(reloaded.addressing()==ExecutorAddressing::NativeButtons&&reloaded.display_slot(0,201)==0&&!reloaded.display_slot(0,1)&&reloaded.executors()[0].native_record_present);
    std::filesystem::remove(temp);std::filesystem::remove(bad);
    std::cout<<"Native physical executor Own Save/Load exact high sparse pages, raw metadata, no aliases and fallback compatibility PASS\n";
}
