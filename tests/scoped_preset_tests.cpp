#include "gma2port/session_dispatch.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
using namespace gma2port;
struct Desk {
  Console c;Programmer p;SessionState s;
  Programmer::Result run(std::string text,PresetScope scope=PresetScope::Legacy){
    auto cmd=parse_command(text);cmd.preset_scope=scope;
    return dispatch_command(cmd,s,c,p);
  }
  void ok(std::string text,PresetScope scope=PresetScope::Legacy){
    auto r=run(text,scope);if(!r.ok)std::cerr<<text<<": "<<r.message<<'\n';assert(r.ok);
  }
};
int main(){
  Desk d;
  d.ok("Patch Fixture 1 At Universe 1 Address 1 Type SPOT");
  d.ok("Patch Fixture 2 At Universe 1 Address 11 Type SPOT");
  d.ok("Patch Fixture 3 At Universe 1 Address 21 Type RGB");
  d.ok("Fixture 1 At 50");d.ok("Fixture 1 At Pan 30");d.ok("Fixture 1 At Red 80");
  d.ok("Store Preset 2.1",PresetScope::Selective);
  d.ok("Store Preset 4.1",PresetScope::Global);
  const int select=Programmer::preset_key(2,1), global=Programmer::preset_key(4,1);
  assert(d.p.presets().at(select).values.empty()&&d.p.presets().at(select).attributes.size()==1);
  assert(d.p.presets().at(global).values.empty()&&d.p.presets().at(global).attributes.size()==1);
  assert((d.p.preset_eligible(global,d.c.patch())==std::vector<int>{1,2}));
  d.ok("Clear");d.ok("Clear");d.ok("Clear");
  d.ok("Fixture 2");assert(!d.run("Preset 2.1").ok);
  d.ok("Fixture 1 + 2 + 3");d.ok("Preset 4.1");
  assert(d.p.attributes().at({1,"red"})==80&&d.p.attributes().at({2,"red"})==80&&!d.p.attributes().count({3,"red"}));
  assert(d.p.preset_links().attributes.at({2,"red"}).source_fixture==1);
  d.ok("Store Cue 1");
  assert(d.c.cues().front().preset_links.attributes.at({2,"red"}).source_fixture==1);
  d.ok("Fixture 1 At Red 25");d.ok("Update Preset 4.1");
  assert(d.c.cues().front().attributes.at({2,"red"})==25);
  assert(!d.run("Store Preset 4.1").ok);
  const auto path=(std::filesystem::temp_directory_path()/"gma2-scoped-preset-test.show").string();
  Command save;save.kind=CommandKind::Save;save.path=path;
  auto r=d.c.apply(save,d.p);if(!r.ok)std::cerr<<r.message<<'\n';assert(r.ok);
  Desk e;Command load;load.kind=CommandKind::Load;load.path=path;
  r=e.c.apply(load,e.p);if(!r.ok)std::cerr<<r.message<<'\n';assert(r.ok);
  std::filesystem::remove(path);
  assert(e.p.presets().at(global).scope==PresetScope::Global);
  assert(e.p.presets().at(global).global_profile=="SPOT");
  assert(e.p.presets().at(select).scope==PresetScope::Selective);
  assert(e.c.cues().front().preset_links.attributes.at({2,"red"}).source_fixture==1);
  e.ok("Fixture 2");e.ok("Preset 4.1");
  assert(e.p.attributes().at({2,"red"})==25);
  e.ok("Fixture 1");e.ok("Preset 2.1");assert(e.p.attributes().at({1,"pan"})==30);
  e.ok("Clear");e.ok("Clear");e.ok("Clear");e.ok("Fixture 3");assert(!e.run("Preset 4.1").ok);
  std::cout<<"Explicit scoped preset and linked cue roundtrip passed\n";
}
