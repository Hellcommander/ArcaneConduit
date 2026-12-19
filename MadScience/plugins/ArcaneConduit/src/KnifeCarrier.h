#pragma once
#include <array>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>
#include <nlohmann/json.hpp>

namespace ARC::KnifeCarrier {
    inline constexpr std::array<std::string_view,6> models{
        "skewer","arborondagger","barrowknife","combatknife","painblade","tanto"};
    inline constexpr int firstMod = static_cast<int>(models.size())+1;

    inline std::string Normalize(std::string path) {
        for (auto& c:path) c=c=='\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (path.starts_with("meshes/")) path.erase(0,7);
        return path;
    }
    inline bool ModKey(std::string_view key) {
        return key.size()==28 && key.starts_with("mod_") &&
            key.find_first_not_of("0123456789abcdef",4)==std::string_view::npos;
    }
    struct Pattern { std::string key,label; };
    struct Registry {
        std::vector<Pattern> mods;
        std::unordered_map<std::string,int> paths,keys;
        explicit Registry(std::istream& input) {
            const auto rows=nlohmann::json::parse(input,nullptr,false);
            if (!rows.is_array()) return;
            for (const auto& row:rows) {
                if (!row.is_object() || !row.contains("weapon") || !row.at("weapon").is_string() ||
                    !row.contains("path") || !row.at("path").is_string() ||
                    !row.contains("label") || !row.at("label").is_string()) continue;
                auto key=row.at("weapon").get<std::string>();
                auto label=row.at("label").get<std::string>();
                auto path=Normalize(row.at("path").get<std::string>());
                if (!ModKey(key) || label.empty() || !path.ends_with(".nif") ||
                    paths.contains(path) || keys.contains(key)) continue;
                const int index=firstMod+static_cast<int>(mods.size());
                paths.emplace(path,index);
                keys.emplace(key,index);
                mods.push_back({key,label});
            }
        }
    };
    inline const Registry& Registered() {
        static const Registry registry=[] {
            std::ifstream input("Data/SFSE/Plugins/ArcaneConduit/knife_patterns.json");
            return Registry(input);
        }();
        return registry;
    }
    inline int Index(std::string_view key) {
        for (int i=0; i<firstMod-1; ++i)
            if (models[i]==key) return i+1;
        if (!ModKey(key)) return 0;
        const auto& keys=Registered().keys;
        auto it=keys.find(std::string(key));
        return it==keys.end()?0:it->second;
    }
    inline std::string Key(int index) {
        if (index<1) return {};
        if (index<firstMod) return std::string(models[index-1]);
        const auto& mods=Registered().mods;
        auto n=static_cast<std::size_t>(index-firstMod);
        return n<mods.size()?mods[n].key:std::string{};
    }
    inline int ModelIndex(std::string path) {
        path=Normalize(std::move(path));
        if (!path.ends_with(".nif")) return 0;
        const auto& paths=Registered().paths;
        if (auto it=paths.find(path); it!=paths.end()) return it->second;
        for (int i=1; i<firstMod-1; ++i) {
            const std::string name(models[i]);
            if (path=="weapons/"+name+"/"+name+".nif") return i+1;
        }
        return 0;
    }
    struct Inventory {
        unsigned mask=2u;
        std::vector<int> mods;
        void Add(int index) {
            if (index<=0) return;
            if (index<firstMod) mask|=1u<<index;
            else if (std::ranges::find(mods,index)==mods.end()) mods.push_back(index);
        }
    };
    inline int Resolve(int choice, unsigned mask) {
        return choice>0 && choice<firstMod && (mask & (1u<<choice)) ? choice : 1;
    }
    inline int Resolve(int choice, const Inventory& owned) {
        if (choice<firstMod) return Resolve(choice,owned.mask);
        return std::ranges::find(owned.mods,choice)!=owned.mods.end()?choice:1;
    }
}
