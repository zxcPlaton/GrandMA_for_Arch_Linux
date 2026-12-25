#include "gma2port/stage_3d.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
using namespace gma2port;
int main(){
    const Rect panel{23,19,320,240}; StageGeometry geom; Stage3DScene scene;
    Stage3DFixture one; one.fixture=101;one.position={-1,0,4};one.direction={.22f,0,-1};one.color=0xff3010;one.beam_angle=26;one.light_known=true;one.label="101";
    Stage3DFixture two=one;two.fixture=102;two.position={2,0,4};two.direction={-.2f,.25f,-1};two.color=0x2030ff;two.label="102";
    scene.fixtures={one,two};StageCamera camera;stage_3d_fit(camera,geom,scene);
    auto q=stage_3d_project(camera,panel,one.position);assert(q&&panel.contains(static_cast<int>(q->x),static_cast<int>(q->y)));
    assert(stage_3d_pick_fixture(camera,panel,scene,static_cast<int>(std::lround(q->x)),static_cast<int>(std::lround(q->y)))==101);
    assert(stage_3d_pick_fixture(camera,panel,scene,0,0)==0);
    const auto initial=camera;stage_3d_orbit(camera,90,-25);auto rotated=stage_3d_project(camera,panel,one.position);assert(rotated&&std::abs(rotated->x-q->x)+std::abs(rotated->y-q->y)>1);
    stage_3d_pan(camera,22,10);assert(!(camera.target==initial.target));float d=camera.distance;stage_3d_zoom(camera,3);assert(camera.distance<d);camera=initial;
    Surface dark(390,300),bright(390,300);dark.clear(0xabcdef);bright.clear(0xabcdef);
    const auto normal=render_stage_3d(dark,panel,geom,scene,camera);assert(!normal.reduced_resolution&&!normal.budget_limited);scene.fixtures[0].intensity=.8f;scene.fixtures[1].intensity=.9f;
    render_stage_3d(bright,panel,geom,scene,camera);int red=0,blue=0,changed=0;
    for(int y=0;y<300;++y)for(int x=0;x<390;++x){auto a=dark.at(x,y),b=bright.at(x,y);if(!panel.contains(x,y)){assert(a==0xabcdef&&b==0xabcdef);continue;}if(a==b)continue;++changed;int dr=static_cast<int>((b>>16)&255)-static_cast<int>((a>>16)&255),db=static_cast<int>(b&255)-static_cast<int>(a&255);red+=dr>db+8;blue+=db>dr+8;}
    std::printf("lit changes=%d red=%d blue=%d\n",changed,red,blue);assert(changed>200&&red>50&&blue>50);
    Surface local(390,300);local.clear(0x987654);local.push_viewport(31,37,190,130);render_stage_3d(local,{5,7,300,260},geom,scene,camera);local.pop_viewport(31,37,390,300);
    for(int y=0;y<300;++y)for(int x=0;x<390;++x)if(x<36||x>=221||y<44||y>=167)assert(local.at(x,y)==0x987654);
    // Bad data and near-plane crossing must not escape the clip or crash.
    StageItem mesh;mesh.mesh.vertices={-1,-1,0,1,-1,0,0,1,2,std::numeric_limits<float>::quiet_NaN(),0,0};mesh.mesh.indices={0,1,2,0,2,3,0,1,65535};geom.items.push_back(mesh);
    scene.fixtures.push_back(one);scene.fixtures.back().position.x=std::numeric_limits<float>::infinity();
    StageCamera tight;tight.target={0,0,0};tight.distance=.8f;tight.yaw=0;tight.pitch=0;
    assert(!stage_3d_project(tight,panel,{0,-5,0}));assert(!stage_3d_project(tight,panel,{NAN,0,0}));
    render_stage_3d(bright,panel,geom,scene,tight);
    // A one-pixel viewport used to feed clamp(1.5, 1) to the beam width
    // expression. Also verify the actual clipping of an offscreen tiny rect.
    Surface tiny(20,20);tiny.clear(0x123456);
    for(auto rect:{Rect{5,7,1,1},Rect{7,9,2,2},Rect{-3,-2,5,4},Rect{19,19,100,100}}){
        tiny.clear(0x123456);render_stage_3d(tiny,rect,geom,scene,camera);
        for(int y=0;y<20;++y)for(int x=0;x<20;++x)if(!rect.contains(x,y))assert(tiny.at(x,y)==0x123456);
    }
    Stage3DScene heavy;
    for(int i=0;i<256;++i){auto f=i%2?one:two;f.fixture=i+1;f.position={static_cast<float>(i%16)*1.5f-11.25f,static_cast<float>(i/16)*1.5f-10.f,5.f};f.light_known=true;f.intensity=1;heavy.fixtures.push_back(f);}
    StageCamera wide;stage_3d_fit(wide,StageGeometry{},heavy);
    Surface large(1300,740);large.clear(0x123456);Rect heavy_rect{10,10,1280,720};
    const auto heavy_stats=render_stage_3d(large,heavy_rect,StageGeometry{},heavy,wide);
    assert(heavy_stats.reduced_resolution&&!heavy_stats.fixtures_omitted&&!heavy_stats.beams_omitted&&!heavy_stats.budget_limited);
    for(int y=0;y<740;++y)for(int x=0;x<1300;++x)if(!heavy_rect.contains(x,y))assert(large.at(x,y)==0x123456);
    heavy.fixtures.push_back(heavy.fixtures.front());heavy.fixtures.back().fixture=257;
    const auto capped=render_stage_3d(large,heavy_rect,StageGeometry{},heavy,wide);assert(capped.beams_omitted>=1);
    std::puts("all stage 3D tests passed");
}
