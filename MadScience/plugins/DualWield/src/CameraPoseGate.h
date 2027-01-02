#pragma once
#include <atomic>
#include <cstdint>
namespace CameraPose {
    // Do not block a camera worker or hold this across a predecessor call.
    // A mod can replace either call after DataLoaded, or bypass both.
    class Gate {
        std::atomic_flag busy = ATOMIC_FLAG_INIT;
        std::uint64_t lastCamera{};
    public:
        template<class Fn>
        bool submit(bool camera, std::uint64_t now, Fn apply) {
            if (busy.test_and_set(std::memory_order_acquire)) return false;
            struct Release {
                std::atomic_flag& flag;
                ~Release() { flag.clear(std::memory_order_release); }
            } release{busy};
            if (camera) lastCamera = now;
            else if (lastCamera && (now <= lastCamera || now-lastCamera < 250)) return false;
            apply();
            return true;
        }
    };
}
