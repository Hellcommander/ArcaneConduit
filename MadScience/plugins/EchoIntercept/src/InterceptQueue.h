#pragma once

#include <cstdint>
#include <vector>

namespace EI::InterceptQueue
{
	// The set of committed intercepts: hostile missiles we have conjured
	// against, and the orbs that claimed them.
	//
	// Everything is keyed by reference FormID rather than by pointer. Projectiles
	// are temporary references that the engine frees the moment they impact or
	// expire, so a stored Projectile* goes dangling within a frame or two.
	void Reset();

	[[nodiscard]] bool IsTracked(std::uint32_t a_missileFormID);

	// Committed tracks. Drives MaxConcurrentIntercepts.
	[[nodiscard]] std::uint32_t ActiveCount();

	// Commits to intercepting a missile, if policy allows it.
	//
	// a_missileAge is the missile's own engine-maintained age, used as the clock
	// for re-engagement so no separate frame timer is needed. When a_onePulse is
	// true a missile is only ever engaged once, matching the dream's 1:1 rule.
	bool TryBeginEngagement(
		std::uint32_t a_missileFormID,
		float         a_missileAge,
		bool          a_onePulse,
		float         a_reengageGapSeconds);

	// Missiles that no orb has claimed yet.
	[[nodiscard]] std::vector<std::uint32_t> UnclaimedMissiles();

	// Binds an orb to a missile. Fails if the track is gone or already claimed
	// by a different orb.
	bool Claim(std::uint32_t a_orbFormID, std::uint32_t a_missileFormID);

	[[nodiscard]] std::uint32_t TargetOf(std::uint32_t a_orbFormID);

	void Retire(std::uint32_t a_missileFormID);

	// Releases an orb's reservation but keeps the threat, so a replacement orb
	// can be conjured if the first expired without connecting.
	void RetireOrb(std::uint32_t a_orbFormID);

	// Drops tracks whose missile reference no longer resolves to a live missile.
	void PruneDead();
}
