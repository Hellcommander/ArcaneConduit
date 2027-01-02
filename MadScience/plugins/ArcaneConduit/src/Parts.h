#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace RE { class ExtraDataList; }
namespace ARC::Grid
{
	struct CompiledSpell;
}

namespace ARC::Parts
{
    // Read only the selected inventory stack, including identical weapon copies.
    void ForEachAttachment(RE::ExtraDataList* extra, void* context, void (*visit)(void*, const char*));
    std::vector<std::uint32_t> AttachmentIDs(RE::ExtraDataList* extra);

	// Compatibility layer between workbench weapon OMODs and the Conduit.
	//
	// Spell composition stays on the hex grid. Attached parts are generic
	// gun hardware the engine has already folded into TESObjectWEAPInstanceData.
	// This module maps those stats (range, RoF, mag, oxygen, reload, accuracy)
	// onto Conduit subsystems, then applies [PartMods] overlays and the
	// [Parts] safety caps so a long barrel cannot mint essence or spawn an
	// unbounded pellet storm.

	struct Fitted
	{
		std::string slot;
		std::string name;
		bool        cosmetic{ false };
		bool        mechanical{ true };
	};

	struct Profile
	{
		float         spreadDeg{ 0.0f };
		float         throughput{ 1.0f };
		float         compile{ 1.0f };
		float         transfer{ 1.0f };
		float         oxygenDrain{ 1.0f };
		float         recoil{ 1.0f };
		float         vent{ 1.0f };
		float         overcharge{ 1.0f };
		float         heat{ 1.0f };
		float         instability{ 0.0f };
		float         damageMult{ 1.0f };
		float         rangeMult{ 1.0f };
		float         pierceMult{ 1.0f };
		float         sizeMult{ 1.0f };
		float         healthMult{ 1.0f };
		std::uint32_t extraHeatTicks{ 0 };
		std::uint32_t extraPellets{ 0 };
		std::uint32_t maxMods{ 8 };
		std::uint32_t liveCap{ 24 };
		bool          overComplex{ false };
		bool          blacklisted{ false };
		std::string   warning;
		std::string   line;
		std::vector<Fitted> fitted;
	};

	void Refresh();

	[[nodiscard]] const Profile& Get();

	// Caps a compiled loadout: projectile count, essence conversion
	// (FeedbackCap), extra instability, optional refuse when the chamber
	// cannot hold the modifier count.
	void Adapt(Grid::CompiledSpell& a_spell);

	[[nodiscard]] float SpreadScale();
	[[nodiscard]] float Throughput();
	[[nodiscard]] float OxygenDrain();
	[[nodiscard]] float MinOxygenFactor();
	[[nodiscard]] float VentSpeed();
	[[nodiscard]] float HeatMult();
	[[nodiscard]] float Instability();
	[[nodiscard]] float DamageMult();
	[[nodiscard]] float RangeMult();
	[[nodiscard]] float PierceMult();
	[[nodiscard]] float SizeMult();
	[[nodiscard]] float HealthMult();
	[[nodiscard]] std::uint32_t ExtraHeatTicks();
	[[nodiscard]] float FeedbackCap();
	[[nodiscard]] std::uint32_t MaxProjectiles();
	[[nodiscard]] std::uint32_t MaxLive();
	[[nodiscard]] const char* Describe();
	[[nodiscard]] const char* Warning();
}
