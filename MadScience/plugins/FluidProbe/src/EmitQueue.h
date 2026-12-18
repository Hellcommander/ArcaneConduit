#pragma once

#include <cstdint>
#include <vector>

namespace RE
{
	class TESObjectREFR;
	class NiPoint3;
}

namespace FLP::Emit
{
	// Hardcoded IDs live in this DLL: constexpr tables (speed, spread, phase
	// flags) and SeedBuiltins. That is the fast path — no INI, no name lookup.
	// Never reorder or reuse a value already listed; Papyrus / ESP / other
	// mods may hard-code 0–37. Append new first-party IDs before Count.
	// User mods do not patch this enum. They drop [Material.N] INI files in
	// Data/SFSE/Plugins/MadScience/Materials/ on slots Count–2047.
	enum class Material : std::uint32_t
	{
		Water = 0,
		Oil = 1,
		Lava = 2,
		Acid = 3,
		Urine = 4,
		Waste = 5,
		Sand = 6,
		Glass = 7,
		Ice = 8,
		Metal = 9,
		Blood = 10,
		Wood = 11,
		Plastic = 12,
		Ceramic = 13,
		// Spell-library IDs. World/MAG stay 0–13. Future spells pick from here.
		Gel = 14,
		Sludge = 15,
		Volatile = 16,
		Slush = 17,
		Mist = 18,
		Mercury = 19,
		Plasma = 20,
		Ember = 21,
		MagmaGlass = 22,
		Slime = 23,
		Tar = 24,
		Iron = 25,
		Alloy = 26,
		// World reagent. Not a spell-library ID. Dissolves, melts ice, etches metal.
		Salt = 27,
		// World ore. Ferrimagnetic — pulls metal / iron / alloy. Not fragment 9.
		Magnetite = 28,
		// Living-creature tissue. Hide the mesh, keep the bone.
		Flesh = 29,
		Bone = 30,
		Chitin = 31,
		// Spell/world debris. Paper is the flammable page/scroll ID — not wood 11.
		Paper = 32,
		Silver = 33,
		Copper = 34,
		Brass = 35,
		Gold = 36,
		// World reagent. Aqueous oxidizer — extremely reactive. Not acid 3.
		Bleach = 37,
		Count
	};

	[[nodiscard]] constexpr bool IsSolid(std::uint32_t a_material) noexcept
	{
		return a_material == static_cast<std::uint32_t>(Material::Waste);
	}

	[[nodiscard]] constexpr bool IsGas(std::uint32_t a_material) noexcept
	{
		return a_material == static_cast<std::uint32_t>(Material::Mist) ||
		       a_material == static_cast<std::uint32_t>(Material::Plasma);
	}

	// Debris that piles or scatters. Not aimed behind on StreamFromActor.
	[[nodiscard]] constexpr bool IsGranular(std::uint32_t a_material) noexcept
	{
		return a_material == static_cast<std::uint32_t>(Material::Sand) ||
		       a_material == static_cast<std::uint32_t>(Material::Glass) ||
		       a_material == static_cast<std::uint32_t>(Material::Ice) ||
		       a_material == static_cast<std::uint32_t>(Material::Metal) ||
		       a_material == static_cast<std::uint32_t>(Material::Wood) ||
		       a_material == static_cast<std::uint32_t>(Material::Plastic) ||
		       a_material == static_cast<std::uint32_t>(Material::Ceramic) ||
		       a_material == static_cast<std::uint32_t>(Material::Slush) ||
		       a_material == static_cast<std::uint32_t>(Material::MagmaGlass) ||
		       a_material == static_cast<std::uint32_t>(Material::Salt) ||
		       a_material == static_cast<std::uint32_t>(Material::Magnetite) ||
		       a_material == static_cast<std::uint32_t>(Material::Bone) ||
		       a_material == static_cast<std::uint32_t>(Material::Chitin) ||
		       a_material == static_cast<std::uint32_t>(Material::Paper) ||
		       a_material == static_cast<std::uint32_t>(Material::Silver) ||
		       a_material == static_cast<std::uint32_t>(Material::Copper) ||
		       a_material == static_cast<std::uint32_t>(Material::Brass) ||
		       a_material == static_cast<std::uint32_t>(Material::Gold);
	}

