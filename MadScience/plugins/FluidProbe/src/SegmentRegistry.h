#pragma once

// Opt-in segmented-mesh registry. Discovery runs when 3D attaches and only
// records nodes that already carry authoring tags. No universal mesh scan,
// no runtime fracture, no Havok rebuild. Node pointers are never stored —
// 3D rebuilds resolve by name.

#include "FluidTags.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace RE
{
	class NiAVObject;
	class TESObjectREFR;
}

namespace FLP::Seg
{
	enum class Role : std::uint8_t
	{
		Tile = 0,
		Detach = 1,
		Group = 2,
		Break = 3,
		Limb = 4
	};

	struct Bound
	{
		float cx{ 0 };
		float cy{ 0 };
		float cz{ 0 };
		float radius{ 0 };
	};

	struct Behavior
	{
		BreakMode     mode{ BreakMode::Detach };
		float         hp{ 40.0f };
		float         impulse{ 2.0f };
		std::uint32_t debris{ 128 };
		bool          sparks{ false };
		bool          shatter{ false };
		bool          emitLiquid{ false };
	};

	struct Record
	{
		std::string   key;
		std::string   nodeName;
		std::uint32_t material{ 0 };
		BreakMode     mode{ BreakMode::Detach };
		Role          role{ Role::Tile };
		float         hp{ 40.0f };
		float         impulse{ 0.0f };
		float         hardness{ 0.5f }; // [0,1]; 0.5 is legacy-neutral
		std::optional<float> minWearSpeed; // metres/second; flight wear only
		std::optional<float> minWearHeatC; // Celsius; flight wear only
		float         lifetime{ 0.0f };
		float         detachFill{ -1.0f };
		Bound         bound;
		std::string   swap;
		std::string   reveal;
		std::string   group;
		std::string   hazard;
		std::string   anim;
		bool          hasMat{ false };
		bool          hasLeak{ false };
		bool          pipe{ false };
		bool          startHidden{ false };
		std::uint32_t leak{ 0 };
		float         crack{ -1.0f };
		float         radius{ 0.0f };
		float         drip{ 0.0f };
		std::string   chain;
		float         chainDmg{ -1.0f };
		std::uint32_t weak{ 0 };
		std::uint32_t resist{ 0 };
		bool          hasWeak{ false };
		bool          hasResist{ false };
	};

	// Parse a held mesh under its own weapon bone. Never overwrite actor overlays.
	[[nodiscard]] std::vector<Record> ScopedParts(RE::TESObjectREFR* owner, RE::NiAVObject* root, std::string_view jsonText);

	void Init(float a_defaultHP, bool a_discoverOnLoad, bool a_discoverActors = true);
	void Forget(std::uint32_t a_formID);
	// Forget plus the memory overlay: for short-lived refs whose form ID the
	// engine reuses (live projectiles).
	void ForgetAll(std::uint32_t a_formID);
	void Clear();

	// Walks the live 3D tree on the calling thread (main). Cheap no-op if this
	// form was already scanned. Tagged actor limbs are included; untagged
	// creatures are a miss. Returns how many segments were registered.
	std::int32_t Discover(RE::TESObjectREFR* a_ref, bool a_force = false);

	[[nodiscard]] bool Has(std::uint32_t a_formID) noexcept;
	[[nodiscard]] std::vector<Record> Records(std::uint32_t a_formID);
	[[nodiscard]] bool Find(std::uint32_t a_formID, std::string_view a_key, Record& a_out);

	[[nodiscard]] RE::NiAVObject* Resolve(RE::NiAVObject* a_root, const Record& a_rec);
	[[nodiscard]] Behavior BehaviorFor(std::uint32_t a_material) noexcept;
	[[nodiscard]] bool DiscoverOnLoad() noexcept;

	// Form IDs that currently have registered segments (loaded 3D).
	[[nodiscard]] std::vector<std::uint32_t> KnownIDs();

	// Store a .flp.json document on this form and force Discover. Overlay is
	// reapplied after the file sidecar on every scan. Returns segment count,
	// or -1 if the string is not an object JSON.
	std::int32_t ApplyOverlay(RE::TESObjectREFR* a_ref, std::string_view a_json);
	std::int32_t ClearOverlay(RE::TESObjectREFR* a_ref);
}
