#pragma once
#include <zlib.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

// Pure file work. Snapshot TESFile names and load indexes on the game thread.
namespace CreatureDB {
struct File { std::string name; std::uint32_t prefix,mask; };
struct Row { std::string id,origin; std::vector<std::string> attacks; };
using Rows=std::map<std::uint32_t,Row>;
inline std::uint32_t U32(const char* p){ std::uint32_t n; std::memcpy(&n,p,4); return n; }
inline bool Read(const std::filesystem::path& path,const File& file,const std::vector<File>& files,Rows& rows){
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in) return false;
    const auto end=static_cast<std::int64_t>(in.tellg());
    in.seekg(0);
    std::vector<const File*> masters;
    std::vector<char> raw,expanded;
    std::int64_t at=0;
    while(at<end){
        char h[24];
        if(!in.read(h,24)) return false;
        const std::string_view tag(h,4);
        const auto size=U32(h+4);
        at+=24;
        if(tag=="GRUP"){
            if(size<24 || size-24>end-at) return false;
            const std::string_view type(h+8,4);
            if(type!="RACE" && type!="NPC_"){ at+=size-24; in.seekg(at); }
            continue;
        }
        if(size>end-at) return false;
        at+=size;
        if(tag!="TES4" && tag!="RACE" && tag!="NPC_"){in.seekg(at);continue;}
        if(size>32u*1024*1024) return false;
        raw.resize(size);
        if(size && !in.read(raw.data(),size)) return false;
        const char* p=raw.data();
        std::size_t len=size;
        const auto flags=U32(h+8);
        if(flags&0x40000u){
            if(size<5 || U32(p)>32u*1024*1024) return false;
            uLongf out=U32(p);
            expanded.resize(out);
            if(uncompress(reinterpret_cast<Bytef*>(expanded.data()),&out,reinterpret_cast<const Bytef*>(p+4),size-4)!=Z_OK || out!=expanded.size()) return false;
            p=expanded.data(); len=out;
        }
        Row row;
        for(std::size_t i=0;i+6<=len;){
            auto kind=std::string_view(p+i,4);
            std::size_t n=static_cast<unsigned char>(p[i+4])+256u*static_cast<unsigned char>(p[i+5]);
            i+=6;
            if(kind=="XXXX"){
                if(i+10>len || n!=4) return false;
                n=U32(p+i);kind=std::string_view(p+i+4,4);i+=10;
            }
            if(n>len-i) return false;
            std::string_view part(p+i,n); i+=n;
            part=part.substr(0,part.find('\0'));
            if(tag=="TES4" && kind=="MAST"){
                const auto found=std::find_if(files.begin(),files.end(),[&](auto& f){
                    return f.name.size()==part.size() && !_strnicmp(f.name.c_str(),part.data(),part.size());
                });
                masters.push_back(found==files.end()?nullptr:&*found);
            } else if(kind=="EDID") row.id=part;
            else if(kind=="ATKE" && part.starts_with("MeleeAttack") && part.size()<96 &&
                    part.find("Miss")==part.npos && part.find("Bash")==part.npos && part.find("Finisher")==part.npos &&
                    part.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==part.npos &&
                    std::find(row.attacks.begin(),row.attacks.end(),part)==row.attacks.end()) row.attacks.emplace_back(part);
        }
        if(tag=="TES4") continue;
        const auto id=U32(h+12),index=id>>24;
        const auto* owner=index<masters.size()?masters[index]:&file;
        if(!owner) continue;
        const auto key=owner->prefix|(id&owner->mask);
        if((flags&32) || row.attacks.empty() || row.id=="HumanRace" || row.id=="ChildRace" ||
            row.id=="HumanCrowdRace" || row.id=="CCT_DummyRace" || row.id.ends_with("_DEBUG")) rows.erase(key);
        else {
            row.origin=owner->name+"#"+std::to_string(id&owner->mask);
            rows[key]=std::move(row);
        }
    }
    return end>=24;
}
}