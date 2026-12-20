#pragma once
#include <memory>
#include "FieldContact.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
namespace ARC::Thornblight {
struct Tuning {
    float speed=1, power=1, size=1, cost=1;
    unsigned extra{};
    std::shared_ptr<SpellForms::FieldContact> contact;
    float duration=1, radius=1;
    bool split{},hide{},stampede{},hollow{};
    template<class Branch>
    static Tuning read(const Branch& root,bool bear) {
        Tuning t;
        const auto& s=root.missileModifiers;
        t.extra=std::min(3u,root.extraMissiles);
        if(s.speedMult>0)t.speed=std::clamp(s.speedMult,.25f,3.f);
        if(s.damageMult>0)t.power=std::clamp(s.damageMult,.25f,2.f);
        if(s.lifeScale>0)t.size=std::clamp(s.lifeScale,.5f,2.f);
        t.hollow=s.hollowBurstFrac>0;
        t.split=bear && root.splitQuills;
        t.hide=bear && root.barbedHide;
        t.stampede=bear && root.stampede;
        t.cost=1.f+.18f*t.extra+.10f*t.split+.12f*t.stampede+.1f*t.hollow+.25f*std::max(0.f,t.power-1);
        return t;
    }
    std::string tune(const std::string& raw) const {
        if(raw.empty())return {};
        auto doc=nlohmann::json::parse(raw);
        auto& opts=doc.at(2);
        if(opts.contains("record")){
            auto& r=opts.at("record");
            r[1]=std::clamp(int(std::lround(r[1].get<int>()*speed)),5,75);
            int n=r[5].get<int>();
            if(extra || split || hollow){
                if(r[4]=="") {
                    r[4]="Arc_Expl_Imported_d2_fx_qr_bramble";
                    r[8]=2;r[9]=8;
                }
                if(extra || split){
                    r[5]=std::min(4,n+int(extra)+int(split));
                    r[6]=std::min(90,std::max(30,r[6].get<int>())+int(extra)*10+(split?20:0));
                    if(r[7]=="" || split)r[7]="Arc_Proj_Imported_d2_fx_qr_quill_shard";
                }
            }
            if(r[4]!=""){
                r[8]=std::clamp(int(std::lround(r[8].get<int>()*size))+(hollow?2:0),1,8);
                r[9]=std::clamp(int(std::lround(r[9].get<int>()*power)),0,100);
            }
        }
        return doc.dump();
    }
};
}
