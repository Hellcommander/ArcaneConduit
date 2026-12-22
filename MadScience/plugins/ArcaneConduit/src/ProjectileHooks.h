#pragma once
#include <atomic>
#include "Util/PrimaryVtable.h"

// Shared slot contract for the two projectile consumers in MadScience.
// Check the engine's call sites, not the callee prologues. A previous plugin
// can legitimately replace an entry with its own executable trampoline.
namespace ARC::ProjectileHooks {
    constexpr std::size_t grenade=0x131, update=0x13A, impacts=0x13B, init=0x155;
    inline bool dispatch(std::uintptr_t rva,std::size_t index) {
        auto* p=reinterpret_cast<const unsigned char*>(::GetModuleHandleW(nullptr))+rva;
        if (!SFCF::PrimaryVtable::detail::Readable(p,6) || p[0]!=0xff || p[1]!=0x90) return false;
        std::uint32_t offset{};
        std::memcpy(&offset,p+2,sizeof(offset));
        return offset==index*sizeof(void*);
    }
    inline bool supported() {
        static const bool ok=dispatch(0x1b3f357,update) && dispatch(0x1b3f582,impacts) && dispatch(0x1b3da40,init);
        return ok;
    }
    inline bool executable(std::uintptr_t address) {
        MEMORY_BASIC_INFORMATION page{};
        return address && ::VirtualQuery(reinterpret_cast<void*>(address),&page,sizeof(page)) &&
            page.State==MEM_COMMIT && !(page.Protect & PAGE_GUARD) &&
            (page.Protect & (PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY));
    }
    // A call site can already point to a plugin or its near relay. Retain
    // that exact entry instead of following it through to the game.
    inline std::uintptr_t predecessor(std::uintptr_t site, bool indirect=false) {
        auto* p=reinterpret_cast<const unsigned char*>(site);
        if (!SFCF::PrimaryVtable::detail::Readable(p,indirect?6:5)) return 0;
        std::int32_t displacement{};
        std::uintptr_t next{};
        if (indirect) {
            if (p[0]!=0xff || p[1]!=0x15) return 0;
            std::memcpy(&displacement,p+2,4);
            auto* cell=reinterpret_cast<const void*>(site+6+displacement);
            if (!SFCF::PrimaryVtable::detail::Readable(cell,sizeof(next))) return 0;
            std::memcpy(&next,cell,sizeof(next));
        } else {
            if (p[0]!=0xe8) return 0;
            std::memcpy(&displacement,p+1,4);
            next=site+5+displacement;
        }
        return next!=site && executable(next) ? next : 0;
    }
    // Publish the actual predecessor before installing. If a different owner
    // wins the slot during registration, retry against its new head.
    template<class F>
    bool chain(std::uintptr_t& slot,F hook,F& previous) {
        if (previous) return true; // another wrapper may already call ours
        const auto ours=reinterpret_cast<std::uintptr_t>(hook);
        std::atomic_ref<std::uintptr_t> head(slot);
        DWORD old{};
        if (!::VirtualProtect(&slot,sizeof(slot),PAGE_READWRITE,&old)) return false;
        auto next=head.load();
        while (next!=ours && executable(next)) {
            previous=reinterpret_cast<F>(next);
            if (head.compare_exchange_strong(next,ours)) break;
            previous=nullptr;
        }
        DWORD unused{};
        ::VirtualProtect(&slot,sizeof(slot),old,&unused);
        return previous!=nullptr;
    }
    template<class F>
    bool install(std::uintptr_t table,std::size_t index,F hook,F& previous) {
        if (!table || !supported()) return false;
        auto* entry=reinterpret_cast<std::uintptr_t*>(table)+index;
        return SFCF::PrimaryVtable::detail::Readable(entry,sizeof(*entry)) &&
            chain(*entry,hook,previous);
    }
}
