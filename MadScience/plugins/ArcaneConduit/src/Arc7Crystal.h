#pragma once
#include "../../FluidProbe/src/EmitQueue.h"
#include <array>
#include <cmath>
#include <optional>
#include <string_view>

namespace ARC::Arc7 {
    using Dust = FLP::Emit::Material;
    constexpr std::optional<Dust> Tint(std::string_view name) {
        auto has=[&](std::string_view key){
            return name.find(key)!=std::string_view::npos;
        };
        if(has("acid")||has("corro"))return Dust::Acid;
        if(has("cryo")||has("frost")||has("freeze")||has("ice")||has("hail"))return Dust::Ice;
        if(has("shock")||has("plasma")||has("lightning")||has("particle")||has("vortex")||has("emhealth"))return Dust::Plasma;
        if(has("fire")||has("incendiary")||has("solar")||has("burn"))return Dust::Ember;
        if(has("bleed")||has("blood"))return Dust::Blood;
        if(has("hydro")||has("water")||has("rain"))return Dust::Water;
        if(has("venom")||has("poison")||has("parasite"))return Dust::Slime;
        if(has("smoke")||has("fear")||has("oxygen")||has("baromancy")||has("wind"))return Dust::Mist;
        if(has("petrify")||has("earth"))return Dust::Sand;
        if(has("lava"))return Dust::Lava;
        if(has("glass"))return Dust::Glass;
        if(has("magnetite"))return Dust::Magnetite;
        if(has("mercury"))return Dust::Mercury;
        if(has("salt"))return Dust::Salt;
        if(has("bleach"))return Dust::Bleach;
        if(has("oil"))return Dust::Oil;
        if(has("volatile"))return Dust::Volatile;
        if(has("frag")||has("shrapnel")||has("impact"))return Dust::Metal;
        if(has("health")||has("calm"))return Dust::Gel;
        return {};
    }
    // Pull the released ends back to the fork shoes, then meet the next gem.
    inline float CordFraction(float age) {
        if(!(age>=0.f) || age>=.156f)return 1.f;
        auto ease=[](float x){return x*x*(3.f-2.f*x);};
        if(age<.038f)return 1.f-.83f*ease(age/.038f);
        if(age<.084f)return .17f;
        return .17f+.83f*ease((age-.084f)/.072f);
    }

    struct Crystal {
        unsigned core{unsigned(Dust::Alloy)};
        bool left{};
        std::array<unsigned,8> layers{};
        unsigned count{},step{};
        void Add(unsigned id) {
            if(count==layers.size())return;
            for(unsigned i=0;i<count;++i)if(layers[i]==id)return;
            layers[count++]=id;
        }
        // Sample both strings from the nock out. Even samples follow the
        // bomb, odd samples weave in the hand's compiled spell materials.
        // The trail has a separate cursor. Water (id zero) is a valid layer.
        template<class Emit>
        void Release(Emit emit) const {
            const float hand=left?-1.f:1.f;
            const float pulse=core==unsigned(Dust::Plasma)?3.f:core==unsigned(Dust::Ice)?1.f:2.f;
            for(unsigned arm=0;arm<2;++arm){
                const float side=arm?-1.f:1.f;
                for(unsigned i=0;i<8;++i){
                    const float t=(float(i)+.5f)/8.f;
                    unsigned mat=count && i%2 ? layers[(i/2+arm*4)%count] : core;
                    float curl=std::sin(t*3.14159265f*pulse);
                    float bend=hand*side*curl;
                    emit(arm,t,bend,mat,.65f+Spread()*(1.f-t),.038f+.042f*(1.f-t));
                }
            }
        }
        unsigned Accent(){return count?layers[step++%count]:core;}
        float Spin(float age,float delay)const{
            float rate=core==unsigned(Dust::Plasma)?81.f:core==unsigned(Dust::Ice)?19.f:37.f;
            return (left?-1.f:1.f)*(rate*age+6.f*age/delay);
        }
        float Spread()const{
            return core==unsigned(Dust::Metal)?1.4f:core==unsigned(Dust::Mist)?.28f:.57f;
        }
    };
}
