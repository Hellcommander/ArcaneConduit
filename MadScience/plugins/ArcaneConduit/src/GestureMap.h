#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <tuple>

namespace ARC::AdaptiveWhip {
enum Move : unsigned { idle, cut, slash, crack, wave, hook, reap };
enum class Limb { punch,kick,high,low,highPunch,lowPunch,highKick,lowKick };
enum class Lane { manual, high, low };
struct GestureMap {
    // Clockwise from screen right, positive pitch down. No lookup by
    // animation name here: the equipped style still resolves the input.
    std::array<Limb,8> limb{Limb::kick,Limb::lowKick,Limb::low,Limb::lowPunch,
                           Limb::punch,Limb::highPunch,Limb::high,Limb::highKick};
    std::array<Move,8> blade{slash,cut,cut,cut,cut,slash,slash,slash};
    std::array<Lane,8> guard{Lane::manual,Lane::low,Lane::low,Lane::low,
                             Lane::manual,Lane::high,Lane::high,Lane::high};
    std::array<Move,8> segment{slash,reap,crack,cut,wave,wave,hook,slash};
    static unsigned sector(float x,float y) {
        constexpr float eighth=.7853981634f;
        return unsigned(int(std::floor(std::atan2(y,x)/eighth+.5f))+8)%8;
    }
};
inline constexpr GestureMap defaults{};
struct GestureDatabase {
    std::map<std::string,GestureMap> maps;
    std::set<std::tuple<std::string,unsigned,unsigned>> seen;
    const GestureMap& get(const std::string& style) const {
        const auto it=maps.find(style);
        return it==maps.end()?defaults:it->second;
    }
    template<class Styles>
    bool add(std::string_view line,const Styles& styles) {
        std::array<std::string_view,4> fields;
        for(unsigned i=0;i<4;++i) {
            auto pos=line.find('|');
            if(!pos || (pos==line.npos)!=(i==3)) return false;
            fields[i]=line.substr(0,pos);
            if(i<3) line.remove_prefix(pos+1);
        }
        const std::string style(fields[0]);
        if(!styles.contains(style)) return false;
        constexpr std::string_view directions[]{"R","DR","D","DL","L","UL","U","UR"};
        constexpr std::string_view contexts[]{"limb","blade","guard","segment"};
        constexpr std::string_view limbs[]{"punch","kick","high","low","highPunch","lowPunch","highKick","lowKick"};
        constexpr std::string_view lanes[]{"manual","high","low"};
        constexpr std::string_view moves[]{"cut","slash","crack","wave","hook","reap"};
        auto index=[](const auto& names,std::string_view key) {
            return unsigned(std::find(std::begin(names),std::end(names),key)-std::begin(names));
        };
        const auto c=index(contexts,fields[1]),d=index(directions,fields[2]);
        const auto a=c==0?index(limbs,fields[3]):c==2?index(lanes,fields[3]):index(moves,fields[3]);
        if(c>=4 || d>=8 || a>=(c==0?8u:c==1?2u:c==2?3u:6u)) return false;
        auto& m=maps[style];
        const bool unique=seen.emplace(style,c,d).second;
        // A conflicting row disables only its own slot, independent of file order.
        if(c==0) m.limb[d]=unique?Limb(a):defaults.limb[d];
        if(c==1) m.blade[d]=unique?Move(a+1):defaults.blade[d];
        if(c==2) m.guard[d]=unique?Lane(a):defaults.guard[d];
        if(c==3) m.segment[d]=unique?Move(a+1):defaults.segment[d];
        return unique;
    }
    template<class Styles,class Warn>
    void load(const std::filesystem::path& dir,const Styles& styles,Warn warn) {
        maps.clear(); seen.clear();
        std::error_code ec;
        std::filesystem::directory_iterator it(dir,ec),end;
        for(;!ec && it!=end;it.increment(ec)) {
            if(it->path().extension()!=".gestures" || !it->is_regular_file(ec)) continue;
            std::ifstream in(it->path());
            std::string line;
            unsigned n=0;
            while(std::getline(in,line)) {
                if(++n==1 && line.starts_with("\xef\xbb\xbf")) line.erase(0,3);
                if(!line.empty() && line.back()=='\r') line.pop_back();
                if(line.empty() || line.front()=='#') continue;
                if(!add(line,styles)) warn(it->path(),n);
            }
            if(!in.eof()) warn(it->path(),0);
        }
        if(ec) warn(dir,0);
    }
};
}
