#include "Piercing.h"

#include "BodyMaterial.h"
#include "Config.h"
#include "Construct.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"

#include "EmitQueue.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <unordered_set>

namespace ARC::Piercing
{
	namespace
	{
		int  g_depth{ 0 };
		int  g_tagDepth{ 0 };
		bool g_inited{ false };
		bool g_armed{ false };
		std::uint32_t g_hitsThisCast{ 0 };

		std::unordered_set<RE::TESFormID> g_live;
		std::mt19937 g_rng{ std::random_device{}() };

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().PiercingEnabled();
		}

		[[nodiscard]] bool Roll(float a_chance)
		{
			std::uniform_real_distribution<float> dist(0.0f, 1.0f);
			return dist(g_rng) < std::clamp(a_chance, 0.0f, 1.0f);
		}

		[[nodiscard]] float ResistOf(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return 0.0f;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->damageResist) {
				return 0.0f;
			}
			return std::max(0.0f, a_actor->GetActorValue(*av->damageResist));
		}

		void NotePenetration()
		{
			++g_hitsThisCast;
			const float gain = std::max(0.0f, Config::Get().PiercingInstabilityGain());
			const float slice = std::max(1.0f, Construct::LastCost() * 0.04f);
			(void)Overheat::Add(slice, 1.0f + gain, false);
		}

		[[nodiscard]] float KeepFor(Medium a_medium, float a_base)
		{
			float keep = a_base;
			switch (a_medium) {
			case Medium::Soft:
				keep *= 1.12f;
				break;
			case Medium::Wood:
				keep *= 0.85f;
				break;
			case Medium::Armored:
				keep *= 0.68f;
				break;
			case Medium::Stone:
				keep *= 0.48f;
				break;
			case Medium::Metal:
				keep *= 0.55f;
				break;
			}
			return std::clamp(keep, 0.12f, 0.92f);
		}

		void ApplyKeep(float& a_speed, float a_keep)
		{
			const float keep = std::clamp(a_keep, 0.05f, 1.0f);
			a_speed *= std::sqrt(keep);
		}
	}

	void Init()
	{
		g_inited = true;
		(void)g_inited;
	}

	void Update(float)
	{
	}

	bool SpellHasPiercing(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kPiercingKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasPiercing(spell)) {
					_tag = true;
					break;
				}
			}
		}
		++g_depth;
		if (_tag) {
			++g_tagDepth;
			g_armed = true;
			g_hitsThisCast = 0;
		} else if (g_tagDepth == 0) {
			g_armed = false;
		}
	}

	CastScope::~CastScope()
	{
		if (_tag && g_tagDepth > 0) {
			--g_tagDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_tagDepth > 0;
	}

	bool Armed()
	{
		return Enabled() && g_armed;
	}

	bool Live()
	{
		return Active() || Armed();
	}

	float ExtraInstability()
	{
		if (!Live()) {
			return 0.0f;
		}
		const float gain = std::max(0.0f, Config::Get().PiercingInstabilityGain());
		return gain * (1.0f + static_cast<float>(g_hitsThisCast) * 0.20f);
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasPiercing(spell)) {
				return std::max(0.0f, Config::Get().PiercingInstabilityGain());
			}
		}
		return 0.0f;
	}

	bool RiskMode()
	{
		return Config::Get().PiercingRiskMode();
	}

	bool MayHitAlly(RE::Actor* a_caster, RE::Actor* a_victim)
	{
		if (!a_caster || !a_victim || a_victim->IsHostileToActor(a_caster)) {
			return true;
		}
		return RiskMode();
	}

	float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim)
	{
		if (!a_caster || !a_victim || a_victim->IsHostileToActor(a_caster)) {
			return 1.0f;
		}
		return std::clamp(Config::Get().PiercingFriendlyDamage(), 0.0f, 1.0f);
	}

	std::uint32_t MultiHitCap()
	{
		return std::clamp(Config::Get().PiercingMultiHitCap(), 2u, 8u);
	}

	float EnergyRetention()
	{
		return std::clamp(Config::Get().PiercingEnergyRetention(), 0.40f, 0.85f);
	}

	float ArmorIgnore()
	{
		return std::clamp(Config::Get().PiercingArmorIgnore(), 0.20f, 0.60f);
	}

	// Name kept for the header API; world space is metres, so this is metres.
	float DepthUnits()
	{
		return std::clamp(Config::Get().PiercingPenetrationDepth(), 0.50f, 3.0f);
	}

	Medium Classify(RE::Actor* a_victim)
	{
		if (!a_victim) {
			return Medium::Soft;
		}
		if (const auto mat = BodyMaterial::Of(a_victim)) {
			using M = FLP::Emit::Material;
			const auto id = *mat;
			if (id == static_cast<std::uint32_t>(M::Wood) ||
			    id == static_cast<std::uint32_t>(M::Paper)) {
				return Medium::Wood;
			}
			if (id == static_cast<std::uint32_t>(M::Ceramic) ||
			    id == static_cast<std::uint32_t>(M::Sand) ||
			    id == static_cast<std::uint32_t>(M::Glass) ||
			    id == static_cast<std::uint32_t>(M::Bone)) {
				return Medium::Stone;
			}
			if (id == static_cast<std::uint32_t>(M::Metal) ||
			    id == static_cast<std::uint32_t>(M::Iron) ||
			    id == static_cast<std::uint32_t>(M::Alloy) ||
			    id == static_cast<std::uint32_t>(M::Silver) ||
			    id == static_cast<std::uint32_t>(M::Copper) ||
			    id == static_cast<std::uint32_t>(M::Brass) ||
			    id == static_cast<std::uint32_t>(M::Gold) ||
			    id == static_cast<std::uint32_t>(M::Magnetite)) {
				return Medium::Metal;
			}
			if (id == static_cast<std::uint32_t>(M::Chitin)) {
				return Medium::Armored;
			}
			if (id == static_cast<std::uint32_t>(M::Flesh) ||
			    id == static_cast<std::uint32_t>(M::Blood) ||
			    id == static_cast<std::uint32_t>(M::Gel) ||
			    id == static_cast<std::uint32_t>(M::Slime) ||
			    id == static_cast<std::uint32_t>(M::Mist)) {
				return Medium::Soft;
			}
		}
		if (ResistOf(a_victim) >= 12.0f) {
			return Medium::Armored;
		}
		return Medium::Soft;
	}

	float ScaleDamage(RE::Actor* a_caster, RE::Actor* a_victim, float a_damage)
	{
		float damage = a_damage * FriendlyScale(a_caster, a_victim);
		const auto medium = Classify(a_victim);
		if (medium == Medium::Armored || medium == Medium::Metal) {
			damage *= 1.0f + ArmorIgnore() * 0.35f;
		}
		return damage;
	}

	After ConsumeHit(
		RE::Actor*          a_caster,
		RE::Actor*          a_victim,
		std::uint32_t&      a_hitsUsed,
		float&              a_speed,
		float*              a_potential,
		RE::NiPoint3&       a_pos,
		const RE::NiPoint3& a_dir)
	{
		if (!Enabled() || a_hitsUsed >= MultiHitCap()) {
			return After::Stop;
		}

		const bool ally = a_caster && a_victim && !a_victim->IsHostileToActor(a_caster);
		if (ally && !MayHitAlly(a_caster, a_victim)) {
			++a_hitsUsed;
			a_pos = a_pos + (a_dir * DepthUnits());
			return After::Continue;
		}

		const auto  medium = Classify(a_victim);
		const float keep = KeepFor(medium, EnergyRetention());
		ApplyKeep(a_speed, keep);
		if (a_potential) {
			*a_potential *= keep;
		}
		++a_hitsUsed;
		NotePenetration();

		if (a_hitsUsed >= MultiHitCap() || a_speed < 0.11f /* m/s */ || keep < 0.18f) {
			return After::Stop;
		}

		a_pos = a_pos + (a_dir * DepthUnits());
		Announce(a_pos, a_dir);

		float rico = std::clamp(Config::Get().PiercingRicochetChance(), 0.05f, 0.25f);
		if (medium == Medium::Metal) {
			rico = std::min(0.45f, rico * 2.0f);
		} else if (medium == Medium::Stone) {
			rico = std::min(0.35f, rico * 1.4f);
		} else {
			rico *= 0.45f;
		}
		if (Roll(rico)) {
			return After::Ricochet;
		}
		return After::Continue;
	}

	void Announce(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir)
	{
		Triggers::RememberHit(a_pos);
		const auto mat = Construct::LastMaterial();
		VisualFx::OverlayBurst(a_pos, mat, 0.55f);
		if (Config::Get().PiercingExitBurst()) {
			MaterialFx::HitWorld(a_pos, mat, 0.69f, 28.0f); // radius metres
		}
		(void)a_dir;
	}

	void Attach(RE::TESFormID a_id)
	{
		if (a_id) {
			g_live.insert(a_id);
		}
	}

	bool Has(RE::TESFormID a_id)
	{
		return a_id && g_live.contains(a_id);
	}

	void OnProjectileImpact(RE::TESFormID a_id, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir)
	{
		if (!Has(a_id) && !Live()) {
			return;
		}
		g_live.erase(a_id);
		// Native TES missiles still die on kDestroy. Plugin-flown rounds
		// (Flight and the first-twelve) are the pierce path. Exit debris only.
		Announce(a_pos, a_dir);
	}

	void Clear()
	{
		g_depth = 0;
		g_tagDepth = 0;
		g_armed = false;
		g_hitsThisCast = 0;
		g_live.clear();
	}
}
