#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace ARC::BombCarrier
{
    using Choices = std::vector<std::tuple<std::string,std::string,int,int,int>>;
    inline bool Key(std::string_view key) {
        if (key.empty() || key.size()>128) return false;
        for (char c : key) if (!(c=='_' || (c>='0' && c<='9') ||
            (c>='a' && c<='z') || (c>='A' && c<='Z'))) return false;
        return true;
    }
    inline bool IsBomb(std::string_view id) {
        constexpr std::string_view mine="mine";
        return std::search(id.begin(),id.end(),mine.begin(),mine.end(),
            [](char a,char b){return (a|32)==b;})==id.end();
    }
    struct Payload { std::string explosion; int tier; };
    inline std::unordered_map<std::string,Payload> recipes;
    inline int Tier(const std::string& id) {
        auto it=recipes.find(id);
        return it==recipes.end()?0:it->second.tier;
    }
    inline int Units(std::string_view mode) {
        return mode=="salvo" ? 3 : mode=="lob" || mode=="direct" ? 1 : 0;
    }
    inline int Rank(int tier,std::string_view mode) {
        return (std::min)(5,tier+Units(mode)-1);
    }
    inline float Cost(int tier,std::string_view mode) {
        if (tier<1 || tier>5 || !Units(mode)) return 0.f;
        return float(Units(mode)*(4+4*tier*tier+(mode=="direct"?0:4)) +
            (mode=="salvo"?8:0));
    }
    inline float Height(std::string_view mode,float range) {
        return mode=="direct" ? 0.f : std::clamp(range*0.22f,0.6f,5.f);
    }
    template<class V>
    V Path(V start,V end,float t,float height) {
        V p=start+(end-start)*t;
        p.z+=4.f*height*t*(1.f-t);
        return p;
    }
}
