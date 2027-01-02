#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace ARC::SpellCraft { struct Traits; struct DeliveryTuning; }

namespace RE
{
	class Actor;
	class SpellItem;
	class TESForm;
}

// Runtime spells built from the spell DB (spell DB design, steps 3-4, 2026-12-15).
//
// "Database = storage, active ids = memory": the spell DB holds any number of
// spells; only spells in use get a runtime SPEL, taken from a small recycled
// pool of SFCF::DynamicForms forms (owner "ArcSpells").
//
// A slot is filled by a full engine copy (SpellItem vtable 0x49, the MagicItem
// Copy) of the spell's template SPEL, then its name and effect items are
// written from the DB. The payload {key, rune, name, template, effects} is
// kept per form in the DynamicForms sidecar and re-applied on every load (copy
// from the template again, then name/effects), so a slot is right after a
// relaunch even when it was recycled to another template.
//
// Elastic: iActivePool is a target, not a limit. Below it new slots are made;
// at or above it the least recently used free slot is recycled; when every
// slot is still held the pool grows by one (iPoolHardCap > 0 caps that), so a
// cast never falls back to the static record just because the pool is busy.
// Ids are plentiful (CreatedIdSpace: 15.7M), and each grown slot keeps its id
// and save key, like a record added to a plugin.
//
// Recycling: when the pool is at its target, the least recently used slot is rewritten,
// but only once its old spell can no longer have an effect running: a slot is
// held for (longest effect duration of its spell + fReuseMargin) seconds of
// unpaused game time after its last cast, and every slot restored by a load is
// held that long again (the save may hold effects of it).
//
// ArcaneConduit.ini [SpellDB]:
//   iActivePool      = 128  pool target size (grows past it only while all slots are held)
//   iPoolHardCap     = 0    upper limit for that growth; 0 = none
//   fReuseMargin     = 10   seconds added to a spell's longest effect before reuse
//   bRuntimeSpells   = 0    casts through VmBridge use the pooled runtime copy of
//                           a catalog rune's SPEL (step 4; off until the in-game
//                           keyword check passes)
//   sTestRuntimeSpell= form:<id>   after every load, build that rune's spell and log it
//   bTestRuntimeCast = 0           and cast it once natively at its picked target
//   sTestProjectile  = <edid>[,<edid>...]  after every load, clone each PROJ/EXPL/HAZD with the
//                                  DynamicForms copiers (keys "proj:test" / "copy:<edid>") and
//                                  log original vs copy
//   sTestPerk        = <perk edid>  with sTestRuntimeSpell: add the perk to the player and log the
//                                  spell entry-point multipliers on the plain vs power variant
//   bCountAsStarbornPower = 0      runtime spells get Artifact_Power + StarPower_Self/Aimed, so
//                                  skill-tree mods that scale Starborn powers (perk entry points
//                                  testing HasKeyword Artifact_Power, e.g. Starborn Perk Tree)
//                                  scale them too. A rune's "starbornPower": true/false in its
//                                  payload overrides it. Only runtime spells (bRuntimeSpells=1)
//                                  can carry it; the static catalog SPELs are left alone.
namespace ARC::SpellForms
{
	[[nodiscard]] RE::SpellItem* Craft(std::string_view recipe, std::size_t index, RE::Actor* caster, float scale = 1.0f);
    [[nodiscard]] bool CraftAvailable();
    // Synchronous per-component lookup for legacy handlers. Never mutate the pooled spell.
    struct ImpactScope {
        ImpactScope(const RE::SpellItem*, const SpellCraft::Traits&);
        ~ImpactScope();
        ImpactScope(const ImpactScope&) = delete;
        ImpactScope& operator=(const ImpactScope&) = delete;
        const RE::SpellItem* spell;
        const SpellCraft::Traits& traits;
        const ImpactScope* previous;
    };
    [[nodiscard]] SpellCraft::DeliveryTuning TuningFor(const RE::SpellItem* spell, char mode);
    [[nodiscard]] SpellCraft::Traits TraitsFor(const RE::SpellItem* spell);
    [[nodiscard]] std::string_view ProjectileRecipe(RE::SpellItem* spell, const RE::TESForm* body);

