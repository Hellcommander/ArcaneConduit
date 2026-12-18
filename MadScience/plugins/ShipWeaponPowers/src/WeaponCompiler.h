#pragma once

#include "Organs.h"
#include "PowerTypes.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace RE
{
	class SpellItem;
}

namespace SWP::WeaponCompiler
{
	struct HexOffset
	{
		std::uint32_t index{ 12 };
		float         x{ 0.0f };
		float         y{ 0.0f };
		HexPattern    pattern{ HexPattern::Focus };
	};

	struct GridHints
	{
		bool          orbit{ false };
		bool          twining{ false };
		std::uint32_t extraProjectiles{ 1 };
		std::uint32_t triggerMask{ 0 };
		float         instability{ 0.0f };
	};

	struct Input
	{
		std::string_view  editorID;
		School            school{ School::Unknown };
		std::uint32_t     powerFormID{ 0 };
		std::uint32_t     hexIndex{ 12 };
		int               rank{ 1 };
		std::uint32_t     lastSpellHash{ 0 };
		std::uint32_t     sameStreak{ 0 };
		float             activeCompiles{ 0.0f };
		GridHints         grid{};
	};

	struct Blueprint
	{
		WeaponClass   cls{ WeaponClass::BoltEmitter };
		float         damageMul{ 1.0f };
		float         radiusMul{ 1.0f };
		float         durationMul{ 1.0f };
		float         cooldownMul{ 1.0f };
		float         velMul{ 1.0f };
		float         instabilityMul{ 1.0f };
		float         aetherMul{ 1.0f };
		std::uint32_t extraHexes{ 0 };
		std::uint32_t orbitNodes{ 0 };
		std::uint32_t tetherCount{ 0 };
		std::uint32_t triggerMask{ 0 };
		HexOffset     hex{};
		bool          voidPhase{ false };
		bool          surge{ false };
		bool          forbidden{ false };  // handheld-only Conduit verb
		std::string   label;
	};

	[[nodiscard]] std::string_view ClassName(WeaponClass a_cls) noexcept;
	[[nodiscard]] std::string_view PatternName(HexPattern a_pattern) noexcept;

	[[nodiscard]] std::uint32_t HashSpell(std::string_view a_editorID) noexcept;

	[[nodiscard]] HexOffset ResolveHex(std::uint32_t a_index, const WeaponCompilerConfig& a_cfg);

	[[nodiscard]] WeaponClass Classify(
		std::string_view  a_editorID,
		School            a_school,
		RE::SpellItem*    a_spell,
		const GridHints&  a_grid,
		int               a_rank);

	[[nodiscard]] GridHints ReadLiveGrid();

	[[nodiscard]] Blueprint Compile(const Input& a_in, const WeaponCompilerConfig& a_cfg);

	void Apply(ShotCompile& a_shot, const Blueprint& a_bp);
}
