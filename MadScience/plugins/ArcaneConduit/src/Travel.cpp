#include "Travel.h"

#include "Config.h"
#include "Essence.h"
#include "Targeting.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include <algorithm>
#include <cmath>

namespace ARC::Travel
{
	namespace
	{
		constexpr float kTwoPi = 6.2831853f;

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
				a_outU = { 1.0f, 0.0f, 0.0f };
			}
			a_outV = Cross(dir, a_outU);
			if (a_outV.Unitize() <= 0.0f) {
				a_outV = { 0.0f, 1.0f, 0.0f };
			}
		}

		[[nodiscard]] bool SpellHas(RE::SpellItem* a_spell, const char* a_keyword)
		{
			return a_spell && a_keyword && a_spell->HasKeywordString(a_keyword);
		}

		template <class ScanPayloads>
		[[nodiscard]] bool Scan(
			RE::SpellItem* a_spell,
			const char*    a_keyword,
			ScanPayloads&& a_payloads)
		{
			if (SpellHas(a_spell, a_keyword)) {
				return true;
			}
			return a_payloads();
		}
	}

	bool HasKeyword(
		RE::SpellItem*                     a_spell,
		const std::vector<RE::SpellItem*>* a_payloads,
		const char*                        a_keyword)
	{
		return Scan(a_spell, a_keyword, [&]() {
			if (!a_payloads) {
				return false;
			}
			for (auto* payload : *a_payloads) {
				if (SpellHas(payload, a_keyword)) {
					return true;
				}
			}
			return false;
		});
	}

	bool HasKeyword(
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloadIds,
		const char*                       a_keyword)
	{
		return Scan(a_spell, a_keyword, [&]() {
			for (const auto id : a_payloadIds) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					if (SpellHas(payload, a_keyword)) {
						return true;
					}
				}
			}
			return false;
		});
	}

	Motion ReadMotion(
		RE::SpellItem*                     a_spell,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		Motion m;
		m.spiral = HasKeyword(a_spell, a_payloads, Targeting::kSpiralKeyword);
		m.homing = HasKeyword(a_spell, a_payloads, Targeting::kHomingKeyword);
		m.orbit = HasKeyword(a_spell, a_payloads, Targeting::kOrbitKeyword);
		m.spirally = HasKeyword(a_spell, a_payloads, Targeting::kSpirallyKeyword);
		return m;
	}

	Motion ReadMotion(
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloadIds)
	{
		Motion m;
		m.spiral = HasKeyword(a_spell, a_payloadIds, Targeting::kSpiralKeyword);
		m.homing = HasKeyword(a_spell, a_payloadIds, Targeting::kHomingKeyword);
		m.orbit = HasKeyword(a_spell, a_payloadIds, Targeting::kOrbitKeyword);
		m.spirally = HasKeyword(a_spell, a_payloadIds, Targeting::kSpirallyKeyword);
		return m;
	}

	Contact ReadContact(
		RE::SpellItem*                     a_spell,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		Contact c;
		c.pierce = HasKeyword(a_spell, a_payloads, Targeting::kPierceKeyword);
		c.bounce = HasKeyword(a_spell, a_payloads, Targeting::kBounceKeyword);
		c.cluster = HasKeyword(a_spell, a_payloads, Targeting::kClusterKeyword);
		return c;
	}

	Contact ReadContact(
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloadIds)
	{
		Contact c;
		c.pierce = HasKeyword(a_spell, a_payloadIds, Targeting::kPierceKeyword);
		c.bounce = HasKeyword(a_spell, a_payloadIds, Targeting::kBounceKeyword);
		c.cluster = HasKeyword(a_spell, a_payloadIds, Targeting::kClusterKeyword);
		return c;
	}

	float ChargeMul(float a_arcane, float a_mass)
	{
		const float fuel = std::clamp(
			a_arcane / std::max(12.0f, a_mass * 0.25f),
			0.0f,
			1.5f);
		return 0.35f + 0.65f * std::min(fuel, 1.0f);
	}

	bool Steer(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		RE::NiPoint3&       a_dir,
		float               a_dt,
		float               a_turnRate,
		float               a_range,
		float               a_aimHeight,
		float               a_chargeMul,
		float*              a_arcane)
	{
		if (!a_caster || a_dt <= 0.0f || a_turnRate <= 0.0f) {
			return false;
		}

		RE::Actor* target = Targeting::CombatTarget(a_caster);
		if (!target) {
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_pos,
				a_range,
				a_caster);
			for (auto* candidate : nearby) {
				if (candidate && candidate->IsHostileToActor(a_caster)) {
					target = candidate;
					break;
				}
			}
		}
		if (!target) {
			return false;
		}

		auto aim = target->GetPosition();
		aim.z += a_aimHeight * 0.5f;
		auto wanted = aim - a_pos;
		if (wanted.Unitize() <= 0.0f) {
			return false;
		}

		const float step = std::clamp(
			a_turnRate * a_dt * std::max(0.20f, a_chargeMul),
			0.0f,
			1.0f);
		auto blended = a_dir + ((wanted - a_dir) * step);
		if (blended.Unitize() <= 0.0f) {
			return false;
		}
		a_dir = blended;

		const float tax = a_turnRate * a_dt * 0.04f;
		if (tax > 0.0f) {
			if (a_arcane && *a_arcane >= tax) {
				*a_arcane -= tax;
			} else if (a_caster) {
				(void)Essence::Spend(a_caster, tax);
			}
		}
		return true;
	}

	void Spin(
		RE::NiPoint3&    a_dir,
		Spirally::Helix& a_helix,
		float            a_dt,
		float            a_rate,
		float            a_radius,
		float            a_chargeMul,
		float*           a_arcane,
		bool             a_wild)
	{
		if (a_dt <= 0.0f || a_rate <= 0.0f || a_radius <= 0.0f) {
			return;
		}
		if (!a_helix.live) {
			a_helix.live = true;
			a_helix.radius0 = a_radius;
			BuildFrame(a_dir, a_helix.axisU, a_helix.axisV);
		}

		float rps = a_rate;
		if (a_wild) {
			rps *= 0.72f + 0.56f * (0.5f + 0.5f * std::sin(a_helix.age * 7.3f));
		}
		rps *= std::max(0.20f, a_chargeMul);

		a_helix.phase += rps * kTwoPi * a_dt;
		a_helix.age += a_dt;
		BuildFrame(a_dir, a_helix.axisU, a_helix.axisV);

		const auto lateral =
			(a_helix.axisU * std::cos(a_helix.phase)) +
			(a_helix.axisV * std::sin(a_helix.phase));
		const float omega = rps * kTwoPi;
		const float accel = omega * omega * a_radius;
		auto bent = a_dir + (lateral * (accel * a_dt / 400.0f));
		if (bent.Unitize() > 0.0f) {
			a_dir = bent;
		}

		const float tax = rps * a_dt * 0.05f;
		if (tax > 0.0f && a_arcane) {
			if (*a_arcane >= tax) {
				*a_arcane -= tax;
			}
		}
	}

	void Orbit(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		RE::NiPoint3&       a_dir,
		float               a_speed,
		float               a_dt,
		float               a_radius,
		float               a_rate,
		float               a_aimHeight,
		float               a_chargeMul)
	{
		if (!a_caster || a_dt <= 0.0f || a_radius <= 1.0f) {
			return;
		}
		auto anchor = a_caster->GetPosition();
		anchor.z += a_aimHeight;
		auto radial = a_pos - anchor;
		const float dist = radial.Unitize();
		if (dist <= 0.0f) {
			return;
		}

		const RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
		auto tan = Cross(up, radial);
		if (tan.Unitize() <= 0.0f) {
			tan = Cross(a_dir, radial);
			if (tan.Unitize() <= 0.0f) {
				return;
			}
		}

		const float err = dist - a_radius;
		const float spring = 4.8f * std::max(0.20f, a_chargeMul);
		const float drive = std::max(a_rate * a_radius, a_speed) * std::max(0.20f, a_chargeMul);
		auto wanted = (tan * drive) + (radial * (-err * spring));
		if (wanted.Unitize() <= 0.0f) {
			return;
		}

		const float step = std::clamp(3.4f * a_dt * std::max(0.20f, a_chargeMul), 0.0f, 1.0f);
		auto blended = a_dir + ((wanted - a_dir) * step);
		if (blended.Unitize() > 0.0f) {
			a_dir = blended;
		}
	}

	void Step(
		RE::NiPoint3&       a_pos,
		const RE::NiPoint3& a_dir,
		float               a_speed,
		float               a_dt)
	{
		a_pos = a_pos + (a_dir * (a_speed * a_dt));
	}

	void Overlay(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		RE::NiPoint3&       a_dir,
		float               a_dt,
		float               a_mass,
		float               a_aimHeight,
		float*              a_arcane,
		Spirally::Helix&    a_helix,
		bool                a_wild,
		bool                a_alreadySeeking,
		const Motion&       a_motion)
	{
		if (a_dt <= 0.0f) {
			return;
		}
		const auto& cfg = Config::Get();
		const float fuel = ChargeMul(a_arcane ? *a_arcane : 0.0f, a_mass);
		if (a_motion.homing && !a_alreadySeeking) {
			(void)Steer(
				a_caster,
				a_pos,
				a_dir,
				a_dt,
				cfg.FlightHomingTurnRate(),
				cfg.FlightHomingRange(),
				a_aimHeight,
				fuel,
				a_arcane);
		}
		if (a_motion.spiral && !a_motion.spirally) {
			Spin(
				a_dir,
				a_helix,
				a_dt,
				cfg.FlightSpiralRate(),
				cfg.FlightSpiralRadius(),
				fuel,
				a_arcane,
				a_wild);
		}
	}
}
