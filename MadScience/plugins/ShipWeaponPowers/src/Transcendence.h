#pragma once

#include "PowerTypes.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace SWP
{
	// One living-hull family from ArcaneConduit/Assets/Transcendence/ship_registry.json.
	// Exterior GLBs/skins stay in the pack; this is the runtime organ / swarm / physics row.
	struct HullDef
	{
		std::string id;
		std::string family;
		std::string variant;
		std::string droneId;
		int         eggCapacity{ 0 };
		int         maxActive{ 0 };
		float       rebuildSeconds{ 2.0f };
		float       mass{ 200.0f };
		float       thrustRatio{ 2.0f };
		float       maxSpeed{ 16.0f };
		float       crashOutMult{ 1.0f };
		float       weaponDamageMult{ 1.0f };
		bool        scaleLaunchers{ false };
		bool        camouflage{ false };
	};

	namespace Transcendence
	{
		void Load(const TranscendenceConfig& a_cfg);

		[[nodiscard]] const HullDef* Find(std::string_view a_id);
		[[nodiscard]] std::size_t    Count() noexcept;

		// spaceShark / scSpaceShark / Scout / Apex. Segment/tail/drone are not heads.
		[[nodiscard]] bool IsSharkLine(std::string_view a_id);

		// voidShark / scVoidShark / Wraith / Oracle. Segment/tail/drone are not heads.
		[[nodiscard]] bool IsVoidSharkLine(std::string_view a_id);

		[[nodiscard]] bool IsMantaLine(std::string_view a_id);
		[[nodiscard]] bool IsHornLine(std::string_view a_id);
		[[nodiscard]] bool IsLeviathanLine(std::string_view a_id);

		// Normalized family key for armor layout (spaceShark, voidShark, …).
		[[nodiscard]] std::string ArmorFamilyKey(std::string_view a_familyLine, std::string_view a_familyId);

		[[nodiscard]] ArmorLayoutDef ArmorLayoutFor(std::string_view a_familyKey);

		// Nova Drift hull-role breadcrumbs (TX CrossMod evolved ships) as
		// runtime muls — not Transcendence items.
		struct FamilyDrift
		{
			std::string_view ndKit{ "none" };
			float            shieldMaxMul{ 1.0f };
			float            shieldRegenMul{ 1.0f };
			float            cloakDmgMul{ 1.0f };
			float            ramMul{ 1.0f };
			float            venomOnSpill{ 0.0f };
			bool             broodHealsShield{ false };
			float            extraHexChance{ 0.0f };
			float            energizedAt{ 0.0f };
			float            energizedDmg{ 1.0f };
			float            collapseBlast{ 1.0f };
			float            resizeMin{ 0.70f };
			float            resizeMax{ 1.50f };
			float            scalePerLevel{ 0.0f };
			float            xpMul{ 1.0f };
		};

		[[nodiscard]] FamilyDrift DriftTraitsOf(std::string_view a_familyKey);

		// Scout/Wraith (lv < first rank gate) → Hunter → Apex/Oracle (lv >= third gate).
		[[nodiscard]] std::string ResolveId(
			std::string_view         a_requested,
			int                      a_level,
			const std::vector<int>&  a_rankAtLevels);
	}
}
