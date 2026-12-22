#pragma once

#include "RE/N/NiPoint.h"

#include <string>
#include <string_view>

namespace RE
{
	class Actor;
	class TESObjectREFR;
}

namespace CMT
{
	int SurfaceStep(RE::Actor*, RE::TESObjectREFR*, RE::TESObjectREFR*, int, float);
	void Install();
	void Update(float a_seconds);
	void Clear();
	// Hitch / skipped tick: keep lastPlayer in sync so the next frame is not
	// treated as a teleport.
	void NoteSkippedFrame();

	[[nodiscard]] bool Enabled();
	[[nodiscard]] bool IsMounted();
	[[nodiscard]] bool IsMountable(RE::Actor* a_actor);
	[[nodiscard]] bool CanMount(RE::Actor* a_actor);
	[[nodiscard]] RE::Actor* CurrentMount();

	// World position of the creature's seat node (mesh tag, sidecar, keyword or fallback spine
	// bone, the same pick as mounting), without the ini/seat Z offsets (their units are not
	// settled). For other modules: the Robo-Kitten clings to / rides big creatures here.
	bool SeatNode(RE::Actor* a_actor, RE::NiPoint3& a_out, std::string* a_name = nullptr);

	// World position of a named node of an actor's loaded 3D (case-insensitive name), e.g. the player's
	// "L_Clavicle" for the Robo-Kitten's shoulder ride. False when not loaded or not found.
	bool NodeWorld(RE::Actor* a_actor, std::string_view a_name, RE::NiPoint3& a_out);

	bool MountActor(RE::Actor* a_actor);
	bool MountNearest();
	void Dismount();
}
