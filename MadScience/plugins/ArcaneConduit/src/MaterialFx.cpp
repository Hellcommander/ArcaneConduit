#include "MaterialFx.h"

#include "ArcPath.h"
#include "Config.h"
#include "Construct.h"
#include "Kinetics.h"
#include "Motion.h"
#include "NonLethal.h"
#include "StaticMark.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "WaveField.h"
#include "Wetness.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ARC::MaterialFx
{
	namespace
	{
		using Kind = FLP::Catalog::DeathKind;
		using Phase = FLP::Catalog::PhaseAction;
		namespace Dmg = FLP::Catalog::Dmg;

		struct Residue
		{
			RE::TESFormID caster{ 0 };
			RE::NiPoint3  pos;
			std::uint32_t material{ 0 };
			float         remain{ 0.0f };
			float         radius{ 80.0f };
			float         dps{ 8.0f };
			float         pulse{ 0.0f };
		};

		std::vector<Residue> g_residue;

		constexpr std::uint32_t kEmber = 21;
		constexpr std::uint32_t kLava = 2;
		constexpr std::uint32_t kIce = 8;
		constexpr std::uint32_t kMetal = 9;
		constexpr std::uint32_t kPlasma = 20;
		constexpr std::uint32_t kBlood = 10;
		constexpr std::uint32_t kMist = 18;

		[[nodiscard]] std::uint32_t CountOf(std::uint32_t a_mat, float a_scale)
		{
			const auto& d = FLP::Catalog::Get(a_mat);
			const float lo = static_cast<float>(d.splitMin);
			const float hi = static_cast<float>(std::max(d.splitMin, d.splitMax));
			float       n = ((lo + hi) * 0.5f) * std::clamp(a_scale, 0.15f, 2.5f) * 12.0f;
			if (d.solid || d.granular) {
				n *= 0.85f;
			}
			if (d.gas || d.phaseFluid) {
				n *= 1.25f;
			}
			if (d.tissue) {
				n *= 0.70f;
			}
			return static_cast<std::uint32_t>(std::clamp(n, 6.0f, 240.0f));
		}

		void Burst(const RE::NiPoint3& a_pos, std::uint32_t a_mat, std::uint32_t a_count, float a_speed)
		{
			(void)FLP::Emit::SplashAt(a_pos.x, a_pos.y, a_pos.z, a_mat, a_count, std::max(0.35f, a_speed));
		}

		void SeedResidue(RE::Actor* a_caster, const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_energy)
		{
			const float life = FLP::Catalog::ResidueSeconds(a_mat);
			if (life <= 0.05f) {
				return;
			}
			if (g_residue.size() >= 12) {
				g_residue.erase(g_residue.begin());
			}
			Residue r;
			r.caster = a_caster ? a_caster->GetFormID() : 0;
			r.pos = a_pos;
			r.material = a_mat;
			r.remain = life;
			r.radius = 55.0f + FLP::Catalog::Viscosity(a_mat) * 50.0f;
			r.dps = std::clamp(a_energy * 0.04f, 4.0f, 28.0f);
			g_residue.push_back(r);
		}

		void ChainFrom(RE::Actor* a_caster, const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_energy)
		{
			if (!a_caster) {
				return;
			}
			const float reach = 420.0f * (0.55f + FLP::Catalog::Conductivity(a_mat));
			const auto  nearby = Targeting::ActorsNearPoint(a_caster, a_pos, reach, a_caster);
			std::uint32_t hops = 0;
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (!victim->IsHostileToActor(a_caster)) {
					continue;
				}
				const float dist = victim->GetPosition().GetDistance(a_pos);
				const float share = 1.0f - std::clamp(dist / std::max(reach, 1.0f), 0.0f, 1.0f);
				Wound(victim, a_energy * 0.22f * share, a_mat);
				(void)FLP::Emit::StreamToward(a_caster, victim, a_mat, 12, FLP::Catalog::Speed(a_mat));
				if (FLP::Catalog::MagneticAffinity(a_mat) > 0.20f) {
					(void)Motion::Yank(victim, a_caster, 6.0f + FLP::Catalog::MagneticAffinity(a_mat) * 8.0f);
				}
				++hops;
				if (hops >= 5) {
					break;
				}
			}
		}

		bool PhaseReady(const FLP::Catalog::Def& a_d, float a_instability, float a_energy)
		{
			if (a_d.phaseAction == Phase::None) {
				return false;
			}
			if (a_d.phaseInstability >= 0.0f) {
				return a_instability >= a_d.phaseInstability;
			}
			if (a_d.phaseAether >= 0.0f) {
				return a_energy >= a_d.phaseAether * 120.0f;
			}
			if (a_d.phaseMagnetic >= 0.0f) {
				return a_d.magneticAffinity >= a_d.phaseMagnetic;
			}
			return a_energy >= 90.0f;
		}
	}

	void Wound(RE::Actor* a_victim, float a_damage, std::uint32_t a_mat)
	{
		if (!a_victim || a_damage <= 0.0f) {
			return;
		}
		const auto mask = FLP::Catalog::DamageMask(a_mat);
		float      health = a_damage;
		float      em = 0.0f;
		if (mask & (Dmg::Shock | Dmg::Plasma)) {
			em = a_damage * ((mask & Dmg::Plasma) ? 0.50f : 0.65f);
			health = a_damage * ((mask & Dmg::Plasma) ? 0.70f : 0.45f);
			const float shock = Wetness::ShockMul(a_victim);
			em *= shock;
			health *= shock;
		}
		if (mask & Dmg::Fire) {
			health *= 1.08f * Wetness::FireMul(a_victim);
		}
		if (mask & (Dmg::Frost | Dmg::Chill)) {
			health *= 0.92f;
		}
		if (const auto reagent = Construct::LastReagent(); reagent && reagent != a_mat) {
			const float coat = std::max(a_damage * 0.20f, 0.35f);
			Soak(a_victim, reagent, coat, false);
			Wetness::Splash(a_victim, reagent, std::clamp(coat * 0.08f, 0.12f, 0.85f));
		}
		if (health > 0.0f) {
			Kinetics::ApplyDamage(a_victim, health);
		}
		if (em > 0.0f) {
			NonLethal::Stun(a_victim, em);
			StaticMark::Mark(a_victim);
			ArcPath::ElectrifyVolume(
				a_victim, a_victim->GetPosition(), a_damage, a_mat, a_victim);
		}
	}

	void EmitDebris(const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_scale)
	{
		const auto& d = FLP::Catalog::Get(a_mat);
		const auto  n = CountOf(a_mat, a_scale);
		Burst(a_pos, a_mat, n, d.speed);
		if (d.tissue) {
			Burst(a_pos, kBlood, n / 3, 1.8f);
		}
		if (d.sparks) {
			Burst(a_pos, kMetal, std::max(8u, n / 4), 3.2f);
		}
	}

	void Soak(RE::TESObjectREFR* a_ref, std::uint32_t a_mat, float a_energy, bool a_detach)
	{
		if (!a_ref) {
			return;
		}
		// Step timing (2026-12-07): a soak on the player took 2.4 s per call and
		// froze the game. Log which step is slow so the next stall names it.
		using Clock = std::chrono::steady_clock;
		const auto t0 = Clock::now();
		const auto mesh = FLP::Morph::MeshMaterial(a_ref);
		const auto t1 = Clock::now();
		(void)FLP::Morph::React(a_ref, a_mat, mesh);
		const auto t2 = Clock::now();
		FLP::Morph::MorphTo(a_ref, FLP::Morph::GetFill(a_ref), 0.35f);
		const auto t3 = Clock::now();
		if (a_energy > 0.0f) {
			const auto p = a_ref->GetPosition();
			(void)FLP::Morph::DamageAtAs(a_ref, p.x, p.y, p.z, 90.0f, a_energy * 0.25f, a_mat);
		}
		const auto t4 = Clock::now();
		if (a_detach) {
			(void)FLP::Morph::Detach(a_ref);
		}
		const auto t5 = Clock::now();
		const auto ms = [](Clock::time_point a, Clock::time_point b) {
			return std::chrono::duration<double, std::milli>(b - a).count();
		};
		if (ms(t0, t5) >= 2.0) {
			static int s_lines = 0;
			if (s_lines < 20) {
				++s_lines;
				REX::WARN(
					"[MaterialFx] slow Soak on {:08X} mat {}: {:.1f} ms (MeshMaterial {:.1f}, React {:.1f}, MorphTo {:.1f}, DamageAtAs {:.1f}, Detach {:.1f})",
					a_ref->GetFormID(), a_mat, ms(t0, t5), ms(t0, t1), ms(t1, t2), ms(t2, t3), ms(t3, t4), ms(t4, t5));
			}
		}
	}

	void HitWorld(const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_radius, float a_energy)
	{
		const float r = std::max(8.0f, a_radius);
		if (a_energy > 0.0f) {
			(void)FLP::Morph::DamageRadiusAs(a_pos.x, a_pos.y, a_pos.z, r, a_energy * 0.35f, a_mat);
		}
		(void)FLP::Morph::ReactIncoming(a_pos.x, a_pos.y, a_pos.z, r * 1.4f, a_mat, 0.35f);
		if (const auto reagent = Construct::LastReagent(); reagent && reagent != a_mat) {
			(void)FLP::Emit::SplashAt(
				a_pos.x, a_pos.y, a_pos.z, reagent, 16, std::max(1.1f, FLP::Catalog::Speed(reagent)));
			WaveField::Ingest(a_pos.x, a_pos.y, reagent, 0.45f);
			SurfaceFlow::Seed(nullptr, a_pos, reagent, 0.35f);
		}
		const auto mask = FLP::Catalog::DamageMask(a_mat);
		if (mask & (Dmg::Shock | Dmg::Plasma)) {
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				ArcPath::ElectrifyVolume(player, a_pos, a_energy, a_mat, nullptr);
			}
		}
	}

	void AfterBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		std::uint32_t       a_mat,
		float               a_energy,
		float               a_instability)
	{
		const auto& d = FLP::Catalog::Get(a_mat);
		const auto  n = CountOf(a_mat, 0.55f);

		switch (d.death) {
		case Kind::Motes:
			Burst(a_pos, d.gas ? a_mat : kMist, n / 2, d.speed * 1.3f);
			break;
		case Kind::Residue:
			SeedResidue(a_caster, a_pos, a_mat, a_energy);
			break;
		case Kind::Flash:
			{
				FLP::Emit::FuelScope fuel(a_mat);  // flash burns in a_mat's colour
				Burst(a_pos, kEmber, n, 3.4f);
			}
			(void)FLP::Morph::DamageRadiusAs(a_pos.x, a_pos.y, a_pos.z, 90.0f, a_energy * 0.20f, kEmber);
			break;
		case Kind::Implode:
			(void)FLP::Morph::DamageRadiusAs(a_pos.x, a_pos.y, a_pos.z, 55.0f, a_energy * 0.45f, a_mat);
			if (a_caster) {
				for (auto* victim : Targeting::ActorsNearPoint(a_caster, a_pos, 160.0f, a_caster)) {
					if (!victim) {
						continue;
					}
					auto dir = a_pos - victim->GetPosition();
					if (dir.Unitize() > 0.0f) {
						(void)Motion::Push(victim, dir * 240.0f);
					}
				}
			}
			break;
		case Kind::Sparks:
			Burst(a_pos, kPlasma, n / 2, 3.6f);
			ChainFrom(a_caster, a_pos, a_mat, a_energy);
			break;
		case Kind::Solidify:
		case Kind::Crystal:
			Burst(a_pos, kIce, n / 2, 1.4f);
			(void)FLP::Morph::DamageRadiusAs(a_pos.x, a_pos.y, a_pos.z, 70.0f, a_energy * 0.18f, kIce);
			break;
		case Kind::Collapse:
			Burst(a_pos, kPlasma, n, 2.8f);
			break;
		case Kind::Char:
			{
				FLP::Emit::FuelScope fuel(a_mat);
				Burst(a_pos, kEmber, n / 2, 2.2f);
			}
			break;
		case Kind::Web:
			(void)FLP::Morph::ReactRadius(a_pos.x, a_pos.y, a_pos.z, 110.0f, a_mat, a_mat, 0.55f);
			break;
		}

		if (d.shatter) {
			(void)FLP::Morph::DamageRadiusAs(a_pos.x, a_pos.y, a_pos.z, 80.0f, a_energy * 0.25f, a_mat);
		}

		if (!PhaseReady(d, a_instability, a_energy)) {
			return;
		}

		switch (d.phaseAction) {
		case Phase::None:
			break;
		case Phase::PhaseFluid:
			Burst(a_pos, kMist, n, d.speed * 1.4f);
			break;
		case Phase::Ignite:
		case Phase::FlameJet:
			{
				FLP::Emit::FuelScope fuel(a_mat);  // the flame takes the burning material's chemistry
				Burst(a_pos, kEmber, n, 3.0f);
			}
			(void)FLP::Morph::ReactRadius(a_pos.x, a_pos.y, a_pos.z, 100.0f, a_mat, kEmber, 0.40f);
			break;
		case Phase::LavaBurst:
			Burst(a_pos, kLava, n / 2, 1.6f);
			(void)FLP::Morph::ReactRadius(a_pos.x, a_pos.y, a_pos.z, 120.0f, a_mat, kLava, 0.50f);
			break;
		case Phase::Crystallize:
		case Phase::Solidify:
		case Phase::Harden:
		case Phase::Condense:
			Burst(a_pos, kIce, n / 2, 1.2f);
			break;
		case Phase::ChainLink:
		case Phase::ArcBurst:
			ArcChain(a_caster, a_pos, a_mat, a_energy * 1.15f);
			break;
		case Phase::PhaseOut:
			Burst(a_pos, a_mat, n / 3, 0.8f);
			break;
		case Phase::Teleport:
			if (a_caster) {
				for (auto* victim : Targeting::ActorsNearPoint(a_caster, a_pos, 140.0f, a_caster)) {
					if (!victim) {
						continue;
					}
					auto delta = victim->GetPosition() - a_pos;
					if (delta.Unitize() <= 0.0f) {
						delta = RE::NiPoint3{ 1.0f, 0.0f, 0.0f };
					}
					(void)Motion::Push(victim, delta * 280.0f);
				}
			}
			break;
		}

		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[MaterialFx] break mat {} death {} phase {} E={:.0f} I={:.2f}",
				a_mat,
				static_cast<unsigned>(d.death),
				static_cast<unsigned>(d.phaseAction),
				a_energy,
				a_instability);
		}
	}

	void ArcChain(RE::Actor* a_caster, const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_energy)
	{
		ChainFrom(a_caster, a_pos, a_mat, a_energy);
	}

	float ShoveMul(std::uint32_t a_mat)
	{
		switch (FLP::Catalog::DeathOf(a_mat)) {
		case Kind::Web:
		case Kind::Solidify:
		case Kind::Crystal:
			return 0.35f;
		case Kind::Implode:
			return 0.20f;
		case Kind::Flash:
			return 1.35f;
		default:
			break;
		}
		if (FLP::Catalog::IsSolid(a_mat) || FLP::Catalog::IsGranular(a_mat)) {
			return 1.15f;
		}
		return 1.0f;
	}

	bool WantsDetach(std::uint32_t a_mat)
	{
		const auto& d = FLP::Catalog::Get(a_mat);
		if (d.shatter || d.solid || d.granular || d.tissue) {
			return true;
		}
		return d.viscosity >= 0.55f;
	}

	float MergeEnergy(std::uint32_t a_mat, float a_addedMass)
	{
		return FLP::Catalog::MergeDamage(a_mat) * std::max(0.0f, a_addedMass) * 40.0f;
	}

	float MergeInstability(std::uint32_t a_mat, float a_addedMass)
	{
		return FLP::Catalog::MergeInstability(a_mat) * std::max(0.0f, a_addedMass);
	}

	void Update(float a_seconds)
	{
		if (g_residue.empty() || a_seconds <= 0.0f) {
			return;
		}
		for (auto it = g_residue.begin(); it != g_residue.end();) {
			it->remain -= a_seconds;
			it->pulse += a_seconds;
			if (it->pulse >= 0.45f) {
				it->pulse = 0.0f;
				Burst(it->pos, it->material, 10, 0.7f);
				HitWorld(it->pos, it->material, it->radius, it->dps * 8.0f);
				auto* caster = it->caster ? RE::TESForm::LookupByID<RE::Actor>(it->caster) : nullptr;
				auto* anchor = caster ? static_cast<RE::TESObjectREFR*>(caster)
					: static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton());
				if (anchor) {
					const auto& d = FLP::Catalog::Get(it->material);
					for (auto* victim : Targeting::ActorsNearPoint(anchor, it->pos, it->radius, caster)) {
						if (!victim) {
							continue;
						}
						Wound(victim, it->dps * 0.45f, it->material);
						Soak(victim, it->material, it->dps * 0.45f, WantsDetach(it->material));
						if (d.emitLiquid || d.viscosity >= 0.35f) {
							(void)FLP::Emit::StreamFromActor(victim, it->material, 8, d.speed * 0.5f, false);
						}
					}
				}
			}
			if (it->remain <= 0.0f) {
				it = g_residue.erase(it);
			} else {
				++it;
			}
		}
	}

	void Clear()
	{
		g_residue.clear();
	}
}
