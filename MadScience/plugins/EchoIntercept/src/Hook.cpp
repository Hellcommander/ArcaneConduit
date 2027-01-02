#include "Hook.h"
#include "../../CreatureMount/src/GraftImpact.h"

#include "Config.h"
#include "Intercept.h"
#include "GameRefs.h"
#include "RE/A/Actor.h"
#include "../../CombatShields/Guard.h"
#include "../../CombatShields/ReturnEnergy.h"
#include "../../CombatShields/Hitscan.h"
#include "../../ArcaneConduit/src/WorldRay.h"
#include "Util/ProcessActors.h"
#include "RE/T/TESObjectCELL.h"
#include "Util/Jobs.h"
#include "Util/MainThread.h"
#include "Util/Bus.h"
#include "Util/WorldGate.h"
#include "RE/N/NiAVObject.h"
#include "../../CombatShields/MovingCover.h"

namespace DW::Akimbo { CombatShields::V TargetChest(RE::Actor*); }

#include "RE/IDs_VTABLE.h"
#include "RE/M/MissileProjectile.h"

#include "REL/Relocation.h"
#include "../../ArcaneConduit/src/ProjectileHooks.h"
#include "Util/SigScan.h"
#include "REX/LOG.h"

namespace EI::Hook
{
	namespace
	{
		// Projectile::UpdateImpl, counting from the start of the primary vtable.
		// TESObjectREFR's virtuals end at 0x12F and Projectile adds from 0x130,
		// 1.16.244 adds a pointer-taking virtual at 0x139. The engine
        // passes delta in xmm1 to [vtable + 0x9D0] at Starfield+1B3F357.
        // Hooking 0x139 as (Projectile*,float) corrupts the second argument.
		constexpr std::size_t kUpdateImplIndex = ARC::ProjectileHooks::update;

		using UpdateImplFn = void (*)(RE::MissileProjectile*, float);

		UpdateImplFn g_originalUpdate{ nullptr };
		bool         g_installed = false;
		thread_local bool t_inHook = false;

