#include "Seeking.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "LiveProjectile.h"
#include "Overheat.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/N/NiPoint.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace ARC::Seeking
{
	namespace
	{
		constexpr float kPi = 3.14159265f;
		constexpr float kDeg = kPi / 180.0f;

		int  g_depth{ 0 };
		int  g_tagDepth{ 0 };
		bool g_inited{ false };
		bool g_armed{ false };

		std::unordered_map<RE::TESFormID, Guidance> g_live;

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().SeekingEnabled();
		}

		[[nodiscard]] std::string Lower(std::string_view a_raw)
		{
			std::string s;
			s.reserve(a_raw.size());
			for (const char c : a_raw) {
				s.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			return s;
		}

		[[nodiscard]] Mode ParseMode(std::string_view a_raw)
		{
			const auto s = Lower(a_raw);
			if (s == "hard" || s == "aggressive") {
				return Mode::Hard;
			}
			if (s == "predictive" || s == "lead" || s == "leadtime") {
				return Mode::Predictive;
			}
			if (s == "chain" || s == "hop") {
				return Mode::Chain;
			}
			return Mode::Soft;
		}

		[[nodiscard]] Priority ParsePriority(std::string_view a_raw)
		{
			const auto s = Lower(a_raw);
			if (s == "wounded" || s == "lowesthp" || s == "weak") {
				return Priority::Wounded;
			}
			if (s == "threat" || s == "combat" || s == "target") {
				return Priority::Threat;
			}
			return Priority::Closest;
		}

		[[nodiscard]] float ModeTurnMul(Mode a_mode)
		{
			switch (a_mode) {
			case Mode::Soft:
				return 0.45f;
			case Mode::Chain:
				return 0.85f;
			case Mode::Hard:
			case Mode::Predictive:
			default:
				return 1.0f;
			}
		}

		[[nodiscard]] RE::NiPoint3 Cross(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b)
		{
			return RE::NiPoint3{
				(a_a.y * a_b.z) - (a_a.z * a_b.y),
				(a_a.z * a_b.x) - (a_a.x * a_b.z),
				(a_a.x * a_b.y) - (a_a.y * a_b.x)
			};
		}

		[[nodiscard]] bool RotateToward(
			RE::NiPoint3&       a_dir,
			const RE::NiPoint3& a_wanted,
			float               a_maxRad)
		{
			auto current = a_dir;
			if (current.Unitize() <= 0.0f) {
				current = { 0.0f, 1.0f, 0.0f };
			}
			auto wanted = a_wanted;
			if (wanted.Unitize() <= 0.0f) {
				return false;
			}

			const float dot = std::clamp(current.Dot(wanted), -1.0f, 1.0f);
			const float ang = std::acos(dot);
			if (ang <= 1.0e-4f) {
				a_dir = wanted;
				return false;
			}
			if (ang <= a_maxRad) {
				a_dir = wanted;
				return true;
			}

			auto axis = Cross(current, wanted);
			if (axis.Unitize() <= 0.0f) {
				axis = { -current.y, current.x, 0.0f };
				if (axis.Unitize() <= 0.0f) {
					axis = { 1.0f, 0.0f, 0.0f };
				}
			}
			const float c = std::cos(a_maxRad);
			const float s = std::sin(a_maxRad);
			const auto  kross = Cross(axis, current);
			a_dir = (current * c) + (kross * s);
			if (a_dir.Unitize() <= 0.0f) {
				a_dir = wanted;
			}
			return true;
		}

		[[nodiscard]] float HealthOf(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return 1.0e9f;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return 1.0e9f;
			}
			return std::max(0.0f, a_actor->GetActorValue(*av->health));
		}

		[[nodiscard]] bool IsImmune(const Guidance& a_state, RE::TESFormID a_id)
		{
			return a_id && std::find(a_state.immune.begin(), a_state.immune.end(), a_id) !=
				a_state.immune.end();
		}

		// Use the same metre-space point for acquisition, tracking and lead.
		[[nodiscard]] RE::NiPoint3 LockPoint(RE::Actor* actor)
		{
			return actor->GetPosition()+RE::NiPoint3{0.f,0.f,.95f};
		}

		[[nodiscard]] bool HostileTo(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor || a_actor == a_caster || a_actor->IsDead()) {
				return false;
			}
			if (a_actor->IsPlayerRef()) {
				return false;
			}
			return a_actor->IsHostileToActor(a_caster);
		}

		void ClearLock(Guidance& a_state)
		{
			a_state.lock = 0;
			a_state.lockLeft = 0.0f;
			a_state.haveLast = false;
			a_state.pulsed = false;
		}

		[[nodiscard]] RE::Actor* LookupLock(RE::TESFormID a_id)
		{
			return a_id ? RE::TESForm::LookupByID<RE::Actor>(a_id) : nullptr;
		}

		[[nodiscard]] bool InCone(
			const RE::NiPoint3& a_dir,
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_to,
			float               a_cosHalf)
		{
			auto to = a_to - a_from;
			if (to.Unitize() <= 0.0f) {
				return true;
			}
			auto forward = a_dir;
			if (forward.Unitize() <= 0.0f) {
				return true;
			}
			return forward.Dot(to) >= a_cosHalf;
		}

		void NoteLock()
		{
			const float gain = std::max(0.0f, Config::Get().SeekingInstabilityGain());
			const float slice = std::max(1.0f, Construct::LastCost() * 0.04f);
			(void)Overheat::Add(slice, 1.0f + gain, false);
		}

		[[nodiscard]] bool Bill(
			RE::Actor* a_caster,
			float      a_amount,
			float*     a_arcane)
		{
			float bill = std::max(0.0f, a_amount);
			if (bill <= 0.0f) {
				return true;
			}
			if (a_arcane && *a_arcane > 0.0f) {
				const float take = std::min(*a_arcane, bill);
				*a_arcane -= take;
				bill -= take;
			}
			if (bill <= 0.0f) {
				return true;
			}
			if (!a_caster) {
				return false;
			}
			return Essence::Spend(a_caster, bill);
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

		[[nodiscard]] RE::Actor* Acquire(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			const RE::NiPoint3& a_dir,
			const Guidance&     a_state,
			float               a_radius,
			float               a_cosHalf)
		{
			if (!a_caster) {
				return nullptr;
			}
			const auto pri = ParsePriority(Config::Get().SeekingPriority());
			RE::Actor* threat = Targeting::CombatTarget(a_caster);
			if (pri == Priority::Threat && threat && HostileTo(a_caster, threat) &&
			    !IsImmune(a_state, threat->GetFormID())) {
				const float dist = a_pos.GetDistance(threat->GetPosition());
				if (dist <= a_radius && InCone(a_dir, a_pos, LockPoint(threat), a_cosHalf)) {
					return threat;
				}
			}

			const auto nearby = Targeting::ActorsNearPoint(a_caster, a_pos, a_radius, a_caster);
			RE::Actor* best = nullptr;
			float      bestScore = 1.0e12f;
			for (auto* candidate : nearby) {
				if (!candidate || !HostileTo(a_caster, candidate) ||
				    IsImmune(a_state, candidate->GetFormID())) {
					continue;
				}
				const auto aim = LockPoint(candidate);
				if (!InCone(a_dir, a_pos, aim, a_cosHalf)) {
					continue;
				}
				float score = a_pos.GetDistance(aim);
				if (pri == Priority::Wounded) {
					score = HealthOf(candidate);
				} else if (pri == Priority::Threat && threat && candidate == threat) {
					score *= 0.15f;
				}
				if (score < bestScore) {
					bestScore = score;
					best = candidate;
				}
			}
			return best;
		}

		[[nodiscard]] RE::NiPoint3 AimPoint(
			RE::Actor*    a_target,
			Guidance&     a_state,
			float         a_dt,
			Mode          a_mode,
			float         a_lead)
		{
			const auto current = LockPoint(a_target);
			auto pos = current;
			if (a_mode == Mode::Predictive && a_dt > 1.0e-4f) {
				if (a_state.haveLast) {
					auto vel = pos - a_state.lastPos;
					vel = vel * (1.0f / a_dt);
					pos = pos + (vel * a_lead);
				}
				a_state.lastPos = current;
				a_state.haveLast = true;
			}
			return pos;
		}
	}

	void Init()
	{
		g_inited = true;
		(void)g_inited;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f || g_live.empty()) {
			return;
		}

		std::vector<RE::TESFormID> done;
		done.reserve(g_live.size());
		for (auto& [id, state] : g_live) {
			auto* proj = RE::TESForm::LookupByID<RE::Projectile>(id);
			if (!proj) {
				done.push_back(id);
				continue;
			}
			auto* shooter = ResolveRefrHandle(proj->shooterHandle);
			auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
			auto  dir = proj->velocity;
			float speed = dir.Unitize();
			if (speed <= 0.0f) {
				dir = proj->movementDirection;
				speed = dir.Unitize();
				if (speed <= 0.0f) {
					dir = { 0.0f, 1.0f, 0.0f };
					speed = 1.0f;
				}
			}
			if (Tick(caster, proj->GetPosition(), dir, speed, a_seconds, state, nullptr)) {
				proj->velocity = dir * speed;
				proj->movementDirection = dir;
			}
		}
		for (const auto id : done) {
			g_live.erase(id);
		}
	}

	bool SpellHasSeeking(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kSeekingKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasSeeking(spell)) {
					_tag = true;
					break;
				}
			}
		}
		++g_depth;
		if (_tag) {
			++g_tagDepth;
			g_armed = true;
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

	bool Live()
	{
		return Active() || Armed();
	}

	bool Wanted()
	{
		return Enabled() && (Active() || LiveProjectile::ArmedHomingBlend() > 0.01f);
	}

	float TurnMulNow()
	{
		if (Active()) {
			return 1.0f;
		}
		const float blend = LiveProjectile::ArmedHomingBlend();
		return blend > 0.01f ? std::clamp(blend, 0.05f, 1.0f) : 1.0f;
	}

	float ExtraInstability()
	{
		if (!Live()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().SeekingInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasSeeking(spell)) {
				return std::max(0.0f, Config::Get().SeekingInstabilityGain());
			}
		}
		return 0.0f;
	}

	Mode ConfigMode()
	{
		return ParseMode(Config::Get().SeekingMode());
	}

	Priority ConfigPriority()
	{
		return ParsePriority(Config::Get().SeekingPriority());
	}

	bool Tick(
		RE::Actor*    a_caster,
		RE::NiPoint3  a_pos,
		RE::NiPoint3& a_dir,
		float         a_speed,
		float         a_dt,
		Guidance&     a_state,
		float*        a_arcane)
	{
		if (!Enabled() || a_dt <= 0.0f) {
			return false;
		}
		(void)a_speed;

		if (a_dir.Unitize() <= 0.0f) {
			a_dir = { 0.0f, 1.0f, 0.0f };
		}

		const auto& cfg = Config::Get();
		const auto  mode = ParseMode(cfg.SeekingMode());
		const float coneDeg = std::clamp(cfg.SeekingLockConeAngle(), 10.0f, 45.0f);
		const float cosHalf = std::cos(coneDeg * kDeg);
		const float radius = FromLegacyUnits(std::clamp(cfg.SeekingLockRadius(), 420.0f, 2800.0f));
		const float persist = std::clamp(cfg.SeekingLockPersistence(), 0.5f, 4.0f);
		const float turnDeg = std::clamp(cfg.SeekingTurnRate(), 20.0f, 120.0f) * ModeTurnMul(mode);
		float       turnMul = a_state.turnMul;
		if (turnMul <= 0.01f) {
			turnMul = LiveProjectile::ArmedHomingBlend();
			if (turnMul <= 0.01f) {
				turnMul = 1.0f;
			}
		}
		turnMul = std::clamp(turnMul, 0.05f, 1.0f);
		const float lead = std::clamp(cfg.SeekingLeadTime(), 0.0f, 0.60f);
		const std::uint32_t hopCap = std::clamp(cfg.SeekingMaxHops(), 1u, 8u);

		if (mode == Mode::Chain && a_state.hops >= hopCap) {
			if (a_state.lock) {
				Snap(a_pos, a_dir);
			}
			ClearLock(a_state);
			return false;
		}

		RE::Actor* target = LookupLock(a_state.lock);
		if (target && !HostileTo(a_caster, target)) {
			Snap(a_pos, a_dir);
			target = nullptr;
			ClearLock(a_state);
		}

		bool inCone = false;
		if (target) {
			const float dist = a_pos.GetDistance(target->GetPosition());
			inCone = dist <= radius && InCone(a_dir, a_pos, LockPoint(target), cosHalf);
			if (inCone) {
				a_state.lockLeft = persist;
			} else {
				a_state.lockLeft = std::max(0.0f, a_state.lockLeft - a_dt);
				if (a_state.lockLeft <= 0.0f) {
					Snap(a_pos, a_dir);
					target = nullptr;
					ClearLock(a_state);
				}
			}
		}

		if (!target) {
			target = Acquire(a_caster, a_pos, a_dir, a_state, radius, cosHalf);
			if (target) {
				a_state.lock = target->GetFormID();
				a_state.lockLeft = persist;
				a_state.haveLast = false;
				a_state.pulsed = false;
				NoteLock();
			}
		}
		if (!target) {
			return false;
		}

		const auto aim = AimPoint(target, a_state, a_dt, mode, lead);
		auto       wanted = aim - a_pos;
		if (wanted.Unitize() <= 0.0f) {
			return false;
		}

		const float maxRad = turnDeg * kDeg * a_dt * turnMul;
		const bool  turned = RotateToward(a_dir, wanted, maxRad);
		if (!turned) {
			return false;
		}

		const float cost = std::clamp(cfg.SeekingEnergyCostPerTurn(), 0.20f, 1.50f) * a_dt * turnMul;
		if (!Bill(a_caster, cost, a_arcane)) {
			Snap(a_pos, a_dir);
			ClearLock(a_state);
			return false;
		}

		if (!a_state.pulsed && cfg.SeekingLockPulse()) {
			Announce(a_pos, a_dir);
			a_state.pulsed = true;
		}
		return true;
	}

	void OnHit(Guidance& a_state, RE::Actor* a_victim)
	{
		if (ParseMode(Config::Get().SeekingMode()) != Mode::Chain) {
			return;
		}
		if (a_victim) {
			const auto id = a_victim->GetFormID();
			if (id && !IsImmune(a_state, id)) {
				a_state.immune.push_back(id);
			}
		}
		++a_state.hops;
		ClearLock(a_state);
		NoteLock();
	}

	void Relock(Guidance& a_state)
	{
		ClearLock(a_state);
	}

	void Inherit(Guidance& a_child, const Guidance& a_parent)
	{
		a_child.hops = a_parent.hops;
		a_child.immune = a_parent.immune;
		a_child.turnMul = a_parent.turnMul;
		ClearLock(a_child);
	}

	RE::Actor* LockActor(const Guidance& a_state)
	{
		auto* actor = LookupLock(a_state.lock);
		return (actor && !actor->IsDead()) ? actor : nullptr;
	}

	void Announce(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir)
	{
		Triggers::RememberHit(a_pos);
		VisualFx::Overlay(a_pos, a_dir, Construct::LastMaterial(), 6, 80.0f, 0.18f);
		VisualFx::OverlayBurst(a_pos, Construct::LastMaterial(), 0.42f);
	}

	void Snap(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir)
	{
		VisualFx::Overlay(a_pos, a_dir, Construct::LastMaterial(), 3, 48.0f, 0.10f);
		VisualFx::OverlayBurst(a_pos, Construct::LastMaterial(), 0.22f);
	}

	void Attach(RE::TESFormID a_id, float a_turnMul)
	{
		if (a_id) {
			Guidance g;
			g.turnMul = a_turnMul;
			g_live[a_id] = std::move(g);
		}
	}

	bool Has(RE::TESFormID a_id)
	{
		return a_id && g_live.contains(a_id);
	}

	void OnProjectileImpact(RE::TESFormID a_id, RE::Actor* a_victim)
	{
		auto it = g_live.find(a_id);
		if (it == g_live.end()) {
			return;
		}
		OnHit(it->second, a_victim);
		g_live.erase(it);
	}

	void Clear()
	{
		g_depth = 0;
		g_tagDepth = 0;
		g_armed = false;
		g_live.clear();
	}
}
