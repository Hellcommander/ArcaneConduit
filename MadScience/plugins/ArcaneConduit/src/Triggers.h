#pragma once

#include "RE/N/NiPoint.h"

namespace ARC::Triggers
{
	// Native detection for every trigger kind that used to wait on Papyrus.
	//
	// Trigger runes chain a second cast. If that chain waits on a quest timer
	// or OnHit, the spellgun feels late. Impact, kill and damaged are raised
	// from the SFSE frame tick and from the delivery modules that actually
	// landed the hit. The trigger pull itself is the Conduit's ammo dropping
	// while the weapon is equipped -- also native, so Cast() is not gated on
	// OnPlayerFireWeapon.

	void Install();

	// Marks the start of a graphics frame so impact reports coalesce: a bloom
	// that catches eight bodies is one OnImpact, not eight chained casts.
	void BeginFrame();

	void Update(float a_seconds);

	void ReportImpact();

	// Last body/ground strike any delivery reported. Impact-kind hanging
	// branches spawn here (Shard Burst, Frostbind, Cluster Seed, OnImpact)
	// instead of back at the caster.
	void RememberHit(const RE::NiPoint3& a_pos);
	[[nodiscard]] bool LastHit(RE::NiPoint3& a_out);

	// Peak yank speed (u/s) applied this frame. Tether and chain report
	// after Kinetics::Solve; Spells::Update compares pending thresholds.
	void SampleTension(float a_speed);
	[[nodiscard]] float PeakTension();

	// Peak measured speed (u/s) of a tracked body this frame.
	void SampleSpeed(float a_speed);
	[[nodiscard]] float PeakSpeed();

	// Peak held mass this frame (actor-mass units). Telekinesis reports.
	void SampleMass(float a_mass);
	[[nodiscard]] float PeakMass();

	// Peak TK-field potential this frame (friendlier units than raw 1/2mv^2).
	void SamplePotential(float a_energy);
	[[nodiscard]] float PeakPotential();

	// DEST construct snapped. Coalesced per frame like ReportImpact.
	void ReportBroken();

	// True when the Conduit spent a charge this graphics frame.
	[[nodiscard]] bool GunFiredThisFrame();

	void Clear();
}
