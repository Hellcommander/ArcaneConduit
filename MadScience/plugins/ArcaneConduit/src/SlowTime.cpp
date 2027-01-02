#include "SlowTime.h"
#include "FieldImpact.h"
#include "SpellForms.h"
#include "SpellCraft.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Motion.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCamera.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::SlowTime
{
	namespace
	{
		struct Bubble
		{
			bool anchored{};
			RE::NiPoint3 center{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			float radius{ 0.0f };
			float scale{ 1.0f };
			float remaining{ 0.0f };
			float life0{ 0.0f };
			float energy{ 0.0f };
			float sinceTick{ 0.0f };
			std::uint32_t stack{ 1 };
		};

		Bubble g_bubble;
		bool   g_live{ false };
		std::unordered_map<RE::TESFormID, RE::NiPoint3> g_last;

		[[nodiscard]] bool IronSights()
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) {
				return false;
			}
			return camera->QCameraEquals(RE::CameraState::kIronSights);
		}

		[[nodiscard]] float Leftover()
		{
			if (!g_live) {
				return 0.0f;
			}
			return g_bubble.energy * std::max(g_bubble.remaining, 0.0f);
		}

		void Dump(RE::Actor* a_caster)
		{
			if (!g_live) {
				return;
			}
			const auto leftover = Leftover();
			const auto pos = a_caster ? a_caster->GetPosition() : RE::NiPoint3{};
			if (!g_bubble.anchored) Construct::Dump(a_caster, pos, 0.0f, leftover);
			g_live = false;
			g_bubble = {};
			g_last.clear();
		}

		// Walk displacement of hostiles, scaled. Motion-carried bodies are
		// already stepped on dilated dt, so correcting them again would
		// double-slow a shove. The player is never SetPosition'd -- that
		// fights the camera.
		void DilateWalk(RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const auto  hostiles = g_bubble.anchored ?
				Targeting::HostilesNearPoint(a_caster, g_bubble.center, g_bubble.radius) :
				Targeting::HostilesInRange(a_caster, g_bubble.radius);
			std::unordered_set<RE::TESFormID> seen;
			seen.reserve(hostiles.size());

			for (auto* victim : hostiles) {
				if (!victim || victim->IsDead() || victim->IsPlayerRef()) {
					continue;
				}
				const auto id = victim->GetFormID();
				seen.insert(id);
				if (Motion::Carrying(id)) {
					g_last.erase(id);
					continue;
				}

				const auto now = victim->GetPosition();
				auto       it = g_last.find(id);
				if (it == g_last.end()) {
					g_last.emplace(id, now);
					continue;
				}

				const auto  delta = now - it->second;
				const float moved = delta.Length();
				if (moved > cfg.ImpactTeleportDistance()) {
					it->second = now;
					continue;
				}
				if (moved < (g_bubble.anchored ? FromLegacyUnits(.5f) : .5f)) {
					it->second = now;
					continue;
				}

				const auto kept = it->second + (delta * g_bubble.scale);
				victim->SetPosition(kept, true);
				it->second = kept;
			}

			for (auto it = g_last.begin(); it != g_last.end();) {
				if (seen.contains(it->first)) {
					++it;
				} else {
					it = g_last.erase(it);
				}
			}
		}

		void TickPayloads(RE::Actor* a_caster)
		{
			const auto hostiles = g_bubble.anchored ?
				Targeting::HostilesNearPoint(a_caster, g_bubble.center, g_bubble.radius) :
				Targeting::HostilesInRange(a_caster, g_bubble.radius);
			if (hostiles.empty()) {
				return;
			}

			Triggers::ReportImpact();

			auto* spell = g_bubble.spell ?
				RE::TESForm::LookupByID<RE::SpellItem>(g_bubble.spell) :
				nullptr;

			for (auto* victim : hostiles) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (spell) {
					(void)VmBridge::CastSpell(a_caster, spell, victim);
				}
				for (const auto id : g_bubble.payloads) {
					if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
						(void)VmBridge::CastSpell(a_caster, payload, victim);
					}
				}
			}
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		const FieldDelivery::Impact* impact)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		if (!cfg.SlowTimeEnabled()) {
			return false;
		}

		if (g_live) {
			auto* previous = g_bubble.caster ?
				RE::TESForm::LookupByID<RE::Actor>(g_bubble.caster) :
				nullptr;
			Dump(previous);
		}

		const float emitters = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
		const float widen = std::sqrt(emitters);
		g_bubble.caster = a_caster->GetFormID();
		g_bubble.anchored = impact != nullptr;
		if (impact) g_bubble.center = impact->point;
		g_bubble.spell = impact ? 0u : a_spell->GetFormID();
		g_bubble.stack = std::max<std::uint32_t>(1, a_projectiles);
		const auto tuning = impact ? impact->traits.tuning : SpellForms::TuningFor(a_spell, 'T');
		g_bubble.radius = (impact ? FromLegacyUnits(cfg.SlowTimeRadius()) : cfg.SlowTimeRadius()) * widen * tuning.extent;
		g_bubble.scale = std::max(
			cfg.SlowTimeMinScale(),
			std::pow(cfg.SlowTimeScale(), widen));
		g_bubble.energy = cfg.SlowTimePower() * emitters;
		g_bubble.remaining = cfg.SlowTimeDuration() * tuning.secondary;
		g_bubble.life0 = g_bubble.remaining;
		g_bubble.sinceTick = 0.0f;
		g_bubble.payloads.clear();
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					g_bubble.payloads.push_back(payload->GetFormID());
				}
			}
		}
		g_live = true;
		g_last.clear();

		TickPayloads(a_caster);
		if (!impact) Construct::Spawn(a_caster, g_bubble.life0);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[SlowTime] bubble up: r={:.0f} scale={:.2f} {:.1f}s x{} emitter(s).",
				g_bubble.radius,
				g_bubble.scale,
				g_bubble.remaining,
				g_bubble.stack);
		}
		return true;
	}

	float ScaleAt(const RE::NiPoint3& a_pos)
	{
		if (!g_live) {
			return 1.0f;
		}
		auto* caster = g_bubble.caster ?
			RE::TESForm::LookupByID<RE::Actor>(g_bubble.caster) :
			nullptr;
		if (!caster) {
			return 1.0f;
		}
		if (a_pos.GetDistance(g_bubble.anchored ? g_bubble.center : caster->GetPosition()) > g_bubble.radius) {
			return 1.0f;
		}
		return g_bubble.scale;
	}

	void Update(float a_seconds)
	{
		if (!g_live || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		auto*       caster = g_bubble.caster ?
			RE::TESForm::LookupByID<RE::Actor>(g_bubble.caster) :
			nullptr;
		if (!caster) {
			g_live = false;
			g_bubble = {};
			g_last.clear();
			return;
		}

		const float tax = cfg.SlowTimeEssencePerSecond() * a_seconds;
		if (tax > 0.0f && !Essence::Spend(caster, tax)) {
			if (cfg.Verbose()) {
				REX::DEBUG("[SlowTime] starved; collapsing.");
			}
			if (!g_bubble.anchored) Construct::Wound(cfg.ConstructTriggerStress());
			g_live = false;
			g_bubble = {};
			g_last.clear();
			return;
		}

		const bool holding = !g_bubble.anchored && cfg.SlowTimeHoldOnIronSights() && IronSights() && caster->IsPlayerRef();
		if (holding) {
			const float holdTax = cfg.SlowTimeHoldEssencePerSecond() * a_seconds;
			if (holdTax > 0.0f && !Essence::Spend(caster, holdTax)) {
				Dump(caster);
				return;
			}
		} else {
			g_bubble.remaining -= a_seconds;
			if (g_bubble.remaining <= 0.0f) {
				Dump(caster);
				return;
			}
		}

		DilateWalk(caster);

		g_bubble.sinceTick += a_seconds;
		const float interval = std::max(0.05f, cfg.SlowTimeTickInterval());
		if (g_bubble.sinceTick >= interval) {
			TickPayloads(caster);
			g_bubble.sinceTick = 0.0f;
		}
	}

	std::size_t Count()
	{
		return g_live ? 1 : 0;
	}

	void Clear()
	{
		g_live = false;
		g_bubble = {};
		g_last.clear();
	}

	void Collapse()
	{
		auto* caster = g_bubble.caster ? RE::TESForm::LookupByID<RE::Actor>(g_bubble.caster) : nullptr;
		Dump(caster);
	}
}
