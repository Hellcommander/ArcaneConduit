#pragma once
#include <cmath>
#include <string_view>
namespace ARC::Arc7 {
    inline constexpr unsigned defaultFuse=1000;
    inline constexpr bool ValidFuse(unsigned ms){ return ms>=100 && ms<=5000 && ms%100==0; }
    inline constexpr float Seconds(unsigned ms){return float(ValidFuse(ms)?ms:defaultFuse)*.001f;}
    constexpr unsigned PartMs(std::string_view id){
        constexpr std::string_view prefix="mod_ARC7_Fuse_";
        if(!id.starts_with(prefix))return 0;
        id.remove_prefix(prefix.size());
        if(id.size()<3 || id.size()>4 || id.front()=='0')return 0;
        unsigned ms=0;
        for(char c:id){
            if(c<'0'||c>'9')return 0;
            ms=ms*10+(c-'0');
        }
        return ValidFuse(ms)?ms:0;
    }
    struct Pulse {
        float next{};
        bool flashed{};
        bool Trail(float age,float delay){
            if(flashed || age<next || age>=delay)return false;
            next=age+.055f-.035f*(age/delay);
            return true;
        }
        bool Flash(){if(flashed)return false; flashed=true;return true;}
    };
    // The engine owns the explosion. The latch only routes the spell payload.
    struct Fuse {
        float delay{1.f};
        bool released{};
        bool Release(bool contact,float age){
            if(released || (!contact && !(age>=delay)))return false;
            released=true;
            return true;
        }
    };
}
