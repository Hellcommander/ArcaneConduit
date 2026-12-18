#include "Hydra.h"
#include "HydraGrowthCore.h"
#include "LiveProjectile.h"
#include "Util/Ini.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Flight.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "Seeking.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "MaterialCatalog.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <iterator>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::Hydra
{
	namespace
	{
		int  g_depth{ 0 };
		int  g_hydraDepth{ 0 };
		bool g_inited{ false };
		bool g_armed{ false };
		bool g_overcharged{ false };
		bool g_thresholdFired{ false };

		RE::TESFormID g_hazard{ 0 };
		RE::TESFormID g_lastSpell{ 0 };
		std::vector<RE::TESFormID> g_lastPayloads;

		std::unordered_map<RE::TESFormID, std::uint32_t> g_live;

		RE::NiPoint3 g_lockPos{};
		float        g_lockLeft{ 0.0f };

		struct Pending
		{
			float                             delay{ 0.0f };
			RE::TESFormID                     caster{ 0 };
			RE::TESFormID                     spell{ 0 };
			std::vector<RE::TESFormID>        payloads;
			RE::NiPoint3                      pos;
			RE::NiPoint3                      dir;
			float                             arcane{ 0.0f };
			float                             potential{ 0.0f };
			float                             durability{ 0.0f };
			std::uint32_t                    material{ 0 };
			float                             mass{ 0.0f };
			float                             speed{ 0.0f };
			float                             radius{ 0.0f };
			float                              remaining{ 0.0f };
			std::uint32_t                    parentGeneration{ 1 };
			bool                              seeking{ false };
		};

		std::vector<Pending> g_pending;
		Pattern              g_spawnPattern{ Pattern::Fork };

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().HydraEnabled();
		}

		[[nodiscard]] float DegToSpread(float a_degrees)
		{
			const float deg = std::clamp(a_degrees, 10.0f, 60.0f);
			return std::tan(deg * 0.017453292f);
		}

		[[nodiscard]] RE::NiPoint3 Cross(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b)
		{
			return RE::NiPoint3{
				(a_a.y * a_b.z) - (a_a.z * a_b.y),
				(a_a.z * a_b.x) - (a_a.x * a_b.z),
				(a_a.x * a_b.y) - (a_a.y * a_b.x)
			};
		}

		void BuildFrame(const RE::NiPoint3& a_dir, RE::NiPoint3& a_outU, RE::NiPoint3& a_outV)
		{
			const RE::NiPoint3 seed = std::abs(a_dir.z) > 0.9f ?
				RE::NiPoint3{ 1.0f, 0.0f, 0.0f } :
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			a_outU = Cross(a_dir, seed);
			if (a_outU.Unitize() <= 0.0f) {
				a_outU = RE::NiPoint3{ 1.0f, 0.0f, 0.0f };
			}
			a_outV = Cross(a_dir, a_outU);
			if (a_outV.Unitize() <= 0.0f) {
				a_outV = RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
		}

		[[nodiscard]] Pattern ParsePattern(std::string_view a_raw)
		{
			std::string s;
			s.reserve(a_raw.size());
			for (const char c : a_raw) {
				s.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			if (s == "radial") {
				return Pattern::Radial;
			}
			if (s == "chain") {
				return Pattern::Chain;
			}
			if (s == "cascade") {
				return Pattern::Cascade;
			}
			return Pattern::Fork;
		}

		[[nodiscard]] bool RecentlyGrew(const RE::NiPoint3& a_pos)
		{
			if (g_lockLeft <= 0.0f) {
				return false;
			}
			const auto d = a_pos - g_lockPos;
			return d.SqrLength() < (80.0f * 80.0f);
		}

		void MarkGrew(const RE::NiPoint3& a_pos)
		{
			g_lockPos = a_pos;
			g_lockLeft = 0.20f;
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_from)
		{
			if (!a_caster) {
				return { 0.0f, 1.0f, 0.0f };
			}
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition() - a_from;
				aim.z += 40.0f;
				if (aim.Unitize() > 0.0f) {
					return aim;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			RE::NiPoint3 dir{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			if (dir.Unitize() <= 0.0f) {
				return { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		bool SpawnFlight(const Pending& a_job, Pattern a_pattern)
		{
			auto* caster = a_job.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_job.caster) :
				nullptr;
			if (!caster) {
				return false;
			}
			auto* spell = a_job.spell ?
				RE::TESForm::LookupByID<RE::SpellItem>(a_job.spell) :
				nullptr;
			g_spawnPattern = (a_pattern == Pattern::Cascade) ? Pattern::Fork : a_pattern;
			if (!Flight::ForkHeads(
					caster,
					spell,
					a_job.payloads,
					a_job.pos,
					a_job.dir,
					a_job.arcane,
					a_job.potential,
					a_job.durability,
					a_job.material,
					a_job.mass,
					a_job.speed,
					a_job.radius,
					a_job.remaining,
					a_job.parentGeneration,
					a_job.seeking)) {
				return false;
			}
			Announce(a_job.pos);
			return true;
		}
	}

	void Init()
	{
		g_inited = true;
		g_hazard = 0;
		if (auto* haz = SFCF::Forms::ByEditorID("Arc_Hazd_Hydra")) {
			g_hazard = haz->GetFormID();
		}
	}

	bool SpellHasHydra(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kHydraKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasHydra(spell)) {
					_hydra = true;
					break;
				}
			}
		}
		++g_depth;
		if (_hydra) {
			++g_hydraDepth;
			g_armed = true;
			g_overcharged = false;
			g_thresholdFired = false;
			g_lastSpell = 0;
			g_lastPayloads.clear();
			for (auto* spell : a_spells) {
				if (!spell) {
					continue;
				}
				if (!g_lastSpell && Targeting::IsDeliverySpell(spell)) {
					g_lastSpell = spell->GetFormID();
					continue;
				}
				if (SpellHasHydra(spell)) {
					continue;
				}
				g_lastPayloads.push_back(spell->GetFormID());
			}
			if (!g_lastSpell && !a_spells.empty() && a_spells.front()) {
				g_lastSpell = a_spells.front()->GetFormID();
			}
		} else if (g_hydraDepth == 0) {
			g_armed = false;
		}
	}

	CastScope::~CastScope()
	{
		if (_hydra && g_hydraDepth > 0) {
			--g_hydraDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_hydraDepth > 0;
	}

	bool Armed()
	{
		return Enabled() && g_armed;
	}

	float ExtraInstability()
	{
		if (!Active()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().HydraInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasHydra(spell)) {
				return std::max(0.0f, Config::Get().HydraInstabilityGain());
			}
		}
		return 0.0f;
	}

	bool CanGrow(std::uint32_t a_generation)
	{
		if (!Enabled() || a_generation == 0) {
			return false;
		}
		return a_generation < MaxGeneration();
	}

	static bool PayGrowth(
		RE::Actor*    a_caster,
		float         a_parentArcane,
		std::uint32_t a_heads,
		std::uint32_t a_generation,
		float         materialEssence)
	{
		if (!a_caster || a_heads < 1) {
			return false;
		}
		const auto& cfg = Config::Get();
		const float genScale = std::pow(
			1.0f + cfg.HydraInstabilityGain(),
			static_cast<float>(std::max(0u, a_generation - 1u)));
		const float bill = (std::max(0.0f, a_parentArcane) *
			cfg.HydraArcaneCostMul() * static_cast<float>(a_heads) + materialEssence) * genScale;
		if (bill > 0.05f && !Essence::Spend(a_caster, bill)) {
			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Hydra] starved: need {:.0f} essence for {} heads gen {}.",
					bill,
					a_heads,
					a_generation);
			}
			return false;
		}
		(void)Overheat::Add(bill, (1.0f + cfg.HydraInstabilityGain()) * genScale, false);
		return true;
	}

	bool PayGrow(RE::Actor* caster, float arcane, std::uint32_t heads, std::uint32_t gen)
	{
		return PayGrowth(caster, arcane, heads, gen, 0.f);
	}

	bool PayFlightGrow(RE::Actor* caster, float arcane, std::uint32_t heads, std::uint32_t gen, float headMass)
	{
		static const float rate = [] {
			const float value = SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetFloat("Hydra", "fMassEssencePerBaseBody", 2.f);
			return std::isfinite(value) ? std::clamp(value, 0.f, 100.f) : 2.f;
		}();
		return PayGrowth(caster, arcane, heads, gen,
			HydraGrowth::MaterialEssence(headMass, heads, Config::Get().FlightMass(), rate));
	}

	void Announce(const RE::NiPoint3& a_pos)
	{
		Triggers::RememberHit(a_pos);
		MarkGrew(a_pos);

		const auto mat = Construct::LastMaterial();
		MaterialFx::EmitDebris(a_pos, mat, 1.25f);
		MaterialFx::HitWorld(
			a_pos,
			mat,
			110.0f,
			80.0f + Construct::LastCost() * 0.20f);

		auto* caster = Essence::PlayerActor();
		std::vector<RE::NiPoint3> dirs;
		FillHeadDirs(
			caster,
			a_pos,
			RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
			HeadCount(),
			Pattern::Radial,
			dirs);
		const float speed = std::max(1.4f, FLP::Catalog::Speed(mat) * 1.35f);
		const auto  count = static_cast<std::uint32_t>(
			std::clamp(18.0f * HeadStrength() * static_cast<float>(HeadCount()), 12.0f, 48.0f));
		for (const auto& dir : dirs) {
			VisualFx::Overlay(
				a_pos,
				dir,
				mat,
				count,
				speed,
				0.55f);
		}

		if (g_hazard) {
			if (caster) {
				(void)VmBridge::PlaceHazardAt(g_hazard, caster, a_pos);
			}
		}
	}

	void Crackle(
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_material)
	{
		auto dir = a_dir;
		if (dir.Unitize() <= 0.0f) {
			dir = { 0.0f, 0.0f, 1.0f };
		}
		const float speed = std::max(1.05f, FLP::Catalog::Speed(a_material) * 1.10f);
		VisualFx::Overlay(a_pos, dir, a_material, 12u, speed, 0.32f);
		MaterialFx::EmitDebris(a_pos, a_material, 0.55f);
	}

	std::uint32_t HeadCount()
	{
		return std::clamp(Config::Get().HydraHeadCount(), 2u, 7u);
	}

	float HeadStrength()
	{
		return std::clamp(Config::Get().HydraHeadStrength(), 0.30f, 0.70f);
	}

	float Spread()
	{
		return DegToSpread(Config::Get().HydraSpreadAngle());
	}

	std::uint32_t MaxGeneration()
	{
		return std::max(1u, Config::Get().HydraMaxGeneration());
	}

	std::size_t MaxLiveHeads()
	{
		return std::max<std::size_t>(1, Config::Get().HydraMaxLiveHeads());
	}

	float SeekRange()
	{
		return std::max(200.0f, Config::Get().HydraSeekRange());
	}

	Pattern ConfigPattern()
	{
		return ParsePattern(Config::Get().HydraPattern());
	}

	Pattern ResolvePattern(Condition a_condition)
	{
		const auto ini = ConfigPattern();
		switch (a_condition) {
		case Condition::Kill:
			return Pattern::Chain;
		case Condition::Overcharge:
			return Pattern::Radial;
		case Condition::Threshold:
			return Pattern::Cascade;
		case Condition::Break:
			return (ini == Pattern::Fork) ? Pattern::Radial : ini;
		case Condition::Impact:
		default:
			return ini;
		}
	}

	Pattern SpawnPattern()
	{
		return g_spawnPattern;
	}

	void FillHeadDirs(
		RE::Actor*                 a_caster,
		const RE::NiPoint3&        a_origin,
		const RE::NiPoint3&        a_parentDir,
		std::uint32_t              a_heads,
		Pattern                    a_pattern,
		std::vector<RE::NiPoint3>& a_out)
	{
		a_out.clear();
		if (a_heads == 0) {
			return;
		}
		a_out.reserve(a_heads);

		auto parent = a_parentDir;
		if (parent.Unitize() <= 0.0f) {
			parent = AimFrom(a_caster, a_origin);
		}

		if (a_pattern == Pattern::Chain && a_caster) {
			const auto hostiles = Targeting::HostilesInRange(a_caster, SeekRange());
			std::uint32_t aimed = 0;
			for (auto* victim : hostiles) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				auto dir = victim->GetPosition() - a_origin;
				dir.z += 40.0f;
				if (dir.Unitize() <= 0.0f) {
					continue;
				}
				a_out.push_back(dir);
				if (++aimed >= a_heads) {
					return;
				}
			}
			if (!a_out.empty() && a_out.size() >= a_heads) {
				return;
			}
			// Fall through: leftover heads Fork from the parent heading.
		}

		RE::NiPoint3 u;
		RE::NiPoint3 v;
		BuildFrame(parent, u, v);
		const float spread = (a_pattern == Pattern::Radial) ? 1.0f : Spread();
		const float tau = 6.2831853f;
		const auto start = static_cast<std::uint32_t>(a_out.size());
		for (std::uint32_t i = 0; i < a_heads; ++i) {
			if (a_out.size() >= a_heads) {
				break;
			}
			const float angle = (tau * static_cast<float>(i + start)) /
			                    static_cast<float>(std::max(a_heads, 1u));
			RE::NiPoint3 fan;
			if (a_pattern == Pattern::Radial) {
				const float el = ((i % 2u) == 0u) ? 0.18f : -0.22f;
				fan = (u * std::cos(angle) + v * std::sin(angle)) * std::cos(el);
				fan.z += std::sin(el);
			} else {
				fan = parent + ((u * std::cos(angle)) + (v * std::sin(angle))) * spread;
			}
			if (fan.Unitize() <= 0.0f) {
				fan = parent;
			}
			a_out.push_back(fan);
		}
	}

	HeadMods MutateHead(
		std::uint32_t a_parentMaterial,
		std::uint32_t a_headIndex,
		std::uint32_t a_generation)
	{
		HeadMods out;
		out.material = a_parentMaterial;
		const auto& cfg = Config::Get();
		if (!cfg.HydraMutate()) {
			return out;
		}

		auto mix = [](std::uint32_t a, std::uint32_t b) {
			std::uint32_t x = a * 0x9E3779B9u ^ (b + 0x85EBCA6Bu);
			x ^= x >> 16;
			x *= 0x7FEB352Du;
			x ^= x >> 15;
			return x;
		};
		const auto h = mix(a_parentMaterial, mix(a_headIndex + 1u, a_generation + 1u));
		const float unit = static_cast<float>(h & 0xFFFFu) / 65535.0f;
		const float signedU = (static_cast<float>((h >> 16) & 0xFFFFu) / 65535.0f) * 2.0f - 1.0f;
		const float vel = std::clamp(cfg.HydraVelocityDrift(), 0.0f, 0.40f);
		out.speedMul = std::clamp(1.0f + signedU * vel, 0.70f, 1.35f);

		enum class Kind : std::uint8_t
		{
			Elemental,
			Surge,
			Fragile,
			Latch,
			Instability,
			Fat
		};
		const auto kind = static_cast<Kind>(h % 6u);

		constexpr std::uint32_t kRing[] = { 14u, 16u, 17u, 18u, 20u, 21u, 3u, 8u };
		constexpr auto            kRingN = static_cast<std::uint32_t>(std::size(kRing));

		auto driftMaterial = [&]() {
			if (unit > cfg.HydraElementalDrift()) {
				return;
			}
			std::int32_t at = -1;
			for (std::uint32_t i = 0; i < kRingN; ++i) {
				if (kRing[i] == a_parentMaterial) {
					at = static_cast<std::int32_t>(i);
					break;
				}
			}
			std::uint32_t stepped = a_parentMaterial;
			if (at >= 0) {
				const auto step = ((a_headIndex % 2u) == 0u) ? 1 : -1;
				const auto idx = (static_cast<std::int32_t>(kRingN) + at + step) %
				                 static_cast<std::int32_t>(kRingN);
				stepped = kRing[static_cast<std::uint32_t>(idx)];
			} else {
				stepped = kRing[a_headIndex % kRingN];
			}
			if (const auto mixId = FLP::Catalog::MixOf(a_parentMaterial, stepped)) {
				out.material = *mixId;
			} else {
				out.material = stepped;
			}
		};

		switch (kind) {
		case Kind::Elemental:
			driftMaterial();
			break;
		case Kind::Surge:
			out.speedMul = std::min(1.40f, out.speedMul * 1.22f);
			break;
		case Kind::Fragile:
			out.durabilityMul = 0.55f;
			break;
		case Kind::Latch:
			out.seek = true;
			break;
		case Kind::Instability:
			out.instability = cfg.HydraInstabilityGain() * (0.5f + unit);
			(void)Overheat::Add(out.instability * 40.0f, 1.0f + cfg.HydraInstabilityGain(), false);
			break;
		case Kind::Fat:
			out.radiusMul = 1.28f;
			out.speedMul = std::max(0.70f, out.speedMul * 0.82f);
			break;
		}

		// Even Surge/Fragile heads can still pick up a quieter element walk.
		if (kind != Kind::Elemental && unit < cfg.HydraElementalDrift() * 0.45f) {
			driftMaterial();
		}
		return out;
	}

	float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim)
	{
		if (!a_caster || !a_victim) {
			return 1.0f;
		}
		if (a_victim->IsHostileToActor(a_caster)) {
			return 1.0f;
		}
		return std::clamp(Config::Get().HydraFriendlyDamage(), 0.0f, 1.0f);
	}

	RE::SpellItem* LastSpell()
	{
		return g_lastSpell ? RE::TESForm::LookupByID<RE::SpellItem>(g_lastSpell) : nullptr;
	}

	const std::vector<RE::TESFormID>& LastPayloads()
	{
		return g_lastPayloads;
	}

	bool GrowFlight(
		RE::Actor*                        a_caster,
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		const RE::NiPoint3&               a_dir,
		float                             a_arcane,
		float                             a_potential,
		float                             a_durability,
		std::uint32_t                    a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                    a_parentGeneration,
		Condition                         a_condition,
		bool                              a_seeking)
	{
		if (!a_caster || !CanGrow(a_parentGeneration) || RecentlyGrew(a_pos)) {
			return false;
		}
		const auto heads = HeadCount();
		// The actual Flight birth pays after checking its live-head capacity,
		// including deferred cascades. Failed attempts create no bill.
		Pending job;
		job.caster = a_caster->GetFormID();
		job.spell = a_spell ? a_spell->GetFormID() : 0;
		job.payloads = a_payloads;
		job.pos = a_pos;
		job.dir = a_dir;
		job.arcane = a_arcane;
		job.potential = a_potential;
		job.durability = a_durability;
		job.material = a_material;
		job.mass = a_mass;
		job.speed = a_speed;
		job.radius = a_radius;
		job.remaining = a_remaining;
		job.parentGeneration = a_parentGeneration;
		job.seeking = a_seeking;

		const auto pattern = ResolvePattern(a_condition);
		if (pattern == Pattern::Cascade) {
			const float delay = std::max(0.05f, Config::Get().HydraCascadeDelay());
			job.delay = delay;
			g_pending.push_back(std::move(job));
			MarkGrew(a_pos);
			if (Config::Get().Verbose()) {
				REX::DEBUG("[Hydra] cascade queued {} heads in {:.2f}s.", heads, delay);
			}
			return true;
		}
		return SpawnFlight(job, pattern);
	}

	void Attach(RE::TESFormID a_id, std::uint32_t a_generation)
	{
		if (!a_id || a_generation == 0) {
			return;
		}
		g_live[a_id] = a_generation;
	}

	bool Has(RE::TESFormID a_id)
	{
		return a_id && g_live.find(a_id) != g_live.end();
	}

	void OnProjectileImpact(
		RE::TESFormID       a_id,
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir)
	{
		std::uint32_t gen = 0;
		if (const auto it = g_live.find(a_id); it != g_live.end()) {
			gen = it->second;
			g_live.erase(it);
		} else if (Active()) {
			gen = 1;
		}
		auto* spell = a_spell;
		if (!spell && g_lastSpell) {
			spell = RE::TESForm::LookupByID<RE::SpellItem>(g_lastSpell);
		}
			const auto physical = LiveProjectile::SplitState(a_id);
		(void)GrowFlight(
			a_caster,
			spell,
			g_lastPayloads,
			a_pos,
			a_dir,
			Construct::LastCost() * HeadStrength(),
			0.0f,
			0.0f,
			Construct::LastMaterial(),
			physical.mass,
			physical.speed,
			physical.radius,
			Config::Get().FlightLifetime(),
			gen,
			Condition::Impact,
			Seeking::Has(a_id) || Seeking::Active());
	}

	bool OnBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential)
	{
		if (!Enabled() || !CanGrow(1) || RecentlyGrew(a_pos)) {
			return false;
		}
		auto* spell = LastSpell();
		if (!spell) {
			return false;
		}
		RE::NiPoint3 dir{ 0.0f, 1.0f, 0.0f };
		if (a_caster) {
			dir = AimFrom(a_caster, a_pos);
		}
		return GrowFlight(
			a_caster,
			spell,
			g_lastPayloads,
			a_pos,
			dir,
			a_arcane,
			a_potential,
			0.0f,
			Construct::LastMaterial(),
			Config::Get().FlightMass(),
			Config::Get().FlightSpeed(),
			Config::Get().FlightRadius(),
			Config::Get().FlightLifetime(),
			1,
			Condition::Break);
	}

	void NotifyKill(RE::Actor* a_caster, RE::Actor* a_victim)
	{
		if (!Armed() || !a_caster || !a_victim || !CanGrow(1)) {
			return;
		}
		RE::NiPoint3 pos = a_victim->GetPosition();
		RE::NiPoint3 remembered;
		if (Triggers::LastHit(remembered)) {
			pos = remembered;
		}
		auto dir = AimFrom(a_caster, pos);
		(void)GrowFlight(
			a_caster,
			LastSpell(),
			g_lastPayloads,
			pos,
			dir,
			Construct::LastCost() * HeadStrength(),
			0.0f,
			0.0f,
			Construct::LastMaterial(),
			Config::Get().FlightMass(),
			Config::Get().FlightSpeed(),
			Config::Get().FlightRadius(),
			Config::Get().FlightLifetime(),
			1,
			Condition::Kill);
	}

	void Update(float a_seconds)
	{
		if (a_seconds > 0.0f && g_lockLeft > 0.0f) {
			g_lockLeft = std::max(0.0f, g_lockLeft - a_seconds);
		}

		if (!g_pending.empty() && a_seconds > 0.0f) {
			for (auto it = g_pending.begin(); it != g_pending.end();) {
				it->delay -= a_seconds;
				if (it->delay > 0.0f) {
					++it;
					continue;
				}
				(void)SpawnFlight(*it, Pattern::Fork);
				it = g_pending.erase(it);
			}
		}

		if (!Armed()) {
			return;
		}
		auto* caster = Essence::PlayerActor();
		if (!caster) {
			return;
		}

		if (!g_overcharged && Overheat::Searing()) {
			g_overcharged = true;
			RE::NiPoint3 pos = caster->GetPosition();
			RE::NiPoint3 remembered;
			if (Triggers::LastHit(remembered)) {
				pos = remembered;
			}
			(void)GrowFlight(
				caster,
				LastSpell(),
				g_lastPayloads,
				pos,
				AimFrom(caster, pos),
				Construct::LastCost() * HeadStrength(),
				0.0f,
				0.0f,
				Construct::LastMaterial(),
				Config::Get().FlightMass(),
				Config::Get().FlightSpeed(),
				Config::Get().FlightRadius(),
				Config::Get().FlightLifetime(),
				1,
				Condition::Overcharge);
		}

		if (!g_thresholdFired) {
			const float line = Config::Get().HydraThresholdPotential();
			if (line > 0.0f && Triggers::PeakPotential() >= line) {
				g_thresholdFired = true;
				RE::NiPoint3 pos = caster->GetPosition();
				RE::NiPoint3 remembered;
				if (Triggers::LastHit(remembered)) {
					pos = remembered;
				}
				(void)GrowFlight(
					caster,
					LastSpell(),
					g_lastPayloads,
					pos,
					AimFrom(caster, pos),
					Construct::LastCost() * HeadStrength(),
					Triggers::PeakPotential() * HeadStrength(),
					0.0f,
					Construct::LastMaterial(),
					Config::Get().FlightMass(),
					Config::Get().FlightSpeed(),
					Config::Get().FlightRadius(),
					Config::Get().FlightLifetime(),
					1,
					Condition::Threshold);
			}
		}
	}

	void Clear()
	{
		g_depth = 0;
		g_hydraDepth = 0;
		g_armed = false;
		g_overcharged = false;
		g_thresholdFired = false;
		g_lastSpell = 0;
		g_lastPayloads.clear();
		g_live.clear();
		g_pending.clear();
		g_lockLeft = 0.0f;
	}
}