    struct Settings
	{
		std::size_t poolSize{ 128 };  // target: recycle above it, grow only when all are held
		std::size_t hardCap{ 0 };     // 0 = the pool may grow without limit
		float       reuseMargin{ 10.0f };
		bool        runtimeSpells{ true };
		std::string_view genericTemplate{ "Arc_Spell_Emberlance" };  // one SPEL shape for every catalog rune
		std::string_view testRune{};
		bool        testCast{ false };
		std::string_view testProjectile{};  // PROJ/EXPL/HAZD EditorIDs, comma-separated: clone after each load and compare
		bool        starbornPower{ false };
		std::string_view testPerk{};
		std::string_view testDelivery{};  // "<delivery>[:<PROJ>[:<EXPL>]]" test of a real delivery chain  // PERK EditorID: add it to the player and compare plain vs power variant  // mark runtime spells as Starborn powers (a rune's "starbornPower" overrides)
	};

	// Registers the DynamicForms owner, the load sink and the pool clock. Idempotent
	// apart from the settings, which are taken again on every call.
	void Install(const Settings& a_settings);

	// The pooled runtime SPEL of a form rune (key = the rune id). Main thread.
	// nullptr when DynamicForms is unavailable, the DB has no such rune, the
	// engine refused the copy, or every slot is still held.
	// Get(rune) uses [SpellDB] bCountAsStarbornPower; the two-argument form
	// picks the rune's plain or Starborn-power variant (pool key "<rune>#power",
	// marked with Artifact_Power + StarPower_Self/Aimed; design §30).
	[[nodiscard]] RE::SpellItem* Get(std::string_view a_rune);
	[[nodiscard]] RE::SpellItem* Get(std::string_view a_rune, bool a_starbornPower);
	// A copy with every effect magnitude times a_scale (clamped 0.05-3,
	// rounded to 5 % steps so a handful of variants serve every trigger
	// share; pool key "<rune>[#power]#x<percent>"). 1.0 is the plain spell.
	[[nodiscard]] RE::SpellItem* Get(std::string_view a_rune, bool a_starbornPower, float a_scale);
	[[nodiscard]] float          QuantizeScale(float a_scale);

	// [SpellDB] bRuntimeSpells: the runtime copy to cast in place of a static
	// catalog SPEL, or a_static itself when off / not a catalog rune / no slot.
	// a_caster picks the power variant through the power rule (below).
	[[nodiscard]] RE::SpellItem* ForCast(RE::SpellItem* a_static, RE::Actor* a_caster = nullptr);
	// Same, at a magnitude scale (TriggerPower: a trigger's share of its
	// parent's energy). Falls back to a_static when runtime spells are off.
	[[nodiscard]] RE::SpellItem* ForCast(RE::SpellItem* a_static, RE::Actor* a_caster, float a_scale);

	// Whether a caster's spells count as Starborn powers. The craftable
	// Conduit registers a rule (true when the caster's Conduit is tagged as a
	// staff and rebalanced, false for one that must never count, nullopt for
	// no opinion); without a rule or opinion [SpellDB] bCountAsStarbornPower
	// decides. Main thread; replaces any earlier rule.
	using PowerRule = std::function<std::optional<bool>(RE::Actor* a_caster)>;
	void SetPowerRule(PowerRule a_rule);
	[[nodiscard]] bool CastsAsStarbornPower(RE::Actor* a_caster);

	// True when the rune's DB row asks for an engine delivery that launches its
	// own projectile (aimed / location) and runtime spells are on: the cast
	// pipeline must not add a DLL bolt on top (§35).
	[[nodiscard]] bool EngineDelivered(const RE::SpellItem* a_spell);

	// Marks a pooled spell as just cast: holds its slot for its effect time.
	void NoteCast(const RE::SpellItem* a_spell);

	// The static SPEL a runtime spell was copied from (for code that compares
	// against a static record). nullptr for anything that is not one of ours.
	// Profile EditorID for crafted spells, native EditorID for ordinary spells.
	[[nodiscard]] std::uint32_t ProfileHazard(const RE::SpellItem* spell);
	[[nodiscard]] const char* ProfileEditorID(const RE::SpellItem* a_spell);
	[[nodiscard]] std::string_view BehaviorID(const RE::SpellItem* a_spell);
	[[nodiscard]] RE::SpellItem* StaticOf(const RE::SpellItem* a_spell);

	// A runtime copy of hazard a_base with radius and lifetime times a_scale
	// (5 % steps, cached per step). nullptr when it is not a HAZD or copies fail.
	[[nodiscard]] RE::TESForm* HazardVariant(RE::TESForm* a_base, float a_scale);

    // Dedicated missile copies. Flight dimensions are in metres and seconds.
    RE::TESForm* ShipMissile(std::string_view art,float speed,float range);

	// Slots in use / pool target size.
	[[nodiscard]] std::size_t Count();
	[[nodiscard]] std::size_t Capacity();
}
