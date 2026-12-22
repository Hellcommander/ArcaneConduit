#include "GravityMatrix.h"
#include "ModifierImpact.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Field.h"
#include "Flight.h"
#include "Host.h"
#include "Kinetics.h"
#include "Liquid.h"
#include "MagmaOrb.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "Overheat.h"
#include "Saw.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::GravityMatrix
{
	namespace
	{
		int           g_depth{ 0 };
		int           g_tagDepth{ 0 };
		std::uint32_t g_volley{ 0 };
		bool          g_inited{ false };
		bool          g_armed{ false };
		bool          g_overcharged{ false };

		std::unordered_map<RE::TESFormID, std::uint32_t> g_live;

		RE::NiPoint3  g_lockPos{};
		float         g_lockLeft{ 0.0f };
		std::uint32_t g_condMask{ 0 };

		constexpr std::uint32_t kImpact = 1u << 0;
		constexpr std::uint32_t kBreak = 1u << 1;
		constexpr std::uint32_t kOvercharge = 1u << 2;
		constexpr std::uint32_t kKill = 1u << 3;

		struct Node
		{
			bool record{};
			RE::TESFormID caster{ 0 };
			RE::NiPoint3  pos{};
			float         potential{ 0.0f };
			float         arcane{ 0.0f };
			float         work{ 0.0f };
			float         age{ 0.0f };
			float         remaining{ 6.0f };
			float         life0{ 6.0f };
			float         pulseWait{ 0.0f };
			float         radius{ 450.0f };
			std::uint32_t material{ 7 };
			std::uint32_t loopSound{ 0 };
			Mode          mode{ Mode::Attract };
			Pattern       pattern{ Pattern::Sustained };
			bool          follow{ false };
			bool          pulsed{ false };
			std::uint32_t volley{ 0 };
		};

		std::vector<Node> g_fields;

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().GravityMatrixEnabled();
		}

		[[nodiscard]] std::uint32_t ParseConditions(std::string_view a_raw)
		{
			std::uint32_t mask = 0;
			std::string token;
			const auto flush = [&]() {
				if (token.empty()) {
					return;
				}
				if (token == "impact" || token == "onimpact") {
					mask |= kImpact;
				} else if (token == "break" || token == "onbreak" || token == "onbroken") {
					mask |= kBreak;
				} else if (token == "overcharge" || token == "onovercharge") {
					mask |= kOvercharge;
				} else if (token == "kill" || token == "onkill") {
					mask |= kKill;
				}
				token.clear();
			};
			for (const char c : a_raw) {
				if (c == ';' || c == ',' || c == '|' || c == ' ') {
					flush();
					continue;
				}
				token.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			flush();
			if (mask == 0) {
				mask = kImpact | kBreak;
			}
			return mask;
		}

		void RefreshMask()
		{
			g_condMask = ParseConditions(Config::Get().GravityMatrixConditions());
		}

		[[nodiscard]] bool ConditionAllowed(Condition a_condition)
		{
			switch (a_condition) {
			case Condition::Impact:
				return (g_condMask & kImpact) != 0;
			case Condition::Break:
				return (g_condMask & kBreak) != 0;
			case Condition::Overcharge:
				return (g_condMask & kOvercharge) != 0;
			case Condition::Kill:
				return (g_condMask & kKill) != 0;
			}
			return false;
		}

		[[nodiscard]] Mode ParseMode(std::string_view a_raw)
		{
			std::string token;
			token.reserve(a_raw.size());
			for (const char c : a_raw) {
				token.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			if (token == "repel" || token == "push" || token == "repulsion") {
				return Mode::Repel;
			}
			if (token == "nullify" || token == "null" || token == "zero") {
				return Mode::Nullify;
			}
			if (token == "spin" || token == "orbit" || token == "vortex") {
				return Mode::Spin;
			}
			if (token == "shear" || token == "tear" || token == "slice") {
				return Mode::Shear;
			}
			return Mode::Attract;
		}

		[[nodiscard]] Pattern ParsePattern(std::string_view a_raw)
		{
			std::string token;
			token.reserve(a_raw.size());
			for (const char c : a_raw) {
				token.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			if (token == "pulse" || token == "instant" || token == "burst") {
				return Pattern::Pulse;
			}
			if (token == "ring" || token == "pulsing" || token == "pulse_ring") {
				return Pattern::Ring;
			}
			if (token == "decay" || token == "well" || token == "decaying") {
				return Pattern::Decay;
			}
			return Pattern::Sustained;
		}

		[[nodiscard]] bool RecentlyOpened(const RE::NiPoint3& a_pos)
		{
			if (g_lockLeft <= 0.0f) {
				return false;
			}
			const auto d = a_pos - g_lockPos;
			return d.SqrLength() <= (120.0f * 120.0f);
		}

		void MarkOpened(const RE::NiPoint3& a_pos)
		{
			g_lockPos = a_pos;
			g_lockLeft = 0.22f;
		}

		[[nodiscard]] float BaseRadius()
		{
			return std::clamp(Config::Get().GravityMatrixRadius(), 100.0f, 1200.0f);
		}

		[[nodiscard]] float Strength()
		{
			return std::clamp(Config::Get().GravityMatrixStrength(), 50.0f, 2800.0f);
		}

		[[nodiscard]] float MassRef()
		{
			return std::clamp(Config::Get().GravityMatrixMassRef(), 20.0f, 200.0f);
		}

		[[nodiscard]] std::size_t MaxLive()
		{
			return std::max<std::size_t>(1, Config::Get().GravityMatrixMaxLive());
		}

		[[nodiscard]] std::uint32_t IronMat(std::uint32_t a_fallback)
		{
			if (a_fallback != 0) {
				return a_fallback;
			}
			return Construct::LastMaterial() ? Construct::LastMaterial() : 7u;
		}

		[[nodiscard]] bool HostileTo(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor || a_actor == a_caster || a_actor->IsDead()) {
				return false;
			}
			return a_actor->IsHostileToActor(a_caster);
		}

		[[nodiscard]] bool MayYank(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor || a_actor->IsDead()) {
				return false;
			}
			if (a_actor == a_caster) {
				return Config::Get().GravityMatrixHurtsCaster();
			}
			if (HostileTo(a_caster, a_actor)) {
				return true;
			}
			return Config::Get().GravityMatrixRiskMode();
		}

		[[nodiscard]] RE::NiPoint3 Cross(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b)
		{
			return {
				(a_a.y * a_b.z) - (a_a.z * a_b.y),
				(a_a.z * a_b.x) - (a_a.x * a_b.z),
				(a_a.x * a_b.y) - (a_a.y * a_b.x)
			};
		}

		[[nodiscard]] float Envelope(const Node& a_node)
		{
			switch (a_node.pattern) {
			case Pattern::Pulse:
				return a_node.pulsed ? 0.15f : 1.35f;
			case Pattern::Ring:
				return 0.45f + 0.55f * (0.5f + 0.5f * std::sin(a_node.age * 6.2832f * 1.15f));
			case Pattern::Decay:
				return std::clamp(a_node.remaining / std::max(a_node.life0, 0.05f), 0.08f, 1.0f);
			case Pattern::Sustained:
			default:
				return 1.0f;
			}
		}

		[[nodiscard]] float TierMul(float a_arcane)
		{
			return std::clamp(std::max(0.0f, a_arcane) / 16.0f, 0.45f, 1.85f);
		}

		[[nodiscard]] float NodeRadius(const Node& a_node)
		{
			return a_node.radius > 0.0f ? a_node.radius : BaseRadius();
		}

		[[nodiscard]] float Resist(float a_mass)
		{
			const float ref = MassRef();
			return ref / (ref + std::max(8.0f, a_mass));
		}

		void HeatWork(float a_work)
		{
			if (a_work <= 4.0f) {
				return;
			}
			(void)Overheat::Add(a_work, 1.0f, false);
		}

		void CollapseNode(Node& a_node)
		{
			auto* caster = a_node.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_node.caster) :
				Essence::PlayerActor();
			const auto mat = IronMat(a_node.material);
			const float radius = NodeRadius(a_node);
			const float leftover = std::max(0.0f, a_node.potential) + a_node.work * 0.25f;

			VisualFx::OverlayBurst(a_node.pos, mat, 1.25f);
			MaterialFx::HitWorld(a_node.pos, mat, radius * 0.30f, leftover);
			Audio::Release(a_node.loopSound);
			Audio::Play("rift_collapse", a_node.pos, false);
			if (!a_node.record) Triggers::RememberHit(a_node.pos);

			if (caster) {
				const auto bodies = Targeting::ActorsNearPoint(caster, a_node.pos, radius, nullptr);
				for (auto* actor : bodies) {
					if (!actor || !MayYank(caster, actor)) {
						continue;
					}
					auto delta = actor->GetPosition() - a_node.pos;
					if (delta.Unitize() <= 0.0f) {
						continue;
					}
					const float kick = Strength() * 0.010f * Resist(Kinetics::MassOf(actor));
					Motion::Limp(actor);
					Motion::Push(actor, delta * kick);
					Kinetics::Track(actor, caster);
				}
			}

			if (leftover > 1.0f && caster) {
				Construct::Dump(caster, a_node.pos, a_node.arcane * 0.25f, leftover);
			}

			HeatWork(std::max(8.0f, a_node.work * 0.08f));
			a_node.remaining = 0.0f;
			a_node.potential = 0.0f;
		}

		void PulseVisual(Node& a_node, float a_seconds)
		{
			a_node.pulseWait -= a_seconds;
			if (a_node.pulseWait > 0.0f) {
				return;
			}
			a_node.pulseWait = (a_node.mode == Mode::Spin) ? 0.16f : 0.28f;
			const auto mat = IronMat(a_node.material);
			VisualFx::Overlay(
				a_node.pos,
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
				mat,
				static_cast<std::uint32_t>(12.0f * Envelope(a_node)),
				70.0f,
				0.40f);
			Audio::Move(a_node.loopSound, a_node.pos);
		}

		void ApplyForces(Node& a_node, float a_seconds)
		{
			auto* caster = a_node.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_node.caster) :
				Essence::PlayerActor();
			if (!caster || a_seconds <= 0.0f) {
				return;
			}

			const float radius = NodeRadius(a_node);
			const float env = Envelope(a_node);
			const float accel = Strength() * env;
			const auto  up = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };

			const auto skipC = a_node.caster;
			const auto skipV = a_node.volley;
			switch (a_node.mode) {
			case Mode::Attract:
				Flight::Nudge(a_node.pos, radius, accel, a_seconds, Flight::NudgeKind::Attract, skipC, skipV);
				MagmaOrb::Nudge(a_node.pos, radius, accel, a_seconds, MagmaOrb::NudgeKind::Attract, skipC, skipV);
				Saw::Nudge(a_node.pos, radius, accel, a_seconds, Saw::NudgeKind::Attract, skipC, skipV);
				break;
			case Mode::Repel:
				Flight::Nudge(a_node.pos, radius, accel, a_seconds, Flight::NudgeKind::Repel, skipC, skipV);
				MagmaOrb::Nudge(a_node.pos, radius, accel, a_seconds, MagmaOrb::NudgeKind::Repel, skipC, skipV);
				Saw::Nudge(a_node.pos, radius, accel, a_seconds, Saw::NudgeKind::Repel, skipC, skipV);
				break;
			case Mode::Nullify:
				Flight::Nudge(a_node.pos, radius, accel, a_seconds, Flight::NudgeKind::Drag, skipC, skipV);
				MagmaOrb::Nudge(a_node.pos, radius, accel, a_seconds, MagmaOrb::NudgeKind::Drag, skipC, skipV);
				Saw::Nudge(a_node.pos, radius, accel, a_seconds, Saw::NudgeKind::Drag, skipC, skipV);
				break;
			case Mode::Spin:
				Flight::Nudge(a_node.pos, radius, accel, a_seconds, Flight::NudgeKind::Spin, skipC, skipV);
				MagmaOrb::Nudge(a_node.pos, radius, accel, a_seconds, MagmaOrb::NudgeKind::Spin, skipC, skipV);
				Saw::Nudge(a_node.pos, radius, accel, a_seconds, Saw::NudgeKind::Spin, skipC, skipV);
				break;
			case Mode::Shear:
				Flight::Nudge(a_node.pos, radius, accel, a_seconds, Flight::NudgeKind::Shear, skipC, skipV);
				MagmaOrb::Nudge(a_node.pos, radius, accel, a_seconds, MagmaOrb::NudgeKind::Shear, skipC, skipV);
				Saw::Nudge(a_node.pos, radius, accel, a_seconds, Saw::NudgeKind::Shear, skipC, skipV);
				Field::NudgeZones(
					a_node.pos,
					radius,
					RE::NiPoint3{ accel * 0.12f * a_seconds, 0.0f, 0.0f });
				break;
			}

			if (a_node.mode != Mode::Nullify) {
				RE::NiPoint3 wind{ 0.0f, 0.0f, -55.0f };
				if (a_node.mode == Mode::Repel) {
					wind = { 0.0f, 0.0f, 48.0f };
				} else if (a_node.mode == Mode::Spin) {
					wind = { 48.0f, 22.0f, 10.0f };
				} else if (a_node.mode == Mode::Shear) {
					wind = { 55.0f, 0.0f, 0.0f };
				}
				const float energy = 90.0f * a_seconds * env;
				Liquid::Stir(a_node.pos, radius, wind, energy);
				SurfaceFlow::Stir(a_node.pos, radius, wind, energy);
				Host::Stir(a_node.pos, radius, wind, energy);
			}

			const auto bodies = Targeting::ActorsNearPoint(caster, a_node.pos, radius, nullptr);
			for (auto* actor : bodies) {
				if (!MayYank(caster, actor)) {
					continue;
				}
				auto delta = a_node.pos - actor->GetPosition();
				const float dist = std::sqrt(delta.SqrLength());
				if (delta.Unitize() <= 0.0f) {
					continue;
				}
				const float fall = 1.0f - std::clamp(dist / std::max(radius, 1.0f), 0.0f, 1.0f);
				const float mass = Kinetics::MassOf(actor);
				const float a = accel * fall * Resist(mass) * 18.0f * a_seconds;

				RE::NiPoint3 kick{};
				switch (a_node.mode) {
				case Mode::Attract:
					kick = delta * a;
					break;
				case Mode::Repel:
					kick = delta * (-a);
					break;
				case Mode::Nullify:
					Motion::Limp(actor);
					continue;
				case Mode::Spin: {
					auto tangent = Cross(delta, up);
					if (tangent.Unitize() <= 0.0f) {
						continue;
					}
					kick = (tangent * a) + (delta * (a * 0.22f));
					break;
				}
				case Mode::Shear: {
					auto slice = Cross(up, delta);
					slice.z = 0.0f;
					if (slice.Unitize() <= 0.0f) {
						continue;
					}
					kick = slice * a;
					break;
				}
				}

				Motion::Limp(actor);
				Motion::Push(actor, kick);
				Kinetics::Track(actor, caster);
			}

			const float convert = std::max(0.0f, a_node.potential) *
				Config::Get().GravityMatrixEnergyCostMul() * a_seconds;
			if (convert > 0.0f) {
				a_node.potential = std::max(0.0f, a_node.potential - convert);
				a_node.work += convert;
				HeatWork(convert);
			}

			if (a_node.work >= Config::Get().GravityMatrixOverloadThreshold()) {
				a_node.remaining = 0.0f;
			}

			a_node.pulsed = true;
			if (a_node.pattern == Pattern::Pulse && a_node.age > 0.12f) {
				a_node.remaining = 0.0f;
			}
		}
	}

	void Init()
	{
		g_inited = true;
		g_depth = 0;
		g_tagDepth = 0;
		g_volley = 0;
		g_armed = false;
		g_overcharged = false;
		g_live.clear();
		g_fields.clear();
		g_lockLeft = 0.0f;
		RefreshMask();
	}

	void Update(float a_seconds)
	{
		if (a_seconds > 0.0f && g_lockLeft > 0.0f) {
			g_lockLeft = std::max(0.0f, g_lockLeft - a_seconds);
		}

		if (Armed() && !g_overcharged && Overheat::Searing() && Wants(Condition::Overcharge)) {
			g_overcharged = true;
			auto* caster = Essence::PlayerActor();
			if (caster) {
				RE::NiPoint3 pos = caster->GetPosition();
				RE::NiPoint3 remembered;
				if (Triggers::LastHit(remembered)) {
					pos = remembered;
				}
				(void)OpenField(
					caster,
					pos,
					Construct::LastCost(),
					Triggers::PeakPotential(),
					Condition::Overcharge,
					Construct::LastMaterial(),
					false);
			}
		}

		if (!Armed()) {
			g_overcharged = false;
		}

		const auto mode = ParseMode(Config::Get().GravityMatrixMode());
		const auto pattern = ParsePattern(Config::Get().GravityMatrixPattern());

		for (auto it = g_fields.begin(); it != g_fields.end();) {
			auto& node = *it;
			node.mode = mode;
			node.pattern = pattern;
			node.age += a_seconds;
			node.remaining -= a_seconds;
			ApplyForces(node, a_seconds);
			PulseVisual(node, a_seconds);
			if (node.remaining <= 0.0f) {
				CollapseNode(node);
				it = g_fields.erase(it);
				continue;
			}
			++it;
		}
	}

	bool SpellHasGravityMatrix(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kGravityMatrixKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasGravityMatrix(spell)) {
					_tag = true;
					break;
				}
			}
		}
		++g_depth;
		if (_tag) {
			++g_tagDepth;
			if (g_tagDepth == 1) {
				++g_volley;
				if (g_volley == 0) {
					++g_volley;
				}
			}
			g_armed = true;
			RefreshMask();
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

	std::uint32_t Volley()
	{
		return g_volley;
	}

	bool Armed()
	{
		return Enabled() && (g_armed || g_tagDepth > 0 || !g_fields.empty());
	}

	bool RiskMode()
	{
		return Config::Get().GravityMatrixRiskMode();
	}

	bool Wants(Condition a_condition)
	{
		if (!Enabled()) {
			return false;
		}
		if (g_condMask == 0) {
			RefreshMask();
		}
		return ConditionAllowed(a_condition);
	}

	Mode LiveMode()
	{
		return ParseMode(Config::Get().GravityMatrixMode());
	}

	Pattern LivePattern()
	{
		return ParsePattern(Config::Get().GravityMatrixPattern());
	}

	float ExtraInstability()
	{
		if (!Active() && g_fields.empty()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().GravityMatrixInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasGravityMatrix(spell)) {
				return std::max(0.0f, Config::Get().GravityMatrixInstabilityGain());
			}
		}
		return 0.0f;
	}

	std::size_t Count()
	{
		return g_fields.size();
	}

	bool Encloses(const RE::NiPoint3& a_pos)
	{
		for (const auto& node : g_fields) {
			const float r = NodeRadius(node);
			const auto d = a_pos - node.pos;
			if (d.SqrLength() <= r * r) {
				return true;
			}
		}
		return false;
	}

	bool NearestCore(const RE::NiPoint3& a_pos, RE::NiPoint3& a_out, float& a_radius)
	{
		if (g_fields.empty()) {
			return false;
		}
		const Node* hit = nullptr;
		float       best = 1.0e12f;
		for (const auto& node : g_fields) {
			const auto d = a_pos - node.pos;
			const float s = d.SqrLength();
			if (s < best) {
				best = s;
				hit = &node;
			}
		}
		if (!hit) {
			return false;
		}
		a_out = hit->pos;
		a_radius = NodeRadius(*hit);
		return true;
	}

	bool Nullifying(const RE::NiPoint3& a_pos)
	{
		if (g_fields.empty() || LiveMode() != Mode::Nullify) {
			return false;
		}
		return Encloses(a_pos);
	}

	void Announce(const RE::NiPoint3& a_pos)
	{
		VisualFx::OverlayBurst(a_pos, IronMat(Construct::LastMaterial()), 1.10f);
		Audio::Play("field_open", a_pos, false);
	}

	static bool PlaceField(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential,
		Condition           a_condition,
		std::uint32_t       a_material,
		bool                a_follow,
		std::uint32_t       a_volley,
		const FieldDelivery::Impact* hit)
	{
		if (!Enabled() || !a_caster) {
			return false;
		}
		if (!hit && !a_follow && !ConditionAllowed(a_condition)) {
			return false;
		}
		if (!hit && !a_follow && RecentlyOpened(a_pos)) {
			return true;
		}
		if (g_fields.size() >= MaxLive()) {
			return false;
		}

		const float tax = std::max(0.0f, a_arcane) *
			Config::Get().GravityMatrixEnergyCostMul();
		if (!hit && tax > 0.0f && !a_follow) {
			(void)Essence::Spend(a_caster, tax);
		}

		Node node;
		node.record = hit != nullptr;
		node.caster = a_caster->GetFormID();
		node.pos = a_pos;
		node.arcane = std::max(0.0f, a_arcane);
		node.potential = std::max(0.0f, a_potential);
		node.mode = ParseMode(Config::Get().GravityMatrixMode());
		node.pattern = ParsePattern(Config::Get().GravityMatrixPattern());
		node.remaining = std::clamp(Config::Get().GravityMatrixDuration(), 0.2f, 12.0f);
		if (node.pattern == Pattern::Pulse) {
			node.remaining = std::min(node.remaining, 0.35f);
		}
		if (a_follow) {
			node.follow = true;
		}
		node.volley = a_volley;
		if (hit) node.remaining *= hit->traits.tuning.secondary;
		node.life0 = node.remaining;
		node.radius = std::clamp(BaseRadius() * TierMul(node.arcane), 100.0f, 1200.0f);
		if (hit) node.radius = FromLegacyUnits(node.radius) * hit->traits.tuning.extent;
		node.material = IronMat(a_material);
		node.loopSound = Audio::Play("field_loop", a_pos, true);
		g_fields.push_back(std::move(node));

		if (!a_follow) {
			if (!hit) MarkOpened(a_pos);
			if (hit) {
				VisualFx::OverlayBurst(a_pos, hit->material, 1.10f);
				Audio::Play("field_open", a_pos, false);
			} else Announce(a_pos);
			Triggers::RememberHit(a_pos);
			HeatWork(6.0f);
		}
		return true;
	}

	bool OpenField(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential,
		Condition           a_condition,
		std::uint32_t       a_material,
		bool                a_follow,
		std::uint32_t       a_volley)
	{
		return PlaceField(a_caster, a_pos, a_arcane, a_potential, a_condition, a_material, a_follow, a_volley, nullptr);
	}

	void ImpactAt(RE::Actor* caster, const FieldDelivery::Impact& hit)
	{
		(void)PlaceField(caster, hit.point, hit.traits.impactCost, 0.f, Condition::Impact,
			hit.material, false, 0u, &hit);
	}

	void Follow(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential,
		std::uint32_t       a_material,
		std::uint32_t       a_volley)
	{
		if (!Enabled() || !a_caster) {
			return;
		}
		if (ParsePattern(Config::Get().GravityMatrixPattern()) == Pattern::Pulse) {
			return;
		}
		const auto id = a_caster->GetFormID();
		for (auto& node : g_fields) {
			if (node.follow && node.caster == id) {
				node.pos = a_pos;
				node.arcane = std::max(node.arcane, std::max(0.0f, a_arcane));
				node.potential = std::max(node.potential, std::max(0.0f, a_potential));
				Audio::Move(node.loopSound, a_pos);
				return;
			}
		}
		(void)OpenField(
			a_caster,
			a_pos,
			a_arcane,
			a_potential,
			Condition::Impact,
			a_material,
			true,
			a_volley);
	}

	void Attach(RE::TESFormID a_id)
	{
		if (a_id) {
			g_live[a_id] = 1;
		}
	}

	bool Has(RE::TESFormID a_id)
	{
		return a_id && g_live.find(a_id) != g_live.end();
	}

	void OnProjectileImpact(
		RE::TESFormID       a_id,
		RE::Actor*          a_caster,
		RE::SpellItem*,
		const RE::NiPoint3& a_pos)
	{
		if (a_id) {
			g_live.erase(a_id);
		}
		if (!Wants(Condition::Impact)) {
			return;
		}
		auto* caster = a_caster ? a_caster : Essence::PlayerActor();
		if (!caster) {
			return;
		}
		(void)OpenField(
			caster,
			a_pos,
			Construct::LastCost(),
			0.0f,
			Condition::Impact,
			Construct::LastMaterial(),
			false);
	}

	bool OnBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential,
		std::uint32_t       a_volley)
	{
		if (!Enabled()) {
			return false;
		}
		if (RecentlyOpened(a_pos)) {
			return false;
		}
		if (!Wants(Condition::Break) && !Wants(Condition::Impact)) {
			return false;
		}
		auto* caster = a_caster ? a_caster : Essence::PlayerActor();
		if (!caster) {
			return false;
		}
		const auto cond = Wants(Condition::Break) ? Condition::Break : Condition::Impact;
		(void)OpenField(
			caster,
			a_pos,
			a_arcane,
			a_potential,
			cond,
			Construct::LastMaterial(),
			false,
			a_volley);
		return false;
	}

	void NotifyKill(RE::Actor* a_caster, RE::Actor* a_victim)
	{
		if (!Armed() || !Wants(Condition::Kill) || !a_victim) {
			return;
		}
		auto* caster = a_caster ? a_caster : Essence::PlayerActor();
		if (!caster) {
			return;
		}
		(void)OpenField(
			caster,
			a_victim->GetPosition(),
			Construct::LastCost() * 0.45f,
			0.0f,
			Condition::Kill,
			Construct::LastMaterial(),
			false);
	}

	void Clear()
	{
		for (auto& node : g_fields) {
			Audio::Release(node.loopSound);
		}
		g_fields.clear();
		g_live.clear();
		g_armed = false;
		g_overcharged = false;
		g_tagDepth = 0;
		g_depth = 0;
		g_volley = 0;
		g_lockLeft = 0.0f;
	}
}
