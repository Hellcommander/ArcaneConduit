#include "Portal.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "Motion.h"
#include "Overheat.h"
#include "PlaceAim.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::Portal
{
	namespace
	{
		enum class Flavor : std::uint8_t
		{
			kRift,
			kVoid,
			kTemporal,
			kPlasma,
			kNanite
		};

		struct Instance
		{
			Flavor                     flavor{ Flavor::kRift };
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			float                      radius{ 0.0f };
			float                      energy{ 0.0f };
			float                      durability{ 0.0f };
			float                      remaining{ 0.0f };
			float                      sinceTick{ 0.0f };
			float                      sinceEject{ 0.0f };
			float                      sinceSpawn{ 0.0f };
			float                      instability{ 0.0f };
			float                      absorbed{ 0.0f };
			std::uint32_t              stack{ 1 };
			bool                       snapped{ false };
			bool                       echoed{ false };
			bool                       screamed{ false };
			bool                       surged{ false };
			std::uint32_t              loopSound{ 0 };
		};

		std::vector<Instance> g_live;

		[[nodiscard]] std::string FoldEdid(RE::SpellItem* a_spell)
		{
			const char* raw = a_spell ? a_spell->GetFormEditorID() : nullptr;
			std::string s = raw ? raw : "";
			constexpr std::string_view kPrefix = "Arc_Spell_";
			if (s.size() > kPrefix.size() && s.compare(0, kPrefix.size(), kPrefix) == 0) {
				s.erase(0, kPrefix.size());
			}
			for (char& c : s) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return s;
		}

		[[nodiscard]] Flavor FlavorOf(RE::SpellItem* a_spell)
		{
			const auto key = FoldEdid(a_spell);
			if (key == "voidmaw" || key.find("void") != std::string::npos) {
				return Flavor::kVoid;
			}
			if (key == "temporalfraction" || key.find("temporal") != std::string::npos) {
				return Flavor::kTemporal;
			}
			if (key == "plasmabreach" || key.find("plasma") != std::string::npos) {
				return Flavor::kPlasma;
			}
			if (key == "nanitegate" || key.find("nanite") != std::string::npos) {
				return Flavor::kNanite;
			}
			return Flavor::kRift;
		}

		[[nodiscard]] float PullScale(Flavor a_flavor)
		{
			switch (a_flavor) {
			case Flavor::kVoid:
				return 1.35f;
			case Flavor::kTemporal:
				return 0.55f;
			case Flavor::kPlasma:
				return 0.85f;
			case Flavor::kNanite:
				return 0.90f;
			case Flavor::kRift:
			default:
				return 1.00f;
			}
		}

		[[nodiscard]] float TickScale(Flavor a_flavor)
		{
			switch (a_flavor) {
			case Flavor::kVoid:
				return 1.25f;
			case Flavor::kPlasma:
				return 1.40f;
			case Flavor::kNanite:
				return 1.10f;
			default:
				return 1.00f;
			}
		}

		[[nodiscard]] RE::NiPoint3 AimFlat(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto dir = target->GetPosition() - a_origin;
				dir.z = 0.0f;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const auto  angle = a_caster->GetAngle();
			const float yaw = -angle.z;
			RE::NiPoint3 dir{ std::sin(yaw), std::cos(yaw), 0.0f };
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] RE::NiPoint3 Placement(RE::Actor* a_caster, bool a_air)
		{
			const auto& cfg = Config::Get();
			// Two-pull aim marker (PlaceAim): the confirmed floor point wins.
			if (RE::NiPoint3 marked; PlaceAim::TakePoint(marked)) {
				marked.z += a_air ? cfg.PortalLaunchHeight() : 0.0f;
				return marked;
			}
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto pos = target->GetPosition();
				if (a_air) {
					pos.z += cfg.PortalLaunchHeight();
				}
				return pos;
			}
			auto pos = a_caster->GetPosition();
			pos.z += a_air ? cfg.PortalLaunchHeight() : 0.11f;
			return pos + (AimFlat(a_caster, pos) * 6.0f);  // metres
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
					REX::WARN(
						"[Portal] '{}' names hazard '{}', which is not in the load order.",
						form.displayName,
						form.hazardEditorID);
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
		}

		void ApplyPayloads(RE::Actor* a_caster, const Instance& a_inst, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_inst.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_inst.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_inst.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void PullIn(Instance& a_inst, RE::Actor* a_caster, RE::Actor* a_victim, float a_seconds)
		{
			auto dir = a_inst.pos - a_victim->GetPosition();
			const float dist = dir.Unitize();
			if (dist <= 0.014f) {
				return;
			}
			const auto& cfg = Config::Get();
			const float falloff = a_inst.radius > 0.0f
				? std::clamp(1.0f - (dist / a_inst.radius), 0.0f, 1.0f)
				: 1.0f;
			const float force = cfg.PortalPull() * PullScale(a_inst.flavor) * falloff *
			                    a_seconds * static_cast<float>(a_inst.stack);
			if (force <= 0.0f) {
				return;
			}
			(void)Motion::Limp(a_victim);
			const auto yank = Kinetics::Solve(
				Kinetics::MassOf(a_victim),
				dist,
				0.70f,
				cfg.ChainMaxSpeed(),
				a_inst.stack);
			if (!Motion::Push(a_victim, dir * yank.speed * falloff * PullScale(a_inst.flavor))) {
				(void)Motion::Yank(a_victim, a_caster, force);
			}
			Triggers::SampleTension(yank.speed);
			Construct::StoreEnergy(yank.energy);
			a_inst.energy += yank.energy * 0.15f;
			a_inst.absorbed += Kinetics::MassOf(a_victim) * a_seconds;
			Kinetics::Track(a_victim, a_caster);
		}

		void Eject(Instance& a_inst, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			auto dir = a_victim->GetPosition() - a_inst.pos;
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
			}
			const auto& cfg = Config::Get();
			(void)Motion::Limp(a_victim);
			if (!Motion::Push(a_victim, dir * cfg.PortalEjectSpeed())) {
				(void)Motion::Shove(
					a_caster,
					a_victim,
					std::clamp(cfg.PortalEjectSpeed() * 1.4f, 1.0f, 20.0f));  // m/s -> 1-20 shove force
			}
			Kinetics::Track(a_victim, a_caster);
		}

		void Blast(RE::Actor* a_caster, Instance& a_inst, float a_energy, bool a_outward)
		{
			const auto& cfg = Config::Get();
			float       scale = 1.0f;
			if (a_inst.flavor == Flavor::kVoid) {
				scale = 1.20f;
			} else if (a_inst.flavor == Flavor::kPlasma) {
				scale = 1.15f;
			}
			const float damage = std::min(a_energy * cfg.PortalEnergyToDamage() * scale, cfg.PortalMaxDamage());
			if (damage < 1.0f) {
				return;
			}
			const float radius = std::clamp(1.7f + damage * 0.014f, 1.15f, 10.0f);  // metres
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_inst.pos,
				radius,
				cfg.PortalHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				const float share = 1.0f - std::clamp(
					a_inst.pos.GetDistance(victim->GetPosition()) / radius, 0.0f, 1.0f);
				if (share <= 0.0f) {
					continue;
				}
				Kinetics::ApplyDamage(victim, damage * share);
				ApplyPayloads(a_caster, a_inst, victim);
				if (a_outward) {
					Eject(a_inst, a_caster, victim);
				} else {
					PullIn(a_inst, a_caster, victim, 0.20f);
				}
			}
			Triggers::ReportImpact();
			Construct::Wound(cfg.ConstructTriggerStress());
		}

		// Spends potential and durability for a trigger. False if the hole
		// just collapsed and the caller must dump leftover energy.
		[[nodiscard]] bool SpendTrigger(Instance& a_inst, float a_energyFrac)
		{
			const auto& cfg = Config::Get();
			const float cost = a_inst.energy * std::clamp(a_energyFrac, 0.0f, 1.0f);
			if (a_inst.energy < cost) {
				return true;
			}
			a_inst.energy = std::max(0.0f, a_inst.energy - cost);
			a_inst.durability -= cfg.PortalTriggerDrain();
			Construct::Wound(cfg.ConstructTriggerStress());
			return a_inst.durability > 0.0f;
		}

		void DumpInst(RE::Actor* a_caster, Instance& a_inst, bool a_full)
		{
			Audio::Play("portal_collapse", a_inst.pos, false);
			Audio::Release(a_inst.loopSound);
			const float energy = a_full ? a_inst.energy : a_inst.energy * 0.12f;
			if (!a_caster) {
				Construct::Dump(Essence::PlayerActor(), a_inst.pos, 0.0f, energy);
				a_inst.energy = 0.0f;
				return;
			}

			switch (a_inst.flavor) {
			case Flavor::kRift:
				Blast(a_caster, a_inst, energy, false);
				Blast(a_caster, a_inst, energy, true);
				break;
			case Flavor::kVoid:
				Blast(a_caster, a_inst, energy * 1.15f, true);
				break;
			case Flavor::kTemporal:
				Blast(a_caster, a_inst, energy, true);
				break;
			case Flavor::kPlasma:
				Blast(a_caster, a_inst, energy, true);
				break;
			case Flavor::kNanite:
				Blast(a_caster, a_inst, energy, true);
				(void)Overheat::Add(0.5f * static_cast<float>(a_inst.stack), 1.0f, true);
				break;
			}
			a_inst.energy = 0.0f;
		}

		// Returns false when the rupture collapsed mid-tick.
		[[nodiscard]] bool TickFlux(Instance& a_inst, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_inst.pos,
				a_inst.radius,
				cfg.PortalHurtsCaster() ? nullptr : a_caster);

			a_inst.sinceTick += a_seconds;
			const bool pay = a_inst.sinceTick >= cfg.PortalTickInterval();
			if (pay) {
				a_inst.sinceTick = 0.0f;
				Triggers::ReportImpact();
			}

			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				PullIn(a_inst, a_caster, victim, a_seconds);
				if (pay) {
					const float damage = std::min(
						a_inst.energy * cfg.PortalEnergyToDamage() * cfg.PortalTickInterval() *
							0.35f * TickScale(a_inst.flavor),
						cfg.PortalMaxDamage());
					Kinetics::ApplyDamage(victim, damage);
					ApplyPayloads(a_caster, a_inst, victim);
				}
			}

			a_inst.instability += cfg.PortalInstabilityRate() * a_seconds *
			                      (1.0f + a_inst.absorbed * 0.02f);
			if (a_inst.flavor == Flavor::kVoid) {
				a_inst.instability += a_seconds * 0.20f;
			}

			a_inst.sinceEject += a_seconds;
			if (a_inst.absorbed >= cfg.PortalEjectMass() &&
			    a_inst.sinceEject >= cfg.PortalEjectInterval()) {
				a_inst.sinceEject = 0.0f;
				a_inst.absorbed *= 0.35f;
				if (!SpendTrigger(a_inst, 0.18f)) {
					return false;
				}
				for (auto* victim : caught) {
					if (victim) {
						Eject(a_inst, a_caster, victim);
					}
				}
				Audio::Play("portal_eject", a_inst.pos, false);
			}

			if (a_inst.instability >= cfg.PortalFluxThreshold()) {
				a_inst.instability *= 0.30f;
				if (!SpendTrigger(a_inst, 0.22f)) {
					return false;
				}
				Blast(a_caster, a_inst, a_inst.energy, true);
				Audio::Play("portal_flux", a_inst.pos, false);
			}

			if (!a_inst.snapped && a_inst.energy >= cfg.PortalSnapEnergy()) {
				a_inst.snapped = true;
				if (!SpendTrigger(a_inst, 0.28f)) {
					return false;
				}
				Blast(a_caster, a_inst, a_inst.energy, false);
				Blast(a_caster, a_inst, a_inst.energy, true);
				Audio::Play("portal_snap", a_inst.pos, false);
			}

			if (a_inst.flavor == Flavor::kTemporal && !a_inst.echoed &&
			    a_inst.sinceSpawn >= cfg.PortalEchoDelay()) {
				a_inst.echoed = true;
				if (!SpendTrigger(a_inst, 0.12f)) {
					return false;
				}
				for (auto* victim : caught) {
					if (victim) {
						ApplyPayloads(a_caster, a_inst, victim);
					}
				}
				Triggers::ReportImpact();
				Audio::Play("portal_echo", a_inst.pos, false);
			}

			if (a_inst.flavor == Flavor::kVoid && !a_inst.screamed &&
			    a_inst.durability <= cfg.PortalDurability() * 0.25f) {
				a_inst.screamed = true;
				if (!SpendTrigger(a_inst, 0.20f)) {
					return false;
				}
				Blast(a_caster, a_inst, a_inst.energy, true);
				Audio::Play("portal_scream", a_inst.pos, false);
			}

			if (a_inst.flavor == Flavor::kNanite && !a_inst.surged &&
			    a_inst.absorbed >= cfg.PortalEjectMass() * 0.80f) {
				a_inst.surged = true;
				if (!SpendTrigger(a_inst, 0.16f)) {
					return false;
				}
				(void)Overheat::Add(0.8f * static_cast<float>(a_inst.stack), 1.0f, true);
				Blast(a_caster, a_inst, a_inst.energy, true);
				Audio::Play("portal_surge", a_inst.pos, false);
			}

			if (a_inst.flavor == Flavor::kPlasma && pay) {
				Construct::Wound(cfg.ConstructTriggerStress() * 0.25f);
			}

			return a_inst.durability > 0.0f;
		}

		bool OpenOne(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const RE::NiPoint3&                a_pos,
			float                              a_share,
			const std::vector<RE::SpellItem*>* a_payloads)
		{
			const auto& cfg = Config::Get();
			Instance    inst;
			inst.flavor = FlavorOf(a_spell);
			inst.caster = a_caster->GetFormID();
			inst.spell = a_spell->GetFormID();
			inst.stack = 1;
			inst.pos = a_pos;
			inst.radius = cfg.PortalRadius();
			inst.energy = 260.0f * std::max(0.25f, a_share);
			inst.durability = cfg.PortalDurability();
			inst.remaining = cfg.PortalDuration();
			if (inst.flavor == Flavor::kVoid) {
				inst.remaining *= 0.65f;
				inst.energy *= 1.15f;
				inst.durability *= 0.65f;
			} else if (inst.flavor == Flavor::kTemporal) {
				inst.remaining *= 1.35f;
				inst.durability *= 1.35f;
			} else if (inst.flavor == Flavor::kNanite) {
				inst.remaining *= 1.25f;
				inst.durability *= 1.25f;
			}

			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						inst.payloads.push_back(payload->GetFormID());
					}
				}
			}

			g_live.push_back(std::move(inst));
			auto& live = g_live.back();
			Audio::Play("portal_open", live.pos, false);
			switch (live.flavor) {
			case Flavor::kRift:
				Audio::Play("portal_rift", live.pos, false);
				break;
			case Flavor::kVoid:
				Audio::Play("portal_void", live.pos, false);
				break;
			case Flavor::kTemporal:
				Audio::Play("portal_temporal", live.pos, false);
				break;
			case Flavor::kPlasma:
				Audio::Play("portal_plasma", live.pos, false);
				break;
			case Flavor::kNanite:
				Audio::Play("portal_nanite", live.pos, false);
				break;
			}
			live.loopSound = Audio::Play("portal_loop", live.pos, true);
			return true;
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		if (!cfg.PortalEnabled()) {
			return false;
		}

		const auto  stack = std::max<std::uint32_t>(1, a_projectiles);
		const auto  chain = std::min<std::uint32_t>(stack, 3u);
		const float share = static_cast<float>(stack) / static_cast<float>(chain);
		const bool  air = Targeting::CombatTarget(a_caster) == nullptr;
		auto        origin = Placement(a_caster, air);
		const auto  dir = AimFlat(a_caster, origin);
		const float spacing = cfg.PortalRadius() * 0.85f;

		for (std::uint32_t i = 0; i < chain; ++i) {
			if (g_live.size() >= cfg.PortalMaxLive()) {
				auto& oldest = g_live.front();
				auto* caster = oldest.caster ? RE::TESForm::LookupByID<RE::Actor>(oldest.caster) : nullptr;
				DumpInst(caster, oldest, true);
				g_live.erase(g_live.begin());
			}
			auto pos = origin + (dir * (spacing * static_cast<float>(i)));
			OpenOne(a_caster, a_spell, pos, share, a_payloads);
		}

		if (const auto hazard = HazardFor(a_spell)) {
			auto* anchor = Targeting::CombatTarget(a_caster);
			if (anchor) {
				(void)VmBridge::PlaceHazard(hazard, anchor);
			} else {
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, origin);
			}
		}

		Construct::SpawnAt(a_caster, origin, cfg.PortalDuration());
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Portal] '{}' x{} chain {} for {:.1f}s.",
				a_spell->GetFullName(),
				stack,
				chain,
				cfg.PortalDuration());
		}
		return !g_live.empty();
	}

	void Update(float a_seconds)
	{
		if (g_live.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		for (auto it = g_live.begin(); it != g_live.end();) {
			auto& inst = *it;
			auto* caster = inst.caster ? RE::TESForm::LookupByID<RE::Actor>(inst.caster) : nullptr;
			if (!caster) {
				Audio::Release(inst.loopSound);
				Construct::Dump(Essence::PlayerActor(), inst.pos, 0.0f, inst.energy);
				it = g_live.erase(it);
				continue;
			}

			const float tax = cfg.PortalEssencePerSecond() * a_seconds *
			                  static_cast<float>(std::max<std::uint32_t>(1, inst.stack));
			if (tax > 0.0f && !Essence::Spend(caster, tax)) {
				DumpInst(caster, inst, true);
				it = g_live.erase(it);
				continue;
			}

			inst.remaining -= a_seconds;
			inst.sinceSpawn += a_seconds;
			if (inst.remaining <= 0.0f || inst.durability <= 0.0f) {
				DumpInst(caster, inst, true);
				it = g_live.erase(it);
				continue;
			}

			if (!TickFlux(inst, caster, a_seconds)) {
				DumpInst(caster, inst, true);
				it = g_live.erase(it);
				continue;
			}
			Audio::Move(inst.loopSound, inst.pos);
			++it;
		}
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	void Collapse()
	{
		const bool dump = Config::Get().ConstructSwapReleases();
		for (auto& inst : g_live) {
			auto* caster = inst.caster ? RE::TESForm::LookupByID<RE::Actor>(inst.caster) : nullptr;
			DumpInst(caster, inst, dump);
		}
		Clear();
	}

	void Clear()
	{
		for (auto& inst : g_live) {
			Audio::Release(inst.loopSound);
		}
		g_live.clear();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& inst : g_live) {
			total += std::max(0.0f, inst.energy);
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& inst : g_live) {
			const float slice = std::max(0.0f, inst.energy) * frac;
			inst.energy -= slice;
			taken += slice;
		}
		return taken;
	}
}
