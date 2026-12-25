#include "gma2port/stage_3d.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace gma2port {
namespace {
constexpr float pi = std::numbers::pi_v<float>, near_z = 0.15f;
constexpr std::size_t max_fixtures = 1024, max_triangles = 6000;
constexpr std::size_t max_pixels = 4000000, max_work = 14000000;
constexpr std::size_t max_beams = 256;
using V = StageVec3;
V add(V a,V b){ return {a.x+b.x,a.y+b.y,a.z+b.z}; }
V sub(V a,V b){ return {a.x-b.x,a.y-b.y,a.z-b.z}; }
V mul(V a,float n){return {a.x*n,a.y*n,a.z*n};}
float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
bool valid(V v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&std::abs(v.x)<100000.f&&std::abs(v.y)<100000.f&&std::abs(v.z)<100000.f;}
V unit(V a){float n=std::sqrt(dot(a,a));return std::isfinite(n)&&n>1e-6f?mul(a,1/n):V{};}
float sane(float x,float fallback){return std::isfinite(x)?x:fallback;}
StageCamera safe(StageCamera c){
    if(!valid(c.target))c.target={0,0,2};
    c.yaw=std::remainder(sane(c.yaw,35),360.f);
    c.pitch=std::clamp(sane(c.pitch,30),-90.f,90.f);
    c.roll=std::remainder(sane(c.roll,0),360.f);
    if(!std::isfinite(c.fov_radians)||c.fov_radians<.01f||c.fov_radians>3.1f)c.fov_radians=0;
    c.distance=std::clamp(sane(c.distance,18),.75f,30000.f);return c;
}
struct Projection {
    Rect rect; V eye,right,up,forward; float cx,cy,f;
    Projection(StageCamera c,Rect r):rect(r){c=safe(c);float a=c.yaw*pi/180,b=c.pitch*pi/180;
        V radial={std::sin(a)*std::cos(b),-std::cos(a)*std::cos(b),std::sin(b)};
        eye=add(c.target,mul(radial,c.distance)); forward=mul(radial,-1);
        // This basis remains defined even at exact top view.
        V base_right{std::cos(a),std::sin(a),0};V base_up=cross(base_right,forward);
        const float roll=c.roll*pi/180;
        right=add(mul(base_right,std::cos(roll)),mul(base_up,std::sin(roll)));up=cross(right,forward);
        cx=static_cast<float>(r.x)+static_cast<float>(r.w)*.5f;
        cy=static_cast<float>(r.y)+static_cast<float>(r.h)*.5f;
        // The stored FOV scalar is in radians. Vertical-FOV projection is our
        // explicit convention; native aspect-axis policy is not established.
        f=c.fov_radians>0?static_cast<float>(r.h)*.5f/std::tan(c.fov_radians*.5f):.85f*static_cast<float>(std::min(r.w,r.h));
    }
    V view(V p)const{auto d=sub(p,eye);return {dot(d,right),dot(d,up),dot(d,forward)};}
    std::optional<Stage3DPoint> screen(V p)const{
        if(!valid(p)||p.z<near_z||f<=0)return {};
        Stage3DPoint q{cx+p.x*f/p.z,cy-p.y*f/p.z,p.z};
        if(!std::isfinite(q.x)||!std::isfinite(q.y))return {};
        return q;
    }
};
struct Bounds{V lo{-5,-4,0},hi{5,4,5};void add(V p){if(!valid(p))return;lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}};
Bounds bounds(const StageGeometry& g,const Stage3DScene& scene,bool wireframe=false){Bounds b;std::size_t count=0;
    for(auto& fi:scene.fixtures){if(++count>max_fixtures)break;if(!wireframe||fi.placed)b.add(fi.position);}
    count=0;std::size_t verts=0;for(auto& it:g.items){if(++count>2048)break;V p{it.x,it.y,it.z};b.add(p);
        if(!valid(p)||!std::isfinite(it.scale))continue;
        for(std::size_t i=0;i+2<it.mesh.vertices.size()&&verts<100000;i+=3,++verts)b.add(add(p,mul({it.mesh.vertices[i],it.mesh.vertices[i+1],it.mesh.vertices[i+2]},it.scale)));
    }return b;
}
std::uint32_t lit(std::uint32_t c,float t){t=std::clamp(t,0.f,1.f);return (static_cast<std::uint32_t>(static_cast<float>((c>>16)&255)*t)<<16)|(static_cast<std::uint32_t>(static_cast<float>((c>>8)&255)*t)<<8)|static_cast<std::uint32_t>(static_cast<float>(c&255)*t);}
float edge(Stage3DPoint a,Stage3DPoint b,float x,float y){return (b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x);}
struct Raster {
    Surface& s; Projection p; int x0=0,y0=0,x1=0,y1=0,w=0; std::vector<float> z; std::size_t work=max_work;
    Raster(Surface& sf,Rect r,const StageCamera& c):s(sf),p(c,r){
        const long long vx=s.viewport_x(),vy=s.viewport_y();
        const long long lx=std::max(0LL,-vx),ly=std::max(0LL,-vy);
        const long long hx=static_cast<long long>(s.width())-vx,hy=static_cast<long long>(s.height())-vy;
        if(hx<=lx||hy<=ly||lx>std::numeric_limits<int>::max()||ly>std::numeric_limits<int>::max())return;
        auto clipped=[](long long v,long long lo,long long hi){return static_cast<int>(std::clamp(v,lo,std::min(hi,static_cast<long long>(std::numeric_limits<int>::max()))));};
        x0=clipped(r.x,lx,hx);y0=clipped(r.y,ly,hy);x1=clipped(static_cast<long long>(r.x)+r.w,lx,hx);y1=clipped(static_cast<long long>(r.y)+r.h,ly,hy);
        w=std::max(0,x1-x0);auto n=static_cast<std::size_t>(w)*static_cast<std::size_t>(std::max(0,y1-y0));
        if(n&&n<=max_pixels)z.assign(n,0.f);else w=0;
    }
    bool inside(int x,int y)const{return w>0&&x>=x0&&x<x1&&y>=y0&&y<y1;}
    float& depth(int x,int y){return z[static_cast<std::size_t>(y-y0)*static_cast<std::size_t>(w)+static_cast<std::size_t>(x-x0)];}
    void pixel(int x,int y,float iz,std::uint32_t c,bool solid,float power=1){
        if(!inside(x,y)||!std::isfinite(iz)||iz<=0)return;
        if(iz+std::max(.00002f,iz*.002f)<depth(x,y))return;
        if(solid){depth(x,y)=std::max(depth(x,y),iz);s.put(x,y,c);return;}
        auto old=s.at(s.abs_x(x),s.abs_y(y)); auto gain=[&](unsigned shift){return std::min(255u,((old>>shift)&255u)+static_cast<unsigned>(std::clamp(power,0.f,1.f)*static_cast<float>((c>>shift)&255u)));};
        s.put(x,y,(gain(16)<<16)|(gain(8)<<8)|gain(0));
    }
    void triangle(Stage3DPoint a,Stage3DPoint b,Stage3DPoint c,std::uint32_t color,bool solid=true,float power=1){
        if(!w||!work)return;
        float area=edge(a,b,c.x,c.y);if(!std::isfinite(area)||std::abs(area)<.001f)return;
        auto bx=[&](float x){return static_cast<int>(std::clamp(x,static_cast<float>(x0),static_cast<float>(x1)));};
        auto by=[&](float y){return static_cast<int>(std::clamp(y,static_cast<float>(y0),static_cast<float>(y1)));};
        int l=bx(std::floor(std::min({a.x,b.x,c.x}))),r=bx(std::ceil(std::max({a.x,b.x,c.x}))),t=by(std::floor(std::min({a.y,b.y,c.y}))),bt=by(std::ceil(std::max({a.y,b.y,c.y})));
        for(int y=t;y<bt&&work;++y)for(int x=l;x<r&&work;++x,--work){float px=static_cast<float>(x)+.5f,py=static_cast<float>(y)+.5f;
            float u=edge(b,c,px,py)/area,v=edge(c,a,px,py)/area,q=1-u-v;
            if(u>=0&&v>=0&&q>=0)pixel(x,y,u/a.depth+v/b.depth+q/c.depth,color,solid,power);
        }
    }
    // Sutherland-Hodgman near-plane clipping before projection. All resulting
    // triangles use bounded screen-space raster loops and reciprocal depth.
    void tri(V a,V b,V c,std::uint32_t color,bool solid=true,float power=1){
        if(!valid(a)||!valid(b)||!valid(c))return;
        std::array<V,3> in{p.view(a),p.view(b),p.view(c)};std::array<V,4> out{};std::size_t n=0;
        for(std::size_t i=0;i<3;++i){V x=in[i],y=in[(i+1)%3];bool ai=x.z>=near_z,bi=y.z>=near_z;
            if(ai)out[n++]=x;
            if(ai!=bi){float t=(near_z-x.z)/(y.z-x.z);auto q=add(x,mul(sub(y,x),t));q.z=near_z;out[n++]=q;}}
        if(n<3)return;
        auto first=p.screen(out[0]);if(!first)return;
        for(std::size_t i=1;i+1<n;++i){auto u=p.screen(out[i]),v=p.screen(out[i+1]);if(u&&v)triangle(*first,*u,*v,color,solid,power);}
    }
    bool segment(V a,V b,Stage3DPoint& q,Stage3DPoint& r)const{
        if(!valid(a)||!valid(b))return false;
        a=p.view(a);b=p.view(b);if(a.z<near_z&&b.z<near_z)return false;
        if(a.z<near_z){a=add(a,mul(sub(b,a),(near_z-a.z)/(b.z-a.z)));a.z=near_z;}
        if(b.z<near_z){b=add(b,mul(sub(a,b),(near_z-b.z)/(a.z-b.z)));b.z=near_z;}
        auto x=p.screen(a),y=p.screen(b);if(!x||!y)return false;q=*x;r=*y;return true;
    }
    void line(V a,V b,std::uint32_t c){Stage3DPoint q,r;if(!w||!segment(a,b,q,r))return;
        float dx=r.x-q.x,dy=r.y-q.y,t0=0,t1=1;auto clip=[&](float v,float u){if(std::abs(v)<1e-10f)return u>=0;auto t=u/v;if(v<0)t0=std::max(t0,t);else t1=std::min(t1,t);return t0<=t1;};
        if(!clip(-dx,q.x-static_cast<float>(x0))||!clip(dx,static_cast<float>(x1-1)-q.x)||!clip(-dy,q.y-static_cast<float>(y0))||!clip(dy,static_cast<float>(y1-1)-q.y))return;
        int steps=std::max(1,static_cast<int>(std::ceil(std::max(std::abs(dx),std::abs(dy))*(t1-t0))));
        for(int i=0;i<=steps&&work;++i,--work){float t=t0+(t1-t0)*static_cast<float>(i)/static_cast<float>(steps);pixel(static_cast<int>(std::lround(q.x+dx*t)),static_cast<int>(std::lround(q.y+dy*t)),(1-t)/q.depth+t/r.depth,c,true);}
    }
    void beam(V a,V b,float radius,std::uint32_t color,float intensity){
        // Bounded soft volumetric approximation: projected cone widens along
        // the actual ray. A perspective radial falloff and scene depth test
        // keep the cone translucent and behind solid meshes where appropriate.
        Stage3DPoint q,r;if(!segment(a,b,q,r)||!work)return;
        float dx=r.x-q.x,dy=r.y-q.y,len2=dx*dx+dy*dy;if(!std::isfinite(len2)||len2<1)return;
        const float len=std::sqrt(len2), invlen=1.f/len;
        const float ax=dx*invlen,ay=dy*invlen,iz0=1/q.depth,iz1=1/r.depth;
        float width=std::clamp(radius*p.f/r.depth,1.5f,std::max(1.5f,static_cast<float>(std::max(x1-x0,y1-y0))));
        auto bx=[&](float v){return static_cast<int>(std::clamp(v,static_cast<float>(x0),static_cast<float>(x1)));};
        auto by=[&](float v){return static_cast<int>(std::clamp(v,static_cast<float>(y0),static_cast<float>(y1)));};
        // Exact projected tapered strip bounds; avoid scanning empty space
        // around both endpoints of long/wide beams.
        const float wx=std::abs(ay)*(width+1.5f),wy=std::abs(ax)*(width+1.5f);
        int l=bx(std::floor(std::min(q.x-1.5f,r.x-wx))),rr=bx(std::ceil(std::max(q.x+1.5f,r.x+wx))),
            t=by(std::floor(std::min(q.y-1.5f,r.y-wy))),bt=by(std::ceil(std::max(q.y+1.5f,r.y+wy)));
        for(int y=t;y<bt&&work;++y)for(int x=l;x<rr&&work;++x,--work){float px=static_cast<float>(x)+.5f-q.x,py=static_cast<float>(y)+.5f-q.y;
            float f=(px*ax+py*ay)*invlen;if(f<0||f>1)continue;float rad=1.5f+width*f;
            float side=std::abs(px*ay-py*ax);if(side>=rad)continue;float fade=1-side/rad;
            pixel(x,y,(1-f)*iz0+f*iz1,color,false,intensity*fade*fade*(.22f+.12f*(1-f)));
        }
    }
};
void box(Raster& r,V center,float width,float height,std::uint32_t color,bool wireframe=false){float a=width*.5f,b=height*.5f;std::array<V,8> v;
    for(int i=0;i<8;++i)v[static_cast<std::size_t>(i)]=add(center,{i&1?a:-a,i&2?a:-a,i&4?b:-b});
    if(wireframe){for(int i=0;i<8;++i)for(int bit:{1,2,4})if(!(i&bit))r.line(v[static_cast<std::size_t>(i)],v[static_cast<std::size_t>(i|bit)],color);return;}
    constexpr int faces[6][4]={{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4},{1,5,7,3}};
    for(int i=0;i<6;++i){auto f=faces[i];auto c=lit(color,.65f+static_cast<float>(i%3)*.17f);r.tri(v[f[0]],v[f[1]],v[f[2]],c);r.tri(v[f[0]],v[f[2]],v[f[3]],c);}
}
} // namespace