		std::atomic<bool> echoEnabled{}, shieldEnabled{};
        using Shield=CombatShields::Guard;
        static std::atomic<std::uint32_t> playerHandle{};
        static CombatShields::MovingCover cover;
        RE::Projectile* Incoming(RE::TESObjectREFR* ref) {
            // PGRE is the native grenade reference type. A bouncing PMIS
            // still uses the missile update and must keep its own identity.
            if(ref && ref->Is(RE::FormType::kPGRE)) return static_cast<RE::Projectile*>(ref);
            return GameRefs::AsMissile(ref);
        }
        Shield::Round ReadRound(RE::Projectile* shot) {
            const auto p=shot->GetPosition(),v=shot->velocity;
            const bool grenade=shot->Is(RE::FormType::kPGRE);
            return {shot->GetFormID(),shot->shooterHandle,shot->desiredTargetHandle,
                {p.x,p.y,p.z},{v.x,v.y,v.z},shot->distanceMoved,shot->range,shot->damage,SFCF::Bus::Era(),
                grenade,grenade?shot->explosionTimer:0.f,grenade?shot->age:0.f};
        }
        std::uint32_t Owner(RE::Projectile* shot,RE::Actor* player,RE::TESObjectREFR*& shooter) {
            shooter=GameRefs::ResolveHandle(shot->shooterHandle);
            if(shooter==player) {playerHandle=shot->shooterHandle;return 0;}
            if(!shooter || !GameRefs::IsHostileTo(shooter,player)) return 0;
            if(shot->desiredTargetHandle && GameRefs::ResolveHandle(shot->desiredTargetHandle)==player)
                playerHandle=shot->desiredTargetHandle;
            const auto owner=playerHandle.load();
            return owner && GameRefs::ResolveHandle(owner)==player ? owner : 0;
        }
        CombatShields::Clearance Scene(RE::Projectile* shot,RE::Actor* player,RE::TESObjectREFR* shooter,
                                      CombatShields::V a,CombatShields::V b,const Shield::Round& round,bool prepared) {
                using CombatShields::Clearance;
                // The pose comes from DualWield::UpdateField on the game thread.
                // Never walk process lists or cast a scene ray from a worker.
                if(!ARC::WorldRay::Ready()) return Clearance{};
                auto* lists=RE::ProcessLists::GetSingleton();
                if(!lists) return Clearance{};
                auto valid=[](const auto& list) {
                    return !list.size() || (list.data() && list.size()<=list.capacity() &&
                        list.capacity()<=SFCF::ProcessActors::detail::kMaxSaneCapacity);
                };
                if(!valid(lists->highActorHandles) || !valid(lists->middleHighActorHandles) ||
                   !valid(lists->middleLowActorHandles)) return Clearance{};
                const auto ticket=CombatShields::guard.sceneTicket();
                const auto hit=ARC::WorldRay::CastFor(player,{a.x,a.y,a.z},{b.x,b.y,b.z});
                auto path=Clearance::world(a,b,hit.queried,hit.hit,hit.distance);
                if(!path.fraction) return path;
                SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kAll,[&](RE::Actor* actor){
                    if(actor==player || actor==shooter) return true;
                    const auto p=actor->GetPosition();
                    const CombatShields::V feet{p.x,p.y,p.z};
                    const float reach=path.length*path.fraction+4.f;
                    if((feet-a).norm2()>reach*reach) return true;
                    path.actor(feet,DW::Akimbo::TargetChest(actor));
                    return path.fraction>0;
                });
                const bool sight=round.grenade && (b-round.start).norm2()==0;
                const float speed=std::sqrt(round.velocity.norm2());
                if(!(speed>.01f && std::isfinite(speed))) return Clearance{};
                const float travel=sight ? 0.f : path.length/speed;
                const float exposure=sight ? 1.f/30.f : 0.f;
                const float pad=round.grenade ? .06f : 0.f;
                if(prepared) cover.cached(path,shooter->GetFormID(),ticket,round.era,
                                         Shield::Clock::now(),travel,exposure,pad);
                else cover.clip(path,shooter->GetFormID(),ticket,round.era,
                                Shield::Clock::now(),travel,exposure,pad);
                if(!shot->impacts.empty() || shot->IsDeleted() || shot->IsDisabled() ||
                   !round.matches(ReadRound(shot))) return Clearance{};
                return path;

        }
        void Parry(RE::Projectile* shot,float dt,bool grenade=false)
        {
            auto& shield=CombatShields::guard;
            if(!shot || !shot->impacts.empty()) return;
            const bool main=SFCF::Jobs::IsMainThread();
            if(!main && !shield.ready()) return;
            const auto round=ReadRound(shot);
            if(grenade!=round.grenade || !round.live() || shot->IsDeleted() || shot->IsDisabled()) return;
            if(round.range>0 && round.traveled>=round.range) return;
            CombatShields::V dir{};
            const auto result=round.energy();
            std::uint32_t owner{};
            if(!main) {
                if(!shield.redirectWorker(round,dt,dir,owner)) return;
            } else {
                if(SFCF::WorldGate::Paused()) return;
                auto* player=GameRefs::GetPlayerActor();
                if(!player) return;
                RE::TESObjectREFR* shooter{};
                owner=Owner(shot,player,shooter);
                if(!owner || !shield.ready()) return;
                auto query=[&](CombatShields::V a,CombatShields::V b,std::thread::id){
                    if(!SFCF::Jobs::IsMainThread() || round.era!=SFCF::Bus::Era()) return CombatShields::Clearance{};
                    return Scene(shot,player,shooter,a,b,round,false);
                };
                if(!shield.redirect(query,round.start,round.velocity,dt,dir,result,Shield::Clock::now(),grenade)) return;
            }
            if(CombatShields::traceGuard)
                REX::INFO("[ShieldRedirect] shot={:08X} worker={} grenade={} damage={} retained={} recovered={} speed={}",
                    shot->GetFormID(),!main,grenade,round.damage,result.damage,result.recovered,result.speed);
			shot->desiredTargetHandle=0;
			shot->shooterHandle=owner;
			shot->movementDirection=RE::NiPoint3{dir.x,dir.y,dir.z};
			shot->velocity=shot->movementDirection*result.speed;
			shot->damage=result.damage;
			// Leave range, distanceMoved, effects and explosive payload untouched.
		}

		using GrenadeUpdate = void (*)(RE::Projectile*,float);
        GrenadeUpdate originalGrenade{};
        void UpdateGrenade(RE::Projectile* shot,float dt)
        {
            const bool nested=t_inHook;
            t_inHook=true;
            CombatShields::MissileScope isolate;
            if (!nested && shieldEnabled) Parry(shot,dt,true);
            originalGrenade(shot,dt);
            t_inHook=nested;
        }

