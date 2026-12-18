#pragma once

#include <string>

namespace RE { class SpellItem; }

namespace ARC::Grid
{
	struct CompiledSpell;
}

namespace ARC::Behaviour
{
	// How the Conduit's trigger casts the docked spell
	// (ArcaneConduit/tools/CONDUIT_WEAPON_TYPE.md stage 3; Skyrim's casting
	// types used as the reference model, nothing ported).
	//
	//   Tap      fires on press, full power (Skyrim fire-and-forget, charge 0)
	//   Charge   hold to gather, fires on release, power min..1 by hold time
	//   Channel  fires on press and keeps going while held (a module reads the
	//            held button: Conductor Stream, Flame Lance, Wave, ...)
	//   Self     fires on press on the caster (wards, cloaks, self buffs)
	//   Place    hold to aim, fires on release where it lands (glyphs, fields,
	//            wells, walls, portals, devices)
	//
	// Charge and Place make the engine charge (ChargeMode); the rest fire on
	// press. Data: Data/SFSE/Plugins/ArcaneConduit/behaviours.json
	// (plugins/ArcaneConduit/behaviours.json in the source tree):
	//   "default": {"kind": "charge", "full": 0.5, "minPower": 0.3}
	//   "kinds":   {"place": {"full": 0.5}, ...}         per-kind values
	//   "schools": {"Gravitics": {"kind": "charge", "full": 1.2}, ...}
	//   "spells":  {"Arc_Spell_X": {"kind": "tap"}, ...}  EditorID or rune name
	// Resolution for the root branch's primary spell: a hold module always
	// wins (Channel), then the spell entry, then Self / Place from the spell's
	// keywords, then its school, then the default.
	enum class Kind
	{
		Tap,
		Charge,
		Channel,
		Self,
		Place,
	};

	struct Resolved
	{
		Kind        kind{ Kind::Tap };
		float       fullSeconds{ 0.5f };  // Charge / Place: hold time to full power
		float       minPower{ 0.3f };     // Charge / Place: power of an instant release
		std::string spell;                // primary spell's EditorID
		std::string why;                  // where the kind came from, for the log
	};

	void Load();

	// Resolve author-defined defensive deliveries, including Elin profile modes.
	enum class Aura { None, Ward, Cloak };
	[[nodiscard]] Aura AuraOf(RE::SpellItem* a_spell);

	[[nodiscard]] Resolved ResolveRoot(const Grid::CompiledSpell& a_compiled);

	[[nodiscard]] bool EngineCharges(Kind a_kind);
	[[nodiscard]] const char* Name(Kind a_kind);
}
