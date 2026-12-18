#include "SpellScaling.h"

#include "RE/E/EffectArchetypes.h"
#include "RE/E/EffectItem.h"
#include "RE/E/EffectSetting.h"
#include "RE/M/MagicItem.h"

#include <algorithm>

namespace SWP::SpellScaling
{
	namespace
	{
		[[nodiscard]] float SafeRatio(float a_scaled, float a_base, float a_fallback = 1.0f)
		{
			if (a_base <= 0.0f) {
				return a_fallback;
			}
			return a_scaled / a_base;
		}

		void ScaleEffect(RE::EffectItem* a_item, float dmgMul, float radMul, float durMul)
		{
			if (!a_item || !a_item->effectSetting) {
				return;
			}

			const auto archetype = a_item->effectSetting->data.archetype.get();

			switch (archetype) {
			case RE::EffectArchetypes::ArchetypeID::kDamage:
			case RE::EffectArchetypes::ArchetypeID::kValueModifier:
			case RE::EffectArchetypes::ArchetypeID::kDualValueModifier:
			case RE::EffectArchetypes::ArchetypeID::kPeakValueModifier:
			case RE::EffectArchetypes::ArchetypeID::kCapacityValueModifier:
			case RE::EffectArchetypes::ArchetypeID::kAccumulatingMagnitude:
				a_item->data.magnitude *= dmgMul;
				break;
			default:
				break;
			}

			if (a_item->data.area > 0.0f) {
				a_item->data.area *= radMul;
			}

			if (a_item->data.duration > 0) {
				a_item->data.duration = static_cast<std::int32_t>(
					std::max(1.0f, static_cast<float>(a_item->data.duration) * durMul));
			}

			// Hazard / spawn effects often carry radius in magnitude instead of area.
			if (archetype == RE::EffectArchetypes::ArchetypeID::kSpawnHazard && a_item->data.magnitude > 0.0f) {
				a_item->data.magnitude *= radMul;
			}
		}
	}

	ScopedMagnitudes::ScopedMagnitudes(RE::MagicItem* a_spell, const PowerParams& a_params, const ScalingConfig& a_baseConfig)
	{
		if (!a_spell) {
			return;
		}

		const float dmgMul = SafeRatio(a_params.damage, a_baseConfig.baseDamage);
		const float radMul = SafeRatio(a_params.radius, a_baseConfig.baseRadius);
		const float durMul = SafeRatio(a_params.duration, a_baseConfig.baseDuration);

		if (dmgMul == 1.0f && radMul == 1.0f && durMul == 1.0f) {
			return;
		}

		_spell = a_spell;
		for (auto* item : a_spell->listOfEffects) {
			if (!item) {
				continue;
			}
			_backups.push_back({ item, item->data });
			ScaleEffect(item, dmgMul, radMul, durMul);
		}

		_applied = !_backups.empty();
	}

	ScopedMagnitudes::~ScopedMagnitudes()
	{
		if (!_spell) {
			return;
		}
		for (const auto& backup : _backups) {
			if (backup.item) {
				backup.item->data = backup.data;
			}
		}
	}
}
