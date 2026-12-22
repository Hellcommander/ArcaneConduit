#pragma once
#include <algorithm>
#include <cmath>
#include <climits>

namespace SWP::Animal
{
    struct Progression {
        int cycles, cap;
        float xpMultiplier;
    };
    inline Progression progression(float unity,int base=20,int levels=2,float bonus=.10f){
        const int cycles=std::isfinite(unity) ? static_cast<int>(std::clamp(unity,0.f,10.f)) : 0;
        const int extra=cycles*std::clamp(levels,0,10);
        const float rate=std::isfinite(bonus) ? std::clamp(bonus,0.f,1.f) : 0.f;
        return {cycles, (base>0 ? std::min(base,INT_MAX-extra) : 20)+extra, 1.f+cycles*rate};
    }
    // Transient odometer. Save only XP already credited to the ship.
    struct Exploration {
        unsigned body{};
        float x{},y{},elapsed{},metres{};
        float sample(unsigned id,float px,float py,float dt){
            if(!id || !std::isfinite(px) || !std::isfinite(py) || !(dt>0) || dt>.5f){
                *this={};
                return 0;
            }
            if(body!=id){
                *this={id,px,py};
                return 0;
            }
            elapsed+=dt;
            if(elapsed<.25f) return 0;
            const float distance=std::hypot(px-x,py-y);
            x=px;
            y=py;
            // Ignore hover jitter, vertical movement and discontinuous travel.
            if(distance>=.5f && distance<=90.f*elapsed) metres+=distance;
            elapsed=0;
            const float xp=std::floor(metres/25.f);
            metres-=xp*25.f;
            return xp;
        }
    };
    constexpr float mouthXp=4.f, impactXp=2.f;
    constexpr char essenceName[]="Arc_DAV_LivingShipEssence";
    constexpr float essenceMax=1000.f;
    struct Conversion {
        float essence{},power{},effort{};
    };
    inline Conversion convert(float current,float power,float stamina){
        if(!std::isfinite(current)||!std::isfinite(power)||!std::isfinite(stamina)) return {};
        const float fraction=std::clamp(std::min({(essenceMax-current)/30.f,
            (power-20.f)/6.f,(stamina-.20f)/.015f}),0.f,1.f);
        if(fraction<.0001f) return {};
        return {30.f*fraction,6.f*fraction,.015f*fraction};
    }
    enum class CastResult { insufficient, refused, fired };
    template<class Pay,class Fire,class Refund>
    CastResult cast(float available,float cost,Pay pay,Fire fire,Refund refund){
        if(!std::isfinite(cost) || !std::isfinite(available) || cost<0 || cost>available ||
            (cost>0 && !pay(cost))) return CastResult::insufficient;
        if(fire()) return CastResult::fired;
        if(cost>0) refund(cost);
        return CastResult::refused;
    }
    struct Vitals
	{
        float conversionTime{};
        bool conversionDue(float dt){
            if(!(dt>0) || !std::isfinite(dt)) return false;
            // Leave room between draws for the weapon battery's 750 ms regen delay.
            conversionTime+=dt;
            if(conversionTime<1.5f) return false;
            conversionTime=std::fmod(conversionTime,1.5f);
            return true;
        }
		float hunger{0.20f}, stamina{1.0f}, flinch{};
		void Feed(float amount)
		{
			hunger = std::clamp(hunger - amount, 0.0f, 1.0f);
			stamina = std::clamp(stamina + 0.5f * amount, 0.0f, 1.0f);
		}
		void Hit(float loss) { flinch = std::max(flinch, std::clamp(loss * 9.0f, 0.0f, 1.0f)); }
		void Tick(float dt, bool exerting)
		{
			hunger = std::min(1.0f, hunger + dt * (exerting ? 0.002f : 0.00055f));
			stamina = std::clamp(stamina + dt * (exerting ? -0.027f : 0.025f - hunger * 0.018f), 0.0f, 1.0f);
			flinch = std::max(0.0f, flinch - dt * 1.8f);
		}
		const char* Mood(float hull, float instability, bool feeding, bool tracking) const
		{
			if (flinch > 0.12f || hull < 0.3f) return "Hurt";
			if (feeding) return "Feeding";
			if (instability > 0.8f) return "Agitated";
			if (stamina < 0.2f) return "Exhausted";
			if (hunger > 0.75f) return "Hungry";
			return tracking ? "Alert" : "Calm";
		}
	};
}
