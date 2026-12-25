#pragma once
#include "gma2port/surface.hpp"
#include <array>
#include <cstdint>
#include <optional>

namespace gma2port {
// A frozen preview of the screen that physically received Store + Vn. It is
// presentation only: recalling a View never reads or replays these pixels.
struct ViewThumbnail {
    static constexpr int width=36,height=20;
    std::array<std::uint16_t,width*height> pixels{};
    bool operator==(const ViewThumbnail&) const = default;
    static std::uint16_t pack(unsigned r,unsigned g,unsigned b) {
        return static_cast<std::uint16_t>(((r>>3u)<<11u)|((g>>2u)<<5u)|(b>>3u));
    }
    static std::uint32_t unpack(std::uint16_t v) {
        const unsigned r=(v>>11u)&31u,g=(v>>5u)&63u,b=v&31u;
        return ((r*255u/31u)<<16u)|((g*255u/63u)<<8u)|(b*255u/31u);
    }
    static std::optional<ViewThumbnail> capture(const Surface& source, Rect q) {
        if(q.empty()||q.x<0||q.y<0||q.w>source.width()-q.x||q.h>source.height()-q.y)return {};
        ViewThumbnail out;
        for(int y=0;y<height;++y)for(int x=0;x<width;++x){
            unsigned r=0,g=0,b=0;
            for(int j=0;j<4;++j)for(int i=0;i<4;++i){
                // 4x4 box samples preserve the relative brightness of thin title/fixture rows.
                const auto px=q.x+((x*8+2*i+1)*static_cast<long long>(q.w))/(width*8);
                const auto py=q.y+((y*8+2*j+1)*static_cast<long long>(q.h))/(height*8);
                const auto c=source.data()[static_cast<std::size_t>(py)*static_cast<std::size_t>(source.width())+static_cast<std::size_t>(px)];
                r+=(c>>16u)&255u;g+=(c>>8u)&255u;b+=c&255u;
            }
            out.pixels[static_cast<std::size_t>(y*width+x)]=pack(r/16,g/16,b/16);
        }
        return out;
    }
    void draw(Surface& target,Rect q) const {
        if(q.empty())return;
        for(int y=0;y<q.h;++y)for(int x=0;x<q.w;++x){
            const auto idx=static_cast<std::size_t>(y*height/q.h*width+x*width/q.w);
            target.put(q.x+x,q.y+y,unpack(pixels[idx]));
        }
    }
};
}
