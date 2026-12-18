#pragma once

#include "Mutagens.h"
#include "MutationPool.h"
#include "Organs.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>

namespace SWP::ResearchBrood
{
	inline constexpr std::size_t kSlotCap = 8;

	enum class Archetype : std::uint8_t
	{
		Turretling = 0,
		Sapper,
		Leechling,
		Count
	};

	namespace Trait
	{
		constexpr std::uint32_t Rapid = 1u << 0;
		constexpr std::uint32_t Hardened = 1u << 1;
		constexpr std::uint32_t Seeking = 1u << 2;
		constexpr std::uint32_t Split = 1u << 3;
		constexpr std::uint32_t EmpPulse = 1u << 8;
		constexpr std::uint32_t LeechLink = 1u << 9;
		constexpr std::uint32_t ExtraSlot = 1u << 10;
		constexpr std::uint32_t HybridGate = 1u << 11;
		constexpr std::uint32_t Fractured = 1u << 16;
		constexpr std::uint32_t Parasitic = 1u << 17;
		constexpr std::uint32_t VoidHop = 1u << 18;
	}

	struct Slot
	{
		Archetype     archetype{ Archetype::Turretling };
		float         hp{ 0.0f };
		float         hpMax{ 1.0f };
		float         age{ 0.0f };
		float         life{ 28.0f };
		float         damage{ 1.0f };
		std::uint32_t traits{ 0 };
		HullMaterial  material{ HullMaterial::LiquidIron };
		bool          wild{ false };
	};

	struct State
	{
		std::array<Slot, kSlotCap> slots{};
		std::uint32_t              persistent{ 0 };
		int                        invested{ 0 };
		float                      spawnTimer{ 8.0f };
		bool                       incubationOn{ false };
		float                      incubationReactivate{ 0.0f };
		float                      accelerateLeft{ 0.0f };
		float                      accelerateCd{ 0.0f };
		float                      recallCd{ 0.0f };
		float                      synthesisCd{ 0.0f };
		std::uint32_t              lastSpawnTraits{ 0 };
		int                        killsTowardRare{ 0 };
	};

	struct SpendResult
	{
		float         damageMul{ 0.0f };
		std::uint32_t traits{ 0 };
		HullMaterial  material{ HullMaterial::LiquidIron };
		Archetype     archetype{ Archetype::Turretling };
		float         healHost{ 0.0f };
		bool          emp{ false };
		std::uint32_t extraHexes{ 1 };
	};

	[[nodiscard]] constexpr std::string_view ArchetypeName(Archetype a_arch) noexcept
	{
		switch (a_arch) {
		case Archetype::Sapper:
			return "SAP";
		case Archetype::Leechling:
			return "LEE";
		default:
			return "TUR";
		}
	}

	[[nodiscard]] inline bool IsResearchHull(
		MutationPool::BodyKit a_kit,
		std::string_view      a_familyLine) noexcept
	{
		return a_kit == MutationPool::BodyKit::Research || a_familyLine == "faunaResearch" ||
			a_familyLine == "scFaunaResearch";
	}

	[[nodiscard]] constexpr bool IsLabMutagen(int a_id) noexcept
	{
		return a_id >= MutagenId::ResearchBroodHp && a_id <= MutagenId::AbilityMutagenSynthesis;
	}

	[[nodiscard]] inline int ActiveCap(int a_level, std::uint32_t a_persistent) noexcept
	{
		int cap = 3 + std::max(0, a_level - 1) / 5;
		if (a_persistent & Trait::ExtraSlot) {
			++cap;
		}
		return std::clamp(cap, 3, static_cast<int>(kSlotCap));
	}

	[[nodiscard]] inline int LiveCount(const State& a_state) noexcept
	{
		int n = 0;
		for (const auto& s : a_state.slots) {
			if (s.hp > 0.01f) {
				++n;
			}
		}
		return n;
	}

