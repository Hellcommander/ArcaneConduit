#pragma once

#include <cstdint>
#include <string>

namespace RE
{
	class TESForm;
	class TESObjectREFR;
}

namespace ARC::RiftDungeon
{
	// Infinite Rift — moving dungeon structure that spawns inside Chaos
	// Anchorage (Starbound-style space encounter). The spine drifts in the
	// Anchorage space cell; boarding opens a regenerable floor pocket.
	// Return-to-start snaps back to the Anchor hub without ending the run.
	// Exit returns the player to the drifting spine exterior.

	enum class Encounter : std::int32_t
	{
		kNone = 0,
		kWispSwarm = 1,
		kShardbackPack = 2,
		kRiftlingAmbush = 3,
		kCorruptedLeviathan = 4,
		kBloomFloor = 5,
		// Every uBossEvery floors: Riftling + Leviathan pads at boss scaling.
		// Killing both opens the cache with a boss-tier reward.
		kBoss = 6,
	};

	// Per-floor presentation knobs (gravity + which hazard REFRs light up).
	enum class Feature : std::int32_t
	{
		kNone = 0,
		kLowGravMist = 1,
		kCrushRift = 2,
		kSongQuiet = 3,
		kTeethPull = 4,
	};

	void Load();
	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool Enabled();
	[[nodiscard]] bool DependenciesLoaded();
	[[nodiscard]] bool RunActive();
	[[nodiscard]] bool PlayerInRift();
	[[nodiscard]] bool IsBloomFloor();
	[[nodiscard]] bool IsBossFloor();

	// Enemy scaling for the current floor: 1 + floor*fDifficultyPerFloor +
	// corruption*fDifficultyPerCorruption, times fBossDifficulty on boss
	// floors. Pad actors get Health x d and damage x (1 + (d-1)*fDamageShare).
	[[nodiscard]] float Difficulty();

	// How many of PickRewardItem() a cache claim grants.
	[[nodiscard]] std::int32_t RewardCount();

	[[nodiscard]] std::int32_t FloorIndex();
	// sSeedRotation=run rolls a fresh seed per run; daily / weekly derive it
	// from the real-world UTC day / week so every run that period shares maps.
	[[nodiscard]] std::uint32_t RunSeed();
	[[nodiscard]] float        Corruption();
	[[nodiscard]] float        MapStability();
	[[nodiscard]] Encounter    CurrentEncounter();
	[[nodiscard]] Feature      CurrentFeature();
	[[nodiscard]] float        FloorGravity();
	[[nodiscard]] std::string  ThemeName();
	[[nodiscard]] std::string  DescribeHud();

	// Essence gate cost to board / advance. 0 when free.
	[[nodiscard]] float GateCost();
	[[nodiscard]] bool  CanBoard();
	[[nodiscard]] bool  CanAdvance();
	[[nodiscard]] bool  CanClaimBloom();

	// Start or resume a run and land on the floor spawn. Caller MoveTo's.
	bool TryBoard();
	// Next floor (regenerates layout from seed + floor). Caller MoveTo's spawn.
	bool TryAdvance();
	// Same floor, new layout (Phase Drift). Caller MoveTo's spawn.
	bool RegenerateFloor();
	// Floor 0 Anchor hub; run stays live. Caller MoveTo's anchor.
	bool ReturnToStart();
	// End boarding; leave the pocket. Caller MoveTo's spine exterior.
	bool ExitToSpine();
	// Bloom Floor reward: imprint hatchling + source loot hook.
	bool ClaimBloom();

	[[nodiscard]] RE::TESObjectREFR* SpineMarker();
	[[nodiscard]] RE::TESObjectREFR* AnchorMarker();
	[[nodiscard]] RE::TESObjectREFR* FloorSpawnMarker();

	// Cave mode: SFSE/Plugins/ArcaneConduit/RiftBind.json (build_rift_plugin.py)
	// is installed. The Rift is entered from the Veil Mire cave in
	// ArcaneConduit_Rift.esm and each floor is one of its level cells; spine =
	// the cave's Rift entrance, anchor = the cave's arrival marker.
	[[nodiscard]] bool               CaveMode();
	[[nodiscard]] RE::TESObjectREFR* CaveArriveMarker();
	[[nodiscard]] std::string        CaveCellEditorID();
	// Tiered pick: sRewardList is read weakest-first; deeper floors, higher
	// corruption and boss floors bias the pick toward the strong end. Seeded
	// per run + floor + claim, so the same seed yields the same loot.
	[[nodiscard]] RE::TESForm*       PickRewardItem();
}
