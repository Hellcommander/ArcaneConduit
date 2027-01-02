#include "RE/T/TESObjectCELL.h"
#include "ElectricOrb.h"
#include "Muzzle.h"

#include "ArcPath.h"
#include "WeaveGrowth.h"
#include "AstralRuntime.h"
#include "WeaveSpatial.h"
#include "Audio.h"
#include "Config.h"
#include "FieldImpact.h"
#include "Construct.h"
#include "DevouringChaos.h"
#include "Essence.h"
#include "EnergyLeach.h"
#include "Groundburst.h"
#include "Field.h"
#include "GravityMatrix.h"
#include "Kinetics.h"
#include "LobbingGrenade.h"
#include "Liquid.h"
#include "MagmaOrb.h"
#include "MaterialFx.h"
#include "Meteorite.h"
#include "Motion.h"
#include "Overheat.h"
#include "Seeking.h"
#include "Spells.h"
#include "SpiralCold.h"
#include "Spirally.h"
#include "Twining.h"
#include "Targeting.h"
#include "Travel.h"
#include "Triggers.h"
#include "VmBridge.h"
#include "VisualFx.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"

#include "RE/A/Actor.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiPoint.h"
#include "RE/N/NiTransform.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::ElectricOrb
{
	namespace
	{
		enum class Mode : std::uint8_t
		{
			kArc,
			kNova,
			kPulse,
			kChain,
			kEmp
		};

		enum class HitFaction : std::uint8_t
		{
			kEnemy,
			kFriendly,
			kCaster,
			kNeutral
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Orb
		{
			WeaveGrowth::Leader leader{};
			unsigned relay{};
			float relayBudget{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Mode                       mode{ Mode::kArc };
			RE::NiPoint3               pos;
			RE::NiPoint3               dir;
			float                      mass{ 6.0f };
			float                      speed{ 280.0f };
			float                      radius{ 56.0f };
			float                      remaining{ 8.0f };
			float                      age{ 0.0f };
			float                      units{ 0.0f };
			float                      capacity{ 80.0f };
			float                      leak{ 1.2f };
			float                      arcRange{ 840.0f };
			float                      arcWait{ 0.0f };
			float                      pulseWait{ 0.0f };
			float                      instability{ 0.0f };
			std::uint32_t              chainLeft{ 0 };
			std::uint32_t              loopSound{ 0 };
			bool                       hitDischarge{ false };
			bool                       missilePulse{};
			bool                       empFired{ false };
			// FLP-shed plate fragment: contact physics + shell electric only.
			// Never runs Arc / Nova / Pulse / Chain / EMP.
			bool                       fragment{ false };
			float                      contactFill{ 0.0f };
			// Tracked Arc_Hazd_ElectricOrb REFR (proj_electricorb MULTI_MESH).
			RE::TESFormID              meshRef{ 0 };
			std::uint32_t              shellsBroken{ 0 };
			std::uint32_t              arcsBroken{ 0 };
			bool                       meshDiscovered{ false };
			bool                       hullCracked{ false };
			Construct::Charge          charge{};
			Seeking::Guidance          guide{};
			Spirally::Helix            helix{};
			RE::NiPoint3               center{};
			RE::TESFormID              twineId{ 0 };
			Travel::Motion             travel{};
			std::vector<Immune>        immune;
		};

		std::vector<Orb> g_orbs;
		std::vector<Orb> g_pending;
		// Terminal charge survives its source, but mesh handles, sound loops,
		// fragment emitters and construct payloads never migrate to the arc.
		struct Discharge {
			Orb arc{};
			unsigned cell{},target{};
			float time{2.f};
			bool emp{};
		};
		std::vector<Discharge> discharges;
		constexpr std::size_t maxDischarges=32;
		float            g_tickTravel{ 0.0f };
		RE::NiPoint3     g_lastImpact{};
		bool             g_haveImpact{ false };

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			const auto lower = [](unsigned char a_c) {
				return static_cast<char>(std::tolower(a_c));
			};
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool match = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					if (lower(static_cast<unsigned char>(a_hay[i + j])) !=
					    lower(static_cast<unsigned char>(a_needle[j]))) {
						match = false;
						break;
					}
				}
				if (match) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().ElectricEnabled();
		}

		[[nodiscard]] std::uint32_t PlasmaMat()
		{
			if (const auto id = FLP::Catalog::Lookup("plasma")) {
				return *id;
			}
			return static_cast<std::uint32_t>(FLP::Emit::Material::Plasma);
		}

		[[nodiscard]] std::uint32_t ShellMat()
		{
			if (const auto id = FLP::Catalog::Lookup("alloy")) {
				return *id;
			}
			return PlasmaMat();
		}

		constexpr float kChest = FromLegacyUnits(80.0f);

		[[nodiscard]] RE::NiPoint3 ChestOf(RE::Actor* a_actor)
		{
			auto p = a_actor->GetPosition();
			p.z += kChest;
			return p;
		}

		[[nodiscard]] std::vector<std::uint32_t> IgnoreOf(const Orb& a_orb)
		{
			std::vector<std::uint32_t> ids;
			ids.reserve(a_orb.immune.size());
			for (const auto& entry : a_orb.immune) {
				ids.push_back(entry.id);
			}
			return ids;
		}

		[[nodiscard]] float Kinetic(const Orb& a_orb)
		{
			const float authored = a_orb.speed * kLegacyUnitsPerMetre;
			return 0.5f * a_orb.mass * authored * authored;
		}

		[[nodiscard]] float Stored(const Orb& a_orb)
		{
			return a_orb.charge.potential + a_orb.units + Kinetic(a_orb);
		}

		[[nodiscard]] HitFaction FactionOf(RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_victim) {
				return HitFaction::kNeutral;
			}
			if (a_caster && a_victim == a_caster) {
				return HitFaction::kCaster;
			}
			if (a_caster && a_victim->IsHostileToActor(a_caster)) {
				return HitFaction::kEnemy;
			}
			if (a_caster && a_caster->IsPlayerRef()) {
				if (a_victim->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor)) {
					return HitFaction::kFriendly;
				}
			}
			return HitFaction::kNeutral;
		}

		[[nodiscard]] float DamageScale(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			switch (a_faction) {
			case HitFaction::kEnemy:
				return 1.0f;
			case HitFaction::kFriendly:
				return cfg.ElectricFriendlyDamage();
			case HitFaction::kCaster:
				return cfg.ElectricCasterDamage();
			default:
				return cfg.ElectricNeutralDamage();
			}
		}

		[[nodiscard]] bool ArcsAllowed(HitFaction a_faction)
		{
			if (Config::Get().ElectricArcsOnFriendly()) {
				return true;
			}
			return a_faction == HitFaction::kEnemy || a_faction == HitFaction::kNeutral;
		}

		[[nodiscard]] bool IsImmune(const Orb& a_orb, RE::TESFormID a_id)
		{
			return std::any_of(
				a_orb.immune.begin(),
				a_orb.immune.end(),
				[a_id](const Immune& a_e) { return a_e.id == a_id; });
		}

		void MakeImmune(Orb& a_orb, RE::TESFormID a_id, float a_seconds)
		{
			if (!a_id) {
				return;
			}
			for (auto& entry : a_orb.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_orb.immune.push_back({ a_id, a_seconds });
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
			Triggers::RememberHit(a_pos);
		}

		void StopLoop(Orb& a_orb)
		{
			if (a_orb.loopSound) {
				Audio::Release(a_orb.loopSound);
				a_orb.loopSound = 0;
			}
		}

		void DropTwine(Orb& a_orb)
		{
			if (a_orb.twineId) {
				Twining::OnLost(a_orb.twineId);
				a_orb.twineId = 0;
			}
		}

		[[nodiscard]] Mode ModeOf(
			RE::SpellItem*   a_spell,
			std::string_view a_hint)
		{
			if (ContainsI(a_hint, "EMP") || ContainsI(a_hint, "Overload") ||
			    ContainsI(a_hint, "Overcharge") || ContainsI(a_hint, "Shatter")) {
				return Mode::kEmp;
			}
			if (a_spell && a_spell->HasKeywordString(Targeting::kWellKeyword)) {
				return Mode::kEmp;
			}
			if (ContainsI(a_hint, "OnBreak") || ContainsI(a_hint, "Nova") ||
			    (a_spell && a_spell->HasKeywordString(Targeting::kBloomKeyword))) {
				return Mode::kNova;
			}
			if (ContainsI(a_hint, "OnTimer") || ContainsI(a_hint, "Pulse") ||
			    (a_spell && a_spell->HasKeywordString(Targeting::kFieldKeyword))) {
				return Mode::kPulse;
			}
			if (ContainsI(a_hint, "Chain") ||
			    (a_spell &&
			     (a_spell->HasKeywordString(Targeting::kHomingKeyword) ||
			      a_spell->HasKeywordString(Targeting::kClusterKeyword)))) {
				return Mode::kChain;
			}
			return Mode::kArc;
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += kChest;
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			return { 0.0f, 1.0f, 0.0f };
		}

		void Paint(Orb& a_orb, float a_energy)
		{
			auto radial = a_orb.dir;
			if (radial.Unitize() <= 0.0f) {
				radial = { 0.0f, 0.0f, 1.0f };
			}
			const float fill = std::clamp(a_orb.units / std::max(a_orb.capacity, 1.0f), 0.08f, 1.0f);
			const float radius = a_orb.radius * (0.72f + fill * 0.45f);
			Liquid::Stir(
				a_orb.pos,
				radius * 0.55f,
				radial * (a_orb.speed * 0.08f),
				a_energy * (0.35f + fill * 0.80f));
			VisualFx::Overlay(
				a_orb.pos,
				a_orb.dir,
				PlasmaMat(),
				a_orb.instability > 0.55f ? 6u : 3u,
				std::max(FromLegacyUnits(28.0f), a_orb.speed * 0.06f),
				0.12f + fill * 0.08f);
			VisualFx::Overlay(
				a_orb.pos,
				a_orb.dir,
				ShellMat(),
				2u,
				std::max(FromLegacyUnits(22.0f), a_orb.speed * 0.04f),
				0.10f);
		}

		void LeakSpray(Orb& a_orb)
		{
			auto up = a_orb.dir;
			if (up.Unitize() <= 0.0f) {
				up = { 0.0f, 0.0f, 1.0f };
			}
			(void)FLP::Emit::EmitAt(
				a_orb.pos.x,
				a_orb.pos.y,
				a_orb.pos.z,
				up.x,
				up.y,
				up.z,
				PlasmaMat(),
				3u,
				1.35f,
				0.10f);
		}

		[[nodiscard]] float FillOf(const Orb& a_orb)
		{
			if (a_orb.fragment) {
				return std::clamp(a_orb.contactFill, 0.0f, 1.0f);
			}
			return std::clamp(a_orb.units / std::max(a_orb.capacity, 1.0f), 0.0f, 1.0f);
		}

		[[nodiscard]] float HullIntegrity(const Orb& a_orb)
		{
			float fromDur = 1.0f;
			if (a_orb.charge.maxDurability > 0.0f) {
				fromDur = std::clamp(
					a_orb.charge.durability / a_orb.charge.maxDurability,
					0.0f,
					1.0f);
			}
			// Overcharge instability peels plates before the capacitor snaps.
			const float fromInst = 1.0f - std::clamp(a_orb.instability * 0.90f, 0.0f, 0.90f);
			return std::min(fromDur, fromInst);
		}

		[[nodiscard]] RE::TESObjectREFR* MeshOf(const Orb& a_orb)
		{
			if (!a_orb.meshRef) {
				return nullptr;
			}
			return RE::TESForm::LookupByID<RE::TESObjectREFR>(a_orb.meshRef);
		}

		[[nodiscard]] RE::NiAVObject* MeshRoot3D(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			const auto lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}

		// HAZD / REFR has no Actor::SetPosition vfunc. Match LiveProjectile:
		// write OBJ_REFR location, then keep the loaded 3D root in the same
		// world point so FLP segment bounds track the capacitor.
		void MoveMeshRef(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_pos)
		{
			if (!a_ref) {
				return;
			}
			a_ref->data.location = a_pos;
			auto* root = MeshRoot3D(a_ref);
			if (!root) {
				return;
			}
			if (auto* parent = root->parent) {
				RE::NiTransform world = root->world;
				world.translate = a_pos;
				root->local = parent->world.Inverse() * world;
			} else {
				root->local.translate = a_pos;
			}
			root->world.translate = a_pos;
			a_ref->Set3DUpdateFlag(1u);
		}

		void DiscardMesh(Orb& a_orb)
		{
			if (auto* ref = MeshOf(a_orb)) {
				(void)VmBridge::DeleteConstruct(ref);
			}
			a_orb.meshRef = 0;
			a_orb.meshDiscovered = false;
		}

		void EnsureMeshSegments(Orb& a_orb, RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return;
			}
			if (!a_orb.meshDiscovered || !FLP::Morph::HasSegments(a_ref)) {
				(void)FLP::Morph::Discover(a_ref);
				a_orb.meshDiscovered = FLP::Morph::HasSegments(a_ref);
			}
		}

		void SyncMesh(Orb& a_orb)
		{
			auto* ref = MeshOf(a_orb);
			if (!ref) {
				if (a_orb.meshRef) {
					a_orb.meshRef = 0;
					a_orb.meshDiscovered = false;
				}
				return;
			}
			MoveMeshRef(ref, a_orb.pos);
			EnsureMeshSegments(a_orb, ref);
			const float fill = FillOf(a_orb);
			FLP::Morph::MorphTo(ref, fill * 0.55f, 0.12f);
		}

		void PeelNamed(
			Orb&               a_orb,
			RE::TESObjectREFR* a_ref,
			std::string_view   a_name,
			float              a_impulse)
		{
			if (!a_ref || a_name.empty()) {
				return;
			}
			auto outward = a_orb.dir;
			if (outward.Unitize() <= 0.0f) {
				outward = { 0.0f, 0.0f, 1.0f };
			}
			std::mt19937                          rng{ std::random_device{}() };
			std::uniform_real_distribution<float> u(-0.55f, 0.55f);
			RE::NiPoint3                          jitter{ u(rng), u(rng), u(rng) * 0.35f };
			if (jitter.Unitize() > 0.0f) {
				outward = outward + jitter * 0.65f;
				(void)outward.Unitize();
			}
			const float impulse = std::max(0.35f, a_impulse);
			(void)FLP::Morph::DetachSegment(
				a_ref,
				a_name,
				outward.x * impulse,
				outward.y * impulse,
				outward.z * impulse + 0.25f);
		}

		// Peel Shell_* (then ArcPoint_*) as hull integrity falls. Matches FLP
		// MULTI_MESH tags (break=detach). Core crack reveals Internal_Plasma.
		void ReleasePlatesFromIntegrity(Orb& a_orb)
		{
			auto* ref = MeshOf(a_orb);
			if (!ref || a_orb.fragment) {
				return;
			}
			EnsureMeshSegments(a_orb, ref);
			if (!a_orb.meshDiscovered) {
				return;
			}

			const auto& cfg = Config::Get();
			const float integrity = HullIntegrity(a_orb);
			const auto  shellN = std::max(2u, cfg.ElectricShellCount());
			const auto  arcN = std::max(3u, cfg.ElectricArcCount());
			const auto  wantShells = static_cast<std::uint32_t>(std::floor(
				(1.0f - integrity) * static_cast<float>(shellN) + 1e-4f));

			while (a_orb.shellsBroken < wantShells && a_orb.shellsBroken < shellN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Shell_%02u", a_orb.shellsBroken);
				PeelNamed(a_orb, ref, name, 1.6f + FillOf(a_orb));
				++a_orb.shellsBroken;
				LeakSpray(a_orb);
				Audio::Play("electricorb_arc", a_orb.pos, false);
			}

			// Cookbook Core crack=0.55 — start revealing Internal_Plasma.
			if (!a_orb.hullCracked && integrity <= 0.55f) {
				(void)FLP::Morph::Damage(ref, "Core", 48.0f);
				a_orb.hullCracked = true;
			}

			if (a_orb.shellsBroken * 2 < shellN) {
				return;
			}
			const float arcSpan = static_cast<float>(shellN);
			const float arcProgress = std::clamp(
				(static_cast<float>(a_orb.shellsBroken) - arcSpan * 0.5f) / (arcSpan * 0.5f),
				0.0f,
				1.0f);
			const auto wantArcs = static_cast<std::uint32_t>(
				std::floor(arcProgress * static_cast<float>(arcN) + 1e-4f));
			while (a_orb.arcsBroken < wantArcs && a_orb.arcsBroken < arcN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "ArcPoint_%02u", a_orb.arcsBroken);
				PeelNamed(a_orb, ref, name, 0.9f);
				++a_orb.arcsBroken;
			}
		}

		void ReleaseAllPlates(Orb& a_orb)
		{
			auto* ref = MeshOf(a_orb);
			if (!ref || a_orb.fragment) {
				return;
			}
			EnsureMeshSegments(a_orb, ref);
			const auto& cfg = Config::Get();
			const auto  shellN = std::max(2u, cfg.ElectricShellCount());
			const auto  arcN = std::max(3u, cfg.ElectricArcCount());
			while (a_orb.shellsBroken < shellN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Shell_%02u", a_orb.shellsBroken);
				PeelNamed(a_orb, ref, name, 2.2f);
				++a_orb.shellsBroken;
			}
			while (a_orb.arcsBroken < arcN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "ArcPoint_%02u", a_orb.arcsBroken);
				PeelNamed(a_orb, ref, name, 1.2f);
				++a_orb.arcsBroken;
			}
			// Break Core so reveal=Internal_Plasma unculls the charge vessel.
			(void)FLP::Morph::Damage(ref, "Core", 999.0f);
			(void)FLP::Morph::DetachSegment(ref, "Core", a_orb.dir.x, a_orb.dir.y, a_orb.dir.z);
			a_orb.hullCracked = true;
		}

		[[nodiscard]] float ShoveScale(HitFaction a_faction)
		{
			return std::max(0.15f, DamageScale(a_faction));
		}

		[[nodiscard]] RE::NiPoint3 RandomCone(
			const RE::NiPoint3& a_dir,
			float               a_spread,
			std::mt19937&       a_rng)
		{
			std::uniform_real_distribution<float> u(-1.0f, 1.0f);
			RE::NiPoint3                          jitter{ u(a_rng), u(a_rng), u(a_rng) * 0.55f };
			if (jitter.Unitize() <= 0.0f) {
				return a_dir;
			}
			auto out = a_dir + (jitter * a_spread);
			if (out.Unitize() <= 0.0f) {
				return a_dir;
			}
			return out;
		}

		void FlushPending()
		{
			if (g_pending.empty()) {
				return;
			}
			const auto& cfg = Config::Get();
			for (auto& pending : g_pending) {
				if (g_orbs.size() >= cfg.ElectricMaxLive()) {
					break;
				}
				g_orbs.push_back(std::move(pending));
			}
			g_pending.clear();
		}

		// Body / fragment contact. Physics (½mv²) + charged-shell electric.
		// Does not spend ChargeUnits and does not fire Arc / Nova / Pulse / EMP.
		void Strike(Orb& a_orb, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_victim) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  faction = FactionOf(a_caster, a_victim);
			if (a_orb.fragment &&
			    faction != HitFaction::kEnemy &&
			    !cfg.ElectricFragmentHitsFriendly()) {
				MakeImmune(a_orb, a_victim->GetFormID(), cfg.ElectricHitCooldown());
				return;
			}
			if (!ArcsAllowed(faction) && faction != HitFaction::kEnemy) {
				return;
			}

			const float energy = Kinetic(a_orb);
			const float fill = FillOf(a_orb);
			const float scale = DamageScale(faction);
			const float cap = cfg.ElectricMaxDamage();
			const float kinetic = std::min(energy * cfg.ElectricEnergyToDamage(), cap * 0.72f);
			const float shell = std::min(
				cfg.ElectricContactElectric() * fill,
				cap * 0.50f);
			const float damage = std::min((kinetic + shell) * scale, cap * scale);
			const float resonated = (!a_orb.fragment && a_orb.twineId) ?
				damage * Twining::Resonance(a_orb.twineId) :
				damage;

			const float electric = resonated * shell / std::max(.001f, kinetic+shell);
			if (resonated-electric > .35f) Kinetics::ApplyDamage(a_victim,resonated-electric);
			if (electric > .35f) {
				MaterialFx::Wound(a_victim, electric, PlasmaMat());
				MaterialFx::Soak(a_victim, PlasmaMat(), shell, false);
			}

			const float shove = std::clamp(
				energy * cfg.ElectricEnergyToShove() * ShoveScale(faction),
				0.35f,
				18.0f);
			if (shove > 0.35f) {
				(void)Motion::Shove(a_caster, a_victim, shove);
			}

			if (a_caster && faction == HitFaction::kEnemy) {
				Kinetics::Track(a_victim, a_caster);
				if (!a_orb.missilePulse) {
					Triggers::ReportImpact();
					Triggers::RememberHit(a_victim->GetPosition());
					Remember(a_victim->GetPosition());
				}
			}
			MakeImmune(a_orb, a_victim->GetFormID(), cfg.ElectricHitCooldown());

			if (!a_orb.fragment && a_orb.twineId) {
				Twining::OnHit(a_orb.twineId, a_victim->GetPosition());
			}

			if (!a_orb.fragment && cfg.ElectricImpactStress() > 0.0f) {
				const float stress = cfg.ElectricImpactStress() *
				                     ((faction == HitFaction::kEnemy) ? 1.0f : 0.25f) *
				                     (0.35f + fill);
				if (Construct::Stress(a_orb.charge, stress)) {
					a_orb.instability = 1.0f;
				}
			}
			if (a_orb.fragment) {
				a_orb.remaining = 0.0f;
			}
			Audio::Play("electricorb_arc", a_orb.pos, false);
		}

		bool ProbeContact(Orb& a_orb, RE::Actor* a_caster, RE::NiPoint3 from)
		{
			const auto& cfg = Config::Get();
			const auto end = a_orb.pos;
			const auto nearby = Targeting::ActorsNearPoint(a_caster,(from+end)*.5f,
				a_orb.radius+2.5f+from.GetDistance(end)*.5f,
				cfg.ElectricHurtsCaster() ? nullptr : a_caster);
			std::vector<WeaveSpatial::Contact> hits;
			double stop=2;
			for(auto* victim:nearby) {
				if(!victim || victim->IsDead()) continue;
				if(victim!=a_caster) stop=std::min(stop,AstralFire::OrbContact(victim,from,end,a_orb.radius,true));
				if(IsImmune(a_orb,victim->GetFormID())) continue;
				const auto t=AstralFire::OrbContact(victim,from,end,a_orb.radius,false);
				if(t<=1) hits.push_back({t,victim->GetFormID()});
			}
			std::sort(hits.begin(),hits.end());
			for (const auto& hit : hits) {
				if(hit.time>=stop) break;
				auto* victim = RE::TESForm::LookupByID<RE::Actor>(hit.id);
				if (!victim || victim->IsDead() || IsImmune(a_orb,hit.id)) continue;
				a_orb.pos = from+(end-from)*float(hit.time);
				Strike(a_orb,a_caster,victim);
				if (a_orb.fragment || a_orb.remaining <= 0.f) return false;
			}
			if(stop<=1) {
				a_orb.pos=from+(end-from)*float(stop);
				VisualFx::OverlayBurst(a_orb.pos,PlasmaMat(),.25f);
				StopLoop(a_orb);
				DiscardMesh(a_orb);
				a_orb.charge={};
				a_orb.units=0;
				a_orb.remaining=0;
				return true;
			}
			a_orb.pos = end;
			return false;
		}

		void EnqueueFragments(const Orb& a_orb, float a_fillSnap)
		{
			const auto& cfg = Config::Get();
			if (a_orb.fragment || cfg.ElectricFragments() == 0) {
				return;
			}
			const std::uint32_t want = cfg.ElectricFragments();
			const float         share = Kinetic(a_orb) * cfg.ElectricFragmentShare() /
			                    static_cast<float>(std::max(1u, want));
			std::mt19937 rng{ std::random_device{}() };
			for (std::uint32_t i = 0; i < want; ++i) {
				if (g_orbs.size() + g_pending.size() >= cfg.ElectricMaxLive()) {
					break;
				}
				Orb shard = a_orb;
				shard.fragment = true;
				shard.twineId = 0;
				shard.contactFill = a_fillSnap;
				shard.loopSound = 0;
				shard.immune.clear();
				shard.units = 0.0f;
				shard.leak = 0.0f;
				shard.hitDischarge = false;
				shard.empFired = true;
				shard.leader={};
				shard.relay=0;
				shard.arcWait = 999.0f;
				shard.pulseWait = 999.0f;
				shard.mass = std::max(1.5f, a_orb.mass * 0.16f);
				shard.radius = std::max(FromLegacyUnits(10.0f), a_orb.radius * 0.32f);
				shard.remaining = cfg.ElectricFragmentLife();
				shard.dir = RandomCone(a_orb.dir, 1.05f, rng);
				shard.speed = FromLegacyUnits(std::sqrt(std::max(1.0f, (2.0f * share) / shard.mass))) *
				              cfg.ElectricFragmentSpeed();
				shard.charge = Construct::Make(share, shard.mass);
				g_pending.push_back(std::move(shard));
			}
		}

		void Hurt(
			Orb&                a_orb,
			RE::Actor*          a_caster,
			RE::Actor*          a_victim,
			float               a_dump,
			bool                a_arc,
			bool                a_sfx = true)
		{
			if (!a_victim || a_dump <= 0.05f) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  faction = FactionOf(a_caster, a_victim);
			if (!ArcsAllowed(faction) && faction != HitFaction::kEnemy) {
				return;
			}
			const float inst = Overheat::Fraction();
			const float damage = std::min(
				a_dump * cfg.ElectricArcDamage() * DamageScale(faction) *
					ArcPath::DamageMul(PlasmaMat(), inst),
				cfg.ElectricMaxDamage());
			if (damage > 0.35f) {
				// Wound already applies the material's health and EM portions.
				if (a_arc) MaterialFx::Wound(a_victim, damage, PlasmaMat());
				else Kinetics::ApplyDamage(a_victim, damage);
			}
			if (a_caster && faction == HitFaction::kEnemy) {
				Kinetics::Track(a_victim, a_caster);
				Triggers::ReportImpact();
				Triggers::RememberHit(a_victim->GetPosition());
				Remember(a_victim->GetPosition());
			}
			MakeImmune(a_orb, a_victim->GetFormID(), cfg.ElectricHitCooldown());
			if (a_arc) {
				if (a_sfx) {
					Audio::Play("electricorb_arc", a_orb.pos, false);
				}
			}
			if (a_orb.charge.seeking) {
				Seeking::OnHit(a_orb.guide, a_victim);
			}
		}

		[[nodiscard]] RE::Actor* PickArcTarget(
			Orb&                a_orb,
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_from)
		{
			if (!a_caster) {
				return nullptr;
			}
			const auto& cfg = Config::Get();
			auto* exclude = cfg.ElectricHurtsCaster() ? nullptr : a_caster;
			const auto ignore = IgnoreOf(a_orb);
			if (auto* wet = ArcPath::SelectTarget(
					a_caster, a_from, a_orb.arcRange, exclude, &ignore)) {
				if (!IsImmune(a_orb, wet->GetFormID()) &&
				    (ArcsAllowed(FactionOf(a_caster, wet)) ||
				     FactionOf(a_caster, wet) == HitFaction::kEnemy)) {
					return wet;
				}
			}
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_from,
				a_orb.arcRange,
				exclude);
			RE::Actor* enemy = nullptr;
			RE::Actor* conductor = nullptr;
			float      enemyDist = a_orb.arcRange;
			float      condDist = a_orb.arcRange;
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead() || IsImmune(a_orb, victim->GetFormID())) {
					continue;
				}
				const auto faction = FactionOf(a_caster, victim);
				if (!ArcsAllowed(faction) && faction != HitFaction::kEnemy) {
					continue;
				}
				const float dist = victim->GetPosition().GetDistance(a_from);
				if (faction == HitFaction::kEnemy && dist < enemyDist) {
					enemyDist = dist;
					enemy = victim;
				} else if (faction != HitFaction::kEnemy && dist < condDist) {
					condDist = dist;
					conductor = victim;
				}
			}
			return enemy ? enemy : conductor;
		}

		void ChainJump(Orb& a_orb, RE::Actor* a_caster, RE::Actor* a_from, float a_budget,float seconds)
		{
			auto& lead=a_orb.leader;
			a_orb.relay=0;
			if (!a_caster || !a_from || a_from->parentCell!=a_caster->parentCell || a_orb.chainLeft == 0 || a_budget < 1.0f) {
				lead={};return;
			}
			const float hop = std::min(a_orb.units,a_budget * std::clamp(Config::Get().ElectricChainShare(),0.f,1.f));
			const auto from = ChestOf(a_from);
			auto* next=lead.tip.target ? RE::TESForm::LookupByID<RE::Actor>(lead.tip.target) :
				PickArcTarget(a_orb,a_caster,from);
			if(!next || next==a_from || next->IsDead() || IsImmune(a_orb,next->GetFormID()) ||
				(!ArcsAllowed(FactionOf(a_caster,next)) && FactionOf(a_caster,next)!=HitFaction::kEnemy) ||
				hop<=.05f) {lead={};return;}
			{
				const auto intensity=.8f+.5f*FillOf(a_orb);
				{
					if(!AstralFire::GrowOrb(lead,a_caster,next,from,a_orb.arcRange,seconds,PlasmaMat(),intensity)) {
						if(lead.tip.target) a_orb.relay=a_from->GetFormID();
						return;
					}
				}
				--a_orb.chainLeft;
				a_orb.units -= hop;
				Hurt(a_orb, a_caster, next, hop, true);
				if (a_orb.mode == Mode::kChain) {
					if(a_orb.chainLeft) {
						a_orb.relay=next->GetFormID();
						a_orb.relayBudget=hop;
					}
				}
			}
		}

		void ArcOnce(Orb& a_orb, RE::Actor* a_caster,float seconds)
		{
			auto& leader=a_orb.leader;
			auto* victim=leader.tip.target ?
				RE::TESForm::LookupByID<RE::Actor>(leader.tip.target) : PickArcTarget(a_orb, a_caster, a_orb.pos);
			if(!victim || victim->IsDead() || IsImmune(a_orb,victim->GetFormID()) ||
				(!ArcsAllowed(FactionOf(a_caster,victim)) && FactionOf(a_caster,victim)!=HitFaction::kEnemy)) {
				leader={};return;
			}
			const auto& cfg = Config::Get();
			const float dist = victim->GetPosition().GetDistance(a_orb.pos);
			const float falloff = std::clamp(1.0f - (dist / a_orb.arcRange), 0.15f, 1.0f);
			const float dump = std::min(a_orb.units, a_orb.capacity * cfg.ElectricArcTransfer());
			if(dump*falloff<=.05f) {leader={};return;}
			const auto intensity=.8f+.5f*FillOf(a_orb);
			if(!AstralFire::GrowOrb(leader,a_caster,victim,a_orb.pos,a_orb.arcRange,seconds,PlasmaMat(),intensity)) return;
			a_orb.units = std::max(0.0f, a_orb.units - dump);
			Hurt(a_orb, a_caster, victim, dump * falloff, true);
			if (FactionOf(a_caster, victim) == HitFaction::kEnemy) {
				a_orb.chainLeft = (a_orb.mode == Mode::kChain) ?
					std::max(1u, cfg.ElectricChainCount()) :
					1u;
				{
					a_orb.relay=victim->GetFormID();
					a_orb.relayBudget=dump*falloff;
				}
			}
		}

		void AdvanceDischarges(float seconds)
		{
			auto pending=std::move(discharges);
			discharges.clear();
			for(auto& d:pending) {
				auto& orb=d.arc;
				auto* caster=RE::TESForm::LookupByID<RE::Actor>(orb.caster);
				if(!caster || caster->IsDead() || !caster->parentCell ||
					caster->parentCell->GetFormID()!=d.cell || (d.time-=seconds)<=0) continue;
				if(d.target) {
					auto* victim=RE::TESForm::LookupByID<RE::Actor>(d.target);
					if(!victim || victim->IsDead()) continue;
					const auto faction=FactionOf(caster,victim);
					if(!ArcsAllowed(faction) && faction!=HitFaction::kEnemy) continue;
					if(AstralFire::GrowOrb(orb.leader,caster,victim,orb.pos,orb.arcRange,seconds,
						PlasmaMat(),.8f+.5f*FillOf(orb))) {
						const float dist=victim->GetPosition().GetDistance(orb.pos);
						Hurt(orb,caster,victim,orb.units*std::clamp(1.f-dist/orb.arcRange,.15f,1.f),true,false);
						if(d.emp && faction==HitFaction::kEnemy) (void)Motion::Limp(victim);
						continue;
					}
				} else if(orb.relay) {
					ChainJump(orb,caster,RE::TESForm::LookupByID<RE::Actor>(orb.relay),orb.relayBudget,seconds);
				} else ArcOnce(orb,caster,seconds);
				if((orb.leader.tip.target || orb.relay) && discharges.size()<maxDischarges)
					discharges.push_back(std::move(d));
			}
		}

		void RadialDump(Orb& a_orb, RE::Actor* a_caster, float a_radius, float a_share, bool a_emp)
		{
			const auto& cfg = Config::Get();
			if (!a_caster || !a_caster->parentCell || a_radius <= 0.0f || discharges.size()>=maxDischarges) {
				return;
			}
			const float budget = a_orb.units * std::clamp(a_share, 0.0f, 1.0f);
			if (budget<=.05f) return;
			std::vector<RE::Actor*> reached;
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_orb.pos,
				a_radius,
				cfg.ElectricHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				const auto faction = FactionOf(a_caster, victim);
				if (!ArcsAllowed(faction) && faction != HitFaction::kEnemy) {
					continue;
				}
				auto aim=ChestOf(victim);
				if(!AstralFire::SurfacePoint(victim,a_orb.pos,aim) || aim.GetDistance(a_orb.pos)>a_radius) continue;
				reached.push_back(victim);
				if(reached.size()+discharges.size()>=maxDischarges) break;
			}
			if (reached.empty()) return;
			a_orb.units -= budget;
			const float share = budget/static_cast<float>(reached.size());
			for (auto* victim : reached) {
				auto& d=discharges.emplace_back();
				d.cell=a_caster->parentCell->GetFormID();
				d.target=victim->GetFormID();
				d.emp=a_emp;
				d.arc.caster=a_caster->GetFormID();
				d.arc.pos=a_orb.pos;
				d.arc.units=share;
				d.arc.capacity=a_orb.capacity;
				d.arc.arcRange=a_radius;
			}
			VisualFx::OverlayBurst(a_orb.pos, PlasmaMat(), a_emp ? 1.35f : 0.85f);
			if (a_emp) {
				ArcPath::Flash(a_orb.pos, PlasmaMat(), 0.95f);
			}
			Audio::Play(a_emp ? "electricorb_emp" : "electricorb_arc", a_orb.pos, false);
		}

		void OverlayPayloads(Orb& a_orb, RE::Actor* a_caster, float a_seconds)
		{
			const bool twined = a_orb.twineId != 0 && !a_orb.fragment;
			const bool twineLeader = twined && Twining::IsLeader(a_orb.twineId);
			if (twined && twineLeader) {
				a_orb.pos = a_orb.center;
			}
			if ((!twined || twineLeader) && a_orb.charge.seeking) {
				(void)Seeking::Tick(
					a_caster,
					a_orb.pos,
					a_orb.dir,
					a_orb.speed,
					a_seconds,
					a_orb.guide,
					&a_orb.charge.arcane);
			}
			if (a_orb.charge.gravityMatrix) {
				GravityMatrix::Follow(
					a_caster,
					a_orb.pos,
					a_orb.charge.arcane,
					a_orb.charge.potential,
					a_orb.charge.material,
					a_orb.charge.gravityVolley);
			}
			if (twined) {
				if (twineLeader) {
					if (a_orb.charge.spirally) {
						Travel::Spin(
							a_orb.dir,
							a_orb.helix,
							a_seconds,
							Config::Get().SpirallySpinRate(),
							Config::Get().SpirallyRadius(),
							Travel::ChargeMul(a_orb.charge.arcane, a_orb.mass),
							&a_orb.charge.arcane,
							a_orb.charge.wild);
					}
					Travel::Step(a_orb.pos, a_orb.dir, a_orb.speed, a_seconds);
					a_orb.center = a_orb.pos;
				}
				const auto off = Twining::Tick(
					a_orb.twineId, a_orb.center, a_orb.dir, a_seconds);
				a_orb.pos = a_orb.center + off;
			} else {
				Travel::Overlay(
					a_caster,
					a_orb.pos,
					a_orb.dir,
					a_seconds,
					a_orb.mass,
					40.0f,
					&a_orb.charge.arcane,
					a_orb.helix,
					a_orb.charge.wild,
					a_orb.charge.seeking,
					a_orb.travel);
				if (a_orb.charge.spirally) {
					(void)Spirally::Tick(
						a_caster,
						a_orb.pos,
						a_orb.dir,
						a_orb.speed,
						a_seconds,
						a_orb.helix,
						&a_orb.charge.arcane,
						a_orb.mass,
						a_orb.charge.wild);
				} else {
					Travel::Step(a_orb.pos, a_orb.dir, a_orb.speed, a_seconds);
				}
			}
		}

		void Break(Orb& a_orb, RE::Actor* a_caster, bool a_emp)
		{
			const auto& cfg = Config::Get();
			StopLoop(a_orb);
			DropTwine(a_orb);
			if (a_orb.fragment) {
				a_orb.units = 0.0f;
				a_orb.charge = {};
				a_orb.remaining = 0.0f;
				return;
			}
			const float fillSnap = FillOf(a_orb);
			SyncMesh(a_orb);
			ReleaseAllPlates(a_orb);
			// Mode discharges spend ChargeUnits. Fragments / body contact do not.
			if (a_emp || a_orb.mode == Mode::kEmp || a_orb.instability >= 1.0f) {
				RadialDump(a_orb, a_caster, FromLegacyUnits(cfg.ElectricEmpRadius()), 1.0f, true);
				a_orb.empFired = true;
			} else if (a_orb.mode == Mode::kNova) {
				RadialDump(a_orb, a_caster, FromLegacyUnits(cfg.ElectricNovaRadius()), 1.0f, false);
			} else if(a_caster && a_caster->parentCell && discharges.size()<maxDischarges && a_orb.units>.05f) {
				auto& d=discharges.emplace_back();
				d.cell=a_caster->parentCell->GetFormID();
				auto& arc=d.arc;
				arc.caster=a_caster->GetFormID();
				arc.pos=a_orb.pos;
				arc.mode=a_orb.mode;
				arc.capacity=a_orb.capacity;
				arc.units=std::exchange(a_orb.units,0.f);
				arc.arcRange=a_orb.arcRange;
				arc.immune=a_orb.immune;
				arc.leader=a_orb.leader;
				arc.relay=a_orb.relay;
				arc.relayBudget=a_orb.relayBudget;
				arc.chainLeft=a_orb.chainLeft;
			}
			EnqueueFragments(a_orb, fillSnap);
			MaterialFx::EmitDebris(a_orb.pos, ShellMat(), 0.85f + fillSnap * 0.35f);
			MaterialFx::EmitDebris(a_orb.pos, PlasmaMat(), 0.70f + fillSnap * 0.45f);
			if (a_orb.charge.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_orb.pos,
					a_orb.charge.arcane,
					Stored(a_orb),
					GravityMatrix::Condition::Break,
					a_orb.charge.material,
					false,
					a_orb.charge.gravityVolley);
			}
			if (a_orb.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster,
					a_orb.pos,
					0.0f,
					Stored(a_orb),
					&a_orb.charge);
			}
			if (a_orb.charge.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_orb.pos,
					a_orb.charge.arcane,
					Stored(a_orb),
					DevouringChaos::Condition::Break,
					a_orb.charge.material,
					false);
			}
			const float potential = Stored(a_orb);
			const float arcane = a_orb.charge.arcane * cfg.ElectricBreakArcaneShare();
			if (!Groundburst::TryBurst(a_caster, a_orb.pos, &a_orb.charge, potential, true)) {
				Construct::Dump(a_caster, a_orb.pos, arcane, potential);
			}
			if (cfg.ElectricLingeringField() > 0.0f && a_caster) {
				if (auto* spell = a_orb.spell ?
				                  RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) :
				                  nullptr) {
					std::vector<RE::SpellItem*> payloads;
					for (const auto id : a_orb.payloads) {
						if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
							payloads.push_back(payload);
						}
					}
					(void)Field::AtPoint(
						a_caster,
						spell,
						a_orb.pos,
						1,
						payloads.empty() ? nullptr : &payloads,
						cfg.ElectricLingeringField());
				}
			}
			Audio::Play("electricorb_rupture", a_orb.pos, false);
			VisualFx::OverlayBurst(a_orb.pos, PlasmaMat(), 1.15f);
			Remember(a_orb.pos);
			DiscardMesh(a_orb);
			a_orb.units = 0.0f;
			a_orb.charge = {};
			a_orb.remaining = 0.0f;
		}

		void TickOrb(Orb& a_orb, float a_seconds)
		{
			auto* caster = a_orb.caster ? RE::TESForm::LookupByID<RE::Actor>(a_orb.caster) : nullptr;
			const auto& cfg = Config::Get();
			a_orb.age += a_seconds;
			a_orb.remaining -= a_seconds;
			a_orb.arcWait -= a_seconds;
			a_orb.pulseWait -= a_seconds;
			for (auto& entry : a_orb.immune) {
				entry.remaining -= a_seconds;
			}
			a_orb.immune.erase(
				std::remove_if(
					a_orb.immune.begin(),
					a_orb.immune.end(),
					[](const Immune& a_e) { return a_e.remaining <= 0.0f; }),
				a_orb.immune.end());

			const float leaked = std::min(a_orb.units, a_orb.leak * a_seconds);
			a_orb.units = std::max(0.0f, a_orb.units - leaked);
			if (leaked > 0.08f) {
				LeakSpray(a_orb);
			}

			const float fill = a_orb.units / std::max(a_orb.capacity, 1.0f);
			if (fill > 1.0f) {
				a_orb.instability = std::min(
					1.0f,
					a_orb.instability + cfg.ElectricInstabilityGain() * a_seconds * fill);
			} else if (fill > 0.85f) {
				a_orb.instability = std::min(
					1.0f,
					a_orb.instability + cfg.ElectricInstabilityGain() * 0.35f * a_seconds);
			}

			const auto previous = a_orb.pos;
			if (a_orb.fragment) {
				Travel::Step(a_orb.pos, a_orb.dir, a_orb.speed, a_seconds);
				g_tickTravel += a_orb.speed * a_seconds;
				Paint(a_orb, 0.85f + FillOf(a_orb));
				ProbeContact(a_orb, caster, previous);
				return;
			}

			// Overcharge wears the capacitor hull so Shell_* peels mid-flight.
			if (fill > 0.85f && cfg.ElectricImpactStress() > 0.0f) {
				if (Construct::Stress(
						a_orb.charge,
						cfg.ElectricImpactStress() * 0.12f * a_seconds * fill)) {
					a_orb.instability = 1.0f;
				}
			}

			OverlayPayloads(a_orb, caster, a_seconds);
			g_tickTravel += a_orb.speed * a_seconds;
			if (a_orb.loopSound) {
				Audio::Move(a_orb.loopSound, a_orb.pos);
			}
			Paint(a_orb, 1.6f + fill);
			SyncMesh(a_orb);
			ReleasePlatesFromIntegrity(a_orb);
			// A discontinuous displacement is not a traversed chord.
			const auto maxTravel = a_orb.speed*a_seconds + a_orb.radius*2;
			if(ProbeContact(a_orb, caster, previous.GetDistance(a_orb.pos)<=maxTravel ? previous : a_orb.pos)) return;

			if (a_orb.instability >= 1.0f && !a_orb.empFired) {
				Break(a_orb, caster, true);
				return;
			}

			const bool wantArc =
				a_orb.mode == Mode::kArc ||
				a_orb.mode == Mode::kChain ||
				a_orb.hitDischarge;
			if(a_orb.units<=2.f) {a_orb.leader={};a_orb.relay=0;}
			if ((a_orb.relay || a_orb.leader.tip.target || (wantArc && a_orb.arcWait<=0)) && a_orb.units>2.f) {
				if(a_orb.relay) ChainJump(a_orb,caster,RE::TESForm::LookupByID<RE::Actor>(a_orb.relay),a_orb.relayBudget,a_seconds);
				else ArcOnce(a_orb, caster,a_seconds);
				if(!a_orb.relay && !a_orb.leader.tip.target) a_orb.arcWait = cfg.ElectricArcCooldown();
				a_orb.hitDischarge = false;
			}
			if (a_orb.mode == Mode::kPulse && a_orb.pulseWait <= 0.0f && a_orb.units > 4.0f) {
				RadialDump(a_orb, caster, a_orb.arcRange * 0.55f, 0.28f, false);
				a_orb.pulseWait = cfg.ElectricPulsePeriod();
			}

			if (a_orb.remaining <= 0.0f || a_orb.units <= 0.35f) {
				Break(a_orb, caster, a_orb.mode == Mode::kEmp);
			}
		}

		Orb MakeOrb(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			Mode                               a_mode,
			float                              a_share,
			float                              a_emitters,
			const RE::NiPoint3&                a_origin,
			const RE::NiPoint3&                a_dir,
			const std::vector<RE::SpellItem*>* a_payloads,
			std::string_view                   a_hint)
		{
			const auto& cfg = Config::Get();
			const float fatten = std::sqrt(std::max(1.0f, a_emitters)) *
				LobbingGrenade::EnvPayloadMul();
			Orb         orb;
			orb.caster = a_caster->GetFormID();
			orb.spell = a_spell->GetFormID();
			orb.mode = a_mode;
			orb.pos = a_origin;
			orb.dir = a_dir;
			orb.center = a_origin;
			if (orb.dir.Unitize() <= 0.0f) {
				orb.dir = { 0.0f, 1.0f, 0.0f };
			}
			orb.mass = cfg.ElectricMass() * fatten;
			orb.speed = FromLegacyUnits(cfg.ElectricSpeed());
			orb.radius = FromLegacyUnits(cfg.ElectricRadius()) * std::sqrt(fatten);
			orb.remaining = cfg.FormLifeSeconds(a_spell) + Spirally::ExtraLife();
			orb.capacity = std::clamp(cfg.ElectricChargeCapacity() * fatten, 10.0f, 200.0f);
			orb.leak = std::clamp(cfg.ElectricLeakRate(), 0.1f, 5.0f);
			orb.arcRange = FromLegacyUnits(std::clamp(cfg.ElectricArcRange() * std::sqrt(fatten), 70.0f, 840.0f));
			orb.units = std::min(orb.capacity, a_share * 0.55f + cfg.ElectricChargeCapacity() * 0.25f);
			orb.pulseWait = cfg.ElectricPulsePeriod();
			orb.hitDischarge = ContainsI(a_hint, "OnImpact");
			orb.charge = Construct::Make(a_share, orb.mass);
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						orb.payloads.push_back(payload->GetFormID());
					}
				}
			}
			orb.travel = Travel::ReadMotion(a_spell, a_payloads);
			if (orb.travel.spirally) {
				orb.charge.spirally = true;
			}
			if (orb.travel.homing || orb.charge.seeking || Seeking::Wanted()) {
				orb.charge.seeking = true;
				orb.charge.seekTurnMul = Seeking::TurnMulNow();
				orb.guide.turnMul = orb.charge.seekTurnMul;
			}
			return orb;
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
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
		}
	}

	void PulseAt(RE::Actor* caster, const RE::NiPoint3& point, float extent, float& charge, bool collapse)
	{
		if (!caster || !Enabled() || charge<=0.f) return;
		const auto& cfg = Config::Get();
		Orb pulse{};
		pulse.missilePulse = true;
		pulse.caster = caster->GetFormID();
		pulse.pos = point;
		// Hurt converts units to damage. Give a full capacitor one arc's
		// worth of energy per configured target, capped at four.
		pulse.capacity = static_cast<float>(std::clamp(cfg.ElectricArcCount(),1u,4u));
		pulse.units = charge * pulse.capacity;
		RadialDump(pulse,caster,FromLegacyUnits(cfg.ElectricArcRange())*.55f*extent,collapse ? 1.f : .28f,collapse);
		charge = pulse.units / pulse.capacity;
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint,
		const RE::NiPoint3*                a_origin)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		if (!Enabled()) {
			return false;
		}
		if (!Spells::TriggerBranch()) {
			REX::WARN(
				"[ElectricOrb] '{}' is a spell trigger: it only fires from a hanging branch, not a root tap.",
				a_spell->GetFullName());
			return false;
		}

		const auto& cfg = Config::Get();
		const auto  mode = ModeOf(a_spell, a_hint);
		const auto  emitters = std::max<std::uint32_t>(1, a_projectiles);
		const bool  twine = Twining::Active();
		const std::uint32_t need = twine ? 2u : 1u;

		while (g_orbs.size() + need > cfg.ElectricMaxLive() && !g_orbs.empty()) {
			auto* oldest = g_orbs.front().caster ?
			               RE::TESForm::LookupByID<RE::Actor>(g_orbs.front().caster) :
			               nullptr;
			Break(g_orbs.front(), oldest, false);
			g_orbs.erase(g_orbs.begin());
		}

		auto origin = a_caster->GetPosition();
		origin.z += FromLegacyUnits(cfg.ElectricLaunchHeight());
		origin = Muzzle::From(a_caster, origin);
		if (a_origin) {
			origin = *a_origin;
			origin.z += FromLegacyUnits(24.0f);
		} else {
			RE::NiPoint3 hit;
			if (Triggers::LastHit(hit) ||
			    Meteorite::LastImpact(hit) ||
			    MagmaOrb::LastImpact(hit) ||
			    SpiralCold::LastImpact(hit)) {
				origin = hit;
				origin.z += FromLegacyUnits(24.0f);
			}
		}
		const auto heading = AimFrom(a_caster, origin);
		const float paid = Construct::LastCost();

		auto launch = [&](float a_share) {
			auto orb = MakeOrb(
				a_caster,
				a_spell,
				mode,
				paid * a_share,
				static_cast<float>(emitters),
				origin,
				heading,
				a_payloads,
				a_hint);
			orb.mass *= a_share;
			orb.units *= a_share;
			orb.capacity *= a_share;
			return orb;
		};

		if (twine) {
			const float shareA = Twining::ShareA();
			auto        orbA = launch(shareA);
			auto        orbB = launch(1.0f - shareA);
			orbA.twineId = Twining::AllocId();
			orbB.twineId = Twining::AllocId();
			const float pe =
				std::max(orbA.charge.potential, orbB.charge.potential) *
				static_cast<float>(emitters);
			orbA.charge.potential = pe * shareA;
			orbB.charge.potential = pe * (1.0f - shareA);
			Twining::Bind(
				orbA.twineId,
				orbB.twineId,
				origin,
				heading,
				std::sqrt(static_cast<float>(emitters)));
			orbA.loopSound = Audio::Play("electricorb_loop", orbA.pos, true);
			orbB.loopSound = Audio::Play("electricorb_loop", orbB.pos, true);
			g_orbs.push_back(std::move(orbA));
			g_orbs.push_back(std::move(orbB));
		} else {
			auto orb = launch(1.0f);
			orb.loopSound = Audio::Play("electricorb_loop", orb.pos, true);
			g_orbs.push_back(std::move(orb));
		}
		Audio::Play("electricorb_spawn", origin, false);
		if (const auto hazard = HazardFor(a_spell)) {
			const auto place = [&]() {
				if (cfg.ElectricTrackMesh()) {
					(void)VmBridge::PlaceTrackedHazardAt(hazard, a_caster, origin);
				} else {
					(void)VmBridge::PlaceHazardAt(hazard, a_caster, origin);
				}
			};
			place();
			if (twine) {
				place();
			}
		}
		Construct::Spawn(a_caster, cfg.ElectricLifetime());
		Remember(origin);
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[ElectricOrb] trigger '{}' mode {} x{}",
				a_spell->GetFullName(),
				static_cast<int>(mode),
				emitters);
		}
		return true;
	}

	void BindMesh(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		for (auto it = g_orbs.rbegin(); it != g_orbs.rend(); ++it) {
			if (it->fragment || it->meshRef != 0) {
				continue;
			}
			it->meshRef = a_ref->GetFormID();
			it->meshDiscovered = false;
			MoveMeshRef(a_ref, it->pos);
			EnsureMeshSegments(*it, a_ref);
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[ElectricOrb] bound capacitor mesh {:08X} (segments={}).",
					it->meshRef,
					FLP::Morph::SegmentCount(a_ref));
			}
			return;
		}
	}

	bool LastImpact(RE::NiPoint3& a_out)
	{
		if (!g_haveImpact) {
			return false;
		}
		a_out = g_lastImpact;
		return true;
	}

	void Update(float a_seconds)
	{
		if(a_seconds>0 && !discharges.empty()) AdvanceDischarges(a_seconds);
		if ((g_orbs.empty() && g_pending.empty()) || a_seconds <= 0.0f) {
			return;
		}
		g_tickTravel = 0.0f;
		for (auto& orb : g_orbs) {
			if (orb.remaining > 0.0f) {
				TickOrb(orb, a_seconds);
			}
		}
		g_orbs.erase(
			std::remove_if(
				g_orbs.begin(),
				g_orbs.end(),
				[](const Orb& a_o) { return a_o.remaining <= 0.0f; }),
			g_orbs.end());
		FlushPending();
	}

	std::size_t Count()
	{
		return g_orbs.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& orb : g_orbs) {
			total += Stored(orb);
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		if (a_fraction <= 0.0f) {
			return 0.0f;
		}
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& orb : g_orbs) {
			taken += Construct::TakePotential(orb.charge, frac);
			taken += orb.units * frac;
			orb.units *= (1.0f - frac);
			const float bleed = Kinetic(orb) * frac;
			orb.speed *= std::sqrt(std::max(0.0f, 1.0f - frac));
			taken += bleed;
		}
		return taken;
	}

	float ConsumeTravel()
	{
		const float t = g_tickTravel;
		g_tickTravel = 0.0f;
		return t;
	}

	void Collapse()
	{
		for (auto& orb : g_orbs) {
			auto* caster = orb.caster ? RE::TESForm::LookupByID<RE::Actor>(orb.caster) : nullptr;
			Break(orb, caster, orb.mode == Mode::kEmp);
		}
		g_orbs.clear();
	}

	void Clear()
	{
		discharges.clear();
		for (auto& orb : g_orbs) {
			StopLoop(orb);
			DiscardMesh(orb);
		}
		g_orbs.clear();
		g_pending.clear();
		g_tickTravel = 0.0f;
		g_haveImpact = false;
	}
}
