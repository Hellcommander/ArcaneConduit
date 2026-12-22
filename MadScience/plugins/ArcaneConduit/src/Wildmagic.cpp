#include "Wildmagic.h"
#include "ModifierImpact.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <atomic>
#include <random>
#include <string>
#include <vector>

namespace ARC::Wildmagic
{
	namespace
	{
		int  g_depth{ 0 };
		int  g_wildDepth{ 0 };
		bool g_inited{ false };

		RE::TESFormID g_hazard{ 0 };
		std::mt19937  g_rng{ std::random_device{}() };
		float         g_chaosAcc{ 0.0f };
		// Seconds a wild spell is still in flight after its cast. The cast
		// scope (Active) closes before the plugin tick runs, so Update rolls
		// TriggerChaos against this window instead: "flies -> Update rolls".
		// Atomic: CastScope runs on the cast path, Update on the tick.
		std::atomic<float> g_wildFlight{ 0.0f };

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().WildmagicEnabled();
		}

		[[nodiscard]] bool Roll(float a_chance)
		{
			if (a_chance <= 0.0f) {
				return false;
			}
			if (a_chance >= 1.0f) {
				return true;
			}
			std::uniform_real_distribution<float> dist(0.0f, 1.0f);
			return dist(g_rng) < a_chance;
		}

