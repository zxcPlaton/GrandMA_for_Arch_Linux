#include "gma2port/view_store.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace gma2port;
enum class Kind {Empty,Channel,Fixture,Pool,Command};
enum class Pool {Preset,Group,Macro};
using Store=ViewStore<Kind,Pool,6>;
int main(){
    const Rect original{10,20,600,300}, zoomed{30,40,1200,600};
    Store store;
    Store::Arrangement a,b;
    a.windows[0]=Kind::Channel;a.windows[1]=Kind::Command;a.focus=0;
    a.frames[0]=ViewFrame::capture({10,20,600,200},original);
    a.frames[1]=ViewFrame::capture({10,220,600,100},original);
    b.windows[3]=Kind::Pool;b.pools[3]=Pool::Group;b.focus=3;
    b.frames[3]=ViewFrame::capture({310,20,300,150},original);
    const auto id=store.store_button(2,1,"Channel",{{2,a}});
    assert(id==1 && store.button_id(2,1)==1 && !store.button_id(3,1));
    assert(store.recall_button(2,1)->name=="Channel");
    a.windows[0]=Kind::Fixture;
    assert(store.recall_button(2,1)->screens.at(2).windows[0]==Kind::Channel);
    const auto p=store.recall_button(2,1)->screens.at(2).frames[0].project(zoomed);
    assert(p.x==30&&p.y==40&&p.w==1200&&p.h==400);
    const auto q=store.recall_button(2,1)->screens.at(2).frames[1].project(zoomed);
    assert(q.y==440&&q.h==200);
    auto multi=store.store_button(3,10,"Two screens",{{2,a},{3,b}});
    assert(multi==2 && store.recall_button(3,10)->screens.size()==2);
    assert(store.recall_button(3,10)->screens.at(3).pools[3]==Pool::Group);
    assert(store.assign_button(4,1,*multi));
    assert(store.rename_view(*multi,"Recalled"));
    assert(store.recall_button(4,1)->name=="Recalled");
    assert(store.unassign_button(3,10));
    assert(store.find(*multi)&&store.recall_button(4,1)&&!store.recall_button(3,10));
    assert(store.delete_view(*multi)&&!store.find(*multi)&&!store.button_id(4,1));
    assert(!store.store_button(2,1,"Unexpected overwrite",{{2,b}}));
    auto replacement=store.store_button(2,1,"New assignment",{{2,b}},true);
    assert(replacement==2 && store.find(1) && store.button_id(2,1)==2);
    assert(store.assign_button(3,1,1));
    assert(!store.store_view(1,"Unexpected overwrite",{{3,b}}));
    assert(store.store_view(1,"Replace existing view",{{3,b}},true));
    assert(store.recall_button(3,1)->screens.at(3)==b);
    const auto size=store.views().size();
    auto invalid=b;invalid.focus=6;
    assert(!store.store_button(2,3,"Bad focus",{{2,invalid}}));
    invalid=b;invalid.frames[3].x=0.9;
    assert(!store.store_button(2,3,"Bad geometry",{{2,invalid}}));
    assert(!store.store_button(0,1,"Bad screen",{{2,a}}));
    assert(!store.store_button(2,11,"Bad slot",{{2,a}}));
    assert(!store.store_button(2,2,"Bad snapshot",{}));
    assert(!store.store_button(2,2,"Bad target",{{9,a}}));
    assert(!store.store_button(2,2,"Bad\nname",{{2,a}}));
    assert(store.views().size()==size && !store.button_id(2,2));
    assert(ViewFrame::capture({999,999,5,5},original).project(zoomed).empty());
    store.clear();
    assert(store.views().empty()&&!store.recall_button(2,1));
    std::puts("view store snapshots, geometry, multiple screens and delete semantics pass");
}
