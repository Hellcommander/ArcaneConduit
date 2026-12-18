#pragma once

#include "Config.h"
#include "SpellGrid.h"

#include "RE/N/NiPoint.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::MagiTechRuntime
{
	// MagiTechRuntime — payload tag, not a delivery, not the Conduit weapon.
	//
	// The Conduit gun is Echoes of Mystralia: SpellGrid form / element /
	// modifier / trigger adjacency. Magi-Tech does not replace that compile.
	// Magi-Tech weapons are many spellshape modifiers stacked onto *one* base
	// shot (the Echoes branch, or a physical Magi-Tech weap / launcher lob)
	// at different strengths (JSON weight × copies on the hex, clamp
	// [0.15, 2.50]). Unique Magi-Tech SPELs keep a real delivery plus this tag.
	//
	// Starfield cannot rewrite .mesh hulls. Patch() blends MagiTechModifiers.json
	// ShotPatch onto the base (Havok primitive / scale / material / lifeScale).
	// Dual-cast Magi-Tech grenade reagents Mix() by synergy / opposition and
	// PlanetContext temperature. Physical launcher shells skip Conduit sticky
	// Arm and take LoadoutPatch() (cap 3 reagents). Three inventory sockets on
	// the gun fill first (ALCH / INGR / MISC / SPEL mapped to fire/frost/acid/
	// storm/shadow/heal); hex dual-cast fills leftovers. energyMul < 1 (heal)
	// is potion-like: Catalog water dump plus ally HP restore, quieter bang.
	// Flamelord (socket / hex SPEL) is a loadout patch: faster ember hull,
	// RememberSchool(Pyrolysis), extra ember dump. Not Bloom::Fire.
	// V toggles bouncing sphere (minor dump per bounce, full mix on last bounce
	// / 5s expire) vs grenade. B cycles impact / timer / proximity on the same
	// shell (JSON fuse + uFuseKey). Timer and proximity keep a landed mix until
	// the clock or a nearby hostile, then dump. Conduit guns get inventory
	// spellstone sockets (wand = 2 Magi-Tech SPELs, not consumed) that Patch()
	// stacks onto the Echoes base shot; dual-cast hex still hangs extras. On
	// burst they dump potion / poison HAZDs through MaterialFx, then run
	// FluidProbe Catalog ParticleReact with Morph::ReactRadius and chain
	// ProductOf up to 3 deep. Not Bloom::Fire, not a new grenade plugin.

	void Init();
	void Clear();
	// World collapse: drop live shell tracking only (config tables stay).
	void Collapse();
	void Update(float a_seconds);

	// Stack Magi-Tech modifiers onto an existing base shot (Echoes compile).
	void Patch(ShotPatchDef& a_shot, const std::vector<RE::SpellItem*>& a_spells);

	// Sticky Magi-Tech-only patch for the alchemical launcher lob (empty base).
	void SyncLoadout(const Grid::CompiledSpell& a_compiled);

	[[nodiscard]] const ShotPatchDef& LoadoutPatch() noexcept;

	// Snapshot the current 3-slot mix onto this shell so a later impact still
	// knows fire/frost/acid/storm/shadow after the loadout changes.
	void BindShell(RE::TESFormID a_id);

	// Impact: grenade detonates; bouncing sphere dumps a minor mix until the
	// last bounce, then a full potion/poison burst.
	void BurstShell(
		RE::TESFormID       a_id,
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_energy);

	void Forget(RE::TESFormID a_id);

	[[nodiscard]] std::size_t SocketCount() noexcept;
	[[nodiscard]] std::string SocketReagent(std::size_t a_slot);
	[[nodiscard]] std::string DescribeSockets();
	bool                      LoadNextSocket();
	void                      ClearSockets();
	[[nodiscard]] std::string TakeHud();

	[[nodiscard]] bool SphereMode() noexcept;
	bool               ToggleSphere();
	void               SetSphere(bool a_on);

	[[nodiscard]] std::string FuseMode();
	std::string               CycleFuse();
	void                      SetFuse(std::string_view a_mode);

	[[nodiscard]] bool        HoldsCaster();
	[[nodiscard]] std::size_t StoneCount() noexcept;
	[[nodiscard]] std::string StoneEdid(std::size_t a_slot);
	[[nodiscard]] std::string DescribeStones();
	bool                      LoadNextStone();
	void                      ClearStones();
	bool                      CycleStone(std::int32_t a_slot);
	void                      ClearStone(std::int32_t a_slot);
	bool                      SetStone(std::int32_t a_slot, std::string_view a_edid);
	[[nodiscard]] std::size_t StoneCandidateCount();
	[[nodiscard]] std::string StoneCandidate(std::size_t a_index);

	[[nodiscard]] bool        LauncherEquipped();
	[[nodiscard]] std::string DescribeMix();
	bool                      CycleSocket(std::int32_t a_slot);
	void                      ClearSocket(std::int32_t a_slot);
	bool                      SetSocketReagent(std::int32_t a_slot, std::string_view a_reagent);
	[[nodiscard]] std::size_t CandidateCount();
	[[nodiscard]] std::string CandidateReagent(std::size_t a_index);
	[[nodiscard]] std::string CandidateName(std::size_t a_index);
}
