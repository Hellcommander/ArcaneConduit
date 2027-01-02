#pragma once
#include <cstdint>
#include <cstring>

namespace ARC::WeaveBody
{
	// Starfield 1.16.244, RVA 232D0BA. The collision slot is local to
	// the physics system. Only the resolved ID carries a world generation.
	template<class T>
	inline T Field(const void* base, unsigned offset)
	{
		T value;
		std::memcpy(&value, static_cast<const unsigned char*>(base)+offset, sizeof(T));
		return value;
	}

	inline std::uint32_t Resolve(const void* collision, const void* world)
	{
		using U = std::uint32_t;
		constexpr U invalid = 0xffffffffu, mask = 0xffffffu;
		if (!collision || !world) return invalid;
		auto handle = Field<const void*>(collision, 0x20);
		auto system = handle ? Field<const void*>(handle, 0x20) : nullptr;
		if (!system || Field<const void*>(system, 0x28) != static_cast<const unsigned char*>(world)+0x18)
			return invalid;
		const U slot = Field<U>(collision, 0x28), count = Field<U>(system, 0x38);
		auto ids = Field<const void*>(system, 0x30);
		if (!ids || slot >= count || count > mask) return invalid;
		const U id = Field<U>(ids, slot*4), index = id & mask;
		auto bodies = Field<const void*>(world, 0x38);
		if (!bodies || index == mask || index >= Field<U>(world, 0x40)) return invalid;
		const auto offset = index*0xb0u;
		if (Field<U>(bodies, offset+0x50) != id || !(Field<U>(bodies, offset+0x54)&3u)) return invalid;
		return id;
	}
    // The system owns joint storage even after the world removes it from
    // simulation. Resolve through its own list, never a global body scan.
    inline unsigned Joint(const void* collision,const void* world,unsigned a,unsigned b) {
        constexpr unsigned invalid=0xffffffffu;
        if(a==b || a==invalid || b==invalid || Resolve(collision,world)!=a) return invalid;
        auto sys=Field<const void*>(Field<const void*>(collision,0x20),0x20);
        auto ids=Field<const void*>(sys,0x30);
        const unsigned n=Field<unsigned>(sys,0x38),slot=Field<unsigned>(collision,0x28);
        if(n<2 || n>64 || Field<unsigned>(sys,0x50)!=n-1) return invalid;
        if(!(slot && Field<unsigned>(ids,(slot-1)*4)==b) &&
           !(slot+1<n && Field<unsigned>(ids,(slot+1)*4)==b)) return invalid;
        auto array=Field<const void*>(world,0x38);
        unsigned index=b&0xffffffu;
        if(!array || index>=Field<unsigned>(world,0x40) ||
           Field<unsigned>(array,index*0xb0+0x50)!=b ||
           !(Field<unsigned>(array,index*0xb0+0x54)&2u)) return invalid;
        auto list=Field<const void*>(sys,0x48);
        auto manager=Field<const void*>(world,0x4b8);
        if(!manager || !list) return invalid;
        auto records=Field<const void*>(manager,8);
        unsigned count=Field<unsigned>(manager,0x10);
        if(!records || count>0x1000000u) return invalid;
        for(unsigned i=0;i<n-1;++i) {
            unsigned id=Field<unsigned>(list,i*4);
            if(id>=count) continue;
            unsigned off=id*0x48;
            if(Field<unsigned>(records,off+0x10)!=id || !(Field<unsigned short>(records,off+0x22)&4)) continue;
            auto x=Field<unsigned>(records,off),y=Field<unsigned>(records,off+4);
            if((x==a && y==b)||(x==b && y==a)) return id;
        }
        return invalid;
    }
}
