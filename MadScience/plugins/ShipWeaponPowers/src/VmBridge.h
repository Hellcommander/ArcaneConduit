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
	void DeliverEggs();
	bool PilotHud(RE::TESObjectREFR* ship, const char* data);
	RE::TESObjectREFR* PilotFocus(RE::TESObjectREFR* ship);
	bool WasteHud(const char* text);
	bool CheckWaste(RE::TESObjectREFR* ship, int ticket);
	bool Graze(RE::TESObjectREFR* ship, int token);
	bool Feed(RE::TESObjectREFR* ship, RE::TESObjectREFR* target, bool recover, bool request = false);

	// Cast a spell from the pilot toward a target via the Papyrus bridge script.
	[[nodiscard]] bool CastShipPower(RE::Actor* a_caster, RE::SpellItem* a_spell, RE::TESObjectREFR* a_target);
}
