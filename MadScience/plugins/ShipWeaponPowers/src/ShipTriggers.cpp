#include "../../CreatureMount/src/LivingHull.h"
#include "../../CreatureMount/src/LivingDesigner.h"
#include "ShipTriggers.h"

#include "ActorBridge.h"
#include "ChanceSystem.h"
#include "Config.h"
#include "PowerTypes.h"
#include "PowersBridge.h"
#include "Requirements.h"
#include "ResourceDrain.h"
#include "SurfaceBattery.h"
#include "Scaling.h"
#include "ShipEntity.h"
#include "StatProfile.h"
#include "WeaponCompiler.h"

#include "MaterialFx.h"

#include "Util/Detour.h"
#include "Util/FormLookup.h"
#include "Util/Memory.h"
#include "Util/SigScan.h"

#include "REL/ID.h"

#include "RE/A/Actor.h"
#include "RE/B/BSTEvent.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSContainer.h"
#include "RE/E/Events.h"
#include "RE/F/FormTypes.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"

#include <cmath>
#include <cstddef>
#include <cstring>

namespace SWP::ShipTriggers
{
	namespace
	{
		[[nodiscard]] RE::TESForm* TryWeaponForm(void* a_ptr)
		{
			if (!a_ptr) {
				return nullptr;
			}

			auto* form = static_cast<RE::TESForm*>(a_ptr);
			if (form->GetFormType() == RE::FormType::kWEAP) {
				return form;
			}
			return nullptr;
		}

		[[nodiscard]] RE::TESForm* ResolveWeaponFromEvent(const RE::WeaponFiredEvent& a_event)
		{
			if (auto* weapon = TryWeaponForm(a_event.unk00)) {
				return weapon;
			}
			return TryWeaponForm(a_event.unk08);
		}

