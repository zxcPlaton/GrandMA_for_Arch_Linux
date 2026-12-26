#include "gma2port/plugin_pool.hpp"
#include <cassert>
#include <iostream>
using namespace gma2port;
int main(){PluginPoolStore p;assert(!p.run(1).ok);assert(p.put_local(7,"Test","return 1\n").ok&&p.select(7).ok&&!p.run(7).ok);assert(p.copy(7,11).ok&&p.label(11,"Copy").ok);assert(p.find(11)->source==p.find(7)->source);assert(!p.put_local(7,"bad",std::string("x\0y",3),true).ok);PluginPoolObject native;native.slot=1;native.name="LUA";native.native=true;native.locked=true;auto inventory=p.objects();inventory.emplace(1,native);assert(p.restore(inventory,true,1).ok&&!p.erase(1).ok&&!p.run(1).ok);assert(p.erase(11).ok);assert(p.restore({},false).ok&&!p.put_local(1,"Unknown","return 0").ok);Surface s(300,200);Theme t;render_plugin_pool(s,t,{0,0,300,200},p,{});std::cout<<"Actual inert local plug-in text inventory, native refusal, validation and real pool UI PASS\n";}
