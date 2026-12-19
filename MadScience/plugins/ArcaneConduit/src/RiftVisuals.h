#pragma once
#include "RE/N/NiPoint.h"
#include <array>
#include <cstdint>
#include <mutex>

namespace ARC::RiftVisuals
{
    // Submit world positions only. Render frames can outlive the gameplay objects.
    enum class Kind { Intake, Outlet, Vortex, Tear, Pressure, Fracture, Collapse };
    struct Lens {
        RE::NiPoint3 center;
        float radius, age, remaining;
        Kind kind;
        RE::NiPoint3 normal;
    };
    struct Frame {
        std::array<Lens, 12> items{};
        std::uint32_t count{};
    };
    inline thread_local Frame pending{};
    inline Frame published{};
    inline std::mutex guard;

    inline void Begin() { pending.count = 0; }
    inline void Add(Kind kind, const RE::NiPoint3& center, float radius, float age, float remaining, RE::NiPoint3 normal = {})
    {
        if (pending.count < pending.items.size() && radius > 0.f && remaining > 0.f)
            pending.items[pending.count++] = {center, radius, age, remaining, kind, normal};
    }
    inline void Publish()
    {
        std::scoped_lock lock(guard);
        published = pending;
    }
    inline Frame Snapshot()
    {
        std::scoped_lock lock(guard);
        return published;
    }
}