		[[nodiscard]] bool ShipHasWeaponForm(RE::TESObjectREFR* a_ship, RE::TESForm* a_weaponForm)
		{
			if (!a_ship || !a_weaponForm) {
				return false;
			}

			const auto weaponID = a_weaponForm->GetFormID();
			bool       found = false;
			a_ship->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
				if (found) {
					return RE::BSContainer::ForEachResult::kStop;
				}
				const auto* obj = a_item.object;
				if (obj && obj->GetFormID() == weaponID) {
					found = true;
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return found;
		}

		[[nodiscard]] RE::TESForm* ResolveWeaponFromBindings(RE::TESObjectREFR* a_ship)
		{
			if (!a_ship) {
				return nullptr;
			}

			const auto& cfg = Config::Get();
			for (const auto& [weaponID, binding] : cfg.Bindings()) {
				(void)binding;
				auto* weapon = SFCF::Forms::ByFormID(weaponID);
				if (!weapon) {
					continue;
				}
				if (ShipHasWeaponForm(a_ship, weapon)) {
					return weapon;
				}
			}

			// Last resort: first loaded binding (debug / single-weapon setups).
			const auto first = cfg.FirstBinding();
			if (!first) {
				return nullptr;
			}
			return SFCF::Forms::ByFormID(first->first);
		}

		[[nodiscard]] FireEvent BuildFireEventFromWeaponFired(const RE::WeaponFiredEvent& a_event)
		{
			FireEvent event{};

			auto* actor = a_event.actor.get();
			if (!actor) {
				return event;
			}

			event.pilot = actor;
			event.shipRef = actor->GetSpaceship();

			if (!event.shipRef) {
				return event;
			}

			if (event.shipRef->GetSpaceshipPilot()) {
				event.pilot = event.shipRef->GetSpaceshipPilot();
			}

			event.weaponForm = ResolveWeaponFromEvent(a_event);
			if (!event.weaponForm) {
				event.weaponForm = ResolveWeaponFromBindings(event.shipRef);
			}

			return event;
		}

		class WeaponFiredSink final : public RE::BSTEventSink<RE::WeaponFiredEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::WeaponFiredEvent& a_event,
				RE::BSTEventSource<RE::WeaponFiredEvent>* /*a_source*/) override
			{
				const auto fireEvent = BuildFireEventFromWeaponFired(a_event);
				if (!fireEvent.shipRef || !fireEvent.weaponForm) {
					return RE::BSEventNotifyControl::kContinue;
				}

				OnShipWeaponFire(fireEvent);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		WeaponFiredSink g_weaponFiredSink{};
		bool            g_eventSinkInstalled{ false };

		bool InstallWeaponFiredEventSink()
		{
			if (g_eventSinkInstalled) {
				return true;
			}

			// CommonLibSF has WeaponFiredEvent::GetEventSource unmapped (ID 0) on
			// 1.16.244: the game has no getter any more. The source is a static
			// BSTEventSource<WeaponFiredEvent> at RVA 0x590A240 (ID 822934); the
			// engine Notifies (ID 123824) and RegisterSinks (ID 123821) it there.
			auto* source = reinterpret_cast<RE::BSTEventSource<RE::WeaponFiredEvent>*>(REL::ID(822934).address());
			if (!source) {
				REX::WARN("[ShipTriggers] WeaponFiredEvent source missing.");
				return false;
			}

			source->RegisterSink(&g_weaponFiredSink);
			g_eventSinkInstalled = true;
			REX::INFO("[ShipTriggers] WeaponFiredEvent sink registered (interim fire hook).");
			return true;
		}

		// --- Fire-hook probe -------------------------------------------------
		//
		// Reverse engineering established that ID 105260 is the ship-weapon
		// fire request, and that the player and the AI share this module (the
		// player/AI split is a pointer compare against the player singleton
		// inside the spread code, ID 104918 - see docs/RE-FINDINGS.md).
		//
		// What is *not* established is the exact call edge from player input
		// down to 105260, because virtual dispatch hides it from a static call
		// graph. This probe settles that empirically: it only counts and logs.
		//
		// Protocol: fly somewhere with no other ships present, so that any call
		// at all must be the player's, then fire.

		// Runtime ship-weapon instance passed to ID 105260.
		// This is not the 0x38 RTTI SpaceshipWeapon binding.
		// Offsets from FUN_141b64d60 (StoreAim) and FUN_141b67bc0 (CanFire):
		//   +0x10  module pointer
		//   +0x18  aim (passed as arg 2: self+0x18)
		//   +0x28  TESForm* target (refcount at +8, same as TESFormRefCount)
		//   +0x40  flags
		// CanFire reads *(module + 0x98) as TESForm* and checks formType == GBFM (0x41).
		constexpr std::ptrdiff_t kModulePtr = 0x10;
		constexpr std::ptrdiff_t kModuleForm = 0x98;
		constexpr std::ptrdiff_t kTargetPtr = 0x28;

		[[nodiscard]] RE::TESForm* FormFromFireInstance(void* a_weapon)
		{
			if (!a_weapon) {
				return nullptr;
			}
			auto* module = *reinterpret_cast<std::byte**>(static_cast<std::byte*>(a_weapon) + kModulePtr);
			if (!module) {
				return nullptr;
			}
			auto* form = *reinterpret_cast<RE::TESForm**>(module + kModuleForm);
			if (!form) {
				return nullptr;
			}
			const auto type = form->GetFormType();
			if (type != RE::FormType::kGBFM && type != RE::FormType::kWEAP) {
				return nullptr;
			}
			return form;
		}

		[[nodiscard]] RE::TESObjectREFR* TargetFromFireInstance(void* a_weapon)
		{
			if (!a_weapon) {
				return nullptr;
			}
			auto* form = *reinterpret_cast<RE::TESForm**>(static_cast<std::byte*>(a_weapon) + kTargetPtr);
			if (!form) {
				return nullptr;
			}
			const auto type = form->GetFormType();
			if (type != RE::FormType::kREFR && type != RE::FormType::kACHR) {
				return nullptr;
			}
			return form->As<RE::TESObjectREFR>();
		}

		[[nodiscard]] FireEvent BuildFireEventFromInstance(void* a_weapon)
		{
			FireEvent event{};
			event.weaponForm = FormFromFireInstance(a_weapon);
			event.target = TargetFromFireInstance(a_weapon);

			auto* player = RE::PlayerCharacter::GetSingleton();
			event.pilot = player;
			if (player) {
				event.shipRef = player->GetSpaceship();
				if (event.shipRef) {
					if (auto* seated = event.shipRef->GetSpaceshipPilot()) {
						event.pilot = seated;
					}
				}
			}
			return event;
		}

		[[nodiscard]] bool PlayerOwnsThisShot(const FireEvent& a_event)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || a_event.pilot != player || !a_event.shipRef || !a_event.weaponForm) {
				return false;
			}
			if (!Config::Get().BindingFor(a_event.weaponForm->GetFormID())) {
				return false;
			}
			return ShipHasWeaponForm(a_event.shipRef, a_event.weaponForm);
		}