bool valid_stage_camera(const StageCamera& c){
    return valid(c.target) && std::isfinite(c.yaw) && std::abs(c.yaw)<=180.f &&
        std::isfinite(c.pitch) && std::abs(c.pitch)<=90.f &&
        std::isfinite(c.roll) && std::abs(c.roll)<=180.f &&
        std::isfinite(c.distance) && c.distance>=.75f && c.distance<=30000.f &&
        (c.fov_radians==0 || (std::isfinite(c.fov_radians) && c.fov_radians>=.01f && c.fov_radians<=3.1f));
}
std::optional<StageCamera> decode_native_stage_camera(std::span<const std::byte> bytes){
    // Verified modern DB_3D_CAMERA body: 40-byte prefix, length-name,
    // xyz float3, unit quaternion double4, FOV float (radians), camera type,
    // and a fixed 20-byte tail. Runtime property offsets are NOT file offsets.
    if(bytes.size()<116)return {};
    auto u=[&](std::size_t at,std::size_t n){std::uint64_t v=0;for(std::size_t i=0;i<n;++i)v|=std::to_integer<std::uint64_t>(bytes[at+i])<<(i*8);return v;};
    auto fp=[&](std::size_t at){return std::bit_cast<float>(static_cast<std::uint32_t>(u(at,4)));};
    const auto len=u(40,4);if(len>1024||bytes.size()!=116+len)return {};
    const auto a=44+static_cast<std::size_t>(len);
    V eye{fp(a),fp(a+4),fp(a+8)};if(!valid(eye))return {};
    const double w=std::bit_cast<double>(u(a+12,8)),x=std::bit_cast<double>(u(a+20,8)),y=std::bit_cast<double>(u(a+28,8)),z=std::bit_cast<double>(u(a+36,8));
    const auto norm=w*w+x*x+y*y+z*z;const float fov=fp(a+44);const auto type=u(a+48,4);
    if(!std::isfinite(norm)||std::abs(norm-1.0)>1e-5||!std::isfinite(fov)||fov<.01f||fov>3.1f||type>8)return {};
    // Observed inline widget placeholders are origin + identity; they select no
    // recoverable camera. Require actual profile-level selection instead.
    if(eye==V{}&&std::abs(x)+std::abs(y)+std::abs(z)<1e-9)return {};
    const auto v=[](double i,double j,double k){return V{static_cast<float>(i),static_cast<float>(j),static_cast<float>(k)};};
    // Unit quaternion (wxyz) maps local +Y forward, +X right, +Z up.
    // Independently corroborated by the named native perspective cameras.
    const V right=unit(v(1-2*(y*y+z*z),2*(x*y+z*w),2*(x*z-y*w)));
    const V forward=unit(v(2*(x*y-z*w),1-2*(x*x+z*z),2*(y*z+x*w)));
    if(dot(forward,forward)<.99f||dot(right,right)<.99f||std::abs(dot(right,forward))>1e-4f)return {};
    StageCamera c;c.wireframe=true;c.fov_radians=fov;
    c.yaw=std::atan2(-forward.x,forward.y)*180/pi;
    c.pitch=std::asin(std::clamp(-forward.z,-1.f,1.f))*180/pi;
    const float az=c.yaw*pi/180;V base_right{std::cos(az),std::sin(az),0};V base_up=cross(base_right,forward);
    c.roll=std::atan2(dot(right,base_up),dot(right,base_right))*180/pi;
    // Choose only an interaction pivot, NOT a new viewpoint. Eye is preserved
    // by construction. A camera may point off centre in the saved show.
    c.distance=std::clamp(-dot(eye,forward),.75f,30000.f);c.target=add(eye,mul(forward,c.distance));
    if(!valid(c.target))return {};
    return safe(c);
}
std::optional<Stage3DPoint> stage_3d_project(const StageCamera& camera,Rect rect,V world){if(rect.empty()||!valid(world))return {};Projection p(camera,rect);return p.screen(p.view(world));}
void stage_3d_orbit(StageCamera& c,float dx,float dy){c=safe(c);c.yaw+=std::clamp(sane(dx,0),-10000.f,10000.f)*.35f;c.pitch+=std::clamp(sane(dy,0),-10000.f,10000.f)*.30f;c=safe(c);}
void stage_3d_pan(StageCamera& c,float dx,float dy){c=safe(c);Projection p(c,{0,0,500,500});float scale=c.distance/425.f; c.target=add(c.target,add(mul(p.right,-std::clamp(sane(dx,0),-1000.f,1000.f)*scale),mul(p.up,std::clamp(sane(dy,0),-1000.f,1000.f)*scale)));c=safe(c);}
void stage_3d_zoom(StageCamera& c,float wheel){c=safe(c);c.distance*=std::exp(-std::clamp(sane(wheel,0),-20.f,20.f)*.16f);c=safe(c);}
void stage_3d_fit(StageCamera& c,const StageGeometry& g,const Stage3DScene& scene){auto b=bounds(g,scene,c.wireframe);c=safe(c);c.target=mul(add(b.lo,b.hi),.5f);auto d=sub(b.hi,b.lo);c.distance=std::max(5.f,std::sqrt(dot(d,d))*1.12f);c=safe(c);}
int stage_3d_pick_fixture(const StageCamera& c,Rect r,const Stage3DScene& scene,int x,int y){
    if(r.empty()||static_cast<long long>(x)<r.x||static_cast<long long>(y)<r.y||static_cast<long long>(x)>=static_cast<long long>(r.x)+r.w||static_cast<long long>(y)>=static_cast<long long>(r.y)+r.h)return 0;
    Projection p(c,r);float best=std::numeric_limits<float>::max(),best_depth=best;int id=0;std::size_t n=0;
    for(auto& f:scene.fixtures){if(++n>max_fixtures)break;if(f.fixture<=0||!valid(f.position)||(c.wireframe&&!f.placed))continue;auto q=p.screen(p.view(f.position));if(!q)continue;
        float dx=q->x-static_cast<float>(x),dy=q->y-static_cast<float>(y),d=dx*dx+dy*dy;float radius=std::clamp(.27f*p.f/q->depth,7.f,22.f);
        if(d<=radius*radius&&(d<best-.01f||(std::abs(d-best)<.01f&&q->depth<best_depth))){best=d;best_depth=q->depth;id=f.fixture;}}
    return id;
}

