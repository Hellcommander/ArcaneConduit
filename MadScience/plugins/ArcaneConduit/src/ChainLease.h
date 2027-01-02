#pragma once
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <cstdint>

namespace ARC::ChainDynamics {
// Script callbacks only publish form IDs. All world access stays on the game thread.
struct Lease {
    static constexpr unsigned count=6;
    unsigned base{},cell{},owner{},form{};
    std::array<std::atomic<unsigned>,count> refs{};
    std::array<unsigned,count> ids{};
    std::array<unsigned,count> tickets{};
    std::array<float,count> missing{};
    unsigned requested{},peak{};
    float age{};
    bool logged{};
    Lease(){ids.fill(0xffffffffu);}
};
struct Registry {
    std::mutex lock;
    // Feed groups cannot displace the sixteen original chain groups.
    static constexpr unsigned capacity=16;
    std::array<std::weak_ptr<Lease>,2*capacity> slots;
    unsigned next=1;
    std::shared_ptr<Lease> acquire(unsigned cell,unsigned caster,unsigned form,bool feed=false) {
        std::scoped_lock guard(lock);
        for(unsigned i=0;i<capacity;++i) {
            auto& slot=slots[i+(feed?capacity:0)];
            if(!slot.expired()) continue;
            if(next>0x7ffffff0u) return {};
            auto p=std::make_shared<Lease>();
            p->base=next;
            for(auto& ticket:p->tickets) ticket=next++;
            p->cell=cell;p->owner=caster;p->form=form;
            slot=p;
            return p;
        }
        return {};
    }
    bool current(const std::shared_ptr<Lease>& group) {
        std::scoped_lock guard(lock);
        for(auto& slot:slots) if(slot.lock()==group) return true;
        return false;
    }
    // Invalidate just one failed placement. Its old script will delete its
    // own reference. A delayed callback cannot reclaim the replacement.
    bool renew(const std::shared_ptr<Lease>& group,unsigned k) {
        std::scoped_lock guard(lock);
        if(!group || k>=Lease::count || next>0x7ffffff0u) return false;
        for(auto& slot:slots) if(slot.lock()==group) {
            group->tickets[k]=next++;
            group->refs[k].store(0);
            group->ids[k]=0xffffffffu;
            group->missing[k]=0;
            return true;
        }
        return false;
    }
    bool alive(unsigned ticket,unsigned ref,unsigned form) {
        std::scoped_lock guard(lock);
        for(auto& slot:slots) if(auto p=slot.lock()) {
            unsigned i=0;
            while(i<Lease::count && p->tickets[i]!=ticket) ++i;
            if(i>=Lease::count) continue;
            if(!ref) return !p->refs[i].load();
            if(form!=p->form) return false;
            unsigned empty=0;
            return p->refs[i].compare_exchange_strong(empty,ref) || empty==ref;
        }
        return false;
    }
    void clear(){
        std::scoped_lock guard(lock);
        for(auto& slot:slots) slot.reset();
    }
};
inline Registry registry;
}
