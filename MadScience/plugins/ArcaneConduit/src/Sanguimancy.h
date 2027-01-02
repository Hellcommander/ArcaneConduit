#pragma once
#include <array>
#include <algorithm>

namespace ARC::Sanguimancy {
    struct History {
        float hp{}, hits[5]{};
        int next{};
        void Sample(float current) {
            if (current<hp) {
                hits[next]=std::min(150.f,hp-current);
                next=(next+1)%5;
            }
            hp=current;
        }
        float Revenge() const {
            float sum=0;
            for (float x:hits) sum+=x;
            return 2.f*sum;
        }
    };
    struct Vessel {
        int pressure{}, bleed{}, cursor{};
        float remaining{}, exposure{}, pulse{}, recoil{};
        int beats{};
        std::array<float,5> recent{};
        struct Hit { int prior, spent; float burst; };
        Hit Strike(float power,int wounds,bool dump,int gain=1) {
            const int prior=pressure;
            remaining=8.f;
            if (dump) {
                const int spent=bleed;
                *this={};
                pressure=1;
                remaining=8.f;
                return {prior,spent,0};
            }
            recent[cursor]=std::clamp(power,0.f,150.f);
            cursor=(cursor+1)%5;
            bleed=std::min(100,bleed+wounds);
            pressure+=std::clamp(gain,1,3);
            if (pressure<15) return {prior,0,0};
            float sum=0;
            for (float x:recent) sum+=x;
            const int spent=bleed;
            *this={};
            return {prior,spent,sum};
        }
    };
}