namespace {
Stage3DRenderStats render_stage_native(Surface& surface,Rect rect,const StageGeometry& geometry,const Stage3DScene& scene,const StageCamera& camera,bool reduced){
    Stage3DRenderStats stats; stats.reduced_resolution=reduced; stats.geometry_limited=geometry.limited;
    if(rect.empty())return stats;
    Raster r(surface,rect,camera);if(!r.w){stats.budget_limited=true;return stats;}
    // Only the local clipped rectangle is touched, even inside a viewport.
    for(int y=r.y0;y<r.y1;++y){if(camera.wireframe){surface.fill_rect(r.x0,y,r.w,1,0x000000);continue;}float t=static_cast<float>(y-r.y0)/static_cast<float>(std::max(1,r.y1-r.y0));surface.fill_rect(r.x0,y,r.w,1,lit(0x121923,.55f+.45f*t));}
    auto b=bounds(geometry,scene,camera.wireframe);float cx=(b.lo.x+b.hi.x)*.5f,cy=(b.lo.y+b.hi.y)*.5f;
    float half=std::clamp(std::max(b.hi.x-b.lo.x,b.hi.y-b.lo.y)*.58f,5.f,40000.f);
    V a{cx-half,cy-half,0},bb{cx+half,cy-half,0},cc{cx+half,cy+half,0},d{cx-half,cy+half,0};
    if(!camera.wireframe){
    r.tri(a,bb,cc,0x15191e);r.tri(a,cc,d,0x15191e);
    float step=std::max(1.f,std::ceil(half/15.f));
    for(float i=-std::floor(half/step)*step;i<=half;i+=step){auto color=std::abs(i)<.001f?0x3e4651u:0x252b34u;r.line({cx+i,cy-half,.006f},{cx+i,cy+half,.006f},color);r.line({cx-half,cy+i,.006f},{cx+half,cy+i,.006f},color);}
    r.line(a,bb,0x5b6570);r.line(bb,cc,0x5b6570);r.line(cc,d,0x5b6570);r.line(d,a,0x5b6570);
    }
    // Decoded static mesh data, with finite coordinates/index/raster bounds.
    // Unknown fixture models are represented by generic proxies, not invented meshes.
    std::size_t tris=0,items=0;
    for(auto& item:geometry.items){if(++items>2048||tris>=max_triangles||!r.work){stats.geometry_limited=true;break;}V origin{item.x,item.y,item.z};if(!valid(origin)||!std::isfinite(item.scale)||std::abs(item.scale)>10000.f)continue;
        auto& m=item.mesh;auto count=m.indices.size()/3;auto stride=std::max<std::size_t>(1,(count+1499)/1500);if(stride>1)stats.geometry_limited=true;
        for(std::size_t i=0;i<count&&tris<max_triangles&&r.work;i+=stride,++tris){V v[3];bool ok=true;for(std::size_t j=0;j<3;++j){auto k=static_cast<std::size_t>(m.indices[3*i+j])*3;if(k+2>=m.vertices.size()){ok=false;break;}v[j]=add(origin,mul({m.vertices[k],m.vertices[k+1],m.vertices[k+2]},item.scale));ok=ok&&valid(v[j]);}if(!ok)continue;
            ++stats.mesh_triangles;
            if(camera.wireframe){r.line(v[0],v[1],0xffffff);r.line(v[1],v[2],0xffffff);r.line(v[2],v[0],0xffffff);stats.wireframe_segments+=3;continue;}
            auto norm=unit(cross(sub(v[1],v[0]),sub(v[2],v[0])));float shade=.55f+.40f*std::abs(dot(norm,unit({-.4f,-.5f,1.f})));r.tri(v[0],v[1],v[2],lit(0x50565d,shade));if(count<100){r.line(v[0],v[1],0x66707a);r.line(v[1],v[2],0x66707a);r.line(v[2],v[0],0x66707a);}}
    }
    struct Light{const Stage3DFixture* fi; float depth;};std::vector<Light> lights;lights.reserve(std::min(scene.fixtures.size(),max_fixtures));
    stats.fixtures_omitted=scene.fixtures.size()>max_fixtures?scene.fixtures.size()-max_fixtures:0;
    std::size_t n=0;for(auto& f:scene.fixtures){if(++n>max_fixtures)break;if(camera.wireframe&&!f.placed){++stats.fixtures_omitted;continue;}if(valid(f.position)&&f.fixture>0)lights.push_back({&f,r.p.view(f.position).z});}
    for(auto& l:lights){const auto& f=*l.fi;box(r,f.position,.40f,.32f,f.selected?0xc1aa58:(camera.wireframe?0xffffff:(f.placed?0x626a78:0x417588)),camera.wireframe);auto dir=unit(f.direction);if(valid(dir)&&dot(dir,dir)>.5f){V tip=add(f.position,mul(dir,.25f));r.line(f.position,tip,f.selected?0xffdb70:0x888e99);}}
    std::stable_sort(lights.begin(),lights.end(),[](auto a,auto b){return a.depth>b.depth;});
    std::size_t active=0;for(auto& l:lights){const auto& f=*l.fi;if(!f.light_known||!std::isfinite(f.intensity)||f.intensity<=.001f||!valid(f.direction))continue;if(++active>max_beams||!r.work){++stats.beams_omitted;continue;}
        V dir=unit(f.direction);if(dot(dir,dir)<.5f)continue;float power=std::clamp(f.intensity,0.f,1.f),angle=std::clamp(sane(f.beam_angle,22),1.f,100.f)*pi/360.f;
        V start=add(f.position,mul(dir,.24f));float dist=std::clamp(half*2.f,8.f,45.f);bool floor=dir.z<-.02f&&start.z>0;
        if(floor){float hit=start.z/-dir.z;if(hit>dist)floor=false;else dist=hit;}
        if(dist<.01f)continue;
        V end=add(start,mul(dir,dist));
        if(camera.wireframe){r.line(start,end,lit(f.color,power));++stats.wireframe_segments;continue;}
        float radius=std::min(20.f,std::tan(angle)*dist);
        if(floor){V center{end.x,end.y,.018f};V planar=unit({dir.x,dir.y,0});if(dot(planar,planar)<.5f)planar={1,0,0};V lateral{-planar.y,planar.x,0};float long_r=std::min(2.5f*radius,radius/std::max(.30f,-dir.z));
            // concentric projected elliptical pools: soft outer halo and stronger centre
            for(int ring=0;ring<3;++ring){float scale=1.f-static_cast<float>(ring)*.28f;const int segments=reduced?12:24;for(int i=0;i<segments;++i){auto pt=[&](int j){float theta=static_cast<float>(j)*2*pi/static_cast<float>(segments);return add(center,add(mul(planar,std::cos(theta)*long_r*scale),mul(lateral,std::sin(theta)*radius*scale)));};r.tri(center,pt(i),pt(i+1),f.color,false,power*(ring==0?.10f:.20f));}}
        }
        r.beam(start,end,radius,f.color,power);
    }
    // Fixture labels (selected only) and lens indicators are clipped to the
    // render rectangle; avoid pretending a fixture is lit when its value is unknown.
    for(auto& l:lights){const auto& f=*l.fi;auto q=r.p.screen(r.p.view(f.position));if(!q||q->x<static_cast<float>(r.x0)||q->x>=static_cast<float>(r.x1)||q->y<static_cast<float>(r.y0)||q->y>=static_cast<float>(r.y1))continue;
        int x=static_cast<int>(std::lround(q->x)),y=static_cast<int>(std::lround(q->y));auto color=f.light_known&&std::isfinite(f.intensity)&&f.intensity>0?lit(f.color,std::clamp(f.intensity,.15f,1.f)):0x8c939b;
        for(int yy=-2;yy<=2;++yy)for(int xx=-2;xx<=2;++xx)if(xx*xx+yy*yy<=5&&r.inside(x+xx,y+yy))r.pixel(x+xx,y+yy,1/q->depth*1.04f,color,true);
        if(f.selected){auto label=f.label.substr(0,24);if(label.empty())label=std::to_string(f.fixture);int tx=x+6,ty=y-5;if(tx>=r.x0&&ty>=r.y0&&tx+surface.text_width(label,1)<r.x1&&ty+10<r.y1)surface.text(tx,ty,label,0xffdd70,1);}
    }
    if(tris>=max_triangles)stats.geometry_limited=true;
    stats.budget_limited=!r.work;
    if(stats.budget_limited)stats.geometry_limited=true;
    return stats;
}
} // namespace

