#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace ARC::SurfaceRide
{
	// "Surface Ride" modifier rune (user design, 2026-12-15): the cast energy
	// drops to the surface where it is aimed and travels *along* surfaces --
	// floor, ramps, walls -- instead of flying. Any base spell can ride: its
	// own spell (and the branch's other payloads) lands on each hostile the
	// rider reaches, so element, look and audio stay the base spell's.
	//
	// The rider is a point on the surface with a normal and a heading. Each
	// tick it steps along the heading projected onto the surface plane,
	//   t = normalize(v - (v.n) n),
	// and re-finds the surface with short world rays, in this order:
	//   forward ray hits      -> concave corner: climb onto it (walls up to
	//                            fClimbDeg from flat; overhangs turn it back)
	//   ray down (-n) hits    -> stays on this surface
	//   wrap ray hits         -> convex edge (top of a wall, lip of a step):
	//                            rolls over onto the next face
	//   nothing               -> a gap: leaps (ballistic, costs fLeapCost
	//                            metres of budget) or, out of budget, ends.
	//
	// Budget is metres of travel: fRange x cast charge; climbing a steep face
	// costs fClimbCost per metre, each hit fHitCost. A hostile within fSeek
	// bends the heading toward it (steer on the surface plane). Extra
	// projectiles fan out as separate riders (range / sqrt n each). Each body
	// is hit at most once per fHitCooldown per rider.
	// Non-hostile bodies in the path (the caster's friends) take the same
	// spells as a weaker runtime copy, x fFriendlyScale=0.25; when no copy
	// can be made they take nothing rather than full damage.
	//
	// ArcaneConduit.ini [SurfaceRide] (optional): fSpeed=8, fRange=25,
	// fCastReach=40, fClimbDeg=95, fClimbCost=1.5, fLeapCost=4, fLeapUp=3.5,
	// fHitRadius=1.0, fHitCooldown=1.0, fHitCost=2, fSeek=6, fSteer=2.5,
	// fFan=14, uMaxPerCaster=6.
	//
	// Trail: every fTrailEvery=2 m the rider drops a weak copy (x fTrailScale=0.3
	// radius and life, SpellForms::HazardVariant) of the base spell's own
	// hazard, at most uTrailMax=10 per rider, none while leaping.
	// sTrailHazard names one for forms without a hazard (default none).

	// "Spike Wave" rune (user design, 2026-12-15): a Surface Ride rider that
	// does not hit by contact. When a hostile is within fSpikeDetect=3.5 m
	// ahead (fSpikeCone=35 deg half angle; anything standing on the wave
	// counts), a spike rises under its feet: the sSpikeHazard HAZD
	// (Arc_Hazd_FluxDruidStoneSpikes, x fSpikeScale=0.6) is placed there, the
	// base spell + payloads land on it, and it is shoved up fSpikeLift=4 m/s.
	// One spike per rider per fSpikeCooldown=0.6 s; the same body again after
	// fSpikeTargetCooldown=1.2 s. Friendlies are never spiked.
	inline constexpr const char* kRuneName = "Surface Ride";
	inline constexpr const char* kSpikeRuneName = "Spike Wave";

	// "Ember Torrent" rune (user design, 2026-12-15): the base spell flies as
	// itself (its own projectile and look). Where it lands on a body, or where
	// it was aimed once fTorrentFlight=30 m/s says it got there, it splits into
	// uTorrentWalls=4 riders fanned across fTorrentSpread=120 deg that share ONE
	// pool of fTorrentPool=40 m x cast charge. Each wall pays travel, climbs,
	// hits and leaps from that pool; a wall leaps to reach a hostile standing
	// fTorrentJump=1.5 m or more above it. When the pool is spent every wall
	// bursts where it stands (base spell on hostiles within fTorrentBurst=2.5 m).
	inline constexpr const char* kTorrentRuneName = "Ember Torrent";

	// "Living Vines" rune (user design, 2026-12-15): uVineCount=3 vines (or one
	// per projectile, more) sprout where the cast is aimed and grow along the
	// ground at fVineSpeed=3 m/s for up to fVineLength=12 m x cast charge,
	// seeking hostiles within fVineSeek=12 m. Each leaves a trail of the
	// sVineTrail HAZD (Arc_Hazd_FluxDruidGraspingVines x0.35, every 1 m). A
	// vine that touches a hostile latches: the base spell lands once, the
	// sVineLatch HAZD (EntanglingVines x0.5) rises at its feet, and for
	// fVineRoot=2.5 s x charge the body is pulled back to the anchor (up to
	// fVineHold=6 m/s) while a fVineDotScale=0.3 copy of the spell ticks every
	// fVineDotEvery=1 s. Two vines of one cast holding two bodies drag them
	// together (fVineTether=3 m/s). A hold that ends, a vine that runs out or
	// reaches an edge leaves a briar: sVineBloom (ThornWall x0.6).
	inline constexpr const char* kVinesRuneName = "Living Vines";

	// Spells.cpp, before the normal cast of a branch carrying the rune.
	void ArmTorrent(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		const std::vector<RE::SpellItem*>* a_payloads,
		const std::string&                 a_material,
		float                              a_power);

	// VmBridge::CastSpell: a spell landed on a_target (splits an armed torrent there).
	void OnApply(RE::Actor* a_caster, const RE::SpellItem* a_spell, RE::TESObjectREFR* a_target);

	void Init();

	// Spells.cpp: the branch carries the rune. False when nothing could be
	// launched (no surface in reach): the caller casts normally.
	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		const std::string&                 a_material,
		float                              a_power,
		bool                               a_spikes = false,
		bool                               a_vines = false);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();
	[[nodiscard]] float       ConsumeTravel();
	void Clear();
}
