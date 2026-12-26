#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>
using namespace gma2port;
static Console::Result apply(Console& c,Programmer& p,const std::string& command){
  const auto cmd=parse_command(command);const auto pr=c.apply_programmer(cmd,p);auto r=c.apply(cmd,p);
  if(r.message.empty()&&!pr.ok)return {false,pr.message};
  return r;
}
int main(){
  Console c;Programmer p;ExecutorBank bank;bank.new_show();c.set_executors(&bank);
  assert(apply(c,p,"Patch Fixture 11 At Universe 1 Address 11 Type Dimmer").ok);
  assert(apply(c,p,"Patch Fixture 12 At Universe 1 Address 12 Type Dimmer").ok);
  assert(apply(c,p,"Fixture 11 + 12").ok);
  assert(apply(c,p,"Store Layout 42").ok);
  assert(c.layouts().find(42)&&c.layouts().find(42)->elements.size()==2);
  assert(!apply(c,p,"Store Layout 42").ok); // no implicit overwrite
  assert(apply(c,p,"Label Layout 42 \"Synthetic layout\"").ok);
  assert(apply(c,p,"Copy Layout 42 At Layout 99").ok);
  assert(apply(c,p,"Move Layout 99 At Layout 101").ok);
  assert(!c.layouts().find(99)&&c.layouts().find(101));
  assert(apply(c,p,"Layout 101").ok&&c.layouts().selected()==101);
  assert(c.layouts().move_elements(101,{c.layouts().find(101)->elements[0].element_id},2.125,-3.5).ok);
  LayoutElement text;text.element_id=30;text.kind=LayoutElementKind::Text;text.label="Quoted \"Text\"";text.target=0;text.x=3.25;text.y=-2;text.width=2;text.height=1;
  assert(c.layouts().insert_element(101,text).ok);
  auto partial=*c.layouts().find(42);partial.number=321;partial.completeness=LayoutCompleteness::Partial;partial.unknown_items=1;partial.diagnostic="One source shape not decoded";
  auto objects=c.layouts().objects();objects.emplace(321,partial);
  assert(c.layouts().replace(objects,101,false).ok);
  const auto before=c.layouts().objects();
  const auto path=std::filesystem::temp_directory_path()/("gma2port-layout-show-"+std::to_string(getpid())+".show");
  const auto broken=path.string()+".bad";
  assert(apply(c,p,"Save "+path.string()).ok);
  assert(c.layouts().erase(101).ok);
  assert(apply(c,p,"Load "+path.string()).ok);
  assert(c.layouts().objects()==before&&c.layouts().selected()==101&&!c.layouts().pool_complete());
  assert(p.selection().empty()&&c.frames_sent()==0);
  assert(!apply(c,p,"Delete Layout 321").ok); // unknown native geometry retained
  std::ifstream in(path);std::string data((std::istreambuf_iterator<char>(in)),{});
  auto pos=data.find("layout-element 101 ");assert(pos!=std::string::npos);auto end=data.find('\n',pos);assert(end!=std::string::npos);
  data.insert(end+1,data.substr(pos,end-pos+1));std::ofstream out(broken);out<<data;out.close();
  assert(!apply(c,p,"Load "+broken).ok&&c.layouts().objects()==before);
  std::filesystem::remove(path);std::filesystem::remove(broken);
  std::cout<<"Layout actual command, sparse geometry and partial own show persistence, invalid Load isolation PASS\n";
}
