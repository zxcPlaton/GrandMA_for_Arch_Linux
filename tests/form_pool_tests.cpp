#include "gma2port/form_pool.hpp"
#include <cassert>
#include <bit>
#include <cmath>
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
gma2::Container make(Node root,std::uint32_t version=0x03093f0b){
    Bytes b;for(char c:std::string("MA DATA"))b.push_back(static_cast<std::byte>(c));b.push_back(std::byte{0});put(b,version);
    emit(b,root);return {gma2::parse_header(b),std::move(b),false};
}
Node graph_node(std::string name,const std::vector<NativeFormPoint>& points,bool malformed=false){
    Node g{253,Bytes(32),{}};lp(g.body,name);const auto base=g.body.size();g.body.resize(base+24);set(g.body,base+8,12);
    for(auto p:points){
        Node n{254,Bytes(52),{},false};set(n.body,32,12);set(n.body,36,std::bit_cast<std::uint32_t>(p.x));set(n.body,40,std::bit_cast<std::uint32_t>(p.y));
        set(n.body,44,p.opaque_flag);set(n.body,48,malformed?55:0);g.children.push_back(std::move(n));
    }
    return g;
}
Node form_node(std::string name,std::vector<Node> graphs,unsigned mode=0){
    Node f{78,Bytes(32),std::move(graphs)};lp(f.body,name);const auto base=f.body.size();f.body.resize(base+16);set(f.body,base,4);set(f.body,base+4,mode);return f;
}
std::vector<NativeFormPoint> harmonic(bool cosine){
    constexpr double pi=3.14159265358979323846;
    std::vector<NativeFormPoint> out;
    for(int i=0;i<8;++i){const double x=i/8.,y=.5+.5*(cosine?std::cos(2*pi*x):std::sin(2*pi*x));out.push_back({static_cast<float>(x),static_cast<float>(y),1});}
    return out;
}
std::pair<int,int> center(Rect r){return {r.x+r.w/2,r.y+r.h/2};}
}
int main(){
    // Only the controlled factory families with actual analytic local
    // implementation enter the port's stock-form curve library. Other
    // original factory names exist but remain unresolved.
    FormStore forms;auto defaults=form_factory_library();
    assert(defaults.size()==23&&defaults.at(8).name=="Sin"&&defaults.at(12).name=="Ramp"&&defaults.at(12).engine_alias=="Lfo");
    assert(defaults.at(3).name=="Random"&&!defaults.at(3).available()&&defaults.at(4).name=="Pwm"&&!defaults.at(4).available());
    assert(forms.replace(defaults).ok&&!forms.erase(8).ok&&!forms.label(8,"Other").ok&&!forms.copy(8,24,true).ok);
    // Copy locked factory approximation to actual editable local object.
    assert(forms.copy(8,25).ok&&forms.find(25)->origin==FormOrigin::Local&&forms.find(25)->curve.size()==sine_curve().size());
    const std::vector<FormPoint> points{{0,0},{.5f,1},{1,0}};
    auto linear=form_curve_from_points(points,FormPointMode::Linear);assert(linear&&linear->size()==2);
    auto step=form_curve_from_points(points,FormPointMode::Step);assert(step&&step->size()==2);
    assert(!form_curve_from_points({{0,0},{0,1},{1,0}},FormPointMode::Linear));
    assert(!form_curve_from_points({{0,0},{.5f,std::numeric_limits<float>::quiet_NaN()},{1,0}},FormPointMode::Step));
    assert(forms.store_points(25,points,FormPointMode::Linear,true).ok);
    assert(forms.find(25)->points==points&&forms.find(25)->engine_alias.empty());
    assert(forms.label(25,"Edited triangle").ok);
    const auto curve_table=gma2::build_effect_curve_table(forms.find(25)->curve);
    assert(std::abs(curve_table[curve_table.size()/4]-.5f)<.001f&&std::abs(curve_table[curve_table.size()/2]-1.f)<.001f);
    // Real selected scalar Effect engine: apply only valid exact curve,
    // preserve fixture/period/base/phase/stopped state, custom persistence opt-in.
    EffectEngine engine;Effect e;e.number=77;e.name="Local";e.fixtures={11,12};e.base=50;e.width=100;e.period=1;e.curve=flat_low_curve();e.form="FlatLow";
    engine.put(e);assert(engine.set_active(77,false));
    assert(!forms.apply_to_effect(engine,77,25).ok&&!engine.active(77)&&engine.find(77)->form=="FlatLow");
    assert(forms.apply_to_effect(engine,77,25,true).ok&&!engine.active(77));
    assert(engine.find(77)->form=="Custom"&&engine.find(77)->fixtures==std::vector<int>({11,12}));
    assert(std::abs(EffectEngine::sample(*engine.find(77),.25)-50)<.001);
    assert(std::abs(EffectEngine::sample(*engine.find(77),.5)-100)<.001);
    assert(engine.set_active(77,true)&&forms.apply_to_effect(engine,77,7).ok&&engine.active(77));
    assert(EffectEngine::sample(*engine.find(77),.4)==100);
    assert(!forms.apply_to_effect(engine,77,3,true).ok);
    // Local arbitrary supported factory shape, including legacy port Pulse,
    // remains usable by its actual engine alias without calling it native PWM.
    assert(forms.store_curve(26,pulse_curve(),"Pulse").ok&&forms.apply_to_effect(engine,77,26).ok);
    assert(engine.find(77)->form=="Pulse"&&EffectEngine::sample(*engine.find(77),.1)==100&&EffectEngine::sample(*engine.find(77),.6)==0);
    // Exact controlled sparse source framing: name alone or same slot alone
    // is not sufficient. Compare shape, point flags/count, name, and slot.
    std::vector<Node> slots(25);
    slots[2]=form_node("Random",{graph_node("",{{0,0,0},{.1666667f,1,1},{.5f,1,0},{.6666667f,0,1}})});
    slots[3]=form_node("Pwm",{graph_node("",{{0,0,0},{.1666667f,1,1},{.5f,1,0},{.6666667f,0,1}})});
    slots[5]=form_node("Flat Low",{graph_node("",{{0,0,0}})});
    slots[6]=form_node("Flat High",{graph_node("",{{0,1,0}})});
    slots[7]=form_node("Sin",{graph_node("",harmonic(false))});
    slots[8]=form_node("Cos",{graph_node("",harmonic(true))});
    slots[9]=form_node("Ramp Plus",{graph_node("",{{0,0,0},{1,1,0}})});
    slots[10]=form_node("Ramp Minus",{graph_node("",{{0,1,0},{1,0,0}})});
    slots[11]=form_node("Ramp",{graph_node("",{{0,0,0},{.5f,1,0}})});
    slots[18]=form_node("Circle",{graph_node("X",{{0,0,1},{.75f,1,1}}),graph_node("Y",{{.75f,1,1},{.25f,0,1}})},3);
    slots[23]=form_node("Sin",{graph_node("",harmonic(false))}); // copied/renamed unknown native object, not stock slot8
    slots[24]=form_node("Malformed custom",{graph_node("",{{0,.5f,1}},true)});
    auto source=make({77,Bytes(24),slots});const auto original=source.bytes;
    auto decoded=decode_native_forms(source);
    assert(source.bytes==original&&decoded.pool_complete&&decoded.objects.size()==12&&decoded.approximated==7&&decoded.unavailable==5);
    assert(!decoded.objects.count(1)&&!decoded.objects.count(2)&&!decoded.objects.count(5)&&decoded.objects.at(8).engine_alias=="Sin");
    assert(decoded.objects.at(8).native_graphs.size()==1&&decoded.objects.at(8).native_graphs[0].points.size()==8);
    assert(!decoded.objects.at(3).available()&&!decoded.objects.at(4).available());
    assert(decoded.objects.at(3).native_graphs==decoded.objects.at(4).native_graphs);
    const auto& circle=decoded.objects.at(19);assert(!circle.available()&&circle.native_graphs.size()==2);
    assert(circle.native_graphs[1].points[0].x==.75f&&circle.native_graphs[1].points[1].x==.25f); // no sorting
    assert(!decoded.objects.at(24).available()&&!decoded.objects.at(25).available()&&decoded.objects.at(25).native_graphs.empty());
    assert(forms.replace(decoded.objects,0,decoded.pool_complete).ok&&forms.copy(8,26).ok&&forms.find(26)->native_graphs.empty());
    auto wrong=harmonic(false);wrong[2].opaque_flag=0;slots[7]=form_node("Sin",{graph_node("",wrong)});
    auto altered=decode_native_forms(make({77,Bytes(24),slots}));assert(!altered.objects.at(8).available()&&altered.approximated==6);
    auto mismatch=harmonic(false);mismatch[2].y=.25f;slots[7]=form_node("Sin",{graph_node("",mismatch)});
    assert(!decode_native_forms(make({77,Bytes(24),slots})).objects.at(8).available());
    assert(!decode_native_forms(make({77,Bytes(24),slots},0x03093e0b)).pool_complete);
    source.bytes.pop_back();assert(!decode_native_forms(source).pool_complete);
    // Real editor hit routing creates actual point-curve object at sparse tile.
    FormStore user;FormPoolState st;Rect body{0,0,480,300};PoolGridShape shape{5,4};const auto grid=pool_grid_layout(body,shape);
    auto [hx,hy]=center(pool_grid_header(grid));assert(form_pool_slot_at(body,shape,st,hx,hy)==0);
    auto [x,y]=center(pool_grid_rect(grid,4));assert(form_pool_slot_at(body,shape,st,x,y)==5);
    assert(form_pool_click(user,st,body,shape,x,y,1,PendingVerb::Edit).ok&&st.edit_slot==5);
    const auto g=form_editor_geometry(body);
    auto [gx,gy]=center(g.graph);assert(form_pool_click(user,st,body,shape,gx,gy-20,1,PendingVerb::Edit).ok&&st.draft_points.size()==3);
    auto [sx,sy]=center(g.step);assert(form_pool_click(user,st,body,shape,sx,sy,1,PendingVerb::Edit).ok);
    auto [ax,ay]=center(g.apply);assert(form_pool_click(user,st,body,shape,ax,ay,1,PendingVerb::Edit).ok&&!st.edit_slot&&user.find(5)->curve.size()==2);
    assert(user.find(5)->point_mode==FormPointMode::Step);
    auto applied=form_pool_click(user,st,body,shape,x,y,1,PendingVerb::None);assert(applied.ok&&applied.apply_slot==5&&user.selected()==5);
    auto [dx,dy]=center(pool_grid_rect(grid,6));assert(form_pool_click(user,st,body,shape,dx,dy,1,PendingVerb::Store).ok&&user.find(7)->curve.size()==2);
    assert(form_pool_click(user,st,body,shape,x,y,1,PendingVerb::Copy).keep_pending);
    assert(user.label(5,"Changed elsewhere").ok);
    auto [tx,ty]=center(pool_grid_rect(grid,8));assert(!form_pool_click(user,st,body,shape,tx,ty,1,PendingVerb::Copy).ok&&!user.find(9));
    Surface image(480,300);Theme t;render_form_pool(image,t,body,user,st,shape);
    std::cout<<"Forms Pool: exact sparse native point records, seven guarded scalar approximations, unknown custom, real local graph/editor and Effect engine recall PASS\n";
}
