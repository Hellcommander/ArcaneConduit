#pragma once
#include <algorithm>
#include <cmath>
#include <string_view>

namespace ARC::Disaster {
    enum class Kind { Flood, Deluge, Quake, Slide, Fire, Tremor, Rock, Thunder, Shards, Jagged, Slick, Dust, Rod, Sheet };
    struct Pattern {
        Kind kind;
        const char* key;
        const char* mesh;
        int cost;
        float reach, seconds;
        bool Weather() const { return kind==Kind::Dust || kind==Kind::Rod || kind==Kind::Sheet; }
        int Repeats() const { return kind==Kind::Dust ? 2 : kind==Kind::Rod ? 3 : kind==Kind::Sheet ? 5 : 1; }
        bool Spokes() const { return kind==Kind::Shards || kind==Kind::Jagged || kind==Kind::Slick; }
        float Interval() const { return kind==Kind::Jagged ? .6f : kind==Kind::Shards ? 1.f : .36f; }
        bool Overhead() const { return kind==Kind::Rock || kind==Kind::Thunder; }
        bool Aimed() const { return Overhead() || kind==Kind::Rod || kind==Kind::Jagged || kind==Kind::Slick; }
        bool Ring() const { return kind==Kind::Deluge || kind==Kind::Quake; }
        bool Trail() const { return Spokes() || kind==Kind::Fire || kind==Kind::Tremor; }
    };
    inline constexpr Pattern patterns[]{
        {Kind::Flood,"FlashFlood","d2_fx_drd_floodwave",18,12.f,.88f},
        {Kind::Deluge,"Deluge","d2_fx_drd_wavecrest",24,10.f,1.68f},
        {Kind::Quake,"Earthquake","d2_fx_drd_quakeridge",24,9.f,1.2f},
        {Kind::Slide,"Landslide","d2_fx_drd_slideboulder",20,15.f,1.8f},
        {Kind::Fire,"Wildfire","d2_fx_drd_scorch",22,12.f,2.4f},
        {Kind::Tremor,"Tremor","d2_fx_drd_stonespike",16,9.f,1.2f},
        {Kind::Rock,"Rockfall","d2_fx_drd_boulder_fx",20,3.f,1.8f},
        {Kind::Thunder,"Thunderhead","d2_fx_brm_skybolt",26,6.f,5.2f},
        {Kind::Shards,"CrystalShards","d2_fx_em_shard",18,10.f,.56f},
        {Kind::Jagged,"JaggedEarth","d2_fx_em_spike",24,7.f,.48f},
        {Kind::Slick,"BlackIce","d2_fx_wm_iceslab",18,6.f,.72f},
        {Kind::Dust,"DiamondDust","d2_fx_wm_icicle",22,10.f,3.f},
        {Kind::Rod,"LightningRod","d2_fx_wm_lightningrod",26,18.f,6.f},
        {Kind::Sheet,"SheetLightning","d2_fx_wm_fulgurite",28,22.f,.96f}
    };
    inline const Pattern* Find(std::string_view key) {
        for (const auto& p:patterns) if (key==p.key) return &p;
        return nullptr;
    }

    // A discharge spends the weather charge, without drying the physical coat.
    struct WeatherMark {
        int soaked{};
        float wetTime{}, rimeTime{}, spentTime{};
        void AddWater(int n) { soaked=std::min(10,soaked+n); wetTime=5.f; }
        int Charge(float wet) const {
            const int ambient=spentTime>0 || !(wet>=.2f) ? 0 : int(std::min(1.f,wet)*10.f);
            return std::max(soaked,ambient);
        }
        int Spend(float wet) {
            const int n=Charge(wet);
            if (!n) return 0;
            soaked=0; wetTime=0; spentTime=5.f;
            return std::clamp(n/2,1,5);
        }
        bool Age(float dt) {
            if ((wetTime-=dt)<=0) soaked=0;
            rimeTime-=dt;
            spentTime-=dt;
            return soaked || rimeTime>0 || spentTime>0;
        }
    };

    // Distances are metres. Radius scales reach and fan density. Lifetime
    // scales travel time and the time a patch remains after the front passes.
    struct Plan {
        const Pattern* pattern{};
        float reach{}, travel{}, linger{}, elapsed{};
        int lanes{}, steps{}, tail{}, done{};
        float Life() const { return travel+linger; }
        int Total() const { return steps+tail; }
        float Fraction(int step) const { return std::clamp(float(step)/steps,0.f,1.f); }
        int Hits() const {
            if (pattern->kind==Kind::Thunder || pattern->kind==Kind::Rod || pattern->kind==Kind::Dust) return steps;
            return tail ? 1+int((linger+.0001f)/pattern->Interval()) : 1;
        }
        void Set(const Pattern& p,float size,float duration) {
            pattern=&p;
            reach=p.reach*size;
            travel=p.seconds*duration;
            linger=p.Trail() ? (p.kind==Kind::Fire ? 2.52f : p.kind==Kind::Jagged ? 4.2f : 2.f)*duration : 0.f;
            lanes=(p.Ring() || p.Spokes()) ? 8 : p.kind==Kind::Flood ? std::clamp(int(std::round(6*size)),4,9) :
                p.kind==Kind::Slide || p.kind==Kind::Fire ? std::clamp(int(std::round(3*size)),2,5) : 1;
            steps=p.kind==Kind::Thunder ? 1+int((travel-.04f)/.32f) :
                p.kind==Kind::Rock ? 1 : std::max(12,int(std::ceil(reach/.8f)));
            // Keep pulse boundaries exact even after a missed frame.
            tail=p.Spokes() ? int(std::ceil(linger/.1f-.0001f)) : linger>0 ? int(std::round(linger/.12f)) : 0;
            if (p.Weather()) {
                lanes=p.kind==Kind::Dust ? std::clamp(int(std::round(size*5)),3,7) : 1;
                steps=p.kind==Kind::Sheet ? 5 : int(travel/(p.kind==Kind::Rod ? .48f : .32f)+.0001f);
            }
            elapsed=0;
            done=0;
        }
        float Due(int n) const {
            if (pattern->kind==Kind::Sheet) return travel*(n-.75f)/5.f;
            if (pattern->kind==Kind::Rod) return n*.48f;
            if (pattern->kind==Kind::Dust) return n*.32f;
            if (pattern->kind==Kind::Thunder) return .04f+(n-1)*.32f;
            if (pattern->Spokes() && n>steps) return travel+std::min(linger,(n-steps)*.1f);
            return n<=steps ? travel*n/steps : travel+linger*(n-steps)/tail;
        }
        template<class F> bool Advance(float dt,F tick) {
            if (dt>0 && std::isfinite(dt)) elapsed=std::min(Life(),elapsed+dt);
            while (done<Total() && Due(done+1)<=elapsed+.00001f) tick(++done);
            return elapsed<Life();
        }
    };
}
