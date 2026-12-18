#pragma once

// FriendlyFire: a MadScience module (option in MadScience.dll, own INI).
//
//   1. Damage gate   NPC shots and melee swings can hurt actors their combat group
//                    does not target (allies, neutrals), like the player's can.
//   2. Hit tolerance A non-hostile NPC hit by another NPC counts the hits the way
//                    the game counts the player's friendly hits (iFriendHit* /
//                    iAllyHit* game settings) and only turns on the shooter once
//                    the allowance is used up.
//   3. Careful aim   The AI's "is this shot clear" check also refuses explosive
//                    shots whose blast, and shotgun shots whose pellet cone, would
//                    catch the shooter's own allies (optionally also for the
//                    player's followers). The ally map is planned on SFCF::Bus.
//
// Ideas credited in README.md: Enemy Friendly Fire and Simple Offence Suppression
// SFSE by powerof3. Clean-room: designed from their public descriptions and our own
// reverse engineering of Starfield.exe 1.16.244; none of their code was read or used.

namespace FFR
{
	void OnDataLoaded();
}
