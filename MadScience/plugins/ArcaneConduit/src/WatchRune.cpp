#include "WatchRune.h"
#include "Muzzle.h"

#include "PlaceAim.h"
#include "WorldRay.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Havok.h"
#include "Kinetics.h"
#include "Targeting.h"
#include "Travel.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace ARC::WatchRune
{
	namespace
	{

		struct Unit
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			RE::TESFormID              meshRef{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			float                      speed{ 0.0f };
			float                      radius{ 1.7f };
			float                      damage{ 18.0f };
			float                      remaining{ 6.0f };
			float                      tickAcc{ 0.0f };
			float                      armLeft{ 0.0f };
			std::uint32_t              loopSound{ 0 };
			std::uint32_t              material{ 0 };
			bool                       flying{ false };
			bool                       payload{ false };
		};

		std::vector<Unit> g_live;
		std::vector<RE::TESFormID> g_pendingMesh;

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().WatchRuneEnabled();
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			static std::unordered_map<RE::TESFormID, RE::TESFormID> cache;
			if (!a_spell) {
				return 0;
			}
			const auto key = a_spell->GetFormID();
			if (const auto it = cache.find(key); it != cache.end()) {
				return it->second;
			}
			RE::TESFormID resolved = 0;
			for (const auto& form : Config::Get().Forms()) {
				if (form.hazardEditorID.empty()) {
					continue;
				}
				auto* candidate = SFCF::Forms::ByEditorID(form.spellEditorID);
				if (!candidate || candidate->GetFormID() != key) {
					continue;
				}
				if (auto* hazard = SFCF::Forms::ByEditorID(form.hazardEditorID)) {
					resolved = hazard->GetFormID();
				} else {
					REX::WARN("[WatchRune] hazard '{}' missing for '{}'.",
						form.hazardEditorID, form.displayName);
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += 1.1f;  // chest height, metres
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}

		void StopLoop(Unit& a_u)
		{
			if (a_u.loopSound) {
				Audio::Stop(a_u.loopSound);
				a_u.loopSound = 0;
			}
		}

		void DiscardMesh(Unit& a_u)
		{
			if (a_u.meshRef) {
				if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_u.meshRef)) {
					(void)VmBridge::DeleteConstruct(ref);
				}
				a_u.meshRef = 0;
			}
		}

		void MoveMesh(Unit& a_u)
		{
			if (!a_u.meshRef) {
				return;
			}
			auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_u.meshRef);
			if (!ref) {
				a_u.meshRef = 0;
				return;
			}
			ref->data.location = a_u.pos;
			const auto lock = ref->loadedData.LockRead();
			const auto* data = *lock;
			if (!data || !data->data3D) {
				return;
			}
			auto* root = data->data3D.get();
			if (auto* parent = root->parent) {
				RE::NiTransform world = root->world;
				world.translate = a_u.pos;
				root->local = parent->world.Inverse() * world;
			} else {
				root->local.translate = a_u.pos;
			}
			root->world.translate = a_u.pos;
			ref->Set3DUpdateFlag(1u);
		}

		void Dump(Unit& a_u, RE::Actor* a_caster)
		{
			StopLoop(a_u);
			DiscardMesh(a_u);
			Audio::Play("watchrune_break", a_u.pos, false);
			VisualFx::OverlayBurst(a_u.pos, a_u.material, 0.55f);
			if (a_caster) {
				for (auto id : a_u.payloads) {
					if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
						// Docked payloads land where the unit ended, on the actors there;
						// only a self spell goes to the caster (it used to be every payload:
						// fire and hazards on the player). World units are metres.
						if (Targeting::IsSelfSpell(payload)) {
							(void)VmBridge::CastSpell(a_caster, payload, a_caster);
						} else {
							for (auto* victim : Targeting::ActorsNearPoint(a_caster, a_u.pos, 3.0f, a_caster)) {
								(void)VmBridge::CastSpell(a_caster, payload, victim);
							}
						}
					}
				}
			}
			Triggers::ReportImpact();
		}

		void TickHostiles(Unit& a_u, RE::Actor* a_caster, float a_damage)
		{
			if (!a_caster || a_damage <= 0.0f) {
				return;
			}
			const auto victims = Targeting::ActorsNearPoint(
				a_caster, a_u.pos, a_u.radius, a_caster);
			for (auto* victim : victims) {
				if (!victim || !victim->IsHostileToActor(a_caster)) {
					continue;
				}
				Kinetics::ApplyDamage(victim, a_damage);
				Kinetics::Track(victim, a_caster);
				(void)Havok::Impulse(victim, a_u.dir * (a_damage * 0.35f));
				VisualFx::OverlayBurst(victim->GetPosition(), a_u.material, 0.18f);
			}
		}
	}

	void BindMesh(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || g_live.empty()) {
			return;
		}
		auto& unit = g_live.back();
		if (unit.meshRef) {
			return;
		}
		unit.meshRef = a_ref->GetFormID();
		unit.pos = a_ref->data.location;
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell || !Enabled()) {
			return false;
		}
		const auto& cfg = Config::Get();
		const std::uint32_t emitters = std::max(1u, a_projectiles);
		const float fatten = std::sqrt(static_cast<float>(emitters));

		while (g_live.size() + 1 > cfg.WatchRuneMaxLive() && !g_live.empty()) {
			auto* oldest = g_live.front().caster ?
				RE::TESForm::LookupByID<RE::Actor>(g_live.front().caster) : nullptr;
			Dump(g_live.front(), oldest);
			g_live.erase(g_live.begin());
		}

		Unit unit;
		unit.caster = a_caster->GetFormID();
		unit.spell = a_spell->GetFormID();
		unit.material = Construct::LastMaterial();
		unit.damage = cfg.WatchRuneDamage() * fatten;
		unit.radius = cfg.WatchRuneRadius() * fatten;
		unit.remaining = cfg.FormLifeSeconds(a_spell) >= 0.25f ?
			cfg.FormLifeSeconds(a_spell) : cfg.WatchRuneDuration();
		unit.armLeft = cfg.WatchRuneArmTime();
		unit.flying = cfg.WatchRuneFlying();
		unit.payload = cfg.WatchRunePayloadOnly();
		unit.pos = a_caster->GetPosition();
		unit.pos.z += cfg.WatchRuneLaunchHeight();
		unit.pos = Muzzle::From(a_caster, unit.pos);
		unit.dir = AimFrom(a_caster, unit.pos);
		unit.speed = cfg.WatchRuneSpeed();

		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					unit.payloads.push_back(payload->GetFormID());
				}
			}
		}

		if (unit.payload) {
			// Payload-only: hang effect on caster briefly / mark for TryProc.
			unit.flying = false;
			unit.remaining = std::max(unit.remaining, 4.0f);
			Audio::Play("watchrune_spawn", unit.pos, false);
			VisualFx::OverlayBurst(unit.pos, unit.material, 0.35f);
			g_live.push_back(std::move(unit));
			return true;
		}

		if (!unit.flying) {
			// Where the player aims (world ray), then the combat target, then a point along the aim.
			RE::NiPoint3 aimed;
			if (a_caster->IsPlayerRef() && PlaceAim::TakePoint(aimed)) {
				unit.pos = aimed;  // the two-pull aim marker
			} else if (a_caster->IsPlayerRef() &&
				WorldRay::AimPoint(a_caster, cfg.WatchRunePlaceRange() * 1.5f, aimed)) {
				unit.pos = aimed;
			} else if (auto* target = Targeting::CombatTarget(a_caster)) {
				unit.pos = target->GetPosition();
			} else {
				unit.pos = unit.pos + (unit.dir * (cfg.WatchRunePlaceRange()));
			}
			unit.speed = 0.0f;
		}

		if (const auto hazard = HazardFor(a_spell)) {
			if (unit.flying) {
				(void)VmBridge::PlaceTrackedHazardAt(hazard, a_caster, unit.pos);
			} else {
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, unit.pos);
			}
		}

		Audio::Play("watchrune_spawn", unit.pos, false);
		VisualFx::OverlayBurst(unit.pos, unit.material, 0.55f);
		unit.loopSound = Audio::Play("watchrune_loop", unit.pos, true);
		Construct::Spawn(a_caster, unit.remaining);
		g_live.push_back(std::move(unit));
		return true;
	}

	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !Enabled()) {
			return;
		}
		// Payload hang: brief caster aura until TryProc / timeout.
		Unit unit;
		unit.caster = a_caster->GetFormID();
		unit.pos = a_caster->GetPosition();
		unit.material = Construct::LastMaterial();
		unit.remaining = 8.0f;
		unit.payload = true;
		unit.radius = Config::Get().WatchRuneRadius();
		unit.damage = Config::Get().WatchRuneDamage() *
			std::sqrt(static_cast<float>(std::max(1u, a_projectiles)));
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload) {
					unit.payloads.push_back(payload->GetFormID());
				}
			}
		}
		Audio::Play("watchrune_spawn", unit.pos, false);
		g_live.push_back(std::move(unit));
	}

	void TryProc(const RE::NiPoint3& a_pos)
	{
		if (g_live.empty()) {
			return;
		}
		for (auto& unit : g_live) {
			if (!unit.payload) {
				continue;
			}
			unit.pos = a_pos;
			auto* caster = unit.caster ?
				RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
			Audio::Play("watchrune_hit", a_pos, false);
			VisualFx::OverlayBurst(a_pos, unit.material, 0.45f);
			TickHostiles(unit, caster, unit.damage);
			unit.remaining = 0.0f;
		}
	}

	void Update(float a_seconds)
	{
		if (g_live.empty() || a_seconds <= 0.0f) {
			return;
		}
		const auto& cfg = Config::Get();
		for (auto it = g_live.begin(); it != g_live.end();) {
			auto& unit = *it;
			auto* caster = unit.caster ?
				RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
			unit.remaining -= a_seconds;
			if (unit.armLeft > 0.0f) {
				unit.armLeft = std::max(0.0f, unit.armLeft - a_seconds);
			}

			if (unit.flying && unit.speed > 0.0f) {
				unit.pos = unit.pos + (unit.dir * (unit.speed * a_seconds));
				MoveMesh(unit);
				if (caster) {
					TickHostiles(unit, caster, unit.damage * a_seconds * 2.0f);
				}
			} else if (!unit.payload && unit.armLeft <= 0.0f) {
				unit.tickAcc += a_seconds;
				if (unit.tickAcc >= cfg.WatchRuneTickInterval()) {
					unit.tickAcc = 0.0f;
					Audio::Play("watchrune_hit", unit.pos, false);
					TickHostiles(unit, caster, unit.damage);
				}
			}

			if (unit.payload && caster) {
				unit.pos = caster->GetPosition();
			}

			if (!caster || unit.remaining <= 0.0f) {
				Dump(unit, caster);
				it = g_live.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	void Collapse()
	{
		for (auto& unit : g_live) {
			auto* caster = unit.caster ?
				RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
			Dump(unit, caster);
		}
		g_live.clear();
	}

	void Clear()
	{
		for (auto& unit : g_live) {
			StopLoop(unit);
			DiscardMesh(unit);
		}
		g_live.clear();
	}
}
