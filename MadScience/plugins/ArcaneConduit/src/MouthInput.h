#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>

namespace RE { class Actor; }
namespace ARC::Mouth {
    enum class Mode { Tap, Charge, Place, Channel };
    enum class Action { None, Aim, Fire, Cancel };
    template<class Debit>
    bool sustain(float available,float cost,Debit debit){
        if(!std::isfinite(available) || !std::isfinite(cost) || cost<0.f || cost>available) return false;
        return cost==0.f || debit(cost);
    }
    struct Pull {
        std::uint32_t body{},ship{};
        std::size_t bank{};
        Mode mode{};
        float age{};
        bool active{};

        Action start(std::uint32_t actor,std::uint32_t vessel,std::size_t grid,Mode kind) {
            *this={actor,vessel,grid,kind,0,kind!=Mode::Tap};
            if(kind==Mode::Place) return Action::Aim;
            return kind==Mode::Charge ? Action::None : Action::Fire;
        }
        Action update(std::uint32_t actor,std::uint32_t vessel,std::size_t grid,bool down,float dt,float timeout){
            if(!active) return Action::None;
            age+=std::clamp(dt,0.f,.25f);
            if(actor!=body || vessel!=ship || bank!=grid || (mode==Mode::Place && age>timeout)){
                active=false;
                return Action::Cancel;
            }
            if(down) return mode==Mode::Place ? Action::Aim : Action::None;
            active=false;
            return mode==Mode::Channel ? Action::None : Action::Fire;
        }
        float power(float full,float minimum) const {
            if(mode!=Mode::Charge) return 1.f;
            const float low=std::clamp(minimum,0.f,1.f);
            return low+(1.f-low)*std::clamp(age/std::max(.001f,full),0.f,1.f);
        }
    };
    bool Ship(RE::Actor* actor);
    void Refund(RE::Actor* actor,float amount);
    bool Held(std::uint32_t actor,bool ordinary);
    float Power();
}
