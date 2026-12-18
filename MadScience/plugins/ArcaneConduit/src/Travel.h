#pragma once

#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"

#include "Spirally.h"

#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Travel
{
	// Echoes of Mystralia: modifiers reshape the shot above them; they do
	// not replace its path. Homing, spiral, and orbit are charged steering /
	// rotation *forces* on one point-mass. Spirally is a helix around the
	// centerline (Spirally::Tick owns pos). Pierce, bounce, and cluster are
	// independent contact flags. Dual-cast hangs a second Flight keyword as
	// a payload instead of grafting over the live delivery.

	struct Motion
	{
		bool spiral{ false };
		bool homing{ false };
		bool orbit{ false };
		bool spirally{ false };
	};

	struct Contact
	{
		bool pierce{ false };
		bool bounce{ false };
		bool cluster{ false };

		[[nodiscard]] bool Shatter() const noexcept
		{
			return bounce && cluster;
		}
	};

	[[nodiscard]] bool HasKeyword(
		RE::SpellItem*                     a_spell,
		const std::vector<RE::SpellItem*>* a_payloads,
		const char*                        a_keyword);

	[[nodiscard]] bool HasKeyword(
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloadIds,
		const char*                       a_keyword);

	[[nodiscard]] Motion ReadMotion(
		RE::SpellItem*                     a_spell,
		const std::vector<RE::SpellItem*>* a_payloads);

	[[nodiscard]] Motion ReadMotion(
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloadIds);

	[[nodiscard]] Contact ReadContact(
		RE::SpellItem*                     a_spell,
		const std::vector<RE::SpellItem*>* a_payloads);

	[[nodiscard]] Contact ReadContact(
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloadIds);

	// Leftover arcane charges the forces. Spent rounds still steer, weakly.
	[[nodiscard]] float ChargeMul(float a_arcane, float a_mass);

	// Turn a_dir toward a hostile. Perpendicular to velocity in spirit: speed
	// is not raised. Tax comes out of a_arcane first.
	bool Steer(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		RE::NiPoint3&       a_dir,
		float               a_dt,
		float               a_turnRate,
		float               a_range,
		float               a_aimHeight,
		float               a_chargeMul,
		float*              a_arcane);

	// Rotation force around the current heading. Phase lives on a_helix.
	// Does not snap position and does not step; caller integrates after all
	// forces have bent a_dir.
	void Spin(
		RE::NiPoint3&    a_dir,
		Spirally::Helix& a_helix,
		float            a_dt,
		float            a_rate,
		float            a_radius,
		float            a_chargeMul,
		float*           a_arcane,
		bool             a_wild);

	// Spring toward the caster's orbit radius plus a tangential drive.
	// Homing / spin applied in the same tick still stack on a_dir.
	void Orbit(
		RE::Actor*    a_caster,
		const RE::NiPoint3& a_pos,
		RE::NiPoint3& a_dir,
		float         a_speed,
		float         a_dt,
		float         a_radius,
		float         a_rate,
		float         a_aimHeight,
		float         a_chargeMul);

	void Step(
		RE::NiPoint3&       a_pos,
		const RE::NiPoint3& a_dir,
		float               a_speed,
		float               a_dt);

	// Hung Flight keywords on a non-Flight delivery. Homing steers unless
	// Seeking already did. Spiral spins unless Spirally::Tick owns the step.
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
		const Motion&       a_motion);
}