	[[nodiscard]] constexpr bool IsTissue(std::uint32_t a_material) noexcept
	{
		return a_material == static_cast<std::uint32_t>(Material::Flesh) ||
		       a_material == static_cast<std::uint32_t>(Material::Bone) ||
		       a_material == static_cast<std::uint32_t>(Material::Chitin);
	}

	[[nodiscard]] constexpr bool IsLiquid(std::uint32_t a_material) noexcept
	{
		return !IsSolid(a_material) && !IsGranular(a_material) && !IsGas(a_material) &&
		       !IsTissue(a_material);
	}

	[[nodiscard]] constexpr float DefaultSpeed(std::uint32_t a_material) noexcept
	{
		constexpr float k[] = {
			2.8f, 2.8f, 2.8f, 2.8f, 2.8f, 1.4f, 2.0f, 2.6f, 2.3f, 1.6f, 3.2f, 2.2f, 2.4f, 2.5f,
			1.8f, 1.5f, 3.4f, 2.0f, 1.6f, 2.6f, 4.0f, 2.8f, 2.1f, 1.6f, 1.3f, 1.8f, 1.9f, 1.9f, 1.5f,
			3.0f, 2.2f, 2.4f, 2.6f, 1.5f, 1.55f, 1.52f, 1.35f, 2.8f
		};
		static_assert(sizeof(k) / sizeof(k[0]) == static_cast<unsigned>(Material::Count));
		return a_material < static_cast<std::uint32_t>(Material::Count) ? k[a_material] : 2.8f;
	}

	[[nodiscard]] constexpr float SpreadMul(std::uint32_t a_material) noexcept
	{
		constexpr float k[] = {
			1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 0.40f, 0.55f, 0.90f, 0.72f, 0.32f, 0.70f, 0.78f, 0.85f, 0.82f,
			0.50f, 0.38f, 1.15f, 0.58f, 1.40f, 0.48f, 1.50f, 0.88f, 0.60f, 0.42f, 0.28f, 0.40f, 0.45f, 0.50f, 0.28f,
			0.70f, 0.55f, 0.48f, 1.10f, 0.38f, 0.32f, 0.30f, 0.40f, 1.00f
		};
		static_assert(sizeof(k) / sizeof(k[0]) == static_cast<unsigned>(Material::Count));
		return a_material < static_cast<std::uint32_t>(Material::Count) ? k[a_material] : 1.0f;
	}

	// Tile defaults when FLP:mat= is set and hp=/break=/impulse= are omitted.
	[[nodiscard]] constexpr float DefaultBreakHP(std::uint32_t a_material) noexcept
	{
		switch (a_material) {
		case static_cast<std::uint32_t>(Material::Metal):
			return 80.0f;
		case static_cast<std::uint32_t>(Material::Iron):
		case static_cast<std::uint32_t>(Material::Alloy):
			return 70.0f;
		case static_cast<std::uint32_t>(Material::Ceramic):
			return 40.0f;
		case static_cast<std::uint32_t>(Material::Magnetite):
			return 55.0f;
		case static_cast<std::uint32_t>(Material::Wood):
			return 25.0f;
		case static_cast<std::uint32_t>(Material::Plastic):
			return 18.0f;
		case static_cast<std::uint32_t>(Material::Glass):
			return 12.0f;
		case static_cast<std::uint32_t>(Material::Ice):
		case static_cast<std::uint32_t>(Material::Slush):
			return 15.0f;
		case static_cast<std::uint32_t>(Material::Salt):
			return 14.0f;
		case static_cast<std::uint32_t>(Material::Flesh):
			return 22.0f;
		case static_cast<std::uint32_t>(Material::Bone):
			return 35.0f;
		case static_cast<std::uint32_t>(Material::Chitin):
			return 50.0f;
		case static_cast<std::uint32_t>(Material::Paper):
			return 8.0f;
		case static_cast<std::uint32_t>(Material::Gold):
			return 16.0f;
		case static_cast<std::uint32_t>(Material::Silver):
			return 28.0f;
		case static_cast<std::uint32_t>(Material::Copper):
			return 48.0f;
		case static_cast<std::uint32_t>(Material::Brass):
			return 62.0f;
		case static_cast<std::uint32_t>(Material::MagmaGlass):
			return 22.0f;
		default:
			return 40.0f;
		}
	}

