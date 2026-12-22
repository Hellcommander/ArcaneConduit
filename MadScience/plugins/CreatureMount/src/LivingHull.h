#pragma once
#include <cstdint>
#include <string>
#include <array>
#include <vector>
#include "RE/N/NiPoint.h"
namespace RE { class Actor; class TESObjectREFR; }
namespace CMT::Living
{
    std::string AnimationSamples(std::uint32_t ship);
    struct TailFrame {
        std::array<RE::NiPoint3,23> centers{};
        int count{};
        bool airborne{};
    };
    bool WhaleStroke(std::uint32_t ship,RE::NiPoint3& left,RE::NiPoint3& right);
    TailFrame ShipTail(std::uint32_t ship);
    std::vector<float> TailPose(RE::Actor* actor);
    struct Feedback {
        int joints{};
        bool kitten{}, tracking{};
        float bank{}, speed{};
        float tailMetres{};
        int tailSections{};
        bool tailContact{};
    };
    Feedback Stimulate(std::uint32_t ship, std::uint32_t target, float stamina, float hit, float pulse, float left, float right, float feeding);
    void Track(RE::Actor*, RE::TESObjectREFR*, bool);
    void Release(RE::Actor*);
    // Returns zero for ships without an articulated Leviathan body.
    int SetSpineLevel(std::uint32_t ship, int level);
    void Fire(std::uint32_t);
    void KittenSeat(RE::Actor*, RE::NiPoint3&);
    void Pulse(RE::Actor*, int);
    bool Bound(RE::Actor*);
    bool SurfaceMotion(RE::Actor*, RE::TESObjectREFR*,bool helm,bool chase);
    void InstallSurfaceCamera();
    bool CastMouth(float dt,bool pressed,bool down);
    std::uint32_t VesselFor(std::uint32_t actor);
    std::uint32_t SurfacePilotBody(std::uint32_t ship);
    void Tick(float seconds);
    void Reset();
}