		using FireFn = void (*)(void*, void*);

		FireFn        g_originalFire{ nullptr };
		std::uint64_t g_fireCount{ 0 };
		bool          g_probeInstalled{ false };

		void ProbeFireHook(void* a_weapon, void* a_aim)
		{
			const auto n = ++g_fireCount;

			// Firing is continuous, so logging every call would flood the file.
			if (n <= 20 || (n % 100) == 0) {
				// +0x40 is the flag word the caller sets before firing; bit 6
				// selects the aim mode. Reading it is safe - the decompiled
				// function dereferences it unconditionally on entry.
				std::uint32_t flags = 0;
				if (a_weapon) {
					flags = *reinterpret_cast<const std::uint32_t*>(
						static_cast<const std::byte*>(a_weapon) + 0x40);
				}
				auto* form = FormFromFireInstance(a_weapon);
				REX::INFO(
					"[Probe] fire #{}: weapon={} aim={} flags={:#x} (bit6={}) form={:08X}",
					n,
					a_weapon,
					a_aim,
					flags,
					(flags >> 6) & 1,
					form ? form->GetFormID() : 0u);
			}

			const auto& cfg = Config::Get();
			bool        skipOriginal = false;
			if (cfg.Enabled()) {
				const auto fireEvent = BuildFireEventFromInstance(a_weapon);
				const auto* module = a_weapon ? *reinterpret_cast<void**>(static_cast<std::byte*>(a_weapon)+kModulePtr) : nullptr;
				// Match the actual mounted reference, never just a model also carried by NPCs.
				std::uint32_t reference{};
				const auto match = ResourceDrain::MatchPart(fireEvent.shipRef,module,reference);
				const bool bonded = fireEvent.weaponForm && match==ResourceDrain::MountMatch::Owned;
				if (bonded) {
					// The planetary helm launches one low-power round via SurfaceShot.
					// Never add a second native projectile or charge for it.
					if (!fireEvent.shipRef->IsInSpace(true)) return;
					const auto binding=cfg.BindingFor(fireEvent.weaponForm->GetFormID());
					auto result=CMT::Designer::FireGun(fireEvent.shipRef,
						Battery::cost(binding ? binding->shipPowerCost : 0.f,false),reference,fireEvent.weaponForm->GetFormID(),0,fireEvent.target);
					if(result!=CMT::Designer::FireResult::Conventional) return;
				}
				const bool mapped = match==ResourceDrain::MountMatch::Unregistered && PlayerOwnsThisShot(fireEvent);
				if ((bonded || mapped) && OnShipWeaponFire(fireEvent,bonded) && cfg.ReplaceNormalFire()) {
					skipOriginal = true;
				}
			}

			if (!skipOriginal && g_originalFire) {
				g_originalFire(a_weapon, a_aim);
			}
		}

		constexpr std::size_t kFireDisplaced = 6;
		constexpr std::uint8_t kFirePrologue[kFireDisplaced] = {
			0x40, 0x53, 0x48, 0x83, 0xEC, 0x50
		};

		bool TryInstallAt(std::uintptr_t a_target)
		{
			if (g_probeInstalled) {
				return true;
			}
			if (!SFCF::Sig::BytesMatch(a_target, kFirePrologue, "ShipTriggers")) {
				return false;
			}
			const auto original = SFCF::Detour::Install(a_target, &ProbeFireHook, kFireDisplaced);
			if (!original) {
				return false;
			}
			g_originalFire = reinterpret_cast<FireFn>(original);
			g_probeInstalled = true;
			REX::INFO(
				"[ShipTriggers] SpaceshipWeapon::Fire hooked at base+{:#x}.",
				a_target - SFCF::Memory::ModuleBase());
			return true;
		}

