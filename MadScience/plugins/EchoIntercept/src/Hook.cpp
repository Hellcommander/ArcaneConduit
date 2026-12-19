#include "Hook.h"

#include "Config.h"
#include "Intercept.h"
#include "GameRefs.h"
#include "RE/A/Actor.h"
#include "../../CombatShields/Guard.h"
#include "../../CombatShields/ReturnEnergy.h"

#include "RE/IDs_VTABLE.h"
#include "RE/M/MissileProjectile.h"

#include "REL/Relocation.h"
#include "Util/PrimaryVtable.h"
#include "Util/SigScan.h"
#include "REX/LOG.h"

namespace EI::Hook
{
	namespace
	{
		// Projectile::UpdateImpl, counting from the start of the primary vtable.
		// TESObjectREFR's virtuals end at 0x12F and Projectile adds from 0x130,
		// putting UpdateImpl at 0x139 (see RE/P/Projectile.h).
		constexpr std::size_t kUpdateImplIndex = 0x139;

		using UpdateImplFn = void (*)(RE::MissileProjectile*, float);

		UpdateImplFn g_originalUpdate{ nullptr };
		bool         g_installed = false;
		thread_local bool t_inHook = false;

		std::atomic<bool> echoEnabled{}, shieldEnabled{};
		void Parry(RE::Projectile* shot,float dt,bool grenade=false)
		{
			auto& shield=CombatShields::guard;
			if (!shot || !shot->impacts.empty()) return;
			auto* player=GameRefs::GetPlayerActor();
			if (!player) return;
			auto* shooter=GameRefs::ResolveHandle(shot->shooterHandle);
			static std::atomic<std::uint32_t> playerHandle{};
			if (shooter==player) {
				playerHandle=shot->shooterHandle;
				return;
			}
			if (!shield.ready() || !shooter || !GameRefs::IsHostileTo(shooter,player)) return;
			if (shot->desiredTargetHandle && GameRefs::ResolveHandle(shot->desiredTargetHandle)==player)
				playerHandle=shot->desiredTargetHandle;
			const auto owner=playerHandle.load();
			if (!owner || GameRefs::ResolveHandle(owner)!=player) return;
            if (shot->range>0 && shot->distanceMoved>=shot->range) return;
			const auto pos=shot->GetPosition(), v=shot->velocity;
			CombatShields::V dir{};
			const float speed=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
			const auto result=CombatShields::ReturnEnergy::afterImpact(
				speed,shot->damage,shot->range,shot->distanceMoved);
			if (!shield.redirect({pos.x,pos.y,pos.z},{v.x,v.y,v.z},dt,dir,result,CombatShields::Guard::Clock::now(),grenade)) return;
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
			if (shieldEnabled) Parry(a_self,a_delta);
			if (g_originalUpdate) {
				const bool sample=shieldEnabled && a_self;
				const auto p=sample ? a_self->GetPosition() : RE::NiPoint3{};
				const auto v=sample ? a_self->velocity : RE::NiPoint3{};
				CombatShields::MissileScope round(sample ? a_self->shooterHandle : 0,
					sample ? a_self->damage : 0.f,{p.x,p.y,p.z},{v.x,v.y,v.z},
					sample ? a_self->distanceMoved : 0.f);
				g_originalUpdate(a_self,a_delta);
			}
			if (echoEnabled) Intercept::OnMissileTick(a_self);
			t_inHook=false;
		}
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
			// class's own on 1.16.244, so slot 0x139 counted from it landed on
			// the real slot 0x12C (a TESObjectREFR virtual). Take the one RTTI
			// names as MissileProjectile's primary vtable.
			const auto primary = SFCF::PrimaryVtable::Find(RE::VTABLE::MissileProjectile, "MissileProjectile");
			if (!primary) {
				REX::WARN("[Hook] no primary MissileProjectile vtable among its IDs; intercept not installed.");
				return false;
			}
			REL::Relocation<std::uintptr_t> vtable{ primary };
			g_originalUpdate = reinterpret_cast<UpdateImplFn>(
				vtable.write_vfunc(kUpdateImplIndex, &HookedUpdateImpl));

			if (!g_originalUpdate) {
				REX::WARN("[Hook] MissileProjectile vtable slot {:#x} was empty; intercept not installed.", kUpdateImplIndex);
				return false;
			}

			g_installed = true;
			REX::INFO("[Hook] MissileProjectile::UpdateImpl hooked via vtable {:#x}.", vtable.address());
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
                REL::Relocation<std::uintptr_t> table{primary};
                auto* slot=reinterpret_cast<std::uintptr_t*>(table.address())+kUpdateImplIndex;
                if (*slot) {
                    originalGrenade=reinterpret_cast<GrenadeUpdate>(*slot);
                    table.write_vfunc(kUpdateImplIndex,&UpdateGrenade);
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

	void Uninstall()
	{
		// The vtable entry is left in place: swapping it back while projectiles
		// are mid-update would be more dangerous than the no-op the hook becomes
		// once the config is disabled and the queue is empty.
		Intercept::Reset();
	}
}
