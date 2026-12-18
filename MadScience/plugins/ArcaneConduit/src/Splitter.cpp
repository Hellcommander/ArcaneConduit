#include "Splitter.h"
#include "LiveProjectile.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Flight.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "Piercing.h"
#include "Seeking.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/M/MagicItem.h"
#include "RE/N/NiPoint.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::Splitter
{
	namespace
	{
		int  g_depth{ 0 };
		int  g_tagDepth{ 0 };
		bool g_inited{ false };
		bool g_armed{ false };

		RE::TESFormID              g_lastSpell{ 0 };
		std::vector<RE::TESFormID> g_lastPayloads;

		struct LiveChild
		{
			std::uint32_t gen{ 0 };
			float         age{ 0.0f };
			RE::NiPoint3  origin{};
		};
		std::unordered_map<RE::TESFormID, LiveChild> g_live;

		RE::NiPoint3 g_lockPos{};
		float        g_lockLeft{ 0.0f };
		Pattern      g_spawnPattern{ Pattern::Mirrored };
		std::uint32_t g_condMask{ 0 };

		constexpr std::uint32_t kTimer = 1u << 0;
		constexpr std::uint32_t kImpact = 1u << 1;
		constexpr std::uint32_t kDistance = 1u << 2;
		constexpr std::uint32_t kProximity = 1u << 3;
		constexpr std::uint32_t kRelease = 1u << 4;

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().SplitterEnabled();
		}

		[[nodiscard]] float DegToSpread(float a_degrees)
		{
			const float deg = std::clamp(a_degrees, 10.0f, 70.0f);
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
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto dir = target->GetPosition() - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return { std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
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

		[[nodiscard]] RE::TESObjectREFR* ResolveRefrHandle(std::uint32_t a_raw)
		{
			if (a_raw == 0) {
				return nullptr;
			}
			RE::BSPointerHandle<RE::TESObjectREFR> handle{};
			static_assert(sizeof(handle) == sizeof(RE::BSUntypedPointerHandle<>));
			reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle) =
				RE::BSUntypedPointerHandle<>{ a_raw };
			return RE::BSPointerHandleManagerInterface<RE::TESObjectREFR>::GetSmartPointer(handle).get();
		}

		[[nodiscard]] bool HostileNearLocked(RE::Actor* a_caster, const RE::NiPoint3& a_pos)
		{
			if (!a_caster) {
				return false;
			}
			const auto nearby = Targeting::ActorsNearPoint(
				static_cast<RE::TESObjectREFR*>(a_caster), a_pos, ProximityRange(), a_caster);
			for (auto* actor : nearby) {
				if (actor && !actor->IsDead() && actor->IsHostileToActor(a_caster)) {
					return true;
				}
			}
			return false;
		}

		void BillSplit(RE::Actor* a_caster, float a_arcane, std::uint32_t a_parentGeneration)
		{
			const auto& cfg = Config::Get();
			const float n = static_cast<float>(std::max(SplitCount(), 1u));
			const float genScale = std::pow(
				1.0f + cfg.SplitterInstabilityGain(),
				static_cast<float>(std::max(0u, a_parentGeneration - 1u)));
			const float bill = std::max(0.0f, a_arcane) * cfg.SplitterArcaneCostMul() * n * genScale;
			if (bill > 0.05f) {
				(void)Essence::Spend(a_caster, bill);
			}
		}

		void HeatSplit(std::uint32_t a_parentGeneration)
		{
			const auto& cfg = Config::Get();
			const float n = static_cast<float>(std::max(SplitCount(), 1u));
			const float genScale = std::pow(
				1.0f + cfg.SplitterInstabilityGain(),
				static_cast<float>(std::max(0u, a_parentGeneration - 1u)));
			const float heat = cfg.SplitterInstabilityGain() * n * genScale;
			if (heat > 0.0f) {
				(void)Overheat::Add(heat, heat, false);
			}
		}

		[[nodiscard]] bool ConditionAllowed(Condition a_condition)
		{
			if (a_condition == Condition::Release && !Wants(Condition::Release)) {
				return false;
			}
			if (a_condition == Condition::Timer && !Wants(Condition::Timer)) {
				return false;
			}
			if (a_condition == Condition::Impact && !Wants(Condition::Impact)) {
				return false;
			}
			if (a_condition == Condition::Distance && !Wants(Condition::Distance)) {
				return false;
			}
			if (a_condition == Condition::Proximity && !Wants(Condition::Proximity)) {
				return false;
			}
			return true;
		}

		[[nodiscard]] Pattern ParsePattern(std::string_view a_raw)
		{
			std::string s;
			s.reserve(a_raw.size());
			for (const char c : a_raw) {
				s.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			// Cone / fan / shotgun belong to Forking. Radial scatter is
			// Cluster. Splitter only cleaves: mirrored halves or an
			// orthogonal lattice.
			if (s == "orthogonal" || s == "ortho" || s == "cross" ||
			    s == "lattice" || s == "radial" || s == "ring") {
				return Pattern::Orthogonal;
			}
			if (s == "seek" || s == "guided" || s == "seeking") {
				return Pattern::Seek;
			}
			return Pattern::Mirrored;
		}

		[[nodiscard]] std::uint32_t ParseConditions(std::string_view a_raw)
		{
			std::string s;
			s.reserve(a_raw.size());
			for (const char c : a_raw) {
				s.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			std::uint32_t mask = 0;
			auto has = [&](const char* tok) {
				return s.find(tok) != std::string::npos;
			};
			if (has("timer")) {
				mask |= kTimer;
			}
			if (has("impact") || has("hit")) {
				mask |= kImpact;
			}
			if (has("distance") || has("range") || has("travel")) {
				mask |= kDistance;
			}
			if (has("proximity") || has("near")) {
				mask |= kProximity;
			}
			if (has("release") || has("manual")) {
				mask |= kRelease;
			}
			if (mask == 0) {
				mask = kDistance;
			}
			return mask;
		}

		void RefreshMask()
		{
			g_condMask = ParseConditions(Config::Get().SplitterSplitCondition());
		}
	}

	void Init()
	{
		g_inited = true;
		RefreshMask();
	}

	void Update(float a_seconds)
	{
		if (a_seconds > 0.0f && g_lockLeft > 0.0f) {
			g_lockLeft = std::max(0.0f, g_lockLeft - a_seconds);
		}
		if (a_seconds <= 0.0f || g_live.empty()) {
			return;
		}

		std::vector<RE::TESFormID> done;
		done.reserve(g_live.size());
		for (auto& [id, shot] : g_live) {
			shot.age += a_seconds;
			auto* proj = RE::TESForm::LookupByID<RE::Projectile>(id);
			if (!proj) {
				done.push_back(id);
				continue;
			}
			auto* shooter = ResolveRefrHandle(proj->shooterHandle);
			auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
			const auto pos = proj->GetPosition();
			const auto traveled = (pos - shot.origin).Length();
			Condition cond = Condition::Distance;
			if (!PickMidair(shot.age, shot.gen, caster, pos, traveled, cond)) {
				continue;
			}
			auto dir = proj->velocity;
			if (dir.Unitize() <= 0.0f) {
				dir = proj->movementDirection;
				if (dir.Unitize() <= 0.0f) {
					dir = { 0.0f, 1.0f, 0.0f };
				}
			}
			auto* spell = proj->spell ? proj->spell->As<RE::SpellItem>() : nullptr;
			if (!spell && g_lastSpell) {
				spell = RE::TESForm::LookupByID<RE::SpellItem>(g_lastSpell);
			}
			const auto& cfg = Config::Get();
			auto reservation = LiveProjectile::ReserveNativeSplit(id, proj);
			if (!reservation) {
				if (LiveProjectile::NativeSplitConsumed(id)) done.push_back(id);
				continue;
			}
			const auto physical = LiveProjectile::SplitState(id);
			const auto runeBirth = Flight::BirthMark();
			if (SplitFlight(
					caster,
					spell,
					g_lastPayloads,
					pos,
					dir,
					Construct::LastCost(),
					0.0f,
					0.0f,
					Construct::LastMaterial(),
					physical.mass,
					physical.speed,
					physical.radius,
					cfg.FlightLifetime(),
					shot.gen,
					cond,
					ChildPierce() || Piercing::Has(id),
					ChildSeek() || Seeking::Has(id) || Seeking::Active())) {
				reservation.Commit();
				Flight::InheritSplitRune(id, runeBirth, proj->GetPosition());
				if (physical.tracked) Flight::InheritNativeHeat(runeBirth, physical.temperatureC);
				proj->range = 0.0f;
				proj->damage = 0.0f;
				proj->scale = 0.0f;
				done.push_back(id);
			}
		}
		for (const auto id : done) {
			g_live.erase(id);
		}
	}

	bool SpellHasSplitter(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kSplitterKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasSplitter(spell)) {
					_tag = true;
					break;
				}
			}
		}
		++g_depth;
		if (_tag) {
			++g_tagDepth;
			g_armed = true;
			RefreshMask();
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
				if (SpellHasSplitter(spell)) {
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
		return std::max(0.0f, Config::Get().SplitterInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasSplitter(spell)) {
				return std::max(0.0f, Config::Get().SplitterInstabilityGain());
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

	bool Wants(Condition a_condition)
	{
		if (!g_condMask) {
			RefreshMask();
		}
		switch (a_condition) {
		case Condition::Timer:
			return (g_condMask & kTimer) != 0;
		case Condition::Impact:
			return (g_condMask & kImpact) != 0;
		case Condition::Distance:
			return (g_condMask & kDistance) != 0;
		case Condition::Proximity:
			return (g_condMask & kProximity) != 0;
		case Condition::Release:
			return (g_condMask & kRelease) != 0;
		}
		return false;
	}

	void Announce(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir)
	{
		Triggers::RememberHit(a_pos);
		MarkSplit(a_pos);
		const auto mat = Construct::LastMaterial();
		VisualFx::Overlay(a_pos, a_dir, mat, 22u, 1.55f, 0.22f);
		RE::NiPoint3 u;
		RE::NiPoint3 v;
		auto parent = a_dir;
		if (parent.Unitize() <= 0.0f) {
			parent = { 0.0f, 1.0f, 0.0f };
		}
		BuildFrame(parent, u, v);
		VisualFx::Overlay(a_pos, u, mat, 18u, 1.20f, 0.16f);
		VisualFx::Overlay(a_pos, u * -1.0f, mat, 18u, 1.20f, 0.16f);
		if (SplitBurst()) {
			VisualFx::OverlayBurst(a_pos, mat, 0.85f);
		}
		MaterialFx::HitWorld(a_pos, mat, 48.0f, 28.0f);
	}

	std::uint32_t SplitCount()
	{
		// Mitosis lock: two halves, or four on the orthogonal lattice.
		// Odd / shotgun counts are Forking. Extra emitters never mint a
		// third child.
		const auto n = Config::Get().SplitterSplitCount();
		return n >= 4u ? 4u : 2u;
	}

	float EnergyShare()
	{
		return std::clamp(Config::Get().SplitterEnergyShare(), 0.15f, 0.50f);
	}

	float VelocityRetention()
	{
		return std::clamp(Config::Get().SplitterVelocityRetention(), 0.50f, 0.90f);
	}

	float SplitDelay()
	{
		return std::clamp(Config::Get().SplitterSplitDelay(), 0.08f, 2.5f);
	}

	float SplitDistance()
	{
		return std::clamp(Config::Get().SplitterSplitDistance(), 120.0f, 8000.0f);
	}

	float ProximityRange()
	{
		return std::clamp(Config::Get().SplitterProximityRange(), 200.0f, 4000.0f);
	}

	float Spread()
	{
		return DegToSpread(Config::Get().SplitterSpreadAngle());
	}

	std::uint32_t MaxGeneration()
	{
		// Parent is generation 1. CanSplit is gen < max, so max 2 = one divide.
		// Cascade lets those children divide once more (max ≥ 3).
		if (!Config::Get().SplitterCascade()) {
			return 2;
		}
		return std::max(3u, Config::Get().SplitterMaxGeneration());
	}

	std::size_t MaxLiveChildren()
	{
		return std::max<std::size_t>(1, Config::Get().SplitterMaxLiveChildren());
	}

	float SeekRange()
	{
		return std::clamp(Config::Get().SplitterSeekRange(), 200.0f, 8000.0f);
	}

	Pattern ConfigPattern()
	{
		if (ChildSeek()) {
			return Pattern::Seek;
		}
		return ParsePattern(Config::Get().SplitterPattern());
	}

	Pattern ResolvePattern(Condition a_condition)
	{
		if (a_condition == Condition::Proximity && ChildSeek()) {
			return Pattern::Seek;
		}
		const auto ini = ConfigPattern();
		if (ini == Pattern::Seek) {
			return Pattern::Seek;
		}
		if (SplitCount() >= 4u || ini == Pattern::Orthogonal) {
			return Pattern::Orthogonal;
		}
		return Pattern::Mirrored;
	}

	Pattern SpawnPattern()
	{
		return g_spawnPattern;
	}

	bool RiskMode()
	{
		return Config::Get().SplitterRiskMode();
	}

	bool ChildPierce()
	{
		return Config::Get().SplitterChildPierce();
	}

	bool ChildSeek()
	{
		return Config::Get().SplitterChildSeek();
	}

	bool SplitBurst()
	{
		return Config::Get().SplitterBurst();
	}

	void FillChildDirs(
		RE::Actor*                 a_caster,
		const RE::NiPoint3&        a_origin,
		const RE::NiPoint3&        a_parentDir,
		std::uint32_t              a_count,
		Pattern                    a_pattern,
		std::vector<RE::NiPoint3>& a_out)
	{
		a_out.clear();
		if (a_count == 0) {
			return;
		}
		a_out.reserve(a_count);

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
				if (!victim->IsHostileToActor(a_caster)) {
					continue;
				}
				auto dir = victim->GetPosition() - a_origin;
				dir.z += 40.0f;
				if (dir.Unitize() <= 0.0f) {
					continue;
				}
				a_out.push_back(dir);
				if (++aimed >= a_count) {
					return;
				}
			}
		}

		if (a_pattern == Pattern::Seek && a_out.size() >= a_count) {
			return;
		}
		if (a_pattern != Pattern::Seek) {
			a_out.clear();
		}

		auto pattern = a_pattern;
		if (pattern == Pattern::Cone || pattern == Pattern::Fan ||
		    pattern == Pattern::Radial || pattern == Pattern::Seek) {
			pattern = (a_count >= 4u) ? Pattern::Orthogonal : Pattern::Mirrored;
		}

		RE::NiPoint3 u;
		RE::NiPoint3 v;
		BuildFrame(parent, u, v);
		const float spread = Spread();

		auto cleave = [&](const RE::NiPoint3& a_axis, float a_sign) {
			auto dir = parent + (a_axis * (spread * a_sign));
			if (dir.Unitize() <= 0.0f) {
				dir = parent;
			}
			return dir;
		};

		// No child keeps the parent heading. The shot opens into a V
		// (mirrored) or a forward X (orthogonal). Cone / fan belong to Forking.
		if (pattern == Pattern::Orthogonal && a_count >= 4u) {
			const RE::NiPoint3 lattice[4] = {
				cleave(u, 1.0f),
				cleave(u, -1.0f),
				cleave(v, 1.0f),
				cleave(v, -1.0f)
			};
			for (const auto& dir : lattice) {
				if (a_out.size() >= a_count) {
					break;
				}
				a_out.push_back(dir);
			}
			return;
		}
		if (a_out.size() < a_count) {
			a_out.push_back(cleave(u, 1.0f));
		}
		if (a_out.size() < a_count) {
			a_out.push_back(cleave(u, -1.0f));
		}
	}

	float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim)
	{
		if (!a_caster || !a_victim || a_victim->IsHostileToActor(a_caster)) {
			return 1.0f;
		}
		if (!RiskMode()) {
			return 0.0f;
		}
		return std::clamp(Config::Get().SplitterFriendlyDamage(), 0.20f, 0.30f);
	}

	bool HostileNear(RE::Actor* a_caster, const RE::NiPoint3& a_pos)
	{
		return HostileNearLocked(a_caster, a_pos);
	}

	bool PickMidair(
		float               a_elapsed,
		std::uint32_t       a_generation,
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_traveled,
		Condition&          a_out)
	{
		if (!a_caster || !CanSplit(a_generation)) {
			return false;
		}
		if (Wants(Condition::Distance) && a_traveled >= SplitDistance()) {
			a_out = Condition::Distance;
			return true;
		}
		const float delay = SplitDelay() * (a_generation > 1 ? 0.70f : 1.0f);
		if (Wants(Condition::Timer) && a_elapsed >= delay) {
			a_out = Condition::Timer;
			return true;
		}
		if (Wants(Condition::Proximity) && HostileNearLocked(a_caster, a_pos)) {
			a_out = Condition::Proximity;
			return true;
		}
		return false;
	}

	bool PrepareNativeSplit(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_parentGeneration,
		Condition           a_condition,
		NativeShare&        a_out)
	{
		a_out = {};
		if (!a_caster || !CanSplit(a_parentGeneration) || RecentlySplit(a_pos)) {
			return false;
		}
		if (!ConditionAllowed(a_condition)) {
			return false;
		}
		const auto nCount = SplitCount();
		const float n = static_cast<float>(std::max(nCount, 1u));
		a_out.even = 1.0f / n;
		a_out.strength = std::min(a_out.even, EnergyShare());
		a_out.speedShare = VelocityRetention();
		g_spawnPattern = ResolvePattern(a_condition);
		FillChildDirs(a_caster, a_pos, a_dir, nCount, SpawnPattern(), a_out.dirs);
		if (a_out.dirs.empty()) {
			return false;
		}
		BillSplit(a_caster, Construct::LastCost(), a_parentGeneration);
		MarkSplit(a_pos);
		Announce(a_pos, a_dir);
		HeatSplit(a_parentGeneration);
		return true;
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
		std::uint32_t                     a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                     a_parentGeneration,
		Condition                         a_condition,
		bool                              a_piercing,
		bool                              a_seeking)
	{
		if (!a_caster || !CanSplit(a_parentGeneration) || RecentlySplit(a_pos)) {
			return false;
		}
		if (!ConditionAllowed(a_condition)) {
			return false;
		}

		g_spawnPattern = ResolvePattern(a_condition);
		BillSplit(a_caster, a_arcane, a_parentGeneration);
		const bool pierce = a_piercing || ChildPierce();
		const bool seek = a_seeking || ChildSeek() || SpawnPattern() == Pattern::Seek;
		const bool ok = Flight::SplitSplitter(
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
			pierce,
			seek);
		if (ok) {
			MarkSplit(a_pos);
			Announce(a_pos, a_dir);
			HeatSplit(a_parentGeneration);
		}
		return ok;
	}

	void Attach(RE::TESFormID a_id, std::uint32_t a_generation, const RE::NiPoint3& a_origin)
	{
		if (!a_id || a_generation == 0) {
			return;
		}
		g_live[a_id] = LiveChild{ a_generation, 0.0f, a_origin };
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
		if (!Wants(Condition::Impact)) {
			if (a_id) {
				g_live.erase(a_id);
			}
			return;
		}
		std::uint32_t gen = 0;
		if (const auto it = g_live.find(a_id); it != g_live.end()) {
			gen = it->second.gen;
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
			ChildPierce() || Piercing::Has(a_id),
			ChildSeek() || Seeking::Has(a_id) || Seeking::Active())) {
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
		if (!Wants(Condition::Impact)) {
			return false;
		}
		auto* spell = LastSpell();
		if (!spell) {
			return false;
		}
		const auto& cfg = Config::Get();
		auto        dir = AimFrom(a_caster, a_pos);
		return SplitFlight(
			a_caster,
			spell,
			g_lastPayloads,
			a_pos,
			dir,
			a_arcane,
			a_potential,
			a_arcane * 0.25f,
			Construct::LastMaterial(),
			cfg.FlightMass(),
			cfg.FlightSpeed(),
			cfg.FlightRadius(),
			cfg.FlightLifetime(),
			1,
			Condition::Impact);
	}

	void Clear()
	{
		g_live.clear();
		g_lastPayloads.clear();
		g_lastSpell = 0;
		g_armed = false;
		g_tagDepth = 0;
		g_depth = 0;
		g_lockLeft = 0.0f;
	}
}
