#include "gma2port/layout_window.hpp"
#include "gma2port/image_pool.hpp"
#include "gma2port/console.hpp"
#include "gma2port/show_save.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <unistd.h>
#include <zlib.h>
using namespace gma2port;
namespace {
std::vector<std::byte> png(){
    std::vector<std::byte> bytes;
    const auto put=[&](unsigned n){bytes.push_back(std::byte(n&255u));};
    const auto be=[&](std::uint32_t n){put(n>>24);put(n>>16);put(n>>8);put(n);};
    for(unsigned n:std::array<unsigned,8>{137,80,78,71,13,10,26,10})put(n);
    const auto chunk=[&](const char* type,const std::vector<std::uint8_t>& payload){
        be(static_cast<std::uint32_t>(payload.size()));const auto at=bytes.size();
        for(int i=0;i<4;++i)put(static_cast<unsigned char>(type[i]));
        for(auto v:payload)put(v);
        be(crc32(0,reinterpret_cast<const Bytef*>(bytes.data()+at),static_cast<uInt>(4+payload.size())));
    };
    chunk("IHDR",{0,0,0,2,0,0,0,1,8,6,0,0,0});
    const std::array<std::uint8_t,9> raw{0,255,0,0,255,0,255,0,255};
    std::vector<std::uint8_t> encoded(compressBound(raw.size()));uLongf size=encoded.size();
    assert(compress2(encoded.data(),&size,raw.data(),raw.size(),9)==Z_OK);encoded.resize(size);
    chunk("IDAT",encoded);chunk("IEND",{});return bytes;
}
std::pair<int,int> center(Rect r){return {r.x+r.w/2,r.y+r.h/2};}
LayoutWindowAction click(LayoutStore& l,Console& c,Programmer& p,LayoutViewState& s,Rect f,Rect r,const ImagePoolStore* images){
    auto[x,y]=center(r);auto a=layout_view_pointer(l,c,p,s,f,LayoutPointerPhase::Press,x,y,1,false,images);
    if(s.drag!=LayoutDragMode::None)return layout_view_pointer(l,c,p,s,f,LayoutPointerPhase::Release,x,y,1,false,images);
    return a;
}
}
int main(){
    Console c;Programmer p;
    assert(c.patch().set({11,1,11,1,"Synthetic"}));
    auto command=parse_command("Fixture 11");assert(c.apply_programmer(command,p).ok);(void)c.apply(command,p);
    LayoutStore layouts;assert(layouts.store(22,p,c.patch()).ok&&layouts.select(22).ok);
    // Native unknown binding never follows the active selected pool object,
    // even when that object has valid fixtures. Only explicit choice clears.
    LayoutViewState unknown;unknown.settings.linked_layout=-1;
    assert(unknown.settings.valid()&&layout_view_number(layouts,unknown)==0);
    Rect frame{10,10,700,400};auto g=layout_window_geometry(frame,unknown);
    const auto before=p.selection();
    assert(!click(layouts,c,p,unknown,frame,g.canvas,nullptr).ok&&p.selection()==before);
    assert(!click(layouts,c,p,unknown,frame,g.setup,nullptr).ok&&!unknown.setup);
    assert(click(layouts,c,p,unknown,frame,g.link,nullptr).ok&&unknown.link_menu);
    g=layout_window_geometry(frame,unknown);
    assert(click(layouts,c,p,unknown,frame,{g.menu_rows.x,g.menu_rows.y,g.menu_rows.w,g.menu_row_height},nullptr).ok);
    assert(unknown.settings.linked_layout==0&&layout_view_number(layouts,unknown)==22);

    ImagePoolStore images;auto data=png();assert(images.import_png(3,"Synthetic red/green",data).ok&&images.select(3).ok);
    LayoutViewState state;g=layout_window_geometry(frame,state);
    assert(click(layouts,c,p,state,frame,g.setup,&images).ok&&state.setup);
    assert(click(layouts,c,p,state,frame,g.edit,&images).ok&&state.pending_image_slot==3);
    const auto transform=layout_transform(g.canvas,layouts.find(22),state.settings);
    auto[x,y]=center(g.canvas);x+=static_cast<int>(transform.pixels_per_unit*.5);
    assert(g.canvas.contains(x,y));
    assert(layout_view_pointer(layouts,c,p,state,frame,LayoutPointerPhase::Press,x,y,1,false,&images).ok);
    assert(!state.pending_image_slot&&layouts.find(22)->elements.size()==2&&p.selection()==before);
    const auto image=layouts.find(22)->elements.back();
    assert(image.kind==LayoutElementKind::Image&&image.target==3&&image.width==1&&image.height==.5&&!image.show_id);
    assert(!layout_element_intensity(c,image));
    const auto tr=layout_transform(g.canvas,layouts.find(22),state.settings);const auto r=tr.project(image);
    Surface surface(760,460);Theme theme;render_layout_view(surface,theme,frame,layouts,c,&p,state,&images);
    // Two actual decoded colors, not decorative image placeholder.
    assert(surface.at(r.x+r.w/4,r.y+r.h/2)==0xff0000&&surface.at(r.x+3*r.w/4,r.y+r.h/2)==0x00ff00);
    // Outside Setup Image element never becomes a DMX/programmer target.
    assert(click(layouts,c,p,state,frame,g.setup,&images).ok&&!state.setup);
    assert(!click(layouts,c,p,state,frame,r,&images).ok&&p.selection()==before);
    // Deleted/missing Image leaves the real Layout reference in place.
    assert(images.erase(3).ok);render_layout_view(surface,theme,frame,layouts,c,&p,state,&images);
    assert(layouts.find(22)->elements.back()==image&&surface.at(r.x+r.w/4,r.y+r.h/2)!=0xff0000);
    // Save/Load a local Image reference, even if source asset is unavailable.
    SavedShow saved;saved.layouts=layouts.objects();saved.selected_layout=22;
    const auto file=std::filesystem::temp_directory_path()/("gma2port-layout-image-"+std::to_string(getpid())+".show");
    std::string error;assert(save_show(file.string(),saved,error));SavedShow loaded;assert(load_show(file.string(),loaded,error)&&loaded.layouts==saved.layouts);
    std::filesystem::remove(file);
    // Captured asset identity prevents a replacement using a formerly
    // selected slot ID. No arbitrary image is placed on the user's behalf.
    assert(images.import_png(3,"Original",data).ok&&images.select(3).ok);
    assert(click(layouts,c,p,state,frame,g.setup,&images).ok&&click(layouts,c,p,state,frame,g.edit,&images).ok);
    assert(images.erase(3).ok&&images.import_png(3,"Replacement",data).ok&&images.select(3).ok);
    assert(!layout_view_pointer(layouts,c,p,state,frame,LayoutPointerPhase::Press,x,y,1,false,&images).ok);
    assert(layouts.find(22)->elements.size()==2&&p.selection()==before&&c.frames_sent()==0);
    std::cout<<"Layout unknown native link refuses retarget; explicit local Image Pool placement, actual pixels, no DMX target, own missing-source reference PASS\n";
}
