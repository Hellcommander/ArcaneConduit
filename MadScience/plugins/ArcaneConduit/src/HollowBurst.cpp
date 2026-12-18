#include "HollowBurst.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Kinetics.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"

#include "MaterialCatalog.h"

#include "RE/A/Actor.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace ARC::HollowBurst
{
	namespace
	{
		std::unordered_set<RE::TESFormID> g_spent;

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().HollowBurstEnabled();
		}

		[[nodiscard]] std::uint32_t VoidMat(std::uint32_t a_material)
		{
			if (a_material) {
				return a_material;
			}
			if (const auto tar = FLP::Catalog::Lookup("tar"); tar.has_value() && *tar) {
				return *tar;
			}
			return Construct::LastMaterial();
		}
	}

	void Clear()
	{
		g_spent.clear();
	}

	bool TryConsume(RE::TESFormID a_id)
	{
		if (!a_id) {
			return true;
		}
		return g_spent.insert(a_id).second;
	}

	void Pop(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_parentDamage,
		std::uint32_t       a_material,
		float               a_frac)
	{
		if (!Enabled() || !a_caster || a_parentDamage <= 0.05f) {
			return;
		}
		const auto& cfg = Config::Get();
		const float rawFrac = a_frac >= 0.0f ? a_frac : cfg.HollowBurstDamageFrac();
		const float frac = std::clamp(rawFrac, 0.05f, 1.0f);
		const float radius = std::max(40.0f, cfg.HollowBurstRadius());
		const float damage = std::min(a_parentDamage * frac, cfg.HollowBurstMaxDamage());
		if (damage <= 0.05f) {
			return;
		}

		const auto mat = VoidMat(a_material);
		Triggers::RememberHit(a_pos);
		VisualFx::OverlayBurst(a_pos, mat, 0.42f + frac * 0.35f);
		Audio::Play("field_burst", a_pos, false);

		const auto nearby = Targeting::ActorsNearPoint(
			static_cast<RE::TESObjectREFR*>(a_caster),
			a_pos,
			radius,
			a_caster);
		for (auto* victim : nearby) {
			if (!victim || victim->IsDead()) {
				continue;
			}
			if (!victim->IsHostileToActor(a_caster) && !cfg.HollowBurstHurtsFriendly()) {
				continue;
			}
			Kinetics::ApplyDamage(victim, damage);
		}

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[HollowBurst] void pop dmg={:.1f} ({:.0f}% of {:.1f}) r={:.0f}",
				damage,
				frac * 100.0f,
				a_parentDamage,
				radius);
		}
	}
}
