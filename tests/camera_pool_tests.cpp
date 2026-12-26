#include "gma2port/camera_pool.hpp"
#include <bit>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using namespace gma2port;
using Bytes=std::vector<std::byte>;
namespace {
void put(Bytes& b,std::uint64_t v,unsigned width=4){for(unsigned i=0;i<width;++i)b.push_back(static_cast<std::byte>((v>>(8*i))&255U));}
void set(Bytes& b,std::size_t at,std::uint64_t v,unsigned width=4){for(unsigned i=0;i<width;++i)b.at(at+i)=static_cast<std::byte>((v>>(8*i))&255U);}
void lp(Bytes& b,const std::string& value){put(b,value.size());for(unsigned char c:value)b.push_back(static_cast<std::byte>(c));}
struct Node {unsigned cls=0;Bytes body;std::vector<Node> children;bool counted=true;};
void emit(Bytes& b,const Node& n){
    put(b,n.cls);if(!n.cls)return;
    const auto endpoint=b.size();put(b,0,8);b.insert(b.end(),n.body.begin(),n.body.end());
    if(n.counted){put(b,n.children.size());for(const auto& child:n.children)emit(b,child);}
    set(b,endpoint,b.size(),8);
}
gma2::Container make(std::vector<Node> root,std::uint32_t version=0x03093f0b){
    Bytes b;for(char c:std::string("MA DATA"))b.push_back(static_cast<std::byte>(c));b.push_back(std::byte{0});put(b,version);
    for(const auto& n:root)emit(b,n);
    return {gma2::parse_header(b),std::move(b),false};
}
Node camera(const std::string& label,float x,float y,float z,unsigned type=0,bool corrupt=false){
    Node c{61,Bytes(40),{},false};lp(c.body,label);const auto at=c.body.size();c.body.resize(at+72);
    set(c.body,at,std::bit_cast<std::uint32_t>(x));set(c.body,at+4,std::bit_cast<std::uint32_t>(y));set(c.body,at+8,std::bit_cast<std::uint32_t>(z));
    set(c.body,at+12,std::bit_cast<std::uint64_t>(corrupt?2.:1.),8);
    set(c.body,at+44,std::bit_cast<std::uint32_t>(1.f));set(c.body,at+48,type);
    return c;
}
Node profile(std::string label,std::vector<Node> cameras,unsigned selected){
    Node pool{60,Bytes(28),std::move(cameras)};set(pool.body,24,selected);
    Node p{117,Bytes(24),std::vector<Node>(27)};lp(p.body,label);p.body.resize(p.body.size()+16);
    p.children[15]=std::move(pool);return p;
}
Node root(std::vector<Node> profiles){return {116,Bytes(28),std::move(profiles)};}
std::pair<int,int> center(Rect r){return {r.x+r.w/2,r.y+r.h/2};}
}
int main(){
    auto factory=camera_factory_library();assert(factory.size()==12);
    CameraStore initial;assert(initial.replace(factory,1,true).ok);
    for(int n=1;n<=12;++n){const auto& c=factory.at(n);assert(c.valid());assert(bool(c.pose)==(n<=9));}
    assert(camera_display_name(factory.at(1))=="Front 1"&&camera_display_name(factory.at(12))=="Top View (2D) 12");
    const auto& front=*factory.at(1).pose;assert((front.target==decltype(front.target){0,.5f,2.5f}&&front.yaw==0&&front.pitch==15&&front.distance==15));
    assert(factory.at(2).pose->yaw==-45&&factory.at(8).pose->yaw==45&&factory.at(9).pose->pitch==72);
    assert(initial.select(9).ok&&!initial.select(10).ok&&initial.selected()==9);
    auto blank=decode_native_camera_pool(make({root({profile("Factory caption",{camera("",0,-10,2,0),camera("",0,-10,2,9)},0)})}),1);
    assert(blank.objects.at(1).name.empty()&&camera_display_name(blank.objects.at(1))=="Front 1");
    assert(blank.objects.at(2).name.empty()&&camera_display_name(blank.objects.at(2))=="Front View (2D) 10");

    auto source=make({root({profile("Profile A",{{},camera("Front control",0,-9,3),{},camera("Right control",3,-12,4),camera("Ortho",0,-10,2,9),camera("Malformed",0,-10,2,1,true)},3),
                           {},profile("Profile C",{camera("Other profile",0,-18,4)},0)})});
    auto all_profiles=decode_native_camera_profiles(source);
    assert(all_profiles.complete&&all_profiles.profiles.size()==2&&all_profiles.profiles.at(1).selected==4&&all_profiles.profiles.at(3).selected==1);
    assert(!all_profiles.profiles.count(2));
    const auto original=source.bytes;
    auto decoded=decode_native_camera_pool(source,1);
    assert(source.bytes==original&&decoded.pool_complete&&decoded.selected==4&&decoded.source_default_index==3&&decoded.objects.size()==4);
    assert(!decoded.objects.count(1)&&!decoded.objects.count(3)&&decoded.perspective_count==2&&decoded.unavailable_count==2);
    assert(decoded.objects.at(2).pose&&decoded.objects.at(4).pose&&!decoded.objects.at(5).pose&&!decoded.objects.at(6).pose);
    assert(decoded.objects.at(5).native_type==9&&decoded.objects.at(5).diagnostic.find("Orthographic")!=std::string::npos);
    assert(!decoded.objects.at(2).step_through&&decoded.objects.at(2).origin==CameraOrigin::NativePerspective);
    auto other=decode_native_camera_pool(source,3);assert(other.pool_complete&&other.objects.size()==1&&other.selected==1);
    assert(!decode_native_camera_pool(source,2).pool_complete);
    for(const auto& d:decoded.diagnostics)assert(d.find("Front control")==std::string::npos);
    CameraStore store;assert(store.replace(decoded.objects,decoded.selected,decoded.pool_complete).ok);
    // Shared selected/fixed link projects actual independently decoded poses.
    CameraLinkSettings selected,fixed;fixed.fixed_slot=2;
    auto a=camera_link_pose(store,selected,true),b=camera_link_pose(store,fixed,false);
    assert(a&&b&&a->wireframe&&!b->wireframe&&a->target!=b->target);
    Rect panel{0,0,500,300};
    const auto q1=stage_3d_project(*a,panel,{0,0,1}),q2=stage_3d_project(*b,panel,{0,0,1});
    assert(q1&&q2&&(std::abs(q1->x-q2->x)>1||std::abs(q1->y-q2->y)>1));
    assert(!store.select(1).ok&&store.selected()==4&&!store.select(5).ok&&store.selected()==4);
    assert(store.select(2).ok&&camera_link_slot(store,selected)==2&&camera_link_slot(store,fixed)==2);
    assert(!store.update_pose(2,*b).ok&&!store.label(2,"wrong").ok&&!store.erase(2).ok&&!store.copy(2,1).ok);
    assert(!store.step(1).ok); // no native tail guessed as Step Through
    // A real local snapshot of the active virtual Stage pose is mutable
    // independently of the incomplete imported camera source.
    assert(store.store(7,*b).ok);assert(store.select(7).ok);
    auto active=camera_link_pose(store,selected,true);assert(active&&active->wireframe);
    stage_3d_orbit(*active,45,-10);stage_3d_pan(*active,12,4);
    assert(camera_link_update(store,selected,*active).ok);
    auto updated=camera_link_pose(store,selected,false);
    assert(updated&&!updated->wireframe&&updated->target==active->target&&updated->yaw==active->yaw);
    auto still_fixed=camera_link_pose(store,fixed,false);assert(still_fixed&&*still_fixed==*b);
    assert(!store.update_pose(7,StageCamera{{0,0,0},0,0,std::numeric_limits<float>::quiet_NaN()}).ok);
    assert(store.label(7,"Stored actual Stage pose").ok&&store.copy(7,9).ok);
    assert(store.copy(9,10,true).ok&&!store.find(9)&&store.find(10)->pose==store.find(7)->pose);
    assert(!store.store(7,*b).ok&&store.store(7,*b,true).ok);
    assert(store.set_step_through(7,false).ok&&store.step(1).ok&&store.selected()==10);
    assert(store.erase(10).ok&&store.selected()!=10&&store.find(store.selected()));
    // Actual pool cell hit with measured shape and reserved header tile.
    CameraStore local;CameraPoolState ps;const Rect body{0,0,480,250};const PoolGridShape shape{5,4};
    const auto grid=pool_grid_layout(body,shape);
    auto [hx,hy]=center(pool_grid_header(grid));assert(camera_pool_slot_at(body,shape,ps,hx,hy)==0);
    auto [x,y]=center(pool_grid_rect(grid,2));assert(camera_pool_slot_at(body,shape,ps,x,y)==3);
    assert(!camera_pool_click(local,ps,body,shape,x,y,1,PendingVerb::Store).ok);
    assert(camera_pool_click(local,ps,body,shape,x,y,1,PendingVerb::Store,*a).ok&&local.selected()==3);
    auto [dx,dy]=center(pool_grid_rect(grid,5));
    assert(camera_pool_click(local,ps,body,shape,x,y,1,PendingVerb::Copy).keep_pending);
    assert(camera_pool_click(local,ps,body,shape,dx,dy,1,PendingVerb::Copy).ok&&local.find(6));
    assert(camera_pool_click(local,ps,body,shape,dx,dy,1,PendingVerb::None).ok&&local.selected()==6);
    assert(camera_pool_click(local,ps,body,shape,x,y,1,PendingVerb::Store,*b).keep_pending);
    assert(local.label(6,"Changed").ok);
    assert(!camera_pool_click(local,ps,body,shape,x,y,1,PendingVerb::Store,*b).ok&&!ps.pending_overwrite);
    assert(!camera_pool_click(local,ps,body,shape,x,y,1,PendingVerb::Edit).ok);
    Surface image(480,250);Theme t;render_camera_pool(image,t,body,local,ps,shape);
    const auto r=pool_grid_rect(grid,5);assert(image.at(r.x+1,r.y+r.h/2)==0x008f00);
    // Actual link chooser maps list slot by hit, preserving fixed vs linked.
    CameraLinkMenuState menu;menu.open=true;CameraLinkSettings link;Rect frame{0,0,480,250},anchor{280,0,160,20};
    const auto g=camera_link_menu_geometry(frame,anchor);const auto choices=camera_link_choices(local);
    assert(choices.size()==3&&choices[1].slot==3&&choices[2].slot==6);
    render_camera_link_menu(image,t,frame,anchor,local,link,menu);
    assert(camera_link_menu_click(local,link,menu,frame,anchor,g.rows.x+15,g.rows.y+g.row_height+5,1).ok&&link.fixed_slot==3);
    assert(local.select(6).ok&&camera_link_slot(local,link)==3);
    // Unknown pool class or unavailable slot does not compact or become an
    // empty editable destination. Missing/corrupt versions distinct.
    auto unknown=decode_native_camera_pool(make({root({profile("Partial",{{700,Bytes(8),{},false},camera("Good",0,-7,2)},0)})}),1);
    assert(!unknown.pool_complete&&unknown.objects.size()==2&&unknown.selected==1&&!unknown.objects.at(1).pose&&unknown.objects.at(2).pose);
    CameraStore refused;assert(refused.replace(unknown.objects,unknown.selected,unknown.pool_complete).ok);
    assert(!refused.store(3,*a).ok);
    auto missing=decode_native_camera_pool(make({root({profile("Hole",{camera("A",0,-8,3),{}},1)})}),1);
    assert(missing.pool_complete&&missing.selected==0&&!missing.diagnostics.empty());
    assert(!decode_native_camera_pool(make({root({profile("Old",{camera("A",0,-8,3)},0)})},0x03093e0b),1).pool_complete);
    assert(decode_native_camera_pool(make({root({profile("Verified",{camera("A",0,-8,3)},0)})},0x03093c26),1).selected==1);
    source.bytes.pop_back();assert(!decode_native_camera_pool(source,1).pool_complete);
    std::cout<<"Camera Pool: exact profile sparse slots, native perspective/orthographic refusal, real shared Stage pose, local mutations/link/hit PASS\n";
}
