#include "WarpStrike.h"

#include "Audio.h"
#include "Config.h"
#include "Targeting.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>

namespace ARC::WarpStrike
{
	namespace
	{
		bool     g_armed{ false };
		DrainFn  g_drain{ nullptr };

		[[nodiscard]] bool Finite(const RE::NiPoint3& a_p)
		{
			return std::isfinite(a_p.x) && std::isfinite(a_p.y) && std::isfinite(a_p.z);
		}

		[[nodiscard]] float BoundRadius(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return 80.0f;
			}
			const auto base = a_ref->GetBaseObject();
			if (!base) {
				return 80.0f;
			}
			const auto d = base->boundMax - base->boundMin;
			const float r = 0.5f * std::sqrt((d.x * d.x) + (d.y * d.y) + (d.z * d.z));
			return (std::clamp)(r, 40.0f, 2000.0f);
		}

		[[nodiscard]] bool ValidExit(
			const RE::NiPoint3& a_exit,
			RE::Actor*            a_caster,
			RE::TESObjectREFR*    a_target,
			float                 a_clearance)
		{
			if (!Finite(a_exit)) {
				return false;
			}
			if (a_caster) {
				if (a_exit.GetDistance(a_caster->GetPosition()) < 80.0f) {
					return false;
				}
			}
			if (a_target) {
				const float need = BoundRadius(a_target) * 0.45f + a_clearance * 0.35f;
				if (a_exit.GetDistance(a_target->GetPosition()) < need) {
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] RE::TESObjectREFR* PreferShip(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			if (auto* actor = a_ref->As<RE::Actor>()) {
				if (auto* ship = actor->GetSpaceship()) {
					return ship;
				}
			}
			return a_ref;
		}
	}

	void Arm(bool a_on)
	{
		g_armed = a_on;
	}

	bool Armed()
	{
		return g_armed && Config::Get().WarpStrikeEnabled();
	}

	void Clear()
	{
		g_armed = false;
	}

	void SetDrain(DrainFn a_fn)
	{
		g_drain = a_fn;
	}

	RE::TESObjectREFR* OwnerOf(RE::Actor* a_caster)
	{
		if (!a_caster) {
			return nullptr;
		}
		if (auto* ship = a_caster->GetSpaceship()) {
			return ship;
		}
		return a_caster;
	}

	Outcome Evaluate(
		RE::Actor*          a_caster,
		RE::TESObjectREFR*  a_target,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_vel,
		float                a_travelled,
		bool                a_wrapped)
	{
		Outcome out{};
		if (a_wrapped || !Config::Get().WarpStrikeEnabled()) {
			return out;
		}

		const auto& cfg = Config::Get();
		const float trigger = cfg.WarpStrikeTrigger();
		const float maxTravel = cfg.WarpStrikeMaxTravel();
		if (a_travelled < trigger && a_travelled < maxTravel) {
			return out;
		}

		auto dir = a_vel;
		float speed = dir.Unitize();
		if (speed <= 1.0f) {
			dir = { 0.0f, 1.0f, 0.0f };
		}

		auto* prey = PreferShip(a_target);
		if (!prey && a_caster) {
			if (auto* combat = Targeting::CombatTarget(a_caster)) {
				prey = PreferShip(combat);
			}
		}

		const float clearance = cfg.WarpStrikeClearance();
		if (prey) {
			const auto center = prey->GetPosition();
			const float radius = BoundRadius(prey);
			out.exit = center + (dir * (radius + clearance));
			auto back = center - out.exit;
			if (back.Unitize() <= 0.0f) {
				back = dir * -1.0f;
			}
			out.dir = back;
		} else {
			out.exit = a_pos + (dir * cfg.WarpStrikeForward());
			out.dir = dir;
		}

		if (!ValidExit(out.exit, a_caster, prey, clearance)) {
			out.kind = Kind::Detonate;
			out.exit = a_pos;
			out.dir = dir;
			return out;
		}

		out.kind = Kind::Wrapped;
		return out;
	}

	void Commit(
		RE::TESObjectREFR*  a_owner,
		const RE::NiPoint3& a_from,
		const RE::NiPoint3& a_to)
	{
		VisualFx::OverlayBurst(a_from, 0, 0.55f);
		VisualFx::OverlayBurst(a_to, 0, 0.70f);
		Audio::Play("portal_snap", a_from, false);
		Audio::Play("portal_open", a_to, false);
		if (g_drain && a_owner) {
			g_drain(a_owner);
		}
		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[WarpStrike] wrap ({:.0f},{:.0f},{:.0f}) -> ({:.0f},{:.0f},{:.0f})",
				a_from.x,
				a_from.y,
				a_from.z,
				a_to.x,
				a_to.y,
				a_to.z);
		}
	}
}
