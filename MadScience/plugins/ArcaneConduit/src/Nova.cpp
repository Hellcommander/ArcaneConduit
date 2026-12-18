#include "Nova.h"

#include "Config.h"
#include "Construct.h"
#include "Host.h"
#include "Kinetics.h"
#include "Liquid.h"
#include "MaterialCatalog.h"
#include "Motion.h"
#include "PlanetContext.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "VmBridge.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Nova
{
	namespace
	{
		enum class Shape : std::uint8_t
		{
			kSphere,
			kCone,
			kRing,
			kPulse,
			kCascade
		};

		enum class Falloff : std::uint8_t
		{
			kLinear,
			kQuadratic,
			kExponential
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Front
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			std::string                material;

			RE::NiPoint3 origin;
			RE::NiPoint3 dir;

			float         energy{ 0.0f };
			float         radius{ 0.0f };
			float         startRadius{ 0.0f };
			float         maxRadius{ 0.0f };
			float         speed{ 0.0f };
			float         ringInner{ 0.0f };
			float         coneCos{ 0.0f };
			std::uint32_t generation{ 0 };
			std::uint32_t ringsLeft{ 0 };
			bool          cascade{ false };
			Shape         shape{ Shape::kSphere };
			Falloff       falloff{ Falloff::kExponential };

			std::vector<Immune> immune;
		};

		std::vector<Front> g_fronts;
		std::vector<Front> g_pending;

		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string out(a_text);
			std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
				return static_cast<char>(std::tolower(c));
			});
			return out;
		}

		[[nodiscard]] Shape ParseShape(std::string_view a_text)
		{
			const auto text = Lower(a_text);
			if (text == "cone") {
				return Shape::kCone;
			}
			if (text == "ring") {
				return Shape::kRing;
			}
			if (text == "pulse") {
				return Shape::kPulse;
			}
			if (text == "cascade") {
				return Shape::kCascade;
			}
			return Shape::kSphere;
		}

		[[nodiscard]] Falloff ParseFalloff(std::string_view a_text)
		{
			const auto text = Lower(a_text);
			if (text == "linear") {
				return Falloff::kLinear;
			}
			if (text == "quadratic") {
				return Falloff::kQuadratic;
			}
			return Falloff::kExponential;
		}

		[[nodiscard]] bool IsImmune(const Front& a_front, RE::TESFormID a_id)
		{
			return std::any_of(
				a_front.immune.begin(),
				a_front.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Front& a_front, RE::TESFormID a_id)
		{
			for (auto& entry : a_front.immune) {
				if (entry.id == a_id) {
					entry.remaining = 3600.0f;
					return;
				}
			}
			a_front.immune.push_back({ a_id, 3600.0f });
		}

		[[nodiscard]] float Dilution(const Front& a_front, float a_distance)
		{
			const float maxR = std::max(a_front.maxRadius, 1.0f);
			const float d = std::clamp(a_distance, a_front.startRadius, maxR);
			switch (a_front.falloff) {
			case Falloff::kLinear:
				return std::clamp(1.0f - (d / maxR), 0.0f, 1.0f);
			case Falloff::kQuadratic: {
				const float t = std::clamp(1.0f - (d / maxR), 0.0f, 1.0f);
				return t * t;
			}
			default: {
				const float ref = std::max(a_front.startRadius, 1.0f);
				const float ratio = ref / std::max(d, ref);
				return ratio * ratio;
			}
			}
		}

		[[nodiscard]] bool InShape(const Front& a_front, const RE::NiPoint3& a_pos, float a_distance)
		{
			if (a_front.shape == Shape::kRing) {
				if (a_distance < a_front.ringInner) {
					return false;
				}
			}
			if (a_front.shape == Shape::kCone) {
				auto delta = a_pos - a_front.origin;
				if (delta.Unitize() <= 0.0001f) {
					return true;
				}
				return delta.Dot(a_front.dir) >= a_front.coneCos;
			}
			return true;
		}

		[[nodiscard]] std::uint32_t MaterialOf(const Front& a_front)
		{
			if (const auto id = FLP::Catalog::Lookup(a_front.material)) {
				return *id;
			}
			if (const auto last = Construct::LastMaterial()) {
				return last;
			}
			return 0;
		}

		[[nodiscard]] bool HostileTo(RE::Actor* a_victim, RE::Actor* a_caster)
		{
			if (!a_victim || !a_caster || a_victim == a_caster) {
				return false;
			}
			return a_victim->IsHostileToActor(a_caster);
		}

		void ApplyPayloads(RE::Actor* a_caster, const Front& a_front, RE::Actor* a_victim)
		{
			if (!a_caster || !HostileTo(a_victim, a_caster)) {
				return;
			}
			if (auto* spell = a_front.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_front.spell) :
					nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_front.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void LightningHop(RE::Actor* a_caster, const Front& a_front, RE::Actor* a_from, float a_damage)
		{
			if (!a_caster || !a_from || a_damage <= 1.0f) {
				return;
			}
			const auto& mat = a_front.material;
			const bool  voltaic =
				mat.find("plasma") != std::string::npos ||
				mat.find("copper") != std::string::npos ||
				mat.find("volt") != std::string::npos;
			if (!voltaic) {
				return;
			}
			const auto nearby = Targeting::HostilesInRange(a_caster, 700.0f);
			for (auto* hop : nearby) {
				if (!hop || hop == a_from || IsImmune(a_front, hop->GetFormID())) {
					continue;
				}
				Kinetics::ApplyDamage(hop, a_damage * 0.45f);
				ApplyPayloads(a_caster, a_front, hop);
				Kinetics::Track(hop, a_caster);
				break;
			}
		}

		void Paint(const Front& a_front, float a_energy)
		{
			auto radial = a_front.dir;
			if (radial.Unitize() <= 0.0f) {
				radial = { 0.0f, 0.0f, 1.0f };
			}
			const RE::NiPoint3 wind = radial * (a_front.speed * 0.35f);
			Liquid::Stir(a_front.origin, a_front.radius, wind, a_energy * 0.10f);
			SurfaceFlow::Stir(a_front.origin, a_front.radius, wind, a_energy * 0.10f);
			Host::Stir(a_front.origin, a_front.radius, wind, a_energy * 0.08f);
			const auto mat = MaterialOf(a_front);
			if (mat) {
				VisualFx::OverlayBurst(a_front.origin, mat, std::clamp(a_front.radius / 400.0f, 0.35f, 1.8f));
			}
		}

		void Finish(Front& a_front, RE::Actor*)
		{
			const auto& cfg = Config::Get();
			if (a_front.ringsLeft > 0) {
				Front next = a_front;
				next.immune.clear();
				next.radius = next.startRadius;
				--next.ringsLeft;
				next.energy *= 0.78f;
				g_pending.push_back(std::move(next));
			} else if (a_front.cascade && (a_front.generation + 1) < cfg.NovaMaxChain()) {
				Front child = a_front;
				child.immune.clear();
				child.generation = a_front.generation + 1;
				child.cascade = child.generation < cfg.NovaMaxChain();
				child.radius = child.startRadius;
				child.energy *= cfg.NovaCascadeDecay();
				child.ringsLeft = 0;
				g_pending.push_back(std::move(child));
			}
		}

		void Step(Front& a_front, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			const float was = a_front.radius;
			a_front.radius += a_front.speed * a_seconds;
			Paint(a_front, a_front.energy * 0.08f);

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_front.origin,
				a_front.radius,
				cfg.NovaHurtsCaster() ? nullptr : a_caster);

			for (auto* victim : nearby) {
				if (!victim || IsImmune(a_front, victim->GetFormID())) {
					continue;
				}
				const float distance = a_front.origin.GetDistance(victim->GetPosition());
				if (distance < was || distance > a_front.radius) {
					continue;
				}
				if (!InShape(a_front, victim->GetPosition(), distance)) {
					continue;
				}

				const bool  hostile = HostileTo(victim, a_caster);
				const float team = hostile ? 1.0f : cfg.NovaFriendlyDamage();
				if (team <= 0.0f) {
					MakeImmune(a_front, victim->GetFormID());
					continue;
				}

				const float dil = Dilution(a_front, distance);
				const float damage = std::min(
					a_front.energy * cfg.NovaDamageScale() * dil * team,
					cfg.NovaMaxDamage());
				if (damage > 0.0f) {
					Kinetics::ApplyDamage(victim, damage);
				}
				if (hostile) {
					ApplyPayloads(a_caster, a_front, victim);
					LightningHop(a_caster, a_front, victim, damage);
				}

				const float shove = std::clamp(
					(cfg.NovaImpulseForce() / 80.0f) * dil * (hostile ? 1.0f : cfg.NovaFriendlyImpulse()),
					0.4f,
					24.0f);
				(void)Motion::Shove(a_caster, victim, shove);
				Kinetics::Track(victim, a_caster);
				MakeImmune(a_front, victim->GetFormID());

				if (cfg.Verbose()) {
					REX::DEBUG(
						"[Nova] r={:.0f} '{}' dmg {:.1f} ({:.0f}%).",
						distance,
						victim->GetDisplayFullName(),
						damage,
						dil * 100.0f);
				}
			}
		}

		bool SpawnFront(Front a_front)
		{
			const auto& cfg = Config::Get();
			if (g_fronts.size() + g_pending.size() >= cfg.NovaMaxLive()) {
				return false;
			}
			g_fronts.push_back(std::move(a_front));
			return true;
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_fallback)
		{
			if (!a_caster) {
				return a_fallback;
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			RE::NiPoint3 dir{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			if (dir.Unitize() <= 0.0001f) {
				return a_fallback;
			}
			return dir;
		}
	}

	void Init() {}

	void Clear()
	{
		g_fronts.clear();
		g_pending.clear();
	}

	std::size_t Count()
	{
		return g_fronts.size();
	}

	float ExtraInstabilityFor(const Grid::CompiledSpell& a_spell)
	{
		const auto& cfg = Config::Get();
		if (!cfg.NovaEnabled()) {
			return 0.0f;
		}
		for (const auto& branch : a_spell.branches) {
			if (branch.triggerIndex < 0) {
				continue;
			}
			const auto i = static_cast<std::size_t>(branch.triggerIndex);
			if (i < cfg.Triggers().size() && cfg.Triggers()[i].nova) {
				return cfg.NovaInstability();
			}
		}
		return 0.0f;
	}

	bool Detonate(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_aim,
		const Grid::Branch& a_branch,
		float               a_energy,
		std::uint32_t       a_generation)
	{
		if (!a_caster) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.NovaEnabled()) {
			return false;
		}
		if (a_generation >= cfg.NovaMaxChain()) {
			return false;
		}

		const float pool = a_energy > 0.0f ? a_energy : std::max(a_branch.cost, 12.0f);
		const float energy = pool * std::max(0.15f, static_cast<float>(std::max<std::uint32_t>(1, a_branch.projectiles)));

		Front front;
		front.caster = a_caster->GetFormID();
		front.material = a_branch.material;
		front.origin = a_origin;
		front.dir = a_aim;
		if (front.dir.Unitize() <= 0.0001f) {
			front.dir = AimFrom(a_caster, { 0.0f, 0.0f, 1.0f });
		}
		front.energy = energy;
		front.shape = ParseShape(cfg.NovaShape());
		front.falloff = ParseFalloff(cfg.NovaFalloff());
		front.generation = a_generation;
		front.speed = PlanetContext::Range(cfg.NovaSpeed());
		front.maxRadius = PlanetContext::Radius(cfg.NovaRadius());
		front.startRadius = std::min(PlanetContext::Radius(cfg.NovaStartRadius()), front.maxRadius * 0.45f);
		if (front.shape == Shape::kRing) {
			front.ringInner = front.maxRadius * std::clamp(cfg.NovaRingInner(), 0.15f, 0.85f);
			front.startRadius = front.ringInner;
		}
		front.radius = front.startRadius;
		front.coneCos = std::cos(cfg.NovaConeAngle() * 0.017453292f * 0.5f);
		front.cascade = front.shape == Shape::kCascade;
		if (front.shape == Shape::kPulse) {
			front.ringsLeft = std::max<std::uint32_t>(1, cfg.NovaPulseRings()) - 1;
		}

		if (!a_branch.spells.empty() && a_branch.spells.front()) {
			front.spell = a_branch.spells.front()->GetFormID();
			for (std::size_t i = 1; i < a_branch.spells.size(); ++i) {
				if (a_branch.spells[i]) {
					front.payloads.push_back(a_branch.spells[i]->GetFormID());
				}
			}
		}

		if (!SpawnFront(front)) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Nova] refused; {} live.", g_fronts.size());
			}
			return false;
		}

		Construct::Wound(cfg.NovaInstability() * std::min(energy, 400.0f) * 0.02f);
		Paint(front, energy);
		if (const auto mat = MaterialOf(front)) {
			VisualFx::OverlayBurst(front.origin, mat, 1.15f);
		}
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Nova] detonate E {:.0f} r {:.0f} gen {} shape {}.",
				energy,
				front.maxRadius,
				a_generation,
				cfg.NovaShape());
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		if (!g_pending.empty()) {
			for (auto& pending : g_pending) {
				if (g_fronts.size() >= Config::Get().NovaMaxLive()) {
					break;
				}
				g_fronts.push_back(std::move(pending));
			}
			g_pending.clear();
		}

		for (auto it = g_fronts.begin(); it != g_fronts.end();) {
			auto* caster = it->caster ? RE::TESForm::LookupByID<RE::Actor>(it->caster) : nullptr;
			if (!caster) {
				it = g_fronts.erase(it);
				continue;
			}
			Step(*it, caster, a_seconds);
			if (it->radius >= it->maxRadius) {
				Finish(*it, caster);
				it = g_fronts.erase(it);
				continue;
			}
			++it;
		}
	}
}