	[[nodiscard]] inline float SpawnCadence(int a_level) noexcept
	{
		const float t = 18.0f * (1.0f - 0.02f * static_cast<float>(std::max(0, a_level - 1)));
		return std::clamp(t, 12.0f, 20.0f);
	}

	[[nodiscard]] inline Archetype PickArchetype(
		int           a_level,
		std::uint32_t a_persistent,
		std::mt19937& a_rng) noexcept
	{
		const bool hybrid = (a_persistent & Trait::HybridGate) != 0;
		if (a_level >= 11 || hybrid) {
			return static_cast<Archetype>(a_rng() % 3u);
		}
		if (a_level >= 6) {
			return (a_rng() & 1u) ? Archetype::Sapper : Archetype::Turretling;
		}
		return Archetype::Turretling;
	}

	[[nodiscard]] inline HullMaterial MaterialOf(Archetype a_arch, bool a_wild) noexcept
	{
		if (a_wild) {
			return HullMaterial::RiftTar;
		}
		switch (a_arch) {
		case Archetype::Sapper:
			return HullMaterial::CryoSlush;
		case Archetype::Leechling:
			return HullMaterial::ArcaneGel;
		default:
			return HullMaterial::LiquidIron;
		}
	}

	[[nodiscard]] inline Slot MakeSlot(
		Archetype     a_arch,
		int           a_level,
		int           a_invested,
		std::uint32_t a_traits,
		bool          a_wild) noexcept
	{
		Slot s{};
		s.archetype = a_arch;
		s.traits = a_traits;
		s.wild = a_wild;
		s.material = MaterialOf(a_arch, a_wild);
		float baseHp = 1.0f;
		float baseDmg = 1.0f;
		float baseLife = 28.0f;
		switch (a_arch) {
		case Archetype::Sapper:
			baseHp = 0.85f;
			baseDmg = 0.70f;
			baseLife = 24.0f;
			break;
		case Archetype::Leechling:
			baseHp = 0.90f;
			baseDmg = 0.80f;
			baseLife = 30.0f;
			break;
		default:
			break;
		}
		const float lv = 1.0f + 0.04f * static_cast<float>(std::max(0, a_level - 1));
		const float invest = 1.0f + 0.02f * static_cast<float>(std::max(0, a_invested));
		s.hpMax = baseHp * lv * invest * ((a_traits & Trait::Hardened) ? 1.35f : 1.0f);
		s.hp = s.hpMax;
		s.damage = baseDmg * (1.0f + 0.03f * static_cast<float>(std::max(0, a_level - 1))) * invest *
			((a_traits & Trait::Rapid) ? 1.15f : 1.0f);
		s.life = std::clamp(
			baseLife * (1.0f + 0.02f * static_cast<float>(std::max(0, a_level - 1))),
			20.0f,
			45.0f);
		return s;
	}

	[[nodiscard]] inline std::uint32_t RollMinorTraits(
		int           a_level,
		std::uint32_t a_persistent,
		float         a_instability,
		std::mt19937& a_rng) noexcept
	{
		std::uint32_t traits =
			a_persistent & (Trait::EmpPulse | Trait::LeechLink | Trait::ExtraSlot | Trait::HybridGate |
							Trait::Hardened | Trait::Rapid);
		// Brood trait rolls treat level as +2 (Research platform feel), capped for Apex.
		const int rollLevel = std::min(a_level + 2, 25);
		const int want = static_cast<int>(a_rng() % 3u);
		constexpr std::uint32_t kMinor[] = { Trait::Rapid, Trait::Hardened, Trait::Seeking, Trait::Split };
		for (int i = 0; i < want; ++i) {
			traits |= kMinor[a_rng() % 4u];
		}
		if (rollLevel >= 6 && (a_rng() & 3u) == 0) {
			traits |= Trait::Seeking;
		}
		if (a_instability >= 0.55f) {
			if (a_rng() & 1u) {
				traits |= Trait::Fractured;
			}
			if (a_instability >= 0.70f && (a_rng() & 1u)) {
				traits |= Trait::Parasitic;
			}
			if (a_instability >= 0.85f && (a_rng() & 1u)) {
				traits |= Trait::VoidHop;
			}
		}
		return traits;
	}