        void HookedUpdateImpl(RE::MissileProjectile* a_self, float a_delta)
		{
			if (t_inHook) {
				CombatShields::MissileScope nested;
				if (g_originalUpdate) g_originalUpdate(a_self,a_delta);
				return;
			}
			t_inHook=true;
            const bool instant=shieldEnabled && CombatShields::isHitscan(a_self);
			if (shieldEnabled && !instant) Parry(a_self,a_delta);
			if (g_originalUpdate) {
				const bool sample=shieldEnabled && a_self;
				const auto p=sample ? a_self->GetPosition() : RE::NiPoint3{};
				const auto v=sample ? a_self->velocity : RE::NiPoint3{};
				CombatShields::MissileScope round(sample ? a_self->shooterHandle : 0,
					sample ? a_self->damage : 0.f,{p.x,p.y,p.z},{v.x,v.y,v.z},
					sample ? a_self->distanceMoved : 0.f,instant,instant ? a_self->range : 0.f);
                // Observe actual travel after parry. Never redirect or consume the missile.
                namespace Impact=CMT::Designer::Impact;
                const bool track=Impact::tracking.load(std::memory_order_relaxed) && a_self &&
                    a_self->damage>0 && a_self->impacts.empty();
                const auto start=track?a_self->GetPosition():RE::NiPoint3{};
                const unsigned id=track?unsigned(a_self->GetFormID()):0;
                const float damage=track?a_self->damage:0;
                const auto prior=Impact::inFlight;
                Impact::inFlight=id;
                g_originalUpdate(a_self,a_delta);
                Impact::inFlight=prior;
                if(track && (!a_self->impacts.empty() || !a_self->IsDeleted())){
                    auto end=a_self->GetPosition();
                    if(!a_self->impacts.empty()){
                        const auto& pos=a_self->impacts[0].location.position;
                        end=RE::NiPoint3(pos.x,pos.y,pos.z);
                    }
                    if((end-start).SqrLength()>0){
                        auto* shooter=GameRefs::ResolveHandle(a_self->shooterHandle);
                        Impact::sweep(id,shooter?unsigned(shooter->GetFormID()):0,
                            {start.x,start.y,start.z},{end.x,end.y,end.z},damage);
                    }
                }
			}
			if (echoEnabled) Intercept::OnMissileTick(a_self);
			t_inHook=false;
		}
	}

    // Called immediately after publication by DualWield. Collect strong
    // references first so ray casts never run inside the cell enumeration.
    static void ScanShield(std::uint64_t ticket,std::uint64_t era) {
        auto& shield=CombatShields::guard;
        if(!SFCF::Jobs::IsMainThread() || !shieldEnabled || SFCF::WorldGate::Paused() ||
           SFCF::Bus::Era()!=era || shield.sceneTicket()!=ticket || !ARC::WorldRay::Ready()) return;
        auto* player=GameRefs::GetPlayerActor();
        if(!player || !player->parentCell) return;
        const Shield::ScenePass pass{ticket,std::this_thread::get_id()};
        const auto center=player->GetPosition();
        std::array<RE::NiPointer<RE::TESObjectREFR>,64> candidates{};
        std::array<RE::NiPointer<RE::TESObjectREFR>,384> props{};
        unsigned used=0,objects=0;
        bool overflow=false;
        player->parentCell->ForEachReferenceInRange(
            RE::NiPoint3A(center.x,center.y,center.z),64.f,
            [&](const RE::NiPointer<RE::TESObjectREFR>& ref){
                if(ref && Incoming(ref.get())){
                    if(used<candidates.size()) candidates[used++]=ref;
                } else if(ref && ref->Is(RE::FormType::kREFR) && !ref->IsDisabled() && !ref->IsDeleted()){
                    const auto base=ref->GetBaseObject();
                    if(base && base->Is(RE::FormType::kDOOR,RE::FormType::kMSTT,RE::FormType::kACTI,
                                        RE::FormType::kCONT,RE::FormType::kMISC)){
                        if(objects<props.size()) props[objects++]=ref;
                        else overflow=true;
                    }
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
        if(overflow || shield.sceneTicket()!=ticket || era!=SFCF::Bus::Era()) return;
        cover.begin(ticket,era,Shield::Clock::now());
        for(unsigned i=0;i<objects;++i){
            auto* ref=props[i].get();
            const auto lock=ref->loadedData.LockRead();
            const auto* data=*lock;
            if(!data || !data->data3D) continue;
            const auto& bound=data->data3D->worldBound;
            if(bound.radius>0) cover.prop(ref->GetFormID(),
                {bound.center.x,bound.center.y,bound.center.z},bound.radius);
        }
        SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kAll,[&](RE::Actor* actor){
            if(actor==player) return;
            const auto p=actor->GetPosition();
            if(p.GetDistance(center)<=70.f)
                cover.actor(actor->GetFormID(),{p.x,p.y,p.z},DW::Akimbo::TargetChest(actor));
        });
        cover.finish();
        for(unsigned i=0;i<used && shield.sceneTicket()==ticket && era==SFCF::Bus::Era();++i){
            auto* shot=Incoming(candidates[i].get());
            if(!shot || !shot->impacts.empty() || shot->IsDeleted() || shot->IsDisabled() ||
               shot->parentCell!=player->parentCell || CombatShields::isHitscan(shot)) continue;
            RE::TESObjectREFR* shooter{};
            const auto owner=Owner(shot,player,shooter);
            if(!owner) continue;
            const auto round=ReadRound(shot);
            shield.prepare(pass,round,owner,[&](CombatShields::V a,CombatShields::V b){
                const auto clear=Scene(shot,player,shooter,a,b,round,true);
                if(!round.matches(ReadRound(shot))) return CombatShields::Clearance{};
                return clear;
            });
        }
    }


    void PrepareShield() {
        auto& shield=CombatShields::guard;
        if(!shieldEnabled || !shield.ready()) return;
        const auto ticket=shield.sceneTicket(), era=SFCF::Bus::Era();
        if(!ticket) return;
        if(SFCF::Jobs::IsMainThread()) { ScanShield(ticket,era); return; }
        // Never capture a player, cell, shot or skeleton in a deferred task.
        static std::atomic_bool queued{};
        if(!SFCF::MainThread::Available() || queued.exchange(true)) return;
        SFCF::MainThread::Post([ticket,era]{
            queued=false;
            ScanShield(ticket,era);
        });
    }

	static bool InstallUpdate()
	{
		if (g_installed) {
			return true;
		}
		if (!SFCF::Sig::AddressLibraryPresent()) {
			REX::WARN("[Hook] Address Library not present for this game version; intercept not installed.");
			return false;
		}

		try {
			// VTABLE::MissileProjectile[0] is a sub-vtable 13 slots before the
			// class's own on 1.16.244, so the old slot 0x139 counted from it landed on
			// the real slot 0x12C (a TESObjectREFR virtual). Take the one RTTI
			// names as MissileProjectile's primary vtable.
			const auto primary = SFCF::PrimaryVtable::Find(RE::VTABLE::MissileProjectile, "MissileProjectile");
			if (!primary) {
				REX::WARN("[Hook] no primary MissileProjectile vtable among its IDs; intercept not installed.");
				return false;
			}
            if (!ARC::ProjectileHooks::install(primary,kUpdateImplIndex,&HookedUpdateImpl,g_originalUpdate)) {
                REX::WARN("[Hook] Missile dispatch ABI or callback unavailable.");
                return false;
            }
			g_installed = true;
			REX::INFO("[Hook] MissileProjectile::UpdateImpl hooked via vtable {:#x}.", primary);
		} catch (const std::exception& e) {
			REX::WARN("[Hook] could not resolve MissileProjectile vtable: {}. Is the Address Library installed for this game version?", e.what());
			return false;
		}

		return g_installed;
	}

	bool InstallShield()
	{
		shieldEnabled=InstallUpdate();
        if (!shieldEnabled || originalGrenade) return shieldEnabled;
        try {
            const auto primary=SFCF::PrimaryVtable::Find(RE::VTABLE::GrenadeProjectile,"GrenadeProjectile");
            if (primary) {
                if (ARC::ProjectileHooks::install(primary,kUpdateImplIndex,&UpdateGrenade,originalGrenade)) {
                    REX::INFO("[Hook] GrenadeProjectile parry enabled.");
                    return true;
                }
            }
        } catch (const std::exception& e) {
            REX::WARN("[Hook] Grenade parry unavailable: {}",e.what());
        }
        REX::WARN("[Hook] No grenade update hook; missile parry remains enabled.");
        return true;
	}

	bool Install(const InterceptConfig& cfg)
	{
		return echoEnabled=cfg.enabled && InstallUpdate();
	}

	bool InstallGrafts(){return InstallUpdate();}

    void Uninstall()
	{
		// The vtable entry is left in place: swapping it back while projectiles
		// are mid-update would be more dangerous than the no-op the hook becomes
		// once the config is disabled and the queue is empty.
		Intercept::Reset();
	}
}
