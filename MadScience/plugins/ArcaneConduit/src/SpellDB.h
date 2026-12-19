#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Arcane Conduit spell database (spell-DB design, step 2, 2026-12-15).
//
// ArcaneConduit/tools/spell_db.py writes every rune table (forms, elements,
// modifiers, triggers, shot patches) and the side tables into one pack,
// Data/SFSE/Plugins/ArcaneConduit/SpellDB/spells.acdb: chunked, zlib-compressed
// MessagePack with a CRC-32 per chunk. Load() inflates the chunks on several
// threads and keeps the tables in memory. When the pack is missing or broken,
// spells.db.json next to it is read instead, and without either Config keeps
// reading the INI sections as before.
//
// For now the DB feeds Config through INI-shaped rows (Rows()), so the parse
// rules, defaults and skip rules of Config stay exactly the same. Later steps
// read the structured rows directly (effect lists, balance data).
//
// ArcaneConduit.ini [SpellDB]: bEnabled (1), iThreads (0 = auto), bCompareIni (1).
namespace ARC::SpellDB
{
	using Pairs = std::vector<std::pair<std::string, std::string>>;

	// One effect item of a form rune (what the static SPEL has baked in).
	struct EffectSpec
	{
		std::string  mgef;  // EffectSetting EditorID
		float        magnitude{ 0.0f };
		float        area{ 0.0f };
		std::int32_t duration{ 0 };
	};

	// A form rune as the DB describes it: enough to build its SPEL at runtime.
	struct FormSpec
	{
		std::string             rune;           // "form:<id>"
		std::string             name;
		std::string             desc;
		std::string             spellEditorID;  // static SPEL (template / fallback)
		std::vector<std::string> keywords;      // KYWD EditorIDs the spell carries (Arc_Rune + behaviours)
		// Optional real delivery (§35); empty = the template's (Touch for the catalog).
		std::string delivery;    // self / touch / aimed / actor / location
		std::string castType;    // constant / ff / concentration
		std::string projectile;  // PROJ EditorID
		std::string explosion;   // EXPL EditorID, or an explosion spec as JSON text
		float       range{ 0.0f };
		std::vector<EffectSpec> effects;
		std::string behaviorRune;  // Profile metadata only, never a SPEL template.
	};

	// nullptr when the DB is not loaded or has no such rune. Form specs stay
	// available even when a section fell back to the INI rows.
	[[nodiscard]] const FormSpec* Form(std::string_view a_rune);

	// Packed craft:new recipes are resolved when importing a template. Saved grids
	// retain their decoded component values across subsequent pack changes.
	[[nodiscard]] std::string DynamicPreset(std::string_view id);

	// Reads the pack (or its JSON). Returns true when the DB is in use.
	// Safe to call again: each call reloads.
	bool Load(bool a_enabled, int a_threads);

	[[nodiscard]] bool Active() noexcept;

	// "Spells", "Elements", "Modifiers", "Triggers", "ShotPatch" rows in the
	// INI's own format (key, "f0|f1|..."), in DB order. nullptr when the DB is
	// not active or has no such table.
	[[nodiscard]] const Pairs* Rows(std::string_view a_section) noexcept;

	// Logs where the DB rows and the INI rows of a section differ (count, keys,
	// field values compared as numbers when both parse). Returns the number of
	// differences.
	std::size_t CompareWithIni(std::string_view a_section, const Pairs& a_ini);

	// Rune id of row `a_row` of the [Spells] block that saved grids were made
	// with (the DB's legacyForms table). Empty when unknown or the DB is off.
	[[nodiscard]] std::string LegacyFormRune(std::size_t a_row);

	// Stable rune ids. They are derived from names, the same way spell_db.py
	// derives them, so they also work while the DB is off.
	[[nodiscard]] std::string FormRune(std::string_view a_spellEditorID);
	[[nodiscard]] std::string ElementRune(std::string_view a_name);
	[[nodiscard]] std::string ModifierRune(std::string_view a_name);
	[[nodiscard]] std::string TriggerRune(std::string_view a_name);
}