	inline bool TrySpawn(State& a_state, int a_level, float a_instability, std::mt19937& a_rng)
	{
		if (LiveCount(a_state) >= ActiveCap(a_level, a_state.persistent)) {
			return false;
		}
		for (auto& slot : a_state.slots) {
			if (slot.hp > 0.01f) {
				continue;
			}
			const auto arch = PickArchetype(a_level, a_state.persistent, a_rng);
			const bool wild = a_instability >= 0.55f && (a_rng() & 1u) != 0;
			const auto traits = RollMinorTraits(a_level, a_state.persistent, a_instability, a_rng);
			slot = MakeSlot(arch, a_level, a_state.invested, traits, wild);
			a_state.lastSpawnTraits = traits;
			return true;
		}
		return false;
	}

	inline int TickSlots(State& a_state, float a_dt) noexcept
	{
		for (auto& slot : a_state.slots) {
			if (slot.hp <= 0.01f) {
				continue;
			}
			slot.age += a_dt;
			if (slot.age >= slot.life) {
				slot = {};
			}
		}
		return LiveCount(a_state);
	}

	[[nodiscard]] inline SpendResult SpendHex(State& a_state) noexcept
	{
		SpendResult out{};
		for (auto& slot : a_state.slots) {
			if (slot.hp <= 0.01f) {
				continue;
			}
			out.material = slot.material;
			out.traits = slot.traits;
			out.archetype = slot.archetype;
			out.damageMul = slot.damage * (a_state.incubationOn ? 1.25f : 1.0f);
			out.extraHexes = (slot.traits & (Trait::Split | Trait::Fractured)) ? 2u : 1u;
			out.emp = slot.archetype == Archetype::Sapper || (slot.traits & Trait::EmpPulse) != 0;
			if (slot.archetype == Archetype::Leechling || (slot.traits & Trait::LeechLink) != 0 ||
				(slot.traits & Trait::Parasitic) != 0) {
				out.healHost = 0.012f * out.damageMul;
			}
			slot = {};
			return out;
		}
		return out;
	}

	inline void Recall(State& a_state) noexcept
	{
		for (auto& slot : a_state.slots) {
			if (slot.hp > 0.01f) {
				slot.hp = slot.hpMax;
				slot.age = 0.0f;
			}
		}
	}

	// Promote last spawn's minor bits into persistent (costs handled by mutagen).
	inline bool PromoteLastTraits(State& a_state) noexcept
	{
		const std::uint32_t minor =
			a_state.lastSpawnTraits & (Trait::Rapid | Trait::Hardened | Trait::Seeking | Trait::Split);
		if (minor == 0) {
			return false;
		}
		a_state.persistent |= minor;
		a_state.invested += 1;
		return true;
	}

	[[nodiscard]] inline std::string Describe(const State& a_state, int a_level)
	{
		const int live = LiveCount(a_state);
		const int cap = ActiveCap(a_level, a_state.persistent);
		std::string kinds;
		for (const auto& s : a_state.slots) {
			if (s.hp <= 0.01f) {
				continue;
			}
			if (!kinds.empty()) {
				kinds += '/';
			}
			kinds += ArchetypeName(s.archetype);
		}
		std::string out = "brood=" + std::to_string(live) + "/" + std::to_string(cap);
		if (!kinds.empty()) {
			out += " " + kinds;
		}
		if (a_state.incubationOn) {
			out += " lab=INCUB";
		}
		if (a_state.accelerateLeft > 0.0f) {
			out += " lab=STUDY";
		}
		if (a_state.invested > 0) {
			out += " labPts=" + std::to_string(a_state.invested);
		}
		return out;
	}
}