		[[nodiscard]] float DamageScale(RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return 1.0f;
			}
			if (a_victim == a_caster) {
				return Config::Get().WildmagicFriendlyDamage();
			}
			if (!a_victim->IsHostileToActor(a_caster)) {
				if (!RiskMode()) {
					return Config::Get().WildmagicFriendlyDamage();
				}
			}
			return 1.0f;
		}

		void InstabilityPulse(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			float               a_arcane,
			float               a_potential,
			const FieldDelivery::Impact* hit = nullptr)
		{
			const auto& cfg = Config::Get();
			const float radius = hit ? FromLegacyUnits(cfg.WildmagicPulseRadius()) * hit->traits.tuning.extent :
				std::max(1.0f, cfg.WildmagicPulseRadius());
			const float energy = std::max(0.0f, a_arcane) + std::max(0.0f, a_potential);
			const float damage = (energy / 100.0f) * cfg.WildmagicPulseDamageScale();
			const auto  mat = hit ? hit->material : Construct::LastMaterial();

			if (!hit) {
				Triggers::RememberHit(a_pos);
				Triggers::ReportImpact();
			}
			MaterialFx::HitWorld(a_pos, mat, radius, energy);

			if (g_hazard && a_caster) {
				(void)VmBridge::PlaceHazardAt(g_hazard, a_caster, a_pos);
			}

			if (damage <= 0.05f || !a_caster) {
				return;
			}

			const auto nearby = Targeting::ActorsNearPoint(
				static_cast<RE::TESObjectREFR*>(a_caster), a_pos, radius, a_caster);
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (!RiskMode() && victim != a_caster && !victim->IsHostileToActor(a_caster)) {
					continue;
				}
				const float scaled = damage * DamageScale(a_caster, victim);
				if (scaled <= 0.05f) {
					continue;
				}
				Kinetics::ApplyDamage(victim, scaled);
				MaterialFx::Wound(victim, scaled, mat);
			}

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Wildmagic] InstabilityPulse r={:.0f} E={:.0f} dmg={:.1f}",
					radius,
					energy,
					damage);
			}
		}

		// Elemental drift: while the wild cast is live, each second rolls
		// fElementalDriftRate to slide the cast's material to another base
		// spell's -- the next bursts, wounds and visuals read the new one.
		void Drift()
		{
			static std::vector<std::string> materials;
			if (materials.empty()) {
				for (const auto& f : Config::Get().Forms()) {
					if (!f.material.empty() && std::ranges::find(materials, f.material) == materials.end()) {
						materials.push_back(f.material);
					}
				}
			}
			if (materials.empty()) {
				return;
			}
			std::uniform_int_distribution<std::size_t> pick(0, materials.size() - 1);
			const auto& to = materials[pick(g_rng)];
			Construct::RememberMaterial(to);
			if (Config::Get().Verbose()) {
				REX::DEBUG("[Wildmagic] elemental drift -> {}", to);
			}
		}

		// Energy leak: the unstable cast bleeds a little energy into everything
		// within fEnergyLeakRadius of the caster each second (friendlies take
		// fFriendlyDamage of it unless bRiskMode).
		void Leak(RE::Actor* a_caster)
		{
			if (!a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			float       radius = cfg.WildmagicEnergyLeakRadius();
			if (radius > 40.0f) {
				radius /= 70.0f;  // legacy units (the INI still says 500): metres
			}
			const float damage = cfg.WildmagicPulseDamageScale() * cfg.WildmagicChaosBurstScale() * 0.25f;
			if (radius <= 0.1f || damage <= 0.05f) {
				return;
			}
			const auto pos = a_caster->GetPosition();
			const auto mat = Construct::LastMaterial();
			MaterialFx::HitWorld(pos, mat, radius * 0.5f, damage * 2.0f);
			for (auto* victim : Targeting::ActorsNearPoint(static_cast<RE::TESObjectREFR*>(a_caster), pos, radius, a_caster)) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				const float scaled = damage * DamageScale(a_caster, victim);
				if (scaled > 0.05f) {
					Kinetics::ApplyDamage(victim, scaled);
					MaterialFx::Wound(victim, scaled, mat);
				}
			}
		}

		void ChaosBurst(RE::Actor* a_caster)
		{
			if (!a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			const float radius = cfg.WildmagicPulseRadius() * 0.55f;
			const float damage = cfg.WildmagicPulseDamageScale() * cfg.WildmagicChaosBurstScale();
			const auto  pos = a_caster->GetPosition();
			const auto  mat = Construct::LastMaterial();

			Triggers::RememberHit(pos);
			Triggers::ReportImpact();
			MaterialFx::HitWorld(pos, mat, radius, damage * 10.0f);

			const auto nearby = Targeting::ActorsNearPoint(
				static_cast<RE::TESObjectREFR*>(a_caster), pos, radius, a_caster);
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (!RiskMode() && !victim->IsHostileToActor(a_caster)) {
					continue;
				}
				const float scaled = damage * DamageScale(a_caster, victim);
				if (scaled > 0.05f) {
					Kinetics::ApplyDamage(victim, scaled);
					MaterialFx::Wound(victim, scaled, mat);
				}
			}
		}
	}

	void Init()
	{
		g_inited = true;
		g_hazard = 0;
		if (auto* haz = SFCF::Forms::ByEditorID("Arc_Hazd_Wildmagic")) {
			g_hazard = haz->GetFormID();
		}
	}

	bool SpellHasWildmagic(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kWildmagicKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasWildmagic(spell)) {
					_wild = true;
					break;
				}
			}
		}
		++g_depth;
		if (_wild) {
			++g_wildDepth;
			const float life = std::max(1.0f, Config::Get().DefaultFormLife());
			if (g_wildFlight.load() < life) {
				g_wildFlight.store(life);
			}
		}
	}

	CastScope::~CastScope()
	{
		if (_wild && g_wildDepth > 0) {
			--g_wildDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_wildDepth > 0;
	}

	bool RiskMode()
	{
		return Config::Get().WildmagicRiskMode();
	}

	float ExtraInstability()
	{
		if (!Active()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().WildmagicInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasWildmagic(spell)) {
				return std::max(0.0f, Config::Get().WildmagicInstabilityGain());
			}
		}
		return 0.0f;
	}

	void Update(float a_dt)
	{
		if (a_dt > 0.0f) {
			g_wildFlight.store(std::max(0.0f, g_wildFlight.load() - a_dt));
		}
		if (!Enabled() || (!Active() && g_wildFlight.load() <= 0.0f) || a_dt <= 0.0f) {
			g_chaosAcc = 0.0f;
			return;
		}

		const auto& cfg = Config::Get();
		g_chaosAcc += a_dt;
		// One roll opportunity per ~1s of Active cast scope (FireBranch is short;
		// sticky Active during nested scopes still accumulates).
		while (g_chaosAcc >= 1.0f) {
			g_chaosAcc -= 1.0f;
			if (Roll(cfg.WildmagicTriggerChaos())) {
				ChaosBurst(Essence::PlayerActor());
			}
			if (Roll(cfg.WildmagicElementalDriftRate())) {
				Drift();
			}
			Leak(Essence::PlayerActor());
		}
	}

	void ImpactAt(RE::Actor* caster, const FieldDelivery::Impact& hit)
	{
		const float chance = Config::Get().WildmagicMutationChance() * hit.traits.tuning.secondary;
		if (Enabled() && Roll(std::clamp(chance, 0.f, 1.f)))
			InstabilityPulse(caster, hit.point, hit.traits.impactCost, 0.f, &hit);
	}

	bool OnBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential)
	{
		if (!Enabled()) {
			return false;
		}
		if (!Roll(Config::Get().WildmagicMutationChance())) {
			return false;
		}
		// Slice 1: InstabilityPulse only.
		InstabilityPulse(a_caster, a_pos, a_arcane, a_potential);
		return true;
	}

	void Clear()
	{
		g_depth = 0;
		g_wildDepth = 0;
		g_chaosAcc = 0.0f;
		g_wildFlight.store(0.0f);
	}
}
