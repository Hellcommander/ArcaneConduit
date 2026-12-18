#pragma once

#include <cstdint>

namespace ARC::XenoBrain
{
	// Combat decisions of every xeno species in ArcaneConduit.esm, planned on the
	// event bus (SFCF::Bus) the way Casters plans its casts:
	//   main tick   every kPlanInterval: snapshot plain data of every live xeno
	//               (species, position, health, combat target, line of fire) and
	//               of the player. No TES pointers leave the main thread.
	//   Jobs worker pure per-species rules pick each xeno's mode and action.
	//   main tick   the jobs result pump stores the decisions and publishes AI.Xeno.Plan.Result;
	//               the apply step re-checks the live actor and acts. A load or
	//               place change drops the result (Bus era).
	// Movement stays with each race's combat style. What the brain decides:
	//   every species  Flee when badly hurt with its target close (Confidence 0),
	//                  rally once healed or clear; mode events for listeners.
	//   Thornquill Rat quill volleys: fire when in range with a clear line and no
	//                  other xeno in the lane, in bursts (graph event
	//                  FireSingleStart_Mouth1 -> the clip's WeaponFire fires the quill).
	//   FogWisp        spore burst on the player (near a Hydromeycel's mist if one is around).
	//   Mycohydra      chemical flicker on the player.
	// Species with their own simulation modules (Myconidra, Hydromeycel, Cryosil
	// family, BoneGarden) keep that logic there; they get the shared rules here.
	//
	// Bus topics (FormIDs and scalars only; text = species tag):
	//   AI.Xeno.Plan.Result  completed plan on the main tick; value = batch id
	//   Creature.Xeno.Mode   coalesced; form = xeno, other = target, value = Mode
	//   Creature.Xeno.Action form = xeno, other = target, value = Action, x = distance (m),
	//                        y = 1 if the engine took it
	enum class Mode : std::int64_t
	{
		kIdle = 0,
		kEngage = 1,      // fighting; ranged species: in range with a clear line
		kReposition = 2,  // ranged species: line blocked, hold fire
		kApproach = 3,    // ranged species: too far
		kCornered = 4,    // ranged species: target in its face
		kFlee = 5,        // badly hurt, target close
	};

	enum class Action : std::int64_t
	{
		kNone = 0,
		kFire = 1,   // ranged weapon via the behaviour graph
		kCast = 2,   // species spell
	};

	void Load();
	void Init();
	void Update(float a_seconds);
}
