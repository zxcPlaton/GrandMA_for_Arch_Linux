#pragma once
#include "gma2port/surface.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <string>
#include <string_view>

namespace gma2port {

// Original 3.9.63.11 Command Tools / Setup Home / Backup share this measured
// client-relative panel: grid, command line and virtual executors, but never
// the encoder bar, physical executor keys or right-hand desk. Other screens
// have not been measured for these dialogs; callers retain their old layout.
inline Rect command_dialog_rect(int width,int height,const Theme& t) {
    if(!t.reference_chrome || t.expanded_workspace || width<=0 || height<=0) return {};
    const int available=std::max(0,height-t.title_bar-t.status_bar);
    const auto at=[&](int n){return static_cast<int>((static_cast<long long>(available)*n+1111/2)/1111);};
    return {0,t.title_bar+at(326),t.active_width(width,height)*1114/1877,at(995)-at(326)};
}

// Express relative measured geometry in one place. Rounded boundaries, not
// widths, prevent accumulated pixel gaps and hit/paint drift at smaller sizes.
inline Rect dialog_relative(Rect host,int x,int y,int w,int h,int ref_w,int ref_h) {
    if(host.empty() || ref_w<=0 || ref_h<=0) return {};
    const auto at=[](int n,int size,int basis){return static_cast<int>((static_cast<long long>(n)*size+basis/2)/basis);};
    return {host.x+at(x,host.w,ref_w),host.y+at(y,host.h,ref_h),
            at(x+w,host.w,ref_w)-at(x,host.w,ref_w),at(y+h,host.h,ref_h)-at(y,host.h,ref_h)};
}

inline void dialog_label(Surface& s,Rect box,std::string_view text,std::uint32_t color,int font,bool left=false) {
    if(box.w<4||box.h<5||text.empty()) return;
    const auto split=text.find('\n');
    std::string first(text.substr(0,split));
    std::string second(split==std::string_view::npos?std::string_view{}:text.substr(split+1));
    const int count=second.empty()?1:2;
    const int pad=std::max(2,box.h/10);
    font=std::max(1,std::min(font,(box.h-2)/count));
    const auto max_width=[&](){return std::max(stroke_text_width(first,font),stroke_text_width(second,font));};
    while(font>6 && max_width()>box.w-2*pad) --font;
    const auto draw=[&](std::string line,int yy){
        while(!line.empty()&&stroke_text_width(line,font)>box.w-2*pad)line.pop_back();
        if(line.empty())return;
        const int xx=left?box.x+pad:box.x+(box.w-stroke_text_width(line,font))/2;
        s.stroke_text_line(xx,yy,line,color,font);
    };
    const int yy=box.y+std::max(1,(box.h-count*font)/2);
    draw(first,yy);
    if(count==2)draw(second,yy+font);
}

inline void dialog_tile(Surface& s,Rect box,std::string_view label,const Theme& t,
                        bool enabled=true,bool title=false,bool selected=false,bool left=false) {
    if(box.empty()) return;
    const int radius=std::max(1,std::min({5,box.h/5,box.w/5}));
    const auto border=title?0x3046f0u:(enabled?t.accent_dark:t.frame);
    const auto bg=title?t.title_blue:(selected?t.gold_face:t.well);
    const auto fg=selected?t.accent:(title?t.title_blue_text:(enabled?t.text:t.text_muted));
    s.rounded_rect(box.x,box.y,box.w,box.h,radius,bg);
    s.rounded_frame(box.x,box.y,box.w,box.h,radius,border);
    const int font=std::clamp(box.h/3,7,24);
    dialog_label(s,box,label,fg,font,left);
}

inline void dialog_close_tile(Surface& s,Rect box,const Theme& t) {
    if(box.empty())return;
    dialog_tile(s,box,"",t);
    s.rounded_frame(box.x,box.y,box.w,box.h,std::max(1,std::min(5,box.h/5)),0x3046f0);
    const float cx=static_cast<float>(box.x+box.w/2),cy=static_cast<float>(box.y+box.h/2);
    const float d=static_cast<float>(std::min(box.w,box.h))*.20f;
    if(d>1.f) {
        s.thick_line(cx-d,cy-d,cx+d,cy+d,std::max(2.f,d*.5f),t.accent_dark);
        s.thick_line(cx+d,cy-d,cx-d,cy+d,std::max(2.f,d*.5f),t.accent_dark);
    }
}
} // namespace gma2port
