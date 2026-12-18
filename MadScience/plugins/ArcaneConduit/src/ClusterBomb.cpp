#include "ClusterBomb.h"
#include "LiveProjectile.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Flight.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "Seeking.h"
#include "Targeting.h"
#include "Triggers.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::ClusterBomb
{
	namespace
	{
		int  g_depth{ 0 };
		int  g_tagDepth{ 0 };
		bool g_inited{ false };
		bool g_armed{ false };
		bool g_overpressured{ false };
		bool g_detonated{ false };

		RE::TESFormID g_lastSpell{ 0 };
		std::vector<RE::TESFormID> g_lastPayloads;

		std::unordered_map<RE::TESFormID, std::uint32_t> g_live;

		RE::NiPoint3 g_lockPos{};
		float        g_lockLeft{ 0.0f };

		struct Pending
		{
			float                      delay{ 0.0f };
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               dir;
			float                      arcane{ 0.0f };
			float                      potential{ 0.0f };
			float                      durability{ 0.0f };
			std::uint32_t             material{ 0 };
			float                      mass{ 0.0f };
			float                      speed{ 0.0f };
			float                      radius{ 0.0f };
			float                      remaining{ 0.0f };
			std::uint32_t             parentGeneration{ 1 };
			Pattern                    pattern{ Pattern::Radial };
			bool                       fromChain{ false };
			bool                       seeking{ false };
		};

		std::vector<Pending> g_pending;
		Pattern              g_spawnPattern{ Pattern::ForwardCone };
		std::mt19937         g_rng{ std::random_device{}() };

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().ClusterBombEnabled();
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
				a_outU = { 1.0f, 0.0f, 0.0f };
			}
			a_outV = Cross(a_dir, a_outU);
			(void)a_outV.Unitize();
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (!a_caster) {
				return { 0.0f, 1.0f, 0.0f };
			}
			auto dir = a_caster->GetPosition() - a_origin;
			dir.z = 0.0f;
			if (dir.Unitize() <= 0.0f) {
				return { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] bool RecentlySplit(const RE::NiPoint3& a_pos)
		{
			if (g_lockLeft <= 0.0f) {
				return false;
			}
			const auto d = a_pos - g_lockPos;
			return d.SqrLength() <= (80.0f * 80.0f);
		}

		void MarkSplit(const RE::NiPoint3& a_pos)
		{
			g_lockPos = a_pos;
			g_lockLeft = 0.20f;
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
			if (s == "upwardbloom" || s == "bloom" || s == "upward") {
				return Pattern::UpwardBloom;
			}
			if (s == "seek" || s == "seeking") {
				return Pattern::Seek;
			}
			return Pattern::ForwardCone;
		}

		[[nodiscard]] float ChainChance()
		{
			return std::clamp(Config::Get().ClusterBombChainChance(), 0.05f, 0.25f);
		}

		[[nodiscard]] float CascadeDelay()
		{
			return std::clamp(Config::Get().ClusterBombCascadeDelay(), 0.05f, 2.5f);
		}

		[[nodiscard]] bool RollChance(float a_chance)
		{
			std::uniform_real_distribution<float> dist(0.0f, 1.0f);
			return dist(g_rng) < std::clamp(a_chance, 0.0f, 1.0f);
		}

		void QueueChainStages(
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
			bool                              a_seeking)
		{
			const auto childGen = a_parentGeneration + 1;
			if (!a_caster || !CanSplit(childGen)) {
				return;
			}
			const auto  subs = SubCount();
			const float n = static_cast<float>(std::max(subs, 1u));
			const float even = 1.0f / n;
			const float strength = std::min(even, SubStrength());
			const float delay = CascadeDelay();
			const float chance = ChainChance();

			std::vector<RE::NiPoint3> dirs;
			FillSubDirs(a_caster, a_pos, a_dir, subs, Pattern::Radial, dirs);

			std::uint32_t queued = 0;
			constexpr std::uint32_t kMaxChainJobs = 3;
			for (const auto& fan : dirs) {
				if (queued >= kMaxChainJobs) {
					break;
				}
				if (!RollChance(chance)) {
					continue;
				}
				Pending job;
				job.delay = delay;
				job.caster = a_caster->GetFormID();
				job.spell = a_spell ? a_spell->GetFormID() : 0;
				job.payloads = a_payloads;
				job.pos = a_pos + fan * (std::max(4.0f, a_radius) * 2.0f);
				job.dir = fan;
				job.arcane = std::max(0.0f, a_arcane) * strength;
				job.potential = std::max(0.0f, a_potential) * strength;
				job.durability = std::max(0.0f, a_durability) * strength;
				job.material = a_material;
				job.mass = std::max(1.0f, a_mass * even);
				job.speed = std::max(1.0f, a_speed / std::sqrt(n));
				job.radius = std::max(4.0f, a_radius * std::sqrt(even));
				job.remaining = std::max(0.15f, a_remaining * even);
				job.parentGeneration = childGen;
				job.pattern = Pattern::Radial;
				job.seeking = a_seeking;
				job.fromChain = true;
				g_pending.push_back(std::move(job));
				++queued;
			}
			if (queued > 0) {
				if (Config::Get().Verbose()) {
					REX::DEBUG(
						"[ClusterBomb] chained {} delayed stage(s) in {:.2f}s.",
						queued,
						delay);
				}
			}
		}

		[[nodiscard]] bool SpawnFlight(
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
			Pattern                           a_pattern,
			bool                              a_queueChain,
			bool                              a_seeking)
		{
			g_spawnPattern = a_pattern;
			const bool ok = Flight::SplitClusterBomb(
				a_caster,
				a_spell,
				a_payloads,
				a_pos,
				a_dir,
				a_arcane,
				a_potential,
				a_durability,
				a_material,
				a_mass,
				a_speed,
				a_radius,
				a_remaining,
				a_parentGeneration,
				a_seeking);
			if (ok) {
				Announce(a_pos);
				const float gain = Config::Get().ClusterBombInstabilityGain();
				// fArcaneCostMul: an optional tax on the parent's arcane, paid as
				// heat on top of the instability bill (0 = a pure divide).
				const float tax = std::max(0.0f, a_arcane) * Config::Get().ClusterBombArcaneCostMul();
				const float bill = gain * static_cast<float>(SubCount()) + tax;
				if (bill > 0.0f) {
					(void)Overheat::Add(bill, bill, false);
				}
				if (a_queueChain) {
					QueueChainStages(
						a_caster,
						a_spell,
						a_payloads,
						a_pos,
						a_dir,
						a_arcane,
						a_potential,
						a_durability,
						a_material,
						a_mass,
						a_speed,
						a_radius,
						a_remaining,
						a_parentGeneration,
						a_seeking);
				}
			}
			return ok;
		}
	}

	void Init()
	{
		g_inited = true;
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
				auto* caster = it->caster ?
					RE::TESForm::LookupByID<RE::Actor>(it->caster) :
					nullptr;
				auto* spell = it->spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(it->spell) :
					nullptr;
				if (caster && CanSplit(it->parentGeneration)) {
					(void)SpawnFlight(
						caster,
						spell,
						it->payloads,
						it->pos,
						it->dir,
						it->arcane,
						it->potential,
						it->durability,
						it->material,
						it->mass,
						it->speed,
						it->radius,
						it->remaining,
						it->parentGeneration,
						it->pattern,
						false,
						it->seeking);
				}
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
		const auto& cfg = Config::Get();

		if (!g_overpressured && Overheat::Searing()) {
			g_overpressured = true;
			RE::NiPoint3 pos = caster->GetPosition();
			RE::NiPoint3 remembered;
			if (Triggers::LastHit(remembered)) {
				pos = remembered;
			}
			(void)SplitFlight(
				caster,
				LastSpell(),
				g_lastPayloads,
				pos,
				AimFrom(caster, pos),
				Construct::LastCost(),
				0.0f,
				0.0f,
				Construct::LastMaterial(),
				cfg.FlightMass(),
				cfg.FlightSpeed(),
				cfg.FlightRadius(),
				cfg.FlightLifetime(),
				1,
				Condition::Overpressure);
		}

		if (!g_detonated) {
			const float line = cfg.ClusterBombThresholdPotential();
			if (line > 0.0f && Triggers::PeakPotential() >= line) {
				g_detonated = true;
				RE::NiPoint3 pos = caster->GetPosition();
				RE::NiPoint3 remembered;
				if (Triggers::LastHit(remembered)) {
					pos = remembered;
				}
				(void)SplitFlight(
					caster,
					LastSpell(),
					g_lastPayloads,
					pos,
					AimFrom(caster, pos),
					Construct::LastCost(),
					Triggers::PeakPotential(),
					0.0f,
					Construct::LastMaterial(),
					cfg.FlightMass(),
					cfg.FlightSpeed(),
					cfg.FlightRadius(),
					cfg.FlightLifetime(),
					1,
					Condition::Detonate);
			}
		}
	}

	bool SpellHasClusterBomb(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kClusterBombKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasClusterBomb(spell)) {
					_tag = true;
					break;
				}
			}
		}
		++g_depth;
		if (_tag) {
			++g_tagDepth;
			g_armed = true;
			g_overpressured = false;
			g_detonated = false;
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
				if (SpellHasClusterBomb(spell)) {
					continue;
				}
				g_lastPayloads.push_back(spell->GetFormID());
			}
			if (!g_lastSpell && !a_spells.empty() && a_spells.front()) {
				g_lastSpell = a_spells.front()->GetFormID();
			}
		} else if (g_tagDepth == 0) {
			g_armed = false;
		}
	}

	CastScope::~CastScope()
	{
		if (_tag && g_tagDepth > 0) {
			--g_tagDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_tagDepth > 0;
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
		return std::max(0.0f, Config::Get().ClusterBombInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasClusterBomb(spell)) {
				return std::max(0.0f, Config::Get().ClusterBombInstabilityGain());
			}
		}
		return 0.0f;
	}

	bool CanSplit(std::uint32_t a_generation)
	{
		if (!Enabled() || a_generation == 0) {
			return false;
		}
		return a_generation < MaxGeneration();
	}

	void Announce(const RE::NiPoint3& a_pos)
	{
		// Still the parent spell: debris uses LastMaterial, hit/break
		// audio stays on the delivery. No unique HAZD or cluster_* stinger.
		Triggers::RememberHit(a_pos);
		MarkSplit(a_pos);

		const auto mat = Construct::LastMaterial();
		MaterialFx::EmitDebris(a_pos, mat, 1.15f);
		MaterialFx::HitWorld(
			a_pos,
			mat,
			100.0f,
			70.0f + Construct::LastCost() * 0.18f);
	}

	std::uint32_t SubCount()
	{
		return std::clamp(Config::Get().ClusterBombSubCount(), 3u, 12u);
	}

	float SubStrength()
	{
		return std::clamp(Config::Get().ClusterBombSubStrength(), 0.20f, 0.60f);
	}

	float ScatterImpulse()
	{
		return std::clamp(Config::Get().ClusterBombScatterImpulse(), 200.0f, 1200.0f);
	}

	float Spread()
	{
		return DegToSpread(Config::Get().ClusterBombSpreadAngle());
	}

	std::uint32_t MaxGeneration()
	{
		return std::max(1u, Config::Get().ClusterBombMaxGeneration());
	}

	std::size_t MaxLiveSubs()
	{
		return std::max<std::size_t>(1, Config::Get().ClusterBombMaxLiveSubs());
	}

	float SeekRange()
	{
		return std::clamp(Config::Get().ClusterBombSeekRange(), 200.0f, 8000.0f);
	}

	Pattern ConfigPattern()
	{
		return ParsePattern(Config::Get().ClusterBombPattern());
	}

	Pattern ResolvePattern(Condition a_condition)
	{
		const auto ini = ConfigPattern();
		switch (a_condition) {
		case Condition::Break:
			return Pattern::Radial;
		case Condition::Detonate:
			return Pattern::Radial;
		case Condition::Overpressure:
			return Pattern::UpwardBloom;
		case Condition::Kill:
			return Pattern::Seek;
		case Condition::Impact:
		default:
			return (ini == Pattern::Radial || ini == Pattern::ForwardCone ||
			        ini == Pattern::UpwardBloom || ini == Pattern::Seek) ?
				ini :
				Pattern::ForwardCone;
		}
	}

	Pattern SpawnPattern()
	{
		return g_spawnPattern;
	}

	void FillSubDirs(
		RE::Actor*                 a_caster,
		const RE::NiPoint3&        a_origin,
		const RE::NiPoint3&        a_parentDir,
		std::uint32_t              a_subs,
		Pattern                    a_pattern,
		std::vector<RE::NiPoint3>& a_out)
	{
		a_out.clear();
		if (a_subs == 0) {
			return;
		}
		a_out.reserve(a_subs);

		auto parent = a_parentDir;
		if (parent.Unitize() <= 0.0f) {
			parent = AimFrom(a_caster, a_origin);
		}

		if (a_pattern == Pattern::Seek && a_caster) {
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
				if (++aimed >= a_subs) {
					return;
				}
			}
		}

		RE::NiPoint3 u;
		RE::NiPoint3 v;
		BuildFrame(parent, u, v);
		const float impulseSpread = ScatterImpulse() / 1200.0f;
		const float spread = (a_pattern == Pattern::Radial) ?
			std::clamp(impulseSpread, 0.55f, 1.35f) :
			std::max(Spread(), impulseSpread * 0.65f);
		const float tau = 6.2831853f;
		const auto start = static_cast<std::uint32_t>(a_out.size());
		for (std::uint32_t i = 0; i < a_subs; ++i) {
			if (a_out.size() >= a_subs) {
				break;
			}
			const float angle = (tau * static_cast<float>(i + start)) /
			                    static_cast<float>(std::max(a_subs, 1u));
			RE::NiPoint3 fan;
			if (a_pattern == Pattern::Radial) {
				const float el = ((i % 2u) == 0u) ? 0.20f : -0.18f;
				fan = (u * std::cos(angle) + v * std::sin(angle)) * std::cos(el);
				fan.z += std::sin(el);
			} else if (a_pattern == Pattern::UpwardBloom) {
				fan = parent + ((u * std::cos(angle)) + (v * std::sin(angle))) * spread;
				fan.z += 0.85f + 0.15f * std::sin(angle);
			} else {
				fan = parent + ((u * std::cos(angle)) + (v * std::sin(angle))) * spread;
			}
			if (fan.Unitize() <= 0.0f) {
				fan = parent;
			}
			a_out.push_back(fan);
		}
	}

	float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim)
	{
		if (!a_caster || !a_victim || a_victim->IsHostileToActor(a_caster)) {
			return 1.0f;
		}
		return std::clamp(Config::Get().ClusterBombFriendlyDamage(), 0.0f, 1.0f);
	}

	RE::SpellItem* LastSpell()
	{
		return g_lastSpell ? RE::TESForm::LookupByID<RE::SpellItem>(g_lastSpell) : nullptr;
	}

	const std::vector<RE::TESFormID>& LastPayloads()
	{
		return g_lastPayloads;
	}

	bool SplitFlight(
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
		if (!a_caster || !CanSplit(a_parentGeneration) || RecentlySplit(a_pos)) {
			return false;
		}
		// First stage always; later stages need ChainChance (subs trigger again).
		if (a_parentGeneration > 1 && !RollChance(ChainChance())) {
			return false;
		}
		return SpawnFlight(
			a_caster,
			a_spell,
			a_payloads,
			a_pos,
			a_dir,
			a_arcane,
			a_potential,
			a_durability,
			a_material,
			a_mass,
			a_speed,
			a_radius,
			a_remaining,
			a_parentGeneration,
			ResolvePattern(a_condition),
			a_parentGeneration == 1,
			a_seeking);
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
		const auto& cfg = Config::Get();
		auto reservation = LiveProjectile::ReserveNativeSplit(a_id);
		if (!reservation) return;
		const auto physical = LiveProjectile::SplitState(a_id);
		const auto runeBirth = Flight::BirthMark();
		if (SplitFlight(
			a_caster,
			spell,
			g_lastPayloads,
			a_pos,
			a_dir,
			Construct::LastCost(),
			0.0f,
			0.0f,
			Construct::LastMaterial(),
			physical.mass,
			physical.speed,
			physical.radius,
			cfg.FlightLifetime(),
			gen,
			Condition::Impact,
			Seeking::Has(a_id) || Seeking::Active())) {
			reservation.Commit();
			Flight::InheritSplitRune(a_id, runeBirth, a_pos);
			if (physical.tracked) Flight::InheritNativeHeat(runeBirth, physical.temperatureC);
		}
	}

	bool OnBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential)
	{
		if (!Enabled() || !CanSplit(1) || RecentlySplit(a_pos)) {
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
		const auto& cfg = Config::Get();
		return SplitFlight(
			a_caster,
			spell,
			g_lastPayloads,
			a_pos,
			dir,
			a_arcane,
			a_potential,
			0.0f,
			Construct::LastMaterial(),
			cfg.FlightMass(),
			cfg.FlightSpeed(),
			cfg.FlightRadius(),
			cfg.FlightLifetime(),
			1,
			Condition::Break);
	}

	void NotifyKill(RE::Actor* a_caster, RE::Actor* a_victim)
	{
		if (!Armed() || !a_caster || !a_victim || !CanSplit(1)) {
			return;
		}
		RE::NiPoint3 pos = a_victim->GetPosition();
		RE::NiPoint3 remembered;
		if (Triggers::LastHit(remembered)) {
			pos = remembered;
		}
		const auto& cfg = Config::Get();
		(void)SplitFlight(
			a_caster,
			LastSpell(),
			g_lastPayloads,
			pos,
			AimFrom(a_caster, pos),
			Construct::LastCost(),
			0.0f,
			0.0f,
			Construct::LastMaterial(),
			cfg.FlightMass(),
			cfg.FlightSpeed(),
			cfg.FlightRadius(),
			cfg.FlightLifetime(),
			1,
			Condition::Kill);
	}

	void Clear()
	{
		g_depth = 0;
		g_tagDepth = 0;
		g_armed = false;
		g_overpressured = false;
		g_detonated = false;
		g_lastSpell = 0;
		g_lastPayloads.clear();
		g_live.clear();
		g_pending.clear();
		g_lockLeft = 0.0f;
		g_spawnPattern = Pattern::ForwardCone;
	}
}
