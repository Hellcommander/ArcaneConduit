#pragma once

#include "Organs.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace RE
{
	class Actor;
	class TESObjectREFR;
}

namespace SWP::VoidSquid
{
	inline constexpr std::size_t kTentacleHardCap = 8;

	enum class TentacleBehavior : std::int32_t
	{
		VoidLash = 0,
		PhaseWhip = 1,
		RiftPulse = 2,
		ArcaneGrab = 3,   // single-tip bind pulse (not HostOfChains)
		SpellChannel = 4,
		Grasp = 5,        // dedicated multi-tentacle capture lock
		Beak = 6,         // dedicated crush after grasp (Drive + OverlayBurst + AV)
		Count
	};

	struct TentacleSlot
	{
		HullMaterial material{ HullMaterial::RiftTar };
		Corruption   corruption{ Corruption::None };
		float        health{ 1.0f };
		float        load{ 0.0f };
		float        cooldown{ 0.0f };
	};

	struct Snapshot
	{
		float                                      instability{ 0.0f };
		float                                      pressure{ 0.55f };
		float                                      aether{ 0.0f };
		float                                      aetherMax{ 100.0f };
		float                                      aetherRegen{ 0.0f };
		float                                      pulse{ 0.0f };
		float                                      pulseHz{ 1.20f };
		float                                      graspLeft{ 0.0f };
		float                                      beakCooldown{ 0.0f };
		bool                                       graspActive{ false };
		int                                        tentacleCount{ 0 };
		std::array<OrganState, kOrganCount>        organs{};
		std::array<TentacleSlot, kTentacleHardCap> tentacles{};
	};

	void Install();
	void Update(float a_seconds);
	void Clear();
	void Flush();
	void Restore();

	[[nodiscard]] bool Bind(RE::Actor* a_host, bool a_force = false);
	[[nodiscard]] bool LooksLike(RE::TESObjectREFR* a_ref);

	[[nodiscard]] Snapshot Get(RE::TESObjectREFR* a_host);
	[[nodiscard]] float    GetAether(RE::TESObjectREFR* a_host);
	[[nodiscard]] float    GetInstability(RE::TESObjectREFR* a_host);
	[[nodiscard]] int      GetTentacleCount(RE::TESObjectREFR* a_host);
	[[nodiscard]] float    GetTentacleHealth(RE::TESObjectREFR* a_host, std::int32_t a_slot);
	[[nodiscard]] float    GetTentacleCooldown(RE::TESObjectREFR* a_host, std::int32_t a_slot);
	[[nodiscard]] std::string Describe(RE::TESObjectREFR* a_host);
	[[nodiscard]] std::string DescribeTentacle(RE::TESObjectREFR* a_host, std::int32_t a_slot);

	bool SetTentacleMaterial(RE::TESObjectREFR* a_host, std::int32_t a_slot, HullMaterial a_mat);
	bool SetLungPressure(RE::TESObjectREFR* a_host, float a_pressure);

	// Fire one tentacle behavior. a_slot < 0 picks the first ready slot.
	bool PerformTentacle(
		RE::TESObjectREFR* a_host,
		std::int32_t       a_slot,
		TentacleBehavior   a_behavior);

	// Grasp = HostOfChains + wrap OverlayBurst + lock timer.
	// Beak = crush OverlayBurst/Drive after grasp (fails if no lock).
	bool PerformGrasp(RE::TESObjectREFR* a_host);
	bool PerformBeak(RE::TESObjectREFR* a_host);
	[[nodiscard]] bool  HasGrasp(RE::TESObjectREFR* a_host);
	[[nodiscard]] float GetGraspLeft(RE::TESObjectREFR* a_host);

	[[nodiscard]] std::string_view BehaviorName(TentacleBehavior a_behavior) noexcept;
}
