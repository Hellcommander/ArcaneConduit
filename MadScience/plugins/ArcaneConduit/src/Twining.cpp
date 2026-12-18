#include "Twining.h"

#include "Config.h"
#include "Construct.h"
#include "GravityMatrix.h"
#include "Targeting.h"
#include "VisualFx.h"
#include "Wildmagic.h"

#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Twining
{
	namespace
	{
		constexpr float kTwoPi = 6.2831853f;
		constexpr float kPi = 3.14159265f;

		int  g_depth{ 0 };
		int  g_tagDepth{ 0 };
		bool g_inited{ false };
		bool g_armed{ false };
		RE::TESFormID g_nextId{ 1 };

		struct Pair
		{
			RE::TESFormID idA{ 0 };
			RE::TESFormID idB{ 0 };
			RE::NiPoint3  center{};
			RE::NiPoint3  dir{};
			RE::NiPoint3  axisU{};
			RE::NiPoint3  axisV{};
			// Pending sideways move of the centerline from OnHit; the leader
			// applies it to its own path on its next tick.
			RE::NiPoint3  steer{};
			float         phase{ 0.0f };
			float         phase0{ kPi };
			float         radius{ 0.85f };  // metres
			float         rate{ 5.0f };
			float         shareA{ 0.50f };
			float         age{ 0.0f };
			float         widow{ 0.0f };
			float         pulseWait{ 0.0f };
			float         fatten{ 1.0f };
			Mode          mode{ Mode::Symmetric };
			std::uint32_t gen{ 0 };
			bool          liveA{ true };
			bool          liveB{ true };
			bool          haveCenter{ false };
			std::uint32_t stamp{ 0 };
		};

		std::vector<Pair> g_pairs;
		std::uint32_t     g_frame{ 1 };
		RE::TESFormID     g_inherit{ 0 };

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().TwiningEnabled();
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
			if (s == "asymmetric" || s == "uneven") {
				return Mode::Asymmetric;
			}
			if (s == "converging" || s == "converge" || s == "tighten") {
				return Mode::Converging;
			}
			if (s == "diverging" || s == "diverge" || s == "widen") {
				return Mode::Diverging;
			}
			if (s == "chaotic" || s == "wild" || s == "chaos") {
				return Mode::Chaotic;
			}
			return Mode::Symmetric;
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

		[[nodiscard]] Pair* Find(RE::TESFormID a_id)
		{
			if (!a_id) {
				return nullptr;
			}
			for (auto& p : g_pairs) {
				if (p.idA == a_id || p.idB == a_id) {
					return &p;
				}
			}
			return nullptr;
		}

		[[nodiscard]] float RadiusMul(const Pair& a_pair, bool a_isA)
		{
			switch (a_pair.mode) {
			case Mode::Asymmetric:
				return a_isA ? 0.70f : 1.45f;
			case Mode::Converging:
				return std::clamp(1.15f - 0.95f * std::min(a_pair.age / 1.20f, 1.0f), 0.20f, 1.15f);
			case Mode::Diverging:
				return std::clamp(0.70f + 0.90f * std::min(a_pair.age / 1.20f, 1.0f), 0.70f, 1.60f);
			case Mode::Chaotic:
				return 1.00f + 0.22f * std::sin(a_pair.age * 11.0f + (a_isA ? 0.0f : 1.7f));
			default:
				return 1.00f;
			}
		}

		[[nodiscard]] float RateMul(const Pair& a_pair)
		{
			switch (a_pair.mode) {
			case Mode::Asymmetric:
				return 1.05f;
			case Mode::Converging:
				return 1.10f;
			case Mode::Diverging:
				return 0.95f;
			case Mode::Chaotic:
				return 1.15f;
			default:
				return 1.00f;
			}
		}

		void ApplyGravity(float& a_radius, float& a_rate)
		{
			if (!GravityMatrix::Active() && !GravityMatrix::Armed()) {
				return;
			}
			switch (GravityMatrix::LiveMode()) {
			case GravityMatrix::Mode::Attract:
				a_radius *= 0.70f;
				a_rate *= 1.15f;
				break;
			case GravityMatrix::Mode::Repel:
				a_radius *= 1.40f;
				a_rate *= 0.90f;
				break;
			case GravityMatrix::Mode::Nullify:
				break;
			default:
				break;
			}
		}

		[[nodiscard]] RE::NiPoint3 OffsetOf(const Pair& a_pair, bool a_isA)
		{
			float r = a_pair.radius * RadiusMul(a_pair, a_isA);
			float rate = a_pair.rate * RateMul(a_pair);
			ApplyGravity(r, rate);
			if (a_pair.widow > 0.0f) {
				const float dur = std::max(0.10f, Config::Get().TwiningWidow());
				r *= std::clamp(a_pair.widow / dur, 0.0f, 1.0f);
			}
			r = std::clamp(r, 0.2f, 2.5f);  // metres
			const float phi = a_pair.phase + (a_isA ? 0.0f : a_pair.phase0);
			return (a_pair.axisU * std::cos(phi) + a_pair.axisV * std::sin(phi)) * r;
		}

		[[nodiscard]] RE::NiPoint3 TangentOf(const Pair& a_pair, bool a_isA)
		{
			const float phi = a_pair.phase + (a_isA ? 0.0f : a_pair.phase0);
			auto        t = (a_pair.axisU * -std::sin(phi)) + (a_pair.axisV * std::cos(phi));
			if (t.Unitize() <= 0.0f) {
				t = a_pair.dir;
			}
			return t;
		}

		void PulseTrails(const Pair& a_pair)
		{
			const auto mat = Construct::LastMaterial();
			VisualFx::Overlay(
				a_pair.center,
				a_pair.dir,
				mat,
				3u,
				0.4f + a_pair.radius * 0.10f,  // m/s
				0.10f);

			const std::uint32_t n = (a_pair.liveA && a_pair.liveB) ? 6u : 4u;
			auto strand = [&](bool a_isA) {
				const auto off = OffsetOf(a_pair, a_isA);
				auto       dir = a_pair.dir + (TangentOf(a_pair, a_isA) * 0.55f);
				if (dir.Unitize() <= 0.0f) {
					dir = a_pair.dir;
				}
				VisualFx::Overlay(
					a_pair.center + off,
					dir,
					mat,
					n,
					1.15f,
					0.22f);
			};
			if (a_pair.liveA) {
				strand(true);
			}
			if (a_pair.liveB) {
				strand(false);
			}
		}
	}

	void Init()
	{
		g_inited = true;
		g_depth = 0;
		g_tagDepth = 0;
		g_armed = false;
		g_pairs.clear();
		g_nextId = 1;
		g_inherit = 0;
	}

	void Update(float)
	{
		++g_frame;
		if (g_frame == 0) {
			g_frame = 1;
		}
	}

	bool SpellHasTwining(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kTwiningKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasTwining(spell)) {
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

	std::size_t Count()
	{
		return g_pairs.size();
	}

	Mode LiveMode()
	{
		auto mode = ParseMode(Config::Get().TwiningMode());
		if (Wildmagic::Active() && mode == Mode::Symmetric) {
			mode = Mode::Chaotic;
		}
		return mode;
	}

	float ExtraInstability()
	{
		if (!Active()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().TwiningInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasTwining(spell)) {
				return std::max(0.0f, Config::Get().TwiningInstabilityGain());
			}
		}
		return 0.0f;
	}

	float ShareA()
	{
		const float a = std::clamp(Config::Get().TwiningShare(), 0.40f, 0.60f);
		return a;
	}

	RE::TESFormID AllocId()
	{
		const auto id = g_nextId;
		++g_nextId;
		if (g_nextId == 0) {
			g_nextId = 1;
		}
		return id;
	}

	void Bind(
		RE::TESFormID       a_idA,
		RE::TESFormID       a_idB,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		float               a_fatten,
		std::uint32_t       a_gen)
	{
		if (!a_idA || !a_idB || a_idA == a_idB) {
			return;
		}
		OnLost(a_idA);
		OnLost(a_idB);

		const auto& cfg = Config::Get();
		Pair p;
		p.idA = a_idA;
		p.idB = a_idB;
		p.center = a_pos;
		p.dir = a_dir;
		p.haveCenter = true;
		p.shareA = ShareA();
		p.fatten = std::max(1.0f, a_fatten);
		p.gen = a_gen;
		p.mode = LiveMode();
		p.phase0 = std::clamp(cfg.TwiningPhaseDeg(), 90.0f, 180.0f) * (kPi / 180.0f);
		p.radius = std::clamp(cfg.TwiningRadius(), 0.20f, 2.50f) * p.fatten;
		p.rate = std::clamp(cfg.TwiningRate(), 1.0f, 12.0f) * p.fatten;
		p.radius = std::clamp(p.radius, 0.2f, 2.5f);
		p.rate = std::clamp(p.rate, 1.0f, 12.0f);
		BuildFrame(p.dir, p.axisU, p.axisV);
		g_pairs.push_back(p);
	}

	bool IsLeader(RE::TESFormID a_id)
	{
		const auto* p = Find(a_id);
		if (!p) {
			return false;
		}
		if (p->liveA) {
			return a_id == p->idA;
		}
		return p->liveB && a_id == p->idB;
	}

	std::uint32_t Generation(RE::TESFormID a_id)
	{
		const auto* p = Find(a_id);
		return p ? p->gen : 0;
	}

	bool CanInherit(RE::TESFormID a_parent)
	{
		const auto* p = Find(a_parent);
		return p && p->gen == 0 && (p->liveA || p->liveB);
	}

	void Inherit(
		RE::TESFormID       a_parent,
		RE::TESFormID       a_idA,
		RE::TESFormID       a_idB,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir)
	{
		const auto* parent = Find(a_parent);
		if (!parent || parent->gen != 0) {
			return;
		}
		const float fatten = parent->fatten;
		const auto  mode = parent->mode;
		const float radius = parent->radius * 0.85f;
		const float rate = parent->rate;
		const float phase0 = parent->phase0;
		Bind(a_idA, a_idB, a_pos, a_dir, fatten, 1);
		if (auto* child = Find(a_idA)) {
			child->mode = mode;
			child->radius = std::clamp(radius, 0.2f, 2.5f);
			child->rate = rate;
			child->phase0 = phase0;
			child->gen = 1;
		}
	}

	void NoteInherit(RE::TESFormID a_parent)
	{
		g_inherit = a_parent;
	}

	RE::TESFormID ConsumeInherit()
	{
		const auto id = g_inherit;
		g_inherit = 0;
		return id;
	}

	RE::NiPoint3 Tick(
		RE::TESFormID a_id,
		RE::NiPoint3& a_center,
		RE::NiPoint3& a_dir,
		float         a_dt)
	{
		auto* p = Find(a_id);
		if (!p || a_dt <= 0.0f) {
			return {};
		}

		const bool isA = a_id == p->idA;
		if (IsLeader(a_id) && p->stamp != g_frame) {
			a_center += p->steer;
			p->steer = {};
			p->center = a_center;
			p->dir = a_dir;
			if (p->dir.Unitize() <= 0.0f) {
				p->dir = { 0.0f, 1.0f, 0.0f };
			}
			BuildFrame(p->dir, p->axisU, p->axisV);
			float rate = p->rate * RateMul(*p);
			float dummyR = p->radius;
			ApplyGravity(dummyR, rate);
			if (p->mode == Mode::Chaotic) {
				rate *= 0.85f + 0.30f * (0.5f + 0.5f * std::sin(p->age * 7.3f));
				if (std::sin(p->age * 3.1f) > 0.92f) {
					p->phase0 = kPi - p->phase0;
				}
			}
			if (p->widow <= 0.0f || (p->liveA && p->liveB)) {
				p->phase += rate * kTwoPi * a_dt;
			}
			p->age += a_dt;
			if (p->widow > 0.0f && !(p->liveA && p->liveB)) {
				p->widow = std::max(0.0f, p->widow - a_dt);
			}
			p->stamp = g_frame;
			p->haveCenter = true;

			p->pulseWait -= a_dt;
			if (p->pulseWait <= 0.0f) {
				p->pulseWait = std::min(1.0f / std::max(rate, 0.6f), 0.12f);
				PulseTrails(*p);
			}
		} else if (p->haveCenter) {
			a_center = p->center;
			a_dir = p->dir;
		}

		return OffsetOf(*p, isA);
	}

	void OnHit(RE::TESFormID a_id, const RE::NiPoint3& a_pos)
	{
		auto* p = Find(a_id);
		if (!p) {
			return;
		}
		// Partner collision-share (canvas): steer the shared centerline toward
		// the hit, sideways only, so the living strand arrives there off-axis
		// instead of passing it on the old line; then the phase kick.
		if (p->haveCenter) {
			auto lateral = a_pos - p->center;
			const float along = lateral.Dot(p->dir);
			lateral -= p->dir * along;
			const float dist = lateral.Length();
			if (dist > 0.015f) {
				const float step = std::min(dist, p->radius) * 0.5f;
				p->steer += lateral * (step / dist);
			}
		}
		p->phase += 1.5708f;
	}

	void OnLost(RE::TESFormID a_id)
	{
		for (auto it = g_pairs.begin(); it != g_pairs.end();) {
			auto& p = *it;
			bool touched = false;
			if (p.idA == a_id) {
				p.liveA = false;
				p.idA = 0;
				touched = true;
			}
			if (p.idB == a_id) {
				p.liveB = false;
				p.idB = 0;
				touched = true;
			}
			if (!touched) {
				++it;
				continue;
			}
			if (!p.liveA && !p.liveB) {
				it = g_pairs.erase(it);
				continue;
			}
			p.widow = std::max(p.widow, Config::Get().TwiningWidow());
			++it;
		}
	}

	float Resonance(RE::TESFormID a_id)
	{
		const auto* p = Find(a_id);
		if (!p || !p->liveA || !p->liveB || p->widow > 0.0f) {
			return 1.0f;
		}
		const auto a = OffsetOf(*p, true);
		const auto b = OffsetOf(*p, false);
		const float dist = a.GetDistance(b);
		const float nearR = p->radius * 1.20f;
		if (nearR <= 0.015f || dist >= nearR) {
			return 1.0f;
		}
		float mul = std::clamp(Config::Get().TwiningResonance(), 1.00f, 1.55f);
		if (p->mode == Mode::Converging) {
			mul *= 1.25f;
		} else if (p->mode == Mode::Diverging) {
			mul *= 0.85f;
		} else if (p->mode == Mode::Asymmetric) {
			mul *= 0.90f;
		} else if (p->mode == Mode::Chaotic) {
			mul *= 1.10f;
		}
		const float t = 1.0f - (dist / nearR);
		return 1.0f + (mul - 1.0f) * t;
	}

	void Clear()
	{
		g_armed = false;
		g_tagDepth = 0;
		g_depth = 0;
		g_pairs.clear();
		g_inherit = 0;
	}
}
