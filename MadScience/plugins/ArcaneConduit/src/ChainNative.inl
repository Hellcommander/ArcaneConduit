// Starfield 1.16.244. Only called inside an engine world update, never
// from a Papyrus callback or from the game-thread line integrator.
namespace ARC::ChainDynamics::Native {
namespace {
using WeaveBody::Field;
using Byte=unsigned char;
struct Info {
    void* data;
    unsigned a,b;
    unsigned short flags{};
    Byte pad[6]{};
    void* properties{};
    unsigned id{none},group{none};
};
static_assert(sizeof(Info)==0x28 && offsetof(Info,properties)==0x18);
using Bodies=void(*)(void*,const unsigned*,int,unsigned);
using Drain=void(*)(void*);
Bodies removeBodies{},destroyBodies{};
Drain drain{};
std::atomic<bool> enabled{},used{};
std::recursive_mutex gate;
Table table;
unsigned creates{},drops{};
struct Backend {
    Byte* world;
    Byte* iface() const {return world+0x18;}
    const Byte* body(unsigned id) const {
        unsigned slot=id&0xffffffu;
        auto* all=Field<const Byte*>(world,0x38);
        if(!all || slot==0xffffffu || slot>=Field<unsigned>(world,0x40)) return nullptr;
        auto* b=all+slot*0xb0u;
        return Field<unsigned>(b,0x50)==id && (Field<unsigned>(b,0x54)&2u) &&
               Field<Byte>(b,0x88) ? b:nullptr;
    }
    bool ready(Pair p) const {
        auto* a=body(p.a);auto* b=body(p.b);
        if(!a || !b || Field<unsigned>(a,0x80)==Field<unsigned>(b,0x80)) return false;
        float d2=0;
        for(unsigned i=0x30;i<=0x38;i+=4) {
            float d=Field<float>(a,i)-Field<float>(b,i);
            d2+=d*d;
        }
        // Let placement settle before imposing a distance limit.
        const float max=p.length*1.18f+.035f;
        return d2>.0001f && d2<max*max;
    }
    const Byte* record(const Joint& e) const {
        auto* manager=Field<const Byte*>(world,0x4b8);
        if(!manager || e.id==none || e.id>=Field<unsigned>(manager,0x10)) return nullptr;
        auto* all=Field<const Byte*>(manager,8);
        if(!all) return nullptr;
        auto* r=all+size_t(e.id)*0x48;
        return Field<unsigned>(r,0x10)==e.id && Field<void*>(r,8)==e.data &&
            Field<unsigned>(r,0)==e.ends.a && Field<unsigned>(r,4)==e.ends.b ? r:nullptr;
    }
    bool matches(const Joint& e) const {return record(e)!=nullptr;}
    bool active(const Joint& e) const {
        auto* r=record(e);
        return r && (Field<unsigned short>(r,0x22)&4);
    }
    void drop(const Joint& e) {
        // Includes deactivation followed by manager destruction and hkRefPtr release.
        reinterpret_cast<Bodies>(REL::ID(160542).address())(iface(),&e.id,1,1);
        if(++drops<=24) REX::INFO("[ChainNative] destroyed joint {} bodies {} {}",e.id,e.ends.a,e.ends.b);
    }
    Joint create(Pair p) {
        using Allocate=Byte*(*)(unsigned);
        using Init=Byte*(*)(Byte*);
        using Create=unsigned*(*)(void*,unsigned*,const Info*);
        using Add=void(*)(void*,unsigned,unsigned);
        using Release=void(*)(void*);
        // Same allocation and constructor as the engine constraint cloner.
        auto* data=reinterpret_cast<Allocate>(REL::ID(155935).address())(0xa0);
        if(!data) return {};
        reinterpret_cast<Init>(REL::ID(162576).address())(data);
        // Local pivots default to the two body origins. Keep some slack
        // for turns, leaving the solver free to follow rotating contacts.
        const float limits[]={p.length*.76f,p.length*1.06f};
        std::memcpy(data+0x80,limits,sizeof(limits));
        Info info{data,p.a,p.b};
        Joint edge{p,none,data};
        reinterpret_cast<Create>(REL::ID(160527).address())(iface(),&edge.id,&info);
        reinterpret_cast<Release>(REL::ID(156224).address())(data);
        if(!matches(edge)) return {};
        reinterpret_cast<Add>(REL::ID(160522).address())(iface(),edge.id,0);
        if(active(edge) && ++creates<=24)
            REX::INFO("[ChainNative] active joint {} bodies {} {} pitch {}",edge.id,p.a,p.b,p.length);
        return edge;
    }
};
bool supported(Byte* world) {
    return Field<std::uintptr_t>(world,0)==RE::VTABLE::hknpBSWorld[1].address() &&
           Field<std::uintptr_t>(world,0x18)==RE::VTABLE::hknpBSWorld[2].address() &&
           Field<std::uintptr_t>(world,0x20)==RE::VTABLE::hknpBSWorld[0].address();
}
void beforeRemoval(void* iface,const unsigned* ids,int n) {
    if(!used.load() || !ids || n<=0) return;
    auto* w=static_cast<Byte*>(iface)-0x18;
    std::scoped_lock lock(gate);
    Backend api{w};
    table.remove(w,ids,n,api);
}
void removing(void* iface,const unsigned* ids,int n,unsigned flags) {
    beforeRemoval(iface,ids,n);
    removeBodies(iface,ids,n,flags);
}
void destroying(void* iface,const unsigned* ids,int n,unsigned flags) {
    beforeRemoval(iface,ids,n);
    destroyBodies(iface,ids,n,flags);
}
// The ordinary drain task also runs outside the explicit 125029
// writer. Only its unlocked call site may try to acquire a fresh writer.
// Match the uncontended engine transition (123863), never upgrade a
// reader or wait on a physics worker. Use the engine wake path on exit.
struct DrainWriter {
    Byte* acquired{};
    bool enter(Byte* w,std::uintptr_t caller) {
        auto& owner=*reinterpret_cast<unsigned*>(w+0xb20);
        auto& state=*reinterpret_cast<unsigned*>(w+0xb24);
        if(Field<Byte>(w,0xc19))
            return Field<unsigned>(w,0xb20)==::GetCurrentThreadId() &&
                   (Field<unsigned>(w,0xb24)&0xffc00000u);
        if(caller!=REL::ID(125008).address()+0x11b) return false;
        unsigned idle=0;
        if(!std::atomic_ref<unsigned>(state).compare_exchange_strong(idle,0x401000u)) return false;
        std::atomic_ref<unsigned>(owner).store(::GetCurrentThreadId());
        acquired=w;
        return true;
    }
    ~DrainWriter() {
        if(acquired) reinterpret_cast<Drain>(REL::ID(125092).address())(acquired);
    }
};
void synchronize(Byte* w,std::uintptr_t caller) {
    if(!used.load() || !supported(w)) return;
    DrainWriter writer;
    if(!writer.enter(w,caller)) return;
    std::scoped_lock lock(gate);
    Backend api{w};
    static unsigned syncs{};
    if(++syncs<=3) REX::INFO("[ChainNative] writer sync acquired={}",writer.acquired!=nullptr);
    table.sync(w,api);
    for(auto& row:table.rows) if(row.world) return;
    used.store(false);
}
void afterDrain(void* world) {
    drain(world);
    synchronize(static_cast<Byte*>(world),reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
}
bool bind() {
    constexpr Byte flush[]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xd2,0x4f,0,0};
    constexpr Byte rem[]={0x48,0x89,0x5c,0x24,0x10,0x44,0x89,0x4c,0x24,0x20};
    constexpr Byte dead[]={0x4c,0x8b,0xdc,0x45,0x89,0x43,0x18,0x49,0x89,0x53,0x10};
    constexpr Byte clone[]={0xb9,0xa0,0,0,0,0xe8,0x1c,0x36,0xd2,0xff,0x48,0x85,0xc0,0x74,0x0d,0x48,0x8b,0xc8,0xe8,0xbf,0x78,0,0};
    constexpr Byte release[]={0x48,0x83,0x79,8,0,0x74,0x1a,0x48,0xc7,0xc0,0xff,0xff};
    const auto v=RE::VTABLE::hknpBSWorld[2].address();
    auto ctor=REL::ID(162576).address();
    auto site=REL::ID(162480).address()+0x10a;
    using SFCF::Sig::BytesMatch;
    constexpr Byte task[]={0x48,0x8b,0xcb,0xe8,0x75,0xb4,0,0,0x48,0x8b,0x4f,0x10};
    constexpr Byte unlock[]={0x48,0x8b,0xd1,0x48,0x81,0xc1,0x24,0x0b,0,0,0x8b,1,0x90,0x25,0,0,0xc0,0xff,0x3d,0,0,0x40,0};
    if(!BytesMatch(REL::ID(125008).address()+0x113,task,"ChainNative") ||
       !BytesMatch(REL::ID(125092).address(),unlock,"ChainNative")) return false;
    if(!v || !ctor || !BytesMatch(site,clone,"ChainNative") ||
       site+10-0x2dc9e4!=REL::ID(155935).address() || site+23+0x78bf!=ctor ||
       !BytesMatch(REL::ID(156224).address(),release,"ChainNative") ||
       ctor+0x24+Field<int>(reinterpret_cast<void*>(ctor),0x20)!=RE::VTABLE::hkpStiffSpringConstraintData[0].address() ||
       Field<std::uintptr_t>(reinterpret_cast<void*>(v),0x1c0)!=REL::ID(160527).address() ||
       Field<std::uintptr_t>(reinterpret_cast<void*>(v),0x1c8)!=REL::ID(160542).address() ||
       Field<std::uintptr_t>(reinterpret_cast<void*>(v),0x1d0)!=REL::ID(160522).address()) return false;
    const auto a=REL::ID(160595).address(),b=REL::ID(160540).address(),c=REL::ID(125067).address();
    if(!BytesMatch(a,rem,"ChainNative") || !BytesMatch(b,dead,"ChainNative") ||
       !BytesMatch(c,flush,"ChainNative")) return false;
    removeBodies=reinterpret_cast<Bodies>(SFCF::Detour::Install(a,&removing,5));
    if(!removeBodies) return false;
    destroyBodies=reinterpret_cast<Bodies>(SFCF::Detour::Install(b,&destroying,7));
    if(!destroyBodies) return false;
    drain=reinterpret_cast<Drain>(SFCF::Detour::Install(c,&afterDrain,6));
    return drain!=nullptr;
}
}
void Submit(void* w,const std::shared_ptr<Lease>& lease,const Plan& plan) {
    if(!enabled.load() || !w || !lease) return;
    std::scoped_lock lock(gate);
    table.publish(w,lease,plan);
    used.store(true);
}
void Install() {
    static const bool ok=bind();
    enabled.store(ok);
    REX::INFO("[ChainNative] cross-system joint hooks {}",ok?"bound":"unavailable, using velocity coupling");
}
}
