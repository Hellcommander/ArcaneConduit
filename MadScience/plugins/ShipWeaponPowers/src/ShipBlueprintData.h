#pragma once
#include <nlohmann/json.hpp>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string>

namespace SWP::Hull {
    using Json=nlohmann::json;
    using Word=std::uint32_t;
    inline bool number(const Json& v){
        return v.is_number_integer() && v>=0 && v<=UINT32_MAX;
    }
    inline bool words(const Json& v,size_t count){
        if(!v.is_array() || v.size()!=count) return false;
        for(const auto& w:v) if(!number(w)) return false;
        return true;
    }
    inline bool label(const std::string& s){
        return s.size()<=512 && s.find('\0')==std::string::npos;
    }
    inline bool link(const Json& ref){
        return ref.is_object() && label(ref.at("plugin").get<std::string>()) &&
            ref.at("plugin")!="" && number(ref.at("local")) && ref.at("local")<=0xffffff &&
            number(ref.at("type")) && ref.at("type")<=255;
    }
    inline bool valid(const Json& layout){
        try{
            if(layout.at("format")!=1 || !number(layout.at("next")) ||
                !number(layout.at("flags")) || layout.at("flags")>255 ||
                !label(layout.at("name").get<std::string>())) return false;
            if(!layout.at("guns").is_null() && !words(layout.at("guns"),3)) return false;
            const auto& blocks=layout.at("blocks");
            if(!blocks.is_array() || blocks.size()>4096) return false;
            for(const auto& b:blocks) if(!words(b,6)) return false;
            const auto& rows=layout.at("parts");
            if(!rows.is_array() || rows.empty() || rows.size()>4096) return false;
            size_t total=0;
            for(const auto& r:rows){
                if(!link(r.at("module")) || (!r.at("extra").is_null() && !link(r.at("extra")))) return false;
                const auto& state=r.at("state");
                if(!words(state,17)) return false;
                for(int i=0;i<6;++i)
                    if(!std::isfinite(std::bit_cast<float>(state[i].get<Word>()))) return false;
                const auto& paint=r.at("paint");
                if(!paint.is_object() || paint.size()>256 || (total+=paint.size())>65536) return false;
                for(const auto& [key,v]:paint.items()) if(!label(key) || !words(v,10)) return false;
            }
            return true;
        }catch(const Json::exception&){return false;}
    }
}
