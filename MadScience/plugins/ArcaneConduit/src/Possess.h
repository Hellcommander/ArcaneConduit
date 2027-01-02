#pragma once
#include <atomic>
#include <array>
#include <string>
#include <cmath>
#include <cstdint>
#include <string_view>
namespace ARC::Possess {
    // Only the controller thread reads this. The game tick owns the timer.
    inline std::atomic<std::uint32_t> actor{};
    inline float left{};
    inline void Assign(std::array<unsigned,8>& slots,unsigned slot,unsigned choice,unsigned count){
        if(slot>=slots.size() || choice>count) return;
        if(choice<count) for(auto& previous:slots)
            if(previous==choice){ previous=slots[slot];break; }
        slots[slot]=choice;
    }
    // Papyrus confirms exclusive controls before the game thread consumes input.
    inline std::atomic<std::uint32_t> pilot{}, rejected{}, power{}, target{};
    inline std::atomic_bool firstPerson{};
    inline void ClearInput(){ pilot=0; power=0; target=0; rejected=0; }
    inline std::string_view AttackPrefix(std::string_view event){
        if (event.starts_with("MeleeAttackPower")) return "MeleeAttackPower";
        if (event.starts_with("MeleeAttack")) return "MeleeAttack";
        return {};
    }
    // Game thread only. Keep coordinates, never a pointer into a retiring VM actor.
    struct Exit {
        std::uint32_t body{}, cell{};
        float x{}, y{}, z{}, wait{};
        void Track(std::uint32_t id, std::uint32_t here, float a, float b, float c) {
            if (id && here && std::isfinite(a) && std::isfinite(b) && std::isfinite(c))
                *this = {id,here,a,b,c,0};
        }
        bool Ready(std::uint32_t here, bool occupied, float dt) {
            if (!body) return false;
            if (here!=cell || !std::isfinite(dt) || dt<0) { *this={}; return false; }
            if (occupied && (wait+=dt)<1.25f) return false;
            body=0; // one attempt only, even if placement fails
            return !occupied;
        }
    };
    inline Exit anchor{}, pending{};
    inline void End(){ actor.store(0); ClearInput(); left=0; anchor={}; }
    inline void Retire(std::uint32_t id){
        if (id && id==actor.load() && id==anchor.body) { pending=anchor; End(); }
    }
    inline void Reset(){ End(); pending={}; }
    inline bool Xeno(std::string_view id){
        if(!id.starts_with("aaXM_XenoSlotREF")) return false;
        id.remove_prefix(std::string_view("aaXM_XenoSlotREF").size());
        return id.size()==3 && id>="001" && id<="400" && id.find_first_not_of("0123456789")==id.npos;
    }
    inline bool Eligible(bool ownSummon,bool kitten,bool teammate,std::string_view id){
        return ownSummon || kitten || (teammate && Xeno(id));
    }
    inline float Duration(unsigned rank,float scale){return (40.f+10.f*(rank?rank:1))*scale;}
    inline void Tick(float dt,bool valid){
        if(!valid || !(dt>=0.f) || (left-=dt)<=0.f) End();
    }
}
namespace RE { class Actor; class SpellItem; }
namespace ARC::FluxRuntime { std::string EditPossessBar(int,int,int); bool PossessCompanion(RE::Actor*,RE::SpellItem*); }
