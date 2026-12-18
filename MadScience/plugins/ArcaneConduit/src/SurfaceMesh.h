#pragma once

#include "RE/N/NiPoint.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
}

namespace ARC::SurfaceMesh
{
	// Walkable tops where the game has no navmesh (user, 2026-12-07: "make it count the top
	// of meshes as a nav mesh when none exists, add into Mad Science").
	//
	// The engine cannot build NAVM at run time, so this keeps its own surface map around an
	// actor that asked for one (the Robo-Kitten, later other small creatures): a heightfield on
	// a fixed world grid, filled by WorldRay casts straight down. Each sample is the top surface
	// at that spot (floor, crate lid, barrel top, ledge) plus whether there is headroom above it.
	// Neighbouring samples whose step is small join into one patch (walkable without a jump);
	// patches are linked by jump / climb / drop edges when the step between them is bigger.
	// A patch higher than the actor's floor is a perch: a navmesh-less top the brain may stand on.
	//
	// Threads: rays run on the main tick with a per-frame budget (Havok is not thread-safe);
	// patch and link building is pure data and runs on a Jobs worker. The main tick validates climb faces
	// within the shared ray budget. Only the current watch and build can install a result.
	//
	// Bus topics:
	//   Nav.Surface.Watch          in : form = actor to map around, x = radius m (0 = default)
	//   Nav.Surface.Unwatch        in : form = actor
	//   Nav.Surface.Built          out: form = actor, value = patch count, other = perch count
	// Units: metres (world/Havok), like WorldRay.

	struct Patch
	{
		std::uint32_t id{ 0 };
		float         x{ 0.0f }, y{ 0.0f }, z{ 0.0f };  // centroid of the top
		float         area{ 0.0f };                     // m^2
		float         minX{ 0.0f }, minY{ 0.0f }, maxX{ 0.0f }, maxY{ 0.0f };
		bool          perch{ false };                   // above the watched actor's floor
	};

	enum class LinkKind : std::uint8_t
	{
		kWalk = 0,  // step <= kStep: no jump needed (only kept between patches for completeness)
		kJump,      // up or across, within jump range
		kClimb,     // too high to jump, short enough to climb
		kDrop       // down
	};

	inline float JumpApex(const RE::NiPoint3& start, const RE::NiPoint3& land)
	{
		return 0.12f + 0.19f * std::hypot(land.x - start.x, land.y - start.y) + 0.55f * std::abs(land.z - start.z);
	}

	struct Link
	{
		std::uint32_t from{ 0 }, to{ 0 };
		LinkKind      kind{ LinkKind::kJump };
		float         rise{ 0.0f };     // to.z - from.z at the closest edge pair
		float         gap{ 0.0f };      // horizontal distance between those edge samples
		RE::NiPoint3  start{}, land{};  // edge points to leave from / land on
	};

	// A moving surface: a big creature (or the player's shoulders) the actor can climb onto
	// and cling to. The seat comes from CreatureMount's seat pick (CMT::SeatNode); the caller
	// re-reads it every frame while clinging, since it moves.
	struct LivingMount
	{
		std::uint32_t actor{ 0 };
		RE::NiPoint3  seat{};          // world position of the seat node at the last pass
		float         radius{ 0.0f };  // 3D bound radius, metres
		bool          player{ false }; // shoulder ride
		bool          dead{ false };
	};

	void Init();
	void Update(float a_seconds);

	// Start / stop mapping around an actor. Also reachable through the bus topics above.
	void Watch(RE::Actor* a_actor, float a_radius = 0.0f);
	void Unwatch(RE::Actor* a_actor);

	// Latest built map for a watched actor (copies; empty until the first build).
	[[nodiscard]] std::vector<Patch> Patches(std::uint32_t a_actorFormID);
	[[nodiscard]] std::vector<Link>  Links(std::uint32_t a_actorFormID);
	[[nodiscard]] std::vector<LivingMount> Mounts(std::uint32_t a_actorFormID);

	// Top surface sample nearest to a point, from the latest raw heightfield. False when
	// that spot was not sampled or had no headroom.
	[[nodiscard]] bool TopAt(std::uint32_t a_actorFormID, const RE::NiPoint3& a_at, RE::NiPoint3& a_out);

	// Navmesh fallback route (user, 2026-12-07: "build the surface mesh fallback"). A* over the latest
	// patches and links from a_from to a_goal; a goal outside the mapped area routes to the patch
	// nearest to it (the caller re-routes as the map follows the actor). Each waypoint says how to
	// reach it: walk inside a patch, or jump / climb / drop over a link. False when there is no map
	// yet or no patch under a_from.
	struct Waypoint
	{
		RE::NiPoint3 at{};
		LinkKind     how{ LinkKind::kWalk };
	};
	[[nodiscard]] bool Route(std::uint32_t a_actorFormID, const RE::NiPoint3& a_from, const RE::NiPoint3& a_goal,
		std::vector<Waypoint>& a_out);

	// One INFO line: watched actors, rays cast, builds, patches/perches/links of the last build.
	void LogStats();
}
