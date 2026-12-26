#include "gma2port/group_master.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;
int main(){ExecutorBank bank;bank.new_show();Programmer p;
 assert(p.apply(parse_command("Fixture 1 + 2")).ok);assert(p.store_group(1)==2);
 assert(p.apply(parse_command("Fixture 2 + 3")).ok);assert(p.store_group(2)==2);
 GroupMasterStore m;assert(m.assign(bank,p,{1,1},1,GroupMasterMode::Positive).ok&&m.assign(bank,p,{1,2},2,GroupMasterMode::Positive).ok);
 assert(m.set_level(bank,p,{1,1},.5).ok);std::map<int,double> base{{1,80},{2,50},{3,70},{4,20}};auto out=m.apply(bank,p,base);assert(out.intensities.at(1)==40&&out.intensities.at(2)==50&&out.intensities.at(3)==70&&out.intensities.at(4)==20);
 assert(m.set_all(bank,p,GroupMasterMode::Positive,.5).ok&&m.apply(bank,p,base).intensities.at(2)==25);
 assert(m.set_mode(bank,p,{1,1},GroupMasterMode::Negative).ok&&m.set_mode(bank,p,{1,2},GroupMasterMode::Negative).ok&&m.set_level(bank,p,{1,1},.5).ok);out=m.apply(bank,p,base);assert(out.intensities.at(1)==40&&out.intensities.at(2)==25&&out.intensities.at(3)==70);
 assert(m.set_mode(bank,p,{1,1},GroupMasterMode::Additive).ok&&m.find({1,1})->level==0);assert(m.set_level(bank,p,{1,1},.6).ok);out=m.apply(bank,p,{{2,30},{3,20}});assert(out.intensities.at(1)==60&&out.intensities.at(2)==60&&out.intensities.at(3)==20);
 assert(bank.assign_sequence(0,7));out=m.apply(bank,p,base);assert(!out.ok()&&out.unavailable==1&&out.intensities.at(1)==80&&!m.set_level(bank,p,{1,1},.7).ok);assert(!m.assign(bank,p,{1,31},1,GroupMasterMode::Positive).ok);
 assert(p.delete_group(2)>0);assert(m.apply(bank,p,base).unavailable==2);auto saved=m.bindings();GroupMasterStore restore;assert(restore.restore(saved).ok&&restore.bindings()==saved);saved.begin()->second.level=2;assert(!restore.restore(saved).ok);
 std::cout<<"Actual local Group membership and positive/negative/additive intensity master precedence, conflict and transaction guards PASS\n";
}
