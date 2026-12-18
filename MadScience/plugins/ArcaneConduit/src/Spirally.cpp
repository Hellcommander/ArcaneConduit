#include "Spirally.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "GravityMatrix.h"
#include "Kinetics.h"
#include "Targeting.h"
#include "Travel.h"
#include "Triggers.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Spirally
{
	namespace
	{
		constexpr float kTwoPi = 6.2831853f;

		int  g_depth{ 0 };
		int  g_tagDepth{ 0 };
		bool g_inited{ false };
		bool g_armed{ false };

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().SpirallyEnabled();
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
			if (s == "tighten" || s == "decay" || s == "home") {
				return Mode::Tighten;
			}
			if (s == "unwind" || s == "widen" || s == "spread") {
				return Mode::Unwind;
			}
			if (s == "orbital" || s == "orbit" || s == "well") {
				return Mode::Orbital;
			}
			if (s == "guided" || s == "seek" || s == "homing") {
				return Mode::Guided;
			}
			return Mode::Constant;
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
			auto dir = a_dir;
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
			}
			const RE::NiPoint3 seed = std::abs(dir.z) > 0.9f ?
				RE::NiPoint3{ 1.0f, 0.0f, 0.0f } :
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			a_outU = Cross(dir, seed);
			if (a_outU.Unitize() <= 0.0f) {
				a_outU = RE::NiPoint3{ 1.0f, 0.0f, 0.0f };
			}
			a_outV = Cross(dir, a_outU);
			if (a_outV.Unitize() <= 0.0f) {
				a_outV = RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
		}

		[[nodiscard]] float SpinRate(bool a_wild, float a_age)
		{
			float rps = std::clamp(Config::Get().SpirallySpinRate(), 0.5f, 8.0f);
			if (a_wild) {
				rps *= 0.72f + 0.56f * (0.5f + 0.5f * std::sin(a_age * 7.3f));
			}
			return rps;
		}

		[[nodiscard]] float RadiusNow(const Helix& a_state, Mode a_mode, bool a_wild)
		{
			float r = a_state.radius0 > 0.01f ?
				a_state.radius0 :
				std::clamp(Config::Get().SpirallyRadius(), 0.1f, 3.0f);  // metres
			switch (a_mode) {
			case Mode::Tighten:
				r *= std::clamp(1.0f - 0.38f * a_state.age, 0.18f, 1.0f);
				break;
			case Mode::Unwind:
				r *= std::clamp(1.0f + 0.42f * a_state.age, 1.0f, 2.35f);
				break;
			default:
				break;
			}
			if (a_wild) {
				r *= 0.82f + 0.36f * (0.5f + 0.5f * std::sin(a_state.age * 11.0f));
			}
			return std::clamp(r, 0.1f, 3.0f);
		}

		[[nodiscard]] bool HostileTo(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor || a_actor == a_caster || a_actor->IsDead()) {
				return false;
			}
			return a_actor->IsHostileToActor(a_caster);
		}

		void SweepGrazed(Helix& a_state, float a_dt)
		{
			for (auto it = a_state.grazed.begin(); it != a_state.grazed.end();) {
				it->second -= a_dt;
				if (it->second <= 0.0f) {
					it = a_state.grazed.erase(it);
				} else {
					++it;
				}
			}
		}

		[[nodiscard]] bool RecentlyGrazed(const Helix& a_state, RE::TESFormID a_id)
		{
			if (!a_id) {
				return false;
			}
			for (const auto& e : a_state.grazed) {
				if (e.first == a_id) {
					return true;
				}
			}
			return false;
		}

		void Graze(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			float               a_radius,
			float               a_stepped,
			float*              a_arcane,
			Helix&              a_state)
		{
			if (!a_caster || a_radius <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			const float meters = a_stepped;
			const float arcane = a_arcane ? *a_arcane : 16.0f;
			const float tier = std::clamp(arcane / 16.0f, 0.40f, 1.85f);
			const float dmg = std::min(
				cfg.SpirallyEnergyPerMeter() * meters * tier,
				40.0f);
			if (dmg < 0.35f) {
				return;
			}
			const auto nearby = Targeting::ActorsNearPoint(
				static_cast<RE::TESObjectREFR*>(a_caster),
				a_pos,
				a_radius,
				a_caster);
			for (auto* victim : nearby) {
				if (!HostileTo(a_caster, victim)) {
					continue;
				}
				const auto id = victim->GetFormID();
				if (RecentlyGrazed(a_state, id)) {
					continue;
				}
				Kinetics::ApplyDamage(victim, dmg);
				Kinetics::Track(victim, a_caster);
				a_state.grazed.push_back({ id, 0.18f });
			}
		}
	}

	void Init()
	{
		g_inited = true;
		g_depth = 0;
		g_tagDepth = 0;
		g_armed = false;
	}

	void Update(float)
	{
	}

	bool SpellHasSpirally(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kSpirallyKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasSpirally(spell)) {
					_tag = true;
					break;
				}
			}
		}
		++g_depth;
		if (_tag) {
			++g_tagDepth;
			g_armed = true;
		}
	}

	CastScope::~CastScope()
	{
		if (_tag) {
			g_tagDepth = std::max(0, g_tagDepth - 1);
			if (g_tagDepth == 0) {
				g_armed = false;
			}
		}
		g_depth = std::max(0, g_depth - 1);
	}

	bool Active()
	{
		return Enabled() && g_tagDepth > 0;
	}

	bool Armed()
	{
		return Enabled() && (g_armed || g_tagDepth > 0);
	}

	Mode LiveMode()
	{
		return ParseMode(Config::Get().SpirallyMode());
	}

	float ExtraInstability()
	{
		if (!Active()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().SpirallyInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasSpirally(spell)) {
				return std::max(0.0f, Config::Get().SpirallyInstabilityGain());
			}
		}
		return 0.0f;
	}

	float ExtraLife()
	{
		if (!Armed()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().SpirallyLifeAdd());
	}

	void Begin(
		Helix&              a_state,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		float               a_phase)
	{
		a_state.live = true;
		a_state.center = a_pos;
		a_state.phase = a_phase;
		a_state.age = 0.0f;
		a_state.pathAcc = 0.0f;
		a_state.pulseWait = 0.0f;
		a_state.radius0 = std::clamp(Config::Get().SpirallyRadius(), 0.1f, 3.0f);
		BuildFrame(a_dir, a_state.axisU, a_state.axisV);
	}

	void OffsetPhase(Helix& a_state, float a_radians)
	{
		a_state.phase += a_radians;
	}

	void Inherit(Helix& a_child, const Helix& a_parent, float a_phaseOffset)
	{
		a_child = a_parent;
		a_child.phase += a_phaseOffset;
		a_child.grazed.clear();
		a_child.pathAcc = 0.0f;
	}

	float Tick(
		RE::Actor*    a_caster,
		RE::NiPoint3& a_pos,
		RE::NiPoint3& a_dir,
		float         a_speed,
		float         a_dt,
		Helix&        a_state,
		float*        a_arcane,
		float         a_mass,
		bool          a_wild)
	{
		if (!Enabled() || a_dt <= 0.0f) {
			return 0.0f;
		}
		if (!a_state.live) {
			Begin(a_state, a_pos, a_dir, a_state.phase);
		}

		const auto  mode = ParseMode(Config::Get().SpirallyMode());
		const float fwd = a_speed * std::clamp(Config::Get().SpirallyForwardMul(), 0.60f, 1.40f);

		const float fuel = Travel::ChargeMul(a_arcane ? *a_arcane : 0.0f, a_mass);

		if (mode == Mode::Guided && a_caster) {
			(void)Travel::Steer(
				a_caster,
				a_pos,
				a_dir,
				a_dt,
				0.55f,
				26.0f,   // range, metres
				0.57f,   // aim height, metres
				fuel,
				a_arcane);
		}

		if (mode == Mode::Orbital) {
			RE::NiPoint3 core{};
			float        fieldR = 0.0f;
			if (GravityMatrix::NearestCore(a_pos, core, fieldR)) {
				auto to = core - a_pos;
				if (to.Unitize() > 0.0f) {
					a_dir = a_dir + (to * (0.70f * a_dt * fuel));
					if (a_dir.Unitize() <= 0.0f) {
						a_dir = to;
					}
				}
				if (fieldR > 0.57f) {
					a_state.radius0 = std::clamp(fieldR * 0.32f, 0.1f, 3.0f);
				}
			}
		}

		SweepGrazed(a_state, a_dt);

		float r = RadiusNow(a_state, mode, a_wild);
		if (a_mass > 8.0f) {
			const float ref = 80.0f;
			r *= ref / (ref + std::min(a_mass, 400.0f) * 0.15f);
			r = std::clamp(r, 0.1f, 3.0f);
		}

		const float rps = SpinRate(a_wild, a_state.age) * std::max(0.20f, fuel);
		const auto  from = a_pos;
		a_state.center = a_state.center + (a_dir * (fwd * a_dt));
		BuildFrame(a_dir, a_state.axisU, a_state.axisV);
		a_state.phase += rps * kTwoPi * a_dt;
		a_state.age += a_dt;
		a_pos = a_state.center +
			(a_state.axisU * (std::cos(a_state.phase) * r)) +
			(a_state.axisV * (std::sin(a_state.phase) * r));

		const float stepped = from.GetDistance(a_pos);

		const float tax = Config::Get().SpirallyEnergyCostMul() * a_dt * rps;
		if (tax > 0.0f) {
			if (a_arcane && *a_arcane >= tax) {
				*a_arcane -= tax;
			} else if (a_caster) {
				(void)Essence::Spend(a_caster, tax);
			}
		}

		a_state.pathAcc += stepped;
		if (a_state.pathAcc >= 0.51f) {  // metres
			Graze(a_caster, a_pos, 0.4f + r * 0.18f, a_state.pathAcc, a_arcane, a_state);
			a_state.pathAcc = 0.0f;
		}

		a_state.pulseWait -= a_dt;
		if (a_state.pulseWait <= 0.0f) {
			a_state.pulseWait = 1.0f / std::max(rps, 0.6f);
			VisualFx::Overlay(
				a_pos,
				a_dir,
				Construct::LastMaterial(),
				4,
				0.51f + r * 0.12f,  // m/s
				0.12f);
			Triggers::SampleSpeed(a_speed);
		}

		return stepped;
	}

	void Clear()
	{
		g_armed = false;
		g_tagDepth = 0;
		g_depth = 0;
	}
}
