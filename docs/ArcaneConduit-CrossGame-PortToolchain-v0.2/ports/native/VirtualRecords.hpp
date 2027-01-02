// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
namespace ACport {
// The handle is a session-only registry token. It is never assigned into a
// Bethesda FormID or TweakDBID slot. Persistence stores stable keys instead.
class VirtualRecords {
public:
    struct Record {std::uint64_t handle;std::string key,definition;std::size_t refs=0;bool persistent=false;};
private:
    mutable std::mutex lock;
    std::map<std::string,Record> records;
    std::map<std::uint64_t,std::string> handles;
    std::uint64_t next=1;
public:
    std::uint64_t Acquire(std::string key,std::string definition,bool persistent=false) {
        if(key.empty()||key.size()>1024||definition.empty()||definition.size()>1048576)return 0;
        std::lock_guard guard(lock);
        auto it=records.find(key);
        if(it!=records.end()){
            if(it->second.definition!=definition||it->second.refs==std::numeric_limits<std::size_t>::max())return 0;
            ++it->second.refs;it->second.persistent|=persistent;return it->second.handle;
        }
        if(next==std::numeric_limits<std::uint64_t>::max())return 0;
        auto h=next++;
        records.emplace(key,Record{h,key,std::move(definition),1,persistent});
        handles.emplace(h,std::move(key));return h;
    }
    bool Release(std::uint64_t h){
        std::lock_guard guard(lock);auto p=handles.find(h);if(p==handles.end())return false;
        auto it=records.find(p->second);if(!it->second.refs)return false;
        if(--it->second.refs==0&&!it->second.persistent){records.erase(it);handles.erase(p);}
        return true;
    }
    std::optional<Record> Lookup(std::uint64_t h) const {
        std::lock_guard guard(lock);auto p=handles.find(h);if(p==handles.end())return {};
        return records.at(p->second);
    }
    std::vector<Record> Persistent() const {
        std::lock_guard guard(lock);std::vector<Record> out;
        for(auto& [key,r]:records)if(r.persistent)out.push_back({0,key,r.definition,0,true});
        return out;
    }
    // Validate completely before mutating; stale handles are never reused.
    bool Restore(const std::vector<Record>& saved){
        std::lock_guard guard(lock);
        // A save transition may not invalidate outstanding leases.
        for(auto& [key,r]:records)if(r.refs)return false;
        std::map<std::string,Record> replacement;std::map<std::uint64_t,std::string> newHandles;
        auto counter=next;
        for(auto& r:saved){
            if(r.key.empty()||r.key.size()>1024||r.definition.empty()||r.definition.size()>1048576||!r.persistent||
                counter==std::numeric_limits<std::uint64_t>::max())return false;
            if(!replacement.emplace(r.key,Record{counter,r.key,r.definition,0,true}).second)return false;
            newHandles.emplace(counter++,r.key);
        }
        records.swap(replacement);handles.swap(newHandles);next=counter;return true;
    }
    std::size_t Size() const {std::lock_guard guard(lock);return records.size();}
};
}
