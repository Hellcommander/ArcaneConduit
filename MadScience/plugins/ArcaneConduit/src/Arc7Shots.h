#pragma once
#include <vector>
#include <mutex>
#include <cstdint>

namespace ARC::Arc7 {
    // Never reenter the engine cast routine during missile initialization.
    inline std::mutex gate;

    inline thread_local std::uint32_t current{};
    struct Scope {
        std::uint32_t prior{current};
        explicit Scope(std::uint32_t id) { current=id; }
        ~Scope() { current=prior; }
    };
    // Each ticket belongs to the weapon that actually launched it.
    struct Ticket { std::uint32_t missile,weapon; };
    inline std::vector<Ticket> tickets[2];
    inline void Queue(bool left,std::uint32_t id,std::uint32_t gun=0) {
        std::scoped_lock guard(gate);
        if (tickets[left].size()<256) tickets[left].push_back({id,gun});
    }
    inline std::vector<Ticket> Take(bool left) {
        std::vector<Ticket> ids;
        std::scoped_lock guard(gate);
        ids.swap(tickets[left]);
        return ids;
    }
    inline void ClearPending() {
        std::scoped_lock guard(gate);
        for (auto& ids:tickets) ids.clear();
    }
}