	[[nodiscard]] constexpr float DefaultBreakImpulse(std::uint32_t a_material) noexcept
	{
		switch (a_material) {
		case static_cast<std::uint32_t>(Material::Glass):
		case static_cast<std::uint32_t>(Material::Ceramic):
			return 5.0f;
		case static_cast<std::uint32_t>(Material::Wood):
		case static_cast<std::uint32_t>(Material::Plastic):
		case static_cast<std::uint32_t>(Material::Ice):
		case static_cast<std::uint32_t>(Material::Salt):
		case static_cast<std::uint32_t>(Material::Paper):
		case static_cast<std::uint32_t>(Material::Silver):
		case static_cast<std::uint32_t>(Material::Gold):
			return 4.0f;
		case static_cast<std::uint32_t>(Material::Metal):
		case static_cast<std::uint32_t>(Material::Magnetite):
		case static_cast<std::uint32_t>(Material::Copper):
		case static_cast<std::uint32_t>(Material::Brass):
			return 3.0f;
		default:
			return 2.0f;
		}
	}

	[[nodiscard]] constexpr bool PreferHideOnBreak(std::uint32_t a_material) noexcept
	{
		return a_material == static_cast<std::uint32_t>(Material::Glass) ||
		       a_material == static_cast<std::uint32_t>(Material::Ice) ||
		       a_material == static_cast<std::uint32_t>(Material::Flesh) ||
		       a_material == static_cast<std::uint32_t>(Material::Bone) ||
		       a_material == static_cast<std::uint32_t>(Material::Chitin) ||
		       a_material == static_cast<std::uint32_t>(Material::Paper);
	}

	[[nodiscard]] constexpr std::uint32_t DefaultBreakDebris(std::uint32_t a_material) noexcept
	{
		switch (a_material) {
		case static_cast<std::uint32_t>(Material::Glass):
			return 240;
		case static_cast<std::uint32_t>(Material::Ceramic):
			return 200;
		case static_cast<std::uint32_t>(Material::Plastic):
			return 180;
		case static_cast<std::uint32_t>(Material::Ice):
		case static_cast<std::uint32_t>(Material::Slush):
			return 180;
		case static_cast<std::uint32_t>(Material::Wood):
			return 160;
		case static_cast<std::uint32_t>(Material::Sand):
		case static_cast<std::uint32_t>(Material::Salt):
			return 140;
		case static_cast<std::uint32_t>(Material::Metal):
		case static_cast<std::uint32_t>(Material::Magnetite):
			return 96;
		case static_cast<std::uint32_t>(Material::Flesh):
			return 200;
		case static_cast<std::uint32_t>(Material::Bone):
			return 160;
		case static_cast<std::uint32_t>(Material::Chitin):
			return 120;
		case static_cast<std::uint32_t>(Material::Paper):
			return 280;
		case static_cast<std::uint32_t>(Material::Silver):
			return 140;
		case static_cast<std::uint32_t>(Material::Copper):
			return 110;
		case static_cast<std::uint32_t>(Material::Brass):
			return 96;
		case static_cast<std::uint32_t>(Material::Gold):
			return 180;
		case static_cast<std::uint32_t>(Material::Plasma):
		case static_cast<std::uint32_t>(Material::Ember):
			return 96;
		default:
			return 128;
		}
	}

	struct Burst
	{
		float         x{ 0 };
		float         y{ 0 };
		float         z{ 0 };
		float         vx{ 0 };
		float         vy{ 0 };
		float         vz{ 0 };
		std::uint32_t material{ 0 };
		std::uint32_t count{ 0 };
		// 0 = Catalog residue / sim default. Negative = immortal.
		float         lifetime{ 0 };
		// Conjured by a spell: clears up when its time is up instead of
		// leaving mist, puddles or residue (see MagicScope).
		bool          magic{ false };
		// What a flame is burning (material id, 0 = none). Rides on the
		// particle so the flame takes that chemistry's colour (see FuelScope).
		std::uint32_t fuel{ 0 };
	};

