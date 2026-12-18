#pragma once

#include "PowerTypes.h"

namespace RE
{
	class MagicItem;
}

namespace SWP::SpellScaling
{
	// Temporarily scales a spell/power's effect magnitudes for one cast, then restores.
	class ScopedMagnitudes
	{
	public:
		ScopedMagnitudes(RE::MagicItem* a_spell, const PowerParams& a_params, const ScalingConfig& a_baseConfig);
		~ScopedMagnitudes();

		ScopedMagnitudes(const ScopedMagnitudes&) = delete;
		ScopedMagnitudes& operator=(const ScopedMagnitudes&) = delete;

		[[nodiscard]] bool Applied() const noexcept { return _applied; }

	private:
		RE::MagicItem* _spell{ nullptr };
		bool           _applied{ false };

		struct Backup
		{
			RE::EffectItem*   item{ nullptr };
			RE::EffectItemData data{};
		};
		std::vector<Backup> _backups;
	};
}
