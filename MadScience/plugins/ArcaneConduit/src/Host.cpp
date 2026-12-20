#include "Host.h"
#include "FieldImpact.h"
#include "SpellCraft.h"
#include "SpellForms.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"

#include "Util/Ini.h"

#include "RE/A/Actor.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ARC::Host
{
	namespace
	{
		struct Node
		{
			bool impact{};
			RE::NiPoint3 anchor{};
			float Distance(float value) const { return impact ? FromLegacyUnits(value) : value; }
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               vel;
			float                      mass{ 1.0f };
			float                      radius{ 70.0f };
			float                      contactScale{ 1.f }, pursuit{ 1.f };
			float                      hitCool{ 0.0f };
			float                      pulse{ 0.0f };
			std::uint32_t              material{ 14 };
			std::uint8_t               gen{ 0 };
			bool                       leader{ false };
			Construct::Charge          charge{};
		};

		std::vector<Node> g_nodes;
		bool              g_hitInstalled{ false };
		bool              g_enabled{ true };

		constexpr std::size_t kMaxNodes = 8;
		constexpr std::uint8_t kMaxGen = 2;
		constexpr float        kCasterShare = 0.80f;

		[[nodiscard]] float SeekSpeed(std::uint32_t a_mat)
		{
			const float visc = std::clamp(FLP::Catalog::Viscosity(a_mat), 0.05f, 1.0f);
			return 220.0f * (1.15f - visc);
		}

		[[nodiscard]] float RadiusOf(const Node& a_node)
		{
			return a_node.Distance(48.0f + a_node.mass * 28.0f) * a_node.contactScale;
		}

		void ApplyPayloads(RE::Actor* a_caster, const Node& a_node, RE::Actor* a_victim)
		{
			auto* spell = a_node.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_node.spell) : nullptr;
			if (spell) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_node.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void Bleed(const Node& a_node, float a_scale)
		{
			MaterialFx::EmitDebris(a_node.pos, a_node.material, a_scale);
			SurfaceFlow::Seed(nullptr, a_node.pos, a_node.material, std::max(0.25f, a_node.mass * a_scale));
			(void)FLP::Emit::SplashAt(
				a_node.pos.x,
				a_node.pos.y,
				a_node.pos.z,
				a_node.material,
				static_cast<std::uint32_t>(std::clamp(10.0f * a_scale, 6.0f, 48.0f)),
				std::max(0.35f, FLP::Catalog::Speed(a_node.material) * 0.45f));
		}

		void Kill(Node& a_node, RE::Actor* a_caster, bool a_burst)
		{
			if (a_burst) {
				MaterialFx::AfterBreak(a_caster, a_node.pos, a_node.material, 140.0f * a_node.mass, 0.40f);
				MaterialFx::HitWorld(a_node.pos, a_node.material, a_node.radius, 120.0f * a_node.mass);
				SurfaceFlow::Seed(a_caster, a_node.pos, a_node.material, a_node.mass);
				Construct::Burst(a_caster, a_node.pos, a_node.charge, true);
			}
			a_node.mass = 0.0f;
		}

		void SplitFrom(Node& a_leader)
		{
			if (!a_leader.leader || a_leader.gen >= kMaxGen || a_leader.mass < 1.35f) {
				return;
			}
			if (g_nodes.size() >= kMaxNodes) {
				return;
			}
			const int extra = std::clamp(static_cast<int>(FLP::Catalog::SplitMin(a_leader.material)), 1, 3);
			const float share = a_leader.mass / static_cast<float>(extra + 1);
			a_leader.mass = share;
			a_leader.radius = RadiusOf(a_leader);
			for (int i = 0; i < extra && g_nodes.size() < kMaxNodes; ++i) {
				const float ang = (6.2831853f * static_cast<float>(i)) / static_cast<float>(extra);
				Node n = a_leader;
				n.leader = false;
				n.gen = static_cast<std::uint8_t>(a_leader.gen + 1);
				n.mass = share;
				n.radius = RadiusOf(n);
				n.pos.x += std::cos(ang) * 55.0f;
				n.pos.y += std::sin(ang) * 55.0f;
				n.charge = Construct::Forge(12.0f * share);
				n.charge.material = a_leader.material;
				g_nodes.push_back(std::move(n));
			}
			Bleed(a_leader, 0.55f);
		}

		void HurtLeader(Node& a_leader, float a_damage)
		{
			auto* caster = a_leader.caster ? RE::TESForm::LookupByID<RE::Actor>(a_leader.caster) : nullptr;
			if (caster && a_damage > 0.0f) {
				Kinetics::ApplyDamage(caster, a_damage * kCasterShare);
			}
			if (Construct::Stress(a_leader.charge, a_damage * 0.35f) || a_leader.mass <= 0.20f) {
				Kill(a_leader, caster, true);
				return;
			}
			a_leader.mass = std::max(0.20f, a_leader.mass - a_damage * 0.012f);
			a_leader.radius = RadiusOf(a_leader);
			Bleed(a_leader, 0.40f);
			SplitFrom(a_leader);
		}

		void TryHit(const RE::NiPoint3& a_pos, float a_damage)
		{
			for (auto& node : g_nodes) {
				if (node.mass <= 0.0f) {
					continue;
				}
				if (node.pos.GetDistance(a_pos) > node.radius + node.Distance(50.f)) {
					continue;
				}
				if (node.leader) {
					HurtLeader(node, std::max(8.0f, a_damage));
				} else {
					node.mass = std::max(0.0f, node.mass - a_damage * 0.018f);
					Bleed(node, 0.30f);
				}
				return;
			}
		}

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESHitEvent& a_event,
				RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				if (g_nodes.empty()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto* target = a_event.target.get();
				if (!target) {
					return RE::BSEventNotifyControl::kContinue;
				}
				float damage = 16.0f;
				if (a_event.usesHitData) {
					damage = std::max(a_event.hitData.healthDamage, a_event.hitData.totalDamage);
				}
				auto* cause = a_event.cause.get();
				if (!g_nodes.front().impact || !cause || cause->GetFormID() != g_nodes.front().caster)
					TryHit(target->GetPosition(), damage);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		HitSink g_hitSink{};

		void Strike(Node& a_node, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_victim || a_node.hitCool > 0.0f) {
				return;
			}
			a_node.hitCool = 0.28f;
			const float damage = std::min(18.0f + a_node.mass * 22.0f, 160.0f);
			MaterialFx::Wound(a_victim, damage, a_node.material);
			MaterialFx::Soak(a_victim, a_node.material, damage, MaterialFx::WantsDetach(a_node.material));
			if (a_caster && a_victim->IsHostileToActor(a_caster)) {
				ApplyPayloads(a_caster, a_node, a_victim);
				(void)Motion::Shove(a_caster, a_victim, std::clamp(damage * 0.04f, 1.0f, 10.0f));
				Kinetics::Track(a_victim, a_caster);
			}
			(void)FLP::Morph::ReactIncoming(
				a_node.pos.x, a_node.pos.y, a_node.pos.z, a_node.radius, a_node.material, 0.30f);
			Triggers::ReportImpact();
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		const FieldDelivery::Impact* impact)
	{
		if (!a_caster || !a_spell || !g_enabled) {
			return false;
		}

		Collapse();

		const auto mat = impact ? impact->material : Construct::LastMaterial();
		const auto emitters = std::max(1u, a_projectiles);
		auto       origin = a_caster->GetPosition();
		origin.z += 40.0f;
		if (auto* target = Targeting::CombatTarget(a_caster)) {
			origin = target->GetPosition();
			origin.z += 20.0f;
		}

		if (impact) origin = impact->point;
		std::vector<RE::TESFormID> payloadIDs;
		if (a_payloads) {
			for (auto* p : *a_payloads) {
				if (p) {
					payloadIDs.push_back(p->GetFormID());
				}
			}
		}

		const std::uint32_t nStart = std::min(
			static_cast<std::uint32_t>(kMaxNodes), 1u + (emitters > 1 ? emitters - 1 : 0));
		const float massEach = std::max(0.55f, static_cast<float>(emitters) / static_cast<float>(nStart));

		g_nodes.reserve(kMaxNodes);
		for (std::uint32_t i = 0; i < nStart; ++i) {
			Node n;
			n.caster = a_caster->GetFormID();
			n.impact = impact != nullptr;
			n.anchor = origin;
			n.spell = impact ? 0u : a_spell->GetFormID();
			n.contactScale = SpellForms::TuningFor(a_spell, 'N').extent;
			n.pursuit = SpellForms::TuningFor(a_spell, 'N').secondary;
			n.payloads = payloadIDs;
			n.material = mat;
			n.mass = massEach;
			n.leader = i == 0;
			n.gen = 0;
			n.pos = origin;
			if (i > 0) {
				const float ang = (6.2831853f * static_cast<float>(i)) / static_cast<float>(nStart);
				n.pos.x += std::cos(ang) * 48.0f;
				n.pos.y += std::sin(ang) * 48.0f;
			}
			n.radius = RadiusOf(n);
			n.charge = impact ? FieldDelivery::Charge(impact->traits.impactCost, 16.f * massEach, mat) : Construct::Forge(16.0f * massEach);
			n.charge.material = mat;
			g_nodes.push_back(std::move(n));
		}

		Bleed(g_nodes.front(), 0.80f);
		VisualFx::OverlayBurst(origin, mat, 0.90f);
		if (Config::Get().Verbose()) {
			REX::DEBUG("[Host] swarm {} node(s) mat {}", g_nodes.size(), mat);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_nodes.empty() || a_seconds <= 0.0f) {
			return;
		}

		auto* caster = g_nodes.front().caster ? RE::TESForm::LookupByID<RE::Actor>(g_nodes.front().caster) : nullptr;
		if (!caster) {
			Clear();
			return;
		}

		const float tax = 3.5f * a_seconds;
		if (!Essence::Spend(caster, tax)) {
			for (auto& node : g_nodes) {
				Kill(node, caster, true);
			}
			std::erase_if(g_nodes, [](const Node& a_n) { return a_n.mass <= 0.0f; });
			return;
		}

		Node* leader = nullptr;
		for (auto& node : g_nodes) {
			if (node.leader) {
				leader = &node;
				break;
			}
		}
		if (!leader) {
			g_nodes.front().leader = true;
			leader = &g_nodes.front();
		}

		auto* prey = leader->impact ? nullptr : Targeting::CombatTarget(caster);
		if (!prey) {
			if (leader->impact) {
				const auto targets = Targeting::HostilesNearPoint(caster, leader->pos, FromLegacyUnits(1800.f));
				if (!targets.empty()) prey = targets.front();
			} else prey = Targeting::NearestHostile(caster, 1800.0f);
		}
		const auto seek = prey ? prey->GetPosition() : leader->impact ? leader->anchor : (caster->GetPosition() + RE::NiPoint3{ 0.0f, 200.0f, 0.0f });

		for (std::size_t i = 0; i < g_nodes.size(); ++i) {
			if (g_nodes[i].mass <= 0.0f) {
				continue;
			}
			for (std::size_t j = i + 1; j < g_nodes.size(); ++j) {
				if (g_nodes[j].mass <= 0.0f || g_nodes[i].material != g_nodes[j].material) {
					continue;
				}
				if (g_nodes[i].pos.GetDistance(g_nodes[j].pos) > g_nodes[i].Distance(58.f)) {
					continue;
				}
				const bool keepI = g_nodes[i].leader || (!g_nodes[j].leader && g_nodes[i].mass >= g_nodes[j].mass);
				auto& keep = keepI ? g_nodes[i] : g_nodes[j];
				auto& eat = keepI ? g_nodes[j] : g_nodes[i];
				keep.mass += eat.mass;
				keep.charge.potential += eat.charge.potential;
				keep.charge.arcane += eat.charge.arcane * 0.5f;
				keep.radius = RadiusOf(keep);
				(void)FLP::Morph::ReactIncoming(
					keep.pos.x, keep.pos.y, keep.pos.z, keep.radius, keep.material, 0.45f);
				eat.mass = 0.0f;
			}
		}
		std::erase_if(g_nodes, [](const Node& a_n) { return a_n.mass <= 0.0f; });
		if (g_nodes.empty()) {
			return;
		}
		leader = nullptr;
		for (auto& node : g_nodes) {
			if (node.leader) {
				leader = &node;
				break;
			}
		}
		if (!leader) {
			g_nodes.front().leader = true;
			leader = &g_nodes.front();
		}

		for (auto it = g_nodes.begin(); it != g_nodes.end();) {
			auto& node = *it;
			node.hitCool = std::max(0.0f, node.hitCool - a_seconds);
			node.pulse += a_seconds;
			node.radius = RadiusOf(node);

			const auto goal = node.leader ? seek : leader->pos;
			auto dir = goal - node.pos;
			dir.z *= 0.35f;
			if (dir.Unitize() > 0.0f) {
				node.vel = node.vel + (dir * (node.Distance(SeekSpeed(node.material)) * node.pursuit * a_seconds));
			}
			const float visc = std::clamp(FLP::Catalog::Viscosity(node.material), 0.05f, 1.0f);
			node.vel = node.vel * std::exp(-1.6f * visc * a_seconds);
			node.vel.z -= node.Distance(40.f) * FLP::Catalog::Density(node.material) * a_seconds;
			node.pos = node.pos + (node.vel * a_seconds);

			if (node.pulse >= 0.22f) {
				node.pulse = 0.0f;
				Bleed(node, node.leader ? 0.28f : 0.18f);
				(void)FLP::Morph::ReactIncoming(
					node.pos.x, node.pos.y, node.pos.z, node.radius, node.material, 0.25f);
			}

			const auto caught = Targeting::ActorsNearPoint(caster, node.pos, node.radius, caster);
			for (auto* victim : caught) {
				if (victim && !victim->IsDead() && (!node.impact || victim->IsHostileToActor(caster))) {
					Strike(node, caster, victim);
				}
			}

			if (node.mass <= 0.15f || !Construct::Alive(node.charge)) {
				Kill(node, caster, true);
				it = g_nodes.erase(it);
				continue;
			}
			++it;
		}

		bool hasLeader = false;
		for (auto& node : g_nodes) {
			if (node.leader) {
				hasLeader = true;
				break;
			}
		}
		if (!hasLeader && !g_nodes.empty()) {
			g_nodes.front().leader = true;
		}
	}

	void Install()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		g_enabled = ini.GetBool("Host", "bEnabled", true);
		if (g_hitInstalled) {
			return;
		}
		if (auto* source = RE::TESHitEvent::GetEventSource()) {
			source->RegisterSink(&g_hitSink);
			g_hitInstalled = true;
			REX::INFO("[Host] TESHitEvent sink registered.");
		}
	}

	void Clear()
	{
		g_nodes.clear();
	}

	void Collapse()
	{
		for (auto& node : g_nodes) {
			auto* caster = node.caster ? RE::TESForm::LookupByID<RE::Actor>(node.caster) : nullptr;
			Kill(node, caster, true);
		}
		Clear();
	}

	std::size_t Count()
	{
		return g_nodes.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& n : g_nodes) {
			total += n.charge.potential + n.charge.arcane;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& n : g_nodes) {
			taken += Construct::TakePotential(n.charge, frac);
		}
		return taken;
	}

	void Stir(const RE::NiPoint3& a_pos, float a_radius, const RE::NiPoint3& a_vel, float a_energy)
	{
		if (a_radius <= 0.0f) {
			return;
		}
		for (auto& node : g_nodes) {
			const float dist = node.pos.GetDistance(a_pos);
			if (dist > a_radius) {
				continue;
			}
			const float falloff = 1.0f - std::clamp(dist / a_radius, 0.0f, 1.0f);
			node.vel = node.vel + (a_vel * falloff);
			node.charge.potential += a_energy * 0.002f * falloff;
		}
	}

	bool AbsorbAt(const RE::NiPoint3& a_pos, float a_radius, std::uint32_t& a_mat, float& a_mass)
	{
		float       best = a_radius;
		std::size_t idx = g_nodes.size();
		for (std::size_t i = 0; i < g_nodes.size(); ++i) {
			if (g_nodes[i].leader) {
				continue;
			}
			const float d = g_nodes[i].pos.GetDistance(a_pos);
			if (d < best) {
				best = d;
				idx = i;
			}
		}
		if (idx >= g_nodes.size()) {
			return false;
		}
		a_mat = g_nodes[idx].material;
		a_mass = g_nodes[idx].mass;
		g_nodes.erase(g_nodes.begin() + static_cast<std::ptrdiff_t>(idx));
		return true;
	}
}
