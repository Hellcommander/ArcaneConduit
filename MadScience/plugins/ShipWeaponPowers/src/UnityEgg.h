#pragma once
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <charconv>

namespace SWP::Egg {
    using Json=nlohmann::json;
    using Strings=std::vector<std::string>;
    namespace fs=std::filesystem;

    // The actual Unity counter is unbounded by the XP bonus saturation point.
    inline int cycle(float value){
        return std::isfinite(value) && value>=0 && value<1000000 ? static_cast<int>(value) : -1;
    }
    inline Json make(int source,int preset,std::string token,Json traits,const Strings& design){
        // No object handles, world-space anchors or temporary spell effects cross Unity.
        for(const auto key:{"spineIds","baseVisualScale","tempScaleMul","tempScaleLeft","mutationLeft",
            "wasteNeedsAim","secondaryCooldown"}) traits.erase(key);
        return {{"version",1},{"source",source},{"preset",preset},{"token",token},
            {"traits",std::move(traits)},{"design",design},{"hatched",false}};
    }
    inline bool valid(const Json& data){
        try{
            if(data.at("version")!=1 || !data.at("hatched").is_boolean() ||
               !data.at("source").is_number_integer() || data.at("source").get<int>()<0 ||
               !data.at("preset").is_number_integer() || data.at("preset")<0x140 || data.at("preset")>0x15d ||
               !data.at("token").is_string() || data.at("token").get<std::string>().empty()) return false;
            const auto& t=data.at("traits");
            if(!t.at("level").is_number_integer() || t.at("level")<1 || !t.at("xp").is_number() ||
               !t.at("mutations").is_array() || !t.at("organs").is_array() || !t.at("armor").is_array() ||
               t.contains("spineIds")) return false;
            const auto& d=data.at("design");
            if(!d.is_array() || d.size()<10 || d.size()>1010 || d.size()%2) return false;
            for(const auto& s:d) if(!s.is_string()) return false;
            for(std::size_t i=10;i<d.size();i+=2){
                const auto& text=d[i].get_ref<const std::string&>();
                int slot{};
                auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),slot);
                if(error!=std::errc{} || end!=text.data()+text.size() || !slot || slot < -7 ||
                    slot>999 || d[i+1]=="") return false;
            }
            return true;
        } catch(const Json::exception&){return false;}
    }
    inline bool ready(const Json& data,int now){
        return valid(data) && !data.at("hatched").get<bool>() && now>data.at("source").get<int>();
    }
    // Refresh in place. Never rotate the roster or change the companion's rest setting.
    inline bool refresh(Json& entry,int now,const std::string& token,Json traits,const Strings* design=nullptr){
        if(!valid(entry) || entry.at("source")!=now || entry.at("token")!=token ||
           entry.at("hatched")==true || token.empty()) return false;
        const auto& saved=entry.at("traits");
        // An earlier save or a partially initialized ship must not erase later growth.
        if(traits.value("level",0)<saved.at("level").get<int>() ||
           traits.value("xpTotal",0.f)<saved.value("xpTotal",0.f)) return false;
        if(design && (design->size()<10 || design->at(4)!=token)) return false;
        auto next=make(now,entry.at("preset").get<int>(),token,std::move(traits),
            design ? *design : entry.at("design").get<Strings>());
        if(!valid(next)) return false;
        entry["traits"]=std::move(next["traits"]);
        if(design) entry["design"]=*design;
        return true;
    }
    inline bool rebind(Json& entry,int now,const std::string& token){
        if(!valid(entry) || entry.at("token")!=token || now<=entry.at("source").get<int>()) return false;
        auto& design=entry["design"];
        const auto journeys=design[5].get<std::string>();
        int count{};
        auto [end,err]=std::from_chars(journeys.data(),journeys.data()+journeys.size(),count);
        if(err!=std::errc{} || end!=journeys.data()+journeys.size() || count<0 || count>=1000000) return false;
        design[4]=token;
        design[5]=std::to_string(count+1);
        entry["source"]=now;
        entry["hatched"]=false;
        return true;
    }
    inline bool roster(const Json& book){
        return book.is_array() && book.size()<=30 &&
            std::all_of(book.begin(),book.end(),valid);
    }
    inline int select(const Json& book,int now,int after=-1){
        if(!roster(book)) return -1;
        const int size=static_cast<int>(book.size());
        for(int j=1;j<=size;++j){
            const int i=(after+j)%size;
            if(!book[i].at("hatched").get<bool>() && now>=book[i].at("source").get<int>()) return i;
        }
        return -1;
    }
    inline bool inbound(float dot,float speed2,float range2,float radius){
        if(!(speed2>1.f) || dot>=0) return false;
        const float time=-dot/speed2;
        return time<=1.6f && range2+dot*time<radius*radius;
    }
    inline Json read(const fs::path& file){
        std::ifstream stream(file,std::ios::binary);
        if(!stream) return {};
        return Json::parse(stream,nullptr,false);
    }
    inline bool write(const fs::path& file,const Json& data){
        if(file.empty() || !roster(data)) return false;
        std::error_code error;
        fs::create_directories(file.parent_path(),error);
        if(error) return false;
        auto tmp=file;
        tmp+=".tmp";
        std::ofstream stream(tmp,std::ios::binary|std::ios::trunc);
        if(!stream) return false;
        stream<<data.dump();
        stream.close();
        if(!stream || read(tmp)!=data) return false;
        fs::rename(tmp,file,error);
        return !error;
    }
}
