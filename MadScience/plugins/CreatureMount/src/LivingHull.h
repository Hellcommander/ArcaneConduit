#pragma once
#include <cstdint>
#include "RE/N/NiPoint.h"
namespace RE { class Actor; class TESObjectREFR; }
namespace CMT::Living
{
    void Track(RE::Actor*, RE::TESObjectREFR*, bool);
    void Release(RE::Actor*);
    void Fire(std::uint32_t);
    void KittenSeat(RE::Actor*, RE::NiPoint3&);
    void Pulse(RE::Actor*, int);
    bool Bound(RE::Actor*);
    void Tick(float seconds);
    void Reset();
}