	// Everything emitted on this thread while a MagicScope is alive is
	// magic-born. Spell code wraps its emits in one:
	//   { FLP::Emit::MagicScope magic; FLP::Emit::SplashAt(...); }
	struct MagicScope
	{
		MagicScope() noexcept;
		~MagicScope();
		MagicScope(const MagicScope&) = delete;
		MagicScope& operator=(const MagicScope&) = delete;
	};
	[[nodiscard]] bool InMagicScope() noexcept;

	// Flames emitted on this thread while a FuelScope is alive burn that
	// material: sodium burns yellow, copper green, magnesium white-hot.
	//   { FLP::Emit::FuelScope fuel(copperId); FLP::Emit::SplashAt(x, y, z, ember, ...); }
	struct FuelScope
	{
		explicit FuelScope(std::uint32_t a_fuel) noexcept;
		~FuelScope();
		FuelScope(const FuelScope&) = delete;
		FuelScope& operator=(const FuelScope&) = delete;

	private:
		std::uint32_t prev_;
	};
	[[nodiscard]] std::uint32_t CurrentFuel() noexcept;

	// Queue a burst at a world position. Returns how many particles were
	// accepted (clamped by the remaining budget). Zero means the system is not
	// ready or the budget is exhausted.
	std::uint32_t SplashAt(
		float         a_x,
		float         a_y,
		float         a_z,
		std::uint32_t a_material,
		std::uint32_t a_count,
		float         a_speed,
		float         a_lifetime = 0.0f);

	std::uint32_t EmitAt(
		float         a_x,
		float         a_y,
		float         a_z,
		float         a_dx,
		float         a_dy,
		float         a_dz,
		std::uint32_t a_material,
		std::uint32_t a_count,
		float         a_speed,
		float         a_lifetime = 0.0f);

	std::uint32_t SplashFrom(
		RE::TESObjectREFR* a_origin,
		std::uint32_t      a_material,
		std::uint32_t      a_count,
		float              a_speed,
		float              a_lifetime = 0.0f);

	// Skeleton-driven stream. Front uses C_GenitalsRoot / C_Hips (shared male
	// and female names). Behind uses C_Hips aimed opposite the actor facing —
	// defecation and rear spell emitters.
	std::uint32_t StreamFromActor(
		RE::TESObjectREFR* a_who,
		std::uint32_t      a_material,
		std::uint32_t      a_count,
		float              a_speed,
		bool               a_fromBehind,
		float              a_lifetime = 0.0f);

	// Spell stream: emit from the caster toward akToward, or along facing
	// if toward is null. First-person / iron-sights uses camera look (UF's
	// marker is yaw-only). Uses C_Head / C_Spine when not in first person.
	std::uint32_t StreamToward(
		RE::TESObjectREFR* a_from,
		RE::TESObjectREFR* a_toward,
		std::uint32_t      a_material,
		std::uint32_t      a_count,
		float              a_speed,
		float              a_lifetime = 0.0f);

	// True when a_who is the player in first person / iron sights and the
	// camera look was written to a_origin / a_dir. LookDistance is how far
	// along that ray empty-air break damage should land (UF marker is 200).
	[[nodiscard]] bool AimLook(RE::TESObjectREFR* a_who, RE::NiPoint3& a_origin, RE::NiPoint3& a_dir);
	[[nodiscard]] float LookDistance();

	void Clear();

	// Moves pending bursts out so the GPU sim can spawn them. The CPU queue
	// budget is released; in-flight count then lives on the particle buffer.
	void Drain(std::vector<Burst>& a_out);

	[[nodiscard]] std::uint32_t QueuedParticles();
	[[nodiscard]] std::uint32_t QueuedBursts();
	[[nodiscard]] std::uint32_t BudgetRemaining();
	// Room left under the live-particle cap (AutoScale), set by the sim each tick.
	void SetLiveRoom(std::uint32_t a_room) noexcept;
}
