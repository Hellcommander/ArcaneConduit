#pragma once

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace SWP::VmBridge
{
	// Register Papyrus natives / bind VM helpers (call from SFSE API init).
	void Register();

	// Cast a spell from the pilot toward a target via the Papyrus bridge script.
	[[nodiscard]] bool CastShipPower(RE::Actor* a_caster, RE::SpellItem* a_spell, RE::TESObjectREFR* a_target);
}
