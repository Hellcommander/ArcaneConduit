#include "InterceptQueue.h"

#include <algorithm>

#include "GameRefs.h"

namespace EI::InterceptQueue
{
	namespace
	{
		struct Track
		{
			std::uint32_t missileFormID{ 0 };
			std::uint32_t orbFormID{ 0 };
			float         lastEngageAge{ 0.0f };
		};

		// Bounded by MaxConcurrentIntercepts in practice, so a flat vector beats
		// a hash map and keeps commit order for target assignment.
		std::vector<Track> g_tracks;

		[[nodiscard]] auto Find(std::uint32_t a_missileFormID)
		{
			return std::ranges::find(g_tracks, a_missileFormID, &Track::missileFormID);
		}

		[[nodiscard]] bool MissileAlive(std::uint32_t a_missileFormID)
		{
			return GameRefs::AsMissile(GameRefs::ResolveFormID(a_missileFormID)) != nullptr;
		}
	}

	void Reset()
	{
		g_tracks.clear();
	}

	bool IsTracked(const std::uint32_t a_missileFormID)
	{
		return Find(a_missileFormID) != g_tracks.end();
	}

	std::uint32_t ActiveCount()
	{
		return static_cast<std::uint32_t>(g_tracks.size());
	}

	bool TryBeginEngagement(
		const std::uint32_t a_missileFormID,
		const float         a_missileAge,
		const bool          a_onePulse,
		const float         a_reengageGapSeconds)
	{
		if (a_missileFormID == 0) {
			return false;
		}

		const auto it = Find(a_missileFormID);
		if (it == g_tracks.end()) {
			g_tracks.push_back(Track{ a_missileFormID, 0, a_missileAge });
			return true;
		}

		if (a_onePulse || it->orbFormID != 0) {
			return false;
		}
		// The orb is gone and the missile survived. Wait out the gap so a Papyrus
		// cast still in flight is not mistaken for a failed intercept.
		if (a_missileAge - it->lastEngageAge < a_reengageGapSeconds) {
			return false;
		}

		it->lastEngageAge = a_missileAge;
		return true;
	}

	std::vector<std::uint32_t> UnclaimedMissiles()
	{
		std::vector<std::uint32_t> out;
		out.reserve(g_tracks.size());
		for (const auto& track : g_tracks) {
			if (track.orbFormID == 0) {
				out.push_back(track.missileFormID);
			}
		}
		return out;
	}

	bool Claim(const std::uint32_t a_orbFormID, const std::uint32_t a_missileFormID)
	{
		if (a_orbFormID == 0) {
			return false;
		}
		const auto it = Find(a_missileFormID);
		if (it == g_tracks.end()) {
			return false;
		}
		if (it->orbFormID != 0 && it->orbFormID != a_orbFormID) {
			return false;
		}
		it->orbFormID = a_orbFormID;
		return true;
	}

	std::uint32_t TargetOf(const std::uint32_t a_orbFormID)
	{
		if (a_orbFormID == 0) {
			return 0;
		}
		const auto it = std::ranges::find(g_tracks, a_orbFormID, &Track::orbFormID);
		return it != g_tracks.end() ? it->missileFormID : 0;
	}

	void Retire(const std::uint32_t a_missileFormID)
	{
		std::erase_if(g_tracks, [&](const Track& t) { return t.missileFormID == a_missileFormID; });
	}

	void RetireOrb(const std::uint32_t a_orbFormID)
	{
		if (a_orbFormID == 0) {
			return;
		}
		for (auto& track : g_tracks) {
			if (track.orbFormID == a_orbFormID) {
				track.orbFormID = 0;
			}
		}
	}

	void PruneDead()
	{
		std::erase_if(g_tracks, [](const Track& t) { return !MissileAlive(t.missileFormID); });
	}
}
