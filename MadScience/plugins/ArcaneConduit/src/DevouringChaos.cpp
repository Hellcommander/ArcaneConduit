#include "DevouringChaos.h"
#include "ModifierImpact.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Flight.h"
#include "Field.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "Overheat.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include "EmitQueue.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::DevouringChaos
{
	namespace
	{
		int  g_depth{ 0 };
		int  g_tagDepth{ 0 };
		bool g_inited{ false };
		bool g_armed{ false };
		bool g_overcharged{ false };

		RE::TESFormID              g_lastSpell{ 0 };
		std::vector<RE::TESFormID> g_lastPayloads;

		std::unordered_map<RE::TESFormID, std::uint32_t> g_live;

		RE::NiPoint3 g_lockPos{};
		float        g_lockLeft{ 0.0f };
		std::uint32_t g_condMask{ 0 };

		constexpr std::uint32_t kImpact = 1u << 0;
		constexpr std::uint32_t kBreak = 1u << 1;
		constexpr std::uint32_t kOvercharge = 1u << 2;
		constexpr std::uint32_t kKill = 1u << 3;
		constexpr std::uint32_t kAbsorb = 1u << 4;

		struct Node
		{
			bool record{};
			float radiusScale{1.f};
			RE::TESFormID caster{ 0 };
			RE::NiPoint3  pos{};
			float         chaos{ 0.0f };
			float         potential{ 0.0f };
			float         arcane{ 0.0f };
			float         age{ 0.0f };
			float         remaining{ 8.0f };
			float         pulseWait{ 0.0f };
			std::uint32_t material{ 24 };
			std::uint32_t loopSound{ 0 };
			Stage         stage{ Stage::Hungry };
			bool          node{ false };
			std::unordered_set<RE::TESFormID> eaten;
		};

		std::vector<Node> g_fields;

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().DevouringChaosEnabled();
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
				} else if (token == "absorb" || token == "onabsorb") {
					mask |= kAbsorb;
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
			g_condMask = ParseConditions(Config::Get().DevouringChaosConditions());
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
			case Condition::Absorb:
				return (g_condMask & kAbsorb) != 0;
			}
			return false;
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
			return std::clamp(Config::Get().DevouringChaosRadius(), 200.0f, 1000.0f);
		}

		[[nodiscard]] float PullStrength()
		{
			return std::clamp(Config::Get().DevouringChaosPullStrength(), 150.0f, 900.0f);
		}

		[[nodiscard]] float ChargeGain()
		{
			return std::clamp(Config::Get().DevouringChaosChargeGain(), 5.0f, 40.0f);
		}

		[[nodiscard]] float MutationLine()
		{
			return std::clamp(Config::Get().DevouringChaosMutationThreshold(), 60.0f, 180.0f);
		}

		[[nodiscard]] float MonstrousLine()
		{
			const float mut = MutationLine();
			const float col = std::clamp(
				Config::Get().DevouringChaosCollapseThreshold(), 200.0f, 400.0f);
			return std::clamp((mut + col) * 0.5f, mut + 10.0f, col - 10.0f);
		}

		[[nodiscard]] float CollapseLine()
		{
			return std::clamp(Config::Get().DevouringChaosCollapseThreshold(), 200.0f, 400.0f);
		}

		[[nodiscard]] std::size_t MaxLive()
		{
			return std::max<std::size_t>(1, Config::Get().DevouringChaosMaxLive());
		}

		[[nodiscard]] Stage StageOf(float a_charge)
		{
			if (a_charge >= CollapseLine()) {
				return Stage::Collapse;
			}
			if (a_charge >= MonstrousLine()) {
				return Stage::Monstrous;
			}
			if (a_charge >= MutationLine()) {
				return Stage::Voracious;
			}
			return Stage::Hungry;
		}

		[[nodiscard]] float RadiusMul(Stage a_stage)
		{
			switch (a_stage) {
			case Stage::Hungry:
				return 0.55f;
			case Stage::Voracious:
				return 0.80f;
			case Stage::Monstrous:
			case Stage::Collapse:
				return 1.00f;
			}
			return 0.55f;
		}

		[[nodiscard]] float PullMul(Stage a_stage)
		{
			switch (a_stage) {
			case Stage::Hungry:
				return 0.45f;
			case Stage::Voracious:
				return 0.75f;
			case Stage::Monstrous:
			case Stage::Collapse:
				return 1.00f;
			}
			return 0.45f;
		}

		[[nodiscard]] float DotPerSecond(Stage a_stage)
		{
			switch (a_stage) {
			case Stage::Hungry:
				return 8.0f;
			case Stage::Voracious:
				return 18.0f;
			case Stage::Monstrous:
				return 32.0f;
			case Stage::Collapse:
				return 48.0f;
			}
			return 8.0f;
		}

		[[nodiscard]] std::uint32_t VoidMat(std::uint32_t a_fallback)
		{
			if (a_fallback != 0) {
				return a_fallback;
			}
			return static_cast<std::uint32_t>(FLP::Emit::Material::Tar);
		}

		void HeatConsume(std::uint32_t a_count)
		{
			const float n = static_cast<float>(std::max(1u, a_count));
			const float gain = std::max(0.0f, Config::Get().DevouringChaosInstabilityGain());
			(void)Overheat::Add(gain * n, 1.0f, false);
		}

		void Gain(Node& a_node, float a_charge, float a_energy)
		{
			a_node.chaos += a_charge + std::max(0.0f, a_energy) * 0.02f;
			a_node.potential += std::max(0.0f, a_energy);
			const auto next = StageOf(a_node.chaos);
			if (next != a_node.stage && next != Stage::Collapse) {
				a_node.stage = next;
				VisualFx::OverlayBurst(a_node.pos, VoidMat(a_node.material), 1.15f);
				Audio::Play("rift_warn", a_node.pos, false);
			} else {
				a_node.stage = next;
			}
		}

		[[nodiscard]] bool HostileTo(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor || a_actor == a_caster || a_actor->IsDead()) {
				return false;
			}
			return a_actor->IsHostileToActor(a_caster);
		}

		void AbsorbSpellBodies(Node& a_node)
		{
			if (a_node.stage == Stage::Hungry) {
				return;
			}
			const float radius = BaseRadius() * a_node.radiusScale * RadiusMul(a_node.stage);
			float taken = Flight::DevourNear(a_node.pos, radius);
			if (a_node.stage == Stage::Monstrous || a_node.stage == Stage::Collapse) {
				taken += Field::DevourNear(a_node.pos, radius);
			}
			if (taken <= 0.0f) {
				return;
			}
			Gain(a_node, ChargeGain(), taken);
			HeatConsume(1);
			if (!a_node.record && Wants(Condition::Absorb)) {
				Triggers::ReportImpact();
			}
		}

		void PullAndWound(Node& a_node, float a_seconds)
		{
			auto* caster = a_node.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_node.caster) :
				Essence::PlayerActor();
			if (!caster) {
				return;
			}

			const float radius = BaseRadius() * a_node.radiusScale * RadiusMul(a_node.stage);
			const float consumeR = radius * 0.28f;
			const float pull = PullStrength() * PullMul(a_node.stage);
			const float dot = DotPerSecond(a_node.stage) * a_seconds;

			Flight::PullToward(a_node.pos, radius, pull, a_seconds);

			const auto bodies = Targeting::ActorsNearPoint(caster, a_node.pos, radius, caster);
			for (auto* actor : bodies) {
				if (!actor || actor == caster) {
					continue;
				}
				if (!HostileTo(caster, actor)) {
					continue;
				}

				auto delta = a_node.pos - actor->GetPosition();
				const float dist = std::sqrt(delta.SqrLength());
				if (dist > 1.0f && delta.Unitize() > 0.0f) {
					const float mass = std::max(8.0f, Kinetics::MassOf(actor));
					Motion::Push(actor, delta * ((pull / mass) * a_seconds * 18.0f));
				}

				const float scale = FriendlyScale(caster, actor);
				if (dot > 0.05f && scale > 0.0f) {
					Kinetics::ApplyDamage(actor, dot * scale);
					MaterialFx::Wound(actor, dot * scale, VoidMat(a_node.material));
				}

				if (dist <= consumeR && a_node.eaten.find(actor->GetFormID()) == a_node.eaten.end()) {
					const float bite = 28.0f + ChargeGain();
					Kinetics::ApplyDamage(actor, bite * std::max(scale, 0.35f));
					a_node.eaten.insert(actor->GetFormID());
					Gain(a_node, ChargeGain(), bite);
					HeatConsume(1);
					if (!a_node.record && Wants(Condition::Absorb)) {
						Triggers::ReportImpact();
					}
				}
			}
		}

		void PulseVisual(Node& a_node, float a_seconds)
		{
			a_node.pulseWait -= a_seconds;
			if (a_node.pulseWait > 0.0f) {
				return;
			}
			a_node.pulseWait = (a_node.stage == Stage::Monstrous) ? 0.18f : 0.32f;
			const auto mat = VoidMat(a_node.material);
			const float scale = 0.70f + 0.22f * static_cast<float>(static_cast<int>(a_node.stage));
			VisualFx::Overlay(
				a_node.pos,
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
				mat,
				static_cast<std::uint32_t>(10.0f * scale),
				80.0f,
				0.45f);
			Audio::Move(a_node.loopSound, a_node.pos);
		}

		struct PendingNode
		{
			RE::TESFormID caster{ 0 };
			RE::NiPoint3  pos{};
			float         arcane{ 0.0f };
			float         potential{ 0.0f };
			std::uint32_t material{ 24 };
		};

		std::vector<PendingNode> g_pendingNodes;

		void CollapseNode(Node& a_node)
		{
			auto* caster = a_node.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_node.caster) :
				Essence::PlayerActor();
			const float radius = BaseRadius() * a_node.radiusScale * 1.15f;
			const float friendlyR = radius * 0.70f;
			const float yield = a_node.potential + a_node.chaos * 4.0f + a_node.arcane * 0.35f;
			const float damage = std::min(420.0f, std::max(24.0f, yield * 0.12f));
			const auto  mat = VoidMat(a_node.material);

			VisualFx::OverlayBurst(a_node.pos, mat, 1.55f);
			MaterialFx::HitWorld(a_node.pos, mat, radius * 0.45f, yield);
			Audio::Release(a_node.loopSound);
			Audio::Play("rift_collapse", a_node.pos, false);
			if (!a_node.record) Triggers::RememberHit(a_node.pos);

			if (caster) {
				const auto bodies = Targeting::ActorsNearPoint(caster, a_node.pos, radius, nullptr);
				for (auto* actor : bodies) {
					if (!actor || actor->IsDead()) {
						continue;
					}
					auto delta = actor->GetPosition() - a_node.pos;
					const float dist = std::sqrt(delta.SqrLength());
					const bool  hostile = HostileTo(caster, actor);
					if (!hostile) {
						if (dist > friendlyR) {
							continue;
						}
					}
					const float fall = 1.0f - std::clamp(dist / std::max(radius, 1.0f), 0.0f, 1.0f);
					const float scale = FriendlyScale(caster, actor);
					const float hurt = damage * fall * (hostile ? 1.0f : scale);
					if (hurt > 0.5f) {
						Kinetics::ApplyDamage(actor, hurt);
						MaterialFx::Wound(actor, hurt, mat);
					}
					if (hostile && delta.Unitize() > 0.0f) {
						Motion::Push(actor, delta * (PullStrength() * 0.012f));
					}
				}
			}

			HeatConsume(2);
			if (!a_node.node && a_node.chaos >= CollapseLine() && caster) {
				PendingNode child;
				child.caster = caster->GetFormID();
				child.pos = a_node.pos;
				child.arcane = a_node.arcane * 0.35f;
				child.potential = a_node.potential * 0.35f;
				child.material = a_node.material;
				g_pendingNodes.push_back(child);
			}

			a_node.remaining = 0.0f;
			a_node.chaos = 0.0f;
		}
	}

	void Init()
	{
		g_inited = true;
		g_depth = 0;
		g_tagDepth = 0;
		g_armed = false;
		g_overcharged = false;
		g_lastSpell = 0;
		g_lastPayloads.clear();
		g_live.clear();
		g_fields.clear();
		g_pendingNodes.clear();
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

		for (auto it = g_fields.begin(); it != g_fields.end();) {
			auto& node = *it;
			node.age += a_seconds;
			node.remaining -= a_seconds;
			AbsorbSpellBodies(node);
			PullAndWound(node, a_seconds);
			PulseVisual(node, a_seconds);
			node.stage = StageOf(node.chaos);
			if (node.stage == Stage::Collapse || node.remaining <= 0.0f) {
				CollapseNode(node);
				it = g_fields.erase(it);
				continue;
			}
			++it;
		}

		if (!g_pendingNodes.empty()) {
			auto pending = std::move(g_pendingNodes);
			g_pendingNodes.clear();
			for (const auto& child : pending) {
				if (g_fields.size() >= MaxLive()) {
					break;
				}
				auto* caster = child.caster ?
					RE::TESForm::LookupByID<RE::Actor>(child.caster) :
					Essence::PlayerActor();
				if (!caster) {
					continue;
				}
				(void)OpenField(
					caster,
					child.pos,
					child.arcane,
					child.potential,
					Condition::Absorb,
					child.material,
					true);
			}
		}
	}

	bool SpellHasDevouringChaos(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kDevouringChaosKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasDevouringChaos(spell)) {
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
				if (SpellHasDevouringChaos(spell)) {
					continue;
				}
				g_lastPayloads.push_back(spell->GetFormID());
			}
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
		return Enabled() && (g_armed || g_tagDepth > 0 || !g_fields.empty());
	}

	bool RiskMode()
	{
		return Config::Get().DevouringChaosRiskMode();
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

	float ExtraInstability()
	{
		if (!Active() && g_fields.empty()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().DevouringChaosInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasDevouringChaos(spell)) {
				return std::max(0.0f, Config::Get().DevouringChaosInstabilityGain());
			}
		}
		return 0.0f;
	}

	float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim)
	{
		if (!a_caster || !a_victim || a_victim == a_caster) {
			return 0.0f;
		}
		if (HostileTo(a_caster, a_victim)) {
			return 1.0f;
		}
		if (!RiskMode()) {
			return 0.0f;
		}
		return std::clamp(Config::Get().DevouringChaosFriendlyDamage(), 0.10f, 0.20f);
	}

	void Announce(const RE::NiPoint3& a_pos)
	{
		VisualFx::OverlayBurst(a_pos, VoidMat(Construct::LastMaterial()), 1.20f);
		Audio::Play("rift_open", a_pos, false);
	}

	static bool PlaceField(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential,
		Condition           a_condition,
		std::uint32_t       a_material,
		bool                a_node,
		const FieldDelivery::Impact* hit)
	{
		if (!Enabled() || !a_caster) {
			return false;
		}
		if (!hit && !ConditionAllowed(a_condition) && a_condition != Condition::Absorb) {
			return false;
		}
		if (!hit && !a_node && RecentlyOpened(a_pos)) {
			return true;
		}
		if (g_fields.size() >= MaxLive()) {
			return false;
		}

		const float tax = std::max(0.0f, a_arcane) *
			Config::Get().DevouringChaosArcaneCostMul();
		if (!hit && tax > 0.0f) {
			(void)Essence::Spend(a_caster, tax);
		}

		Node node;
		node.record = hit != nullptr;
		node.caster = a_caster->GetFormID();
		node.pos = a_pos;
		node.arcane = std::max(0.0f, a_arcane);
		node.potential = std::max(0.0f, a_potential);
		node.chaos = ChargeGain() * 0.35f + std::max(0.0f, a_potential) * 0.01f;
		if (a_condition == Condition::Kill) {
			node.chaos += ChargeGain();
		} else if (a_condition == Condition::Overcharge) {
			node.chaos += ChargeGain() * 1.4f;
		}
		node.remaining = std::clamp(Config::Get().DevouringChaosDuration(), 3.0f, 14.0f);
		if (a_node) {
			node.remaining *= 0.55f;
			node.chaos *= 0.40f;
			node.node = true;
		}
		if (hit) {
			node.remaining *= hit->traits.tuning.secondary;
			node.radiusScale = FromLegacyUnits(hit->traits.tuning.extent);
		}
		node.material = VoidMat((hit || a_material) ? a_material : Construct::LastMaterial());
		node.stage = StageOf(node.chaos);
		node.loopSound = Audio::Play("rift_loop", a_pos, true);
		g_fields.push_back(std::move(node));

		if (!a_node) {
			if (!hit) MarkOpened(a_pos);
		}
		if (hit) {
			VisualFx::OverlayBurst(a_pos, VoidMat(hit->material), 1.20f);
			Audio::Play("rift_open", a_pos, false);
		} else Announce(a_pos);
		Triggers::RememberHit(a_pos);
		HeatConsume(1);
		return true;
	}

	bool OpenField(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential,
		Condition           a_condition,
		std::uint32_t       a_material,
		bool                a_node)
	{
		return PlaceField(a_caster, a_pos, a_arcane, a_potential, a_condition, a_material, a_node, nullptr);
	}

	void ImpactAt(RE::Actor* caster, const FieldDelivery::Impact& hit)
	{
		(void)PlaceField(caster, hit.point, hit.traits.impactCost, 0.f, Condition::Impact,
			hit.material, false, &hit);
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
		float               a_potential)
	{
		if (!Enabled()) {
			return false;
		}
		if (RecentlyOpened(a_pos)) {
			return true;
		}
		if (!Wants(Condition::Break) && !Wants(Condition::Impact)) {
			return false;
		}
		auto* caster = a_caster ? a_caster : Essence::PlayerActor();
		if (!caster) {
			return false;
		}
		const auto cond = Wants(Condition::Break) ? Condition::Break : Condition::Impact;
		return OpenField(
			caster,
			a_pos,
			a_arcane,
			a_potential,
			cond,
			Construct::LastMaterial(),
			false);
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
		g_pendingNodes.clear();
		g_fields.clear();
		g_live.clear();
		g_lastSpell = 0;
		g_lastPayloads.clear();
		g_armed = false;
		g_overcharged = false;
		g_tagDepth = 0;
		g_depth = 0;
		g_lockLeft = 0.0f;
	}
}