		bool TryInstallFireProbe()
		{
			if (g_probeInstalled) {
				return true;
			}

			const auto& cfg = Config::Get();
			auto        sigStr = cfg.FireHookSignature();
			if (sigStr.empty()) {
				sigStr.assign(
					SFCF::Sig::Pattern::kSpaceshipWeaponFire.data(),
					SFCF::Sig::Pattern::kSpaceshipWeaponFire.size());
			}

			if (const auto match = SFCF::Sig::FindUnique(sigStr, "ShipTriggers")) {
				return TryInstallAt(*match);
			}

			if (const auto viaId = SFCF::Sig::TryID(cfg.FireHookID(), "ShipTriggers")) {
				return TryInstallAt(*viaId);
			}

			REX::WARN("[ShipTriggers] SpaceshipWeapon::Fire not located; fire hook skipped.");
			return false;
		}
	}

	bool OnShipWeaponFire(const FireEvent& a_event, bool prepaid)
	{
		FireEvent event = a_event;
		ActorBridge::EnrichFireEvent(event);
		// Includes the fallback WeaponFiredEvent and scripted organ casts.
		if (ResourceDrain::IsSurfaceBond(event.shipRef)) return false;
		if (event.shipRef) CMT::Living::Fire(event.shipRef->GetFormID());

		if (event.shipRef && event.target) {
			ShipEntity::NoteHostile(event.shipRef, event.target);
		}

		auto& cfg = Config::Get();
		if (!cfg.Enabled() || !event.weaponForm) {
			return false;
		}

		const auto binding = cfg.BindingFor(event.weaponForm->GetFormID());
		if (!binding) {
			return false;
		}

		const auto fail = Requirements::Check(
			event,
			*binding,
			cfg.Requirements(),
			cfg.PerkIntegration(),
			cfg.Biometal(),
			cfg.ShipCast());
		if (fail != Requirements::FailReason::None) {
			REX::DEBUG("[ShipTriggers] blocked: {}", Requirements::ReasonText(fail));
			return false;
		}

		const auto shipID = event.shipRef ? static_cast<std::uint32_t>(event.shipRef->GetFormID()) : 0u;

		auto& chance = ChanceSystem::Get();
		if (!chance.IsOffCooldown(shipID, binding->powerFormID)) {
			return false;
		}

		float rollChance = binding->baseChancePercent;
		if (event.shipHullPercent < 0.25f) {
			rollChance += cfg.LowHullBonusChance();
		}
		if (!chance.Roll(rollChance)) {
			return false;
		}

		const auto profile = Stats::Build(event.pilot, event.gunner, event.shipRef);
		const bool arcane = ResourceDrain::UsesArcaneResource(*binding);
		auto       params = Scaling::Compute(profile, cfg.Scaling(), arcane);

		if (event.shipRef) {
			ShipEntity::NotifyHull(event.shipRef, event.shipHullPercent);
		}

		ShotCompile compile{};
		if (arcane && event.shipRef && cfg.Organs().enabled) {
			compile = ShipEntity::CompileShot(event.shipRef, *binding, params);
			if (compile.misfire) {
				ShipEntity::CommitShot(event.shipRef, compile);
				REX::DEBUG("[ShipTriggers] organ misfire (I={:.2f})", ShipEntity::Instability(event.shipRef));
				return false;
			}
			params.damage *= compile.damageMul;
			params.radius *= compile.radiusMul;
			params.duration *= compile.durationMul;
			params.material = compile.material;
			params.overlayMat = compile.overlayMat;
			params.instability = ShipEntity::Instability(event.shipRef);
			params.projectileVelMul = compile.projectileVelMul;
			params.voidPhase = compile.voidPhase;
			params.seeking = compile.seeking;
			params.twinBolt = compile.twinBolt;
			params.radialDual = compile.radialDual;
			params.lifeScale = compile.lifeScale;
			params.hexOffsetX = compile.hexOffsetX;
			params.hexOffsetY = compile.hexOffsetY;
			params.extraHexes = compile.extraHexes;
			params.sphereCharges = 1u + compile.extraHexes;
			params.surge = compile.surge;
			params.parasitic = compile.parasitic;
		}

		if (arcane) {
			const float misfire = Scaling::InstabilityFailPercent(profile, cfg.Scaling(), true);
			if (misfire > 0.0f && chance.Roll(misfire)) {
				REX::DEBUG("[ShipTriggers] arcane misfire ({:.0f}%)", misfire);
				return false;
			}
		}

		const float extra = prepaid ? 0.f : binding->shipPowerCost;
		if (extra > 0.f && !ResourceDrain::SpendShipPower(event.shipRef,extra)) return false;
		if (!ResourceDrain::Apply(event, *binding, cfg.Requirements())) {
			if (extra > 0.f) ResourceDrain::RefundShipPower(event.shipRef,extra);
			return false;
		}

		float cooldown = Scaling::CooldownSeconds(binding->cooldownSeconds, profile, cfg.Scaling(), arcane);
		if (compile.cooldownMul > 0.0f) {
			cooldown *= compile.cooldownMul;
		}
		if (PowersBridge::CastWeaponPower(event, *binding, params)) {
			chance.SetCooldown(shipID, binding->powerFormID, cooldown);
			if (event.shipRef && cfg.Organs().enabled) {
				ShipEntity::CommitShot(event.shipRef, compile);
				if (arcane) {
					const auto slot = ShipEntity::ReserveSecondary(event.shipRef);
					if (!slot.empty()) {
						auto device = params;
						device.gravityField = device.deploySphere = false;
						device.deployMine = slot == "Mines";
						device.deployTurret = slot == "Hardpoint";
						device.deployAlly = slot == "Companion";
						device.deployBrood = slot == "Brood";
						device.extraHexes = 0;
						device.sphereCharges = 1;
						const bool valid = device.deployMine || device.deployTurret || device.deployAlly || device.deployBrood;
						ShipEntity::FinishSecondary(event.shipRef, valid && PowersBridge::CastWeaponPower(event, *binding, device));
					}
				}
				auto hexParams = params;
				for (std::uint32_t hex = 0; hex < compile.extraHexes; ++hex) {
					if (compile.twinBolt) {
						hexParams.hexOffsetX = (hex % 2 == 0 ? -18.0f : 18.0f);
						hexParams.hexOffsetY = 0.0f;
					} else if (compile.radialDual) {
						const float ang = (static_cast<float>(hex) / std::max(1.0f, static_cast<float>(compile.extraHexes))) * 6.2831853f;
						hexParams.hexOffsetX = std::cos(ang) * (hex < compile.extraHexes / 2 ? 28.0f : 52.0f);
						hexParams.hexOffsetY = std::sin(ang) * (hex < compile.extraHexes / 2 ? 28.0f : 52.0f);
						hexParams.damage = params.damage * (hex < compile.extraHexes / 2 ? 1.0f : 0.50f);
					} else {
						hexParams.hexOffsetX = params.hexOffsetX;
						hexParams.hexOffsetY = params.hexOffsetY;
						hexParams.damage = params.damage;
					}
					PowersBridge::CastWeaponPower(event, *binding, hexParams);
				}
				if (compile.parasitic && event.target && event.shipRef) {
					const float leech = params.damage * cfg.Organs().parasiticLeech;
					if (auto* victim = event.target->As<RE::Actor>()) {
						ARC::MaterialFx::Wound(victim, leech, compile.material);
					} else {
						ARC::MaterialFx::HitWorld(event.target->GetPosition(), compile.material, 48.0f, leech);
					}
					ShipEntity::LeechToHull(event.shipRef, leech);
				}
			}
			REX::INFO(
				"[ShipTriggers] ship {:#x} weapon {:#x} cast {} {} ({}) (chance {:.0f}% hex={} class={})",
				shipID,
				event.weaponForm->GetFormID(),
				SchoolName(binding->school),
				binding->powerEditorID.empty() ? "(unresolved)" : binding->powerEditorID,
				WeaponCompiler::ClassName(compile.weaponClass),
				rollChance,
				1u + compile.extraHexes,
				static_cast<unsigned>(compile.weaponClass));
			return true;
		}
		if (extra > 0.f) ResourceDrain::RefundShipPower(event.shipRef,extra);
		return false;
	}

	bool Install()
	{
		const auto& cfg = Config::Get();
		bool          installed = false;

		// The probe is diagnostic and deliberately runs even when casting is
		// disabled, so the fire path can be confirmed before any gameplay
		// behaviour is switched on.
		if (cfg.FireHookProbe() || cfg.Enabled()) {
			installed = TryInstallFireProbe() || installed;
		}

		if (!g_probeInstalled && cfg.UseWeaponFiredEventFallback()) {
			installed = InstallWeaponFiredEventSink() || installed;
		}

		if (!installed) {
			REX::WARN(
				"[ShipTriggers] no fire hook active. The compiled fire signature did not "
				"match uniquely, and Address Library was unavailable or the ID prologue "
				"changed. Set [Hooks] UseWeaponFiredEventFallback=1 as a fallback.");
		}

		return installed;
	}
}