Stage3DRenderStats render_stage_3d(Surface& surface,Rect rect,const StageGeometry& geometry,const Stage3DScene& scene,const StageCamera& camera){
    // Large, busy previews render to a small software buffer. Keep the full
    // projection/pick geometry: 2× nearest scaling only affects sample quality,
    // not the stage's aspect ratio or fixture coordinates. Small scenes remain
    // at native resolution. The final blit uses normal Surface viewport clips.
    std::size_t lit_count=0;
    for(std::size_t i=0;i<std::min(scene.fixtures.size(),max_fixtures);++i){const auto& f=scene.fixtures[i];if(f.light_known&&std::isfinite(f.intensity)&&f.intensity>.001f)++lit_count;}
    const auto area=rect.empty()?0LL:static_cast<long long>(rect.w)*rect.h;
    if(camera.wireframe||lit_count<64||area<250000||area>static_cast<long long>(max_pixels)*4||rect.w<2||rect.h<2)
        return render_stage_native(surface,rect,geometry,scene,camera,false);
    const int lw=static_cast<int>((static_cast<long long>(rect.w)+1)/2),lh=static_cast<int>((static_cast<long long>(rect.h)+1)/2);
    if(static_cast<std::size_t>(lw)*static_cast<std::size_t>(lh)>max_pixels)return render_stage_native(surface,rect,geometry,scene,camera,false);
    Surface reduced(lw,lh);
    auto stats=render_stage_native(reduced,{0,0,lw,lh},geometry,scene,camera,true);
    // Intersect in 64-bit before iterating; even a partly offscreen rectangle
    // never converts a coordinate beyond the destination's representable range.
    const long long x0=std::max({static_cast<long long>(rect.x),0LL,-static_cast<long long>(surface.viewport_x())});
    const long long y0=std::max({static_cast<long long>(rect.y),0LL,-static_cast<long long>(surface.viewport_y())});
    const long long x1=std::min({static_cast<long long>(rect.x)+rect.w,static_cast<long long>(surface.width())-surface.viewport_x(),static_cast<long long>(std::numeric_limits<int>::max())});
    const long long y1=std::min({static_cast<long long>(rect.y)+rect.h,static_cast<long long>(surface.height())-surface.viewport_y(),static_cast<long long>(std::numeric_limits<int>::max())});
    for(long long y=y0;y<y1;++y){const auto sy=static_cast<int>((y-rect.y)/2);for(long long x=x0;x<x1;++x){const auto sx=static_cast<int>((x-rect.x)/2);surface.put(static_cast<int>(x),static_cast<int>(y),reduced.at(sx,sy));}}
    return stats;
}
} // namespace gma2port
