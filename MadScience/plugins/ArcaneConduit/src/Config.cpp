#include "Config.h"

#include "NativeCast.h"
#include "SpellDB.h"
#include "SpellForms.h"

#include "Util/EditorIDIndex.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"

#include "RE/S/SpellItem.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cctype>
#include <charconv>
#include <limits>
#include <string_view>
#include <utility>

namespace ARC
{
	namespace
	{
		bool g_compareSpellDB{ true };

		// Rune rows for one INI section: the spell DB's rows when it is in use,
		// else the INI section as before. Same key/value shape either way, so
		// every parse and skip rule below stays exactly as it was.
		//
		// While authoring still writes the INI (spell_design.py, SpellVisuals'
		// hazards.py ...), a pack built before such an edit is stale: with
		// bCompareIni (default) any difference makes this section fall back to
		// the INI rows, so a stale pack never changes what the game does.
		[[nodiscard]] std::vector<std::pair<std::string, std::string>> RuneSection(
			const SFCF::Ini& a_ini, std::string_view a_section)
		{
			auto iniRows = a_ini.GetSectionPairs(a_section);
			if (const auto* db = SpellDB::Rows(a_section)) {
				if (g_compareSpellDB && SpellDB::CompareWithIni(a_section, iniRows) != 0) {
					REX::WARN("[SpellDB] [{}]: using the INI rows (pack is stale; rebuild with tools/spell_db.py build).", a_section);
					return iniRows;
				}
				return *db;
			}
			return iniRows;
		}

		// Splits a '|'-delimited value, preserving empty fields so callers can
		// leave a middle field blank.
		[[nodiscard]] std::vector<std::string_view> SplitFields(std::string_view a_value)
		{
			std::vector<std::string_view> out;
			std::size_t                   start = 0;
			while (true) {
				const auto bar = a_value.find('|', start);
				if (bar == std::string_view::npos) {
					out.push_back(a_value.substr(start));
					break;
				}
				out.push_back(a_value.substr(start, bar - start));
				start = bar + 1;
			}
			return out;
		}

		[[nodiscard]] std::string_view Field(const std::vector<std::string_view>& a_fields, std::size_t a_index)
		{
			return a_index < a_fields.size() ? a_fields[a_index] : std::string_view{};
		}

		[[nodiscard]] std::string_view Trim(std::string_view a_text)
		{
			constexpr std::string_view kSpace = " \t\r\n";
			const auto                 first = a_text.find_first_not_of(kSpace);
			if (first == std::string_view::npos) {
				return {};
			}
			return a_text.substr(first, a_text.find_last_not_of(kSpace) - first + 1);
		}

		// Reads an optional float field. Leaves a_out untouched when the field is
		// absent, and warns when it is present but unparseable so typos surface.
		//
		// Returns whether a_out was actually written, which matters for callers
		// building a list: a bad element there has to be dropped rather than
		// silently contributing whatever the default happened to be.
		bool ReadFloat(
			std::string_view a_text,
			float&           a_out,
			std::string_view a_owner,
			const char*      a_what)
		{
			a_text = Trim(a_text);
			if (a_text.empty()) {
				return false;
			}
			float      value{};
			const auto res = std::from_chars(a_text.data(), a_text.data() + a_text.size(), value);
			if (res.ec != std::errc{}) {
				REX::WARN("[Config] '{}' has unparseable {} '{}'; keeping default.", a_owner, a_what, a_text);
				return false;
			}
			a_out = value;
			return true;
		}

		bool ReadUInt32(
			std::string_view a_text,
			std::uint32_t&   a_out,
			std::string_view a_owner,
			const char*      a_what)
		{
			a_text = Trim(a_text);
			if (a_text.empty()) {
				return false;
			}
			std::uint32_t value{};
			const auto    res = std::from_chars(a_text.data(), a_text.data() + a_text.size(), value);
			if (res.ec != std::errc{}) {
				REX::WARN("[Config] '{}' has unparseable {} '{}'; keeping default.", a_owner, a_what, a_text);
				return false;
			}
			a_out = value;
			return true;
		}

		[[nodiscard]] TriggerKind ParseTriggerKind(std::string_view a_text)
		{
			if (a_text == "impact") {
				return TriggerKind::kImpact;
			}
			if (a_text == "kill") {
				return TriggerKind::kOnKill;
			}
			if (a_text == "damaged") {
				return TriggerKind::kOnDamaged;
			}
			if (a_text == "delay") {
				return TriggerKind::kDelay;
			}
			if (a_text == "periodic") {
				return TriggerKind::kPeriodic;
			}
			if (a_text == "lowessence") {
				return TriggerKind::kOnLowEssence;
			}
			if (a_text == "spawn") {
				return TriggerKind::kOnCast;
			}
			if (a_text == "distance") {
				return TriggerKind::kOnDistance;
			}
			if (a_text == "tension") {
				return TriggerKind::kOnTension;
			}
			if (a_text == "speed") {
				return TriggerKind::kOnSpeed;
			}
			if (a_text == "broken") {
				return TriggerKind::kOnBroken;
			}
			if (a_text == "mass") {
				return TriggerKind::kOnMass;
			}
			if (a_text == "potential") {
				return TriggerKind::kOnPotential;
			}
			if (a_text == "durability") {
				return TriggerKind::kOnDurability;
			}
			return TriggerKind::kNone;
		}

		[[nodiscard]] OxygenFactorMode ParseOxygenFactorMode(std::string_view a_text)
		{
			a_text = Trim(a_text);
			if (a_text == "gate") {
				return OxygenFactorMode::kGate;
			}
			if (a_text == "linear") {
				return OxygenFactorMode::kLinear;
			}
			return OxygenFactorMode::kSoft;
		}

		[[nodiscard]] const char* TriggerKindName(TriggerKind a_kind)
		{
			switch (a_kind) {
			case TriggerKind::kImpact:
				return "impact";
			case TriggerKind::kOnKill:
				return "kill";
			case TriggerKind::kOnDamaged:
				return "damaged";
			case TriggerKind::kDelay:
				return "delay";
			case TriggerKind::kPeriodic:
				return "periodic";
			case TriggerKind::kOnLowEssence:
				return "lowessence";
			case TriggerKind::kOnCast:
				return "spawn";
			case TriggerKind::kOnDistance:
				return "distance";
			case TriggerKind::kOnTension:
				return "tension";
			case TriggerKind::kOnSpeed:
				return "speed";
			case TriggerKind::kOnBroken:
				return "broken";
			case TriggerKind::kOnMass:
				return "mass";
			case TriggerKind::kOnPotential:
				return "potential";
			case TriggerKind::kOnDurability:
				return "durability";
			default:
				return "none";
			}
		}
	}

	std::string_view RankDisplayName(RuneRank a_rank)
	{
		switch (a_rank) {
		case RuneRank::kRare:
			return "Rare";
		case RuneRank::kEpic:
			return "Epic";
		case RuneRank::kUnique:
			return "Unique";
		case RuneRank::kMythic:
			return "Mythic";
		default:
			return "Common";
		}
	}

	RuneRank ParseRuneRank(std::string_view a_text)
	{
		constexpr std::string_view kSpace = " \t\r\n";
		const auto first = a_text.find_first_not_of(kSpace);
		if (first == std::string_view::npos) {
			return RuneRank::kCommon;
		}
		const auto trimmed = a_text.substr(first, a_text.find_last_not_of(kSpace) - first + 1);
		std::string lower(trimmed);
		for (auto& ch : lower) {
			if (ch >= 'A' && ch <= 'Z') {
				ch = static_cast<char>(ch - 'A' + 'a');
			}
		}
		if (lower.empty() || lower == "common") {
			return RuneRank::kCommon;
		}
		if (lower == "rare") {
			return RuneRank::kRare;
		}
		if (lower == "epic") {
			return RuneRank::kEpic;
		}
		if (lower == "unique") {
			return RuneRank::kUnique;
		}
		if (lower == "mythic") {
			return RuneRank::kMythic;
		}
		REX::WARN("[Config] unknown rune rank '{}'; treating as Common.", trimmed);
		return RuneRank::kCommon;
	}

	Config& Config::Get()
	{
		static Config instance;
		return instance;
	}

	float Config::CapacityForRank(std::uint32_t a_rank) const
	{
		if (_rankCapacities.empty()) {
			return 0.0f;
		}
		// Rank 1 is the first entry, and anything past the table clamps to the
		// top rather than wrapping or reading out of range. An unranked Conduit
		// (rank 0, the actor value never set) is treated as rank 1 so a fresh
		// save has a working weapon rather than a zero budget.
		const auto index = a_rank == 0 ? 0u : a_rank - 1u;
		return _rankCapacities[std::min<std::size_t>(index, _rankCapacities.size() - 1)];
	}

	std::uint32_t Config::MaxNodesForRank(std::uint32_t a_rank) const
	{
		if (_rankMaxNodes.empty()) {
			return 1;
		}
		const auto index = a_rank == 0 ? 0u : a_rank - 1u;
		return _rankMaxNodes[std::min<std::size_t>(index, _rankMaxNodes.size() - 1)];
	}

	void Config::LoadForms()
	{
		_forms.clear();

		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		_defaultFormLife = ini.GetFloat("Conduit", "fDefaultFormLife", _defaultFormLife);
		if (_defaultFormLife < 0.25f) {
			_defaultFormLife = 4.0f;
		}
		_staticMarkLife = ini.GetFloat("Conduit", "fStaticMarkLife", _staticMarkLife);
		if (_staticMarkLife < 1.0f) {
			_staticMarkLife = 6.0f;
		}

		for (const auto& [key, value] : RuneSection(ini, "Spells")) {
			// SpellEditorID | essenceCost | hazard | material | school | lifeSeconds
			//
			// No capacity column. A base spell is free to socket; the reservoir
			// is what it occupies, and a graviton core occupies a lot of it.
			// Fourth field is the GPU-liquid MaterialID (gel, ember, ARCANE_FLUID_07).
			// Sixth field is body lifetime (seconds) for over-life scaling.
			const auto fields = SplitFields(value);
			const auto id = Field(fields, 0);
			if (id.empty()) {
				REX::WARN("[Config] skipping [Spells] entry '{}' with no spell.", key);
				continue;
			}

			FormDef def;
			def.displayName = key;
			def.spellEditorID.assign(id);
			ReadFloat(Field(fields, 1), def.essenceCost, key, "essence cost");
			def.hazardEditorID.assign(Field(fields, 2));
			def.material.assign(Field(fields, 3));
			def.school.assign(Field(fields, 4));
			ReadFloat(Field(fields, 5), def.lifeSeconds, key, "life seconds");
			if (def.lifeSeconds < 0.25f) {
				def.lifeSeconds = _defaultFormLife;
			}
			_forms.push_back(std::move(def));
		}

		// Built-in forms the INI / DB may not list yet, appended last so saved
		// layout indices of the listed forms never shift.
		if (std::ranges::none_of(_forms, [](const FormDef& f) { return f.displayName == "Arcane Anchor Swing"; })) {
			FormDef anchor;
			anchor.displayName = "Arcane Anchor Swing";        // AnchorSwing.cpp
			anchor.spellEditorID = "Arc_Spell_ImpactRam";      // carrier: lands on each hit
			anchor.essenceCost = 14.0f;
			anchor.material = "iron";
			anchor.school = "Kinetics";
			anchor.lifeSeconds = 20.0f;
			_forms.push_back(std::move(anchor));
		}

		REX::INFO(
			"[Config] {} form(s) loaded (default life {:.2f}s).",
			_forms.size(),
			_defaultFormLife);
		for (std::size_t i = 0; i < _forms.size(); ++i) {
			const auto& f = _forms[i];
			REX::INFO(
				"  form[{}] {} -> '{}' cost {} life {:.2f}s{}",
				i,
				f.displayName,
				f.spellEditorID,
				f.essenceCost,
				f.lifeSeconds,
				f.hazardEditorID.empty() ? "" : " hazard " + f.hazardEditorID);
		}
	}

	void Config::LoadElements()
	{
		_elements.clear();

		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		for (const auto& [key, value] : RuneSection(ini, "Elements")) {
			// PayloadSpellEditorID | costMultiplier | capacity
			const auto fields = SplitFields(value);
			const auto id = Field(fields, 0);
			if (id.empty()) {
				REX::WARN("[Config] skipping [Elements] entry '{}' with no payload spell.", key);
				continue;
			}

			ElementDef def;
			def.displayName = key;
			def.payloadSpellEditorID.assign(id);
			ReadFloat(Field(fields, 1), def.costMultiplier, key, "cost multiplier");
			ReadFloat(Field(fields, 2), def.capacity, key, "capacity");
			_elements.push_back(std::move(def));
		}

		REX::INFO("[Config] {} element(s) loaded.", _elements.size());
		for (std::size_t i = 0; i < _elements.size(); ++i) {
			const auto& e = _elements[i];
			REX::INFO(
				"  elem[{}] {} -> '{}' costx{} cap {}",
				i,
				e.displayName,
				e.payloadSpellEditorID,
				e.costMultiplier,
				e.capacity);
		}
	}

	void Config::LoadModifiers()
	{
		_modifiers.clear();

		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		for (const auto& [key, value] : RuneSection(ini, "Modifiers")) {
			// costMultiplier | addSpell | overrideSpell | extraProjectiles |
			// capacity | heatMultiplier | essenceMultiplier | instability
			const auto fields = SplitFields(value);

			ModifierDef def;
			def.displayName = key;
			ReadFloat(Field(fields, 0), def.costMultiplier, key, "cost multiplier");
			def.addSpellEditorID.assign(Field(fields, 1));
			def.overrideSpellEditorID.assign(Field(fields, 2));

			float extra = 0.0f;
			ReadFloat(Field(fields, 3), extra, key, "extra projectiles");
			def.extraProjectiles = extra > 0.0f ? static_cast<std::uint32_t>(extra) : 0u;

			ReadFloat(Field(fields, 4), def.capacity, key, "capacity");
			ReadFloat(Field(fields, 5), def.heatMultiplier, key, "heat multiplier");
			ReadFloat(Field(fields, 6), def.essenceMultiplier, key, "essence multiplier");
			ReadFloat(Field(fields, 7), def.instability, key, "instability");
			def.rank = ParseRuneRank(Field(fields, 8));

			// A modifier that changes nothing at all is almost certainly a typo.
			//
			// Note what counts as "something": a drawback rune rescales no cost,
			// adds no spell and grants no projectile -- its whole purpose is to
			// hand capacity back and make the weapon worse elsewhere. Judging it
			// by the old test alone would throw away exactly the runes the
			// capacity system is built around. A [ShotPatch] keyed to this name
			// is also an effect: it retags the live projectile without touching
			// cost, spells, or capacity.
			const auto* shot = FindShotPatch(key);
			const bool shapesTheCast = def.costMultiplier != 1.0f ||
			                           !def.addSpellEditorID.empty() ||
			                           !def.overrideSpellEditorID.empty() ||
			                           def.extraProjectiles != 0 ||
			                           (shot && !shot->Empty());
			const bool tradesCapacity = def.capacity != 0.0f ||
			                            def.heatMultiplier != 1.0f ||
			                            def.essenceMultiplier != 1.0f ||
			                            def.instability != 0.0f;
			// Pattern Echo is a compile rule (copy the cell above). It may
			// have no ShotPatch of its own.
			const bool compileRule =
				key == "Pattern Echo" || key == "Recall Automate" || key == "Charged Frostshard" ||
				key == "Familiar Relay" || key == "Familiar Pounce" || key == "Volatile Corpse" ||
				key == "Surface Ride" || key == "Spike Wave" || key == "Ember Torrent" ||
				key == "Living Vines";
			if (!shapesTheCast && !tradesCapacity && !compileRule) {
				REX::WARN("[Config] modifier '{}' has no effect; skipping.", key);
				continue;
			}

			_modifiers.push_back(std::move(def));
		}

		// Built-in runes the INI may not list yet. Appended last so the indices
		// saved layouts store for the INI's own modifiers never shift.
		if (std::ranges::none_of(_modifiers, [](const ModifierDef& m) { return m.displayName == "Volatile Corpse"; })) {
			ModifierDef corpse;
			corpse.displayName = "Volatile Corpse";  // explode on death (VolatileCorpse.cpp)
			corpse.costMultiplier = 1.15f;
			corpse.capacity = 90.0f;
			corpse.rank = RuneRank::kRare;
			_modifiers.push_back(std::move(corpse));
		}
		if (std::ranges::none_of(_modifiers, [](const ModifierDef& m) { return m.displayName == "Surface Ride"; })) {
			ModifierDef ride;
			ride.displayName = "Surface Ride";  // travel along surfaces (SurfaceRide.cpp)
			ride.costMultiplier = 1.2f;
			ride.capacity = 70.0f;
			ride.rank = RuneRank::kRare;
			_modifiers.push_back(std::move(ride));
		}
		if (std::ranges::none_of(_modifiers, [](const ModifierDef& m) { return m.displayName == "Spike Wave"; })) {
			ModifierDef spikes;
			spikes.displayName = "Spike Wave";  // surface rider raising spikes (SurfaceRide.cpp)
			spikes.costMultiplier = 1.3f;
			spikes.capacity = 85.0f;
			spikes.rank = RuneRank::kRare;
			_modifiers.push_back(std::move(spikes));
		}
		if (std::ranges::none_of(_modifiers, [](const ModifierDef& m) { return m.displayName == "Ember Torrent"; })) {
			ModifierDef torrent;
			torrent.displayName = "Ember Torrent";  // shot splits into surface fire walls (SurfaceRide.cpp)
			torrent.costMultiplier = 1.4f;
			torrent.capacity = 100.0f;
			torrent.rank = RuneRank::kRare;
			_modifiers.push_back(std::move(torrent));
		}
		if (std::ranges::none_of(_modifiers, [](const ModifierDef& m) { return m.displayName == "Living Vines"; })) {
			ModifierDef vines;
			vines.displayName = "Living Vines";  // seeking vines: latch, root, tether, bloom (SurfaceRide.cpp)
			vines.costMultiplier = 1.25f;
			vines.capacity = 80.0f;
			vines.rank = RuneRank::kRare;
			_modifiers.push_back(std::move(vines));
		}

		REX::INFO("[Config] {} modifier(s) loaded, {} slot(s).", _modifiers.size(), _modifierSlots);
		for (std::size_t i = 0; i < _modifiers.size(); ++i) {
			const auto& m = _modifiers[i];
			REX::INFO(
				"  mod[{}] {} costx{} add='{}' override='{}' +{} projectile(s) "
				"cap {} heatx{} essx{} instab {} rank {}",
				i,
				m.displayName,
				m.costMultiplier,
				m.addSpellEditorID,
				m.overrideSpellEditorID,
				m.extraProjectiles,
				m.capacity,
				m.heatMultiplier,
				m.essenceMultiplier,
				m.instability,
				RankDisplayName(m.rank));
		}
	}

	void Config::LoadTriggers()
	{
		_triggers.clear();

		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		for (const auto& [key, value] : RuneSection(ini, "Triggers")) {
			// kind | costMultiplier | delaySeconds | repeats | threshold | capacity | consume
			const auto fields = SplitFields(value);

			TriggerDef def;
			def.displayName = key;
			auto kindText = std::string{ Field(fields, 0) };
			if (kindText.rfind("nova", 0) == 0) {
				def.nova = true;
				if (kindText == "nova" || kindText == "nova-impact") {
					kindText = "impact";
				} else if (kindText == "nova-kill") {
					kindText = "kill";
				} else if (kindText == "nova-broken") {
					kindText = "broken";
				} else if (kindText == "nova-delay") {
					kindText = "delay";
				} else if (kindText == "nova-overcharge") {
					kindText = "potential";
				} else if (kindText == "nova-damaged") {
					kindText = "damaged";
				} else {
					kindText = "impact";
				}
			}
			def.kind = ParseTriggerKind(kindText);
			if (def.kind == TriggerKind::kNone) {
				REX::WARN(
					"[Config] trigger '{}' has unknown kind '{}'; expected one of "
					"impact, kill, damaged, delay, periodic, lowessence, spawn, "
					"distance, tension, speed, broken, mass, potential, durability, "
					"or nova / nova-kill / nova-broken / nova-delay / nova-overcharge.",
					key,
					Field(fields, 0));
				continue;
			}
			ReadFloat(Field(fields, 1), def.costMultiplier, key, "cost multiplier");
			ReadFloat(Field(fields, 2), def.delaySeconds, key, "delay");

			float repeats = static_cast<float>(def.repeats);
			ReadFloat(Field(fields, 3), repeats, key, "repeat count");
			// A periodic branch that repeats zero times would silently never
			// fire, so treat it as at least one.
			def.repeats = repeats < 1.0f ? 1u : static_cast<std::uint32_t>(repeats);

			ReadFloat(Field(fields, 4), def.threshold, key, "threshold");
			ReadFloat(Field(fields, 5), def.capacity, key, "capacity");
			ReadFloat(Field(fields, 6), def.consumePercent, key, "consume percent");
			def.consumePercent = std::clamp(def.consumePercent, 0.0f, 1.0f);
			def.rank = ParseRuneRank(Field(fields, 7));

			// A periodic trigger with no interval would fire every tick forever.
			if (def.kind == TriggerKind::kPeriodic && def.delaySeconds <= 0.0f) {
				REX::WARN(
					"[Config] periodic trigger '{}' needs a positive interval; using 1.0s.",
					key);
				def.delaySeconds = 1.0f;
			}

			_triggers.push_back(std::move(def));
		}

		REX::INFO("[Config] {} trigger(s) loaded.", _triggers.size());
		for (std::size_t i = 0; i < _triggers.size(); ++i) {
			const auto& t = _triggers[i];
			REX::INFO(
				"  trig[{}] {} kind={} costx{} delay={} repeats={} threshold={} consume={:.0f}%{} rank {}",
				i,
				t.displayName,
				TriggerKindName(t.kind),
				t.costMultiplier,
				t.delaySeconds,
				t.repeats,
				t.threshold,
				t.consumePercent * 100.0f,
				t.nova ? " nova" : "",
				RankDisplayName(t.rank));
		}
	}

	void Config::LoadShotPatches()
	{
		_shotPatches.clear();

		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		for (const auto& [key, value] : RuneSection(ini, "ShotPatch")) {
			// material | collisionLayer | damageAV | effect | damage | speedMult |
			// range | ricochet | damageMult | lifeScale | bounceAdd | knockBounce |
			// homingBlend | condBounce | damageMultLo | damageMultHi | hollowBurstFrac
			const auto fields = SplitFields(value);

			ShotPatchDef def;
			def.displayName = key;
			def.material.assign(Trim(Field(fields, 0)));
			def.collisionLayer.assign(Trim(Field(fields, 1)));
			def.damageAV.assign(Trim(Field(fields, 2)));
			def.effect.assign(Trim(Field(fields, 3)));
			ReadFloat(Field(fields, 4), def.damage, key, "instance damage");
			ReadFloat(Field(fields, 5), def.speedMult, key, "instance speedMult");
			ReadFloat(Field(fields, 6), def.range, key, "instance range");
			float rico = 0.0f;
			if (ReadFloat(Field(fields, 7), rico, key, "ricochet")) {
				def.ricochet = rico >= 0.5f;
			}
			ReadFloat(Field(fields, 8), def.damageMult, key, "instance damageMult");
			ReadFloat(Field(fields, 9), def.lifeScale, key, "instance lifeScale");
			ReadFloat(Field(fields, 10), def.bounceAdd, key, "instance bounceAdd");
			ReadFloat(Field(fields, 11), def.knockBounce, key, "instance knockBounce");
			ReadFloat(Field(fields, 12), def.homingBlend, key, "instance homingBlend");
			ReadFloat(Field(fields, 13), def.condBounce, key, "instance condBounce");
			ReadFloat(Field(fields, 14), def.damageMultLo, key, "instance damageMultLo");
			ReadFloat(Field(fields, 15), def.damageMultHi, key, "instance damageMultHi");
			ReadFloat(Field(fields, 16), def.hollowBurstFrac, key, "instance hollowBurstFrac");
			if (def.bounceAdd >= 0.0f) {
				def.ricochet = true;
			}

			if (def.Empty()) {
				REX::WARN("[Config] shot patch '{}' has no fields; skipping.", key);
				continue;
			}

			_shotPatches.push_back(std::move(def));
		}

		REX::INFO("[Config] {} shot patch(es) loaded.", _shotPatches.size());
		for (std::size_t i = 0; i < _shotPatches.size(); ++i) {
			const auto& p = _shotPatches[i];
			REX::INFO(
				"  shot[{}] {} mat='{}' layer='{}' av='{}' mgef='{}' dmg={} speed={} "
				"range={} ricochet={} dmgMult={} lifeScale={} bounce={} knock={} "
				"homing={} condBounce={} dmgLo={} dmgHi={} hollow={}",
				i,
				p.displayName,
				p.material,
				p.collisionLayer,
				p.damageAV,
				p.effect,
				p.damage,
				p.speedMult,
				p.range,
				p.ricochet,
				p.damageMult,
				p.lifeScale,
				p.bounceAdd,
				p.knockBounce,
				p.homingBlend,
				p.condBounce,
				p.damageMultLo,
				p.damageMultHi,
				p.hollowBurstFrac);
		}
	}

	void Config::LoadPartMods()
	{
		_partMods.clear();
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		for (const auto& [key, value] : ini.GetSectionPairs("PartMods")) {
			const auto fields = SplitFields(value);
			PartModDef def;
			def.editorID.assign(Trim(key));
			if (def.editorID.empty()) {
				continue;
			}
			def.slot.assign(Trim(Field(fields, 0)));
			float cosmetic = 0.0f;
			ReadFloat(Field(fields, 1), cosmetic, key, "cosmetic");
			def.cosmetic = cosmetic >= 0.5f;
			ReadFloat(Field(fields, 2), def.spreadDeg, key, "spread");
			ReadFloat(Field(fields, 3), def.throughput, key, "throughput");
			ReadFloat(Field(fields, 4), def.compile, key, "compile");
			ReadFloat(Field(fields, 5), def.complexity, key, "complexity");
			ReadFloat(Field(fields, 6), def.transfer, key, "transfer");
			ReadFloat(Field(fields, 7), def.oxygen, key, "oxygen");
			ReadFloat(Field(fields, 8), def.recoil, key, "recoil");
			ReadFloat(Field(fields, 9), def.pellets, key, "pellets");
			ReadFloat(Field(fields, 10), def.vent, key, "vent");
			ReadFloat(Field(fields, 11), def.overcharge, key, "overcharge");
			ReadFloat(Field(fields, 12), def.instability, key, "instability");
			def.school.assign(Trim(Field(fields, 13)));
			def.blacklist.assign(Trim(Field(fields, 14)));
			ReadFloat(Field(fields, 15), def.damage, key, "damage");
			ReadFloat(Field(fields, 16), def.range, key, "range");
			ReadFloat(Field(fields, 17), def.pierce, key, "pierce");
			ReadFloat(Field(fields, 18), def.size, key, "size");
			ReadFloat(Field(fields, 19), def.health, key, "health");
			ReadFloat(Field(fields, 20), def.heat, key, "heat");
			ReadFloat(Field(fields, 21), def.heatTicks, key, "heatTicks");
			_partMods.push_back(std::move(def));
		}
		REX::INFO("[Config] {} part-mod row(s) loaded.", _partMods.size());
	}

	void Config::LoadEssenceSources()
	{
		_essenceConsumables.clear();
		_essenceReactors.clear();

		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		const auto read = [&](std::string_view a_section, std::vector<RechargeSourceDef>& a_out) {
			for (const auto& [key, value] : ini.GetSectionPairs(a_section)) {
				RechargeSourceDef def;
				def.editorID.assign(Trim(key));
				if (def.editorID.empty()) {
					continue;
				}
				if (!ReadFloat(value, def.recharge, key, "recharge")) {
					continue;
				}
				if (def.recharge == 0.0f) {
					REX::WARN("[Config] [{}] '{}' recharge is 0; skipped.", a_section, def.editorID);
					continue;
				}
				a_out.push_back(std::move(def));
			}
		};
		read("EssenceConsumables", _essenceConsumables);
		read("EssenceReactors", _essenceReactors);

		REX::INFO(
			"[Config] {} essence consumable(s), {} reactor node(s).",
			_essenceConsumables.size(),
			_essenceReactors.size());
	}

	void Config::LoadRecordTweaks()
	{
		_projTweaks.clear();
		_hazardTweaks.clear();

		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");

		// EditorID = field:value | field:value | ...
		//
		// The key is the record, not a display name, because unlike a rune
		// there is nothing here to show the player -- the entry exists purely
		// to name a form.
		const auto read = [&](std::string_view a_section, std::vector<RecordTweak>& a_out) {
			for (const auto& [key, value] : ini.GetSectionPairs(a_section)) {
				RecordTweak tweak;
				tweak.editorID.assign(Trim(key));
				if (tweak.editorID.empty()) {
					continue;
				}

				for (const auto field : SplitFields(value)) {
					const auto text = Trim(field);
					if (text.empty()) {
						continue;
					}

					const auto colon = text.find(':');
					if (colon == std::string_view::npos) {
						REX::WARN(
							"[Config] [{}] '{}' field '{}' is not name:value; ignored.",
							a_section,
							tweak.editorID,
							text);
						continue;
					}

					const auto name = Trim(text.substr(0, colon));
					if (name.empty()) {
						continue;
					}

					float parsed = 0.0f;
					if (!ReadFloat(text.substr(colon + 1), parsed, tweak.editorID, "field value")) {
						continue;
					}
					tweak.fields.emplace_back(std::string{ name }, parsed);
				}

				if (tweak.fields.empty()) {
					REX::WARN("[Config] [{}] '{}' names no usable fields; skipped.", a_section, tweak.editorID);
					continue;
				}
				a_out.push_back(std::move(tweak));
			}
		};

		read("ProjectileTuning", _projTweaks);
		read("HazardTuning", _hazardTweaks);

		if (!_projTweaks.empty() || !_hazardTweaks.empty()) {
			REX::INFO(
				"[Config] record tuning: {} projectile, {} hazard.",
				_projTweaks.size(),
				_hazardTweaks.size());
		}
	}

	void Config::Load()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		if (!ini.Exists()) {
			REX::INFO("[Config] no ini at {}; using defaults.", ini.Path());
			ConvertLegacyUnits();
			return;
		}

		_enabled = ini.GetBool("General", "bEnabled", _enabled);
		_verbose = ini.GetBool("General", "bVerbose", _verbose);

		_audioEnabled = ini.GetBool("Audio", "bEnabled", _audioEnabled);
		_audioVolume = ini.GetFloat("Audio", "fVolume", _audioVolume);
		_audioMaxDistance = ini.GetFloat("Audio", "fMaxDistance", _audioMaxDistance);
		_audioSpellModFilter = ini.GetBool("Audio", "bSpellModFilter", _audioSpellModFilter);
		_visualSpellModFilter = ini.GetBool("Visual", "bSpellModFilter", _visualSpellModFilter);
		_audioVolume = std::clamp(_audioVolume, 0.0f, 1.0f);
		_audioMaxDistance = std::max(200.0f, _audioMaxDistance);

		_audioImpactEnabled = ini.GetBool("AudioImpact", "bEnabled", _audioImpactEnabled);
		_audioImpactDebug = ini.GetBool("AudioImpact", "bDebug", _audioImpactDebug);
		_audioImpactMaxLayers = static_cast<std::uint32_t>(
			ini.GetUInt("AudioImpact", "uMaxLayers", _audioImpactMaxLayers));
		_audioImpactEnergyToGain = ini.GetFloat("AudioImpact", "fEnergyToGain", _audioImpactEnergyToGain);
		_audioImpactEnergyToPitch = ini.GetFloat("AudioImpact", "fEnergyToPitch", _audioImpactEnergyToPitch);
		_audioImpactWetLowpass = ini.GetFloat("AudioImpact", "fWetLowpass", _audioImpactWetLowpass);
		_audioImpactHeightDelay = ini.GetFloat("AudioImpact", "fHeightDelay", _audioImpactHeightDelay);
		_audioImpactOcclusion = ini.GetFloat("AudioImpact", "fOcclusionLowpass", _audioImpactOcclusion);
		_audioImpactDistanceLod = ini.GetFloat("AudioImpact", "fDistanceLod", _audioImpactDistanceLod);
		_audioImpactDoppler = ini.GetFloat("AudioImpact", "fDoppler", _audioImpactDoppler);
		_audioImpactMaxLayers = std::clamp(_audioImpactMaxLayers, 1u, 6u);
		_audioImpactEnergyToGain = std::clamp(_audioImpactEnergyToGain, 0.20f, 2.50f);
		_audioImpactEnergyToPitch = std::clamp(_audioImpactEnergyToPitch, 0.0f, 0.80f);
		_audioImpactWetLowpass = std::clamp(_audioImpactWetLowpass, 180.0f, 4000.0f);
		_audioImpactHeightDelay = std::clamp(_audioImpactHeightDelay, 0.0f, 0.001f);
		_audioImpactOcclusion = std::clamp(_audioImpactOcclusion, 0.0f, 1.0f);
		_audioImpactDistanceLod = std::clamp(_audioImpactDistanceLod, 0.20f, 1.0f);
		_audioImpactDoppler = std::clamp(_audioImpactDoppler, 0.0f, 0.25f);

		_essenceAV = ini.GetString("Essence", "sEssenceActorValue", _essenceAV);
		_conduitWeapon = ini.GetString("Conduit", "sWeapon", _conduitWeapon);
		_chargeModeEnabled = ini.GetBool("ChargeMode", "bEnabled", _chargeModeEnabled);
		_chargeFullSeconds = std::clamp(ini.GetFloat("ChargeMode", "fFullPowerSeconds", _chargeFullSeconds), 0.05f, 10.0f);
		_chargeMinPower = std::clamp(ini.GetFloat("ChargeMode", "fMinPower", _chargeMinPower), 0.0f, 1.0f);
		_chargeCritBonus = std::clamp(ini.GetFloat("ChargeMode", "fCritBonus", _chargeCritBonus), 0.0f, 10.0f);
		_chargeReleaseWindow = std::clamp(ini.GetFloat("ChargeMode", "fReleaseWindow", _chargeReleaseWindow), 0.05f, 2.0f);
		_channelEssencePerSecond = std::clamp(ini.GetFloat("ChargeMode", "fChannelEssencePerSecond", _channelEssencePerSecond), 0.0f, 100.0f);
		_selfCastAnimation = ini.GetBool("ChargeMode", "bSelfCastAnimation", _selfCastAnimation);
		_placeAimEnabled = ini.GetBool("PlaceAim", "bEnabled", _placeAimEnabled);
		_placeAimRange = std::clamp(ini.GetFloat("PlaceAim", "fRange", _placeAimRange), 2.0f, 200.0f);
		_placeAimTimeout = std::clamp(ini.GetFloat("PlaceAim", "fTimeout", _placeAimTimeout), 1.0f, 120.0f);
		_placeAimMarkerInterval = std::clamp(ini.GetFloat("PlaceAim", "fMarkerInterval", _placeAimMarkerInterval), 0.05f, 2.0f);
		_placeAimMarkerScale = std::clamp(ini.GetFloat("PlaceAim", "fMarkerScale", _placeAimMarkerScale), 0.05f, 3.0f);
		_conduitVisualsEnabled = ini.GetBool("ConduitVisuals", "bEnabled", _conduitVisualsEnabled);
		_conduitVisualRefresh = ini.GetFloat("ConduitVisuals", "fRefreshSeconds", _conduitVisualRefresh);
		_conduitVisualDefaultShader =
			ini.GetString("ConduitVisuals", "sDefaultShader", _conduitVisualDefaultShader);
		_conduitVisualShaders.clear();
		for (const auto& [key, value] : ini.GetSectionPairs("ConduitVisuals")) {
			if (key.empty() || key[0] == 'b' || key[0] == 'f' || key[0] == 's' || key[0] == 'u') {
				// Skip typed keys (bEnabled, fRefreshSeconds, sDefaultShader).
				if (key == "bEnabled" || key == "fRefreshSeconds" || key == "sDefaultShader") {
					continue;
				}
			}
			if (key.rfind("mat.", 0) == 0 && !value.empty()) {
				auto name = key.substr(4);
				std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
					return static_cast<char>(std::tolower(c));
				});
				_conduitVisualShaders[name] = value;
			}
		}
		_essenceAmmo = ini.GetString("Essence", "sAmmo", _essenceAmmo);
		_cellShotsPerConsume = static_cast<std::uint32_t>(
			ini.GetUInt("Essence", "uCellShotsPerConsume", _cellShotsPerConsume));
		_maxEssence = ini.GetFloat("Essence", "fMaxEssence", _maxEssence);
		_regenPerSecond = ini.GetFloat("Essence", "fRegenPerSecond", _regenPerSecond);
		_castStrain = ini.GetFloat("Essence", "fCastStrain", _castStrain);
		_gridRecharge = ini.GetFloat("Essence", "fGridRecharge", _gridRecharge);
		_gridRechargePerRank = ini.GetFloat("Essence", "fGridRechargePerRank", _gridRechargePerRank);
		_gridSynergy = ini.GetFloat("Essence", "fGridSynergy", _gridSynergy);
		_gridMinStability = ini.GetFloat("Essence", "fGridMinStability", _gridMinStability);
		_gridCostLoad = ini.GetFloat("Essence", "fGridCostLoad", _gridCostLoad);
		_maxPerGrid = ini.GetFloat("Essence", "fMaxPerGrid", _maxPerGrid);
		_rechargeNeedsConsumable = ini.GetBool("Essence", "bNeedsConsumable", _rechargeNeedsConsumable);
		_oxygenFactorMode = ParseOxygenFactorMode(ini.GetString("Essence", "sOxygenFactor", "soft"));
		_oxygenGate = ini.GetFloat("Essence", "fOxygenGate", _oxygenGate);
		_oxygenLow = ini.GetFloat("Essence", "fOxygenLow", _oxygenLow);
		_oxygenHigh = ini.GetFloat("Essence", "fOxygenHigh", _oxygenHigh);
		_oxygenRateRef = ini.GetFloat("Essence", "fOxygenRateRef", _oxygenRateRef);
		_oxygenProdMax = ini.GetFloat("Essence", "fOxygenProdMax", _oxygenProdMax);
		_passiveCap = ini.GetFloat("Essence", "fPassiveCap", _passiveCap);
		_exhaustionSeconds = ini.GetFloat("Essence", "fExhaustionSeconds", _exhaustionSeconds);
		_exhaustionMult = ini.GetFloat("Essence", "fExhaustionMult", _exhaustionMult);
		_rechargeDiminish = ini.GetFloat("Essence", "fDiminish", _rechargeDiminish);
		_envRange = ini.GetFloat("Essence", "fEnvRange", _envRange);
		_activeSiphonShare = ini.GetFloat("Essence", "fActiveSiphonShare", _activeSiphonShare);
		_cellCastAssist = ini.GetFloat("Essence", "fCellCastAssist", _cellCastAssist);
		_oxygenDrainPerEssence = ini.GetFloat("Essence", "fOxygenDrainPerEssence", _oxygenDrainPerEssence);
		_oxygenMinRefill = ini.GetFloat("Essence", "fOxygenMinRefill", _oxygenMinRefill);
		_manaModel = ini.GetBool("Essence", "bManaModel", _manaModel);
		_regenPctOfMax = std::max(0.0f, ini.GetFloat("Essence", "fRegenPctOfMax", _regenPctOfMax));
		_regenDelay = std::max(0.0f, ini.GetFloat("Essence", "fRegenDelay", _regenDelay));
		_combatRegenMult = std::max(0.0f, ini.GetFloat("Essence", "fCombatRegenMult", _combatRegenMult));
		_gridRegenShare = std::max(0.0f, ini.GetFloat("Essence", "fGridRegenShare", _gridRegenShare));
		_maxPerRank = std::max(0.0f, ini.GetFloat("Essence", "fMaxPerRank", _maxPerRank));
		_overcast = ini.GetBool("Essence", "bOvercast", _overcast);
		_overcastO2PerEssence = std::max(0.0f, ini.GetFloat("Essence", "fOvercastO2PerEssence", _overcastO2PerEssence));
		_overcastMinO2 = std::clamp(ini.GetFloat("Essence", "fOvercastMinO2", _overcastMinO2), 0.0f, 1.0f);

		_oxygenGate = std::clamp(_oxygenGate, 0.0f, 1.0f);
		_oxygenLow = std::clamp(_oxygenLow, 0.0f, 1.0f);
		_oxygenHigh = std::clamp(_oxygenHigh, 0.0f, 1.0f);
		if (_oxygenHigh < _oxygenLow) {
			std::swap(_oxygenHigh, _oxygenLow);
		}
		_passiveCap = std::clamp(_passiveCap, 0.0f, 1.0f);
		_exhaustionMult = std::clamp(_exhaustionMult, 0.0f, 1.0f);
		_oxygenProdMax = std::max(0.0f, _oxygenProdMax);
		_rechargeDiminish = std::max(0.0f, _rechargeDiminish);
		_envRange = std::max(0.0f, _envRange);
		_activeSiphonShare = std::max(0.0f, _activeSiphonShare);
		_cellCastAssist = std::clamp(_cellCastAssist, 0.0f, 1.0f);
		if (_cellShotsPerConsume < 1) {
			_cellShotsPerConsume = 1;
		}
		_oxygenDrainPerEssence = std::max(0.0f, _oxygenDrainPerEssence);
		_oxygenMinRefill = std::clamp(_oxygenMinRefill, 0.0f, 1.0f);
		_gridRecharge = std::max(0.0f, _gridRecharge);
		_gridRechargePerRank = std::max(0.0f, _gridRechargePerRank);
		_gridSynergy = std::max(0.0f, _gridSynergy);
		_gridMinStability = std::clamp(_gridMinStability, 0.0f, 1.0f);
		_gridCostLoad = std::max(0.0f, _gridCostLoad);
		_maxPerGrid = std::max(0.0f, _maxPerGrid);
		_exhaustionSeconds = std::max(0.0f, _exhaustionSeconds);

		// A non-positive ceiling would make every percentage query divide by
		// zero downstream, so refuse it rather than propagate a bad value.
		if (_maxEssence <= 0.0f) {
			REX::WARN("[Config] fMaxEssence must be > 0; got {}. Falling back to 100.", _maxEssence);
			_maxEssence = 100.0f;
		}

		_modifierSlots = static_cast<std::uint32_t>(ini.GetUInt("Conduit", "uModifierSlots", _modifierSlots));

		_discoverEnabled = ini.GetBool("Discovery", "bEnabled", _discoverEnabled);
		_discoverPrefix = ini.GetString("Discovery", "sEditorIDPrefix", _discoverPrefix);
		_elementPrefix = ini.GetString("Discovery", "sElementPrefix", _elementPrefix);
		_modifierPrefix = ini.GetString("Discovery", "sModifierPrefix", _modifierPrefix);
		_runeKeyword = ini.GetString("Discovery", "sRuneKeyword", _runeKeyword);
		_elementKeyword = ini.GetString("Discovery", "sElementKeyword", _elementKeyword);
		_modifierKeyword = ini.GetString("Discovery", "sModifierKeyword", _modifierKeyword);
		_discoverCost = ini.GetFloat("Discovery", "fDefaultCost", _discoverCost);
		_discoverModCostMult = ini.GetFloat("Discovery", "fDefaultModCostMult", _discoverModCostMult);

		_hostileRange = ini.GetFloat("Casting", "fHostileRange", _hostileRange);
		if (_hostileRange <= 0.0f) {
			REX::WARN("[Config] fHostileRange must be > 0; got {}. Falling back to 2500.", _hostileRange);
			_hostileRange = 2500.0f;
		}
		_minCastInterval = ini.GetFloat("Casting", "fMinCastInterval", _minCastInterval);
		_minCastInterval = std::clamp(_minCastInterval, 0.0f, 0.35f);

		_chainHookRange = ini.GetFloat("Chain", "fHookRange", _chainHookRange);
		_chainJumpRange = ini.GetFloat("Chain", "fJumpRange", _chainJumpRange);
		_chainMaxLinks = static_cast<std::uint32_t>(ini.GetUInt("Chain", "uMaxLinks", _chainMaxLinks));
		if (_chainMaxLinks < 1) {
			_chainMaxLinks = 1;
		}

		_chainStiffness = ini.GetFloat("Chain", "fStiffness", _chainStiffness);
		_chainMaxSpeed = ini.GetFloat("Chain", "fMaxSpeed", _chainMaxSpeed);
		_chainEnergyToDamage = ini.GetFloat("Chain", "fEnergyToDamage", _chainEnergyToDamage);
		_chainDefaultMass = ini.GetFloat("Chain", "fDefaultMass", _chainDefaultMass);
		_chainNewtonReaction = ini.GetBool("Chain", "bNewtonReaction", _chainNewtonReaction);
		_chainStackEfficiency = ini.GetFloat("Chain", "fStackEfficiency", _chainStackEfficiency);
		_chainLaunchShare = ini.GetFloat("Chain", "fLaunchShare", _chainLaunchShare);
		_chainStackEfficiency = std::clamp(_chainStackEfficiency, 0.0f, 1.0f);

		// A zero-mass body has no momentum and no energy, so every derived
		// quantity would collapse to nothing rather than misbehave visibly.
		if (_chainDefaultMass <= 0.0f) {
			REX::WARN("[Config] fDefaultMass must be > 0; got {}. Falling back to 80.", _chainDefaultMass);
			_chainDefaultMass = 80.0f;
		}
		// Without a speed ceiling a long tether would solve to an unbounded
		// impulse, which Havok answers by launching the body out of the world.
		if (_chainMaxSpeed <= 0.0f) {
			REX::WARN("[Config] fMaxSpeed must be > 0; got {}. Falling back to 900.", _chainMaxSpeed);
			_chainMaxSpeed = 900.0f;
		}
		_chainLaunchShare = std::clamp(_chainLaunchShare, 0.0f, 1.0f);

		_tetherEnabled = ini.GetBool("Tether", "bEnabled", _tetherEnabled);
		_tetherDuration = ini.GetFloat("Tether", "fDuration", _tetherDuration);
		_tetherBreakRange = ini.GetFloat("Tether", "fBreakRange", _tetherBreakRange);
		_reelOnIronSights = ini.GetBool("Tether", "bReelOnIronSights", _reelOnIronSights);
		_reelInterval = ini.GetFloat("Tether", "fReelInterval", _reelInterval);
		_reelStiffness = ini.GetFloat("Tether", "fReelStiffness", _reelStiffness);
		_reelMaxSpeed = ini.GetFloat("Tether", "fReelMaxSpeed", _reelMaxSpeed);
		_reelStopRange = ini.GetFloat("Tether", "fReelStopRange", _reelStopRange);
		_reelEssencePerSecond = ini.GetFloat("Tether", "fReelEssencePerSecond", _reelEssencePerSecond);
		_reelRagdoll = ini.GetBool("Tether", "bReelRagdoll", _reelRagdoll);

		_tetherShaders = ini.GetBool("Tether", "bShaders", _tetherShaders);
		_hookedShader = ini.GetString("Tether", "sHookedShader", _hookedShader);
		_reelShader = ini.GetString("Tether", "sReelShader", _reelShader);

		_bloomEnabled = ini.GetBool("Bloom", "bEnabled", _bloomEnabled);
		_bloomEnergy = ini.GetFloat("Bloom", "fEnergy", _bloomEnergy);
		_bloomRadius = ini.GetFloat("Bloom", "fRadius", _bloomRadius);
		_bloomMaxRadius = ini.GetFloat("Bloom", "fMaxRadius", _bloomMaxRadius);
		_bloomExpandRate = ini.GetFloat("Bloom", "fExpandRate", _bloomExpandRate);
		_bloomDecayTime = ini.GetFloat("Bloom", "fDecayTime", _bloomDecayTime);
		_bloomSpeed = ini.GetFloat("Bloom", "fSpeed", _bloomSpeed);
		_bloomMaxRange = ini.GetFloat("Bloom", "fMaxRange", _bloomMaxRange);
		_bloomLaunchHeight = ini.GetFloat("Bloom", "fLaunchHeight", _bloomLaunchHeight);
		_bloomEnergyToDamage = ini.GetFloat("Bloom", "fEnergyToDamage", _bloomEnergyToDamage);
		_bloomEnergyToShove = ini.GetFloat("Bloom", "fEnergyToShove", _bloomEnergyToShove);
		_bloomMaxDamage = ini.GetFloat("Bloom", "fMaxDamage", _bloomMaxDamage);
		_bloomHurtsCaster = ini.GetBool("Bloom", "bHurtsCaster", _bloomHurtsCaster);
		_bloomFizzleFraction = ini.GetFloat("Bloom", "fFizzleFraction", _bloomFizzleFraction);
		_bloomMaxInFlight = static_cast<std::size_t>(
			ini.GetUInt("Bloom", "uMaxInFlight", _bloomMaxInFlight));
		_bloomMediumRadius = ini.GetFloat("Bloom", "fMediumRadius", _bloomMediumRadius);
		_bloomLargeRadius = ini.GetFloat("Bloom", "fLargeRadius", _bloomLargeRadius);
		_bloomExplSmall = ini.GetString("Bloom", "sExplosionSmall", _bloomExplSmall);
		_bloomExplMedium = ini.GetString("Bloom", "sExplosionMedium", _bloomExplMedium);
		_bloomExplLarge = ini.GetString("Bloom", "sExplosionLarge", _bloomExplLarge);

		_liquidEnabled = ini.GetBool("Liquid", "bEnabled", _liquidEnabled);
		_liquidSpeed = ini.GetFloat("Liquid", "fSpeed", _liquidSpeed);
		_liquidGravity = ini.GetFloat("Liquid", "fGravity", _liquidGravity);
		_liquidMaxRange = ini.GetFloat("Liquid", "fMaxRange", _liquidMaxRange);
		_liquidHitRadius = ini.GetFloat("Liquid", "fHitRadius", _liquidHitRadius);
		_liquidMergeRadius = ini.GetFloat("Liquid", "fMergeRadius", _liquidMergeRadius);
		_liquidEnergyToDamage = ini.GetFloat("Liquid", "fEnergyToDamage", _liquidEnergyToDamage);
		_liquidEnergyToShove = ini.GetFloat("Liquid", "fEnergyToShove", _liquidEnergyToShove);
		_liquidMaxDamage = ini.GetFloat("Liquid", "fMaxDamage", _liquidMaxDamage);
		_liquidHurtsCaster = ini.GetBool("Liquid", "bHurtsCaster", _liquidHurtsCaster);
		_liquidStreamDuration = ini.GetFloat("Liquid", "fStreamDuration", _liquidStreamDuration);
		_liquidStreamInterval = ini.GetFloat("Liquid", "fStreamInterval", _liquidStreamInterval);
		_liquidStreamRange = ini.GetFloat("Liquid", "fStreamRange", _liquidStreamRange);
		_liquidMaxGlobs = static_cast<std::size_t>(ini.GetUInt("Liquid", "uMaxGlobs", _liquidMaxGlobs));
		_liquidMaxStreams = static_cast<std::size_t>(ini.GetUInt("Liquid", "uMaxStreams", _liquidMaxStreams));

		_hydroEnabled = ini.GetBool("Hydro", "bEnabled", _hydroEnabled);
		_hydroJetSpeed = ini.GetFloat("Hydro", "fJetSpeed", _hydroJetSpeed);
		_hydroJetCount = static_cast<std::uint32_t>(ini.GetUInt("Hydro", "uJetCount", _hydroJetCount));
		_hydroWaveCount = static_cast<std::uint32_t>(ini.GetUInt("Hydro", "uWaveCount", _hydroWaveCount));
		_hydroVortexTime = ini.GetFloat("Hydro", "fVortexTime", _hydroVortexTime);
		_hydroHitRadius = ini.GetFloat("Hydro", "fHitRadius", _hydroHitRadius);
		_hydroSoak = ini.GetFloat("Hydro", "fSoak", _hydroSoak);
		_hydroMaxDamage = ini.GetFloat("Hydro", "fMaxDamage", _hydroMaxDamage);
		_hydroHurtsCaster = ini.GetBool("Hydro", "bHurtsCaster", _hydroHurtsCaster);
		_hydroMassPerParticle = ini.GetFloat("Hydro", "fMassPerParticle", _hydroMassPerParticle);
		_hydroCutSpeed = ini.GetFloat("Hydro", "fCutSpeed", _hydroCutSpeed);
		_hydroCutEnergyToDamage = ini.GetFloat("Hydro", "fCutEnergyToDamage", _hydroCutEnergyToDamage);
		_hydroBleedPerDamage = ini.GetFloat("Hydro", "fBleedPerDamage", _hydroBleedPerDamage);
		_hydroBleedDuration = ini.GetFloat("Hydro", "fBleedDuration", _hydroBleedDuration);
		_hydroLeftoverLife = ini.GetFloat("Hydro", "fLeftoverLife", _hydroLeftoverLife);
		_hydroLeftoverRadius = ini.GetFloat("Hydro", "fLeftoverRadius", _hydroLeftoverRadius);
		_hydroLeftoverIngest = ini.GetFloat("Hydro", "fLeftoverIngest", _hydroLeftoverIngest);
		_hydroMaxPuddles = static_cast<std::uint32_t>(
			ini.GetUInt("Hydro", "uMaxPuddles", _hydroMaxPuddles));
		_hydroJetSpeed = std::clamp(_hydroJetSpeed, 0.8f, 12.0f);
		if (_hydroJetCount < 8) {
			_hydroJetCount = 8;
		}
		if (_hydroWaveCount < 16) {
			_hydroWaveCount = 16;
		}
		_hydroVortexTime = std::clamp(_hydroVortexTime, 0.35f, 8.0f);
		_hydroHitRadius = std::clamp(_hydroHitRadius, 40.0f, 600.0f);
		_hydroSoak = std::clamp(_hydroSoak, 0.05f, 1.0f);
		_hydroMaxDamage = std::clamp(_hydroMaxDamage, 8.0f, 400.0f);
		_hydroMassPerParticle = std::clamp(_hydroMassPerParticle, 0.01f, 0.40f);
		_hydroCutSpeed = std::clamp(_hydroCutSpeed, 40.0f, 800.0f);
		_hydroCutEnergyToDamage = std::clamp(_hydroCutEnergyToDamage, 0.0002f, 0.02f);
		_hydroBleedPerDamage = std::clamp(_hydroBleedPerDamage, 0.05f, 0.40f);
		_hydroBleedDuration = std::clamp(_hydroBleedDuration, 1.0f, 8.0f);
		_hydroLeftoverLife = std::clamp(_hydroLeftoverLife, 1.0f, 20.0f);
		_hydroLeftoverRadius = std::clamp(_hydroLeftoverRadius, 60.0f, 700.0f);
		_hydroLeftoverIngest = std::clamp(_hydroLeftoverIngest, 0.05f, 2.0f);
		_hydroMaxPuddles = std::clamp(_hydroMaxPuddles, 2u, 24u);

		_mortarEnabled = ini.GetBool("Mortar", "bEnabled", _mortarEnabled);
		_mortarPreview = ini.GetBool("Mortar", "bPreview", _mortarPreview);
		_mortarMinRange = ini.GetFloat("Mortar", "fMinRange", _mortarMinRange);
		_mortarMaxRange = ini.GetFloat("Mortar", "fMaxRange", _mortarMaxRange);
		_mortarBaseApex = ini.GetFloat("Mortar", "fBaseApex", _mortarBaseApex);
		_mortarDistanceFactor = ini.GetFloat("Mortar", "fDistanceFactor", _mortarDistanceFactor);
		_mortarMaxApex = ini.GetFloat("Mortar", "fMaxApex", _mortarMaxApex);
		_mortarObstacleStep = ini.GetFloat("Mortar", "fObstacleStep", _mortarObstacleStep);
		_mortarColumnHeight = ini.GetFloat("Mortar", "fColumnHeight", _mortarColumnHeight);
		_mortarSplashRadius = ini.GetFloat("Mortar", "fSplashRadius", _mortarSplashRadius);
		_mortarClearRadius = ini.GetFloat("Mortar", "fClearRadius", _mortarClearRadius);
		_mortarFallbackShare = ini.GetFloat("Mortar", "fFallbackShare", _mortarFallbackShare);
		_mortarMaxRounds = static_cast<std::size_t>(ini.GetUInt("Mortar", "uMaxRounds", _mortarMaxRounds));
		_mortarMinRange = std::clamp(_mortarMinRange, 140.0f, 1400.0f);
		_mortarMaxRange = std::clamp(_mortarMaxRange, _mortarMinRange + 200.0f, 8400.0f);
		_mortarBaseApex = std::clamp(_mortarBaseApex, 140.0f, 2800.0f);
		_mortarDistanceFactor = std::clamp(_mortarDistanceFactor, 0.05f, 1.20f);
		_mortarMaxApex = std::clamp(_mortarMaxApex, _mortarBaseApex, 4200.0f);
		_mortarObstacleStep = std::clamp(_mortarObstacleStep, 40.0f, 420.0f);
		_mortarColumnHeight = std::clamp(_mortarColumnHeight, 140.0f, 2100.0f);
		_mortarSplashRadius = std::clamp(_mortarSplashRadius, 80.0f, 1200.0f);
		_mortarClearRadius = std::clamp(_mortarClearRadius, 24.0f, 220.0f);
		_mortarFallbackShare = std::clamp(_mortarFallbackShare, 0.20f, 1.0f);
		if (_mortarMaxRounds < 1) {
			_mortarMaxRounds = 1;
		}

		// A non-positive decay time divides by zero in the energy curve; a
		// non-positive radius makes every blast a point that catches nobody.
		if (_bloomDecayTime <= 0.0f) {
			REX::WARN("[Config] Bloom fDecayTime must be > 0; got {}. Using 0.85.", _bloomDecayTime);
			_bloomDecayTime = 0.85f;
		}
		if (_bloomRadius <= 0.0f) {
			REX::WARN("[Config] Bloom fRadius must be > 0; got {}. Using 180.", _bloomRadius);
			_bloomRadius = 180.0f;
		}
		if (_bloomSpeed <= 0.0f) {
			REX::WARN("[Config] Bloom fSpeed must be > 0; got {}. Using 1900.", _bloomSpeed);
			_bloomSpeed = 1900.0f;
		}
		// A cap below the starting radius would shrink the bolt on launch.
		_bloomMaxRadius = std::max(_bloomMaxRadius, _bloomRadius);
		// At 1.0 the bolt is out the instant it is cast; at 0.0 it never goes
		// out at all and only range can stop it.
		_bloomFizzleFraction = std::clamp(_bloomFizzleFraction, 0.0f, 0.95f);
		if (_bloomMaxInFlight < 1) {
			_bloomMaxInFlight = 1;
		}
		// Out-of-order thresholds would make the middle tier unreachable.
		if (_bloomLargeRadius < _bloomMediumRadius) {
			std::swap(_bloomLargeRadius, _bloomMediumRadius);
		}

		_flightEnabled = ini.GetBool("Flight", "bEnabled", _flightEnabled);
		_flightMass = ini.GetFloat("Flight", "fMass", _flightMass);
		_flightSpeed = ini.GetFloat("Flight", "fSpeed", _flightSpeed);
		_flightRadius = ini.GetFloat("Flight", "fRadius", _flightRadius);
		_flightDrag = ini.GetFloat("Flight", "fDrag", _flightDrag);
		_flightMinSpeed = ini.GetFloat("Flight", "fMinSpeed", _flightMinSpeed);
		_flightMaxRange = ini.GetFloat("Flight", "fMaxRange", _flightMaxRange);
		_flightLifetime = ini.GetFloat("Flight", "fLifetime", _flightLifetime);
		_flightLaunchHeight = ini.GetFloat("Flight", "fLaunchHeight", _flightLaunchHeight);
		_flightEnergyToDamage = ini.GetFloat("Flight", "fEnergyToDamage", _flightEnergyToDamage);
		_flightEnergyToShove = ini.GetFloat("Flight", "fEnergyToShove", _flightEnergyToShove);
		_flightMaxDamage = ini.GetFloat("Flight", "fMaxDamage", _flightMaxDamage);
		_flightHitCooldown = ini.GetFloat("Flight", "fHitCooldown", _flightHitCooldown);
		_flightHurtsCaster = ini.GetBool("Flight", "bHurtsCaster", _flightHurtsCaster);
		_flightBurstSpread = ini.GetFloat("Flight", "fBurstSpread", _flightBurstSpread);
		_flightMaxInFlight = static_cast<std::size_t>(
			ini.GetUInt("Flight", "uMaxInFlight", _flightMaxInFlight));
		_flightSpiralRadius = ini.GetFloat("Flight", "fSpiralRadius", _flightSpiralRadius);
		_flightSpiralRate = ini.GetFloat("Flight", "fSpiralRate", _flightSpiralRate);
		_flightHomingTurnRate = ini.GetFloat("Flight", "fHomingTurnRate", _flightHomingTurnRate);
		_flightHomingRange = ini.GetFloat("Flight", "fHomingRange", _flightHomingRange);
		_flightOrbitRadius = ini.GetFloat("Flight", "fOrbitRadius", _flightOrbitRadius);
		_flightOrbitRate = ini.GetFloat("Flight", "fOrbitRate", _flightOrbitRate);
		_flightPierces = static_cast<std::uint32_t>(
			ini.GetUInt("Flight", "uPierces", _flightPierces));
		_flightPierceLoss = ini.GetFloat("Flight", "fPierceLoss", _flightPierceLoss);
		_flightBounces = static_cast<std::uint32_t>(
			ini.GetUInt("Flight", "uBounces", _flightBounces));
		_flightRestitution = ini.GetFloat("Flight", "fRestitution", _flightRestitution);
		_flightBounceRange = ini.GetFloat("Flight", "fBounceRange", _flightBounceRange);
		_flightClusterCount = static_cast<std::uint32_t>(
			ini.GetUInt("Flight", "uClusterCount", _flightClusterCount));
		_flightClusterSpread = ini.GetFloat("Flight", "fClusterSpread", _flightClusterSpread);
		_flightClusterLifetime = ini.GetFloat("Flight", "fClusterLifetime", _flightClusterLifetime);
		_flightShatterFragments = static_cast<std::uint32_t>(
			ini.GetUInt("Flight", "uShatterFragments", _flightShatterFragments));
		_flightShatterStress = ini.GetFloat("Flight", "fShatterStress", _flightShatterStress);
		_flightShatterSnap = ini.GetFloat("Flight", "fShatterSnap", _flightShatterSnap);
		_flightShatterPen = ini.GetFloat("Flight", "fShatterPen", _flightShatterPen);

		_vineOrbEnabled = ini.GetBool("VineOrb", "bEnabled", _vineOrbEnabled);
		_vineOrbHoldToCharge = ini.GetBool("VineOrb", "bHoldToCharge", _vineOrbHoldToCharge);
		_vineOrbChargeGrace = ini.GetFloat("VineOrb", "fChargeGrace", _vineOrbChargeGrace);
		_vineOrbMaxCharge = ini.GetFloat("VineOrb", "fMaxCharge", _vineOrbMaxCharge);
		_vineOrbEssencePerSecond = ini.GetFloat("VineOrb", "fEssencePerSecond", _vineOrbEssencePerSecond);
		_vineOrbPotentialPerSecond = ini.GetFloat("VineOrb", "fPotentialPerSecond", _vineOrbPotentialPerSecond);
		_vineOrbFragileDurability = ini.GetFloat("VineOrb", "fFragileDurability", _vineOrbFragileDurability);
		_vineOrbPressureStress = ini.GetFloat("VineOrb", "fPressureStress", _vineOrbPressureStress);
		_vineOrbVineCount = static_cast<std::uint32_t>(
			ini.GetUInt("VineOrb", "uVineCount", _vineOrbVineCount));
		_vineOrbShellCount = static_cast<std::uint32_t>(
			ini.GetUInt("VineOrb", "uShellCount", _vineOrbShellCount));
		_vineOrbVineSeek = ini.GetFloat("VineOrb", "fVineSeek", _vineOrbVineSeek);
		_vineOrbVineLatch = ini.GetFloat("VineOrb", "fVineLatch", _vineOrbVineLatch);
		_vineOrbVineBind = ini.GetFloat("VineOrb", "fVineBind", _vineOrbVineBind);
		_vineOrbReleaseSpeed = ini.GetFloat("VineOrb", "fReleaseSpeed", _vineOrbReleaseSpeed);
		_vineOrbHitRadius = ini.GetFloat("VineOrb", "fHitRadius", _vineOrbHitRadius);
		_vineOrbSprayMass = ini.GetFloat("VineOrb", "fSprayMass", _vineOrbSprayMass);
		_vineOrbSpraySpeedMul = ini.GetFloat("VineOrb", "fSpraySpeedMul", _vineOrbSpraySpeedMul);
		_vineOrbForwardBias = ini.GetFloat("VineOrb", "fForwardBias", _vineOrbForwardBias);
		_vineOrbPuddleMass = ini.GetFloat("VineOrb", "fPuddleMass", _vineOrbPuddleMass);
		_vineOrbConstrictImpulse = ini.GetFloat("VineOrb", "fConstrictImpulse", _vineOrbConstrictImpulse);
		_vineOrbConstrictDuration = ini.GetFloat("VineOrb", "fConstrictDuration", _vineOrbConstrictDuration);
		_vineOrbMaxDamage = ini.GetFloat("VineOrb", "fMaxDamage", _vineOrbMaxDamage);
		_vineOrbFriendlySprayMul = ini.GetFloat("VineOrb", "fFriendlySprayMul", _vineOrbFriendlySprayMul);
		_vineOrbPayloadMaterial = ini.GetString("VineOrb", "sPayloadMaterial", _vineOrbPayloadMaterial);
		_vineOrbGasMaterial = ini.GetString("VineOrb", "sGasMaterial", _vineOrbGasMaterial);
		_vineOrbGasMass = ini.GetFloat("VineOrb", "fGasMass", _vineOrbGasMass);
		_vineOrbHurtsCaster = ini.GetBool("VineOrb", "bHurtsCaster", _vineOrbHurtsCaster);
		_vineOrbMaxLive = static_cast<std::size_t>(ini.GetUInt("VineOrb", "uMaxLive", _vineOrbMaxLive));
		_vineOrbVineCount = std::clamp(_vineOrbVineCount, 2u, 12u);
		_vineOrbShellCount = std::clamp(_vineOrbShellCount, 2u, 12u);
		_vineOrbChargeGrace = std::max(0.05f, _vineOrbChargeGrace);
		_vineOrbMaxCharge = std::max(0.2f, _vineOrbMaxCharge);
		_vineOrbForwardBias = std::clamp(_vineOrbForwardBias, 0.0f, 1.0f);
		_vineOrbFriendlySprayMul = std::clamp(_vineOrbFriendlySprayMul, 0.0f, 1.0f);
		if (_vineOrbMaxLive < 1) {
			_vineOrbMaxLive = 1;
		}

		_dragonBreathEnabled = ini.GetBool("DragonBreath", "bEnabled", _dragonBreathEnabled);
		_dragonBreathHoldToCharge = ini.GetBool("DragonBreath", "bHoldToCharge", _dragonBreathHoldToCharge);
		_dragonBreathChargeGrace = ini.GetFloat("DragonBreath", "fChargeGrace", _dragonBreathChargeGrace);
		_dragonBreathMaxCharge = ini.GetFloat("DragonBreath", "fMaxCharge", _dragonBreathMaxCharge);
		_dragonBreathEssencePerSecond = ini.GetFloat("DragonBreath", "fEssencePerSecond", _dragonBreathEssencePerSecond);
		_dragonBreathSustainEssence = ini.GetFloat("DragonBreath", "fSustainEssence", _dragonBreathSustainEssence);
		_dragonBreathPotentialPerSecond = ini.GetFloat("DragonBreath", "fPotentialPerSecond", _dragonBreathPotentialPerSecond);
		_dragonBreathDurability = ini.GetFloat("DragonBreath", "fDurability", _dragonBreathDurability);
		_dragonBreathPressureStress = ini.GetFloat("DragonBreath", "fPressureStress", _dragonBreathPressureStress);
		_dragonBreathEmitStress = ini.GetFloat("DragonBreath", "fEmitStress", _dragonBreathEmitStress);
		_dragonBreathImpactStress = ini.GetFloat("DragonBreath", "fImpactStress", _dragonBreathImpactStress);
		_dragonBreathLaunchHeight = ini.GetFloat("DragonBreath", "fLaunchHeight", _dragonBreathLaunchHeight);
		_dragonBreathConeSpread = ini.GetFloat("DragonBreath", "fConeSpread", _dragonBreathConeSpread);
		_dragonBreathRange = ini.GetFloat("DragonBreath", "fRange", _dragonBreathRange);
		_dragonBreathMass = ini.GetFloat("DragonBreath", "fMass", _dragonBreathMass);
		_dragonBreathSpeed = ini.GetFloat("DragonBreath", "fSpeed", _dragonBreathSpeed);
		_dragonBreathRadius = ini.GetFloat("DragonBreath", "fRadius", _dragonBreathRadius);
		_dragonBreathDrag = ini.GetFloat("DragonBreath", "fDrag", _dragonBreathDrag);
		_dragonBreathEmitInterval = ini.GetFloat("DragonBreath", "fEmitInterval", _dragonBreathEmitInterval);
		_dragonBreathParticlesPerTick = static_cast<std::uint32_t>(
			ini.GetUInt("DragonBreath", "uParticlesPerTick", _dragonBreathParticlesPerTick));
		_dragonBreathMaxParticles = static_cast<std::size_t>(
			ini.GetUInt("DragonBreath", "uMaxParticles", static_cast<std::uint64_t>(_dragonBreathMaxParticles)));
		_dragonBreathBurstDuration = ini.GetFloat("DragonBreath", "fBurstDuration", _dragonBreathBurstDuration);
		_dragonBreathBurstRateMul = ini.GetFloat("DragonBreath", "fBurstRateMul", _dragonBreathBurstRateMul);
		_dragonBreathBurstSpeedMul = ini.GetFloat("DragonBreath", "fBurstSpeedMul", _dragonBreathBurstSpeedMul);
		_dragonBreathEnergyToDamage = ini.GetFloat("DragonBreath", "fEnergyToDamage", _dragonBreathEnergyToDamage);
		_dragonBreathEnergyToShove = ini.GetFloat("DragonBreath", "fEnergyToShove", _dragonBreathEnergyToShove);
		_dragonBreathMaxDamage = ini.GetFloat("DragonBreath", "fMaxDamage", _dragonBreathMaxDamage);
		_dragonBreathKnockdownImpulse = ini.GetFloat("DragonBreath", "fKnockdownImpulse", _dragonBreathKnockdownImpulse);
		_dragonBreathHitCooldown = ini.GetFloat("DragonBreath", "fHitCooldown", _dragonBreathHitCooldown);
		_dragonBreathSafeEnergyCap = ini.GetFloat("DragonBreath", "fSafeEnergyCap", _dragonBreathSafeEnergyCap);
		_dragonBreathLingerRadius = ini.GetFloat("DragonBreath", "fLingerRadius", _dragonBreathLingerRadius);
		_dragonBreathPuddleMass = ini.GetFloat("DragonBreath", "fPuddleMass", _dragonBreathPuddleMass);
		_dragonBreathPayloadMaterial = ini.GetString("DragonBreath", "sPayloadMaterial", _dragonBreathPayloadMaterial);
		_dragonBreathHurtsCaster = ini.GetBool("DragonBreath", "bHurtsCaster", _dragonBreathHurtsCaster);
		_dragonBreathSafeMode = ini.GetBool("DragonBreath", "bSafeMode", _dragonBreathSafeMode);
		_dragonBreathTriggersOnFriendly = ini.GetBool("DragonBreath", "bTriggersOnFriendly", _dragonBreathTriggersOnFriendly);
		_dragonBreathFriendlyDamage = ini.GetFloat("DragonBreath", "fFriendlyDamage", _dragonBreathFriendlyDamage);
		_dragonBreathCasterDamage = ini.GetFloat("DragonBreath", "fCasterDamage", _dragonBreathCasterDamage);
		_dragonBreathNeutralDamage = ini.GetFloat("DragonBreath", "fNeutralDamage", _dragonBreathNeutralDamage);
		_dragonBreathFriendlyShove = ini.GetFloat("DragonBreath", "fFriendlyShove", _dragonBreathFriendlyShove);
		_dragonBreathCasterShove = ini.GetFloat("DragonBreath", "fCasterShove", _dragonBreathCasterShove);
		_dragonBreathNeutralShove = ini.GetFloat("DragonBreath", "fNeutralShove", _dragonBreathNeutralShove);
		_dragonBreathMaxLive = static_cast<std::size_t>(
			ini.GetUInt("DragonBreath", "uMaxLive", _dragonBreathMaxLive));
		_dragonBreathCoreDps = ini.GetFloat("DragonBreath", "fCoreDps", _dragonBreathCoreDps);
		_dragonBreathShearDps = ini.GetFloat("DragonBreath", "fShearDps", _dragonBreathShearDps);
		_dragonBreathIgniteChance = ini.GetFloat("DragonBreath", "fIgniteChance", _dragonBreathIgniteChance);
		_dragonBreathHeatPerSecond = ini.GetFloat("DragonBreath", "fHeatPerSecond", _dragonBreathHeatPerSecond);
		_dragonBreathChargeHeatMul = ini.GetFloat("DragonBreath", "fChargeHeatMul", _dragonBreathChargeHeatMul);
		_dragonBreathStreamHeatCap = ini.GetFloat("DragonBreath", "fStreamHeatCap", _dragonBreathStreamHeatCap);
		_dragonBreathCoreSpreadMul = ini.GetFloat("DragonBreath", "fCoreSpreadMul", _dragonBreathCoreSpreadMul);
		_dragonBreathSweepImpulse = ini.GetFloat("DragonBreath", "fSweepImpulse", _dragonBreathSweepImpulse);
		_dragonBreathPlantHazard = ini.GetBool("DragonBreath", "bPlantHazard", _dragonBreathPlantHazard);
		_dragonBreathVacuumPressure = ini.GetFloat("DragonBreath", "fVacuumPressure", _dragonBreathVacuumPressure);
		_dragonBreathVacuumRangeMul = ini.GetFloat("DragonBreath", "fVacuumRangeMul", _dragonBreathVacuumRangeMul);
		_dragonBreathVacuumPersistMul = ini.GetFloat("DragonBreath", "fVacuumPersistMul", _dragonBreathVacuumPersistMul);
		_dragonBreathChargeGrace = std::max(0.05f, _dragonBreathChargeGrace);
		_dragonBreathMaxCharge = std::max(0.2f, _dragonBreathMaxCharge);
		_dragonBreathConeSpread = std::clamp(_dragonBreathConeSpread, 0.08f, 1.2f);
		_dragonBreathRange = std::max(200.0f, _dragonBreathRange);
		_dragonBreathCoreDps = std::max(0.0f, _dragonBreathCoreDps);
		_dragonBreathShearDps = std::max(0.0f, _dragonBreathShearDps);
		_dragonBreathIgniteChance = std::clamp(_dragonBreathIgniteChance, 0.0f, 4.0f);
		_dragonBreathHeatPerSecond = std::max(0.0f, _dragonBreathHeatPerSecond);
		_dragonBreathChargeHeatMul = std::clamp(_dragonBreathChargeHeatMul, 0.0f, 1.0f);
		_dragonBreathStreamHeatCap = std::max(0.0f, _dragonBreathStreamHeatCap);
		_dragonBreathCoreSpreadMul = std::clamp(_dragonBreathCoreSpreadMul, 0.08f, 1.0f);
		_dragonBreathSweepImpulse = std::max(0.0f, _dragonBreathSweepImpulse);
		_dragonBreathVacuumPressure = std::clamp(_dragonBreathVacuumPressure, 0.0f, 1.0f);
		_dragonBreathVacuumRangeMul = std::clamp(_dragonBreathVacuumRangeMul, 0.15f, 1.0f);
		_dragonBreathVacuumPersistMul = std::clamp(_dragonBreathVacuumPersistMul, 0.10f, 1.0f);
		if (_dragonBreathMass <= 0.0f) {
			_dragonBreathMass = 2.4f;
		}
		if (_dragonBreathSpeed <= 0.0f) {
			_dragonBreathSpeed = 1400.0f;
		}
		_dragonBreathEmitInterval = std::max(0.016f, _dragonBreathEmitInterval);
		if (_dragonBreathParticlesPerTick < 1) {
			_dragonBreathParticlesPerTick = 1;
		}
		if (_dragonBreathMaxParticles < 8) {
			_dragonBreathMaxParticles = 8;
		}
		_dragonBreathFriendlyDamage = std::clamp(_dragonBreathFriendlyDamage, 0.0f, 1.0f);
		_dragonBreathCasterDamage = std::clamp(_dragonBreathCasterDamage, 0.0f, 1.0f);
		_dragonBreathNeutralDamage = std::clamp(_dragonBreathNeutralDamage, 0.0f, 1.0f);
		_dragonBreathFriendlyShove = std::clamp(_dragonBreathFriendlyShove, 0.0f, 1.0f);
		_dragonBreathCasterShove = std::clamp(_dragonBreathCasterShove, 0.0f, 1.0f);
		_dragonBreathNeutralShove = std::clamp(_dragonBreathNeutralShove, 0.0f, 1.0f);
		if (_dragonBreathMaxLive < 1) {
			_dragonBreathMaxLive = 1;
		}

		_flameLanceEnabled = ini.GetBool("FlameLance", "bEnabled", _flameLanceEnabled);
		_flameLanceHoldToCharge = ini.GetBool("FlameLance", "bHoldToCharge", _flameLanceHoldToCharge);
		_flameLanceLaunchHeight = ini.GetFloat("FlameLance", "fLaunchHeight", _flameLanceLaunchHeight);
		_flameLanceMaxCharge = ini.GetFloat("FlameLance", "fMaxCharge", _flameLanceMaxCharge);
		_flameLanceMinCharge = ini.GetFloat("FlameLance", "fMinCharge", _flameLanceMinCharge);
		_flameLanceChargeGrace = ini.GetFloat("FlameLance", "fChargeGrace", _flameLanceChargeGrace);
		_flameLancePotentialPerSecond = ini.GetFloat("FlameLance", "fPotentialPerSecond", _flameLancePotentialPerSecond);
		_flameLanceEssencePerSecond = ini.GetFloat("FlameLance", "fEssencePerSecond", _flameLanceEssencePerSecond);
		_flameLanceThrowSpeed = ini.GetFloat("FlameLance", "fThrowSpeed", _flameLanceThrowSpeed);
		_flameLanceMinSpeed = ini.GetFloat("FlameLance", "fMinSpeed", _flameLanceMinSpeed);
		_flameLanceMass = ini.GetFloat("FlameLance", "fMass", _flameLanceMass);
		_flameLanceHitRadius = ini.GetFloat("FlameLance", "fHitRadius", _flameLanceHitRadius);
		_flameLanceRange = ini.GetFloat("FlameLance", "fRange", _flameLanceRange);
		_flameLanceGroundDrop = ini.GetFloat("FlameLance", "fGroundDrop", _flameLanceGroundDrop);
		_flameLanceGravity = ini.GetFloat("FlameLance", "fGravity", _flameLanceGravity);
		_flameLanceEnergyToDamage = ini.GetFloat("FlameLance", "fEnergyToDamage", _flameLanceEnergyToDamage);
		_flameLanceEnergyToShove = ini.GetFloat("FlameLance", "fEnergyToShove", _flameLanceEnergyToShove);
		_flameLanceMaxDamage = ini.GetFloat("FlameLance", "fMaxDamage", _flameLanceMaxDamage);
		_flameLanceImpactRadius = ini.GetFloat("FlameLance", "fImpactRadius", _flameLanceImpactRadius);
		_flameLanceTrailInterval = ini.GetFloat("FlameLance", "fTrailInterval", _flameLanceTrailInterval);
		_flameLanceTrailCount = static_cast<std::uint32_t>(
			ini.GetUInt("FlameLance", "uTrailCount", _flameLanceTrailCount));
		_flameLanceConvectionLift = ini.GetFloat("FlameLance", "fConvectionLift", _flameLanceConvectionLift);
		_flameLanceTurbulence = ini.GetFloat("FlameLance", "fTurbulence", _flameLanceTurbulence);
		_flameLanceSmokeChance = ini.GetFloat("FlameLance", "fSmokeChance", _flameLanceSmokeChance);
		_flameLanceResidueMass = ini.GetFloat("FlameLance", "fResidueMass", _flameLanceResidueMass);
		_flameLanceCoreSpeed = ini.GetFloat("FlameLance", "fCoreSpeed", _flameLanceCoreSpeed);
		_flameLanceBodySpeed = ini.GetFloat("FlameLance", "fBodySpeed", _flameLanceBodySpeed);
		_flameLanceInstabilityGain = ini.GetFloat("FlameLance", "fInstabilityGain", _flameLanceInstabilityGain);
		_flameLanceWorldEnergyScale = ini.GetFloat("FlameLance", "fWorldEnergyScale", _flameLanceWorldEnergyScale);
		_flameLanceDurability = ini.GetFloat("FlameLance", "fDurability", _flameLanceDurability);
		_flameLancePayloadMaterial = ini.GetString("FlameLance", "sPayloadMaterial", _flameLancePayloadMaterial);
		_flameLanceHurtsCaster = ini.GetBool("FlameLance", "bHurtsCaster", _flameLanceHurtsCaster);
		_flameLanceSafeMode = ini.GetBool("FlameLance", "bSafeMode", _flameLanceSafeMode);
		_flameLanceTriggersOnFriendly = ini.GetBool("FlameLance", "bTriggersOnFriendly", _flameLanceTriggersOnFriendly);
		_flameLanceFriendlyDamage = ini.GetFloat("FlameLance", "fFriendlyDamage", _flameLanceFriendlyDamage);
		_flameLanceCasterDamage = ini.GetFloat("FlameLance", "fCasterDamage", _flameLanceCasterDamage);
		_flameLanceNeutralDamage = ini.GetFloat("FlameLance", "fNeutralDamage", _flameLanceNeutralDamage);
		_flameLanceFriendlyShove = ini.GetFloat("FlameLance", "fFriendlyShove", _flameLanceFriendlyShove);
		_flameLanceCasterShove = ini.GetFloat("FlameLance", "fCasterShove", _flameLanceCasterShove);
		_flameLanceNeutralShove = ini.GetFloat("FlameLance", "fNeutralShove", _flameLanceNeutralShove);
		_flameLanceMaxLive = static_cast<std::size_t>(
			ini.GetUInt("FlameLance", "uMaxLive", _flameLanceMaxLive));
		_flameLanceMaxCharge = std::max(0.2f, _flameLanceMaxCharge);
		_flameLanceMinCharge = std::clamp(_flameLanceMinCharge, 0.05f, _flameLanceMaxCharge);
		_flameLanceThrowSpeed = std::max(400.0f, _flameLanceThrowSpeed);
		_flameLanceMinSpeed = std::clamp(_flameLanceMinSpeed, 50.0f, _flameLanceThrowSpeed * 0.5f);
		_flameLanceMass = std::max(4.0f, _flameLanceMass);
		_flameLanceHitRadius = std::max(20.0f, _flameLanceHitRadius);
		_flameLanceRange = std::max(600.0f, _flameLanceRange);
		_flameLanceTrailInterval = std::max(0.03f, _flameLanceTrailInterval);
		_flameLanceTrailCount = std::clamp(_flameLanceTrailCount, 1u, 12u);
		_flameLanceConvectionLift = std::clamp(_flameLanceConvectionLift, 0.0f, 2.0f);
		_flameLanceTurbulence = std::clamp(_flameLanceTurbulence, 0.0f, 2.0f);
		_flameLanceSmokeChance = std::clamp(_flameLanceSmokeChance, 0.0f, 1.0f);
		_flameLanceResidueMass = std::max(0.0f, _flameLanceResidueMass);
		_flameLanceCoreSpeed = std::max(0.4f, _flameLanceCoreSpeed);
		_flameLanceBodySpeed = std::max(0.3f, _flameLanceBodySpeed);
		_flameLanceFriendlyDamage = std::clamp(_flameLanceFriendlyDamage, 0.0f, 1.0f);
		_flameLanceCasterDamage = std::clamp(_flameLanceCasterDamage, 0.0f, 1.0f);
		_flameLanceNeutralDamage = std::clamp(_flameLanceNeutralDamage, 0.0f, 1.0f);
		if (_flameLanceMaxLive < 1) {
			_flameLanceMaxLive = 1;
		}

		_fluxEnabled = ini.GetBool("Flux", "bEnabled", _fluxEnabled);
		_fluxEnergyToDamage = ini.GetFloat("Flux", "fEnergyToDamage", _fluxEnergyToDamage);
		_fluxEnergyToShove = ini.GetFloat("Flux", "fEnergyToShove", _fluxEnergyToShove);
		_fluxMaxDamage = ini.GetFloat("Flux", "fMaxDamage", _fluxMaxDamage);
		_fluxMaxLive = static_cast<std::size_t>(ini.GetUInt("Flux", "uMaxLive", _fluxMaxLive));
		_fluxProfilesFile = ini.GetString("Flux", "sProfiles", _fluxProfilesFile);
		if (_fluxMaxLive < 1) {
			_fluxMaxLive = 1;
		}

		_magitechEnabled = ini.GetBool("Magitech", "bEnabled", _magitechEnabled);
		_magitechModifiersFile = ini.GetString("Magitech", "sModifiers", _magitechModifiersFile);
		_magitechManaPerShot = ini.GetFloat("Magitech", "fManaPerShot", _magitechManaPerShot);
		_magitechMinEssence = ini.GetFloat("Magitech", "fMinEssence", _magitechMinEssence);
		_magitechHeatPerShot = ini.GetFloat("Magitech", "fHeatPerShot", _magitechHeatPerShot);
		_magitechMk2HeatMul = ini.GetFloat("Magitech", "fMk2HeatMul", _magitechMk2HeatMul);
		_magitechMk3HeatMul = ini.GetFloat("Magitech", "fMk3HeatMul", _magitechMk3HeatMul);
		_magitechFlamelordHeatMul = ini.GetFloat("Magitech", "fFlamelordHeatMul", _magitechFlamelordHeatMul);
		_magitechManaPerShot = std::max(0.0f, _magitechManaPerShot);
		_magitechMinEssence = std::max(0.0f, _magitechMinEssence);
		_magitechHeatPerShot = std::max(0.0f, _magitechHeatPerShot);
		_magitechMk2HeatMul = std::clamp(_magitechMk2HeatMul, 0.05f, 4.0f);
		_magitechMk3HeatMul = std::clamp(_magitechMk3HeatMul, 0.05f, 4.0f);
		_magitechFlamelordHeatMul = std::clamp(_magitechFlamelordHeatMul, 0.05f, 4.0f);

		_magitechMechEnabled = ini.GetBool("MagitechMech", "bEnabled", _magitechMechEnabled);
		_magitechMechFile = ini.GetString("MagitechMech", "sMechs", _magitechMechFile);
		_magitechMechCycleKey = static_cast<std::uint32_t>(
			ini.GetUInt("MagitechMech", "uCycleKey", _magitechMechCycleKey));
		_magitechMechAbility1Key = static_cast<std::uint32_t>(
			ini.GetUInt("MagitechMech", "uAbility1", _magitechMechAbility1Key));
		_magitechMechAbility2Key = static_cast<std::uint32_t>(
			ini.GetUInt("MagitechMech", "uAbility2", _magitechMechAbility2Key));
		_magitechMechAbility3Key = static_cast<std::uint32_t>(
			ini.GetUInt("MagitechMech", "uAbility3", _magitechMechAbility3Key));
		_magitechMechBleedThrough = ini.GetFloat("MagitechMech", "fBleedThrough", _magitechMechBleedThrough);
		_magitechMechCockpitSeal = ini.GetBool("MagitechMech", "bCockpitSeal", _magitechMechCockpitSeal);
		_magitechMechO2ToHull = ini.GetFloat("MagitechMech", "fO2ToHull", _magitechMechO2ToHull);
		_magitechMechEnvToHull = ini.GetFloat("MagitechMech", "fEnvToHull", _magitechMechEnvToHull);
		_magitechMechCo2ToHull = ini.GetFloat("MagitechMech", "fCo2ToHull", _magitechMechCo2ToHull);
		_magitechMechBleedThrough = std::clamp(_magitechMechBleedThrough, 0.0f, 1.0f);
		_magitechMechO2ToHull = std::clamp(_magitechMechO2ToHull, 0.0f, 8.0f);
		_magitechMechEnvToHull = std::clamp(_magitechMechEnvToHull, 0.0f, 8.0f);
		_magitechMechCo2ToHull = std::clamp(_magitechMechCo2ToHull, 0.0f, 8.0f);

		// A massless or motionless round carries no energy at all, so its every
		// hit would read as the spell silently doing nothing.
		if (_flightMass <= 0.0f) {
			REX::WARN("[Config] Flight fMass must be > 0; got {}. Using 40.", _flightMass);
			_flightMass = 40.0f;
		}
		if (_flightSpeed <= 0.0f) {
			REX::WARN("[Config] Flight fSpeed must be > 0; got {}. Using 2200.", _flightSpeed);
			_flightSpeed = 2200.0f;
		}
		if (_flightRadius <= 0.0f) {
			REX::WARN("[Config] Flight fRadius must be > 0; got {}. Using 45.", _flightRadius);
			_flightRadius = 45.0f;
		}
		// A cutoff at or above the launch speed would retire the round on its
		// first tick, before it had travelled anywhere.
		_flightMinSpeed = std::clamp(_flightMinSpeed, 0.0f, _flightSpeed * 0.9f);
		// At 1.0 a pierce round stops dead in the first body it touches, which
		// is the one thing a pierce round must not do.
		_flightPierceLoss = std::clamp(_flightPierceLoss, 0.0f, 0.95f);
		// Above 1.0 a ricochet would leave faster than it arrived, which would
		// let a bounce chain manufacture energy out of nothing.
		_flightRestitution = std::clamp(_flightRestitution, 0.05f, 1.0f);
		if (_flightClusterCount < 2) {
			_flightClusterCount = 2;
		}
		_flightShatterFragments = std::clamp(_flightShatterFragments, 6u, 24u);
		if (_flightShatterStress <= 0.0f) {
			_flightShatterStress = 4.0e-7f;
		}
		_flightShatterSnap = std::clamp(_flightShatterSnap, 0.25f, 2.0f);
		_flightShatterPen = std::clamp(_flightShatterPen, 0.8f, 2.5f);
		if (_flightMaxInFlight < 1) {
			_flightMaxInFlight = 1;
		}

		_waveEnabled = ini.GetBool("Wave", "bEnabled", _waveEnabled);
		_waveLaunchHeight = ini.GetFloat("Wave", "fLaunchHeight", _waveLaunchHeight);
		_waveEnergyToDamage = ini.GetFloat("Wave", "fEnergyToDamage", _waveEnergyToDamage);
		_waveEnergyToShove = ini.GetFloat("Wave", "fEnergyToShove", _waveEnergyToShove);
		_waveMaxDamage = ini.GetFloat("Wave", "fMaxDamage", _waveMaxDamage);
		_waveHurtsCaster = ini.GetBool("Wave", "bHurtsCaster", _waveHurtsCaster);
		_waveMaxLive = static_cast<std::size_t>(ini.GetUInt("Wave", "uMaxLive", _waveMaxLive));
		_waveBeamPower = ini.GetFloat("Wave", "fBeamPower", _waveBeamPower);
		_waveBeamLength = ini.GetFloat("Wave", "fBeamLength", _waveBeamLength);
		_waveBeamRadius = ini.GetFloat("Wave", "fBeamRadius", _waveBeamRadius);
		_waveBeamDuration = ini.GetFloat("Wave", "fBeamDuration", _waveBeamDuration);
		_waveHoldToChannel = ini.GetBool("Wave", "bHoldToChannel", _waveHoldToChannel);
		_waveBeamMinDuration = ini.GetFloat("Wave", "fBeamMinDuration", _waveBeamMinDuration);
		_waveBeamReleaseGrace = ini.GetFloat("Wave", "fBeamReleaseGrace", _waveBeamReleaseGrace);
		_waveBeamTickInterval = ini.GetFloat("Wave", "fBeamTickInterval", _waveBeamTickInterval);
		_waveBeamEssence = ini.GetFloat("Wave", "fBeamEssencePerSecond", _waveBeamEssence);
		_waveBeamPull = ini.GetFloat("Wave", "fBeamPull", _waveBeamPull);
		_waveBeamPush = ini.GetFloat("Wave", "fBeamPush", _waveBeamPush);
		_waveBeamStop = ini.GetFloat("Wave", "fBeamStopRange", _waveBeamStop);
		_wavePulseEnergy = ini.GetFloat("Wave", "fPulseEnergy", _wavePulseEnergy);
		_wavePulseSpeed = ini.GetFloat("Wave", "fPulseSpeed", _wavePulseSpeed);
		_wavePulseStartRadius = ini.GetFloat("Wave", "fPulseStartRadius", _wavePulseStartRadius);
		_wavePulseMaxRadius = ini.GetFloat("Wave", "fPulseMaxRadius", _wavePulseMaxRadius);

		if (_waveBeamLength <= 0.0f) {
			REX::WARN("[Config] Wave fBeamLength must be > 0; got {}. Using 2600.", _waveBeamLength);
			_waveBeamLength = 2600.0f;
		}
		if (_waveBeamRadius <= 0.0f) {
			REX::WARN("[Config] Wave fBeamRadius must be > 0; got {}. Using 70.", _waveBeamRadius);
			_waveBeamRadius = 70.0f;
		}
		// The beam's element is a discrete cast, so the interval has the same
		// floor as a field's payload and for the same reason: below it, one
		// spell dispatch per frame.
		if (_waveBeamTickInterval < 0.05f) {
			REX::WARN(
				"[Config] Wave fBeamTickInterval must be >= 0.05; got {}. Using 0.25.",
				_waveBeamTickInterval);
			_waveBeamTickInterval = 0.25f;
		}
		if (_waveBeamDuration < 0.0f) {
			_waveBeamDuration = 0.0f;
		}
		if (_waveBeamMinDuration < 0.0f) {
			_waveBeamMinDuration = 0.0f;
		}
		if (_waveBeamReleaseGrace < 0.05f) {
			_waveBeamReleaseGrace = 0.05f;
		}
		if (_waveBeamEssence < 0.0f) {
			_waveBeamEssence = 0.0f;
		}
		if (_waveBeamPull < 0.0f) {
			_waveBeamPull = 0.0f;
		}
		if (_waveBeamPush < 0.0f) {
			_waveBeamPush = 0.0f;
		}
		if (_waveBeamStop < 0.0f) {
			_waveBeamStop = 0.0f;
		}
		if (_wavePulseSpeed <= 0.0f) {
			REX::WARN("[Config] Wave fPulseSpeed must be > 0; got {}. Using 900.", _wavePulseSpeed);
			_wavePulseSpeed = 900.0f;
		}
		// The start radius is the reference the inverse-square dilution is
		// measured against, so a zero would divide the whole falloff by zero.
		if (_wavePulseStartRadius <= 1.0f) {
			REX::WARN(
				"[Config] Wave fPulseStartRadius must be > 1; got {}. Using 140.",
				_wavePulseStartRadius);
			_wavePulseStartRadius = 140.0f;
		}
		// A shell that never grows past where it started would hit its first
		// ring and then sit there until its backstop lifetime expired.
		_wavePulseMaxRadius = std::max(_wavePulseMaxRadius, _wavePulseStartRadius * 1.5f);
		if (_waveMaxLive < 1) {
			_waveMaxLive = 1;
		}

		_conductorEnabled = ini.GetBool("ConductorStream", "bEnabled", _conductorEnabled);
		_conductorEditorID = ini.GetString(
			"ConductorStream", "sEditorID", _conductorEditorID);
		_conductorLaunchHeight = ini.GetFloat(
			"ConductorStream", "fLaunchHeight", _conductorLaunchHeight);
		_conductorPower = ini.GetFloat("ConductorStream", "fPower", _conductorPower);
		_conductorLength = ini.GetFloat("ConductorStream", "fLength", _conductorLength);
		_conductorRadius = ini.GetFloat("ConductorStream", "fRadius", _conductorRadius);
		_conductorEnergyToDamage = ini.GetFloat(
			"ConductorStream", "fEnergyToDamage", _conductorEnergyToDamage);
		_conductorMaxDamage = ini.GetFloat(
			"ConductorStream", "fMaxDamage", _conductorMaxDamage);
		_conductorHurtsCaster = ini.GetBool(
			"ConductorStream", "bHurtsCaster", _conductorHurtsCaster);
		_conductorMaxLive = static_cast<std::size_t>(
			ini.GetUInt("ConductorStream", "uMaxLive", static_cast<std::uint64_t>(_conductorMaxLive)));
		_conductorHoldToChannel = ini.GetBool(
			"ConductorStream", "bHoldToChannel", _conductorHoldToChannel);
		_conductorDuration = ini.GetFloat(
			"ConductorStream", "fDuration", _conductorDuration);
		_conductorMinDuration = ini.GetFloat(
			"ConductorStream", "fMinDuration", _conductorMinDuration);
		_conductorReleaseGrace = ini.GetFloat(
			"ConductorStream", "fReleaseGrace", _conductorReleaseGrace);
		_conductorTickInterval = ini.GetFloat(
			"ConductorStream", "fTickInterval", _conductorTickInterval);
		_conductorEssence = ini.GetFloat(
			"ConductorStream", "fEssencePerSecond", _conductorEssence);
		_conductorMaxHops = static_cast<std::uint32_t>(
			ini.GetUInt("ConductorStream", "uMaxHops", _conductorMaxHops));
		_conductorHopReach = ini.GetFloat(
			"ConductorStream", "fHopReach", _conductorHopReach);
		_conductorHopDamage = ini.GetFloat(
			"ConductorStream", "fHopDamage", _conductorHopDamage);
		_conductorHopFalloff = ini.GetFloat(
			"ConductorStream", "fHopFalloff", _conductorHopFalloff);
		_conductorForkSegments = static_cast<std::uint32_t>(
			ini.GetUInt("ConductorStream", "uForkSegments", _conductorForkSegments));
		_conductorEnergyToShove = ini.GetFloat(
			"ConductorStream", "fEnergyToShove", _conductorEnergyToShove);
		_conductorNovaThreshold = ini.GetFloat(
			"ConductorStream", "fNovaThreshold", _conductorNovaThreshold);
		_conductorNovaRadius = ini.GetFloat(
			"ConductorStream", "fNovaRadius", _conductorNovaRadius);
		_conductorNovaDamage = ini.GetFloat(
			"ConductorStream", "fNovaDamage", _conductorNovaDamage);

		_arcPathSegments = static_cast<std::uint32_t>(
			ini.GetUInt("ArcPath", "uSegments", _arcPathSegments));
		_arcPathNoiseAmp = ini.GetFloat("ArcPath", "fNoiseAmp", _arcPathNoiseAmp);
		_arcPathMaxBranches = static_cast<std::uint32_t>(
			ini.GetUInt("ArcPath", "uMaxBranches", _arcPathMaxBranches));
		_arcPathMaxArcsPerFrame = static_cast<std::uint32_t>(
			ini.GetUInt("ArcPath", "uMaxArcsPerFrame", _arcPathMaxArcsPerFrame));
		_arcPathAfterglow = ini.GetFloat("ArcPath", "fAfterglow", _arcPathAfterglow);
		_arcPathConductivityGate = ini.GetFloat(
			"ArcPath", "fConductivityGate", _arcPathConductivityGate);
		_arcPathLiquidReach = ini.GetFloat("ArcPath", "fLiquidReach", _arcPathLiquidReach);
		_arcPathPoolShare = ini.GetFloat("ArcPath", "fPoolShare", _arcPathPoolShare);
		_arcPathPoolRadius = ini.GetFloat("ArcPath", "fPoolRadius", _arcPathPoolRadius);
		_arcPathInstabilityNoise = ini.GetFloat(
			"ArcPath", "fInstabilityNoise", _arcPathInstabilityNoise);
		_arcPathInstabilityBranch = ini.GetFloat(
			"ArcPath", "fInstabilityBranch", _arcPathInstabilityBranch);

		if (_conductorEditorID.empty()) {
			_conductorEditorID = "Arc_Spell_ConductorStream";
		}
		if (_conductorLength <= 0.0f) {
			_conductorLength = 2400.0f;
		}
		if (_conductorRadius <= 0.0f) {
			_conductorRadius = 90.0f;
		}
		if (_conductorTickInterval < 0.05f) {
			_conductorTickInterval = 0.09f;
		}
		if (_conductorDuration < 0.0f) {
			_conductorDuration = 0.0f;
		}
		if (_conductorMinDuration < 0.0f) {
			_conductorMinDuration = 0.0f;
		}
		if (_conductorReleaseGrace < 0.05f) {
			_conductorReleaseGrace = 0.05f;
		}
		if (_conductorEssence < 0.0f) {
			_conductorEssence = 0.0f;
		}
		_conductorMaxHops = std::clamp(_conductorMaxHops, 0u, 12u);
		_conductorHopDamage = std::clamp(_conductorHopDamage, 0.10f, 1.50f);
		_conductorHopFalloff = std::clamp(_conductorHopFalloff, 0.20f, 1.0f);
		_conductorForkSegments = std::clamp(_conductorForkSegments, 2u, 24u);
		_conductorEnergyToShove = std::clamp(_conductorEnergyToShove, 0.0f, 0.20f);
		_conductorNovaThreshold = std::clamp(_conductorNovaThreshold, 0.50f, 1.0f);
		_conductorNovaDamage = std::clamp(_conductorNovaDamage, 0.10f, 2.0f);
		if (_conductorMaxLive < 1) {
			_conductorMaxLive = 1;
		}

		_arcPathSegments = std::clamp(_arcPathSegments, 4u, 24u);
		_arcPathNoiseAmp = std::clamp(_arcPathNoiseAmp, 4.0f, 120.0f);
		_arcPathMaxBranches = std::clamp(_arcPathMaxBranches, 0u, 4u);
		_arcPathMaxArcsPerFrame = std::clamp(_arcPathMaxArcsPerFrame, 1u, 24u);
		_arcPathAfterglow = std::clamp(_arcPathAfterglow, 0.0f, 0.25f);
		_arcPathConductivityGate = std::clamp(_arcPathConductivityGate, 0.0f, 1.0f);
		_arcPathLiquidReach = std::clamp(_arcPathLiquidReach, 0.0f, 2.0f);
		_arcPathPoolShare = std::clamp(_arcPathPoolShare, 0.08f, 0.85f);
		_arcPathPoolRadius = std::clamp(_arcPathPoolRadius, 80.0f, 720.0f);
		_arcPathInstabilityNoise = std::clamp(_arcPathInstabilityNoise, 0.0f, 3.0f);
		_arcPathInstabilityBranch = std::clamp(_arcPathInstabilityBranch, 0.0f, 3.0f);

		_voltspikeEnabled = ini.GetBool("Voltspike", "bEnabled", _voltspikeEnabled);
		_voltspikeEditorID = ini.GetString("Voltspike", "sEditorID", _voltspikeEditorID);
		_voltspikeLaunchHeight = ini.GetFloat("Voltspike", "fLaunchHeight", _voltspikeLaunchHeight);
		_voltspikeMass = ini.GetFloat("Voltspike", "fMass", _voltspikeMass);
		_voltspikeSpeed = ini.GetFloat("Voltspike", "fSpeed", _voltspikeSpeed);
		_voltspikeRadius = ini.GetFloat("Voltspike", "fRadius", _voltspikeRadius);
		_voltspikeDrag = ini.GetFloat("Voltspike", "fDrag", _voltspikeDrag);
		_voltspikeEnergyToDamage = ini.GetFloat(
			"Voltspike", "fEnergyToDamage", _voltspikeEnergyToDamage);
		_voltspikeEnergyToShove = ini.GetFloat(
			"Voltspike", "fEnergyToShove", _voltspikeEnergyToShove);
		_voltspikeMaxDamage = ini.GetFloat("Voltspike", "fMaxDamage", _voltspikeMaxDamage);
		_voltspikeHurtsCaster = ini.GetBool("Voltspike", "bHurtsCaster", _voltspikeHurtsCaster);
		_voltspikeMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Voltspike", "uMaxLive", static_cast<std::uint64_t>(_voltspikeMaxLive)));
		_voltspikePierces = static_cast<std::uint32_t>(
			ini.GetUInt("Voltspike", "uPierces", _voltspikePierces));
		_voltspikePierceSpeedMul = ini.GetFloat(
			"Voltspike", "fPierceSpeedMul", _voltspikePierceSpeedMul);
		_voltspikeHitCooldown = ini.GetFloat(
			"Voltspike", "fHitCooldown", _voltspikeHitCooldown);
		_voltspikeMaxHops = static_cast<std::uint32_t>(
			ini.GetUInt("Voltspike", "uMaxHops", _voltspikeMaxHops));
		_voltspikeHopReach = ini.GetFloat("Voltspike", "fHopReach", _voltspikeHopReach);
		_voltspikeHopDamage = ini.GetFloat("Voltspike", "fHopDamage", _voltspikeHopDamage);
		_voltspikeHopFalloff = ini.GetFloat("Voltspike", "fHopFalloff", _voltspikeHopFalloff);
		if (_voltspikeEditorID.empty()) {
			_voltspikeEditorID = "Arc_Spell_Voltspike";
		}
		if (_voltspikeMass <= 0.0f) {
			_voltspikeMass = 8.0f;
		}

		_arcingBoltEditorID = ini.GetString("ArcingBolt", "sEditorID", _arcingBoltEditorID);
		_arcingBoltEnabled = ini.GetBool("ArcingBolt", "bEnabled", _arcingBoltEnabled);
		_arcingBoltLaunchHeight = ini.GetFloat("ArcingBolt", "fLaunchHeight", _arcingBoltLaunchHeight);
		_arcingBoltSpeed = ini.GetFloat("ArcingBolt", "fSpeed", _arcingBoltSpeed);
		_arcingBoltRadius = ini.GetFloat("ArcingBolt", "fRadius", _arcingBoltRadius);
		_arcingBoltConeAngle = ini.GetFloat("ArcingBolt", "fConeAngle", _arcingBoltConeAngle);
		_arcingBoltConeRange = ini.GetFloat("ArcingBolt", "fConeRange", _arcingBoltConeRange);
		_arcingBoltInitialQ = ini.GetFloat("ArcingBolt", "fInitialQ", _arcingBoltInitialQ);
		_arcingBoltCapacitance = ini.GetFloat("ArcingBolt", "fCapacitance", _arcingBoltCapacitance);
		_arcingBoltQcap = ini.GetFloat("ArcingBolt", "fQcap", _arcingBoltQcap);
		_arcingBoltTransferFraction = ini.GetFloat("ArcingBolt", "fTransferFraction", _arcingBoltTransferFraction);
		_arcingBoltPostArcDrain = ini.GetFloat("ArcingBolt", "fPostArcDrain", _arcingBoltPostArcDrain);
		_arcingBoltBaseDamage = ini.GetFloat("ArcingBolt", "fBaseDamage", _arcingBoltBaseDamage);
		_arcingBoltDamageAlpha = ini.GetFloat("ArcingBolt", "fDamageAlpha", _arcingBoltDamageAlpha);
		_arcingBoltDamageMul = ini.GetFloat("ArcingBolt", "fDamageMul", _arcingBoltDamageMul);
		_arcingBoltP0 = ini.GetFloat("ArcingBolt", "fArcP0", _arcingBoltP0);
		_arcingBoltBeta = ini.GetFloat("ArcingBolt", "fArcBeta", _arcingBoltBeta);
		_arcingBoltGamma = ini.GetFloat("ArcingBolt", "fArcGamma", _arcingBoltGamma);
		_arcingBoltVth = ini.GetFloat("ArcingBolt", "fArcVth", _arcingBoltVth);
		_arcingBoltLeakRate = ini.GetFloat("ArcingBolt", "fLeakRate", _arcingBoltLeakRate);
		_arcingBoltMaxLifetime = ini.GetFloat("ArcingBolt", "fMaxLifetime", _arcingBoltMaxLifetime);
		_arcingBoltMinQ = ini.GetFloat("ArcingBolt", "fMinQ", _arcingBoltMinQ);
		_arcingBoltHitCooldown = ini.GetFloat("ArcingBolt", "fHitCooldown", _arcingBoltHitCooldown);
		_arcingBoltActorAcceptQ = ini.GetFloat("ArcingBolt", "fActorAcceptQ", _arcingBoltActorAcceptQ);
		_arcingBoltMaxArcsPerTick = static_cast<std::uint32_t>(ini.GetUInt("ArcingBolt", "uMaxArcsPerTick", static_cast<std::uint64_t>(_arcingBoltMaxArcsPerTick)));
		_arcingBoltMaxArcsPerFrame = static_cast<std::uint32_t>(ini.GetUInt("ArcingBolt", "uMaxArcsPerFrame", static_cast<std::uint64_t>(_arcingBoltMaxArcsPerFrame)));
		_arcingBoltMaxLive = static_cast<std::size_t>(ini.GetUInt("ArcingBolt", "uMaxLive", static_cast<std::uint64_t>(_arcingBoltMaxLive)));
		_arcingBoltHurtsCaster = ini.GetBool("ArcingBolt", "bHurtsCaster", _arcingBoltHurtsCaster);
		_arcingBoltResidueShare = ini.GetFloat("ArcingBolt", "fResidueShare", _arcingBoltResidueShare);
		_arcingBoltResidueDecay = ini.GetFloat("ArcingBolt", "fResidueDecay", _arcingBoltResidueDecay);
		_arcingBoltResidueLife = ini.GetFloat("ArcingBolt", "fResidueLife", _arcingBoltResidueLife);
		_arcingBoltMaxResidues = static_cast<std::size_t>(ini.GetUInt("ArcingBolt", "uMaxResidues", static_cast<std::uint64_t>(_arcingBoltMaxResidues)));
		_arcingBoltHarvestRadius = ini.GetFloat("ArcingBolt", "fHarvestRadius", _arcingBoltHarvestRadius);
		_arcingBoltHarvestRate = ini.GetFloat("ArcingBolt", "fHarvestRate", _arcingBoltHarvestRate);
		_arcingBoltOverloadRadius = ini.GetFloat("ArcingBolt", "fOverloadRadius", _arcingBoltOverloadRadius);
		_arcingBoltOverloadMul = ini.GetFloat("ArcingBolt", "fOverloadMul", _arcingBoltOverloadMul);
		_arcingBoltDeviceBurstQ = ini.GetFloat("ArcingBolt", "fDeviceBurstQ", _arcingBoltDeviceBurstQ);
		_arcingBoltDeviceEmMul = ini.GetFloat("ArcingBolt", "fDeviceEmMul", _arcingBoltDeviceEmMul);
		_arcingBoltDeviceCooldown = ini.GetFloat("ArcingBolt", "fDeviceCooldown", _arcingBoltDeviceCooldown);
		_arcingBoltLodDistance = ini.GetFloat("ArcingBolt", "fLodDistance", _arcingBoltLodDistance);
		if (const auto raw = ini.GetString("ArcingBolt", "sInsulatedKeywords", std::string{}); !raw.empty()) {
			std::vector<std::string> parsed;
			std::size_t              at = 0;
			while (at <= raw.size()) {
				const auto comma = raw.find(',', at);
				auto       piece = std::string(Trim(raw.substr(at, comma == std::string::npos ? std::string::npos : comma - at)));
				if (!piece.empty()) {
					parsed.push_back(std::move(piece));
				}
				if (comma == std::string::npos) {
					break;
				}
				at = comma + 1;
			}
			_arcingBoltInsulated = std::move(parsed);
		}
		if (_arcingBoltEditorID.empty()) {
			_arcingBoltEditorID = "Arc_Spell_ArcingBolt";
		}
		_arcingBoltConeAngle = std::clamp(_arcingBoltConeAngle, 1.0f, 89.0f);
		_arcingBoltQcap = std::max(1.0f, _arcingBoltQcap);
		_arcingBoltInitialQ = std::clamp(_arcingBoltInitialQ, 0.0f, _arcingBoltQcap);
		_arcingBoltCapacitance = std::max(0.01f, _arcingBoltCapacitance);
		_arcingBoltTransferFraction = std::clamp(_arcingBoltTransferFraction, 0.0f, 1.0f);
		_arcingBoltResidueShare = std::clamp(_arcingBoltResidueShare, 0.0f, 1.0f);
		_arcingBoltP0 = std::clamp(_arcingBoltP0, 0.0f, 1.0f);
		_arcingBoltBeta = std::max(0.0f, _arcingBoltBeta);
		_arcingBoltLeakRate = std::max(0.0f, _arcingBoltLeakRate);
		_arcingBoltMinQ = std::max(0.01f, _arcingBoltMinQ);
		_arcingBoltMaxArcsPerTick = std::clamp<std::uint32_t>(_arcingBoltMaxArcsPerTick, 1u, 4u);
		_arcingBoltMaxArcsPerFrame = std::max<std::uint32_t>(1u, _arcingBoltMaxArcsPerFrame);
		_arcingBoltMaxLive = std::max<std::size_t>(1, _arcingBoltMaxLive);
		if (_voltspikeSpeed <= 0.0f) {
			_voltspikeSpeed = 2800.0f;
		}
		if (_voltspikeRadius <= 0.0f) {
			_voltspikeRadius = 22.0f;
		}
		_voltspikeDrag = std::clamp(_voltspikeDrag, 0.0f, 2.0f);
		_voltspikePierces = std::clamp(_voltspikePierces, 1u, 8u);
		_voltspikePierceSpeedMul = std::clamp(_voltspikePierceSpeedMul, 0.25f, 1.0f);
		_voltspikeMaxHops = std::clamp(_voltspikeMaxHops, 0u, 8u);
		_voltspikeHopDamage = std::clamp(_voltspikeHopDamage, 0.10f, 1.50f);
		_voltspikeHopFalloff = std::clamp(_voltspikeHopFalloff, 0.20f, 1.0f);
		if (_voltspikeMaxLive < 1) {
			_voltspikeMaxLive = 1;
		}

		_horrorEnabled = ini.GetBool("Horror", "bEnabled", _horrorEnabled);
		_horrorMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Horror", "uMaxLive", static_cast<std::uint64_t>(_horrorMaxLive)));
		_horrorDuration = ini.GetFloat("Horror", "fDuration", _horrorDuration);
		_horrorTickInterval = ini.GetFloat("Horror", "fTickInterval", _horrorTickInterval);
		_horrorLaunchHeight = ini.GetFloat("Horror", "fLaunchHeight", _horrorLaunchHeight);
		_horrorEnergyToDamage = ini.GetFloat("Horror", "fEnergyToDamage", _horrorEnergyToDamage);
		_horrorEnergyToShove = ini.GetFloat("Horror", "fEnergyToShove", _horrorEnergyToShove);
		_horrorMaxDamage = ini.GetFloat("Horror", "fMaxDamage", _horrorMaxDamage);
		_horrorHurtsCaster = ini.GetBool("Horror", "bHurtsCaster", _horrorHurtsCaster);
		_horrorEssence = ini.GetFloat("Horror", "fEssencePerSecond", _horrorEssence);
		_horrorDrain = ini.GetFloat("Horror", "fDrainPerSecond", _horrorDrain);
		_horrorTransfer = ini.GetFloat("Horror", "fTransferShare", _horrorTransfer);
		_horrorTendrilCount = static_cast<std::uint32_t>(
			ini.GetUInt("Horror", "uTendrilCount", _horrorTendrilCount));
		_horrorTendrilLength = ini.GetFloat("Horror", "fTendrilLength", _horrorTendrilLength);
		_horrorTendrilWrithe = ini.GetFloat("Horror", "fTendrilWrithe", _horrorTendrilWrithe);
		_horrorTendrilSeek = ini.GetFloat("Horror", "fTendrilSeek", _horrorTendrilSeek);
		_horrorTendrilLatch = ini.GetFloat("Horror", "fTendrilLatch", _horrorTendrilLatch);
		_horrorMawRadius = ini.GetFloat("Horror", "fMawRadius", _horrorMawRadius);
		_horrorMawPull = ini.GetFloat("Horror", "fMawPull", _horrorMawPull);
		_horrorEyeSpeed = ini.GetFloat("Horror", "fEyeSpeed", _horrorEyeSpeed);
		_horrorEyeBeamLength = ini.GetFloat("Horror", "fEyeBeamLength", _horrorEyeBeamLength);
		_horrorEyeBeamRadius = ini.GetFloat("Horror", "fEyeBeamRadius", _horrorEyeBeamRadius);
		_horrorMassSpeed = ini.GetFloat("Horror", "fMassSpeed", _horrorMassSpeed);
		_horrorMassRadius = ini.GetFloat("Horror", "fMassRadius", _horrorMassRadius);
		_horrorWeaveRange = ini.GetFloat("Horror", "fWeaveRange", _horrorWeaveRange);
		_horrorWeaveThreads = static_cast<std::uint32_t>(
			ini.GetUInt("Horror", "uWeaveThreads", _horrorWeaveThreads));
		_horrorWraithRadius = ini.GetFloat("Horror", "fWraithRadius", _horrorWraithRadius);
		_horrorWraithFlicker = ini.GetFloat("Horror", "fWraithFlicker", _horrorWraithFlicker);
		_horrorWraithHop = ini.GetFloat("Horror", "fWraithHop", _horrorWraithHop);
		_horrorSeedSpeed = ini.GetFloat("Horror", "fSeedSpeed", _horrorSeedSpeed);
		_horrorSeedRange = ini.GetFloat("Horror", "fSeedRange", _horrorSeedRange);
		_horrorSeedArms = static_cast<std::uint32_t>(
			ini.GetUInt("Horror", "uSeedArms", _horrorSeedArms));
		_horrorFleshLength = ini.GetFloat("Horror", "fFleshLength", _horrorFleshLength);
		_horrorFleshBite = ini.GetFloat("Horror", "fFleshBite", _horrorFleshBite);
		_horrorRiftRadius = ini.GetFloat("Horror", "fRiftRadius", _horrorRiftRadius);
		_horrorRiftSpawn = ini.GetFloat("Horror", "fRiftSpawnInterval", _horrorRiftSpawn);
		_horrorRiftLife = ini.GetFloat("Horror", "fRiftSpawnLife", _horrorRiftLife);
		_horrorParasiteCount = static_cast<std::uint32_t>(
			ini.GetUInt("Horror", "uParasiteCount", _horrorParasiteCount));
		_horrorParasiteSpeed = ini.GetFloat("Horror", "fParasiteSpeed", _horrorParasiteSpeed);
		_horrorFlytrapVines = static_cast<std::uint32_t>(
			ini.GetUInt("Horror", "uFlytrapVines", _horrorFlytrapVines));
		_horrorFlytrapTrail = ini.GetFloat("Horror", "fFlytrapTrail", _horrorFlytrapTrail);
		_horrorFlytrapVineRadius = ini.GetFloat("Horror", "fFlytrapVineRadius", _horrorFlytrapVineRadius);
		_horrorFlytrapCharge = ini.GetFloat("Horror", "fFlytrapCharge", _horrorFlytrapCharge);
		_horrorFlytrapOpen = ini.GetFloat("Horror", "fFlytrapOpen", _horrorFlytrapOpen);
		_horrorFlytrapSnap = ini.GetFloat("Horror", "fFlytrapSnap", _horrorFlytrapSnap);
		_horrorFlytrapGasRadius = ini.GetFloat("Horror", "fFlytrapGasRadius", _horrorFlytrapGasRadius);
		_horrorFlytrapBind = ini.GetFloat("Horror", "fFlytrapBind", _horrorFlytrapBind);
		_horrorFlytrapDigest = ini.GetFloat("Horror", "fFlytrapDigest", _horrorFlytrapDigest);

		if (_horrorMaxLive < 1) {
			_horrorMaxLive = 1;
		}
		_horrorDuration = std::max(0.5f, _horrorDuration);
		if (_horrorTickInterval < 0.05f) {
			_horrorTickInterval = 0.30f;
		}
		_horrorEssence = std::max(0.0f, _horrorEssence);
		_horrorDrain = std::max(0.0f, _horrorDrain);
		_horrorTransfer = std::clamp(_horrorTransfer, 0.0f, 1.0f);
		_horrorTendrilCount = std::clamp(_horrorTendrilCount, 2u, 24u);
		_horrorTendrilLength = std::max(80.0f, _horrorTendrilLength);
		_horrorMawRadius = std::max(40.0f, _horrorMawRadius);
		_horrorWeaveThreads = std::clamp(_horrorWeaveThreads, 1u, 12u);
		_horrorSeedArms = std::clamp(_horrorSeedArms, 1u, 16u);
		_horrorParasiteCount = std::clamp(_horrorParasiteCount, 2u, 16u);
		_horrorRiftSpawn = std::max(0.15f, _horrorRiftSpawn);
		_horrorFlytrapVines = std::clamp(_horrorFlytrapVines, 6u, 24u);
		_horrorFlytrapTrail = std::max(80.0f, _horrorFlytrapTrail);
		_horrorFlytrapVineRadius = std::max(20.0f, _horrorFlytrapVineRadius);
		_horrorFlytrapCharge = std::clamp(_horrorFlytrapCharge, 0.30f, 3.0f);
		_horrorFlytrapOpen = std::clamp(_horrorFlytrapOpen, 0.30f, 3.0f);
		_horrorFlytrapSnap = std::max(80.0f, _horrorFlytrapSnap);
		_horrorFlytrapGasRadius = std::max(20.0f, _horrorFlytrapGasRadius);
		_horrorFlytrapBind = std::clamp(_horrorFlytrapBind, 0.0f, 1.0f);
		_horrorFlytrapDigest = std::clamp(_horrorFlytrapDigest, 0.50f, 8.0f);

		_angelEnabled = ini.GetBool("Angel", "bEnabled", _angelEnabled);
		_angelMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Angel", "uMaxLive", static_cast<std::uint64_t>(_angelMaxLive)));
		_angelDuration = ini.GetFloat("Angel", "fDuration", _angelDuration);
		_angelTickInterval = ini.GetFloat("Angel", "fTickInterval", _angelTickInterval);
		_angelLaunchHeight = ini.GetFloat("Angel", "fLaunchHeight", _angelLaunchHeight);
		_angelMass = ini.GetFloat("Angel", "fMass", _angelMass);
		_angelEssence = ini.GetFloat("Angel", "fEssencePerSecond", _angelEssence);
		_angelSeekRange = ini.GetFloat("Angel", "fSeekRange", _angelSeekRange);
		_angelTurnRate = ini.GetFloat("Angel", "fTurnRate", _angelTurnRate);
		_angelSeraphSpeed = ini.GetFloat("Angel", "fSeraphSpeed", _angelSeraphSpeed);
		_angelEnergyToDamage = ini.GetFloat("Angel", "fEnergyToDamage", _angelEnergyToDamage);
		_angelEnergyToShove = ini.GetFloat("Angel", "fEnergyToShove", _angelEnergyToShove);
		_angelMaxDamage = ini.GetFloat("Angel", "fMaxDamage", _angelMaxDamage);
		_angelBlastRadius = ini.GetFloat("Angel", "fBlastRadius", _angelBlastRadius);
		_angelHurtsCaster = ini.GetBool("Angel", "bHurtsCaster", _angelHurtsCaster);
		_angelBeamLength = ini.GetFloat("Angel", "fBeamLength", _angelBeamLength);
		_angelBeamRadius = ini.GetFloat("Angel", "fBeamRadius", _angelBeamRadius);
		_angelBeamBaseDamage = ini.GetFloat("Angel", "fBeamBaseDamage", _angelBeamBaseDamage);
		_angelBeamPotentialShare = ini.GetFloat("Angel", "fBeamPotentialShare", _angelBeamPotentialShare);
		_angelDiveCooldown = ini.GetFloat("Angel", "fDiveCooldown", _angelDiveCooldown);
		_angelDiveRange = ini.GetFloat("Angel", "fDiveRange", _angelDiveRange);
		_angelDiveSpeed = ini.GetFloat("Angel", "fDiveSpeed", _angelDiveSpeed);
		_angelDiveRadius = ini.GetFloat("Angel", "fDiveRadius", _angelDiveRadius);
		_angelDiveShove = ini.GetFloat("Angel", "fDiveShove", _angelDiveShove);
		_angelDivePotentialShare = ini.GetFloat("Angel", "fDivePotentialShare", _angelDivePotentialShare);
		_angelDiveDurabilityDrain = ini.GetFloat("Angel", "fDiveDurabilityDrain", _angelDiveDurabilityDrain);
		_angelShardRange = ini.GetFloat("Angel", "fShardRange", _angelShardRange);
		_angelShardPotentialShare = ini.GetFloat("Angel", "fShardPotentialShare", _angelShardPotentialShare);
		_angelShardCount = static_cast<std::uint32_t>(
			ini.GetUInt("Angel", "uShardCount", _angelShardCount));
		_angelChainRange = ini.GetFloat("Angel", "fChainRange", _angelChainRange);
		_angelChainCount = static_cast<std::uint32_t>(
			ini.GetUInt("Angel", "uChainCount", _angelChainCount));
		_angelChainTension = ini.GetFloat("Angel", "fChainTension", _angelChainTension);
		_angelChainPotentialGain = ini.GetFloat("Angel", "fChainPotentialGain", _angelChainPotentialGain);
		_angelChainDamage = ini.GetFloat("Angel", "fChainDamage", _angelChainDamage);
		_angelSanctifyDuration = ini.GetFloat("Angel", "fSanctifyDuration", _angelSanctifyDuration);
		_angelSanctifyRadius = ini.GetFloat("Angel", "fSanctifyRadius", _angelSanctifyRadius);
		_angelSanctifyTick = ini.GetFloat("Angel", "fSanctifyTick", _angelSanctifyTick);
		_angelSanctifyDamage = ini.GetFloat("Angel", "fSanctifyDamage", _angelSanctifyDamage);
		_angelSanctifyHeal = ini.GetFloat("Angel", "fSanctifyHeal", _angelSanctifyHeal);
		_angelSanctifyDurabilityDrain = ini.GetFloat("Angel", "fSanctifyDurabilityDrain", _angelSanctifyDurabilityDrain);
		_angelCherubOrbit = ini.GetFloat("Angel", "fCherubOrbit", _angelCherubOrbit);
		_angelCherubOrbitRate = ini.GetFloat("Angel", "fCherubOrbitRate", _angelCherubOrbitRate);
		_angelCherubDurabilityMult = ini.GetFloat("Angel", "fCherubDurabilityMult", _angelCherubDurabilityMult);
		_angelWheelCount = static_cast<std::uint32_t>(
			ini.GetUInt("Angel", "uWheelCount", _angelWheelCount));
		_angelWheelOrbit = ini.GetFloat("Angel", "fWheelOrbit", _angelWheelOrbit);
		_angelWheelOrbitRate = ini.GetFloat("Angel", "fWheelOrbitRate", _angelWheelOrbitRate);
		_angelWheelSeek = ini.GetFloat("Angel", "fWheelSeek", _angelWheelSeek);
		_angelWheelSeekSpeed = ini.GetFloat("Angel", "fWheelSeekSpeed", _angelWheelSeekSpeed);
		_angelWheelCrushRadius = ini.GetFloat("Angel", "fWheelCrushRadius", _angelWheelCrushRadius);
		_angelWheelDamage = ini.GetFloat("Angel", "fWheelDamage", _angelWheelDamage);
		_angelWheelPotentialGain = ini.GetFloat("Angel", "fWheelPotentialGain", _angelWheelPotentialGain);
		_angelWheelShieldRadius = ini.GetFloat("Angel", "fWheelShieldRadius", _angelWheelShieldRadius);
		_angelWheelShieldPush = ini.GetFloat("Angel", "fWheelShieldPush", _angelWheelShieldPush);
		_angelOphanimDurabilityMult = ini.GetFloat("Angel", "fOphanimDurabilityMult", _angelOphanimDurabilityMult);
		_angelWrathThreshold = ini.GetFloat("Angel", "fWrathThreshold", _angelWrathThreshold);
		_angelWrathEssenceShare = ini.GetFloat("Angel", "fWrathEssenceShare", _angelWrathEssenceShare);

		if (_angelMaxLive < 1) {
			_angelMaxLive = 1;
		}
		_angelDuration = std::max(2.0f, _angelDuration);
		if (_angelTickInterval < 0.05f) {
			_angelTickInterval = 0.35f;
		}
		_angelEssence = std::max(0.0f, _angelEssence);
		_angelWheelCount = std::clamp(_angelWheelCount, 2u, 12u);
		_angelChainCount = std::clamp(_angelChainCount, 1u, 8u);
		_angelShardCount = std::clamp(_angelShardCount, 1u, 12u);
		_angelWrathThreshold = std::clamp(_angelWrathThreshold, 0.05f, 0.95f);
		_angelWrathEssenceShare = std::clamp(_angelWrathEssenceShare, 0.0f, 1.0f);

		_chaosBallEnabled = ini.GetBool("ChaosBalls", "bEnabled", _chaosBallEnabled);
		_chaosBallPerEmitter = static_cast<std::uint32_t>(
			ini.GetUInt("ChaosBalls", "uBallsPerEmitter", _chaosBallPerEmitter));
		_chaosBallMaxLive = static_cast<std::size_t>(
			ini.GetUInt("ChaosBalls", "uMaxBalls", static_cast<std::uint64_t>(_chaosBallMaxLive)));
		_chaosBallMass = ini.GetFloat("ChaosBalls", "fMass", _chaosBallMass);
		_chaosBallSpeed = ini.GetFloat("ChaosBalls", "fSpeed", _chaosBallSpeed);
		_chaosBallRadius = ini.GetFloat("ChaosBalls", "fRadius", _chaosBallRadius);
		_chaosBallLifetime = ini.GetFloat("ChaosBalls", "fLifetime", _chaosBallLifetime);
		_chaosBallLaunchHeight = ini.GetFloat("ChaosBalls", "fLaunchHeight", _chaosBallLaunchHeight);
		_chaosBallConeSpread = ini.GetFloat("ChaosBalls", "fConeSpread", _chaosBallConeSpread);
		_chaosBallDrag = ini.GetFloat("ChaosBalls", "fDrag", _chaosBallDrag);
		_chaosBallRestitution = ini.GetFloat("ChaosBalls", "fRestitution", _chaosBallRestitution);
		_chaosBallRicochets = static_cast<std::uint32_t>(
			ini.GetUInt("ChaosBalls", "uRicochets", _chaosBallRicochets));
		_chaosBallEnergyToDamage = ini.GetFloat("ChaosBalls", "fEnergyToDamage", _chaosBallEnergyToDamage);
		_chaosBallEnergyToShove = ini.GetFloat("ChaosBalls", "fEnergyToShove", _chaosBallEnergyToShove);
		_chaosBallMaxDamage = ini.GetFloat("ChaosBalls", "fMaxDamage", _chaosBallMaxDamage);
		_chaosBallKnockdownImpulse = ini.GetFloat("ChaosBalls", "fKnockdownImpulse", _chaosBallKnockdownImpulse);
		_chaosBallHitCooldown = ini.GetFloat("ChaosBalls", "fHitCooldown", _chaosBallHitCooldown);
		_chaosBallImpactStress = ini.GetFloat("ChaosBalls", "fImpactStress", _chaosBallImpactStress);
		_chaosBallBreakArcaneShare = ini.GetFloat("ChaosBalls", "fBreakArcaneShare", _chaosBallBreakArcaneShare);
		_chaosBallBounceRange = ini.GetFloat("ChaosBalls", "fBounceRange", _chaosBallBounceRange);
		_chaosBallHomingTurn = ini.GetFloat("ChaosBalls", "fHomingTurn", _chaosBallHomingTurn);
		_chaosBallHomingRange = ini.GetFloat("ChaosBalls", "fHomingRange", _chaosBallHomingRange);
		_chaosBallHurtsCaster = ini.GetBool("ChaosBalls", "bHurtsCaster", _chaosBallHurtsCaster);
		_chaosBallShatterOnFriendly = ini.GetBool("ChaosBalls", "bShatterOnFriendly", _chaosBallShatterOnFriendly);
		_chaosBallTriggersOnFriendly = ini.GetBool("ChaosBalls", "bTriggersOnFriendly", _chaosBallTriggersOnFriendly);
		_chaosBallFriendlyDamage = ini.GetFloat("ChaosBalls", "fFriendlyDamage", _chaosBallFriendlyDamage);
		_chaosBallCasterDamage = ini.GetFloat("ChaosBalls", "fCasterDamage", _chaosBallCasterDamage);
		_chaosBallNeutralDamage = ini.GetFloat("ChaosBalls", "fNeutralDamage", _chaosBallNeutralDamage);
		_chaosBallFriendlyShove = ini.GetFloat("ChaosBalls", "fFriendlyShove", _chaosBallFriendlyShove);
		_chaosBallCasterShove = ini.GetFloat("ChaosBalls", "fCasterShove", _chaosBallCasterShove);
		_chaosBallNeutralShove = ini.GetFloat("ChaosBalls", "fNeutralShove", _chaosBallNeutralShove);

		if (_chaosBallPerEmitter < 1) {
			_chaosBallPerEmitter = 1;
		}
		if (_chaosBallMaxLive < 8) {
			_chaosBallMaxLive = 8;
		}
		_chaosBallMass = std::max(0.5f, _chaosBallMass);
		if (_chaosBallSpeed <= 0.0f) {
			_chaosBallSpeed = 1500.0f;
		}
		if (_chaosBallLifetime <= 0.0f) {
			_chaosBallLifetime = 3.5f;
		}
		_chaosBallRicochets = std::clamp(_chaosBallRicochets, 0u, 12u);
		_chaosBallFriendlyDamage = std::clamp(_chaosBallFriendlyDamage, 0.0f, 1.0f);
		_chaosBallCasterDamage = std::clamp(_chaosBallCasterDamage, 0.0f, 1.0f);
		_chaosBallNeutralDamage = std::clamp(_chaosBallNeutralDamage, 0.0f, 1.0f);
		_chaosBallFriendlyShove = std::clamp(_chaosBallFriendlyShove, 0.0f, 1.0f);
		_chaosBallCasterShove = std::clamp(_chaosBallCasterShove, 0.0f, 1.0f);
		_chaosBallNeutralShove = std::clamp(_chaosBallNeutralShove, 0.0f, 1.0f);

		_lightningEnabled = ini.GetBool("LightningOrb", "bEnabled", _lightningEnabled);
		_lightningMaxLive = static_cast<std::size_t>(
			ini.GetUInt("LightningOrb", "uMaxLive", static_cast<std::uint64_t>(_lightningMaxLive)));
		_lightningMass = ini.GetFloat("LightningOrb", "fMass", _lightningMass);
		_lightningDriftSpeed = ini.GetFloat("LightningOrb", "fDriftSpeed", _lightningDriftSpeed);
		_lightningStaticSpeed = ini.GetFloat("LightningOrb", "fStaticSpeed", _lightningStaticSpeed);
		_lightningKineticSpeed = ini.GetFloat("LightningOrb", "fKineticSpeed", _lightningKineticSpeed);
		_lightningRadius = ini.GetFloat("LightningOrb", "fRadius", _lightningRadius);
		_lightningLifetime = ini.GetFloat("LightningOrb", "fLifetime", _lightningLifetime);
		_lightningLaunchHeight = ini.GetFloat("LightningOrb", "fLaunchHeight", _lightningLaunchHeight);
		_lightningDrag = ini.GetFloat("LightningOrb", "fDrag", _lightningDrag);
		_lightningStaticDrag = ini.GetFloat("LightningOrb", "fStaticDrag", _lightningStaticDrag);
		_lightningRestitution = ini.GetFloat("LightningOrb", "fRestitution", _lightningRestitution);
		_lightningRicochets = static_cast<std::uint32_t>(
			ini.GetUInt("LightningOrb", "uRicochets", _lightningRicochets));
		_lightningWanderRate = ini.GetFloat("LightningOrb", "fWanderRate", _lightningWanderRate);
		_lightningWanderAmp = ini.GetFloat("LightningOrb", "fWanderAmp", _lightningWanderAmp);
		_lightningDriftTurn = ini.GetFloat("LightningOrb", "fDriftTurn", _lightningDriftTurn);
		_lightningBobRate = ini.GetFloat("LightningOrb", "fBobRate", _lightningBobRate);
		_lightningBobAmp = ini.GetFloat("LightningOrb", "fBobAmp", _lightningBobAmp);
		_lightningBaseCharge = ini.GetFloat("LightningOrb", "fBaseCharge", _lightningBaseCharge);
		_lightningChargeCap = ini.GetFloat("LightningOrb", "fChargeCap", _lightningChargeCap);
		_lightningStability = ini.GetFloat("LightningOrb", "fStability", _lightningStability);
		_lightningMotionCharge = ini.GetFloat("LightningOrb", "fMotionCharge", _lightningMotionCharge);
		_lightningConductorCharge = ini.GetFloat("LightningOrb", "fConductorCharge", _lightningConductorCharge);
		_lightningArcRange = ini.GetFloat("LightningOrb", "fArcRange", _lightningArcRange);
		_lightningArcCooldown = ini.GetFloat("LightningOrb", "fArcCooldown", _lightningArcCooldown);
		_lightningArcDamage = ini.GetFloat("LightningOrb", "fArcDamage", _lightningArcDamage);
		_lightningArcTransfer = ini.GetFloat("LightningOrb", "fArcTransfer", _lightningArcTransfer);
		_lightningArcStress = ini.GetFloat("LightningOrb", "fArcStress", _lightningArcStress);
		_lightningEnergyToDamage = ini.GetFloat("LightningOrb", "fEnergyToDamage", _lightningEnergyToDamage);
		_lightningChargeToDamage = ini.GetFloat("LightningOrb", "fChargeToDamage", _lightningChargeToDamage);
		_lightningEnergyToShove = ini.GetFloat("LightningOrb", "fEnergyToShove", _lightningEnergyToShove);
		_lightningMaxDamage = ini.GetFloat("LightningOrb", "fMaxDamage", _lightningMaxDamage);
		_lightningKnockdownImpulse = ini.GetFloat("LightningOrb", "fKnockdownImpulse", _lightningKnockdownImpulse);
		_lightningHitCooldown = ini.GetFloat("LightningOrb", "fHitCooldown", _lightningHitCooldown);
		_lightningImpactStress = ini.GetFloat("LightningOrb", "fImpactStress", _lightningImpactStress);
		_lightningImpactChargeShare = ini.GetFloat("LightningOrb", "fImpactChargeShare", _lightningImpactChargeShare);
		_lightningBreakArcaneShare = ini.GetFloat("LightningOrb", "fBreakArcaneShare", _lightningBreakArcaneShare);
		_lightningSustainEssence = ini.GetFloat("LightningOrb", "fSustainEssence", _lightningSustainEssence);
		_lightningSustainCharge = ini.GetFloat("LightningOrb", "fSustainCharge", _lightningSustainCharge);
		_lightningPullRange = ini.GetFloat("LightningOrb", "fPullRange", _lightningPullRange);
		_lightningPullForce = ini.GetFloat("LightningOrb", "fPullForce", _lightningPullForce);
		_lightningPullPotential = ini.GetFloat("LightningOrb", "fPullPotential", _lightningPullPotential);
		_lightningOrbitRadius = ini.GetFloat("LightningOrb", "fOrbitRadius", _lightningOrbitRadius);
		_lightningOrbitRate = ini.GetFloat("LightningOrb", "fOrbitRate", _lightningOrbitRate);
		_lightningEmpTime = ini.GetFloat("LightningOrb", "fEmpTime", _lightningEmpTime);
		_lightningEmpRadius = ini.GetFloat("LightningOrb", "fEmpRadius", _lightningEmpRadius);
		_lightningEmpDurability = ini.GetFloat("LightningOrb", "fEmpDurability", _lightningEmpDurability);
		_lightningOverloadRadius = ini.GetFloat("LightningOrb", "fOverloadRadius", _lightningOverloadRadius);
		_lightningShatterRadius = ini.GetFloat("LightningOrb", "fShatterRadius", _lightningShatterRadius);
		_lightningShatterShare = ini.GetFloat("LightningOrb", "fShatterShare", _lightningShatterShare);
		_lightningLingeringField = ini.GetFloat("LightningOrb", "fLingeringField", _lightningLingeringField);
		_lightningChainShare = ini.GetFloat("LightningOrb", "fChainShare", _lightningChainShare);
		_lightningHurtsCaster = ini.GetBool("LightningOrb", "bHurtsCaster", _lightningHurtsCaster);
		_lightningArcsOnFriendly = ini.GetBool("LightningOrb", "bArcsOnFriendly", _lightningArcsOnFriendly);
		_lightningTriggersOnFriendly = ini.GetBool("LightningOrb", "bTriggersOnFriendly", _lightningTriggersOnFriendly);
		_lightningFriendlyDamage = ini.GetFloat("LightningOrb", "fFriendlyDamage", _lightningFriendlyDamage);
		_lightningCasterDamage = ini.GetFloat("LightningOrb", "fCasterDamage", _lightningCasterDamage);
		_lightningNeutralDamage = ini.GetFloat("LightningOrb", "fNeutralDamage", _lightningNeutralDamage);
		_lightningFriendlyShove = ini.GetFloat("LightningOrb", "fFriendlyShove", _lightningFriendlyShove);
		_lightningCasterShove = ini.GetFloat("LightningOrb", "fCasterShove", _lightningCasterShove);
		_lightningNeutralShove = ini.GetFloat("LightningOrb", "fNeutralShove", _lightningNeutralShove);

		if (_lightningMaxLive < 1) {
			_lightningMaxLive = 1;
		}
		_lightningMass = std::max(0.5f, _lightningMass);
		if (_lightningLifetime <= 0.0f) {
			_lightningLifetime = 14.0f;
		}
		_lightningStability = std::clamp(_lightningStability, 0.1f, 1.0f);
		_lightningFriendlyDamage = std::clamp(_lightningFriendlyDamage, 0.0f, 1.0f);
		_lightningCasterDamage = std::clamp(_lightningCasterDamage, 0.0f, 1.0f);
		_lightningNeutralDamage = std::clamp(_lightningNeutralDamage, 0.0f, 1.0f);
		_lightningFriendlyShove = std::clamp(_lightningFriendlyShove, 0.0f, 1.0f);
		_lightningCasterShove = std::clamp(_lightningCasterShove, 0.0f, 1.0f);
		_lightningNeutralShove = std::clamp(_lightningNeutralShove, 0.0f, 1.0f);

		_meteorEnabled = ini.GetBool("Meteorite", "bEnabled", _meteorEnabled);
		_meteorPerEmitter = static_cast<std::uint32_t>(
			ini.GetUInt("Meteorite", "uPerEmitter", _meteorPerEmitter));
		_meteorMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Meteorite", "uMaxLive", static_cast<std::uint64_t>(_meteorMaxLive)));
		_meteorMass = ini.GetFloat("Meteorite", "fMass", _meteorMass);
		_meteorSpeed = ini.GetFloat("Meteorite", "fSpeed", _meteorSpeed);
		_meteorRadius = ini.GetFloat("Meteorite", "fRadius", _meteorRadius);
		_meteorLifetime = ini.GetFloat("Meteorite", "fLifetime", _meteorLifetime);
		_meteorLaunchHeight = ini.GetFloat("Meteorite", "fLaunchHeight", _meteorLaunchHeight);
		_meteorConeSpread = ini.GetFloat("Meteorite", "fConeSpread", _meteorConeSpread);
		_meteorDrag = ini.GetFloat("Meteorite", "fDrag", _meteorDrag);
		_meteorGravity = ini.GetFloat("Meteorite", "fGravity", _meteorGravity);
		_meteorGroundDrop = ini.GetFloat("Meteorite", "fGroundDrop", _meteorGroundDrop);
		_meteorRestitution = ini.GetFloat("Meteorite", "fRestitution", _meteorRestitution);
		_meteorRicochets = static_cast<std::uint32_t>(
			ini.GetUInt("Meteorite", "uRicochets", _meteorRicochets));
		_meteorEnergyToDamage = ini.GetFloat("Meteorite", "fEnergyToDamage", _meteorEnergyToDamage);
		_meteorThermal = ini.GetFloat("Meteorite", "fThermalDamage", _meteorThermal);
		_meteorEnergyToShove = ini.GetFloat("Meteorite", "fEnergyToShove", _meteorEnergyToShove);
		_meteorMaxDamage = ini.GetFloat("Meteorite", "fMaxDamage", _meteorMaxDamage);
		_meteorKnockdownImpulse = ini.GetFloat("Meteorite", "fKnockdownImpulse", _meteorKnockdownImpulse);
		_meteorHitCooldown = ini.GetFloat("Meteorite", "fHitCooldown", _meteorHitCooldown);
		_meteorImpactStress = ini.GetFloat("Meteorite", "fImpactStress", _meteorImpactStress);
		_meteorBreakArcaneShare = ini.GetFloat("Meteorite", "fBreakArcaneShare", _meteorBreakArcaneShare);
		_meteorShards = static_cast<std::uint32_t>(
			ini.GetUInt("Meteorite", "uShards", _meteorShards));
		_meteorShardShare = ini.GetFloat("Meteorite", "fShardShare", _meteorShardShare);
		_meteorShardSpeed = ini.GetFloat("Meteorite", "fShardSpeed", _meteorShardSpeed);
		_meteorCraterDuration = ini.GetFloat("Meteorite", "fCraterDuration", _meteorCraterDuration);
		_meteorEntropyThreshold = ini.GetFloat("Meteorite", "fEntropyThreshold", _meteorEntropyThreshold);
		_meteorRicochetBonus = ini.GetFloat("Meteorite", "fRicochetBonus", _meteorRicochetBonus);
		_meteorPullRange = ini.GetFloat("Meteorite", "fPullRange", _meteorPullRange);
		_meteorPullForce = ini.GetFloat("Meteorite", "fPullForce", _meteorPullForce);
		_meteorPullMassGain = ini.GetFloat("Meteorite", "fPullMassGain", _meteorPullMassGain);
		_meteorPullDensity = static_cast<std::uint32_t>(
			ini.GetUInt("Meteorite", "uPullDensity", _meteorPullDensity));
		_meteorSustainEssence = ini.GetFloat("Meteorite", "fSustainEssence", _meteorSustainEssence);
		_meteorOverheatMult = ini.GetFloat("Meteorite", "fOverheatMult", _meteorOverheatMult);
		_meteorHomingTurn = ini.GetFloat("Meteorite", "fHomingTurn", _meteorHomingTurn);
		_meteorSeekerTurn = ini.GetFloat("Meteorite", "fSeekerTurn", _meteorSeekerTurn);
		_meteorHomingRange = ini.GetFloat("Meteorite", "fHomingRange", _meteorHomingRange);
		_meteorRainHeight = ini.GetFloat("Meteorite", "fRainHeight", _meteorRainHeight);
		_meteorHailCountMult = ini.GetFloat("Meteorite", "fHailCountMult", _meteorHailCountMult);
		_meteorHailMassMult = ini.GetFloat("Meteorite", "fHailMassMult", _meteorHailMassMult);
		_meteorHailSpeedMult = ini.GetFloat("Meteorite", "fHailSpeedMult", _meteorHailSpeedMult);
		_meteorHailKnockdownMult = ini.GetFloat("Meteorite", "fHailKnockdownMult", _meteorHailKnockdownMult);
		_meteorHailDurabilityMult = ini.GetFloat("Meteorite", "fHailDurabilityMult", _meteorHailDurabilityMult);
		_meteorIronCountMult = ini.GetFloat("Meteorite", "fIronCountMult", _meteorIronCountMult);
		_meteorIronMassMult = ini.GetFloat("Meteorite", "fIronMassMult", _meteorIronMassMult);
		_meteorIronSpeedMult = ini.GetFloat("Meteorite", "fIronSpeedMult", _meteorIronSpeedMult);
		_meteorIronShardMult = ini.GetFloat("Meteorite", "fIronShardMult", _meteorIronShardMult);
		_meteorIronShoveMult = ini.GetFloat("Meteorite", "fIronShoveMult", _meteorIronShoveMult);
		_meteorRainSpreadMult = ini.GetFloat("Meteorite", "fRainSpreadMult", _meteorRainSpreadMult);
		_meteorRainCraterMult = ini.GetFloat("Meteorite", "fRainCraterMult", _meteorRainCraterMult);
		_meteorSeekerSpreadMult = ini.GetFloat("Meteorite", "fSeekerSpreadMult", _meteorSeekerSpreadMult);
		_meteorHurtsCaster = ini.GetBool("Meteorite", "bHurtsCaster", _meteorHurtsCaster);
		_meteorShatterOnFriendly = ini.GetBool("Meteorite", "bShatterOnFriendly", _meteorShatterOnFriendly);
		_meteorTriggersOnFriendly = ini.GetBool("Meteorite", "bTriggersOnFriendly", _meteorTriggersOnFriendly);
		_meteorFriendlyDamage = ini.GetFloat("Meteorite", "fFriendlyDamage", _meteorFriendlyDamage);
		_meteorCasterDamage = ini.GetFloat("Meteorite", "fCasterDamage", _meteorCasterDamage);
		_meteorNeutralDamage = ini.GetFloat("Meteorite", "fNeutralDamage", _meteorNeutralDamage);
		_meteorFriendlyShove = ini.GetFloat("Meteorite", "fFriendlyShove", _meteorFriendlyShove);
		_meteorCasterShove = ini.GetFloat("Meteorite", "fCasterShove", _meteorCasterShove);
		_meteorNeutralShove = ini.GetFloat("Meteorite", "fNeutralShove", _meteorNeutralShove);

		if (_meteorMaxLive < 1) {
			_meteorMaxLive = 1;
		}
		if (_meteorPerEmitter < 1) {
			_meteorPerEmitter = 1;
		}
		_meteorMass = std::max(0.5f, _meteorMass);
		if (_meteorLifetime <= 0.0f) {
			_meteorLifetime = 4.5f;
		}
		_meteorFriendlyDamage = std::clamp(_meteorFriendlyDamage, 0.0f, 1.0f);
		_meteorCasterDamage = std::clamp(_meteorCasterDamage, 0.0f, 1.0f);
		_meteorNeutralDamage = std::clamp(_meteorNeutralDamage, 0.0f, 1.0f);
		_meteorFriendlyShove = std::clamp(_meteorFriendlyShove, 0.0f, 1.0f);
		_meteorCasterShove = std::clamp(_meteorCasterShove, 0.0f, 1.0f);
		_meteorNeutralShove = std::clamp(_meteorNeutralShove, 0.0f, 1.0f);
		_meteorHailKnockdownMult = std::max(0.05f, _meteorHailKnockdownMult);
		_meteorHailDurabilityMult = std::max(0.05f, _meteorHailDurabilityMult);
		_meteorIronShardMult = std::max(1.0f, _meteorIronShardMult);
		_meteorIronShoveMult = std::max(0.1f, _meteorIronShoveMult);
		_meteorRainSpreadMult = std::max(0.2f, _meteorRainSpreadMult);
		_meteorRainCraterMult = std::max(0.2f, _meteorRainCraterMult);
		_meteorSeekerSpreadMult = std::max(0.1f, _meteorSeekerSpreadMult);

		_magmaEnabled = ini.GetBool("MagmaOrb", "bEnabled", _magmaEnabled);
		_magmaMaxLive = static_cast<std::size_t>(
			ini.GetUInt("MagmaOrb", "uMaxLive", static_cast<std::uint64_t>(_magmaMaxLive)));
		_magmaMass = ini.GetFloat("MagmaOrb", "fMass", _magmaMass);
		_magmaSpeed = ini.GetFloat("MagmaOrb", "fSpeed", _magmaSpeed);
		_magmaRadius = ini.GetFloat("MagmaOrb", "fRadius", _magmaRadius);
		_magmaLifetime = ini.GetFloat("MagmaOrb", "fLifetime", _magmaLifetime);
		_magmaLaunchHeight = ini.GetFloat("MagmaOrb", "fLaunchHeight", _magmaLaunchHeight);
		_magmaDrag = ini.GetFloat("MagmaOrb", "fDrag", _magmaDrag);
		_magmaGravity = ini.GetFloat("MagmaOrb", "fGravity", _magmaGravity);
		_magmaGroundDrop = ini.GetFloat("MagmaOrb", "fGroundDrop", _magmaGroundDrop);
		_magmaHeatFieldRadius = ini.GetFloat("MagmaOrb", "fHeatFieldRadius", _magmaHeatFieldRadius);
		_magmaHeatDOT = ini.GetFloat("MagmaOrb", "fHeatDOT", _magmaHeatDOT);
		_magmaHeatCrackedMul = ini.GetFloat("MagmaOrb", "fHeatCrackedMul", _magmaHeatCrackedMul);
		_magmaCrackSpeedMul = ini.GetFloat("MagmaOrb", "fCrackSpeedMul", _magmaCrackSpeedMul);
		_magmaPressureRate = ini.GetFloat("MagmaOrb", "fPressureRate", _magmaPressureRate);
		_magmaDurability = ini.GetFloat("MagmaOrb", "fDurability", _magmaDurability);
		_magmaCrackFraction = ini.GetFloat("MagmaOrb", "fCrackFraction", _magmaCrackFraction);
		_magmaRuptureFraction = ini.GetFloat("MagmaOrb", "fRuptureFraction", _magmaRuptureFraction);
		_magmaImpactStress = ini.GetFloat("MagmaOrb", "fImpactStress", _magmaImpactStress);
		_magmaEnergyToDamage = ini.GetFloat("MagmaOrb", "fEnergyToDamage", _magmaEnergyToDamage);
		_magmaEnergyToShove = ini.GetFloat("MagmaOrb", "fEnergyToShove", _magmaEnergyToShove);
		_magmaMaxDamage = ini.GetFloat("MagmaOrb", "fMaxDamage", _magmaMaxDamage);
		_magmaKnockdownImpulse = ini.GetFloat("MagmaOrb", "fKnockdownImpulse", _magmaKnockdownImpulse);
		_magmaHitCooldown = ini.GetFloat("MagmaOrb", "fHitCooldown", _magmaHitCooldown);
		_magmaBreakArcaneShare = ini.GetFloat("MagmaOrb", "fBreakArcaneShare", _magmaBreakArcaneShare);
		_magmaSlag = static_cast<std::uint32_t>(
			ini.GetUInt("MagmaOrb", "uSlag", _magmaSlag));
		_magmaSlagShare = ini.GetFloat("MagmaOrb", "fSlagShare", _magmaSlagShare);
		_magmaSlagSpeed = ini.GetFloat("MagmaOrb", "fSlagSpeed", _magmaSlagSpeed);
		_magmaLavaDuration = ini.GetFloat("MagmaOrb", "fLavaPoolDuration", _magmaLavaDuration);
		_magmaNovaRadius = ini.GetFloat("MagmaOrb", "fNovaRadius", _magmaNovaRadius);
		_magmaNovaDamageScale = ini.GetFloat("MagmaOrb", "fNovaDamageScale", _magmaNovaDamageScale);
		_magmaInstability = ini.GetFloat("MagmaOrb", "fInstability", _magmaInstability);
		_magmaBasaltMassMul = ini.GetFloat("MagmaOrb", "fBasaltMassMul", _magmaBasaltMassMul);
		_magmaBasaltDOTMul = ini.GetFloat("MagmaOrb", "fBasaltDOTMul", _magmaBasaltDOTMul);
		_magmaPyroSlagMul = ini.GetFloat("MagmaOrb", "fPyroSlagMul", _magmaPyroSlagMul);
		_magmaPyroNovaMul = ini.GetFloat("MagmaOrb", "fPyroNovaMul", _magmaPyroNovaMul);
		_magmaSulfurDOTMul = ini.GetFloat("MagmaOrb", "fSulfurDOTMul", _magmaSulfurDOTMul);
		_magmaVolcanicHeatMul = ini.GetFloat("MagmaOrb", "fVolcanicHeatMul", _magmaVolcanicHeatMul);
		_magmaVolcanicPoolMul = ini.GetFloat("MagmaOrb", "fVolcanicPoolMul", _magmaVolcanicPoolMul);
		_magmaHurtsCaster = ini.GetBool("MagmaOrb", "bHurtsCaster", _magmaHurtsCaster);
		_magmaTriggersOnFriendly = ini.GetBool("MagmaOrb", "bTriggersOnFriendly", _magmaTriggersOnFriendly);
		_magmaSlagHitsFriendly = ini.GetBool("MagmaOrb", "bSlagHitsFriendly", _magmaSlagHitsFriendly);
		_magmaFriendlyDamage = ini.GetFloat("MagmaOrb", "fFriendlyDamage", _magmaFriendlyDamage);
		_magmaFriendlyLava = ini.GetFloat("MagmaOrb", "fFriendlyLava", _magmaFriendlyLava);
		_magmaCasterDamage = ini.GetFloat("MagmaOrb", "fCasterDamage", _magmaCasterDamage);
		_magmaNeutralDamage = ini.GetFloat("MagmaOrb", "fNeutralDamage", _magmaNeutralDamage);
		_magmaFriendlyShove = ini.GetFloat("MagmaOrb", "fFriendlyShove", _magmaFriendlyShove);
		_magmaCasterShove = ini.GetFloat("MagmaOrb", "fCasterShove", _magmaCasterShove);
		_magmaNeutralShove = ini.GetFloat("MagmaOrb", "fNeutralShove", _magmaNeutralShove);
		_magmaIntactScale = ini.GetFloat("MagmaOrb", "fIntactScale", _magmaIntactScale);
		_magmaCrackedScale = ini.GetFloat("MagmaOrb", "fCrackedScale", _magmaCrackedScale);
		_magmaRuptureScale = ini.GetFloat("MagmaOrb", "fRuptureScale", _magmaRuptureScale);
		_magmaShellHeat = ini.GetFloat("MagmaOrb", "fShellHeat", _magmaShellHeat);
		_magmaCoreFill = ini.GetFloat("MagmaOrb", "fCoreFill", _magmaCoreFill);
		if (_magmaMaxLive < 1) {
			_magmaMaxLive = 1;
		}
		_magmaMass = std::clamp(_magmaMass, 1.2f, 220.0f);
		_magmaSpeed = std::clamp(_magmaSpeed, 560.0f, 2800.0f);
		_magmaHeatDOT = std::clamp(_magmaHeatDOT, 6.0f, 28.0f);
		_magmaDurability = std::clamp(_magmaDurability, 40.0f, 300.0f);
		_magmaCrackFraction = std::clamp(_magmaCrackFraction, 0.40f, 0.90f);
		_magmaRuptureFraction = std::clamp(_magmaRuptureFraction, 0.05f, 0.45f);
		if (_magmaRuptureFraction >= _magmaCrackFraction) {
			_magmaRuptureFraction = _magmaCrackFraction * 0.5f;
		}
		_magmaFriendlyDamage = std::clamp(_magmaFriendlyDamage, 0.0f, 0.40f);
		_magmaFriendlyLava = std::clamp(_magmaFriendlyLava, 0.0f, 0.40f);
		_magmaInstability = std::clamp(_magmaInstability, 0.0f, 0.25f);
		_magmaIntactScale = std::clamp(_magmaIntactScale, 0.80f, 1.60f);
		_magmaCrackedScale = std::clamp(_magmaCrackedScale, 0.90f, 1.80f);
		_magmaRuptureScale = std::clamp(_magmaRuptureScale, 1.00f, 2.20f);
		_magmaShellHeat = std::clamp(_magmaShellHeat, 8.0f, 120.0f);
		_magmaCoreFill = std::clamp(_magmaCoreFill, 1.0f, 8.0f);
		_magmaEnergyToDamage = std::clamp(_magmaEnergyToDamage, 0.0000005f, 0.0000040f);
		if (_magmaLifetime <= 0.0f) {
			_magmaLifetime = 6.5f;
		}

		_electricEnabled = ini.GetBool("ElectricOrb", "bEnabled", _electricEnabled);
		_electricMaxLive = static_cast<std::size_t>(
			ini.GetUInt("ElectricOrb", "uMaxLive", static_cast<std::uint64_t>(_electricMaxLive)));
		_electricMass = ini.GetFloat("ElectricOrb", "fMass", _electricMass);
		_electricSpeed = ini.GetFloat("ElectricOrb", "fSpeed", _electricSpeed);
		_electricRadius = ini.GetFloat("ElectricOrb", "fRadius", _electricRadius);
		_electricLifetime = ini.GetFloat("ElectricOrb", "fLifetime", _electricLifetime);
		_electricLaunchHeight = ini.GetFloat("ElectricOrb", "fLaunchHeight", _electricLaunchHeight);
		_electricChargeCapacity = ini.GetFloat("ElectricOrb", "fChargeCapacity", _electricChargeCapacity);
		_electricLeakRate = ini.GetFloat("ElectricOrb", "fLeakRate", _electricLeakRate);
		_electricArcRange = ini.GetFloat("ElectricOrb", "fArcRange", _electricArcRange);
		_electricArcDamage = ini.GetFloat("ElectricOrb", "fArcDamage", _electricArcDamage);
		_electricArcTransfer = ini.GetFloat("ElectricOrb", "fArcTransfer", _electricArcTransfer);
		_electricArcCooldown = ini.GetFloat("ElectricOrb", "fArcCooldown", _electricArcCooldown);
		_electricChainCount = static_cast<std::uint32_t>(
			ini.GetUInt("ElectricOrb", "uChainCount", _electricChainCount));
		_electricChainShare = ini.GetFloat("ElectricOrb", "fChainShare", _electricChainShare);
		_electricPulsePeriod = ini.GetFloat("ElectricOrb", "fPulsePeriod", _electricPulsePeriod);
		_electricNovaRadius = ini.GetFloat("ElectricOrb", "fNovaRadius", _electricNovaRadius);
		_electricEmpRadius = ini.GetFloat("ElectricOrb", "fEmpRadius", _electricEmpRadius);
		_electricEmpTime = ini.GetFloat("ElectricOrb", "fEmpTime", _electricEmpTime);
		_electricInstabilityGain = ini.GetFloat("ElectricOrb", "fInstabilityGain", _electricInstabilityGain);
		_electricMaxDamage = ini.GetFloat("ElectricOrb", "fMaxDamage", _electricMaxDamage);
		_electricHitCooldown = ini.GetFloat("ElectricOrb", "fHitCooldown", _electricHitCooldown);
		_electricEnergyToDamage = ini.GetFloat("ElectricOrb", "fEnergyToDamage", _electricEnergyToDamage);
		_electricEnergyToShove = ini.GetFloat("ElectricOrb", "fEnergyToShove", _electricEnergyToShove);
		_electricContactElectric = ini.GetFloat("ElectricOrb", "fContactElectric", _electricContactElectric);
		_electricImpactStress = ini.GetFloat("ElectricOrb", "fImpactStress", _electricImpactStress);
		_electricTrackMesh = ini.GetBool("ElectricOrb", "bTrackMesh", _electricTrackMesh);
		_electricShellCount = static_cast<std::uint32_t>(
			ini.GetUInt("ElectricOrb", "uShellCount", _electricShellCount));
		_electricArcCount = static_cast<std::uint32_t>(
			ini.GetUInt("ElectricOrb", "uArcCount", _electricArcCount));
		_electricFragments = static_cast<std::uint32_t>(
			ini.GetUInt("ElectricOrb", "uFragments", _electricFragments));
		_electricFragmentShare = ini.GetFloat("ElectricOrb", "fFragmentShare", _electricFragmentShare);
		_electricFragmentSpeed = ini.GetFloat("ElectricOrb", "fFragmentSpeed", _electricFragmentSpeed);
		_electricFragmentLife = ini.GetFloat("ElectricOrb", "fFragmentLife", _electricFragmentLife);
		_electricFragmentHitsFriendly = ini.GetBool(
			"ElectricOrb",
			"bFragmentHitsFriendly",
			_electricFragmentHitsFriendly);
		_electricBreakArcaneShare = ini.GetFloat("ElectricOrb", "fBreakArcaneShare", _electricBreakArcaneShare);
		_electricLingeringField = ini.GetFloat("ElectricOrb", "fLingeringField", _electricLingeringField);
		_electricHurtsCaster = ini.GetBool("ElectricOrb", "bHurtsCaster", _electricHurtsCaster);
		_electricArcsOnFriendly = ini.GetBool("ElectricOrb", "bArcsOnFriendly", _electricArcsOnFriendly);
		_electricFriendlyDamage = ini.GetFloat("ElectricOrb", "fFriendlyDamage", _electricFriendlyDamage);
		_electricCasterDamage = ini.GetFloat("ElectricOrb", "fCasterDamage", _electricCasterDamage);
		_electricNeutralDamage = ini.GetFloat("ElectricOrb", "fNeutralDamage", _electricNeutralDamage);
		if (_electricMaxLive < 1) {
			_electricMaxLive = 1;
		}
		_electricMass = std::max(0.5f, _electricMass);
		_electricChargeCapacity = std::clamp(_electricChargeCapacity, 10.0f, 200.0f);
		_electricLeakRate = std::clamp(_electricLeakRate, 0.1f, 5.0f);
		_electricArcRange = std::clamp(_electricArcRange, 70.0f, 840.0f);
		_electricArcDamage = std::clamp(_electricArcDamage, 4.0f, 60.0f);
		_electricChainCount = std::clamp(_electricChainCount, 1u, 8u);
		_electricEnergyToDamage = std::clamp(_electricEnergyToDamage, 0.00005f, 0.0010f);
		_electricEnergyToShove = std::clamp(_electricEnergyToShove, 0.000005f, 0.0002f);
		_electricContactElectric = std::clamp(_electricContactElectric, 0.0f, 80.0f);
		_electricShellCount = std::clamp(_electricShellCount, 2u, 12u);
		_electricArcCount = std::clamp(_electricArcCount, 3u, 16u);
		_electricFragments = std::min(_electricFragments, 12u);
		_electricFragmentShare = std::clamp(_electricFragmentShare, 0.0f, 0.60f);
		_electricFragmentSpeed = std::clamp(_electricFragmentSpeed, 0.20f, 1.50f);
		_electricFragmentLife = std::clamp(_electricFragmentLife, 0.40f, 6.0f);
		_electricFriendlyDamage = std::clamp(_electricFriendlyDamage, 0.0f, 1.0f);
		_electricCasterDamage = std::clamp(_electricCasterDamage, 0.0f, 1.0f);
		_electricNeutralDamage = std::clamp(_electricNeutralDamage, 0.0f, 1.0f);
		if (_electricLifetime <= 0.0f) {
			_electricLifetime = 8.0f;
		}

		_miniTwisterEnabled = ini.GetBool("MiniTwister", "bEnabled", _miniTwisterEnabled);
		_miniTwisterMaxLive = static_cast<std::size_t>(
			ini.GetUInt("MiniTwister", "uMaxLive", static_cast<std::uint64_t>(_miniTwisterMaxLive)));
		_miniTwisterRadius = ini.GetFloat("MiniTwister", "fRadius", _miniTwisterRadius);
		_miniTwisterSpinRate = ini.GetFloat("MiniTwister", "fSpinRate", _miniTwisterSpinRate);
		_miniTwisterLift = ini.GetFloat("MiniTwister", "fLift", _miniTwisterLift);
		_miniTwisterPull = ini.GetFloat("MiniTwister", "fPull", _miniTwisterPull);
		_miniTwisterShearDps = ini.GetFloat("MiniTwister", "fShearDps", _miniTwisterShearDps);
		_miniTwisterTime = ini.GetFloat("MiniTwister", "fTime", _miniTwisterTime);
		_miniTwisterScatterImpulse = ini.GetFloat("MiniTwister", "fScatterImpulse", _miniTwisterScatterImpulse);
		_miniTwisterChargeRef = ini.GetFloat("MiniTwister", "fChargeRef", _miniTwisterChargeRef);
		_miniTwisterMaxDamage = ini.GetFloat("MiniTwister", "fMaxDamage", _miniTwisterMaxDamage);
		_miniTwisterHitCooldown = ini.GetFloat("MiniTwister", "fHitCooldown", _miniTwisterHitCooldown);
		_miniTwisterHurtsCaster = ini.GetBool("MiniTwister", "bHurtsCaster", _miniTwisterHurtsCaster);
		_miniTwisterHurtsFriendly = ini.GetBool("MiniTwister", "bHurtsFriendly", _miniTwisterHurtsFriendly);
		_miniTwisterIngestFluids = ini.GetBool("MiniTwister", "bIngestFluids", _miniTwisterIngestFluids);
		_miniTwisterIngestDpsMul = ini.GetFloat("MiniTwister", "fIngestDpsMul", _miniTwisterIngestDpsMul);
		_miniTwisterTurbulence = ini.GetFloat("MiniTwister", "fTurbulence", _miniTwisterTurbulence);
		_miniTwisterTrailMax = static_cast<std::size_t>(
			ini.GetUInt("MiniTwister", "uTrailMax", static_cast<std::uint64_t>(_miniTwisterTrailMax)));
		_miniTwisterTrailSpacing = ini.GetFloat("MiniTwister", "fTrailSpacing", _miniTwisterTrailSpacing);
		_miniTwisterTrailRadiusMul = ini.GetFloat("MiniTwister", "fTrailRadiusMul", _miniTwisterTrailRadiusMul);
		_miniTwisterTrailLifeMul = ini.GetFloat("MiniTwister", "fTrailLifeMul", _miniTwisterTrailLifeMul);
		if (_miniTwisterMaxLive < 1) {
			_miniTwisterMaxLive = 1;
		}
		_miniTwisterRadius = std::clamp(_miniTwisterRadius, 1.0f, 8.0f);
		_miniTwisterSpinRate = std::clamp(_miniTwisterSpinRate, 3.0f, 18.0f);
		_miniTwisterLift = std::clamp(_miniTwisterLift, 4.0f, 30.0f);
		_miniTwisterPull = std::clamp(_miniTwisterPull, 6.0f, 36.0f);
		_miniTwisterShearDps = std::clamp(_miniTwisterShearDps, 6.0f, 48.0f);
		_miniTwisterTime = std::clamp(_miniTwisterTime, 0.4f, 12.0f);
		_miniTwisterScatterImpulse = std::clamp(_miniTwisterScatterImpulse, 0.4f, 3.0f);
		_miniTwisterChargeRef = std::clamp(_miniTwisterChargeRef, 4.0f, 80.0f);
		_miniTwisterMaxDamage = std::clamp(_miniTwisterMaxDamage, 10.0f, 200.0f);
		_miniTwisterHitCooldown = std::clamp(_miniTwisterHitCooldown, 0.05f, 0.60f);
		_miniTwisterIngestDpsMul = std::clamp(_miniTwisterIngestDpsMul, 0.25f, 4.0f);
		_miniTwisterTurbulence = std::clamp(_miniTwisterTurbulence, 0.0f, 0.20f);
		_miniTwisterTrailMax = std::min(_miniTwisterTrailMax, static_cast<std::size_t>(8));
		_miniTwisterTrailSpacing = std::clamp(_miniTwisterTrailSpacing, 0.60f, 3.00f);
		_miniTwisterTrailRadiusMul = std::clamp(_miniTwisterTrailRadiusMul, 0.30f, 0.80f);
		_miniTwisterTrailLifeMul = std::clamp(_miniTwisterTrailLifeMul, 0.25f, 0.80f);

		_burgeoningEnabled = ini.GetBool("BurgeoningGrowth", "bEnabled", _burgeoningEnabled);
		_burgeoningMaxLive = static_cast<std::size_t>(
			ini.GetUInt("BurgeoningGrowth", "uMaxLive", static_cast<std::uint64_t>(_burgeoningMaxLive)));
		_burgeoningRadius = ini.GetFloat("BurgeoningGrowth", "fRadius", _burgeoningRadius);
		_burgeoningRate = ini.GetFloat("BurgeoningGrowth", "fRate", _burgeoningRate);
		_burgeoningBind = ini.GetFloat("BurgeoningGrowth", "fBind", _burgeoningBind);
		_burgeoningBloomDamage = ini.GetFloat("BurgeoningGrowth", "fBloomDamage", _burgeoningBloomDamage);
		_burgeoningTime = ini.GetFloat("BurgeoningGrowth", "fTime", _burgeoningTime);
		_burgeoningNutrient = ini.GetFloat("BurgeoningGrowth", "fNutrient", _burgeoningNutrient);
		_burgeoningChargeRef = ini.GetFloat("BurgeoningGrowth", "fChargeRef", _burgeoningChargeRef);
		_burgeoningMaxDamage = ini.GetFloat("BurgeoningGrowth", "fMaxDamage", _burgeoningMaxDamage);
		_burgeoningHitCooldown = ini.GetFloat("BurgeoningGrowth", "fHitCooldown", _burgeoningHitCooldown);
		_burgeoningHurtsCaster = ini.GetBool("BurgeoningGrowth", "bHurtsCaster", _burgeoningHurtsCaster);
		_burgeoningHurtsFriendly = ini.GetBool("BurgeoningGrowth", "bHurtsFriendly", _burgeoningHurtsFriendly);
		if (_burgeoningMaxLive < 1) {
			_burgeoningMaxLive = 1;
		}
		if (_burgeoningMaxLive > 6) {
			_burgeoningMaxLive = 6;
		}
		_burgeoningRadius = std::clamp(_burgeoningRadius, 2.0f, 10.0f);
		_burgeoningRate = std::clamp(_burgeoningRate, 1.0f, 8.0f);
		_burgeoningBind = std::clamp(_burgeoningBind, 20.0f, 200.0f);
		_burgeoningBloomDamage = std::clamp(_burgeoningBloomDamage, 6.0f, 40.0f);
		_burgeoningTime = std::clamp(_burgeoningTime, 1.0f, 6.0f);
		_burgeoningNutrient = std::clamp(_burgeoningNutrient, 0.4f, 2.2f);
		_burgeoningChargeRef = std::clamp(_burgeoningChargeRef, 4.0f, 80.0f);
		_burgeoningMaxDamage = std::clamp(_burgeoningMaxDamage, 10.0f, 200.0f);
		_burgeoningHitCooldown = std::clamp(_burgeoningHitCooldown, 0.05f, 0.60f);

		_hostOfChainsEnabled = ini.GetBool("HostOfChains", "bEnabled", _hostOfChainsEnabled);
		_hostOfChainsMaxLive = static_cast<std::size_t>(
			ini.GetUInt("HostOfChains", "uMaxLive", static_cast<std::uint64_t>(_hostOfChainsMaxLive)));
		_hostOfChainsMaxLinks = static_cast<std::uint32_t>(
			ini.GetUInt("HostOfChains", "uMaxLinks", _hostOfChainsMaxLinks));
		_hostOfChainsRadius = ini.GetFloat("HostOfChains", "fRadius", _hostOfChainsRadius);
		_hostOfChainsPropRate = ini.GetFloat("HostOfChains", "fPropRate", _hostOfChainsPropRate);
		_hostOfChainsTension = ini.GetFloat("HostOfChains", "fTension", _hostOfChainsTension);
		_hostOfChainsEnergyPerLink = ini.GetFloat("HostOfChains", "fEnergyPerLink", _hostOfChainsEnergyPerLink);
		_hostOfChainsCollapse = ini.GetFloat("HostOfChains", "fCollapse", _hostOfChainsCollapse);
		_hostOfChainsTime = ini.GetFloat("HostOfChains", "fTime", _hostOfChainsTime);
		_hostOfChainsCrush = ini.GetFloat("HostOfChains", "fCrush", _hostOfChainsCrush);
		_hostOfChainsPulse = ini.GetFloat("HostOfChains", "fPulse", _hostOfChainsPulse);
		_hostOfChainsChargeRef = ini.GetFloat("HostOfChains", "fChargeRef", _hostOfChainsChargeRef);
		_hostOfChainsMaxDamage = ini.GetFloat("HostOfChains", "fMaxDamage", _hostOfChainsMaxDamage);
		_hostOfChainsHitCooldown = ini.GetFloat("HostOfChains", "fHitCooldown", _hostOfChainsHitCooldown);
		_hostOfChainsHurtsCaster = ini.GetBool("HostOfChains", "bHurtsCaster", _hostOfChainsHurtsCaster);
		_hostOfChainsHurtsFriendly = ini.GetBool("HostOfChains", "bHurtsFriendly", _hostOfChainsHurtsFriendly);
		if (_hostOfChainsMaxLive < 1) {
			_hostOfChainsMaxLive = 1;
		}
		if (_hostOfChainsMaxLive > 6) {
			_hostOfChainsMaxLive = 6;
		}
		_hostOfChainsMaxLinks = std::clamp(_hostOfChainsMaxLinks, 1u, 8u);
		_hostOfChainsRadius = std::clamp(_hostOfChainsRadius, 1.0f, 12.0f);
		_hostOfChainsPropRate = std::clamp(_hostOfChainsPropRate, 0.20f, 3.0f);
		_hostOfChainsTension = std::clamp(_hostOfChainsTension, 100.0f, 2000.0f);
		_hostOfChainsEnergyPerLink = std::clamp(_hostOfChainsEnergyPerLink, 2.0f, 60.0f);
		_hostOfChainsCollapse = std::clamp(_hostOfChainsCollapse, 12.0f, 120.0f);
		_hostOfChainsTime = std::clamp(_hostOfChainsTime, 1.2f, 8.0f);
		_hostOfChainsCrush = std::clamp(_hostOfChainsCrush, 4.0f, 40.0f);
		_hostOfChainsPulse = std::clamp(_hostOfChainsPulse, 4.0f, 40.0f);
		_hostOfChainsChargeRef = std::clamp(_hostOfChainsChargeRef, 4.0f, 80.0f);
		_hostOfChainsMaxDamage = std::clamp(_hostOfChainsMaxDamage, 10.0f, 200.0f);
		_hostOfChainsHitCooldown = std::clamp(_hostOfChainsHitCooldown, 0.05f, 0.60f);

		_shadowVortexEnabled = ini.GetBool("ShadowVortex", "bEnabled", _shadowVortexEnabled);
		_shadowVortexMaxLive = static_cast<std::size_t>(
			ini.GetUInt("ShadowVortex", "uMaxLive", static_cast<std::uint64_t>(_shadowVortexMaxLive)));
		_shadowVortexRadius = ini.GetFloat("ShadowVortex", "fVortexRadius", _shadowVortexRadius);
		_shadowVortexPull = ini.GetFloat("ShadowVortex", "fPullStrength", _shadowVortexPull);
		_shadowVortexShearDps = ini.GetFloat("ShadowVortex", "fShadowShearDamage", _shadowVortexShearDps);
		_shadowVortexInstabilityAmp = ini.GetFloat(
			"ShadowVortex", "fInstabilityAmp", _shadowVortexInstabilityAmp);
		_shadowVortexVisibility = ini.GetFloat(
			"ShadowVortex", "fVisibilityReduction", _shadowVortexVisibility);
		_shadowVortexTime = ini.GetFloat("ShadowVortex", "fDuration", _shadowVortexTime);
		_shadowVortexGrowth = ini.GetFloat("ShadowVortex", "fGrowthRate", _shadowVortexGrowth);
		_shadowVortexAnchor = ini.GetString("ShadowVortex", "sAnchorType", _shadowVortexAnchor);
		_shadowVortexOrbSpeed = ini.GetFloat("ShadowVortex", "fOrbSpeed", _shadowVortexOrbSpeed);
		_shadowVortexMaxDamage = ini.GetFloat("ShadowVortex", "fMaxDamage", _shadowVortexMaxDamage);
		_shadowVortexHitCooldown = ini.GetFloat("ShadowVortex", "fHitCooldown", _shadowVortexHitCooldown);
		_shadowVortexOxygenCost = ini.GetFloat("ShadowVortex", "fOxygenCost", _shadowVortexOxygenCost);
		_shadowVortexInstabilityGain = ini.GetFloat(
			"ShadowVortex", "fInstabilityGain", _shadowVortexInstabilityGain);
		_shadowVortexHurtsCaster = ini.GetBool("ShadowVortex", "bHurtsCaster", _shadowVortexHurtsCaster);
		_shadowVortexHurtsFriendly = ini.GetBool(
			"ShadowVortex", "bHurtsFriendly", _shadowVortexHurtsFriendly);
		if (_shadowVortexMaxLive < 1) {
			_shadowVortexMaxLive = 1;
		}
		if (_shadowVortexMaxLive > 6) {
			_shadowVortexMaxLive = 6;
		}
		_shadowVortexRadius = std::clamp(_shadowVortexRadius, 3.0f, 25.0f);
		_shadowVortexPull = std::clamp(_shadowVortexPull, 0.50f, 40.0f);
		_shadowVortexShearDps = std::clamp(_shadowVortexShearDps, 20.0f, 300.0f);
		_shadowVortexInstabilityAmp = std::clamp(_shadowVortexInstabilityAmp, 1.0f, 10.0f);
		_shadowVortexVisibility = std::clamp(_shadowVortexVisibility, 0.10f, 0.80f);
		_shadowVortexTime = std::clamp(_shadowVortexTime, 3.0f, 20.0f);
		_shadowVortexGrowth = std::clamp(_shadowVortexGrowth, 0.0f, 2.0f);
		_shadowVortexOrbSpeed = std::clamp(_shadowVortexOrbSpeed, 0.50f, 12.0f);
		_shadowVortexMaxDamage = std::clamp(_shadowVortexMaxDamage, 20.0f, 400.0f);
		_shadowVortexHitCooldown = std::clamp(_shadowVortexHitCooldown, 0.05f, 0.60f);
		_shadowVortexOxygenCost = std::clamp(_shadowVortexOxygenCost, 0.0f, 0.04f);
		_shadowVortexInstabilityGain = std::clamp(_shadowVortexInstabilityGain, 0.0f, 0.60f);

		_electricChargeEnabled = ini.GetBool("ElectricCharge", "bEnabled", _electricChargeEnabled);
		_electricChargeMaxLive = static_cast<std::size_t>(
			ini.GetUInt("ElectricCharge", "uMaxLive", static_cast<std::uint64_t>(_electricChargeMaxLive)));
		_electricChargeLevel = ini.GetFloat("ElectricCharge", "fChargeLevel", _electricChargeLevel);
		_electricChargeMax = ini.GetFloat("ElectricCharge", "fMaxCharge", _electricChargeMax);
		_electricChargeMinCast = ini.GetFloat("ElectricCharge", "fMinCast", _electricChargeMinCast);
		_electricChargeBaseDamage = ini.GetFloat("ElectricCharge", "fBaseDamage", _electricChargeBaseDamage);
		_electricChargeChainCount = static_cast<std::uint32_t>(
			ini.GetUInt("ElectricCharge", "uChainCount", _electricChargeChainCount));
		_electricChargeChainRange = ini.GetFloat("ElectricCharge", "fChainRange", _electricChargeChainRange);
		_electricChargeBoltReach = ini.GetFloat("ElectricCharge", "fBoltReach", _electricChargeBoltReach);
		_electricChargeFieldRadius = ini.GetFloat(
			"ElectricCharge", "fFieldRadius", _electricChargeFieldRadius);
		_electricChargeTime = ini.GetFloat("ElectricCharge", "fChargeTime", _electricChargeTime);
		_electricChargeTimeMin = ini.GetFloat("ElectricCharge", "fChargeTimeMin", _electricChargeTimeMin);
		_electricChargeTimeMax = ini.GetFloat("ElectricCharge", "fChargeTimeMax", _electricChargeTimeMax);
		_electricChargeDischargeDelay = ini.GetFloat(
			"ElectricCharge", "fDischargeDelay", _electricChargeDischargeDelay);
		_electricChargeOvercharge = ini.GetFloat(
			"ElectricCharge", "fOverchargeThreshold", _electricChargeOvercharge);
		_electricChargeOverchargePenalty = ini.GetFloat(
			"ElectricCharge", "fOverchargePenalty", _electricChargeOverchargePenalty);
		_electricChargeInstabilityPerSecond = ini.GetFloat(
			"ElectricCharge", "fInstabilityPerSecond", _electricChargeInstabilityPerSecond);
		_electricChargeInstabilityGain = ini.GetFloat(
			"ElectricCharge", "fInstabilityGain", _electricChargeInstabilityGain);
		_electricChargeOxygenCost = ini.GetFloat("ElectricCharge", "fOxygenCost", _electricChargeOxygenCost);
		_electricChargeDuration = ini.GetFloat("ElectricCharge", "fDuration", _electricChargeDuration);
		_electricChargeDurationMin = ini.GetFloat(
			"ElectricCharge", "fDurationMin", _electricChargeDurationMin);
		_electricChargeDurationMax = ini.GetFloat(
			"ElectricCharge", "fDurationMax", _electricChargeDurationMax);
		_electricChargeMode = ini.GetString("ElectricCharge", "sDischargeMode", _electricChargeMode);
		_electricChargeLaunchHeight = ini.GetFloat(
			"ElectricCharge", "fLaunchHeight", _electricChargeLaunchHeight);
		_electricChargeEnergyToShove = ini.GetFloat(
			"ElectricCharge", "fEnergyToShove", _electricChargeEnergyToShove);
		_electricChargeMaxDamage = ini.GetFloat("ElectricCharge", "fMaxDamage", _electricChargeMaxDamage);
		_electricChargeHitCooldown = ini.GetFloat(
			"ElectricCharge", "fHitCooldown", _electricChargeHitCooldown);
		_electricChargeHopFalloff = ini.GetFloat(
			"ElectricCharge", "fHopFalloff", _electricChargeHopFalloff);
		_electricChargeTickInterval = ini.GetFloat(
			"ElectricCharge", "fTickInterval", _electricChargeTickInterval);
		_electricChargeNoiseAmp = ini.GetFloat("ElectricCharge", "fNoiseAmp", _electricChargeNoiseAmp);
		_electricChargeOrbitSpeed = ini.GetFloat(
			"ElectricCharge", "fOrbitSpeed", _electricChargeOrbitSpeed);
		_electricChargeGrowth = ini.GetFloat("ElectricCharge", "fGrowthRate", _electricChargeGrowth);
		_electricChargeCapacitorLife = ini.GetFloat(
			"ElectricCharge", "fCapacitorLife", _electricChargeCapacitorLife);
		_electricChargeCapacitorDamage = ini.GetFloat(
			"ElectricCharge", "fCapacitorDamage", _electricChargeCapacitorDamage);
		_electricChargeHurtsCaster = ini.GetBool(
			"ElectricCharge", "bHurtsCaster", _electricChargeHurtsCaster);
		_electricChargeHurtsFriendly = ini.GetBool(
			"ElectricCharge", "bHurtsFriendly", _electricChargeHurtsFriendly);
		if (_electricChargeMaxLive < 1) {
			_electricChargeMaxLive = 1;
		}
		if (_electricChargeMaxLive > 6) {
			_electricChargeMaxLive = 6;
		}
		_electricChargeLevel = std::clamp(_electricChargeLevel, 0.50f, 3.0f);
		_electricChargeMax = std::clamp(_electricChargeMax, 1.0f, 4.0f);
		_electricChargeMinCast = std::clamp(_electricChargeMinCast, 0.15f, 1.0f);
		_electricChargeBaseDamage = std::clamp(_electricChargeBaseDamage, 20.0f, 200.0f);
		_electricChargeChainCount = std::clamp(_electricChargeChainCount, 1u, 8u);
		_electricChargeChainRange = std::clamp(_electricChargeChainRange, 3.0f, 24.0f);
		_electricChargeBoltReach = std::clamp(_electricChargeBoltReach, 8.0f, 40.0f);
		_electricChargeFieldRadius = std::clamp(_electricChargeFieldRadius, 2.0f, 12.0f);
		_electricChargeTime = std::clamp(_electricChargeTime, 0.5f, 3.0f);
		_electricChargeTimeMin = std::clamp(_electricChargeTimeMin, 0.35f, 1.5f);
		_electricChargeTimeMax = std::clamp(_electricChargeTimeMax, 1.5f, 4.0f);
		_electricChargeDischargeDelay = std::clamp(_electricChargeDischargeDelay, 0.05f, 0.60f);
		_electricChargeOvercharge = std::clamp(_electricChargeOvercharge, 1.1f, 2.5f);
		_electricChargeOverchargePenalty = std::clamp(_electricChargeOverchargePenalty, 0.0f, 12.0f);
		_electricChargeInstabilityPerSecond = std::clamp(
			_electricChargeInstabilityPerSecond, 0.0f, 8.0f);
		_electricChargeInstabilityGain = std::clamp(_electricChargeInstabilityGain, 0.0f, 0.60f);
		_electricChargeOxygenCost = std::clamp(_electricChargeOxygenCost, 0.0f, 0.04f);
		_electricChargeDuration = std::clamp(_electricChargeDuration, 3.0f, 16.0f);
		_electricChargeDurationMin = std::clamp(_electricChargeDurationMin, 2.0f, 8.0f);
		_electricChargeDurationMax = std::clamp(_electricChargeDurationMax, 6.0f, 20.0f);
		_electricChargeLaunchHeight = std::clamp(_electricChargeLaunchHeight, 40.0f, 160.0f);
		_electricChargeEnergyToShove = std::clamp(_electricChargeEnergyToShove, 0.008f, 0.08f);
		_electricChargeMaxDamage = std::clamp(_electricChargeMaxDamage, 40.0f, 400.0f);
		_electricChargeHitCooldown = std::clamp(_electricChargeHitCooldown, 0.05f, 0.60f);
		_electricChargeHopFalloff = std::clamp(_electricChargeHopFalloff, 0.40f, 0.92f);
		_electricChargeTickInterval = std::clamp(_electricChargeTickInterval, 0.08f, 0.60f);
		_electricChargeNoiseAmp = std::clamp(_electricChargeNoiseAmp, 12.0f, 56.0f);
		_electricChargeOrbitSpeed = std::clamp(_electricChargeOrbitSpeed, 0.40f, 8.0f);
		_electricChargeGrowth = std::clamp(_electricChargeGrowth, 0.0f, 2.0f);
		_electricChargeCapacitorLife = std::clamp(_electricChargeCapacitorLife, 1.0f, 2.0f);
		_electricChargeCapacitorDamage = std::clamp(_electricChargeCapacitorDamage, 1.0f, 2.0f);

		_horologyEnabled = ini.GetBool("Horology", "bEnabled", _horologyEnabled);
		_horologyMaxLive = static_cast<std::size_t>(ini.GetUInt("Horology", "uMaxLive", static_cast<std::uint64_t>(_horologyMaxLive)));
		_horologyDuration = ini.GetFloat("Horology", "fDuration", _horologyDuration);
		_horologyRadius = ini.GetFloat("Horology", "fRadius", _horologyRadius);
		_horologyDamage = ini.GetFloat("Horology", "fDamage", _horologyDamage);
		_horologySpeed = ini.GetFloat("Horology", "fSpeed", _horologySpeed);
		_horologyLaunchHeight = ini.GetFloat("Horology", "fLaunchHeight", _horologyLaunchHeight);
		_horologyPlaceRange = ini.GetFloat("Horology", "fPlaceRange", _horologyPlaceRange);
		_horologyArmTime = ini.GetFloat("Horology", "fArmTime", _horologyArmTime);
		_horologyTickInterval = ini.GetFloat("Horology", "fTickInterval", _horologyTickInterval);
		_horologyFlying = ini.GetBool("Horology", "bFlying", _horologyFlying);
		_horologyPayloadOnly = ini.GetBool("Horology", "bPayloadOnly", _horologyPayloadOnly);

		_steamconeEnabled = ini.GetBool("SteamCone", "bEnabled", _steamconeEnabled);
		_steamconeMaxLive = static_cast<std::size_t>(ini.GetUInt("SteamCone", "uMaxLive", static_cast<std::uint64_t>(_steamconeMaxLive)));
		_steamconeDuration = ini.GetFloat("SteamCone", "fDuration", _steamconeDuration);
		_steamconeRadius = ini.GetFloat("SteamCone", "fRadius", _steamconeRadius);
		_steamconeDamage = ini.GetFloat("SteamCone", "fDamage", _steamconeDamage);
		_steamconeSpeed = ini.GetFloat("SteamCone", "fSpeed", _steamconeSpeed);
		_steamconeLaunchHeight = ini.GetFloat("SteamCone", "fLaunchHeight", _steamconeLaunchHeight);
		_steamconePlaceRange = ini.GetFloat("SteamCone", "fPlaceRange", _steamconePlaceRange);
		_steamconeArmTime = ini.GetFloat("SteamCone", "fArmTime", _steamconeArmTime);
		_steamconeTickInterval = ini.GetFloat("SteamCone", "fTickInterval", _steamconeTickInterval);
		_steamconeFlying = ini.GetBool("SteamCone", "bFlying", _steamconeFlying);
		_steamconePayloadOnly = ini.GetBool("SteamCone", "bPayloadOnly", _steamconePayloadOnly);

		_ratchetEnabled = ini.GetBool("Ratchet", "bEnabled", _ratchetEnabled);
		_ratchetMaxLive = static_cast<std::size_t>(ini.GetUInt("Ratchet", "uMaxLive", static_cast<std::uint64_t>(_ratchetMaxLive)));
		_ratchetDuration = ini.GetFloat("Ratchet", "fDuration", _ratchetDuration);
		_ratchetRadius = ini.GetFloat("Ratchet", "fRadius", _ratchetRadius);
		_ratchetDamage = ini.GetFloat("Ratchet", "fDamage", _ratchetDamage);
		_ratchetSpeed = ini.GetFloat("Ratchet", "fSpeed", _ratchetSpeed);
		_ratchetLaunchHeight = ini.GetFloat("Ratchet", "fLaunchHeight", _ratchetLaunchHeight);
		_ratchetPlaceRange = ini.GetFloat("Ratchet", "fPlaceRange", _ratchetPlaceRange);
		_ratchetArmTime = ini.GetFloat("Ratchet", "fArmTime", _ratchetArmTime);
		_ratchetTickInterval = ini.GetFloat("Ratchet", "fTickInterval", _ratchetTickInterval);
		_ratchetFlying = ini.GetBool("Ratchet", "bFlying", _ratchetFlying);
		_ratchetPayloadOnly = ini.GetBool("Ratchet", "bPayloadOnly", _ratchetPayloadOnly);

		_cograilEnabled = ini.GetBool("Cograil", "bEnabled", _cograilEnabled);
		_cograilMaxLive = static_cast<std::size_t>(ini.GetUInt("Cograil", "uMaxLive", static_cast<std::uint64_t>(_cograilMaxLive)));
		_cograilDuration = ini.GetFloat("Cograil", "fDuration", _cograilDuration);
		_cograilRadius = ini.GetFloat("Cograil", "fRadius", _cograilRadius);
		_cograilDamage = ini.GetFloat("Cograil", "fDamage", _cograilDamage);
		_cograilSpeed = ini.GetFloat("Cograil", "fSpeed", _cograilSpeed);
		_cograilLaunchHeight = ini.GetFloat("Cograil", "fLaunchHeight", _cograilLaunchHeight);
		_cograilPlaceRange = ini.GetFloat("Cograil", "fPlaceRange", _cograilPlaceRange);
		_cograilArmTime = ini.GetFloat("Cograil", "fArmTime", _cograilArmTime);
		_cograilTickInterval = ini.GetFloat("Cograil", "fTickInterval", _cograilTickInterval);
		_cograilFlying = ini.GetBool("Cograil", "bFlying", _cograilFlying);
		_cograilPayloadOnly = ini.GetBool("Cograil", "bPayloadOnly", _cograilPayloadOnly);

		_glyphEnabled = ini.GetBool("Glyph", "bEnabled", _glyphEnabled);
		_glyphMaxLive = static_cast<std::size_t>(ini.GetUInt("Glyph", "uMaxLive", static_cast<std::uint64_t>(_glyphMaxLive)));
		_glyphDuration = ini.GetFloat("Glyph", "fDuration", _glyphDuration);
		_glyphRadius = ini.GetFloat("Glyph", "fRadius", _glyphRadius);
		_glyphDamage = ini.GetFloat("Glyph", "fDamage", _glyphDamage);
		_glyphSpeed = ini.GetFloat("Glyph", "fSpeed", _glyphSpeed);
		_glyphLaunchHeight = ini.GetFloat("Glyph", "fLaunchHeight", _glyphLaunchHeight);
		_glyphPlaceRange = ini.GetFloat("Glyph", "fPlaceRange", _glyphPlaceRange);
		_glyphArmTime = ini.GetFloat("Glyph", "fArmTime", _glyphArmTime);
		_glyphTickInterval = ini.GetFloat("Glyph", "fTickInterval", _glyphTickInterval);
		_glyphFlying = ini.GetBool("Glyph", "bFlying", _glyphFlying);
		_glyphPayloadOnly = ini.GetBool("Glyph", "bPayloadOnly", _glyphPayloadOnly);

		_watchruneEnabled = ini.GetBool("WatchRune", "bEnabled", _watchruneEnabled);
		_watchruneMaxLive = static_cast<std::size_t>(ini.GetUInt("WatchRune", "uMaxLive", static_cast<std::uint64_t>(_watchruneMaxLive)));
		_watchruneDuration = ini.GetFloat("WatchRune", "fDuration", _watchruneDuration);
		_watchruneRadius = ini.GetFloat("WatchRune", "fRadius", _watchruneRadius);
		_watchruneDamage = ini.GetFloat("WatchRune", "fDamage", _watchruneDamage);
		_watchruneSpeed = ini.GetFloat("WatchRune", "fSpeed", _watchruneSpeed);
		_watchruneLaunchHeight = ini.GetFloat("WatchRune", "fLaunchHeight", _watchruneLaunchHeight);
		_watchrunePlaceRange = ini.GetFloat("WatchRune", "fPlaceRange", _watchrunePlaceRange);
		_watchruneArmTime = ini.GetFloat("WatchRune", "fArmTime", _watchruneArmTime);
		_watchruneTickInterval = ini.GetFloat("WatchRune", "fTickInterval", _watchruneTickInterval);
		_watchruneFlying = ini.GetBool("WatchRune", "bFlying", _watchruneFlying);
		_watchrunePayloadOnly = ini.GetBool("WatchRune", "bPayloadOnly", _watchrunePayloadOnly);

		_laneEnabled = ini.GetBool("Lane", "bEnabled", _laneEnabled);
		_laneMaxLive = static_cast<std::size_t>(ini.GetUInt("Lane", "uMaxLive", static_cast<std::uint64_t>(_laneMaxLive)));
		_laneDuration = ini.GetFloat("Lane", "fDuration", _laneDuration);
		_laneRadius = ini.GetFloat("Lane", "fRadius", _laneRadius);
		_laneDamage = ini.GetFloat("Lane", "fDamage", _laneDamage);
		_laneSpeed = ini.GetFloat("Lane", "fSpeed", _laneSpeed);
		_laneLaunchHeight = ini.GetFloat("Lane", "fLaunchHeight", _laneLaunchHeight);
		_lanePlaceRange = ini.GetFloat("Lane", "fPlaceRange", _lanePlaceRange);
		_laneArmTime = ini.GetFloat("Lane", "fArmTime", _laneArmTime);
		_laneTickInterval = ini.GetFloat("Lane", "fTickInterval", _laneTickInterval);
		_laneFlying = ini.GetBool("Lane", "bFlying", _laneFlying);
		_lanePayloadOnly = ini.GetBool("Lane", "bPayloadOnly", _lanePayloadOnly);

		_starspikeEnabled = ini.GetBool("StarSpike", "bEnabled", _starspikeEnabled);
		_starspikeMaxLive = static_cast<std::size_t>(ini.GetUInt("StarSpike", "uMaxLive", static_cast<std::uint64_t>(_starspikeMaxLive)));
		_starspikeDuration = ini.GetFloat("StarSpike", "fDuration", _starspikeDuration);
		_starspikeRadius = ini.GetFloat("StarSpike", "fRadius", _starspikeRadius);
		_starspikeDamage = ini.GetFloat("StarSpike", "fDamage", _starspikeDamage);
		_starspikeSpeed = ini.GetFloat("StarSpike", "fSpeed", _starspikeSpeed);
		_starspikeLaunchHeight = ini.GetFloat("StarSpike", "fLaunchHeight", _starspikeLaunchHeight);
		_starspikePlaceRange = ini.GetFloat("StarSpike", "fPlaceRange", _starspikePlaceRange);
		_starspikeArmTime = ini.GetFloat("StarSpike", "fArmTime", _starspikeArmTime);
		_starspikeTickInterval = ini.GetFloat("StarSpike", "fTickInterval", _starspikeTickInterval);
		_starspikeFlying = ini.GetBool("StarSpike", "bFlying", _starspikeFlying);
		_starspikePayloadOnly = ini.GetBool("StarSpike", "bPayloadOnly", _starspikePayloadOnly);

		_umbraEnabled = ini.GetBool("Umbra", "bEnabled", _umbraEnabled);
		_umbraMaxLive = static_cast<std::size_t>(ini.GetUInt("Umbra", "uMaxLive", static_cast<std::uint64_t>(_umbraMaxLive)));
		_umbraDuration = ini.GetFloat("Umbra", "fDuration", _umbraDuration);
		_umbraRadius = ini.GetFloat("Umbra", "fRadius", _umbraRadius);
		_umbraDamage = ini.GetFloat("Umbra", "fDamage", _umbraDamage);
		_umbraSpeed = ini.GetFloat("Umbra", "fSpeed", _umbraSpeed);
		_umbraLaunchHeight = ini.GetFloat("Umbra", "fLaunchHeight", _umbraLaunchHeight);
		_umbraPlaceRange = ini.GetFloat("Umbra", "fPlaceRange", _umbraPlaceRange);
		_umbraArmTime = ini.GetFloat("Umbra", "fArmTime", _umbraArmTime);
		_umbraTickInterval = ini.GetFloat("Umbra", "fTickInterval", _umbraTickInterval);
		_umbraFlying = ini.GetBool("Umbra", "bFlying", _umbraFlying);
		_umbraPayloadOnly = ini.GetBool("Umbra", "bPayloadOnly", _umbraPayloadOnly);

		_stakeEnabled = ini.GetBool("Stake", "bEnabled", _stakeEnabled);
		_stakeMaxLive = static_cast<std::size_t>(ini.GetUInt("Stake", "uMaxLive", static_cast<std::uint64_t>(_stakeMaxLive)));
		_stakeDuration = ini.GetFloat("Stake", "fDuration", _stakeDuration);
		_stakeRadius = ini.GetFloat("Stake", "fRadius", _stakeRadius);
		_stakeDamage = ini.GetFloat("Stake", "fDamage", _stakeDamage);
		_stakeSpeed = ini.GetFloat("Stake", "fSpeed", _stakeSpeed);
		_stakeLaunchHeight = ini.GetFloat("Stake", "fLaunchHeight", _stakeLaunchHeight);
		_stakePlaceRange = ini.GetFloat("Stake", "fPlaceRange", _stakePlaceRange);
		_stakeArmTime = ini.GetFloat("Stake", "fArmTime", _stakeArmTime);
		_stakeTickInterval = ini.GetFloat("Stake", "fTickInterval", _stakeTickInterval);
		_stakeFlying = ini.GetBool("Stake", "bFlying", _stakeFlying);
		_stakePayloadOnly = ini.GetBool("Stake", "bPayloadOnly", _stakePayloadOnly);

		_prismEnabled = ini.GetBool("Prism", "bEnabled", _prismEnabled);
		_prismMaxLive = static_cast<std::size_t>(ini.GetUInt("Prism", "uMaxLive", static_cast<std::uint64_t>(_prismMaxLive)));
		_prismDuration = ini.GetFloat("Prism", "fDuration", _prismDuration);
		_prismRadius = ini.GetFloat("Prism", "fRadius", _prismRadius);
		_prismDamage = ini.GetFloat("Prism", "fDamage", _prismDamage);
		_prismSpeed = ini.GetFloat("Prism", "fSpeed", _prismSpeed);
		_prismLaunchHeight = ini.GetFloat("Prism", "fLaunchHeight", _prismLaunchHeight);
		_prismPlaceRange = ini.GetFloat("Prism", "fPlaceRange", _prismPlaceRange);
		_prismArmTime = ini.GetFloat("Prism", "fArmTime", _prismArmTime);
		_prismTickInterval = ini.GetFloat("Prism", "fTickInterval", _prismTickInterval);
		_prismFlying = ini.GetBool("Prism", "bFlying", _prismFlying);
		_prismPayloadOnly = ini.GetBool("Prism", "bPayloadOnly", _prismPayloadOnly);

		_cryocrustEnabled = ini.GetBool("CryoCrust", "bEnabled", _cryocrustEnabled);
		_cryocrustMaxLive = static_cast<std::size_t>(ini.GetUInt("CryoCrust", "uMaxLive", static_cast<std::uint64_t>(_cryocrustMaxLive)));
		_cryocrustDuration = ini.GetFloat("CryoCrust", "fDuration", _cryocrustDuration);
		_cryocrustRadius = ini.GetFloat("CryoCrust", "fRadius", _cryocrustRadius);
		_cryocrustDamage = ini.GetFloat("CryoCrust", "fDamage", _cryocrustDamage);
		_cryocrustSpeed = ini.GetFloat("CryoCrust", "fSpeed", _cryocrustSpeed);
		_cryocrustLaunchHeight = ini.GetFloat("CryoCrust", "fLaunchHeight", _cryocrustLaunchHeight);
		_cryocrustPlaceRange = ini.GetFloat("CryoCrust", "fPlaceRange", _cryocrustPlaceRange);
		_cryocrustArmTime = ini.GetFloat("CryoCrust", "fArmTime", _cryocrustArmTime);
		_cryocrustTickInterval = ini.GetFloat("CryoCrust", "fTickInterval", _cryocrustTickInterval);
		_cryocrustFlying = ini.GetBool("CryoCrust", "bFlying", _cryocrustFlying);
		_cryocrustPayloadOnly = ini.GetBool("CryoCrust", "bPayloadOnly", _cryocrustPayloadOnly);

		_tacticsdashEnabled = ini.GetBool("TacticsDash", "bEnabled", _tacticsdashEnabled);
		_tacticsdashMaxLive = static_cast<std::size_t>(ini.GetUInt("TacticsDash", "uMaxLive", static_cast<std::uint64_t>(_tacticsdashMaxLive)));
		_tacticsdashDuration = ini.GetFloat("TacticsDash", "fDuration", _tacticsdashDuration);
		_tacticsdashRadius = ini.GetFloat("TacticsDash", "fRadius", _tacticsdashRadius);
		_tacticsdashDamage = ini.GetFloat("TacticsDash", "fDamage", _tacticsdashDamage);
		_tacticsdashSpeed = ini.GetFloat("TacticsDash", "fSpeed", _tacticsdashSpeed);
		_tacticsdashLaunchHeight = ini.GetFloat("TacticsDash", "fLaunchHeight", _tacticsdashLaunchHeight);
		_tacticsdashPlaceRange = ini.GetFloat("TacticsDash", "fPlaceRange", _tacticsdashPlaceRange);
		_tacticsdashArmTime = ini.GetFloat("TacticsDash", "fArmTime", _tacticsdashArmTime);
		_tacticsdashTickInterval = ini.GetFloat("TacticsDash", "fTickInterval", _tacticsdashTickInterval);
		_tacticsdashFlying = ini.GetBool("TacticsDash", "bFlying", _tacticsdashFlying);
		_tacticsdashPayloadOnly = ini.GetBool("TacticsDash", "bPayloadOnly", _tacticsdashPayloadOnly);

		_breachmarkEnabled = ini.GetBool("BreachMark", "bEnabled", _breachmarkEnabled);
		_breachmarkMaxLive = static_cast<std::size_t>(ini.GetUInt("BreachMark", "uMaxLive", static_cast<std::uint64_t>(_breachmarkMaxLive)));
		_breachmarkDuration = ini.GetFloat("BreachMark", "fDuration", _breachmarkDuration);
		_breachmarkRadius = ini.GetFloat("BreachMark", "fRadius", _breachmarkRadius);
		_breachmarkDamage = ini.GetFloat("BreachMark", "fDamage", _breachmarkDamage);
		_breachmarkSpeed = ini.GetFloat("BreachMark", "fSpeed", _breachmarkSpeed);
		_breachmarkLaunchHeight = ini.GetFloat("BreachMark", "fLaunchHeight", _breachmarkLaunchHeight);
		_breachmarkPlaceRange = ini.GetFloat("BreachMark", "fPlaceRange", _breachmarkPlaceRange);
		_breachmarkArmTime = ini.GetFloat("BreachMark", "fArmTime", _breachmarkArmTime);
		_breachmarkTickInterval = ini.GetFloat("BreachMark", "fTickInterval", _breachmarkTickInterval);
		_breachmarkFlying = ini.GetBool("BreachMark", "bFlying", _breachmarkFlying);
		_breachmarkPayloadOnly = ini.GetBool("BreachMark", "bPayloadOnly", _breachmarkPayloadOnly);

		_tracernetEnabled = ini.GetBool("TracerNet", "bEnabled", _tracernetEnabled);
		_tracernetMaxLive = static_cast<std::size_t>(ini.GetUInt("TracerNet", "uMaxLive", static_cast<std::uint64_t>(_tracernetMaxLive)));
		_tracernetDuration = ini.GetFloat("TracerNet", "fDuration", _tracernetDuration);
		_tracernetRadius = ini.GetFloat("TracerNet", "fRadius", _tracernetRadius);
		_tracernetDamage = ini.GetFloat("TracerNet", "fDamage", _tracernetDamage);
		_tracernetSpeed = ini.GetFloat("TracerNet", "fSpeed", _tracernetSpeed);
		_tracernetLaunchHeight = ini.GetFloat("TracerNet", "fLaunchHeight", _tracernetLaunchHeight);
		_tracernetPlaceRange = ini.GetFloat("TracerNet", "fPlaceRange", _tracernetPlaceRange);
		_tracernetArmTime = ini.GetFloat("TracerNet", "fArmTime", _tracernetArmTime);
		_tracernetTickInterval = ini.GetFloat("TracerNet", "fTickInterval", _tracernetTickInterval);
		_tracernetFlying = ini.GetBool("TracerNet", "bFlying", _tracernetFlying);
		_tracernetPayloadOnly = ini.GetBool("TracerNet", "bPayloadOnly", _tracernetPayloadOnly);

		_pilotsealEnabled = ini.GetBool("PilotSeal", "bEnabled", _pilotsealEnabled);
		_pilotsealMaxLive = static_cast<std::size_t>(ini.GetUInt("PilotSeal", "uMaxLive", static_cast<std::uint64_t>(_pilotsealMaxLive)));
		_pilotsealDuration = ini.GetFloat("PilotSeal", "fDuration", _pilotsealDuration);
		_pilotsealRadius = ini.GetFloat("PilotSeal", "fRadius", _pilotsealRadius);
		_pilotsealDamage = ini.GetFloat("PilotSeal", "fDamage", _pilotsealDamage);
		_pilotsealSpeed = ini.GetFloat("PilotSeal", "fSpeed", _pilotsealSpeed);
		_pilotsealLaunchHeight = ini.GetFloat("PilotSeal", "fLaunchHeight", _pilotsealLaunchHeight);
		_pilotsealPlaceRange = ini.GetFloat("PilotSeal", "fPlaceRange", _pilotsealPlaceRange);
		_pilotsealArmTime = ini.GetFloat("PilotSeal", "fArmTime", _pilotsealArmTime);
		_pilotsealTickInterval = ini.GetFloat("PilotSeal", "fTickInterval", _pilotsealTickInterval);
		_pilotsealFlying = ini.GetBool("PilotSeal", "bFlying", _pilotsealFlying);
		_pilotsealPayloadOnly = ini.GetBool("PilotSeal", "bPayloadOnly", _pilotsealPayloadOnly);

		_gravtetherEnabled = ini.GetBool("GravTether", "bEnabled", _gravtetherEnabled);
		_gravtetherMaxLive = static_cast<std::size_t>(ini.GetUInt("GravTether", "uMaxLive", static_cast<std::uint64_t>(_gravtetherMaxLive)));
		_gravtetherDuration = ini.GetFloat("GravTether", "fDuration", _gravtetherDuration);
		_gravtetherRadius = ini.GetFloat("GravTether", "fRadius", _gravtetherRadius);
		_gravtetherDamage = ini.GetFloat("GravTether", "fDamage", _gravtetherDamage);
		_gravtetherSpeed = ini.GetFloat("GravTether", "fSpeed", _gravtetherSpeed);
		_gravtetherLaunchHeight = ini.GetFloat("GravTether", "fLaunchHeight", _gravtetherLaunchHeight);
		_gravtetherPlaceRange = ini.GetFloat("GravTether", "fPlaceRange", _gravtetherPlaceRange);
		_gravtetherArmTime = ini.GetFloat("GravTether", "fArmTime", _gravtetherArmTime);
		_gravtetherTickInterval = ini.GetFloat("GravTether", "fTickInterval", _gravtetherTickInterval);
		_gravtetherFlying = ini.GetBool("GravTether", "bFlying", _gravtetherFlying);
		_gravtetherPayloadOnly = ini.GetBool("GravTether", "bPayloadOnly", _gravtetherPayloadOnly);

		_latticeEnabled = ini.GetBool("Lattice", "bEnabled", _latticeEnabled);
		_latticeMaxLive = static_cast<std::size_t>(ini.GetUInt("Lattice", "uMaxLive", static_cast<std::uint64_t>(_latticeMaxLive)));
		_latticeDuration = ini.GetFloat("Lattice", "fDuration", _latticeDuration);
		_latticeRadius = ini.GetFloat("Lattice", "fRadius", _latticeRadius);
		_latticeDamage = ini.GetFloat("Lattice", "fDamage", _latticeDamage);
		_latticeSpeed = ini.GetFloat("Lattice", "fSpeed", _latticeSpeed);
		_latticeLaunchHeight = ini.GetFloat("Lattice", "fLaunchHeight", _latticeLaunchHeight);
		_latticePlaceRange = ini.GetFloat("Lattice", "fPlaceRange", _latticePlaceRange);
		_latticeArmTime = ini.GetFloat("Lattice", "fArmTime", _latticeArmTime);
		_latticeTickInterval = ini.GetFloat("Lattice", "fTickInterval", _latticeTickInterval);
		_latticeFlying = ini.GetBool("Lattice", "bFlying", _latticeFlying);
		_latticePayloadOnly = ini.GetBool("Lattice", "bPayloadOnly", _latticePayloadOnly);

		_needleShowerEnabled = ini.GetBool("NeedleShower", "bEnabled", _needleShowerEnabled);
		_needleShowerMaxLive = static_cast<std::size_t>(
			ini.GetUInt("NeedleShower", "uMaxLive", static_cast<std::uint64_t>(_needleShowerMaxLive)));
		_needleShowerMaxNeedles = static_cast<std::size_t>(
			ini.GetUInt("NeedleShower", "uMaxNeedles", static_cast<std::uint64_t>(_needleShowerMaxNeedles)));
		_needleShowerMaxGas = static_cast<std::uint32_t>(
			ini.GetUInt("NeedleShower", "uMaxGas", _needleShowerMaxGas));
		_needleShowerHoldToChannel = ini.GetBool(
			"NeedleShower", "bHoldToChannel", _needleShowerHoldToChannel);
		_needleShowerChannelTime = ini.GetFloat("NeedleShower", "fChannelTime", _needleShowerChannelTime);
		_needleShowerMinDuration = ini.GetFloat("NeedleShower", "fMinDuration", _needleShowerMinDuration);
		_needleShowerShardRate = ini.GetFloat("NeedleShower", "fShardRate", _needleShowerShardRate);
		_needleShowerShardSpeed = ini.GetFloat("NeedleShower", "fShardSpeed", _needleShowerShardSpeed);
		_needleShowerShardDamage = ini.GetFloat("NeedleShower", "fShardDamage", _needleShowerShardDamage);
		_needleShowerShardRadius = ini.GetFloat("NeedleShower", "fShardRadius", _needleShowerShardRadius);
		_needleShowerGasDuration = ini.GetFloat("NeedleShower", "fGasDuration", _needleShowerGasDuration);
		_needleShowerGasRadius = ini.GetFloat("NeedleShower", "fGasRadius", _needleShowerGasRadius);
		_needleShowerPhaseChance = ini.GetFloat("NeedleShower", "fPhaseChance", _needleShowerPhaseChance);
		_needleShowerChillPerHit = ini.GetFloat("NeedleShower", "fChillPerHit", _needleShowerChillPerHit);
		_needleShowerStacksToFreeze = ini.GetFloat(
			"NeedleShower", "fStacksToFreeze", _needleShowerStacksToFreeze);
		_needleShowerFreezeVuln = ini.GetFloat(
			"NeedleShower", "fFreezeVulnerability", _needleShowerFreezeVuln);
		_needleShowerFreezeDuration = ini.GetFloat(
			"NeedleShower", "fFreezeDuration", _needleShowerFreezeDuration);
		_needleShowerChillDecay = ini.GetFloat("NeedleShower", "fChillDecay", _needleShowerChillDecay);
		_needleShowerChillSoak = ini.GetFloat("NeedleShower", "fChillSoak", _needleShowerChillSoak);
		_needleShowerBleedChance = ini.GetFloat("NeedleShower", "fBleedChance", _needleShowerBleedChance);
		_needleShowerBleedDps = ini.GetFloat("NeedleShower", "fBleedDps", _needleShowerBleedDps);
		_needleShowerBleedDuration = ini.GetFloat(
			"NeedleShower", "fBleedDuration", _needleShowerBleedDuration);
		_needleShowerFractureThreshold = ini.GetFloat(
			"NeedleShower", "fFractureThreshold", _needleShowerFractureThreshold);
		_needleShowerFractureChance = ini.GetFloat(
			"NeedleShower", "fFractureChance", _needleShowerFractureChance);
		_needleShowerFractureCooldown = ini.GetFloat(
			"NeedleShower", "fFractureCooldown", _needleShowerFractureCooldown);
		_needleShowerFractureMul = ini.GetFloat(
			"NeedleShower", "fFractureMul", _needleShowerFractureMul);
		_needleShowerEssencePerSecond = ini.GetFloat(
			"NeedleShower", "fEssencePerSecond", _needleShowerEssencePerSecond);
		_needleShowerInstabilityPerSecond = ini.GetFloat(
			"NeedleShower", "fInstabilityPerSecond", _needleShowerInstabilityPerSecond);
		_needleShowerInstabilityGain = ini.GetFloat(
			"NeedleShower", "fInstabilityGain", _needleShowerInstabilityGain);
		_needleShowerLaunchHeight = ini.GetFloat(
			"NeedleShower", "fLaunchHeight", _needleShowerLaunchHeight);
		_needleShowerEnergyToShove = ini.GetFloat(
			"NeedleShower", "fEnergyToShove", _needleShowerEnergyToShove);
		_needleShowerMaxDamage = ini.GetFloat("NeedleShower", "fMaxDamage", _needleShowerMaxDamage);
		_needleShowerHitCooldown = ini.GetFloat("NeedleShower", "fHitCooldown", _needleShowerHitCooldown);
		_needleShowerConeSpread = ini.GetFloat("NeedleShower", "fConeSpread", _needleShowerConeSpread);
		_needleShowerNeedleLife = ini.GetFloat("NeedleShower", "fNeedleLife", _needleShowerNeedleLife);
		_needleShowerTickInterval = ini.GetFloat(
			"NeedleShower", "fTickInterval", _needleShowerTickInterval);
		_needleShowerFieldRadius = ini.GetFloat(
			"NeedleShower", "fFieldRadius", _needleShowerFieldRadius);
		_needleShowerFieldRange = ini.GetFloat("NeedleShower", "fFieldRange", _needleShowerFieldRange);
		_needleShowerSeedLife = ini.GetFloat("NeedleShower", "fSeedLife", _needleShowerSeedLife);
		_needleShowerInterruptBurst = static_cast<std::uint32_t>(
			ini.GetUInt("NeedleShower", "uInterruptBurst", _needleShowerInterruptBurst));
		_needleShowerOrbitSpeed = ini.GetFloat("NeedleShower", "fOrbitSpeed", _needleShowerOrbitSpeed);
		_needleShowerGasChillPerSecond = ini.GetFloat(
			"NeedleShower", "fGasChillPerSecond", _needleShowerGasChillPerSecond);
		_needleShowerGasSlow = ini.GetFloat("NeedleShower", "fGasSlow", _needleShowerGasSlow);
		_needleShowerCapacitorGain = ini.GetFloat(
			"NeedleShower", "fCapacitorGain", _needleShowerCapacitorGain);
		_needleShowerCapacitorDamage = ini.GetFloat(
			"NeedleShower", "fCapacitorDamage", _needleShowerCapacitorDamage);
		_needleShowerMode = ini.GetString("NeedleShower", "sCastMode", _needleShowerMode);
		_needleShowerHurtsCaster = ini.GetBool(
			"NeedleShower", "bHurtsCaster", _needleShowerHurtsCaster);
		_needleShowerHurtsFriendly = ini.GetBool(
			"NeedleShower", "bHurtsFriendly", _needleShowerHurtsFriendly);
		if (_needleShowerMaxLive < 1) {
			_needleShowerMaxLive = 1;
		}
		if (_needleShowerMaxLive > 4) {
			_needleShowerMaxLive = 4;
		}
		if (_needleShowerMaxNeedles < 4) {
			_needleShowerMaxNeedles = 4;
		}
		if (_needleShowerMaxNeedles > 64) {
			_needleShowerMaxNeedles = 64;
		}
		_needleShowerMaxGas = std::clamp(_needleShowerMaxGas, 2u, 24u);
		_needleShowerChannelTime = std::clamp(_needleShowerChannelTime, 1.5f, 12.0f);
		_needleShowerMinDuration = std::clamp(_needleShowerMinDuration, 0.15f, 1.5f);
		_needleShowerShardRate = std::clamp(_needleShowerShardRate, 2.0f, 16.0f);
		_needleShowerShardSpeed = std::clamp(_needleShowerShardSpeed, 12.0f, 80.0f);
		_needleShowerShardDamage = std::clamp(_needleShowerShardDamage, 6.0f, 60.0f);
		_needleShowerShardRadius = std::clamp(_needleShowerShardRadius, 0.08f, 0.60f);
		_needleShowerGasDuration = std::clamp(_needleShowerGasDuration, 0.20f, 2.0f);
		_needleShowerGasRadius = std::clamp(_needleShowerGasRadius, 0.40f, 4.0f);
		_needleShowerPhaseChance = std::clamp(_needleShowerPhaseChance, 0.05f, 0.85f);
		_needleShowerChillPerHit = std::clamp(_needleShowerChillPerHit, 0.35f, 3.0f);
		_needleShowerStacksToFreeze = std::clamp(_needleShowerStacksToFreeze, 3.0f, 12.0f);
		_needleShowerFreezeVuln = std::clamp(_needleShowerFreezeVuln, 1.2f, 4.0f);
		_needleShowerFreezeDuration = std::clamp(_needleShowerFreezeDuration, 0.80f, 6.0f);
		_needleShowerChillDecay = std::clamp(_needleShowerChillDecay, 0.05f, 2.0f);
		_needleShowerChillSoak = std::clamp(_needleShowerChillSoak, 2.0f, 24.0f);
		_needleShowerBleedChance = std::clamp(_needleShowerBleedChance, 0.0f, 0.60f);
		_needleShowerBleedDps = std::clamp(_needleShowerBleedDps, 1.0f, 20.0f);
		_needleShowerBleedDuration = std::clamp(_needleShowerBleedDuration, 0.80f, 8.0f);
		_needleShowerFractureThreshold = std::clamp(_needleShowerFractureThreshold, 8.0f, 80.0f);
		_needleShowerFractureChance = std::clamp(_needleShowerFractureChance, 0.0f, 0.80f);
		_needleShowerFractureCooldown = std::clamp(_needleShowerFractureCooldown, 0.25f, 3.0f);
		_needleShowerFractureMul = std::clamp(_needleShowerFractureMul, 1.2f, 4.0f);
		_needleShowerEssencePerSecond = std::clamp(_needleShowerEssencePerSecond, 4.0f, 40.0f);
		_needleShowerInstabilityPerSecond = std::clamp(
			_needleShowerInstabilityPerSecond, 0.0f, 12.0f);
		_needleShowerInstabilityGain = std::clamp(_needleShowerInstabilityGain, 0.0f, 0.50f);
		_needleShowerLaunchHeight = std::clamp(_needleShowerLaunchHeight, 40.0f, 160.0f);
		_needleShowerEnergyToShove = std::clamp(_needleShowerEnergyToShove, 0.006f, 0.08f);
		_needleShowerMaxDamage = std::clamp(_needleShowerMaxDamage, 20.0f, 200.0f);
		_needleShowerHitCooldown = std::clamp(_needleShowerHitCooldown, 0.04f, 0.50f);
		_needleShowerConeSpread = std::clamp(_needleShowerConeSpread, 0.04f, 0.40f);
		_needleShowerNeedleLife = std::clamp(_needleShowerNeedleLife, 0.50f, 4.0f);
		_needleShowerTickInterval = std::clamp(_needleShowerTickInterval, 0.12f, 1.0f);
		_needleShowerFieldRadius = std::clamp(_needleShowerFieldRadius, 0.80f, 8.0f);
		_needleShowerFieldRange = std::clamp(_needleShowerFieldRange, 4.0f, 30.0f);
		_needleShowerSeedLife = std::clamp(_needleShowerSeedLife, 1.5f, 10.0f);
		_needleShowerInterruptBurst = std::clamp(_needleShowerInterruptBurst, 3u, 16u);
		_needleShowerOrbitSpeed = std::clamp(_needleShowerOrbitSpeed, 0.40f, 8.0f);
		_needleShowerGasChillPerSecond = std::clamp(_needleShowerGasChillPerSecond, 0.20f, 4.0f);
		_needleShowerGasSlow = std::clamp(_needleShowerGasSlow, 0.05f, 1.2f);
		_needleShowerCapacitorGain = std::clamp(_needleShowerCapacitorGain, 0.0f, 40.0f);
		_needleShowerCapacitorDamage = std::clamp(_needleShowerCapacitorDamage, 0.0f, 0.40f);

		_magneticTwisterEnabled = ini.GetBool("MagneticTwister", "bEnabled", _magneticTwisterEnabled);
		_magneticTwisterMaxLive = static_cast<std::size_t>(
			ini.GetUInt("MagneticTwister", "uMaxLive", static_cast<std::uint64_t>(_magneticTwisterMaxLive)));
		_magneticTwisterMaxMagnetized = static_cast<std::size_t>(
			ini.GetUInt(
				"MagneticTwister",
				"uMaxMagnetized",
				static_cast<std::uint64_t>(_magneticTwisterMaxMagnetized)));
		_magneticTwisterMaxLooseMetal = static_cast<std::uint32_t>(std::min<std::uint64_t>(
			64,
			ini.GetUInt("MagneticTwister", "uMaxLooseMetal", _magneticTwisterMaxLooseMetal)));
		_magneticTwisterRadius = ini.GetFloat("MagneticTwister", "fRadius", _magneticTwisterRadius);
		_magneticTwisterCoreRadius = ini.GetFloat(
			"MagneticTwister", "fCoreRadius", _magneticTwisterCoreRadius);
		_magneticTwisterRotation = ini.GetFloat(
			"MagneticTwister", "fRotationSpeed", _magneticTwisterRotation);
		_magneticTwisterPull = ini.GetFloat("MagneticTwister", "fPullStrength", _magneticTwisterPull);
		_magneticTwisterTorque = ini.GetFloat(
			"MagneticTwister", "fTorqueStrength", _magneticTwisterTorque);
		_magneticTwisterLift = ini.GetFloat("MagneticTwister", "fLiftForce", _magneticTwisterLift);
		_magneticTwisterDuration = ini.GetFloat("MagneticTwister", "fDuration", _magneticTwisterDuration);
		_magneticTwisterEssencePerSecond = ini.GetFloat(
			"MagneticTwister", "fEssencePerSecond", _magneticTwisterEssencePerSecond);
		_magneticTwisterInstabilityPerSecond = ini.GetFloat(
			"MagneticTwister", "fInstabilityPerSecond", _magneticTwisterInstabilityPerSecond);
		_magneticTwisterAffinity = ini.GetFloat(
			"MagneticTwister", "fMetalAffinity", _magneticTwisterAffinity);
		_magneticTwisterMagnetizeDuration = ini.GetFloat(
			"MagneticTwister", "fMagnetizeDuration", _magneticTwisterMagnetizeDuration);
		_magneticTwisterHarvestRate = ini.GetFloat(
			"MagneticTwister", "fHarvestRate", _magneticTwisterHarvestRate);
		_magneticTwisterHarvestInstability = ini.GetFloat(
			"MagneticTwister", "fHarvestInstability", _magneticTwisterHarvestInstability);
		_magneticTwisterShear = ini.GetFloat("MagneticTwister", "fShearDamage", _magneticTwisterShear);
		_magneticTwisterPulse = ini.GetFloat("MagneticTwister", "fPulseStrength", _magneticTwisterPulse);
		_magneticTwisterMaxDamage = ini.GetFloat("MagneticTwister", "fMaxDamage", _magneticTwisterMaxDamage);
		_magneticTwisterHitCooldown = ini.GetFloat(
			"MagneticTwister", "fHitCooldown", _magneticTwisterHitCooldown);
		_magneticTwisterOxygenCost = ini.GetFloat(
			"MagneticTwister", "fOxygenCost", _magneticTwisterOxygenCost);
		_magneticTwisterInstabilityGain = ini.GetFloat(
			"MagneticTwister", "fInstabilityGain", _magneticTwisterInstabilityGain);
		_magneticTwisterMode = ini.GetString("MagneticTwister", "sCastMode", _magneticTwisterMode);
		_magneticTwisterUniversal = ini.GetBool(
			"MagneticTwister", "bUniversal", _magneticTwisterUniversal);
		_magneticTwisterHurtsCaster = ini.GetBool(
			"MagneticTwister", "bHurtsCaster", _magneticTwisterHurtsCaster);
		_magneticTwisterHurtsFriendly = ini.GetBool(
			"MagneticTwister", "bHurtsFriendly", _magneticTwisterHurtsFriendly);
		if (_magneticTwisterMaxLive < 1) {
			_magneticTwisterMaxLive = 1;
		}
		if (_magneticTwisterMaxLive > 6) {
			_magneticTwisterMaxLive = 6;
		}
		if (_magneticTwisterMaxMagnetized < 2) {
			_magneticTwisterMaxMagnetized = 2;
		}
		if (_magneticTwisterMaxMagnetized > 24) {
			_magneticTwisterMaxMagnetized = 24;
		}
		_magneticTwisterRadius = std::clamp(_magneticTwisterRadius, 2.0f, 16.0f);
		_magneticTwisterCoreRadius = std::clamp(_magneticTwisterCoreRadius, 0.40f, 6.0f);
		_magneticTwisterRotation = std::clamp(_magneticTwisterRotation, 30.0f, 360.0f);
		_magneticTwisterPull = std::clamp(_magneticTwisterPull, 0.40f, 4.0f);
		_magneticTwisterTorque = std::clamp(_magneticTwisterTorque, 4.0f, 80.0f);
		_magneticTwisterLift = std::clamp(_magneticTwisterLift, 0.0f, 16.0f);
		_magneticTwisterDuration = std::clamp(_magneticTwisterDuration, 2.0f, 16.0f);
		_magneticTwisterEssencePerSecond = std::clamp(_magneticTwisterEssencePerSecond, 2.0f, 24.0f);
		_magneticTwisterInstabilityPerSecond = std::clamp(
			_magneticTwisterInstabilityPerSecond, 0.0f, 12.0f);
		_magneticTwisterAffinity = std::clamp(_magneticTwisterAffinity, 1.0f, 2.5f);
		_magneticTwisterMagnetizeDuration = std::clamp(_magneticTwisterMagnetizeDuration, 1.0f, 10.0f);
		_magneticTwisterHarvestRate = std::clamp(_magneticTwisterHarvestRate, 0.0f, 20.0f);
		_magneticTwisterHarvestInstability = std::clamp(
			_magneticTwisterHarvestInstability, 0.0f, 1.5f);
		_magneticTwisterShear = std::clamp(_magneticTwisterShear, 4.0f, 80.0f);
		_magneticTwisterPulse = std::clamp(_magneticTwisterPulse, 0.80f, 2.5f);
		_magneticTwisterMaxDamage = std::clamp(_magneticTwisterMaxDamage, 16.0f, 180.0f);
		_magneticTwisterHitCooldown = std::clamp(_magneticTwisterHitCooldown, 0.06f, 0.60f);
		_magneticTwisterOxygenCost = std::clamp(_magneticTwisterOxygenCost, 0.0f, 0.08f);
		_magneticTwisterInstabilityGain = std::clamp(_magneticTwisterInstabilityGain, 0.0f, 0.50f);

		_shrinkwarpEnabled = ini.GetBool("Shrinkwarp", "bEnabled", _shrinkwarpEnabled);
		_shrinkwarpMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Shrinkwarp", "uMaxLive", static_cast<std::uint64_t>(_shrinkwarpMaxLive)));
		_shrinkwarpHoldToChannel = ini.GetBool(
			"Shrinkwarp", "bHoldToChannel", _shrinkwarpHoldToChannel);
		_shrinkwarpChannelMax = ini.GetFloat("Shrinkwarp", "fChannelMax", _shrinkwarpChannelMax);
		_shrinkwarpMinDuration = ini.GetFloat(
			"Shrinkwarp", "fMinDuration", _shrinkwarpMinDuration);
		_shrinkwarpShrinkFactor = ini.GetFloat(
			"Shrinkwarp", "fShrinkFactor", _shrinkwarpShrinkFactor);
		_shrinkwarpWarpLength = ini.GetFloat("Shrinkwarp", "fWarpLength", _shrinkwarpWarpLength);
		_shrinkwarpWarpSpeed = ini.GetFloat("Shrinkwarp", "fWarpSpeed", _shrinkwarpWarpSpeed);
		_shrinkwarpTunnelRadius = ini.GetFloat(
			"Shrinkwarp", "fTunnelRadius", _shrinkwarpTunnelRadius);
		_shrinkwarpProjectileScale = ini.GetFloat(
			"Shrinkwarp", "fProjectileScale", _shrinkwarpProjectileScale);
		_shrinkwarpMomentumScale = ini.GetFloat(
			"Shrinkwarp", "fProjectileMomentumScale", _shrinkwarpMomentumScale);
		_shrinkwarpDualCastSpeed = ini.GetFloat(
			"Shrinkwarp", "fDualCastSpeed", _shrinkwarpDualCastSpeed);
		_shrinkwarpDualCastEssence = ini.GetFloat(
			"Shrinkwarp", "fDualCastEssence", _shrinkwarpDualCastEssence);
		_shrinkwarpDualCastInstability = ini.GetFloat(
			"Shrinkwarp", "fDualCastInstability", _shrinkwarpDualCastInstability);
		_shrinkwarpEssencePerSecond = ini.GetFloat(
			"Shrinkwarp", "fEssencePerSecond", _shrinkwarpEssencePerSecond);
		_shrinkwarpInstabilityPerSecond = ini.GetFloat(
			"Shrinkwarp", "fInstabilityPerSecond", _shrinkwarpInstabilityPerSecond);
		_shrinkwarpInstabilityGain = ini.GetFloat(
			"Shrinkwarp", "fInstabilityGain", _shrinkwarpInstabilityGain);
		_shrinkwarpExitBurstChance = ini.GetFloat(
			"Shrinkwarp", "fExitBurstChance", _shrinkwarpExitBurstChance);
		_shrinkwarpExitBurstRadius = ini.GetFloat(
			"Shrinkwarp", "fExitBurstRadius", _shrinkwarpExitBurstRadius);
		_shrinkwarpExitBurstDamage = ini.GetFloat(
			"Shrinkwarp", "fExitBurstDamage", _shrinkwarpExitBurstDamage);
		_shrinkwarpCapacitorDamage = ini.GetFloat(
			"Shrinkwarp", "fCapacitorDamage", _shrinkwarpCapacitorDamage);
		_shrinkwarpHeavyDamage = ini.GetFloat(
			"Shrinkwarp", "fHeavyDamage", _shrinkwarpHeavyDamage);
		_shrinkwarpMaxWarpPerWindow = ini.GetFloat(
			"Shrinkwarp", "fMaxWarpPerWindow", _shrinkwarpMaxWarpPerWindow);
		_shrinkwarpWarpWindow = ini.GetFloat("Shrinkwarp", "fWarpWindow", _shrinkwarpWarpWindow);
		_shrinkwarpSteer = ini.GetFloat("Shrinkwarp", "fSteer", _shrinkwarpSteer);
		_shrinkwarpOxygenCost = ini.GetFloat("Shrinkwarp", "fOxygenCost", _shrinkwarpOxygenCost);
		_shrinkwarpMaxDamage = ini.GetFloat("Shrinkwarp", "fMaxDamage", _shrinkwarpMaxDamage);
		_shrinkwarpTickInterval = ini.GetFloat(
			"Shrinkwarp", "fTickInterval", _shrinkwarpTickInterval);
		_shrinkwarpBurstCooldown = ini.GetFloat(
			"Shrinkwarp", "fBurstCooldown", _shrinkwarpBurstCooldown);
		_shrinkwarpMode = ini.GetString("Shrinkwarp", "sCastMode", _shrinkwarpMode);
		if (_shrinkwarpMaxLive < 1) {
			_shrinkwarpMaxLive = 1;
		}
		if (_shrinkwarpMaxLive > 2) {
			_shrinkwarpMaxLive = 2;
		}
		_shrinkwarpChannelMax = std::clamp(_shrinkwarpChannelMax, 1.5f, 10.0f);
		_shrinkwarpMinDuration = std::clamp(_shrinkwarpMinDuration, 0.05f, 1.5f);
		_shrinkwarpShrinkFactor = std::clamp(_shrinkwarpShrinkFactor, 0.12f, 0.80f);
		_shrinkwarpWarpLength = std::clamp(_shrinkwarpWarpLength, 3.0f, 24.0f);
		_shrinkwarpWarpSpeed = std::clamp(_shrinkwarpWarpSpeed, 8.0f, 48.0f);
		_shrinkwarpTunnelRadius = std::clamp(_shrinkwarpTunnelRadius, 0.40f, 4.0f);
		_shrinkwarpProjectileScale = std::clamp(_shrinkwarpProjectileScale, 0.20f, 1.0f);
		_shrinkwarpMomentumScale = std::clamp(_shrinkwarpMomentumScale, 0.20f, 1.2f);
		_shrinkwarpDualCastSpeed = std::clamp(_shrinkwarpDualCastSpeed, 1.05f, 2.0f);
		_shrinkwarpDualCastEssence = std::clamp(_shrinkwarpDualCastEssence, 1.10f, 2.5f);
		_shrinkwarpDualCastInstability = std::clamp(_shrinkwarpDualCastInstability, 1.20f, 3.0f);
		_shrinkwarpEssencePerSecond = std::clamp(_shrinkwarpEssencePerSecond, 6.0f, 36.0f);
		_shrinkwarpInstabilityPerSecond = std::clamp(_shrinkwarpInstabilityPerSecond, 0.0f, 12.0f);
		_shrinkwarpInstabilityGain = std::clamp(_shrinkwarpInstabilityGain, 0.0f, 0.50f);
		_shrinkwarpExitBurstChance = std::clamp(_shrinkwarpExitBurstChance, 0.0f, 1.0f);
		_shrinkwarpExitBurstRadius = std::clamp(_shrinkwarpExitBurstRadius, 0.80f, 8.0f);
		_shrinkwarpExitBurstDamage = std::clamp(_shrinkwarpExitBurstDamage, 0.0f, 80.0f);
		_shrinkwarpCapacitorDamage = std::clamp(_shrinkwarpCapacitorDamage, 0.0f, 1.5f);
		_shrinkwarpHeavyDamage = std::clamp(_shrinkwarpHeavyDamage, 8.0f, 200.0f);
		_shrinkwarpMaxWarpPerWindow = std::clamp(_shrinkwarpMaxWarpPerWindow, 6.0f, 60.0f);
		_shrinkwarpWarpWindow = std::clamp(_shrinkwarpWarpWindow, 3.0f, 20.0f);
		_shrinkwarpSteer = std::clamp(_shrinkwarpSteer, 0.0f, 0.45f);
		_shrinkwarpOxygenCost = std::clamp(_shrinkwarpOxygenCost, 0.0f, 0.08f);
		_shrinkwarpMaxDamage = std::clamp(_shrinkwarpMaxDamage, 8.0f, 120.0f);
		_shrinkwarpTickInterval = std::clamp(_shrinkwarpTickInterval, 0.10f, 0.80f);
		_shrinkwarpBurstCooldown = std::clamp(_shrinkwarpBurstCooldown, 0.20f, 4.0f);

		_spiralEnabled = ini.GetBool("SpiralCold", "bEnabled", _spiralEnabled);
		_spiralMaxLive = static_cast<std::size_t>(
			ini.GetUInt("SpiralCold", "uMaxLive", static_cast<std::uint64_t>(_spiralMaxLive)));
		_spiralMaxIcicles = static_cast<std::size_t>(
			ini.GetUInt("SpiralCold", "uMaxIcicles", static_cast<std::uint64_t>(_spiralMaxIcicles)));
		_spiralSegments = static_cast<std::uint32_t>(
			ini.GetUInt("SpiralCold", "uSegments", _spiralSegments));
		_spiralSegmentMass = ini.GetFloat("SpiralCold", "fSegmentMass", _spiralSegmentMass);
		_spiralOmega = ini.GetFloat("SpiralCold", "fOmega", _spiralOmega);
		_spiralRadius = ini.GetFloat("SpiralCold", "fRadius", _spiralRadius);
		_spiralHeight = ini.GetFloat("SpiralCold", "fHeight", _spiralHeight);
		_spiralBuild = ini.GetFloat("SpiralCold", "fBuild", _spiralBuild);
		_spiralLifetime = ini.GetFloat("SpiralCold", "fLifetime", _spiralLifetime);
		_spiralSustainEssence = ini.GetFloat("SpiralCold", "fSustainEssence", _spiralSustainEssence);
		_spiralSustainPullMult = ini.GetFloat("SpiralCold", "fSustainPullMult", _spiralSustainPullMult);
		_spiralIcicleRate = ini.GetFloat("SpiralCold", "fIcicleRate", _spiralIcicleRate);
		_spiralIcicleMass = ini.GetFloat("SpiralCold", "fIcicleMass", _spiralIcicleMass);
		_spiralIcicleSpeed = ini.GetFloat("SpiralCold", "fIcicleSpeed", _spiralIcicleSpeed);
		_spiralIcicleLifetime = ini.GetFloat("SpiralCold", "fIcicleLifetime", _spiralIcicleLifetime);
		_spiralIcicleRadius = ini.GetFloat("SpiralCold", "fIcicleRadius", _spiralIcicleRadius);
		_spiralIcicleDrag = ini.GetFloat("SpiralCold", "fIcicleDrag", _spiralIcicleDrag);
		_spiralEnergyToDamage = ini.GetFloat("SpiralCold", "fEnergyToDamage", _spiralEnergyToDamage);
		_spiralEnergyToShove = ini.GetFloat("SpiralCold", "fEnergyToShove", _spiralEnergyToShove);
		_spiralMaxDamage = ini.GetFloat("SpiralCold", "fMaxDamage", _spiralMaxDamage);
		_spiralKnockdownImpulse = ini.GetFloat("SpiralCold", "fKnockdownImpulse", _spiralKnockdownImpulse);
		_spiralHitCooldown = ini.GetFloat("SpiralCold", "fHitCooldown", _spiralHitCooldown);
		_spiralImpactStress = ini.GetFloat("SpiralCold", "fImpactStress", _spiralImpactStress);
		_spiralBreakArcaneShare = ini.GetFloat("SpiralCold", "fBreakArcaneShare", _spiralBreakArcaneShare);
		_spiralShards = static_cast<std::uint32_t>(
			ini.GetUInt("SpiralCold", "uShards", _spiralShards));
		_spiralShardShare = ini.GetFloat("SpiralCold", "fShardShare", _spiralShardShare);
		_spiralShardSpeed = ini.GetFloat("SpiralCold", "fShardSpeed", _spiralShardSpeed);
		_spiralCraterDuration = ini.GetFloat("SpiralCold", "fCraterDuration", _spiralCraterDuration);
		_spiralBindStacks = static_cast<std::uint32_t>(
			ini.GetUInt("SpiralCold", "uBindStacks", _spiralBindStacks));
		_spiralBindEssence = ini.GetFloat("SpiralCold", "fBindEssence", _spiralBindEssence);
		_spiralVortexRadius = ini.GetFloat("SpiralCold", "fVortexRadius", _spiralVortexRadius);
		_spiralVortexPull = ini.GetFloat("SpiralCold", "fVortexPull", _spiralVortexPull);
		_spiralSlowMax = ini.GetFloat("SpiralCold", "fSlowMax", _spiralSlowMax);
		_spiralHomingTurn = ini.GetFloat("SpiralCold", "fHomingTurn", _spiralHomingTurn);
		_spiralHomingRange = ini.GetFloat("SpiralCold", "fHomingRange", _spiralHomingRange);
		_spiralNeedlesRateMult = ini.GetFloat("SpiralCold", "fNeedlesRateMult", _spiralNeedlesRateMult);
		_spiralNeedlesMassMult = ini.GetFloat("SpiralCold", "fNeedlesMassMult", _spiralNeedlesMassMult);
		_spiralNeedlesSpeedMult = ini.GetFloat("SpiralCold", "fNeedlesSpeedMult", _spiralNeedlesSpeedMult);
		_spiralNeedlesDurMult = ini.GetFloat("SpiralCold", "fNeedlesDurMult", _spiralNeedlesDurMult);
		_spiralCycloneOmegaMult = ini.GetFloat("SpiralCold", "fCycloneOmegaMult", _spiralCycloneOmegaMult);
		_spiralCycloneMassMult = ini.GetFloat("SpiralCold", "fCycloneMassMult", _spiralCycloneMassMult);
		_spiralCycloneRateMult = ini.GetFloat("SpiralCold", "fCycloneRateMult", _spiralCycloneRateMult);
		_spiralAnchorOmegaMult = ini.GetFloat("SpiralCold", "fAnchorOmegaMult", _spiralAnchorOmegaMult);
		_spiralAnchorVortexMult = ini.GetFloat("SpiralCold", "fAnchorVortexMult", _spiralAnchorVortexMult);
		_spiralAnchorLifeMult = ini.GetFloat("SpiralCold", "fAnchorLifeMult", _spiralAnchorLifeMult);
		_spiralMagnetPullMult = ini.GetFloat("SpiralCold", "fMagnetPullMult", _spiralMagnetPullMult);
		_spiralHurtsCaster = ini.GetBool("SpiralCold", "bHurtsCaster", _spiralHurtsCaster);
		_spiralTriggersOnFriendly = ini.GetBool("SpiralCold", "bTriggersOnFriendly", _spiralTriggersOnFriendly);
		_spiralFriendlyDamage = ini.GetFloat("SpiralCold", "fFriendlyDamage", _spiralFriendlyDamage);
		_spiralCasterDamage = ini.GetFloat("SpiralCold", "fCasterDamage", _spiralCasterDamage);
		_spiralNeutralDamage = ini.GetFloat("SpiralCold", "fNeutralDamage", _spiralNeutralDamage);
		_spiralFriendlyShove = ini.GetFloat("SpiralCold", "fFriendlyShove", _spiralFriendlyShove);
		_spiralCasterShove = ini.GetFloat("SpiralCold", "fCasterShove", _spiralCasterShove);
		_spiralNeutralShove = ini.GetFloat("SpiralCold", "fNeutralShove", _spiralNeutralShove);

		if (_spiralMaxLive < 1) {
			_spiralMaxLive = 1;
		}
		if (_spiralMaxIcicles < 8) {
			_spiralMaxIcicles = 8;
		}
		if (_spiralSegments < 3) {
			_spiralSegments = 3;
		}
		_spiralSegmentMass = std::max(0.5f, _spiralSegmentMass);
		if (_spiralLifetime <= 0.0f) {
			_spiralLifetime = 8.0f;
		}
		if (_spiralBindStacks < 1) {
			_spiralBindStacks = 1;
		}
		_spiralFriendlyDamage = std::clamp(_spiralFriendlyDamage, 0.0f, 1.0f);
		_spiralCasterDamage = std::clamp(_spiralCasterDamage, 0.0f, 1.0f);
		_spiralNeutralDamage = std::clamp(_spiralNeutralDamage, 0.0f, 1.0f);
		_spiralFriendlyShove = std::clamp(_spiralFriendlyShove, 0.0f, 1.0f);
		_spiralCasterShove = std::clamp(_spiralCasterShove, 0.0f, 1.0f);
		_spiralNeutralShove = std::clamp(_spiralNeutralShove, 0.0f, 1.0f);

		_frostshardEnabled = ini.GetBool("Frostshard", "bEnabled", _frostshardEnabled);
		_frostshardChargeSeconds = ini.GetFloat("Frostshard", "fChargeSeconds", _frostshardChargeSeconds);
		_frostshardDmgLo = ini.GetFloat("Frostshard", "fDamageLo", _frostshardDmgLo);
		_frostshardDmgHi = ini.GetFloat("Frostshard", "fDamageHi", _frostshardDmgHi);
		_frostshardRangeLo = ini.GetFloat("Frostshard", "fRangeLo", _frostshardRangeLo);
		_frostshardRangeHi = ini.GetFloat("Frostshard", "fRangeHi", _frostshardRangeHi);
		_frostshardChill = ini.GetFloat("Frostshard", "fChill", _frostshardChill);
		_frostshardChargeSeconds = std::clamp(_frostshardChargeSeconds, 0.35f, 4.0f);
		_frostshardDmgLo = std::clamp(_frostshardDmgLo, 0.40f, 1.0f);
		_frostshardDmgHi = std::clamp(_frostshardDmgHi, 1.0f, 2.0f);
		if (_frostshardDmgHi < _frostshardDmgLo) {
			_frostshardDmgHi = _frostshardDmgLo;
		}
		_frostshardRangeLo = std::clamp(_frostshardRangeLo, 0.40f, 1.0f);
		_frostshardRangeHi = std::clamp(_frostshardRangeHi, 1.0f, 2.0f);
		if (_frostshardRangeHi < _frostshardRangeLo) {
			_frostshardRangeHi = _frostshardRangeLo;
		}
		_frostshardChill = std::clamp(_frostshardChill, 4.0f, 80.0f);

		_frostwallEnabled = ini.GetBool("Frostwall", "bEnabled", _frostwallEnabled);
		_frostwallEditorID = ini.GetString("Frostwall", "sEditorID", _frostwallEditorID);
		_frostwallLaunchHeight = ini.GetFloat("Frostwall", "fLaunchHeight", _frostwallLaunchHeight);
		_frostwallSeedSpeed = ini.GetFloat("Frostwall", "fSeedSpeed", _frostwallSeedSpeed);
		_frostwallSeedRadius = ini.GetFloat("Frostwall", "fSeedRadius", _frostwallSeedRadius);
		_frostwallSeedLife = ini.GetFloat("Frostwall", "fSeedLife", _frostwallSeedLife);
		_frostwallGravity = ini.GetFloat("Frostwall", "fGravity", _frostwallGravity);
		_frostwallGroundDrop = ini.GetFloat("Frostwall", "fGroundDrop", _frostwallGroundDrop);
		_frostwallHeight = ini.GetFloat("Frostwall", "fHeight", _frostwallHeight);
		_frostwallWidth = ini.GetFloat("Frostwall", "fWidth", _frostwallWidth);
		_frostwallThickness = ini.GetFloat("Frostwall", "fThickness", _frostwallThickness);
		_frostwallDuration = ini.GetFloat("Frostwall", "fDuration", _frostwallDuration);
		_frostwallHpBase = ini.GetFloat("Frostwall", "fHpBase", _frostwallHpBase);
		_frostwallHpPerThickness = ini.GetFloat(
			"Frostwall", "fHpPerThickness", _frostwallHpPerThickness);
		_frostwallFreezeRadius = ini.GetFloat(
			"Frostwall", "fFreezeRadius", _frostwallFreezeRadius);
		_frostwallFreezeChill = ini.GetFloat("Frostwall", "fFreezeChill", _frostwallFreezeChill);
		_frostwallFreezeDamage = ini.GetFloat(
			"Frostwall", "fFreezeDamage", _frostwallFreezeDamage);
		_frostwallContactInterval = ini.GetFloat(
			"Frostwall", "fContactInterval", _frostwallContactInterval);
		_frostwallContactChill = ini.GetFloat(
			"Frostwall", "fContactChill", _frostwallContactChill);
		_frostwallContactDamage = ini.GetFloat(
			"Frostwall", "fContactDamage", _frostwallContactDamage);
		_frostwallContactShove = ini.GetFloat(
			"Frostwall", "fContactShove", _frostwallContactShove);
		_frostwallContactHpDrain = ini.GetFloat(
			"Frostwall", "fContactHpDrain", _frostwallContactHpDrain);
		_frostwallShardMin = static_cast<std::uint32_t>(
			ini.GetUInt("Frostwall", "uShardMin", _frostwallShardMin));
		_frostwallShardMax = static_cast<std::uint32_t>(
			ini.GetUInt("Frostwall", "uShardMax", _frostwallShardMax));
		_frostwallShardDamage = ini.GetFloat("Frostwall", "fShardDamage", _frostwallShardDamage);
		_frostwallShardSpeed = ini.GetFloat("Frostwall", "fShardSpeed", _frostwallShardSpeed);
		_frostwallShardRadius = ini.GetFloat("Frostwall", "fShardRadius", _frostwallShardRadius);
		_frostwallShardLife = ini.GetFloat("Frostwall", "fShardLife", _frostwallShardLife);
		_frostwallShardChill = ini.GetFloat("Frostwall", "fShardChill", _frostwallShardChill);
		_frostwallShardShove = ini.GetFloat("Frostwall", "fShardShove", _frostwallShardShove);
		_frostwallMaxDamage = ini.GetFloat("Frostwall", "fMaxDamage", _frostwallMaxDamage);
		_frostwallChargeRef = ini.GetFloat("Frostwall", "fChargeRef", _frostwallChargeRef);
		_frostwallMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Frostwall", "uMaxLive", static_cast<std::uint64_t>(_frostwallMaxLive)));
		_frostwallMaxSeeds = static_cast<std::size_t>(
			ini.GetUInt("Frostwall", "uMaxSeeds", static_cast<std::uint64_t>(_frostwallMaxSeeds)));
		_frostwallHurtsCaster = ini.GetBool("Frostwall", "bHurtsCaster", _frostwallHurtsCaster);
		_frostwallCollisionObject = ini.GetString(
			"Frostwall", "sCollisionObject", _frostwallCollisionObject);
		if (_frostwallEditorID.empty()) {
			_frostwallEditorID = "Arc_Spell_Frostwall";
		}
		_frostwallGroundDrop = std::clamp(_frostwallGroundDrop, 80.0f, 2000.0f);
		_frostwallHeight = std::clamp(_frostwallHeight, 1.0f, 12.0f);
		_frostwallWidth = std::clamp(_frostwallWidth, 1.0f, 16.0f);
		_frostwallThickness = std::clamp(_frostwallThickness, 0.15f, 2.0f);
		_frostwallDuration = std::clamp(_frostwallDuration, 2.0f, 30.0f);
		_frostwallFreezeRadius = std::clamp(_frostwallFreezeRadius, 0.5f, 12.0f);
		_frostwallShardMin = std::clamp(_frostwallShardMin, 1u, 24u);
		_frostwallShardMax = std::clamp(_frostwallShardMax, _frostwallShardMin, 32u);
		_frostwallContactInterval = std::clamp(_frostwallContactInterval, 0.08f, 1.0f);
		if (_frostwallMaxLive < 1) {
			_frostwallMaxLive = 1;
		}
		if (_frostwallMaxSeeds < 1) {
			_frostwallMaxSeeds = 1;
		}

		_orbitEnabled = ini.GetBool("Orbit", "bEnabled", _orbitEnabled);
		_orbitMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Orbit", "uMaxLive", static_cast<std::uint64_t>(_orbitMaxLive)));
		_orbitRadius = ini.GetFloat("Orbit", "fRadius", _orbitRadius);
		_orbitOmega = ini.GetFloat("Orbit", "fOmega", _orbitOmega);
		_orbitPlaneTilt = ini.GetFloat("Orbit", "fPlaneTilt", _orbitPlaneTilt);
		_orbitMaxMass = ini.GetFloat("Orbit", "fMaxMass", _orbitMaxMass);
		_orbitCentripetal = ini.GetFloat("Orbit", "fCentripetalForceScale", _orbitCentripetal);
		_orbitChargePerPass = ini.GetFloat("Orbit", "fChargePerPass", _orbitChargePerPass);
		_orbitPassesToBurst = static_cast<std::uint32_t>(
			ini.GetUInt("Orbit", "uPassesToBurst", _orbitPassesToBurst));
		_orbitDecayTime = ini.GetFloat("Orbit", "fDecayTime", _orbitDecayTime);
		_orbitCollision = static_cast<std::uint32_t>(
			ini.GetUInt("Orbit", "uCollision", _orbitCollision));
		_orbitCraterDuration = ini.GetFloat("Orbit", "fCraterDuration", _orbitCraterDuration);
		_orbitEnergyToDamage = ini.GetFloat("Orbit", "fEnergyToDamage", _orbitEnergyToDamage);
		_orbitEnergyToShove = ini.GetFloat("Orbit", "fEnergyToShove", _orbitEnergyToShove);
		_orbitMaxDamage = ini.GetFloat("Orbit", "fMaxDamage", _orbitMaxDamage);
		_orbitHitCooldown = ini.GetFloat("Orbit", "fHitCooldown", _orbitHitCooldown);
		_orbitAttractRate = ini.GetFloat("Orbit", "fAttractRate", _orbitAttractRate);
		_orbitRepelRate = ini.GetFloat("Orbit", "fRepelRate", _orbitRepelRate);
		_orbitHurtsCaster = ini.GetBool("Orbit", "bHurtsCaster", _orbitHurtsCaster);
		_orbitFriendlyDamage = ini.GetFloat("Orbit", "fFriendlyDamage", _orbitFriendlyDamage);
		_orbitCasterDamage = ini.GetFloat("Orbit", "fCasterDamage", _orbitCasterDamage);
		_orbitNeutralDamage = ini.GetFloat("Orbit", "fNeutralDamage", _orbitNeutralDamage);
		_orbitFriendlyShove = ini.GetFloat("Orbit", "fFriendlyShove", _orbitFriendlyShove);
		_orbitCasterShove = ini.GetFloat("Orbit", "fCasterShove", _orbitCasterShove);
		_orbitNeutralShove = ini.GetFloat("Orbit", "fNeutralShove", _orbitNeutralShove);

		if (_orbitMaxLive < 1) {
			_orbitMaxLive = 1;
		}
		_orbitRadius = std::clamp(_orbitRadius, 50.0f, 3000.0f);
		_orbitOmega = std::clamp(_orbitOmega, 0.2f, 6.0f);
		_orbitPlaneTilt = std::clamp(_orbitPlaneTilt, 0.0f, 180.0f);
		_orbitMaxMass = std::clamp(_orbitMaxMass, 0.1f, 200.0f);
		if (_orbitDecayTime <= 0.0f) {
			_orbitDecayTime = 8.0f;
		}
		if (_orbitCollision > 2) {
			_orbitCollision = 0;
		}
		_orbitFriendlyDamage = std::clamp(_orbitFriendlyDamage, 0.0f, 1.0f);
		_orbitCasterDamage = std::clamp(_orbitCasterDamage, 0.0f, 1.0f);
		_orbitNeutralDamage = std::clamp(_orbitNeutralDamage, 0.0f, 1.0f);
		_orbitFriendlyShove = std::clamp(_orbitFriendlyShove, 0.0f, 1.0f);
		_orbitCasterShove = std::clamp(_orbitCasterShove, 0.0f, 1.0f);
		_orbitNeutralShove = std::clamp(_orbitNeutralShove, 0.0f, 1.0f);

		_tkEnabled = ini.GetBool("Telekinesis", "bEnabled", _tkEnabled);
		_tkMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Telekinesis", "uMaxLive", static_cast<std::uint64_t>(_tkMaxLive)));
		_tkDuration = ini.GetFloat("Telekinesis", "fDuration", _tkDuration);
		_tkTickInterval = ini.GetFloat("Telekinesis", "fTickInterval", _tkTickInterval);
		_tkRange = ini.GetFloat("Telekinesis", "fRange", _tkRange);
		_tkHoldDistance = ini.GetFloat("Telekinesis", "fHoldDistance", _tkHoldDistance);
		_tkLiftHeight = ini.GetFloat("Telekinesis", "fLiftHeight", _tkLiftHeight);
		_tkEssence = ini.GetFloat("Telekinesis", "fEssencePerSecond", _tkEssence);
		_tkEnergyToDamage = ini.GetFloat("Telekinesis", "fEnergyToDamage", _tkEnergyToDamage);
		_tkEnergyToShove = ini.GetFloat("Telekinesis", "fEnergyToShove", _tkEnergyToShove);
		_tkMaxDamage = ini.GetFloat("Telekinesis", "fMaxDamage", _tkMaxDamage);
		_tkHurtsCaster = ini.GetBool("Telekinesis", "bHurtsCaster", _tkHurtsCaster);
		_tkMaxHeld = static_cast<std::uint32_t>(
			ini.GetUInt("Telekinesis", "uMaxHeld", static_cast<std::uint64_t>(_tkMaxHeld)));
		_tkStiffness = ini.GetFloat("Telekinesis", "fStiffness", _tkStiffness);
		_tkCrush = ini.GetFloat("Telekinesis", "fCrushPerSecond", _tkCrush);
		_tkThrowForce = ini.GetFloat("Telekinesis", "fThrowForce", _tkThrowForce);
		_tkSlamForce = ini.GetFloat("Telekinesis", "fSlamForce", _tkSlamForce);
		_tkOrbitRadius = ini.GetFloat("Telekinesis", "fOrbitRadius", _tkOrbitRadius);
		_tkOrbitRate = ini.GetFloat("Telekinesis", "fOrbitRate", _tkOrbitRate);
		_tkShieldDistance = ini.GetFloat("Telekinesis", "fShieldDistance", _tkShieldDistance);
		_tkScatterForce = ini.GetFloat("Telekinesis", "fScatterForce", _tkScatterForce);
		_tkRestrainDrain = ini.GetFloat("Telekinesis", "fRestrainDrain", _tkRestrainDrain);
		_tkMassToPotential = ini.GetFloat("Telekinesis", "fMassToPotential", _tkMassToPotential);

		_chargedRunesEnabled = ini.GetBool("ChargedRunes", "bEnabled", _chargedRunesEnabled);
		_chargedRunesChargeRate = ini.GetFloat("ChargedRunes", "fChargeRate", _chargedRunesChargeRate);
		_chargedRunesMaxCharge = ini.GetFloat("ChargedRunes", "fMaxCharge", _chargedRunesMaxCharge);
		_chargedRunesDischargeType = ini.GetString("ChargedRunes", "sDischargeType", _chargedRunesDischargeType);
		_chargedRunesBurstRadius = ini.GetFloat("ChargedRunes", "fBurstRadius", _chargedRunesBurstRadius);
		_chargedRunesBurstDamageScale = ini.GetFloat("ChargedRunes", "fBurstDamageScale", _chargedRunesBurstDamageScale);
		_chargedRunesChainChance = ini.GetFloat("ChargedRunes", "fChainChance", _chargedRunesChainChance);
		_chargedRunesChainCap = static_cast<std::uint32_t>(
			ini.GetUInt("ChargedRunes", "uChainCap", _chargedRunesChainCap));
		_chargedRunesAutoFailThreshold = ini.GetFloat("ChargedRunes", "fAutoFailThreshold", _chargedRunesAutoFailThreshold);
		_chargedRunesUpkeepPerSecond = ini.GetFloat("ChargedRunes", "fUpkeepPerSecond", _chargedRunesUpkeepPerSecond);
		_chargedRunesMaxLive = static_cast<std::size_t>(
			ini.GetUInt("ChargedRunes", "uMaxLive", static_cast<std::uint64_t>(_chargedRunesMaxLive)));
		_chargedRunesConductivityMul = ini.GetFloat("ChargedRunes", "fConductivityChargeMul", _chargedRunesConductivityMul);
		_chargedRunesChargeRate = std::clamp(_chargedRunesChargeRate, 0.5f, 40.0f);
		_chargedRunesMaxCharge = std::clamp(_chargedRunesMaxCharge, 10.0f, 1000.0f);
		_chargedRunesBurstRadius = std::clamp(_chargedRunesBurstRadius, 50.0f, 1200.0f);
		_chargedRunesBurstDamageScale = std::clamp(_chargedRunesBurstDamageScale, 1.0f, 200.0f);
		_chargedRunesChainChance = std::clamp(_chargedRunesChainChance, 0.0f, 1.0f);
		_chargedRunesAutoFailThreshold = std::clamp(_chargedRunesAutoFailThreshold, 0.5f, 1.2f);
		_chargedRunesUpkeepPerSecond = std::clamp(_chargedRunesUpkeepPerSecond, 0.0f, 10.0f);
		_chargedRunesConductivityMul = std::max(1.0f, _chargedRunesConductivityMul);
		if (_chargedRunesChainCap < 1) {
			_chargedRunesChainCap = 1;
		}
		if (_chargedRunesMaxLive < 1) {
			_chargedRunesMaxLive = 1;
		}

		_hollowBurstEnabled = ini.GetBool("HollowBurst", "bEnabled", _hollowBurstEnabled);
		_hollowBurstDamageFrac = ini.GetFloat("HollowBurst", "fDamageFrac", _hollowBurstDamageFrac);
		_hollowBurstRadius = ini.GetFloat("HollowBurst", "fRadius", _hollowBurstRadius);
		_hollowBurstMaxDamage = ini.GetFloat("HollowBurst", "fMaxDamage", _hollowBurstMaxDamage);
		_hollowBurstHurtsFriendly = ini.GetBool("HollowBurst", "bHurtsFriendly", _hollowBurstHurtsFriendly);
		_hollowBurstDamageFrac = std::clamp(_hollowBurstDamageFrac, 0.05f, 1.0f);
		_hollowBurstRadius = std::clamp(_hollowBurstRadius, 40.0f, 600.0f);
		_hollowBurstMaxDamage = std::clamp(_hollowBurstMaxDamage, 10.0f, 800.0f);

		_magitechMechEnabled = ini.GetBool("MagitechMech", "bEnabled", _magitechMechEnabled);
		_magitechMechFile = ini.GetString("MagitechMech", "sMechs", _magitechMechFile);
		_magitechMechCycleKey = static_cast<std::uint32_t>(
			ini.GetUInt("MagitechMech", "uCycleKey", _magitechMechCycleKey));
		_magitechMechAbility1Key = static_cast<std::uint32_t>(
			ini.GetUInt("MagitechMech", "uAbility1", _magitechMechAbility1Key));
		_magitechMechAbility2Key = static_cast<std::uint32_t>(
			ini.GetUInt("MagitechMech", "uAbility2", _magitechMechAbility2Key));
		_magitechMechAbility3Key = static_cast<std::uint32_t>(
			ini.GetUInt("MagitechMech", "uAbility3", _magitechMechAbility3Key));
		_magitechMechBleedThrough = ini.GetFloat("MagitechMech", "fBleedThrough", _magitechMechBleedThrough);
		_magitechMechBleedThrough = std::clamp(_magitechMechBleedThrough, 0.0f, 1.0f);
		_magitechMechCockpitSeal = ini.GetBool("MagitechMech", "bCockpitSeal", _magitechMechCockpitSeal);
		_magitechMechO2ToHull = ini.GetFloat("MagitechMech", "fO2ToHull", _magitechMechO2ToHull);
		_magitechMechEnvToHull = ini.GetFloat("MagitechMech", "fEnvToHull", _magitechMechEnvToHull);
		_magitechMechCo2ToHull = ini.GetFloat("MagitechMech", "fCo2ToHull", _magitechMechCo2ToHull);
		_magitechMechO2ToHull = std::clamp(_magitechMechO2ToHull, 0.0f, 8.0f);
		_magitechMechEnvToHull = std::clamp(_magitechMechEnvToHull, 0.0f, 8.0f);
		_magitechMechCo2ToHull = std::clamp(_magitechMechCo2ToHull, 0.0f, 8.0f);
		if (_magitechMechFile.empty()) {
			_magitechMechFile = "MagiTechMechs.json";
		}

		_patternEchoEnabled = ini.GetBool("PatternEcho", "bEnabled", _patternEchoEnabled);
		_patternEchoExtraCap = static_cast<std::uint32_t>(ini.GetUInt(
			"PatternEcho", "uExtraProjectileCap", _patternEchoExtraCap));
		if (_patternEchoExtraCap < 1) {
			_patternEchoExtraCap = 1;
		}
		if (_patternEchoExtraCap > 2) {
			_patternEchoExtraCap = 2;
		}

		_wildmagicEnabled = ini.GetBool("Wildmagic", "bEnabled", _wildmagicEnabled);
		_wildmagicInstabilityGain = ini.GetFloat("Wildmagic", "fInstabilityGain", _wildmagicInstabilityGain);
		_wildmagicTriggerChaos = ini.GetFloat("Wildmagic", "fTriggerChaos", _wildmagicTriggerChaos);
		_wildmagicMutationChance = ini.GetFloat("Wildmagic", "fMutationChance", _wildmagicMutationChance);
		_wildmagicElementalDriftRate = ini.GetFloat("Wildmagic", "fElementalDriftRate", _wildmagicElementalDriftRate);
		_wildmagicEnergyLeakRadius = ini.GetFloat("Wildmagic", "fEnergyLeakRadius", _wildmagicEnergyLeakRadius);
		_wildmagicFriendlyDamage = ini.GetFloat("Wildmagic", "fFriendlyDamage", _wildmagicFriendlyDamage);
		_wildmagicRiskMode = ini.GetBool("Wildmagic", "bRiskMode", _wildmagicRiskMode);
		_wildmagicChaosBurstScale = ini.GetFloat("Wildmagic", "fChaosBurstScale", _wildmagicChaosBurstScale);
		_wildmagicPulseRadius = ini.GetFloat("Wildmagic", "fPulseRadius", _wildmagicPulseRadius);
		_wildmagicPulseDamageScale = ini.GetFloat("Wildmagic", "fPulseDamageScale", _wildmagicPulseDamageScale);
		_magitechEnabled = ini.GetBool("Magitech", "bEnabled", _magitechEnabled);
		_magitechModifiers = ini.GetString("Magitech", "sModifiers", _magitechModifiers);
		if (_magitechModifiers.empty()) {
			_magitechModifiers = "MagiTechModifiers.json";
		}
		_magitechConsumeSockets = ini.GetBool("Magitech", "bConsumeSockets", _magitechConsumeSockets);
		_magitechSocketKey = static_cast<std::uint32_t>(
			ini.GetUInt("Magitech", "uSocketKey", _magitechSocketKey));
		_magitechSphereKey = static_cast<std::uint32_t>(
			ini.GetUInt("Magitech", "uSphereKey", _magitechSphereKey));
		_magitechFuseKey = static_cast<std::uint32_t>(
			ini.GetUInt("Magitech", "uFuseKey", _magitechFuseKey));
		_wildmagicInstabilityGain = std::clamp(_wildmagicInstabilityGain, 0.0f, 0.80f);
		_wildmagicTriggerChaos = std::clamp(_wildmagicTriggerChaos, 0.0f, 0.15f);
		_wildmagicMutationChance = std::clamp(_wildmagicMutationChance, 0.0f, 0.40f);
		_wildmagicElementalDriftRate = std::clamp(_wildmagicElementalDriftRate, 0.0f, 0.25f);
		_wildmagicEnergyLeakRadius = std::clamp(_wildmagicEnergyLeakRadius, 200.0f, 1000.0f);
		_wildmagicFriendlyDamage = std::clamp(_wildmagicFriendlyDamage, 0.0f, 1.0f);
		_wildmagicChaosBurstScale = std::clamp(_wildmagicChaosBurstScale, 0.05f, 1.0f);
		_wildmagicPulseRadius = std::clamp(_wildmagicPulseRadius, 50.0f, 1200.0f);
		_wildmagicPulseDamageScale = std::clamp(_wildmagicPulseDamageScale, 1.0f, 200.0f);

		_hydraEnabled = ini.GetBool("Hydra", "bEnabled", _hydraEnabled);
		_hydraHeadCount = static_cast<std::uint32_t>(
			ini.GetUInt("Hydra", "uHeadCount", static_cast<std::uint64_t>(_hydraHeadCount)));
		_hydraHeadStrength = ini.GetFloat("Hydra", "fHeadStrength", _hydraHeadStrength);
		_hydraArcaneCostMul = ini.GetFloat("Hydra", "fArcaneCostMul", _hydraArcaneCostMul);
		_hydraInstabilityGain = ini.GetFloat("Hydra", "fInstabilityGain", _hydraInstabilityGain);
		_hydraSpreadAngle = ini.GetFloat("Hydra", "fSpreadAngle", _hydraSpreadAngle);
		_hydraMaxGeneration = static_cast<std::uint32_t>(
			ini.GetUInt("Hydra", "uMaxGeneration", static_cast<std::uint64_t>(_hydraMaxGeneration)));
		_hydraMaxLiveHeads = static_cast<std::size_t>(
			ini.GetUInt("Hydra", "uMaxLiveHeads", static_cast<std::uint64_t>(_hydraMaxLiveHeads)));
		_hydraPattern = ini.GetString("Hydra", "sPattern", _hydraPattern);
		_hydraFriendlyDamage = ini.GetFloat("Hydra", "fFriendlyDamage", _hydraFriendlyDamage);
		_hydraCascadeDelay = ini.GetFloat("Hydra", "fCascadeDelay", _hydraCascadeDelay);
		_hydraSeekRange = ini.GetFloat("Hydra", "fSeekRange", _hydraSeekRange);
		_hydraThresholdPotential = ini.GetFloat("Hydra", "fThresholdPotential", _hydraThresholdPotential);
		_hydraMutate = ini.GetBool("Hydra", "bMutate", _hydraMutate);
		_hydraElementalDrift = ini.GetFloat("Hydra", "fElementalDrift", _hydraElementalDrift);
		_hydraVelocityDrift = ini.GetFloat("Hydra", "fVelocityDrift", _hydraVelocityDrift);
		if (_hydraHeadCount < 2) {
			_hydraHeadCount = 2;
		}
		if (_hydraHeadCount > 7) {
			_hydraHeadCount = 7;
		}
		_hydraHeadStrength = std::clamp(_hydraHeadStrength, 0.30f, 0.70f);
		_hydraArcaneCostMul = std::clamp(_hydraArcaneCostMul, 0.20f, 0.60f);
		_hydraInstabilityGain = std::clamp(_hydraInstabilityGain, 0.10f, 0.40f);
		_hydraSpreadAngle = std::clamp(_hydraSpreadAngle, 10.0f, 60.0f);
		if (_hydraMaxGeneration < 1) {
			_hydraMaxGeneration = 1;
		}
		if (_hydraMaxLiveHeads < 1) {
			_hydraMaxLiveHeads = 1;
		}
		_hydraFriendlyDamage = std::clamp(_hydraFriendlyDamage, 0.0f, 1.0f);
		_hydraCascadeDelay = std::clamp(_hydraCascadeDelay, 0.05f, 2.5f);
		_hydraSeekRange = std::clamp(_hydraSeekRange, 200.0f, 8000.0f);
		_hydraThresholdPotential = std::max(0.0f, _hydraThresholdPotential);
		_hydraElementalDrift = std::clamp(_hydraElementalDrift, 0.0f, 1.0f);
		_hydraVelocityDrift = std::clamp(_hydraVelocityDrift, 0.0f, 0.40f);

		_clusterBombEnabled = ini.GetBool("ClusterBomb", "bEnabled", _clusterBombEnabled);
		_clusterBombSubCount = static_cast<std::uint32_t>(
			ini.GetUInt("ClusterBomb", "uSubCount", static_cast<std::uint64_t>(_clusterBombSubCount)));
		_clusterBombSubStrength = ini.GetFloat("ClusterBomb", "fSubStrength", _clusterBombSubStrength);
		_clusterBombScatterImpulse = ini.GetFloat("ClusterBomb", "fScatterImpulse", _clusterBombScatterImpulse);
		_clusterBombInstabilityGain = ini.GetFloat("ClusterBomb", "fInstabilityGain", _clusterBombInstabilityGain);
		_clusterBombSpreadAngle = ini.GetFloat("ClusterBomb", "fSpreadAngle", _clusterBombSpreadAngle);
		_clusterBombMaxGeneration = static_cast<std::uint32_t>(
			ini.GetUInt("ClusterBomb", "uMaxGeneration", static_cast<std::uint64_t>(_clusterBombMaxGeneration)));
		_clusterBombMaxLiveSubs = static_cast<std::size_t>(
			ini.GetUInt("ClusterBomb", "uMaxLiveSubs", static_cast<std::uint64_t>(_clusterBombMaxLiveSubs)));
		_clusterBombPattern = ini.GetString("ClusterBomb", "sPattern", _clusterBombPattern);
		_clusterBombFriendlyDamage = ini.GetFloat("ClusterBomb", "fFriendlyDamage", _clusterBombFriendlyDamage);
		_clusterBombSeekRange = ini.GetFloat("ClusterBomb", "fSeekRange", _clusterBombSeekRange);
		_clusterBombChainChance = ini.GetFloat("ClusterBomb", "fChainChance", _clusterBombChainChance);
		_clusterBombCascadeDelay = ini.GetFloat("ClusterBomb", "fCascadeDelay", _clusterBombCascadeDelay);
		_clusterBombThresholdPotential = ini.GetFloat(
			"ClusterBomb",
			"fThresholdPotential",
			_clusterBombThresholdPotential);
		if (_clusterBombSubCount < 3) {
			_clusterBombSubCount = 3;
		}
		if (_clusterBombSubCount > 12) {
			_clusterBombSubCount = 12;
		}
		_clusterBombSubStrength = std::clamp(_clusterBombSubStrength, 0.20f, 0.60f);
		_clusterBombScatterImpulse = std::clamp(_clusterBombScatterImpulse, 200.0f, 1200.0f);
		_clusterBombInstabilityGain = std::clamp(_clusterBombInstabilityGain, 0.05f, 0.25f);
		_clusterBombSpreadAngle = std::clamp(_clusterBombSpreadAngle, 10.0f, 60.0f);
		if (_clusterBombMaxGeneration < 1) {
			_clusterBombMaxGeneration = 1;
		}
		if (_clusterBombMaxLiveSubs < 1) {
			_clusterBombMaxLiveSubs = 1;
		}
		_clusterBombFriendlyDamage = std::clamp(_clusterBombFriendlyDamage, 0.0f, 1.0f);
		_clusterBombSeekRange = std::clamp(_clusterBombSeekRange, 200.0f, 8000.0f);
		_clusterBombChainChance = std::clamp(_clusterBombChainChance, 0.05f, 0.25f);
		_clusterBombCascadeDelay = std::clamp(_clusterBombCascadeDelay, 0.05f, 2.5f);
		_clusterBombThresholdPotential = std::max(0.0f, _clusterBombThresholdPotential);
		_clusterBombArcaneCostMul = std::clamp(
			ini.GetFloat("ClusterBomb", "fArcaneCostMul", _clusterBombArcaneCostMul), 0.0f, 0.40f);

		_piercingEnabled = ini.GetBool("Piercing", "bEnabled", _piercingEnabled);
		_piercingRiskMode = ini.GetBool("Piercing", "bRiskMode", _piercingRiskMode);
		_piercingPenetrationDepth = ini.GetFloat("Piercing", "fPenetrationDepth", _piercingPenetrationDepth);
		_piercingArmorIgnore = ini.GetFloat("Piercing", "fArmorIgnore", _piercingArmorIgnore);
		_piercingEnergyRetention = ini.GetFloat("Piercing", "fEnergyRetention", _piercingEnergyRetention);
		_piercingMultiHitCap = static_cast<std::uint32_t>(
			ini.GetUInt("Piercing", "uMultiHitCap", static_cast<std::uint64_t>(_piercingMultiHitCap)));
		_piercingRicochetChance = ini.GetFloat("Piercing", "fRicochetChance", _piercingRicochetChance);
		_piercingFriendlyDamage = ini.GetFloat("Piercing", "fFriendlyDamage", _piercingFriendlyDamage);
		_piercingInstabilityGain = ini.GetFloat("Piercing", "fInstabilityGain", _piercingInstabilityGain);
		_piercingExitBurst = ini.GetBool("Piercing", "bExitBurst", _piercingExitBurst);
		_piercingPenetrationDepth = std::clamp(_piercingPenetrationDepth, 0.50f, 3.0f);
		_piercingArmorIgnore = std::clamp(_piercingArmorIgnore, 0.20f, 0.60f);
		_piercingEnergyRetention = std::clamp(_piercingEnergyRetention, 0.40f, 0.85f);
		if (_piercingMultiHitCap < 2) {
			_piercingMultiHitCap = 2;
		}
		if (_piercingMultiHitCap > 8) {
			_piercingMultiHitCap = 8;
		}
		_piercingRicochetChance = std::clamp(_piercingRicochetChance, 0.05f, 0.25f);
		_piercingFriendlyDamage = std::clamp(_piercingFriendlyDamage, 0.0f, 1.0f);
		_piercingInstabilityGain = std::clamp(_piercingInstabilityGain, 0.0f, 0.40f);

		_forkingEnabled = ini.GetBool("Forking", "bEnabled", _forkingEnabled);
		_forkingRiskMode = ini.GetBool("Forking", "bRiskMode", _forkingRiskMode);
		_forkingHeadCount = static_cast<std::uint32_t>(
			ini.GetUInt("Forking", "uHeadCount", static_cast<std::uint64_t>(_forkingHeadCount)));
		_forkingHeadStrength = ini.GetFloat("Forking", "fHeadStrength", _forkingHeadStrength);
		_forkingEnergyRetention = ini.GetFloat("Forking", "fEnergyRetention", _forkingEnergyRetention);
		_forkingArcaneCostMul = ini.GetFloat("Forking", "fArcaneCostMul", _forkingArcaneCostMul);
		_forkingInstabilityGain = ini.GetFloat("Forking", "fInstabilityGain", _forkingInstabilityGain);
		_forkingSpreadAngle = ini.GetFloat("Forking", "fSpreadAngle", _forkingSpreadAngle);
		_forkingMaxGeneration = static_cast<std::uint32_t>(
			ini.GetUInt("Forking", "uMaxGeneration", static_cast<std::uint64_t>(_forkingMaxGeneration)));
		_forkingMaxLiveHeads = static_cast<std::size_t>(
			ini.GetUInt("Forking", "uMaxLiveHeads", static_cast<std::uint64_t>(_forkingMaxLiveHeads)));
		_forkingPattern = ini.GetString("Forking", "sPattern", _forkingPattern);
		_forkingSplitCondition = ini.GetString("Forking", "sSplitCondition", _forkingSplitCondition);
		_forkingSplitDelay = ini.GetFloat("Forking", "fSplitDelay", _forkingSplitDelay);
		_forkingProximityRange = ini.GetFloat("Forking", "fProximityRange", _forkingProximityRange);
		_forkingFriendlyDamage = ini.GetFloat("Forking", "fFriendlyDamage", _forkingFriendlyDamage);
		_forkingSeekRange = ini.GetFloat("Forking", "fSeekRange", _forkingSeekRange);
		_forkingThresholdPotential = ini.GetFloat(
			"Forking",
			"fThresholdPotential",
			_forkingThresholdPotential);
		if (_forkingHeadCount < 2) {
			_forkingHeadCount = 2;
		}
		if (_forkingHeadCount > 6) {
			_forkingHeadCount = 6;
		}
		_forkingHeadStrength = std::clamp(_forkingHeadStrength, 0.30f, 0.70f);
		_forkingEnergyRetention = std::clamp(_forkingEnergyRetention, 0.40f, 0.85f);
		_forkingArcaneCostMul = std::clamp(_forkingArcaneCostMul, 0.0f, 0.40f);
		_forkingInstabilityGain = std::clamp(_forkingInstabilityGain, 0.05f, 0.40f);
		_forkingSpreadAngle = std::clamp(_forkingSpreadAngle, 10.0f, 60.0f);
		if (_forkingMaxGeneration < 1) {
			_forkingMaxGeneration = 1;
		}
		if (_forkingMaxLiveHeads < 1) {
			_forkingMaxLiveHeads = 1;
		}
		_forkingSplitDelay = std::clamp(_forkingSplitDelay, 0.08f, 2.5f);
		_forkingProximityRange = std::clamp(_forkingProximityRange, 200.0f, 4000.0f);
		_forkingFriendlyDamage = std::clamp(_forkingFriendlyDamage, 0.0f, 1.0f);
		_forkingSeekRange = std::clamp(_forkingSeekRange, 200.0f, 8000.0f);
		_forkingThresholdPotential = std::max(0.0f, _forkingThresholdPotential);

		_splitterEnabled = ini.GetBool("Splitter", "bEnabled", _splitterEnabled);
		_splitterRiskMode = ini.GetBool("Splitter", "bRiskMode", _splitterRiskMode);
		_splitterCascade = ini.GetBool("Splitter", "bCascade", _splitterCascade);
		_splitterChildPierce = ini.GetBool("Splitter", "bChildPierce", _splitterChildPierce);
		_splitterChildSeek = ini.GetBool("Splitter", "bChildSeek", _splitterChildSeek);
		_splitterBurst = ini.GetBool("Splitter", "bSplitBurst", _splitterBurst);
		_splitterSplitCount = static_cast<std::uint32_t>(
			ini.GetUInt("Splitter", "uSplitCount", static_cast<std::uint64_t>(_splitterSplitCount)));
		_splitterEnergyShare = ini.GetFloat("Splitter", "fEnergyShare", _splitterEnergyShare);
		_splitterVelocityRetention = ini.GetFloat(
			"Splitter", "fVelocityRetention", _splitterVelocityRetention);
		_splitterArcaneCostMul = ini.GetFloat("Splitter", "fArcaneCostMul", _splitterArcaneCostMul);
		_splitterInstabilityGain = ini.GetFloat(
			"Splitter", "fInstabilityGain", _splitterInstabilityGain);
		_splitterSpreadAngle = ini.GetFloat("Splitter", "fSpreadAngle", _splitterSpreadAngle);
		_splitterMaxGeneration = static_cast<std::uint32_t>(
			ini.GetUInt("Splitter", "uMaxGeneration", static_cast<std::uint64_t>(_splitterMaxGeneration)));
		_splitterMaxLiveChildren = static_cast<std::size_t>(
			ini.GetUInt("Splitter", "uMaxLiveChildren", static_cast<std::uint64_t>(_splitterMaxLiveChildren)));
		_splitterPattern = ini.GetString("Splitter", "sPattern", _splitterPattern);
		_splitterSplitCondition = ini.GetString(
			"Splitter", "sSplitCondition", _splitterSplitCondition);
		_splitterSplitDelay = ini.GetFloat("Splitter", "fSplitDelay", _splitterSplitDelay);
		_splitterSplitDistance = ini.GetFloat(
			"Splitter", "fSplitDistance", _splitterSplitDistance);
		_splitterProximityRange = ini.GetFloat(
			"Splitter", "fProximityRange", _splitterProximityRange);
		_splitterFriendlyDamage = ini.GetFloat(
			"Splitter", "fFriendlyDamage", _splitterFriendlyDamage);
		_splitterSeekRange = ini.GetFloat("Splitter", "fSeekRange", _splitterSeekRange);
		if (_splitterSplitCount < 2) {
			_splitterSplitCount = 2;
		}
		if (_splitterSplitCount > 4) {
			_splitterSplitCount = 4;
		}
		_splitterEnergyShare = std::clamp(_splitterEnergyShare, 0.15f, 0.50f);
		_splitterVelocityRetention = std::clamp(_splitterVelocityRetention, 0.50f, 0.90f);
		_splitterArcaneCostMul = std::clamp(_splitterArcaneCostMul, 0.0f, 0.40f);
		_splitterInstabilityGain = std::clamp(_splitterInstabilityGain, 0.05f, 0.40f);
		_splitterSpreadAngle = std::clamp(_splitterSpreadAngle, 10.0f, 70.0f);
		if (_splitterMaxGeneration < 2) {
			_splitterMaxGeneration = 2;
		}
		if (_splitterMaxLiveChildren < 1) {
			_splitterMaxLiveChildren = 1;
		}
		_splitterSplitDelay = std::clamp(_splitterSplitDelay, 0.08f, 2.5f);
		_splitterSplitDistance = std::clamp(_splitterSplitDistance, 120.0f, 8000.0f);
		_splitterProximityRange = std::clamp(_splitterProximityRange, 200.0f, 4000.0f);
		_splitterFriendlyDamage = std::clamp(_splitterFriendlyDamage, 0.20f, 0.30f);
		_splitterSeekRange = std::clamp(_splitterSeekRange, 200.0f, 8000.0f);

		_devouringChaosEnabled = ini.GetBool("DevouringChaos", "bEnabled", _devouringChaosEnabled);
		_devouringChaosRiskMode = ini.GetBool("DevouringChaos", "bRiskMode", _devouringChaosRiskMode);
		_devouringChaosRadius = ini.GetFloat("DevouringChaos", "fChaosRadius", _devouringChaosRadius);
		_devouringChaosPullStrength = ini.GetFloat(
			"DevouringChaos", "fPullStrength", _devouringChaosPullStrength);
		_devouringChaosChargeGain = ini.GetFloat(
			"DevouringChaos", "fChaosChargeGain", _devouringChaosChargeGain);
		_devouringChaosMutationThreshold = ini.GetFloat(
			"DevouringChaos", "fMutationThreshold", _devouringChaosMutationThreshold);
		_devouringChaosCollapseThreshold = ini.GetFloat(
			"DevouringChaos", "fCollapseThreshold", _devouringChaosCollapseThreshold);
		_devouringChaosDuration = ini.GetFloat("DevouringChaos", "fDuration", _devouringChaosDuration);
		_devouringChaosArcaneCostMul = ini.GetFloat(
			"DevouringChaos", "fArcaneCostMul", _devouringChaosArcaneCostMul);
		_devouringChaosInstabilityGain = ini.GetFloat(
			"DevouringChaos", "fInstabilityGain", _devouringChaosInstabilityGain);
		_devouringChaosFriendlyDamage = ini.GetFloat(
			"DevouringChaos", "fFriendlyDamage", _devouringChaosFriendlyDamage);
		_devouringChaosMaxLive = static_cast<std::size_t>(
			ini.GetUInt("DevouringChaos", "uMaxLiveFields", static_cast<std::uint64_t>(_devouringChaosMaxLive)));
		_devouringChaosConditions = ini.GetString(
			"DevouringChaos", "sTriggerCondition", _devouringChaosConditions);
		_devouringChaosRadius = std::clamp(_devouringChaosRadius, 200.0f, 1000.0f);
		_devouringChaosPullStrength = std::clamp(_devouringChaosPullStrength, 150.0f, 900.0f);
		_devouringChaosChargeGain = std::clamp(_devouringChaosChargeGain, 5.0f, 40.0f);
		_devouringChaosMutationThreshold = std::clamp(_devouringChaosMutationThreshold, 60.0f, 180.0f);
		_devouringChaosCollapseThreshold = std::clamp(_devouringChaosCollapseThreshold, 200.0f, 400.0f);
		_devouringChaosDuration = std::clamp(_devouringChaosDuration, 3.0f, 14.0f);
		_devouringChaosArcaneCostMul = std::clamp(_devouringChaosArcaneCostMul, 0.0f, 0.50f);
		_devouringChaosInstabilityGain = std::clamp(_devouringChaosInstabilityGain, 0.05f, 0.60f);
		_devouringChaosFriendlyDamage = std::clamp(_devouringChaosFriendlyDamage, 0.10f, 0.20f);
		if (_devouringChaosMaxLive < 1) {
			_devouringChaosMaxLive = 1;
		}

		_seekingEnabled = ini.GetBool("Seeking", "bEnabled", _seekingEnabled);
		_seekingMode = ini.GetString("Seeking", "sMode", _seekingMode);
		_seekingPriority = ini.GetString("Seeking", "sPriority", _seekingPriority);
		_seekingLockConeAngle = ini.GetFloat("Seeking", "fLockConeAngle", _seekingLockConeAngle);
		_seekingLockRadius = ini.GetFloat("Seeking", "fLockRadius", _seekingLockRadius);
		_seekingTurnRate = ini.GetFloat("Seeking", "fTurnRate", _seekingTurnRate);
		_seekingEnergyCostPerTurn = ini.GetFloat("Seeking", "fEnergyCostPerTurn", _seekingEnergyCostPerTurn);
		_seekingLockPersistence = ini.GetFloat("Seeking", "fLockPersistence", _seekingLockPersistence);
		_seekingInstabilityGain = ini.GetFloat("Seeking", "fInstabilityGain", _seekingInstabilityGain);
		_seekingMaxHops = static_cast<std::uint32_t>(
			ini.GetUInt("Seeking", "uMaxHops", static_cast<std::uint64_t>(_seekingMaxHops)));
		_seekingLeadTime = ini.GetFloat("Seeking", "fLeadTime", _seekingLeadTime);
		_seekingLockPulse = ini.GetBool("Seeking", "bLockPulse", _seekingLockPulse);
		_seekingLockConeAngle = std::clamp(_seekingLockConeAngle, 10.0f, 45.0f);
		_seekingLockRadius = std::clamp(_seekingLockRadius, 420.0f, 2800.0f);
		_seekingTurnRate = std::clamp(_seekingTurnRate, 20.0f, 120.0f);
		_seekingEnergyCostPerTurn = std::clamp(_seekingEnergyCostPerTurn, 0.20f, 1.50f);
		_seekingLockPersistence = std::clamp(_seekingLockPersistence, 0.5f, 4.0f);
		_seekingInstabilityGain = std::clamp(_seekingInstabilityGain, 0.0f, 0.40f);
		if (_seekingMaxHops < 1) {
			_seekingMaxHops = 1;
		}

		_lobbingGrenadeEnabled = ini.GetBool("LobbingGrenade", "bEnabled", _lobbingGrenadeEnabled);
		_lobbingGrenadeLaunchAngle = ini.GetFloat(
			"LobbingGrenade", "fLaunchAngle", _lobbingGrenadeLaunchAngle);
		_lobbingGrenadeThrowForce = ini.GetFloat(
			"LobbingGrenade", "fThrowForce", _lobbingGrenadeThrowForce);
		_lobbingGrenadeDetonationMode = ini.GetString(
			"LobbingGrenade", "sDetonationMode", _lobbingGrenadeDetonationMode);
		_lobbingGrenadePayloadStrength = ini.GetFloat(
			"LobbingGrenade", "fPayloadStrength", _lobbingGrenadePayloadStrength);
		_lobbingGrenadeFuseTime = ini.GetFloat(
			"LobbingGrenade", "fFuseTime", _lobbingGrenadeFuseTime);
		_lobbingGrenadeGravityFactor = ini.GetFloat(
			"LobbingGrenade", "fGravityFactor", _lobbingGrenadeGravityFactor);
		_lobbingGrenadeProximityRange = ini.GetFloat(
			"LobbingGrenade", "fProximityRange", _lobbingGrenadeProximityRange);
		_lobbingGrenadeBounce = ini.GetBool("LobbingGrenade", "bBounce", _lobbingGrenadeBounce);
		_lobbingGrenadeBounces = static_cast<std::uint32_t>(
			ini.GetUInt("LobbingGrenade", "uBounces", static_cast<std::uint64_t>(_lobbingGrenadeBounces)));
		_lobbingGrenadeRestitution = ini.GetFloat(
			"LobbingGrenade", "fRestitution", _lobbingGrenadeRestitution);
		_lobbingGrenadeInstabilityGain = ini.GetFloat(
			"LobbingGrenade", "fInstabilityGain", _lobbingGrenadeInstabilityGain);
		_lobbingGrenadeRuptureInstability = ini.GetFloat(
			"LobbingGrenade", "fRuptureInstability", _lobbingGrenadeRuptureInstability);
		_lobbingGrenadeWaterDamp = ini.GetFloat(
			"LobbingGrenade", "fWaterDamp", _lobbingGrenadeWaterDamp);
		_lobbingGrenadeMetalAmp = ini.GetFloat(
			"LobbingGrenade", "fMetalAmp", _lobbingGrenadeMetalAmp);
		_lobbingGrenadeCorpseAmp = ini.GetFloat(
			"LobbingGrenade", "fCorpseAmp", _lobbingGrenadeCorpseAmp);
		_lobbingGrenadeMaxLive = static_cast<std::size_t>(
			ini.GetUInt("LobbingGrenade", "uMaxLive", static_cast<std::uint64_t>(_lobbingGrenadeMaxLive)));
		_lobbingGrenadeLinks = static_cast<std::uint32_t>(
			ini.GetUInt("LobbingGrenade", "uLinks", static_cast<std::uint64_t>(_lobbingGrenadeLinks)));
		_lobbingGrenadeMinLinksHold = static_cast<std::uint32_t>(
			ini.GetUInt(
				"LobbingGrenade",
				"uMinLinksHold",
				static_cast<std::uint64_t>(_lobbingGrenadeMinLinksHold)));
		_lobbingGrenadeLinkHitCooldown = ini.GetFloat(
			"LobbingGrenade", "fLinkHitCooldown", _lobbingGrenadeLinkHitCooldown);
		_lobbingGrenadeLaunchAngle = std::clamp(_lobbingGrenadeLaunchAngle, 20.0f, 75.0f);
		_lobbingGrenadeThrowForce = std::clamp(_lobbingGrenadeThrowForce, 6.0f, 40.0f);
		_lobbingGrenadePayloadStrength = std::clamp(_lobbingGrenadePayloadStrength, 0.60f, 1.20f);
		_lobbingGrenadeFuseTime = std::clamp(_lobbingGrenadeFuseTime, 0.3f, 4.0f);
		_lobbingGrenadeGravityFactor = std::clamp(_lobbingGrenadeGravityFactor, 0.25f, 2.50f);
		_lobbingGrenadeProximityRange = std::clamp(_lobbingGrenadeProximityRange, 80.0f, 1200.0f);
		if (_lobbingGrenadeBounces < 1) {
			_lobbingGrenadeBounces = 1;
		}
		if (_lobbingGrenadeBounces > 6) {
			_lobbingGrenadeBounces = 6;
		}
		_lobbingGrenadeRestitution = std::clamp(_lobbingGrenadeRestitution, 0.25f, 0.90f);
		_lobbingGrenadeInstabilityGain = std::clamp(_lobbingGrenadeInstabilityGain, 0.0f, 0.40f);
		_lobbingGrenadeRuptureInstability = std::clamp(_lobbingGrenadeRuptureInstability, 0.55f, 0.98f);
		_lobbingGrenadeWaterDamp = std::clamp(_lobbingGrenadeWaterDamp, 0.40f, 1.00f);
		_lobbingGrenadeMetalAmp = std::clamp(_lobbingGrenadeMetalAmp, 1.00f, 1.60f);
		_lobbingGrenadeCorpseAmp = std::clamp(_lobbingGrenadeCorpseAmp, 0.00f, 0.20f);
		if (_lobbingGrenadeMaxLive < 1) {
			_lobbingGrenadeMaxLive = 1;
		}
		_lobbingGrenadeLinks = std::clamp(_lobbingGrenadeLinks, 3u, 12u);
		if (_lobbingGrenadeMinLinksHold < 1) {
			_lobbingGrenadeMinLinksHold = 1;
		}
		if (_lobbingGrenadeMinLinksHold >= _lobbingGrenadeLinks) {
			_lobbingGrenadeMinLinksHold = _lobbingGrenadeLinks - 1;
		}
		_lobbingGrenadeLinkHitCooldown = std::clamp(
			_lobbingGrenadeLinkHitCooldown, 0.08f, 0.60f);

		_gravityMatrixEnabled = ini.GetBool("GravityMatrix", "bEnabled", _gravityMatrixEnabled);
		_gravityMatrixRiskMode = ini.GetBool("GravityMatrix", "bRiskMode", _gravityMatrixRiskMode);
		_gravityMatrixHurtsCaster = ini.GetBool(
			"GravityMatrix", "bHurtsCaster", _gravityMatrixHurtsCaster);
		_gravityMatrixMode = ini.GetString("GravityMatrix", "sMode", _gravityMatrixMode);
		_gravityMatrixPattern = ini.GetString("GravityMatrix", "sPattern", _gravityMatrixPattern);
		_gravityMatrixRadius = ini.GetFloat("GravityMatrix", "fFieldRadius", _gravityMatrixRadius);
		_gravityMatrixStrength = ini.GetFloat(
			"GravityMatrix", "fGravityStrength", _gravityMatrixStrength);
		_gravityMatrixDuration = ini.GetFloat("GravityMatrix", "fDuration", _gravityMatrixDuration);
		_gravityMatrixEnergyCostMul = ini.GetFloat(
			"GravityMatrix", "fEnergyCostMul", _gravityMatrixEnergyCostMul);
		_gravityMatrixInstabilityGain = ini.GetFloat(
			"GravityMatrix", "fInstabilityGain", _gravityMatrixInstabilityGain);
		_gravityMatrixOverloadThreshold = ini.GetFloat(
			"GravityMatrix", "fOverloadThreshold", _gravityMatrixOverloadThreshold);
		_gravityMatrixMassRef = ini.GetFloat("GravityMatrix", "fMassRef", _gravityMatrixMassRef);
		_gravityMatrixMaxLive = static_cast<std::size_t>(
			ini.GetUInt("GravityMatrix", "uMaxLiveFields", static_cast<std::uint64_t>(_gravityMatrixMaxLive)));
		_gravityMatrixConditions = ini.GetString(
			"GravityMatrix", "sTriggerCondition", _gravityMatrixConditions);
		_gravityMatrixRadius = std::clamp(_gravityMatrixRadius, 100.0f, 1200.0f);
		_gravityMatrixStrength = std::clamp(_gravityMatrixStrength, 50.0f, 2800.0f);
		_gravityMatrixDuration = std::clamp(_gravityMatrixDuration, 0.2f, 12.0f);
		_gravityMatrixEnergyCostMul = std::clamp(_gravityMatrixEnergyCostMul, 0.0f, 0.50f);
		_gravityMatrixInstabilityGain = std::clamp(_gravityMatrixInstabilityGain, 0.05f, 0.60f);
		_gravityMatrixOverloadThreshold = std::clamp(_gravityMatrixOverloadThreshold, 80.0f, 400.0f);
		_gravityMatrixMassRef = std::clamp(_gravityMatrixMassRef, 20.0f, 200.0f);
		if (_gravityMatrixMaxLive < 1) {
			_gravityMatrixMaxLive = 1;
		}

		_spirallyEnabled = ini.GetBool("Spirally", "bEnabled", _spirallyEnabled);
		_spirallyMode = ini.GetString("Spirally", "sMode", _spirallyMode);
		_spirallySpinRate = ini.GetFloat("Spirally", "fSpinRate", _spirallySpinRate);
		_spirallyRadius = ini.GetFloat("Spirally", "fSpiralRadius", _spirallyRadius);
		_spirallyForwardMul = ini.GetFloat("Spirally", "fForwardSpeedMul", _spirallyForwardMul);
		_spirallyEnergyPerMeter = ini.GetFloat("Spirally", "fEnergyPerMeter", _spirallyEnergyPerMeter);
		_spirallyEnergyCostMul = ini.GetFloat("Spirally", "fEnergyCostMul", _spirallyEnergyCostMul);
		_spirallyInstabilityGain = ini.GetFloat("Spirally", "fInstabilityGain", _spirallyInstabilityGain);
		_spirallyLifeAdd = ini.GetFloat("Spirally", "fLifeAdd", _spirallyLifeAdd);
		_spirallyLifeScale = ini.GetFloat("Spirally", "fLifeScale", _spirallyLifeScale);
		_spirallySpinRate = std::clamp(_spirallySpinRate, 0.5f, 8.0f);
		_spirallyRadius = std::clamp(_spirallyRadius, 7.0f, 210.0f);
		_spirallyForwardMul = std::clamp(_spirallyForwardMul, 0.60f, 1.40f);
		_spirallyEnergyPerMeter = std::clamp(_spirallyEnergyPerMeter, 1.0f, 40.0f);
		_spirallyEnergyCostMul = std::clamp(_spirallyEnergyCostMul, 0.0f, 0.25f);
		_spirallyInstabilityGain = std::clamp(_spirallyInstabilityGain, 0.0f, 0.40f);
		_spirallyLifeAdd = std::clamp(_spirallyLifeAdd, 0.0f, 3.0f);
		_spirallyLifeScale = std::clamp(_spirallyLifeScale, 1.0f, 2.0f);

		_twiningEnabled = ini.GetBool("Twining", "bEnabled", _twiningEnabled);
		_twiningMode = ini.GetString("Twining", "sMode", _twiningMode);
		_twiningRadius = ini.GetFloat("Twining", "fRadius", _twiningRadius);
		_twiningRate = ini.GetFloat("Twining", "fRate", _twiningRate);
		_twiningShare = ini.GetFloat("Twining", "fShare", _twiningShare);
		_twiningPhaseDeg = ini.GetFloat("Twining", "fPhaseDeg", _twiningPhaseDeg);
		_twiningResonance = ini.GetFloat("Twining", "fResonance", _twiningResonance);
		_twiningWidow = ini.GetFloat("Twining", "fWidow", _twiningWidow);
		_twiningInstabilityGain = ini.GetFloat(
			"Twining", "fInstabilityGain", _twiningInstabilityGain);
		_twiningRadius = std::clamp(_twiningRadius, 0.20f, 2.50f);
		_twiningRate = std::clamp(_twiningRate, 1.0f, 12.0f);
		_twiningShare = std::clamp(_twiningShare, 0.40f, 0.60f);
		_twiningPhaseDeg = std::clamp(_twiningPhaseDeg, 90.0f, 180.0f);
		_twiningResonance = std::clamp(_twiningResonance, 1.00f, 1.55f);
		_twiningWidow = std::clamp(_twiningWidow, 0.10f, 0.45f);
		_twiningInstabilityGain = std::clamp(_twiningInstabilityGain, 0.0f, 0.40f);

		_energyLeachEnabled = ini.GetBool("EnergyLeach", "bEnabled", _energyLeachEnabled);
		_energyLeachRiskMode = ini.GetBool("EnergyLeach", "bRiskMode", _energyLeachRiskMode);
		_energyLeachHurtsCaster = ini.GetBool(
			"EnergyLeach", "bHurtsCaster", _energyLeachHurtsCaster);
		_energyLeachHarvestKinetic = ini.GetFloat(
			"EnergyLeach", "fHarvestPercentKinetic", _energyLeachHarvestKinetic);
		_energyLeachHarvestArcane = ini.GetFloat(
			"EnergyLeach", "fHarvestPercentArcane", _energyLeachHarvestArcane);
		_energyLeachSlowRadius = ini.GetFloat("EnergyLeach", "fSlowRadius", _energyLeachSlowRadius);
		_energyLeachSlowStrength = ini.GetFloat(
			"EnergyLeach", "fSlowStrength", _energyLeachSlowStrength);
		_energyLeachFeedbackCap = ini.GetFloat(
			"EnergyLeach", "fFeedbackCap", _energyLeachFeedbackCap);
		_energyLeachDecayTime = ini.GetFloat("EnergyLeach", "fDecayTime", _energyLeachDecayTime);
		_energyLeachKineticToPE = ini.GetFloat(
			"EnergyLeach", "fKineticToPE", _energyLeachKineticToPE);
		_energyLeachMinSpeed = ini.GetFloat("EnergyLeach", "fMinImpactSpeed", _energyLeachMinSpeed);
		_energyLeachCooldown = ini.GetFloat("EnergyLeach", "fHarvestCooldown", _energyLeachCooldown);
		_energyLeachDiminish = ini.GetFloat("EnergyLeach", "fDiminish", _energyLeachDiminish);
		_energyLeachInstabilityGain = ini.GetFloat(
			"EnergyLeach", "fInstabilityGain", _energyLeachInstabilityGain);
		_energyLeachOxygenCost = ini.GetFloat(
			"EnergyLeach", "fOxygenCost", _energyLeachOxygenCost);
		_energyLeachMaxLive = static_cast<std::size_t>(
			ini.GetUInt("EnergyLeach", "uMaxLiveFields", static_cast<std::uint64_t>(_energyLeachMaxLive)));
		_energyLeachMaxHits = static_cast<std::uint32_t>(
			ini.GetUInt("EnergyLeach", "uMaxHitsPerCast", static_cast<std::uint64_t>(_energyLeachMaxHits)));
		_energyLeachHarvestKinetic = std::clamp(_energyLeachHarvestKinetic, 0.05f, 0.60f);
		_energyLeachHarvestArcane = std::clamp(_energyLeachHarvestArcane, 0.10f, 0.80f);
		_energyLeachSlowRadius = std::clamp(_energyLeachSlowRadius, 0.50f, 6.0f);
		_energyLeachSlowStrength = std::clamp(_energyLeachSlowStrength, 0.20f, 0.90f);
		_energyLeachFeedbackCap = std::clamp(_energyLeachFeedbackCap, 5.0f, 200.0f);
		_energyLeachDecayTime = std::clamp(_energyLeachDecayTime, 0.30f, 4.0f);
		_energyLeachKineticToPE = std::clamp(_energyLeachKineticToPE, 0.0000001f, 0.001f);
		_energyLeachMinSpeed = std::clamp(_energyLeachMinSpeed, 0.0f, 80.0f);
		_energyLeachCooldown = std::clamp(_energyLeachCooldown, 0.10f, 2.50f);
		_energyLeachDiminish = std::clamp(_energyLeachDiminish, 0.15f, 0.80f);
		_energyLeachInstabilityGain = std::clamp(_energyLeachInstabilityGain, 0.0f, 0.40f);
		_energyLeachOxygenCost = std::clamp(_energyLeachOxygenCost, 0.0f, 0.04f);
		if (_energyLeachMaxLive < 1) {
			_energyLeachMaxLive = 1;
		}
		if (_energyLeachMaxHits < 1) {
			_energyLeachMaxHits = 1;
		}

		_stormEnabled = ini.GetBool("Storm", "bEnabled", _stormEnabled);
		_stormRiskMode = ini.GetBool("Storm", "bRiskMode", _stormRiskMode);
		_stormHurtsCaster = ini.GetBool("Storm", "bHurtsCaster", _stormHurtsCaster);
		_stormRadius = ini.GetFloat("Storm", "fStormRadius", _stormRadius);
		_stormDuration = ini.GetFloat("Storm", "fStormDuration", _stormDuration);
		_stormPulseInterval = ini.GetFloat("Storm", "fPulseInterval", _stormPulseInterval);
		_stormPulseDamage = ini.GetFloat("Storm", "fPulseDamage", _stormPulseDamage);
		_stormStrikeCount = static_cast<std::uint32_t>(
			ini.GetUInt("Storm", "uStrikeCount", static_cast<std::uint64_t>(_stormStrikeCount)));
		_stormWindForce = ini.GetFloat("Storm", "fWindForce", _stormWindForce);
		_stormDebuffSlow = ini.GetFloat("Storm", "fDebuffSlow", _stormDebuffSlow);
		_stormDebuffDuration = ini.GetFloat("Storm", "fDebuffDuration", _stormDebuffDuration);
		_stormAetherCostMod = ini.GetFloat("Storm", "fAetherCostMod", _stormAetherCostMod);
		_stormInstabilityPerSecond = ini.GetFloat(
			"Storm", "fInstabilityPerSecond", _stormInstabilityPerSecond);
		_stormInstabilityGain = ini.GetFloat("Storm", "fInstabilityGain", _stormInstabilityGain);
		_stormChaosVariance = ini.GetFloat("Storm", "fChaosVariance", _stormChaosVariance);
		_stormHitCooldown = ini.GetFloat("Storm", "fHitCooldown", _stormHitCooldown);
		_stormEnergyCostMul = ini.GetFloat("Storm", "fEnergyCostMul", _stormEnergyCostMul);
		_stormMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Storm", "uMaxLive", static_cast<std::uint64_t>(_stormMaxLive)));
		_stormCastMode = ini.GetString("Storm", "sCastMode", _stormCastMode);
		_stormRadius = std::clamp(_stormRadius, 0.50f, 14.0f);
		_stormDuration = std::clamp(_stormDuration, 0.40f, 14.0f);
		_stormPulseInterval = std::clamp(_stormPulseInterval, 0.18f, 2.40f);
		_stormPulseDamage = std::clamp(_stormPulseDamage, 1.0f, 80.0f);
		_stormWindForce = std::clamp(_stormWindForce, 0.20f, 6.0f);
		_stormDebuffSlow = std::clamp(_stormDebuffSlow, 0.04f, 0.55f);
		_stormDebuffDuration = std::clamp(_stormDebuffDuration, 0.40f, 6.0f);
		_stormAetherCostMod = std::clamp(_stormAetherCostMod, 0.50f, 2.50f);
		_stormInstabilityPerSecond = std::clamp(_stormInstabilityPerSecond, 0.0f, 8.0f);
		_stormInstabilityGain = std::clamp(_stormInstabilityGain, 0.0f, 0.50f);
		_stormChaosVariance = std::clamp(_stormChaosVariance, 0.0f, 0.60f);
		_stormHitCooldown = std::clamp(_stormHitCooldown, 0.08f, 1.20f);
		_stormEnergyCostMul = std::clamp(_stormEnergyCostMul, 0.0f, 0.50f);
		if (_stormStrikeCount < 1) {
			_stormStrikeCount = 1;
		}
		if (_stormMaxLive < 1) {
			_stormMaxLive = 1;
		}

		_groundburstEnabled = ini.GetBool("Groundburst", "bEnabled", _groundburstEnabled);
		_groundburstRiskMode = ini.GetBool("Groundburst", "bRiskMode", _groundburstRiskMode);
		_groundburstHurtsCaster = ini.GetBool(
			"Groundburst", "bHurtsCaster", _groundburstHurtsCaster);
		_groundburstRadius = ini.GetFloat("Groundburst", "fRadius", _groundburstRadius);
		_groundburstDamageMul = ini.GetFloat("Groundburst", "fDamageMul", _groundburstDamageMul);
		_groundburstInstabilityGain = ini.GetFloat(
			"Groundburst", "fInstabilityGain", _groundburstInstabilityGain);
		_groundburstResidueSeconds = ini.GetFloat(
			"Groundburst", "fResidueSeconds", _groundburstResidueSeconds);
		_groundburstMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Groundburst", "uMaxLive", static_cast<std::uint64_t>(_groundburstMaxLive)));
		_groundburstFalloff = ini.GetString("Groundburst", "sFalloff", _groundburstFalloff);

		_ratSwarmEnabled = ini.GetBool("RatSwarm", "bEnabled", _ratSwarmEnabled);
		_ratSwarmHurtsCaster = ini.GetBool("RatSwarm", "bHurtsCaster", _ratSwarmHurtsCaster);
		_ratSwarmDeathBurst = ini.GetBool("RatSwarm", "bDeathBurst", _ratSwarmDeathBurst);
		_ratSwarmMass = ini.GetFloat("RatSwarm", "fMass", _ratSwarmMass);
		_ratSwarmSpeed = ini.GetFloat("RatSwarm", "fSpeed", _ratSwarmSpeed);
		_ratSwarmRadius = ini.GetFloat("RatSwarm", "fRadius", _ratSwarmRadius);
		_ratSwarmTurn = ini.GetFloat("RatSwarm", "fTurnRate", _ratSwarmTurn);
		_ratSwarmSeek = ini.GetFloat("RatSwarm", "fSeekRange", _ratSwarmSeek);
		_ratSwarmLife = ini.GetFloat("RatSwarm", "fLife", _ratSwarmLife);
		_ratSwarmBiteDamage = ini.GetFloat("RatSwarm", "fBiteDamage", _ratSwarmBiteDamage);
		_ratSwarmBiteCd = ini.GetFloat("RatSwarm", "fBiteCooldown", _ratSwarmBiteCd);
		_ratSwarmLaunchHeight = ini.GetFloat("RatSwarm", "fLaunchHeight", _ratSwarmLaunchHeight);
		_ratSwarmSeparation = ini.GetFloat("RatSwarm", "fSeparation", _ratSwarmSeparation);
		_ratSwarmConeSpread = ini.GetFloat("RatSwarm", "fConeSpread", _ratSwarmConeSpread);
		_ratSwarmStreamSpread = ini.GetFloat("RatSwarm", "fStreamSpread", _ratSwarmStreamSpread);
		_ratSwarmSpraySpread = ini.GetFloat("RatSwarm", "fSpraySpread", _ratSwarmSpraySpread);
		_ratSwarmConeCount = static_cast<std::uint32_t>(
			ini.GetUInt("RatSwarm", "uConeCount", _ratSwarmConeCount));
		_ratSwarmStreamCount = static_cast<std::uint32_t>(
			ini.GetUInt("RatSwarm", "uStreamCount", _ratSwarmStreamCount));
		_ratSwarmSprayCount = static_cast<std::uint32_t>(
			ini.GetUInt("RatSwarm", "uSprayCount", _ratSwarmSprayCount));
		_ratSwarmMaxLive = static_cast<std::size_t>(
			ini.GetUInt("RatSwarm", "uMaxLive", static_cast<std::uint64_t>(_ratSwarmMaxLive)));
		_ratSwarmCastMode = ini.GetString("RatSwarm", "sCastMode", _ratSwarmCastMode);
		if (_ratSwarmSpeed <= 0.0f) {
			_ratSwarmSpeed = 6.0f;
		}
		if (_ratSwarmRadius <= 0.0f) {
			_ratSwarmRadius = 0.15f;
		}
		if (_ratSwarmMaxLive < 1) {
			_ratSwarmMaxLive = 1;
		}
		if (_ratSwarmConeCount < 1) {
			_ratSwarmConeCount = 1;
		}
		if (_ratSwarmStreamCount < 1) {
			_ratSwarmStreamCount = 1;
		}
		if (_ratSwarmSprayCount < 1) {
			_ratSwarmSprayCount = 1;
		}
		for (char& c : _ratSwarmCastMode) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		_groundburstRadius = std::clamp(_groundburstRadius, 0.80f, 10.0f);
		_groundburstDamageMul = std::clamp(_groundburstDamageMul, 0.25f, 2.50f);
		_groundburstInstabilityGain = std::clamp(_groundburstInstabilityGain, 0.0f, 0.50f);
		_groundburstResidueSeconds = std::clamp(_groundburstResidueSeconds, 3.0f, 6.0f);
		if (_groundburstMaxLive < 1) {
			_groundburstMaxLive = 1;
		}

		_shadowphaseEnabled = ini.GetBool("Shadowphase", "bEnabled", _shadowphaseEnabled);
		_shadowphaseRiskMode = ini.GetBool("Shadowphase", "bRiskMode", _shadowphaseRiskMode);
		_shadowphaseHurtsCaster = ini.GetBool("Shadowphase", "bHurtsCaster", _shadowphaseHurtsCaster);
		_shadowphasePhaseInPulse = ini.GetBool("Shadowphase", "bPhaseInPulse", _shadowphasePhaseInPulse);
		_shadowphasePeriod = ini.GetFloat("Shadowphase", "fPhasePeriod", _shadowphasePeriod);
		_shadowphaseDuty = ini.GetFloat("Shadowphase", "fInDuty", _shadowphaseDuty);
		_shadowphaseJitter = ini.GetFloat("Shadowphase", "fPhaseJitter", _shadowphaseJitter);
		_shadowphaseFade = ini.GetFloat("Shadowphase", "fPhaseFade", _shadowphaseFade);
		_shadowphaseAetherCost = ini.GetFloat("Shadowphase", "fAetherCostMod", _shadowphaseAetherCost);
		_shadowphaseInstabilityPerSecond = ini.GetFloat(
			"Shadowphase", "fInstabilityPerSecond", _shadowphaseInstabilityPerSecond);
		_shadowphaseInstabilityGain = ini.GetFloat(
			"Shadowphase", "fInstabilityGain", _shadowphaseInstabilityGain);
		_shadowphaseOxygenCost = ini.GetFloat("Shadowphase", "fOxygenCost", _shadowphaseOxygenCost);
		_shadowphaseMaxOutDistance = ini.GetFloat(
			"Shadowphase", "fMaxOutDistance", _shadowphaseMaxOutDistance);
		_shadowphaseHitCooldown = ini.GetFloat("Shadowphase", "fHitCooldown", _shadowphaseHitCooldown);
		_shadowphaseArmorIgnore = ini.GetFloat("Shadowphase", "fArmorIgnore", _shadowphaseArmorIgnore);
		_shadowphaseRefund = ini.GetFloat("Shadowphase", "fRefundFraction", _shadowphaseRefund);
		_shadowphaseRiftSeed = ini.GetFloat("Shadowphase", "fRiftSeedChance", _shadowphaseRiftSeed);
		_shadowphaseMaxCount = static_cast<std::uint32_t>(
			ini.GetUInt("Shadowphase", "uMaxPhaseCount", _shadowphaseMaxCount));
		_shadowphaseMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Shadowphase", "uMaxLive", static_cast<std::uint64_t>(_shadowphaseMaxLive)));
		_shadowphaseWall = ini.GetString("Shadowphase", "sWallBehavior", _shadowphaseWall);
		_shadowphasePeriod = std::clamp(_shadowphasePeriod, 0.08f, 0.60f);
		_shadowphaseDuty = std::clamp(_shadowphaseDuty, 0.25f, 0.75f);
		_shadowphaseJitter = std::clamp(_shadowphaseJitter, 0.0f, 0.30f);
		_shadowphaseFade = std::clamp(_shadowphaseFade, 0.0f, 0.06f);
		_shadowphaseAetherCost = std::clamp(_shadowphaseAetherCost, 1.15f, 2.0f);
		_shadowphaseInstabilityPerSecond = std::clamp(_shadowphaseInstabilityPerSecond, 1.0f, 8.0f);
		_shadowphaseInstabilityGain = std::clamp(_shadowphaseInstabilityGain, 0.0f, 0.50f);
		_shadowphaseOxygenCost = std::clamp(_shadowphaseOxygenCost, 0.0f, 0.04f);
		_shadowphaseMaxOutDistance = std::clamp(_shadowphaseMaxOutDistance, 2.0f, 40.0f);
		_shadowphaseHitCooldown = std::clamp(_shadowphaseHitCooldown, 0.10f, 1.50f);
		_shadowphaseArmorIgnore = std::clamp(_shadowphaseArmorIgnore, 0.0f, 0.50f);
		_shadowphaseRefund = std::clamp(_shadowphaseRefund, 0.0f, 0.40f);
		_shadowphaseRiftSeed = std::clamp(_shadowphaseRiftSeed, 0.0f, 1.0f);
		_shadowphaseMaxCount = std::clamp(_shadowphaseMaxCount, 4u, 20u);
		if (_shadowphaseMaxLive < 1) {
			_shadowphaseMaxLive = 1;
		}

		_catchProjectileEnabled = ini.GetBool("CatchProjectile", "bEnabled", _catchProjectileEnabled);
		_catchProjectileRadius = ini.GetFloat("CatchProjectile", "fCatchRadius", _catchProjectileRadius);
		_catchProjectileMaxMass = ini.GetFloat("CatchProjectile", "fMaxCatchMass", _catchProjectileMaxMass);
		_catchProjectileMomentumLimit = ini.GetFloat(
			"CatchProjectile", "fMomentumLimit", _catchProjectileMomentumLimit);
		_catchProjectileConversion = ini.GetFloat(
			"CatchProjectile", "fConversionPercent", _catchProjectileConversion);
		_catchProjectileHoldDuration = ini.GetFloat(
			"CatchProjectile", "fHoldDuration", _catchProjectileHoldDuration);
		_catchProjectileOxygenCost = ini.GetFloat(
			"CatchProjectile", "fOxygenCost", _catchProjectileOxygenCost);
		_catchProjectileInstabilityGain = ini.GetFloat(
			"CatchProjectile", "fInstabilityGain", _catchProjectileInstabilityGain);
		_catchProjectileRelease = ini.GetString("CatchProjectile", "sRelease", _catchProjectileRelease);
		_catchProjectileOverload = ini.GetString(
			"CatchProjectile", "sOverload", _catchProjectileOverload);
		_catchProjectileMaxLive = static_cast<std::size_t>(
			ini.GetUInt("CatchProjectile", "uMaxLive", static_cast<std::uint64_t>(_catchProjectileMaxLive)));
		_catchProjectileMaxCaught = static_cast<std::uint32_t>(
			ini.GetUInt("CatchProjectile", "uMaxCaught", static_cast<std::uint64_t>(_catchProjectileMaxCaught)));
		_catchProjectileRadius = std::clamp(_catchProjectileRadius, 0.50f, 6.0f);
		_catchProjectileMaxMass = std::clamp(_catchProjectileMaxMass, 0.10f, 40.0f);
		_catchProjectileMomentumLimit = std::clamp(_catchProjectileMomentumLimit, 20.0f, 90000.0f);
		_catchProjectileConversion = std::clamp(_catchProjectileConversion, 0.10f, 0.70f);
		_catchProjectileHoldDuration = std::clamp(_catchProjectileHoldDuration, 0.20f, 5.0f);

		_reflectEnergyEnabled = ini.GetBool("ReflectEnergy", "bEnabled", _reflectEnergyEnabled);
		_reflectEnergyRadius = ini.GetFloat("ReflectEnergy", "fInterceptRadius", _reflectEnergyRadius);
		_reflectEnergyMaxMass = ini.GetFloat("ReflectEnergy", "fMaxMass", _reflectEnergyMaxMass);
		_reflectEnergyMomentumThreshold = ini.GetFloat(
			"ReflectEnergy", "fMomentumThreshold", _reflectEnergyMomentumThreshold);
		_reflectEnergyConversion = ini.GetFloat(
			"ReflectEnergy", "fConversionEfficiency", _reflectEnergyConversion);
		_reflectEnergyPotentialReturn = ini.GetFloat(
			"ReflectEnergy", "fPotentialEnergyReturn", _reflectEnergyPotentialReturn);
		_reflectEnergyDelay = ini.GetFloat("ReflectEnergy", "fReflectionDelay", _reflectEnergyDelay);
		_reflectEnergyOxygenCost = ini.GetFloat(
			"ReflectEnergy", "fOxygenCost", _reflectEnergyOxygenCost);
		_reflectEnergyInstabilityGain = ini.GetFloat(
			"ReflectEnergy", "fInstabilityGain", _reflectEnergyInstabilityGain);
		_reflectEnergyMode = ini.GetString("ReflectEnergy", "sMode", _reflectEnergyMode);
		_reflectEnergyVectorMode = ini.GetString(
			"ReflectEnergy", "sReflectionVectorMode", _reflectEnergyVectorMode);
		_reflectEnergyMaxLive = static_cast<std::size_t>(
			ini.GetUInt("ReflectEnergy", "uMaxLive", static_cast<std::uint64_t>(_reflectEnergyMaxLive)));
		_reflectEnergyMaxPending = static_cast<std::uint32_t>(
			ini.GetUInt(
				"ReflectEnergy", "uMaxPending", static_cast<std::uint64_t>(_reflectEnergyMaxPending)));
		_reflectEnergyRadius = std::clamp(_reflectEnergyRadius, 0.50f, 4.0f);
		_reflectEnergyMaxMass = std::clamp(_reflectEnergyMaxMass, 0.10f, 40.0f);
		_reflectEnergyMomentumThreshold =
			std::clamp(_reflectEnergyMomentumThreshold, 10.0f, 60000.0f);
		_reflectEnergyConversion = std::clamp(_reflectEnergyConversion, 0.20f, 0.70f);
		_reflectEnergyPotentialReturn = std::clamp(_reflectEnergyPotentialReturn, 0.0f, 120.0f);
		_reflectEnergyDelay = std::clamp(_reflectEnergyDelay, 0.0f, 0.15f);
		_reflectEnergyOxygenCost = std::clamp(_reflectEnergyOxygenCost, 0.0f, 0.04f);
		_reflectEnergyInstabilityGain = std::clamp(_reflectEnergyInstabilityGain, 0.0f, 0.40f);
		if (_reflectEnergyMaxLive < 1) {
			_reflectEnergyMaxLive = 1;
		}
		if (_reflectEnergyMaxPending < 1) {
			_reflectEnergyMaxPending = 1;
		}
		_catchProjectileOxygenCost = std::clamp(_catchProjectileOxygenCost, 0.0f, 0.04f);
		_catchProjectileInstabilityGain = std::clamp(_catchProjectileInstabilityGain, 0.0f, 0.40f);
		if (_catchProjectileMaxLive < 1) {
			_catchProjectileMaxLive = 1;
		}
		if (_catchProjectileMaxCaught < 1) {
			_catchProjectileMaxCaught = 1;
		}

		if (_seekingMaxHops > 8) {
			_seekingMaxHops = 8;
		}
		_seekingLeadTime = std::clamp(_seekingLeadTime, 0.0f, 0.60f);

		_novaEnabled = ini.GetBool("BlastNova", "bEnabled", _novaEnabled);
		_novaRadius = ini.GetFloat("BlastNova", "fRadius", _novaRadius);
		_novaStartRadius = ini.GetFloat("BlastNova", "fStartRadius", _novaStartRadius);
		_novaSpeed = ini.GetFloat("BlastNova", "fSpeed", _novaSpeed);
		_novaDamageScale = ini.GetFloat("BlastNova", "fDamageScale", _novaDamageScale);
		_novaMaxDamage = ini.GetFloat("BlastNova", "fMaxDamage", _novaMaxDamage);
		_novaImpulseForce = ini.GetFloat("BlastNova", "fImpulseForce", _novaImpulseForce);
		_novaFalloff = ini.GetString("BlastNova", "sFalloff", _novaFalloff);
		_novaShape = ini.GetString("BlastNova", "sShape", _novaShape);
		_novaConeAngle = ini.GetFloat("BlastNova", "fConeAngle", _novaConeAngle);
		_novaRingInner = ini.GetFloat("BlastNova", "fRingInner", _novaRingInner);
		_novaPulseRings = static_cast<std::uint32_t>(
			ini.GetUInt("BlastNova", "uPulseRings", static_cast<std::uint64_t>(_novaPulseRings)));
		_novaCascadeDecay = ini.GetFloat("BlastNova", "fCascadeDecay", _novaCascadeDecay);
		_novaMaxChain = static_cast<std::uint32_t>(
			ini.GetUInt("BlastNova", "uMaxChain", static_cast<std::uint64_t>(_novaMaxChain)));
		_novaFriendlyDamage = ini.GetFloat("BlastNova", "fFriendlyDamage", _novaFriendlyDamage);
		_novaFriendlyImpulse = ini.GetFloat("BlastNova", "fFriendlyImpulse", _novaFriendlyImpulse);
		_novaHurtsCaster = ini.GetBool("BlastNova", "bHurtsCaster", _novaHurtsCaster);
		_novaMaxLive = static_cast<std::size_t>(
			ini.GetUInt("BlastNova", "uMaxLive", static_cast<std::uint64_t>(_novaMaxLive)));
		_novaInstability = ini.GetFloat("BlastNova", "fInstability", _novaInstability);
		_novaRadius = std::clamp(_novaRadius, 210.0f, 1260.0f);
		_novaStartRadius = std::clamp(_novaStartRadius, 20.0f, 400.0f);
		_novaSpeed = std::clamp(_novaSpeed, 400.0f, 2400.0f);
		_novaDamageScale = std::clamp(_novaDamageScale, 0.40f, 1.20f);
		_novaMaxDamage = std::clamp(_novaMaxDamage, 40.0f, 800.0f);
		_novaImpulseForce = std::clamp(_novaImpulseForce, 200.0f, 1600.0f);
		_novaConeAngle = std::clamp(_novaConeAngle, 20.0f, 120.0f);
		_novaRingInner = std::clamp(_novaRingInner, 0.15f, 0.85f);
		if (_novaPulseRings < 1) {
			_novaPulseRings = 1;
		}
		if (_novaPulseRings > 6) {
			_novaPulseRings = 6;
		}
		_novaCascadeDecay = std::clamp(_novaCascadeDecay, 0.25f, 0.85f);
		if (_novaMaxChain < 1) {
			_novaMaxChain = 1;
		}
		if (_novaMaxChain > 4) {
			_novaMaxChain = 4;
		}
		_novaFriendlyDamage = std::clamp(_novaFriendlyDamage, 0.0f, 0.40f);
		_novaFriendlyImpulse = std::clamp(_novaFriendlyImpulse, 0.0f, 0.50f);
		if (_novaMaxLive < 1) {
			_novaMaxLive = 1;
		}
		_novaInstability = std::clamp(_novaInstability, 0.0f, 0.25f);

		_castersEnabled = ini.GetBool("Casters", "bEnabled", _castersEnabled);
		_casterKeyword = ini.GetString("Casters", "sCasterKeyword", _casterKeyword);
		_xenoKeyword = ini.GetString("Casters", "sXenoKeyword", _xenoKeyword);
		_defaultCasterTemplate = ini.GetString("Casters", "sDefaultTemplate", _defaultCasterTemplate);
		_defaultXenoTemplate = ini.GetString("Casters", "sDefaultXenoTemplate", _defaultXenoTemplate);
		_xenoInterval = ini.GetFloat("Casters", "fXenoInterval", _xenoInterval);
		_maxLiveCasters = static_cast<std::uint32_t>(
			ini.GetUInt("Casters", "uMaxLive", static_cast<std::uint64_t>(_maxLiveCasters)));
		_casterRegen = ini.GetFloat("Casters", "fNpcRegen", _casterRegen);
		_xenoInterval = std::clamp(_xenoInterval, 0.35f, 12.0f);
		if (_maxLiveCasters < 1) {
			_maxLiveCasters = 1;
		}
		_casterRegen = std::clamp(_casterRegen, 0.0f, 80.0f);
		if (const auto raw = ini.GetString("Casters", "sXenoKeywords", std::string{}); !raw.empty()) {
			_xenoKeywords.clear();
			std::size_t at = 0;
			while (at < raw.size()) {
				const auto comma = raw.find(',', at);
				auto       piece = raw.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
				while (!piece.empty() && std::isspace(static_cast<unsigned char>(piece.front())) != 0) {
					piece.erase(piece.begin());
				}
				while (!piece.empty() && std::isspace(static_cast<unsigned char>(piece.back())) != 0) {
					piece.pop_back();
				}
				if (!piece.empty()) {
					_xenoKeywords.push_back(std::move(piece));
				}
				if (comma == std::string::npos) {
					break;
				}
				at = comma + 1;
			}
		}
		_casterTemplates.clear();
		for (const auto& [key, value] : ini.GetSectionPairs("CasterTemplates")) {
			if (key.empty() || value.empty()) {
				continue;
			}
			if (key == "bEnabled" || key == "sDefaultTemplate") {
				continue;
			}
			std::string folded;
			folded.reserve(key.size());
			for (unsigned char c : key) {
				if (std::isspace(c) != 0) {
					continue;
				}
				folded.push_back(static_cast<char>(std::tolower(c)));
			}
			if (!folded.empty()) {
				_casterTemplates[folded] = value;
			}
		}

		// Flux creatures as casters. Only the magical species: wisps, spirits,
		// wraiths, elementals, the drake and the demon; golems, beasts and the
		// undead warriors stay ordinary companions. Each gets its own kit
		// (Templates/summon_<species>.json, one of its own Flux spells as the root).
		// Two keys per species, so both states cast:
		//   - the summon itself, by NPC EditorID (Arc_NPC_Flux<Species>);
		//   - a Xeno Master catch, by the species keyword Xeno Master puts on its
		//     slot actor (from the Flux bind file, claude-flux-intake's; read only).
		// An entry's "casterTemplate" in the bind file overrides the built-in
		// kit or adds a species; an INI [CasterTemplates] row for either key wins.
		{
			static constexpr std::pair<std::string_view, std::string_view> kFluxKits[] = {
				// Arc_NPC_FluxStormWisp is the Lightning Wisp since 2026-12-14; the
				// old storm wisp is the Lightning-Charged Dragonfly (summon only).
				{ "FireWisp", "flux_firewisp" }, { "StormWisp", "flux_lightningwisp" },
				{ "LightningChargedDragonfly", "flux_lightningdragonfly" },
				{ "ShadowWisp", "flux_shadowwisp" }, { "PrismaticWisp", "flux_prismaticwisp" },
				{ "ScoutWisp", "flux_scoutwisp" }, { "EliteScoutWisp", "flux_elitescoutwisp" },
				{ "SpiritGuide", "flux_spiritguide" }, { "EchoSpirit", "flux_echospirit" },
				{ "Familiar", "flux_familiar" }, { "FireElemental", "flux_fireelemental" },
				{ "EmberDrake", "flux_emberdrake" }, { "ShadowWraith", "flux_shadowwraith" },
				{ "DreamGuardian", "flux_dreamguardian" }, { "LesserDemon", "flux_lesserdemon" },
			};
			const auto fold = [](std::string_view a_key) {
				std::string out;
				for (unsigned char c : a_key) {
					if (std::isspace(c) == 0) {
						out.push_back(static_cast<char>(std::tolower(c)));
					}
				}
				return out;
			};
			const auto mapKey = [&](std::string_view a_key, const std::string& a_kit) {
				const auto folded = fold(a_key);
				if (!folded.empty() && !_casterTemplates.contains(folded)) {
					_casterTemplates[folded] = a_kit;
				}
			};

			// Built-in kits by NPC EditorID: summons cast without the bind file.
			for (const auto& [species, kit] : kFluxKits) {
				mapKey(std::string{ "Arc_NPC_Flux" } + std::string{ species }, std::string{ kit });
			}

			namespace fs = std::filesystem;
			const auto bind = fs::path(ini.Path()).parent_path() / "MadScience" / "Binds" / "FluxSummons_XenoMaster.json";
			std::ifstream in(bind);
			const auto    doc = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json{};
			const auto    xm = doc.is_object() ? doc.value("xenomaster", nlohmann::json{}) : nlohmann::json{};
			const auto    species = xm.is_object() ? xm.value("species", nlohmann::json::array()) : nlohmann::json::array();
			std::size_t   caught = 0;
			for (const auto& entry : species) {
				if (!entry.is_object()) {
					continue;
				}
				const auto keyword = entry.value("keyword", std::string{});
				const auto npc = entry.value("npc", std::string{});
				std::string kit = entry.value("casterTemplate", std::string{});
				if (kit.empty()) {
					for (const auto& [sp, k] : kFluxKits) {
						if (npc == std::string{ "Arc_NPC_Flux" } + std::string{ sp }) {
							kit = std::string{ k };
							break;
						}
					}
				}
				if (kit.empty() || keyword.empty()) {
					continue;  // not a caster species
				}
				if (std::ranges::find(_xenoKeywords, keyword) == _xenoKeywords.end()) {
					_xenoKeywords.push_back(keyword);
				}
				mapKey(keyword, kit);
				mapKey(npc, kit);
				++caught;
			}
			REX::INFO("[Config] Flux casters: {} species kits (summons by NPC), {} Xeno Master species keyword(s) from {}.",
				std::size(kFluxKits), caught, in ? "the bind file" : "nothing (no bind file)");
		}

		_nlEnabled = ini.GetBool("NonLethal", "bEnabled", _nlEnabled);
		_nlRequireFramework = ini.GetBool("NonLethal", "bRequireFramework", _nlRequireFramework);
		_nlRestrainStuns = ini.GetBool("NonLethal", "bRestrainStuns", _nlRestrainStuns);
		_nlZeroOverflow = ini.GetBool("NonLethal", "bZeroOverflow", _nlZeroOverflow);
		_nlEMScale = ini.GetFloat("NonLethal", "fEMScale", _nlEMScale);
		_nlKnockoutFloor = ini.GetFloat("NonLethal", "fKnockoutFloor", _nlKnockoutFloor);
		_nlEMScale = std::max(0.0f, _nlEMScale);
		_nlKnockoutFloor = std::max(0.0f, _nlKnockoutFloor);
		if (const auto raw = ini.GetString("NonLethal", "sStunSpells", std::string{}); !raw.empty()) {
			std::vector<std::string> parsed;
			std::size_t              at = 0;
			while (at <= raw.size()) {
				const auto comma = raw.find(',', at);
				auto       piece = raw.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
				piece = std::string(Trim(piece));
				if (!piece.empty()) {
					parsed.push_back(std::move(piece));
				}
				if (comma == std::string::npos) {
					break;
				}
				at = comma + 1;
			}
			if (!parsed.empty()) {
				_nlStunSpells = std::move(parsed);
			}
		}

		_radEnabled = ini.GetBool("Radiation", "bEnabled", _radEnabled);
		_radScale = ini.GetFloat("Radiation", "fScale", _radScale);
		if (_radScale < 0.0f) {
			_radScale = 0.0f;
		}

		if (_tkMaxLive < 1) {
			_tkMaxLive = 1;
		}
		_tkDuration = std::max(0.5f, _tkDuration);
		if (_tkTickInterval < 0.05f) {
			_tkTickInterval = 0.30f;
		}
		_tkEssence = std::max(0.0f, _tkEssence);
		_tkMaxHeld = std::clamp(_tkMaxHeld, 1u, 12u);
		_tkStiffness = std::clamp(_tkStiffness, 0.05f, 4.0f);
		_tkMassToPotential = std::max(0.0f, _tkMassToPotential);

		_wardEnabled = ini.GetBool("Ward", "bEnabled", _wardEnabled);
		_wardWindow = ini.GetFloat("Ward", "fWindow", _wardWindow);
		_wardWindowMin = ini.GetFloat("Ward", "fWindowMin", _wardWindowMin);
		_wardWindowMax = ini.GetFloat("Ward", "fWindowMax", _wardWindowMax);
		_wardAbsorb = ini.GetFloat("Ward", "fAbsorb", _wardAbsorb);
		_wardMagnitudeRef = ini.GetFloat("Ward", "fMagnitudeRef", _wardMagnitudeRef);
		_wardRedirect = ini.GetFloat("Ward", "fRedirect", _wardRedirect);
		_wardMaxReturn = ini.GetFloat("Ward", "fMaxReturn", _wardMaxReturn);
		_wardShovePerDamage = ini.GetFloat("Ward", "fShovePerDamage", _wardShovePerDamage);
		_wardReturnRange = ini.GetFloat("Ward", "fReturnRange", _wardReturnRange);
		_wardPayloadCooldown = ini.GetFloat("Ward", "fPayloadCooldown", _wardPayloadCooldown);
		_wardHoldOnSights = ini.GetBool("Ward", "bHoldOnIronSights", _wardHoldOnSights);
		_wardHoldEssence = ini.GetFloat("Ward", "fHoldEssencePerSecond", _wardHoldEssence);
		_wardShader = ini.GetString("Ward", "sShader", _wardShader);

		if (_wardWindowMin <= 0.05f) {
			_wardWindowMin = 0.35f;
		}
		if (_wardWindowMax < _wardWindowMin) {
			_wardWindowMax = _wardWindowMin;
		}
		_wardWindow = std::clamp(_wardWindow, _wardWindowMin, _wardWindowMax);
		if (_wardAbsorb <= 0.0f) {
			_wardAbsorb = 120.0f;
		}
		_wardRedirect = std::clamp(_wardRedirect, 0.0f, 1.0f);
		if (_wardPayloadCooldown < 0.05f) {
			_wardPayloadCooldown = 0.25f;
		}

		_cloakEnabled = ini.GetBool("Cloak", "bEnabled", _cloakEnabled);
		_cloakRadius = ini.GetFloat("Cloak", "fRadius", _cloakRadius);
		_cloakDuration = ini.GetFloat("Cloak", "fDuration", _cloakDuration);
		_cloakTickInterval = ini.GetFloat("Cloak", "fTickInterval", _cloakTickInterval);
		_cloakPower = ini.GetFloat("Cloak", "fPower", _cloakPower);
		_cloakEnergyToDamage = ini.GetFloat("Cloak", "fEnergyToDamage", _cloakEnergyToDamage);
		_cloakMaxDamage = ini.GetFloat("Cloak", "fMaxDamage", _cloakMaxDamage);
		_cloakEssence = ini.GetFloat("Cloak", "fEssencePerSecond", _cloakEssence);
		_cloakHoldOnSights = ini.GetBool("Cloak", "bHoldOnIronSights", _cloakHoldOnSights);
		_cloakHoldEssence = ini.GetFloat("Cloak", "fHoldEssencePerSecond", _cloakHoldEssence);
		if (_cloakRadius <= 0.0f) {
			_cloakRadius = 280.0f;
		}
		if (_cloakDuration <= 0.0f) {
			_cloakDuration = 8.0f;
		}
		if (_cloakTickInterval < 0.05f) {
			_cloakTickInterval = 0.35f;
		}
		if (_cloakPower < 0.0f) {
			_cloakPower = 0.0f;
		}
		if (_cloakEnergyToDamage < 0.0f) {
			_cloakEnergyToDamage = 0.0f;
		}
		if (_cloakMaxDamage < 0.0f) {
			_cloakMaxDamage = 0.0f;
		}
		if (_cloakEssence < 0.0f) {
			_cloakEssence = 0.0f;
		}
		if (_cloakHoldEssence < 0.0f) {
			_cloakHoldEssence = 0.0f;
		}

		_boostEnabled = ini.GetBool("Boost", "bEnabled", _boostEnabled);
		_boostDuration = ini.GetFloat("Boost", "fDuration", _boostDuration);
		_boostThrust = ini.GetFloat("Boost", "fThrust", _boostThrust);
		_boostDashRange = ini.GetFloat("Boost", "fDashRange", _boostDashRange);
		_boostWakeRadius = ini.GetFloat("Boost", "fWakeRadius", _boostWakeRadius);
		_boostBeamRange = ini.GetFloat("Boost", "fBeamRange", _boostBeamRange);
		_boostBeamRadius = ini.GetFloat("Boost", "fBeamRadius", _boostBeamRadius);
		_boostTickInterval = ini.GetFloat("Boost", "fTickInterval", _boostTickInterval);
		_boostPower = ini.GetFloat("Boost", "fPower", _boostPower);
		_boostEnergyToDamage = ini.GetFloat("Boost", "fEnergyToDamage", _boostEnergyToDamage);
		_boostMaxDamage = ini.GetFloat("Boost", "fMaxDamage", _boostMaxDamage);
		_boostEssence = ini.GetFloat("Boost", "fEssencePerSecond", _boostEssence);
		_boostHoldOnSights = ini.GetBool("Boost", "bHoldOnIronSights", _boostHoldOnSights);
		_boostHoldEssence = ini.GetFloat("Boost", "fHoldEssencePerSecond", _boostHoldEssence);
		_boostFuelPerSecond = ini.GetFloat("Boost", "fFuelPerSecond", _boostFuelPerSecond);
		_boostHighGDamp = ini.GetFloat("Boost", "fHighGravityDampeningMult", _boostHighGDamp);
		_boostLowGDamp = ini.GetFloat("Boost", "fLowGravityDampeningMult", _boostLowGDamp);
		_boostSlamHeight = ini.GetFloat("Boost", "fSlamHeight", _boostSlamHeight);
		_boostSlamRadius = ini.GetFloat("Boost", "fSlamRadius", _boostSlamRadius);
		if (_boostDuration <= 0.0f) {
			_boostDuration = 1.4f;
		}
		if (_boostThrust < 1.0f) {
			_boostThrust = 1400.0f;
		}
		if (_boostDashRange <= 0.0f) {
			_boostDashRange = 720.0f;
		}
		if (_boostWakeRadius <= 0.0f) {
			_boostWakeRadius = 180.0f;
		}
		if (_boostBeamRange <= 0.0f) {
			_boostBeamRange = 900.0f;
		}
		if (_boostBeamRadius <= 0.0f) {
			_boostBeamRadius = 80.0f;
		}
		if (_boostTickInterval < 0.05f) {
			_boostTickInterval = 0.28f;
		}
		if (_boostPower < 0.0f) {
			_boostPower = 0.0f;
		}
		if (_boostEnergyToDamage < 0.0f) {
			_boostEnergyToDamage = 0.0f;
		}
		if (_boostMaxDamage < 0.0f) {
			_boostMaxDamage = 0.0f;
		}
		if (_boostEssence < 0.0f) {
			_boostEssence = 0.0f;
		}
		if (_boostHoldEssence < 0.0f) {
			_boostHoldEssence = 0.0f;
		}
		if (_boostFuelPerSecond < 0.0f) {
			_boostFuelPerSecond = 0.0f;
		}
		_boostHighGDamp = std::clamp(_boostHighGDamp, 0.2f, 1.5f);
		_boostLowGDamp = std::clamp(_boostLowGDamp, 0.2f, 1.5f);
		if (_boostSlamHeight < 0.0f) {
			_boostSlamHeight = 0.0f;
		}
		if (_boostSlamRadius < 0.0f) {
			_boostSlamRadius = 0.0f;
		}

		_floraEnabled = ini.GetBool("Flora", "bEnabled", _floraEnabled);
		_floraFieldRadius = ini.GetFloat("Flora", "fFieldRadius", _floraFieldRadius);
		_floraFieldDuration = ini.GetFloat("Flora", "fFieldDuration", _floraFieldDuration);
		_floraTickInterval = ini.GetFloat("Flora", "fTickInterval", _floraTickInterval);
		_floraBeamRange = ini.GetFloat("Flora", "fBeamRange", _floraBeamRange);
		_floraBeamRadius = ini.GetFloat("Flora", "fBeamRadius", _floraBeamRadius);
		_floraBeamDuration = ini.GetFloat("Flora", "fBeamDuration", _floraBeamDuration);
		_floraBeamMinDuration = ini.GetFloat("Flora", "fBeamMinDuration", _floraBeamMinDuration);
		_floraHoldToChannel = ini.GetBool("Flora", "bHoldToChannel", _floraHoldToChannel);
		_floraCooldown = ini.GetFloat("Flora", "fFloraCooldown", _floraCooldown);
		_floraMaxPerTick = static_cast<std::uint32_t>(
			ini.GetUInt("Flora", "uMaxPerTick", _floraMaxPerTick));
		_floraMaxZones = static_cast<std::size_t>(
			ini.GetUInt("Flora", "uMaxZones", static_cast<std::uint32_t>(_floraMaxZones)));
		_floraAbundanceWeight = ini.GetFloat("Flora", "fAbundanceWeight", _floraAbundanceWeight);
		_floraResourceSpeedRef = ini.GetFloat("Flora", "fResourceSpeedRef", _floraResourceSpeedRef);
		if (_floraFieldRadius <= 0.0f) {
			_floraFieldRadius = 420.0f;
		}
		if (_floraFieldDuration <= 0.0f) {
			_floraFieldDuration = 10.0f;
		}
		if (_floraTickInterval < 0.05f) {
			_floraTickInterval = 0.45f;
		}
		if (_floraBeamRange <= 0.0f) {
			_floraBeamRange = 900.0f;
		}
		if (_floraBeamRadius <= 0.0f) {
			_floraBeamRadius = 90.0f;
		}
		if (_floraBeamDuration <= 0.0f) {
			_floraBeamDuration = 6.0f;
		}
		if (_floraBeamMinDuration < 0.05f) {
			_floraBeamMinDuration = 0.35f;
		}
		if (_floraCooldown < 0.05f) {
			_floraCooldown = 2.5f;
		}
		if (_floraMaxPerTick < 1) {
			_floraMaxPerTick = 1;
		}
		if (_floraMaxZones < 1) {
			_floraMaxZones = 1;
		}
		if (_floraAbundanceWeight < 0.0f) {
			_floraAbundanceWeight = 0.0f;
		}
		if (_floraResourceSpeedRef < 1.0f) {
			_floraResourceSpeedRef = 100.0f;
		}

		_slowTimeEnabled = ini.GetBool("SlowTime", "bEnabled", _slowTimeEnabled);
		_slowTimeRadius = ini.GetFloat("SlowTime", "fRadius", _slowTimeRadius);
		_slowTimeDuration = ini.GetFloat("SlowTime", "fDuration", _slowTimeDuration);
		_slowTimeTickInterval = ini.GetFloat("SlowTime", "fTickInterval", _slowTimeTickInterval);
		_slowTimeScale = ini.GetFloat("SlowTime", "fTimeScale", _slowTimeScale);
		_slowTimeMinScale = ini.GetFloat("SlowTime", "fMinScale", _slowTimeMinScale);
		_slowTimePower = ini.GetFloat("SlowTime", "fPower", _slowTimePower);
		_slowTimeEssence = ini.GetFloat("SlowTime", "fEssencePerSecond", _slowTimeEssence);
		_slowTimeHoldOnSights = ini.GetBool("SlowTime", "bHoldOnIronSights", _slowTimeHoldOnSights);
		_slowTimeHoldEssence = ini.GetFloat("SlowTime", "fHoldEssencePerSecond", _slowTimeHoldEssence);
		if (_slowTimeRadius <= 0.0f) {
			_slowTimeRadius = 320.0f;
		}
		if (_slowTimeDuration <= 0.0f) {
			_slowTimeDuration = 8.0f;
		}
		if (_slowTimeTickInterval < 0.05f) {
			_slowTimeTickInterval = 0.35f;
		}
		_slowTimeScale = std::clamp(_slowTimeScale, 0.05f, 1.0f);
		_slowTimeMinScale = std::clamp(_slowTimeMinScale, 0.02f, _slowTimeScale);
		if (_slowTimePower < 0.0f) {
			_slowTimePower = 0.0f;
		}
		if (_slowTimeEssence < 0.0f) {
			_slowTimeEssence = 0.0f;
		}
		if (_slowTimeHoldEssence < 0.0f) {
			_slowTimeHoldEssence = 0.0f;
		}

		_loadoutSlots = static_cast<std::uint32_t>(ini.GetUInt("Favorites", "uSlots", _loadoutSlots));
		_loadoutSlots = std::clamp(_loadoutSlots, 2u, 8u);

		// Combat taps that dump a saved grid are an exploit: 1-8 / F-keys
		// would swap a packed fuse pair in one press. Apply from the OSF
		// list or a JSON file only. INI flags are ignored so an old config
		// cannot turn the binds back on.
		if (ini.GetBool("Favorites", "bEnabled", false) ||
		    ini.GetBool("TemplateHotkeys", "bEnabled", false)) {
			REX::INFO(
				"[Config] loadout hotkeys are ignored; apply a template from the list or a file.");
		}
		_favoriteHotkeys = false;
		_stealFavoriteKeys = false;
		_templateHotkeysEnabled = false;
		_templateHotkeysSteal = false;
		_templateHotkeysRequireEquipped = ini.GetBool(
			"TemplateHotkeys",
			"bRequireEquipped",
			_templateHotkeysRequireEquipped);
		for (std::size_t i = 0; i < kTemplateHotkeySlots; ++i) {
			const auto n = std::to_string(i + 1);
			_templateHotkeyCodes[i] = static_cast<std::uint32_t>(
				ini.GetUInt("TemplateHotkeys", "uKey" + n, _templateHotkeyCodes[i]));
			_templateHotkeyIds[i] = ini.GetString(
				"TemplateHotkeys",
				"sId" + n,
				_templateHotkeyIds[i]);
			_templateHotkeyPersonal[i] = ini.GetBool(
				"TemplateHotkeys",
				"bPersonal" + n,
				_templateHotkeyPersonal[i]);
		}

		_autoLoadEnabled = ini.GetBool("AutoLoad", "bEnabled", _autoLoadEnabled);
		_autoLoadOnZone = ini.GetBool("AutoLoad", "bOnZone", _autoLoadOnZone);
		_autoLoadOnSuit = ini.GetBool("AutoLoad", "bOnSuit", _autoLoadOnSuit);
		_autoLoadOnSchool = ini.GetBool("AutoLoad", "bOnSchoolAffinity", _autoLoadOnSchool);
		_autoLoadRequireEquipped = ini.GetBool("AutoLoad", "bRequireEquipped", _autoLoadRequireEquipped);
		_autoLoadCooldown = ini.GetFloat("AutoLoad", "fCooldown", _autoLoadCooldown);
		if (_autoLoadCooldown < 0.5f) {
			_autoLoadCooldown = 0.5f;
		}

		_motionNative = ini.GetBool("Motion", "bNative", _motionNative);
		_motionAffectsPlayer = ini.GetBool("Motion", "bAffectsPlayer", _motionAffectsPlayer);
		_motionDrag = ini.GetFloat("Motion", "fDrag", _motionDrag);
		_motionGravity = ini.GetFloat("Motion", "fGravity", _motionGravity);
		_motionMaxSeconds = ini.GetFloat("Motion", "fMaxSeconds", _motionMaxSeconds);
		_motionMinSpeed = ini.GetFloat("Motion", "fMinSpeed", _motionMinSpeed);
		_motionMaxSpeed = ini.GetFloat("Motion", "fMaxSpeed", _motionMaxSpeed);
		_motionMaxStep = ini.GetFloat("Motion", "fMaxStep", _motionMaxStep);
		_motionStopTolerance = ini.GetFloat("Motion", "fStopTolerance", _motionStopTolerance);
		_motionStopFraction = ini.GetFloat("Motion", "fStopFraction", _motionStopFraction);
		_motionShoveSpeed = ini.GetFloat("Motion", "fShoveSpeed", _motionShoveSpeed);
		_motionMaxBodies = static_cast<std::size_t>(
			ini.GetUInt("Motion", "uMaxBodies", static_cast<std::uint64_t>(_motionMaxBodies)));
		_motionDrag = std::max(0.0f, _motionDrag);
		_motionGravity = std::max(0.0f, _motionGravity);
		_motionMaxSeconds = std::clamp(_motionMaxSeconds, 0.1f, 30.0f);
		// A zero floor would carry a body until the window ran out, sliding it
		// along the ground for the remainder; a zero cap would carry nothing.
		_motionMinSpeed = std::max(1.0f, _motionMinSpeed);
		_motionMaxSpeed = std::max(_motionMinSpeed, _motionMaxSpeed);
		_motionMaxStep = std::max(1.0f, _motionMaxStep);
		_motionStopTolerance = std::max(1.0f, _motionStopTolerance);
		_motionStopFraction = std::clamp(_motionStopFraction, 0.05f, 1.0f);
		_motionShoveSpeed = std::max(0.0f, _motionShoveSpeed);
		_motionMaxBodies = std::clamp<std::size_t>(_motionMaxBodies, 1, 256);

		_planetEnabled = ini.GetBool("Planet", "bEnabled", _planetEnabled);
		_planetGravityRef = ini.GetFloat("Planet", "fGravityRef", _planetGravityRef);
		_planetPressureRef = ini.GetFloat("Planet", "fPressureRef", _planetPressureRef);
		_planetTempRef = ini.GetFloat("Planet", "fTempRef", _planetTempRef);
		_planetScaleMin = ini.GetFloat("Planet", "fScaleMin", _planetScaleMin);
		_planetScaleMax = ini.GetFloat("Planet", "fScaleMax", _planetScaleMax);
		_planetWellWeight = ini.GetFloat("Planet", "fWellGravityWeight", _planetWellWeight);
		_planetBlastVacuum = ini.GetFloat("Planet", "fBlastVacuum", _planetBlastVacuum);
		_planetBlastHigh = ini.GetFloat("Planet", "fBlastHigh", _planetBlastHigh);
		_planetBeamVacuum = ini.GetFloat("Planet", "fBeamVacuum", _planetBeamVacuum);
		_planetBeamHigh = ini.GetFloat("Planet", "fBeamHigh", _planetBeamHigh);
		_planetDragVacuum = ini.GetFloat("Planet", "fDragVacuum", _planetDragVacuum);
		_planetDragHigh = ini.GetFloat("Planet", "fDragHigh", _planetDragHigh);
		_planetHeatO2 = ini.GetFloat("Planet", "fHeatO2", _planetHeatO2);
		_planetHeatHot = ini.GetFloat("Planet", "fHeatHot", _planetHeatHot);
		_planetHeatCold = ini.GetFloat("Planet", "fHeatCold", _planetHeatCold);
		_planetHeatVacuum = ini.GetFloat("Planet", "fHeatVacuum", _planetHeatVacuum);
		_planetFrostCold = ini.GetFloat("Planet", "fFrostCold", _planetFrostCold);
		_planetFrostHot = ini.GetFloat("Planet", "fFrostHot", _planetFrostHot);
		_planetShockVacuum = ini.GetFloat("Planet", "fShockVacuum", _planetShockVacuum);
		_planetShockThick = ini.GetFloat("Planet", "fShockThick", _planetShockThick);
		_planetTempHotC = ini.GetFloat("Planet", "fTempHotC", _planetTempHotC);
		_planetTempColdC = ini.GetFloat("Planet", "fTempColdC", _planetTempColdC);
		_planetGravityRef = std::max(0.01f, _planetGravityRef);
		_planetPressureRef = std::max(0.01f, _planetPressureRef);
		if (_planetScaleMin > _planetScaleMax) {
			std::swap(_planetScaleMin, _planetScaleMax);
		}
		_planetScaleMin = std::clamp(_planetScaleMin, 0.2f, 1.0f);
		_planetScaleMax = std::clamp(_planetScaleMax, 1.0f, 3.0f);
		_planetWellWeight = std::clamp(_planetWellWeight, 0.0f, 1.0f);

		_recordsEnabled = ini.GetBool("Records", "bEnabled", _recordsEnabled);
		_recordsPrefix = ini.GetString("Records", "sPrefix", _recordsPrefix);
		if (_recordsPrefix.empty()) {
			// An empty prefix would let a tuning entry name any record in the
			// load order, so it is refused rather than honoured.
			REX::WARN("[Config] [Records] sPrefix is empty; record tuning disabled.");
			_recordsEnabled = false;
		}

		_liveProjectileEnabled = ini.GetBool("LiveProjectile", "bEnabled", _liveProjectileEnabled);

		_ricochetEnabled = ini.GetBool("Ricochet", "bEnabled", _ricochetEnabled);
		_ricochetBounces = static_cast<std::uint32_t>(
			ini.GetUInt("Ricochet", "uBounces", _ricochetBounces));
		_ricochetRestitution = ini.GetFloat("Ricochet", "fRestitution", _ricochetRestitution);
		_ricochetRestitution = std::clamp(_ricochetRestitution, 0.05f, 1.0f);

		_chamberEnabled = ini.GetBool("Chamber", "bEnabled", _chamberEnabled);
		_chamberBoreRadius = ini.GetFloat("Chamber", "fBoreRadius", _chamberBoreRadius);
		_chamberGrowDistance = ini.GetFloat("Chamber", "fGrowDistance", _chamberGrowDistance);
		_chamberMinScale = ini.GetFloat("Chamber", "fMinScale", _chamberMinScale);
		_chamberWallClearance = ini.GetFloat("Chamber", "fWallClearance", _chamberWallClearance);
		_chamberGap = ini.GetFloat("Chamber", "fGap", _chamberGap);
		_chamberWideThreshold = ini.GetFloat("Chamber", "fWideThreshold", _chamberWideThreshold);
		_chamberProxyRadius = ini.GetFloat("Chamber", "fProxyRadius", _chamberProxyRadius);
		_chamberBoreRadius = std::max(8.0f, _chamberBoreRadius);
		_chamberGrowDistance = std::max(40.0f, _chamberGrowDistance);
		_chamberMinScale = std::clamp(_chamberMinScale, 0.05f, 1.0f);
		_chamberWallClearance = std::max(1.0f, _chamberWallClearance);
		_chamberGap = std::max(1.0f, _chamberGap);
		_chamberWideThreshold = std::max(1.0f, _chamberWideThreshold);
		_chamberProxyRadius = std::max(8.0f, _chamberProxyRadius);

		_constructEnabled = ini.GetBool("Construct", "bEnabled", _constructEnabled);
		_constructSwapReleases = ini.GetBool("Construct", "bSwapReleases", _constructSwapReleases);
		_constructDurPerEssence = ini.GetFloat("Construct", "fDurabilityPerEssence", _constructDurPerEssence);
		_constructDurPerMass = ini.GetFloat("Construct", "fDurabilityPerMass", _constructDurPerMass);
		_constructTriggerStress = ini.GetFloat("Construct", "fTriggerStress", _constructTriggerStress);
		_constructTensionStress = ini.GetFloat("Construct", "fTensionStress", _constructTensionStress);
		_constructArcaneToDamage = ini.GetFloat("Construct", "fArcaneToDamage", _constructArcaneToDamage);
		_constructPotentialToDamage = ini.GetFloat("Construct", "fPotentialToDamage", _constructPotentialToDamage);
		_constructSetDamageShare = std::max(0.0f, ini.GetFloat("Construct", "fSetDamageShare", _constructSetDamageShare));
		_constructMinBlast = ini.GetFloat("Construct", "fMinBlast", _constructMinBlast);
		_constructBlastRadius = ini.GetFloat("Construct", "fBlastRadius", _constructBlastRadius);
		_constructRadiusPerDamage = ini.GetFloat("Construct", "fRadiusPerDamage", _constructRadiusPerDamage);
		_constructBlastRadiusMax = ini.GetFloat("Construct", "fBlastRadiusMax", _constructBlastRadiusMax);
		_constructShovePerDamage = ini.GetFloat("Construct", "fShovePerDamage", _constructShovePerDamage);
		_constructHurtsCaster = ini.GetBool("Construct", "bHurtsCaster", _constructHurtsCaster);
		_constructArcaneCap = ini.GetFloat("Construct", "fArcaneCap", _constructArcaneCap);
		_constructPotentialCap = ini.GetFloat("Construct", "fPotentialCap", _constructPotentialCap);
		_constructObject = ini.GetString("Construct", "sObject", _constructObject);
		_constructAdoptWorld = ini.GetBool("Construct", "bAdoptWorld", _constructAdoptWorld);
		_constructAdoptRange = ini.GetFloat("Construct", "fAdoptRange", _constructAdoptRange);
		_constructAdoptMinRadius = ini.GetFloat("Construct", "fAdoptMinRadius", _constructAdoptMinRadius);
		_constructAdoptMaxRadius = ini.GetFloat("Construct", "fAdoptMaxRadius", _constructAdoptMaxRadius);
		_constructAdoptPreferDest = ini.GetBool("Construct", "bAdoptPreferDest", _constructAdoptPreferDest);
		_constructAdoptRequireDest = ini.GetBool("Construct", "bAdoptRequireDest", _constructAdoptRequireDest);
		_constructAdoptShader = ini.GetString("Construct", "sAdoptShader", _constructAdoptShader);
		if (_constructAdoptRange < 0.0f) {
			_constructAdoptRange = 0.0f;
		}
		if (_constructAdoptMinRadius < 0.0f) {
			_constructAdoptMinRadius = 0.0f;
		}
		if (_constructAdoptMaxRadius < _constructAdoptMinRadius) {
			_constructAdoptMaxRadius = _constructAdoptMinRadius;
		}
		if (_constructArcaneCap < 0.0f) {
			_constructArcaneCap = 0.0f;
		}
		if (_constructPotentialCap < 0.0f) {
			_constructPotentialCap = 0.0f;
		}
		if (_constructDurPerEssence < 0.0f) {
			_constructDurPerEssence = 0.0f;
		}
		if (_constructBlastRadius <= 0.0f) {
			_constructBlastRadius = 180.0f;
		}
		_constructBlastRadiusMax = std::max(_constructBlastRadiusMax, _constructBlastRadius);

		_partsEnabled = ini.GetBool("Parts", "bEnabled", _partsEnabled);
		_partsRefuseOverComplex = ini.GetBool("Parts", "bRefuseOverComplex", _partsRefuseOverComplex);
		_partsMaxCone = ini.GetFloat("Parts", "fMaxConeDegrees", _partsMaxCone);
		_partsMaxThroughput = ini.GetFloat("Parts", "fMaxThroughput", _partsMaxThroughput);
		_partsMaxCompiledMods = static_cast<std::uint32_t>(
			ini.GetUInt("Parts", "uMaxCompiledMods", _partsMaxCompiledMods));
		_partsMaxTransfer = ini.GetFloat("Parts", "fMaxTransfer", _partsMaxTransfer);
		_partsMaxHeatMult = ini.GetFloat("Parts", "fMaxHeatMult", _partsMaxHeatMult);
		_partsMinOxygen = ini.GetFloat("Parts", "fMinOxygenFactor", _partsMinOxygen);
		_partsMaxRecoil = ini.GetFloat("Parts", "fMaxRecoil", _partsMaxRecoil);
		_partsMaxProjectiles = static_cast<std::uint32_t>(
			ini.GetUInt("Parts", "uMaxProjectiles", _partsMaxProjectiles));
		_partsMaxLiveProjectiles = static_cast<std::uint32_t>(
			ini.GetUInt("Parts", "uMaxLiveProjectiles", _partsMaxLiveProjectiles));
		_partsMaxVent = ini.GetFloat("Parts", "fMaxVent", _partsMaxVent);
		_partsFeedbackCap = ini.GetFloat("Parts", "fFeedbackCap", _partsFeedbackCap);
		_partsMaxOvercharge = ini.GetFloat("Parts", "fMaxOvercharge", _partsMaxOvercharge);
		_partsRangeRef = ini.GetFloat("Parts", "fRangeRef", _partsRangeRef);
		_partsRoFRef = ini.GetFloat("Parts", "fRoFRef", _partsRoFRef);
		_partsMagRef = ini.GetFloat("Parts", "fMagRef", _partsMagRef);
		_partsDamageRef = ini.GetFloat("Parts", "fDamageRef", _partsDamageRef);
		_partsOxygenRef = ini.GetFloat("Parts", "fOxygenRef", _partsOxygenRef);
		_partsReloadRef = ini.GetFloat("Parts", "fReloadRef", _partsReloadRef);
		_partsMaxCone = std::max(0.0f, _partsMaxCone);
		_partsMaxThroughput = std::max(1.0f, _partsMaxThroughput);
		_partsMaxCompiledMods = std::max(1u, _partsMaxCompiledMods);
		_partsMaxProjectiles = std::max(1u, _partsMaxProjectiles);
		_partsMaxLiveProjectiles = std::max(1u, _partsMaxLiveProjectiles);
		_partsFeedbackCap = std::max(1.0f, _partsFeedbackCap);
		_partsMinOxygen = std::clamp(_partsMinOxygen, 0.0f, 1.0f);

		_fieldRadius = ini.GetFloat("Field", "fRadius", _fieldRadius);
		_fieldDuration = ini.GetFloat("Field", "fDuration", _fieldDuration);
		_fieldTickInterval = ini.GetFloat("Field", "fTickInterval", _fieldTickInterval);
		_fieldPull = ini.GetFloat("Field", "fPull", _fieldPull);
		_fieldHurtsCaster = ini.GetBool("Field", "bHurtsCaster", _fieldHurtsCaster);
		_fieldMaxZones = static_cast<std::size_t>(
			ini.GetUInt("Field", "uMaxZones", _fieldMaxZones));

		// A zero radius catches nobody and a zero duration expires on the frame
		// it is placed, so both would read in-game as the spell doing nothing.
		if (_fieldRadius <= 0.0f) {
			REX::WARN("[Config] Field fRadius must be > 0; got {}. Using 320.", _fieldRadius);
			_fieldRadius = 320.0f;
		}
		if (_fieldDuration <= 0.0f) {
			REX::WARN("[Config] Field fDuration must be > 0; got {}. Using 8.", _fieldDuration);
			_fieldDuration = 8.0f;
		}
		// The payload is a discrete cast, so the interval has the same floor as
		// reeling and for the same reason: below it, one dispatch per frame.
		if (_fieldTickInterval < 0.05f) {
			REX::WARN(
				"[Config] Field fTickInterval must be >= 0.05; got {}. Using 1.0.",
				_fieldTickInterval);
			_fieldTickInterval = 1.0f;
		}
		_fieldPull = std::max(0.0f, _fieldPull);

		_vortexInnerRadius = ini.GetFloat("Vortex", "fInnerRadius", _vortexInnerRadius);
		_vortexOuterRadius = ini.GetFloat("Vortex", "fOuterRadius", _vortexOuterRadius);
		_vortexStrength = ini.GetFloat("Vortex", "fStrength", _vortexStrength);
		_vortexAlpha = ini.GetFloat("Vortex", "fAlpha", _vortexAlpha);
		_vortexOmegaMax = ini.GetFloat("Vortex", "fOmegaMax", _vortexOmegaMax);
		_vortexLifetime = ini.GetFloat("Vortex", "fLifetime", _vortexLifetime);
		_vortexRampUp = ini.GetFloat("Vortex", "fRampUp", _vortexRampUp);
		_vortexDecay = ini.GetFloat("Vortex", "fDecay", _vortexDecay);
		_vortexMaxImpulse = ini.GetFloat("Vortex", "fMaxImpulse", _vortexMaxImpulse);
		_vortexTravelSpeed = ini.GetFloat("Vortex", "fTravelSpeed", _vortexTravelSpeed);
		_vortexCaptureSpeed = ini.GetFloat("Vortex", "fCaptureSpeed", _vortexCaptureSpeed);
		_vortexMassRef = ini.GetFloat("Vortex", "fMassRef", _vortexMassRef);
		_vortexHurtsCaster = ini.GetBool("Vortex", "bHurtsCaster", _vortexHurtsCaster);
		_vortexMaxLive = static_cast<std::size_t>(ini.GetUInt("Vortex", "uMaxLive", _vortexMaxLive));
		_vortexMaxObjects = static_cast<std::size_t>(
			ini.GetUInt("Vortex", "uMaxObjects", _vortexMaxObjects));
		_vortexMaxCaught = static_cast<std::size_t>(ini.GetUInt("Vortex", "uMaxCaught", _vortexMaxCaught));
		_vortexInnerRadius = std::clamp(_vortexInnerRadius, 24.0f, 800.0f);
		_vortexOuterRadius = std::clamp(_vortexOuterRadius, _vortexInnerRadius + 8.0f, 2400.0f);
		_vortexStrength = std::clamp(_vortexStrength, 8.0f, 800.0f);
		_vortexAlpha = std::clamp(_vortexAlpha, 1.0f, 2.4f);
		_vortexOmegaMax = std::clamp(_vortexOmegaMax, 0.0f, 18.0f);
		_vortexLifetime = std::clamp(_vortexLifetime, 0.40f, 12.0f);
		_vortexRampUp = std::clamp(_vortexRampUp, 0.05f, 2.0f);
		_vortexDecay = std::clamp(_vortexDecay, 0.05f, 3.0f);
		_vortexMaxImpulse = std::clamp(_vortexMaxImpulse, 8.0f, 800.0f);
		_vortexTravelSpeed = std::clamp(_vortexTravelSpeed, 0.0f, 600.0f);
		_vortexCaptureSpeed = std::clamp(_vortexCaptureSpeed, 40.0f, 1200.0f);
		_vortexMassRef = std::clamp(_vortexMassRef, 16.0f, 400.0f);
		_vortexMaxLive = std::max<std::size_t>(1, _vortexMaxLive);
		_vortexMaxObjects = std::max<std::size_t>(2, _vortexMaxObjects);
		_vortexMaxCaught = std::max<std::size_t>(1, _vortexMaxCaught);

		_repairEnabled = ini.GetBool("Repair", "bEnabled", _repairEnabled);
		_repairMaxOrbs = static_cast<std::size_t>(ini.GetUInt("Repair", "uMaxOrbs", _repairMaxOrbs));
		_repairRadius = ini.GetFloat("Repair", "fRadius", _repairRadius);
		_repairDuration = ini.GetFloat("Repair", "fDuration", _repairDuration);
		_repairSustain = ini.GetFloat("Repair", "fSustain", _repairSustain);
		_repairEta = ini.GetFloat("Repair", "fConvertEta", _repairEta);
		_repairReserveMax = ini.GetFloat("Repair", "fReserveMax", _repairReserveMax);
		_repairPulseRate = ini.GetFloat("Repair", "fPulseRate", _repairPulseRate);
		_repairPulseInterval = ini.GetFloat("Repair", "fPulseInterval", _repairPulseInterval);
		_repairHealEff = ini.GetFloat("Repair", "fHealEfficiency", _repairHealEff);
		_repairStructEff = ini.GetFloat("Repair", "fStructureEfficiency", _repairStructEff);
		_repairConversion = ini.GetFloat("Repair", "fConversion", _repairConversion);
		_repairActivate = ini.GetFloat("Repair", "fActivationThreshold", _repairActivate);
		_repairMaxPool = ini.GetFloat("Repair", "fMaxPool", _repairMaxPool);
		_repairDecay = ini.GetFloat("Repair", "fDecayRate", _repairDecay);
		_repairDotDuration = ini.GetFloat("Repair", "fDotDuration", _repairDotDuration);
		_repairDotMode = static_cast<std::uint32_t>(ini.GetUInt("Repair", "uDotMode", _repairDotMode));
		_repairPulseCount = static_cast<std::uint32_t>(ini.GetUInt("Repair", "uPulseCount", _repairPulseCount));
		_repairRampPower = ini.GetFloat("Repair", "fRampPower", _repairRampPower);
		_repairRepeatDecay = ini.GetFloat("Repair", "fRepeatDecay", _repairRepeatDecay);
		_repairOverflowEssence = ini.GetFloat("Repair", "fOverflowEssence", _repairOverflowEssence);
		_repairOverflowHeat = ini.GetFloat("Repair", "fOverflowHeat", _repairOverflowHeat);
		_repairDroneSpeed = ini.GetFloat("Repair", "fDroneSpeed", _repairDroneSpeed);
		_repairSeekRange = ini.GetFloat("Repair", "fSeekRange", _repairSeekRange);
		_repairSafeHeal = ini.GetBool("Repair", "bSafeHeal", _repairSafeHeal);
		_repairRiskyAllies = ini.GetBool("Repair", "bRiskyAllies", _repairRiskyAllies);
		_repairWeaponize = ini.GetBool("Repair", "bWeaponizeHostiles", _repairWeaponize);
		_repairImmuneEssential = ini.GetBool("Repair", "bImmuneEssential", _repairImmuneEssential);
		_repairMaxOrbs = std::max<std::size_t>(1, _repairMaxOrbs);
		_repairRadius = std::max(40.0f, _repairRadius);
		_repairDuration = std::max(1.0f, _repairDuration);
		_repairSustain = std::max(0.0f, _repairSustain);
		_repairEta = std::clamp(_repairEta, 0.10f, 2.0f);
		_repairReserveMax = std::max(10.0f, _repairReserveMax);
		_repairPulseRate = std::max(0.0f, _repairPulseRate);
		if (_repairPulseInterval < 0.05f) {
			_repairPulseInterval = 0.50f;
		}
		_repairHealEff = std::max(0.0f, _repairHealEff);
		_repairStructEff = std::max(0.0f, _repairStructEff);
		_repairConversion = std::max(0.0f, _repairConversion);
		_repairActivate = std::max(0.0f, _repairActivate);
		_repairMaxPool = std::max(_repairActivate, _repairMaxPool);
		_repairDecay = std::max(0.0f, _repairDecay);
		_repairDotDuration = std::max(0.25f, _repairDotDuration);
		_repairDotMode = std::min(2u, _repairDotMode);
		_repairPulseCount = std::max(1u, _repairPulseCount);
		_repairRampPower = std::max(0.0f, _repairRampPower);
		_repairRepeatDecay = std::clamp(_repairRepeatDecay, 0.10f, 1.0f);
		_repairOverflowEssence = std::max(0.0f, _repairOverflowEssence);
		_repairOverflowHeat = std::max(0.0f, _repairOverflowHeat);
		_repairDroneSpeed = std::max(0.0f, _repairDroneSpeed);
		_repairSeekRange = std::max(_repairRadius, _repairSeekRange);
		if (_fieldMaxZones < 1) {
			_fieldMaxZones = 1;
		}

		_portalEnabled = ini.GetBool("Portal", "bEnabled", _portalEnabled);
		_portalMaxLive = static_cast<std::size_t>(
			ini.GetUInt("Portal", "uMaxLive", static_cast<std::uint64_t>(_portalMaxLive)));
		_portalDuration = ini.GetFloat("Portal", "fDuration", _portalDuration);
		_portalTickInterval = ini.GetFloat("Portal", "fTickInterval", _portalTickInterval);
		_portalRadius = ini.GetFloat("Portal", "fRadius", _portalRadius);
		_portalPull = ini.GetFloat("Portal", "fPull", _portalPull);
		_portalEssence = ini.GetFloat("Portal", "fEssencePerSecond", _portalEssence);
		_portalEnergyToDamage = ini.GetFloat("Portal", "fEnergyToDamage", _portalEnergyToDamage);
		_portalMaxDamage = ini.GetFloat("Portal", "fMaxDamage", _portalMaxDamage);
		_portalInstability = ini.GetFloat("Portal", "fInstabilityRate", _portalInstability);
		_portalFluxThreshold = ini.GetFloat("Portal", "fFluxThreshold", _portalFluxThreshold);
		_portalEjectMass = ini.GetFloat("Portal", "fEjectMass", _portalEjectMass);
		_portalEjectInterval = ini.GetFloat("Portal", "fEjectInterval", _portalEjectInterval);
		_portalEjectSpeed = ini.GetFloat("Portal", "fEjectSpeed", _portalEjectSpeed);
		_portalLaunchHeight = ini.GetFloat("Portal", "fLaunchHeight", _portalLaunchHeight);
		_portalHurtsCaster = ini.GetBool("Portal", "bHurtsCaster", _portalHurtsCaster);
		_portalSnapEnergy = ini.GetFloat("Portal", "fSnapEnergy", _portalSnapEnergy);
		_portalEchoDelay = ini.GetFloat("Portal", "fEchoDelay", _portalEchoDelay);
		_portalDurability = ini.GetFloat("Portal", "fDurability", _portalDurability);
		_portalTriggerDrain = ini.GetFloat("Portal", "fTriggerDrain", _portalTriggerDrain);

		if (_portalMaxLive < 1) {
			_portalMaxLive = 1;
		}
		if (_portalDuration <= 0.0f) {
			REX::WARN("[Config] Portal fDuration must be > 0; got {}. Using 10.", _portalDuration);
			_portalDuration = 10.0f;
		}
		if (_portalTickInterval < 0.05f) {
			REX::WARN(
				"[Config] Portal fTickInterval must be >= 0.05; got {}. Using 0.80.",
				_portalTickInterval);
			_portalTickInterval = 0.80f;
		}
		if (_portalRadius <= 0.0f) {
			REX::WARN("[Config] Portal fRadius must be > 0; got {}. Using 280.", _portalRadius);
			_portalRadius = 280.0f;
		}
		_portalPull = std::max(0.0f, _portalPull);
		_portalEssence = std::max(0.0f, _portalEssence);
		_portalEnergyToDamage = std::max(0.0f, _portalEnergyToDamage);
		_portalMaxDamage = std::max(1.0f, _portalMaxDamage);
		_portalInstability = std::max(0.0f, _portalInstability);
		_portalFluxThreshold = std::max(0.10f, _portalFluxThreshold);
		_portalEjectMass = std::max(1.0f, _portalEjectMass);
		_portalEjectInterval = std::max(0.20f, _portalEjectInterval);
		_portalEjectSpeed = std::max(0.0f, _portalEjectSpeed);
		_portalLaunchHeight = std::max(0.0f, _portalLaunchHeight);
		_portalSnapEnergy = std::max(1.0f, _portalSnapEnergy);
		_portalEchoDelay = std::max(0.20f, _portalEchoDelay);
		_portalDurability = std::max(1.0f, _portalDurability);
		_portalTriggerDrain = std::max(0.0f, _portalTriggerDrain);

		_dimRiftEnabled = ini.GetBool("DimRift", "bEnabled", _dimRiftEnabled);
		_dimRiftMaxLive = static_cast<std::size_t>(
			ini.GetUInt("DimRift", "uMaxLive", static_cast<std::uint64_t>(_dimRiftMaxLive)));
		_dimRiftRadius = ini.GetFloat("DimRift", "fRadius", _dimRiftRadius);
		_dimRiftDepth = ini.GetFloat("DimRift", "fDepth", _dimRiftDepth);
		_dimRiftDuration = ini.GetFloat("DimRift", "fDuration", _dimRiftDuration);
		_dimRiftPulseDuration = ini.GetFloat("DimRift", "fPulseDuration", _dimRiftPulseDuration);
		_dimRiftLaunchHeight = ini.GetFloat("DimRift", "fLaunchHeight", _dimRiftLaunchHeight);
		_dimRiftGravity = ini.GetFloat("DimRift", "fGravityScale", _dimRiftGravity);
		_dimRiftTime = ini.GetFloat("DimRift", "fTimeScale", _dimRiftTime);
		_dimRiftDrag = ini.GetFloat("DimRift", "fDrag", _dimRiftDrag);
		_dimRiftPull = ini.GetFloat("DimRift", "fPull", _dimRiftPull);
		_dimRiftBandwidth = ini.GetFloat("DimRift", "fBandwidth", _dimRiftBandwidth);
		_dimRiftTick = ini.GetFloat("DimRift", "fTickInterval", _dimRiftTick);
		_dimRiftLeach = ini.GetFloat("DimRift", "fLeachRate", _dimRiftLeach);
		_dimRiftLeachDim = ini.GetFloat("DimRift", "fLeachDiminish", _dimRiftLeachDim);
		_dimRiftEntropyCap = ini.GetFloat("DimRift", "fEntropyCap", _dimRiftEntropyCap);
		_dimRiftWarn = ini.GetFloat("DimRift", "fWarnThreshold", _dimRiftWarn);
		_dimRiftWellGrav = ini.GetFloat("DimRift", "fWellGravityMult", _dimRiftWellGrav);
		_dimRiftEject = ini.GetFloat("DimRift", "fEjectSpeed", _dimRiftEject);
		_dimRiftEssence = ini.GetFloat("DimRift", "fEssencePerSecond", _dimRiftEssence);
		_dimRiftEnergyToDamage = ini.GetFloat("DimRift", "fEnergyToDamage", _dimRiftEnergyToDamage);
		_dimRiftMaxDamage = ini.GetFloat("DimRift", "fMaxDamage", _dimRiftMaxDamage);
		_dimRiftHitCooldown = ini.GetFloat("DimRift", "fHitCooldown", _dimRiftHitCooldown);
		_dimRiftShards = static_cast<std::uint32_t>(
			ini.GetUInt("DimRift", "uShards", _dimRiftShards));
		_dimRiftShardSpeed = ini.GetFloat("DimRift", "fShardSpeed", _dimRiftShardSpeed);
		_dimRiftShardLife = ini.GetFloat("DimRift", "fShardLife", _dimRiftShardLife);
		_dimRiftCrater = ini.GetFloat("DimRift", "fCraterDuration", _dimRiftCrater);
		_dimRiftHurtsCaster = ini.GetBool("DimRift", "bHurtsCaster", _dimRiftHurtsCaster);
		_dimRiftTransfersCaster = ini.GetBool("DimRift", "bTransfersCaster", _dimRiftTransfersCaster);
		_dimRiftTriggersOnFriendly = ini.GetBool("DimRift", "bTriggersOnFriendly", _dimRiftTriggersOnFriendly);
		_dimRiftFriendlyDamage = ini.GetFloat("DimRift", "fFriendlyDamage", _dimRiftFriendlyDamage);
		_dimRiftCasterDamage = ini.GetFloat("DimRift", "fCasterDamage", _dimRiftCasterDamage);
		_dimRiftNeutralDamage = ini.GetFloat("DimRift", "fNeutralDamage", _dimRiftNeutralDamage);

		if (_dimRiftMaxLive < 1) {
			_dimRiftMaxLive = 1;
		}
		_dimRiftRadius = std::clamp(_dimRiftRadius, 50.0f, 1200.0f);
		_dimRiftDepth = std::clamp(_dimRiftDepth, 20.0f, 800.0f);
		if (_dimRiftDuration <= 0.0f) {
			_dimRiftDuration = 6.0f;
		}
		_dimRiftPulseDuration = std::max(0.15f, _dimRiftPulseDuration);
		_dimRiftGravity = std::clamp(_dimRiftGravity, -2.0f, 3.0f);
		_dimRiftTime = std::clamp(_dimRiftTime, 0.10f, 3.0f);
		_dimRiftBandwidth = std::clamp(_dimRiftBandwidth, 1.0f, 200.0f);
		if (_dimRiftTick < 0.05f) {
			_dimRiftTick = 0.55f;
		}
		_dimRiftEntropyCap = std::max(1.0f, _dimRiftEntropyCap);
		_dimRiftWarn = std::clamp(_dimRiftWarn, 0.10f, 0.95f);
		if (_dimRiftShards < 1) {
			_dimRiftShards = 1;
		}
		_dimRiftFriendlyDamage = std::clamp(_dimRiftFriendlyDamage, 0.0f, 1.0f);
		_dimRiftCasterDamage = std::clamp(_dimRiftCasterDamage, 0.0f, 1.0f);
		_dimRiftNeutralDamage = std::clamp(_dimRiftNeutralDamage, 0.0f, 1.0f);

		_deviceEnabled = ini.GetBool("Device", "bEnabled", _deviceEnabled);
		_deviceHurtsCaster = ini.GetBool("Device", "bHurtsCaster", _deviceHurtsCaster);
		_devicePlaceRange = ini.GetFloat("Device", "fPlaceRange", _devicePlaceRange);
		_deviceSpawnOffset = ini.GetFloat("Device", "fSpawnOffset", _deviceSpawnOffset);
		_deviceLaunchHeight = ini.GetFloat("Device", "fLaunchHeight", _deviceLaunchHeight);
		_deviceSpread = ini.GetFloat("Device", "fSpread", _deviceSpread);
		_deviceBlastFloor = ini.GetFloat("Device", "fBlastFloor", _deviceBlastFloor);
		_deviceMineRadius = ini.GetFloat("Device", "fMineRadius", _deviceMineRadius);
		_deviceMineArm = ini.GetFloat("Device", "fMineArm", _deviceMineArm);
		_deviceMineDuration = ini.GetFloat("Device", "fMineDuration", _deviceMineDuration);
		_deviceMineEnergy = ini.GetFloat("Device", "fMineEnergy", _deviceMineEnergy);
		_deviceMineThrowSpeed = ini.GetFloat("Device", "fMineThrowSpeed", _deviceMineThrowSpeed);
		_deviceMineRestitution = ini.GetFloat("Device", "fMineRestitution", _deviceMineRestitution);
		_deviceMineSettleSpeed = ini.GetFloat("Device", "fMineSettleSpeed", _deviceMineSettleSpeed);
		_deviceMineTriggerMul = ini.GetFloat("Device", "fMineTriggerMul", _deviceMineTriggerMul);
		_deviceMineImpulse = ini.GetFloat("Device", "fMineImpulse", _deviceMineImpulse);
		_deviceMineShrapnel = static_cast<std::uint32_t>(
			ini.GetUInt("Device", "uMineShrapnel", _deviceMineShrapnel));
		_deviceMaxMines = static_cast<std::size_t>(
			ini.GetUInt("Device", "uMaxMines", _deviceMaxMines));
		_deviceTurretRange = ini.GetFloat("Device", "fTurretRange", _deviceTurretRange);
		_deviceTurretArm = ini.GetFloat("Device", "fTurretArm", _deviceTurretArm);
		_deviceTurretDuration = ini.GetFloat("Device", "fTurretDuration", _deviceTurretDuration);
		_deviceTurretTick = ini.GetFloat("Device", "fTurretTickInterval", _deviceTurretTick);
		_deviceTurretEnergy = ini.GetFloat("Device", "fTurretEnergy", _deviceTurretEnergy);
		_deviceTurretDegen = ini.GetFloat("Device", "fTurretDegen", _deviceTurretDegen);
		_deviceTurretHull = ini.GetFloat("Device", "fTurretHull", _deviceTurretHull);
		_deviceTurretIntra = ini.GetFloat("Device", "fTurretIntra", _deviceTurretIntra);
		_deviceTurretFollow = ini.GetFloat("Device", "fTurretFollow", _deviceTurretFollow);
		_deviceTurretCrawl = ini.GetFloat("Device", "fTurretCrawl", _deviceTurretCrawl);
		_deviceTurretVolley = static_cast<std::uint32_t>(
			ini.GetUInt("Device", "uTurretVolley", _deviceTurretVolley));
		_deviceTurretHits = static_cast<std::uint32_t>(
			ini.GetUInt("Device", "uTurretHits", _deviceTurretHits));
		_deviceMaxTurrets = static_cast<std::size_t>(
			ini.GetUInt("Device", "uMaxTurrets", _deviceMaxTurrets));
		_deviceDroneMass = ini.GetFloat("Device", "fDroneMass", _deviceDroneMass);
		_deviceDroneSpeed = ini.GetFloat("Device", "fDroneSpeed", _deviceDroneSpeed);
		_deviceDroneRadius = ini.GetFloat("Device", "fDroneRadius", _deviceDroneRadius);
		_deviceDroneTurn = ini.GetFloat("Device", "fDroneTurnRate", _deviceDroneTurn);
		_deviceDroneSeek = ini.GetFloat("Device", "fDroneSeekRange", _deviceDroneSeek);
		_deviceDroneLife = ini.GetFloat("Device", "fDroneLifetime", _deviceDroneLife);
		_deviceDroneEnergy = ini.GetFloat("Device", "fDroneEnergy", _deviceDroneEnergy);
		_deviceMaxDrones = static_cast<std::size_t>(
			ini.GetUInt("Device", "uMaxDrones", _deviceMaxDrones));
		_deviceRecallLife = ini.GetFloat("Device", "fRecallLife", _deviceRecallLife);
		_deviceRecallSpeed = ini.GetFloat("Device", "fRecallSpeed", _deviceRecallSpeed);
		_deviceRecallRadius = ini.GetFloat("Device", "fRecallRadius", _deviceRecallRadius);
		_deviceRecallHits = static_cast<std::uint32_t>(
			ini.GetUInt("Device", "uRecallHits", _deviceRecallHits));
		_deviceRecallWarhead = ini.GetFloat("Device", "fRecallWarhead", _deviceRecallWarhead);
		_deviceRecallHold = ini.GetFloat("Device", "fRecallHold", _deviceRecallHold);
		_deviceAllyArm = ini.GetFloat("Device", "fAllyArm", _deviceAllyArm);
		_deviceAllyDuration = ini.GetFloat("Device", "fAllyDuration", _deviceAllyDuration);
		_deviceAllySpeed = ini.GetFloat("Device", "fAllySpeed", _deviceAllySpeed);
		_deviceAllyRadius = ini.GetFloat("Device", "fAllyRadius", _deviceAllyRadius);
		_deviceAllyTick = ini.GetFloat("Device", "fAllyTickInterval", _deviceAllyTick);
		_deviceAllyEnergy = ini.GetFloat("Device", "fAllyEnergy", _deviceAllyEnergy);
		_deviceAllyHold = ini.GetFloat("Device", "fAllyHold", _deviceAllyHold);
		_deviceMaxAllies = static_cast<std::size_t>(
			ini.GetUInt("Device", "uMaxAllies", _deviceMaxAllies));
		_deviceBoltSpeed = ini.GetFloat("Device", "fBoltSpeed", _deviceBoltSpeed);
		_deviceBoltLife = ini.GetFloat("Device", "fBoltLife", _deviceBoltLife);
		_deviceBoltHitR = ini.GetFloat("Device", "fBoltHitR", _deviceBoltHitR);
		if (_deviceMineRadius <= 0.0f) {
			_deviceMineRadius = 180.0f;
		}
		if (_deviceMineDuration <= 0.0f) {
			_deviceMineDuration = 12.0f;
		}
		if (_deviceTurretRange <= 0.0f) {
			_deviceTurretRange = 900.0f;
		}
		_deviceTurretArm = std::clamp(_deviceTurretArm, 0.10f, 18.0f);
		_deviceTurretDuration = std::clamp(_deviceTurretDuration, 0.0f, 40.0f);
		if (_deviceTurretTick < 0.08f) {
			_deviceTurretTick = 1.10f;
		}
		_deviceTurretDegen = std::clamp(_deviceTurretDegen, 0.0f, 20.0f);
		_deviceTurretHull = std::clamp(_deviceTurretHull, 8.0f, 120.0f);
		_deviceTurretIntra = std::clamp(_deviceTurretIntra, 0.04f, 0.40f);
		_deviceTurretFollow = std::clamp(_deviceTurretFollow, 80.0f, 640.0f);
		_deviceTurretCrawl = std::clamp(_deviceTurretCrawl, 20.0f, 400.0f);
		if (_deviceTurretVolley < 1) {
			_deviceTurretVolley = 1;
		}
		if (_deviceTurretVolley > 8) {
			_deviceTurretVolley = 8;
		}
		if (_deviceTurretHits < 1) {
			_deviceTurretHits = 1;
		}
		if (_deviceTurretHits > 8) {
			_deviceTurretHits = 8;
		}
		if (_deviceDroneSpeed <= 0.0f) {
			_deviceDroneSpeed = 1600.0f;
		}
		if (_deviceDroneLife <= 0.0f) {
			_deviceDroneLife = 8.0f;
		}
		if (_deviceMaxMines < 1) {
			_deviceMaxMines = 1;
		}
		_deviceMineThrowSpeed = std::clamp(_deviceMineThrowSpeed, 40.0f, 1600.0f);
		_deviceMineRestitution = std::clamp(_deviceMineRestitution, 0.05f, 0.90f);
		_deviceMineSettleSpeed = std::clamp(_deviceMineSettleSpeed, 8.0f, 200.0f);
		_deviceMineTriggerMul = std::clamp(_deviceMineTriggerMul, 0.60f, 2.40f);
		_deviceMineImpulse = std::clamp(_deviceMineImpulse, 8.0f, 240.0f);
		_deviceMineShrapnel = std::clamp(_deviceMineShrapnel, 0u, 18u);
		if (_deviceMaxTurrets < 1) {
			_deviceMaxTurrets = 1;
		}
		if (_deviceMaxTurrets > 3) {
			_deviceMaxTurrets = 3;
		}
		if (_deviceMaxDrones < 1) {
			_deviceMaxDrones = 1;
		}
		if (_deviceMaxDrones > 8) {
			_deviceMaxDrones = 8;
		}
		_deviceRecallLife = std::clamp(_deviceRecallLife, 0.50f, 8.0f);
		_deviceRecallSpeed = std::clamp(_deviceRecallSpeed, 280.0f, 2800.0f);
		_deviceRecallRadius = std::clamp(_deviceRecallRadius, 70.0f, 560.0f);
		if (_deviceRecallHits < 1) {
			_deviceRecallHits = 1;
		}
		if (_deviceRecallHits > 8) {
			_deviceRecallHits = 8;
		}
		_deviceRecallWarhead = std::clamp(_deviceRecallWarhead, 80.0f, 160.0f);
		_deviceRecallHold = std::clamp(_deviceRecallHold, 70.0f, 840.0f);
		_deviceAllyArm = std::clamp(_deviceAllyArm, 0.15f, 4.0f);
		_deviceAllyDuration = std::clamp(_deviceAllyDuration, 4.0f, 60.0f);
		_deviceAllySpeed = std::clamp(_deviceAllySpeed, 120.0f, 2200.0f);
		_deviceAllyRadius = std::clamp(_deviceAllyRadius, 120.0f, 1800.0f);
		_deviceAllyTick = std::clamp(_deviceAllyTick, 0.12f, 2.40f);
		_deviceAllyEnergy = std::max(0.0f, _deviceAllyEnergy);
		_deviceAllyHold = std::clamp(_deviceAllyHold, 40.0f, 840.0f);
		if (_deviceMaxAllies < 1) {
			_deviceMaxAllies = 1;
		}
		if (_deviceMaxAllies > 4) {
			_deviceMaxAllies = 4;
		}
		_deviceBoltSpeed = std::clamp(_deviceBoltSpeed, 400.0f, 6000.0f);
		_deviceBoltLife = std::clamp(_deviceBoltLife, 0.20f, 4.0f);
		_deviceBoltHitR = std::clamp(_deviceBoltHitR, 24.0f, 180.0f);
		_deviceBroodArm = ini.GetFloat("Device", "fBroodArm", _deviceBroodArm);
		_deviceBroodDuration = ini.GetFloat("Device", "fBroodDuration", _deviceBroodDuration);
		_deviceBroodSpeed = ini.GetFloat("Device", "fBroodSpeed", _deviceBroodSpeed);
		_deviceBroodRadius = ini.GetFloat("Device", "fBroodRadius", _deviceBroodRadius);
		_deviceBroodTick = ini.GetFloat("Device", "fBroodTickInterval", _deviceBroodTick);
		_deviceBroodEnergy = ini.GetFloat("Device", "fBroodEnergy", _deviceBroodEnergy);
		_deviceBroodOrbit = ini.GetFloat("Device", "fBroodOrbit", _deviceBroodOrbit);
		_deviceBroodHits = static_cast<std::uint32_t>(
			ini.GetUInt("Device", "uBroodHits", _deviceBroodHits));
		_deviceBroodArm = std::clamp(_deviceBroodArm, 0.10f, 8.0f);
		_deviceBroodDuration = std::clamp(_deviceBroodDuration, 0.0f, 40.0f);
		_deviceBroodSpeed = std::clamp(_deviceBroodSpeed, 120.0f, 2200.0f);
		_deviceBroodRadius = std::clamp(_deviceBroodRadius, 120.0f, 1600.0f);
		_deviceBroodTick = std::clamp(_deviceBroodTick, 0.12f, 2.40f);
		_deviceBroodEnergy = std::max(0.0f, _deviceBroodEnergy);
		_deviceBroodOrbit = std::clamp(_deviceBroodOrbit, 80.0f, 900.0f);
		if (_deviceBroodHits < 1) {
			_deviceBroodHits = 1;
		}
		if (_deviceBroodHits > 8) {
			_deviceBroodHits = 8;
		}
		_deviceSphereArm = ini.GetFloat("Device", "fSphereArm", _deviceSphereArm);
		_deviceSphereRadius = ini.GetFloat("Device", "fSphereRadius", _deviceSphereRadius);
		_deviceSphereEnergy = ini.GetFloat("Device", "fSphereEnergy", _deviceSphereEnergy);
		_deviceSphereTrigger = ini.GetFloat("Device", "fSphereTrigger", _deviceSphereTrigger);
		_deviceSphereCrashMul = ini.GetFloat("Device", "fSphereCrashMul", _deviceSphereCrashMul);
		_deviceSphereSpeedScale = ini.GetFloat("Device", "fSphereSpeedScale", _deviceSphereSpeedScale);
		_deviceSphereSpeedMul = ini.GetFloat("Device", "fSphereSpeedMul", _deviceSphereSpeedMul);
		_deviceSphereCrashSpeed = ini.GetFloat("Device", "fSphereCrashSpeed", _deviceSphereCrashSpeed);
		_deviceSphereCrashPad = ini.GetFloat("Device", "fSphereCrashPad", _deviceSphereCrashPad);
		_deviceSphereHits = static_cast<std::uint32_t>(
			ini.GetUInt("Device", "uSphereHits", _deviceSphereHits));
		_deviceSphereMaxCharges = static_cast<std::uint32_t>(
			ini.GetUInt("Device", "uSphereMaxCharges", _deviceSphereMaxCharges));
		_deviceSphereArm = std::clamp(_deviceSphereArm, 0.20f, 20.0f);
		_deviceSphereRadius = std::clamp(_deviceSphereRadius, 80.0f, 1200.0f);
		_deviceSphereEnergy = std::max(0.0f, _deviceSphereEnergy);
		_deviceSphereTrigger = std::clamp(_deviceSphereTrigger, 0.08f, 1.50f);
		_deviceSphereCrashMul = std::clamp(_deviceSphereCrashMul, 0.10f, 2.0f);
		_deviceSphereSpeedScale = std::clamp(_deviceSphereSpeedScale, 80.0f, 4000.0f);
		_deviceSphereSpeedMul = std::clamp(_deviceSphereSpeedMul, 0.0f, 2.0f);
		_deviceSphereCrashSpeed = std::clamp(_deviceSphereCrashSpeed, 20.0f, 800.0f);
		_deviceSphereCrashPad = std::clamp(_deviceSphereCrashPad, 24.0f, 800.0f);
		if (_deviceSphereHits < 1) {
			_deviceSphereHits = 1;
		}
		if (_deviceSphereHits > 16) {
			_deviceSphereHits = 16;
		}
		if (_deviceSphereMaxCharges < 1) {
			_deviceSphereMaxCharges = 1;
		}
		if (_deviceSphereMaxCharges > 12) {
			_deviceSphereMaxCharges = 12;
		}
		_warpStrikeEnabled = ini.GetBool("WarpStrike", "bEnabled", _warpStrikeEnabled);
		_warpStrikeTrigger = ini.GetFloat("WarpStrike", "fTrigger", _warpStrikeTrigger);
		_warpStrikeMaxTravel = ini.GetFloat("WarpStrike", "fMaxTravel", _warpStrikeMaxTravel);
		_warpStrikeClearance = ini.GetFloat("WarpStrike", "fClearance", _warpStrikeClearance);
		_warpStrikeForward = ini.GetFloat("WarpStrike", "fForward", _warpStrikeForward);
		_warpStrikeTrigger = std::clamp(_warpStrikeTrigger, 80.0f, 4000.0f);
		_warpStrikeMaxTravel = std::clamp(_warpStrikeMaxTravel, 400.0f, 12000.0f);
		_warpStrikeClearance = std::clamp(_warpStrikeClearance, 24.0f, 400.0f);
		_warpStrikeForward = std::clamp(_warpStrikeForward, 400.0f, 6000.0f);
		_phantomStrikeEnabled = ini.GetBool("PhantomStrike", "bEnabled", _phantomStrikeEnabled);
		_phantomStrikeClearance = ini.GetFloat("PhantomStrike", "fClearance", _phantomStrikeClearance);
		_phantomStrikeCooldown = ini.GetFloat("PhantomStrike", "fCooldown", _phantomStrikeCooldown);
		_phantomStrikeEmpowered = ini.GetFloat("PhantomStrike", "fEmpowered", _phantomStrikeEmpowered);
		_phantomStrikeAimLock = ini.GetFloat("PhantomStrike", "fAimLock", _phantomStrikeAimLock);
		_phantomStrikeDash = ini.GetFloat("PhantomStrike", "fDash", _phantomStrikeDash);
		_phantomStrikeDealtMul = ini.GetFloat("PhantomStrike", "fDealtMul", _phantomStrikeDealtMul);
		_phantomStrikeResist = ini.GetFloat("PhantomStrike", "fResist", _phantomStrikeResist);
		_phantomStrikeMinSpeed = ini.GetFloat("PhantomStrike", "fMinSpeed", _phantomStrikeMinSpeed);
		_phantomStrikeCrashMul = ini.GetFloat("PhantomStrike", "fCrashMul", _phantomStrikeCrashMul);
		_phantomStrikeCrashMax = ini.GetFloat("PhantomStrike", "fCrashMax", _phantomStrikeCrashMax);
		_phantomStrikeCrashPad = ini.GetFloat("PhantomStrike", "fCrashPad", _phantomStrikeCrashPad);
		_phantomStrikeClearance = std::clamp(_phantomStrikeClearance, 24.0f, 400.0f);
		_phantomStrikeCooldown = std::clamp(_phantomStrikeCooldown, 1.0f, 30.0f);
		_phantomStrikeEmpowered = std::clamp(_phantomStrikeEmpowered, 1.0f, 3.0f);
		_phantomStrikeAimLock = std::clamp(_phantomStrikeAimLock, 0.0f, 0.60f);
		_phantomStrikeDash = std::clamp(_phantomStrikeDash, 80.0f, 1200.0f);
		_phantomStrikeDealtMul = std::clamp(_phantomStrikeDealtMul, 1.0f, 2.0f);
		_phantomStrikeResist = std::clamp(_phantomStrikeResist, 0.0f, 0.75f);
		_phantomStrikeMinSpeed = std::clamp(_phantomStrikeMinSpeed, 20.0f, 800.0f);
		_phantomStrikeCrashMul = std::clamp(_phantomStrikeCrashMul, 0.01f, 1.0f);
		_phantomStrikeCrashMax = std::clamp(_phantomStrikeCrashMax, 8.0f, 400.0f);
		_phantomStrikeCrashPad = std::clamp(_phantomStrikeCrashPad, 24.0f, 800.0f);
		_apotheosisEnabled = ini.GetBool("Apotheosis", "bEnabled", _apotheosisEnabled);
		_apotheosisKey = static_cast<std::uint32_t>(ini.GetUInt("Apotheosis", "uKey", _apotheosisKey));
		_apotheosisGamepad = static_cast<std::uint32_t>(
			ini.GetUInt("Apotheosis", "uGamepad", _apotheosisGamepad));
		_apotheosisActivation = ini.GetFloat("Apotheosis", "fActivation", _apotheosisActivation);
		_apotheosisSustain = ini.GetFloat("Apotheosis", "fSustain", _apotheosisSustain);
		_apotheosisDuration = ini.GetFloat("Apotheosis", "fDuration", _apotheosisDuration);
		_apotheosisFree = ini.GetFloat("Apotheosis", "fFree", _apotheosisFree);
		_apotheosisCooldown = ini.GetFloat("Apotheosis", "fCooldown", _apotheosisCooldown);
		_apotheosisDefense = ini.GetFloat("Apotheosis", "fDefense", _apotheosisDefense);
		_apotheosisOverlap = ini.GetFloat("Apotheosis", "fOverlap", _apotheosisOverlap);
		_apotheosisHazardMax = ini.GetFloat("Apotheosis", "fHazardMax", _apotheosisHazardMax);
		_apotheosisShimmer = ini.GetFloat("Apotheosis", "fShimmer", _apotheosisShimmer);
		_apotheosisActivation = std::clamp(_apotheosisActivation, 0.0f, 80.0f);
		_apotheosisSustain = std::clamp(_apotheosisSustain, 0.0f, 40.0f);
		_apotheosisDuration = std::clamp(_apotheosisDuration, 2.0f, 40.0f);
		_apotheosisFree = std::clamp(_apotheosisFree, 0.0f, 4.0f);
		_apotheosisCooldown = std::clamp(_apotheosisCooldown, 0.0f, 40.0f);
		_apotheosisDefense = std::clamp(_apotheosisDefense, 0.0f, 0.50f);
		_apotheosisOverlap = std::clamp(_apotheosisOverlap, 40.0f, 800.0f);
		_apotheosisHazardMax = std::clamp(_apotheosisHazardMax, 120.0f, 4000.0f);
		_apotheosisShimmer = std::clamp(_apotheosisShimmer, 0.10f, 2.0f);
		_voidSliceEnabled = ini.GetBool("VoidSlice", "bEnabled", _voidSliceEnabled);
		_voidSliceBase = ini.GetFloat("VoidSlice", "fBase", _voidSliceBase);
		_voidSlicePercent = ini.GetFloat("VoidSlice", "fPercent", _voidSlicePercent);
		_voidSliceCharges = static_cast<std::uint32_t>(
			ini.GetUInt("VoidSlice", "uCharges", _voidSliceCharges));
		_voidSliceCooldown = ini.GetFloat("VoidSlice", "fCooldown", _voidSliceCooldown);
		_voidSliceForward = ini.GetFloat("VoidSlice", "fForward", _voidSliceForward);
		_voidSliceLateral = ini.GetFloat("VoidSlice", "fLateral", _voidSliceLateral);
		_voidSliceBackward = ini.GetFloat("VoidSlice", "fBackward", _voidSliceBackward);
		_voidSliceSweep = ini.GetFloat("VoidSlice", "fSweep", _voidSliceSweep);
		_voidSliceDash = ini.GetFloat("VoidSlice", "fDash", _voidSliceDash);
		_voidSliceHitCap = static_cast<std::uint32_t>(
			ini.GetUInt("VoidSlice", "uHitCap", _voidSliceHitCap));
		_voidSliceBase = std::clamp(_voidSliceBase, 8.0f, 400.0f);
		_voidSlicePercent = std::clamp(_voidSlicePercent, 0.0f, 0.50f);
		_voidSliceCharges = (std::clamp)(_voidSliceCharges, 1u, 6u);
		_voidSliceCooldown = std::clamp(_voidSliceCooldown, 1.0f, 30.0f);
		_voidSliceForward = std::clamp(_voidSliceForward, 200.0f, 4000.0f);
		_voidSliceLateral = std::clamp(_voidSliceLateral, 120.0f, 2000.0f);
		_voidSliceBackward = std::clamp(_voidSliceBackward, 120.0f, 2000.0f);
		_voidSliceSweep = std::clamp(_voidSliceSweep, 24.0f, 400.0f);
		_voidSliceDash = std::clamp(_voidSliceDash, 80.0f, 2000.0f);
		_voidSliceHitCap = (std::clamp)(_voidSliceHitCap, 1u, 32u);
		_strafingStrikesEnabled = ini.GetBool("StrafingStrikes", "bEnabled", _strafingStrikesEnabled);
		_strafingStrikesRofAuto = ini.GetFloat("StrafingStrikes", "fRofAuto", _strafingStrikesRofAuto);
		_strafingStrikesRofCharged = ini.GetFloat("StrafingStrikes", "fRofCharged", _strafingStrikesRofCharged);
		_strafingStrikesAutoPeriod = ini.GetFloat("StrafingStrikes", "fAuto", _strafingStrikesAutoPeriod);
		_strafingStrikesChargedPeriod = ini.GetFloat("StrafingStrikes", "fCharged", _strafingStrikesChargedPeriod);
		_strafingStrikesAdded = static_cast<std::uint32_t>(
			ini.GetUInt("StrafingStrikes", "uAdded", _strafingStrikesAdded));
		_strafingStrikesBroadside = ini.GetFloat("StrafingStrikes", "fBroadside", _strafingStrikesBroadside);
		_strafingStrikesSpread = ini.GetFloat("StrafingStrikes", "fSpread", _strafingStrikesSpread);
		_strafingStrikesMaxProjectiles = static_cast<std::uint32_t>(
			ini.GetUInt("StrafingStrikes", "uMaxProjectiles", _strafingStrikesMaxProjectiles));
		_strafingStrikesRange = ini.GetFloat("StrafingStrikes", "fRange", _strafingStrikesRange);
		_strafingStrikesRofAuto = std::clamp(_strafingStrikesRofAuto, 0.0f, 2.0f);
		_strafingStrikesRofCharged = std::clamp(_strafingStrikesRofCharged, 0.0f, 2.0f);
		_strafingStrikesAutoPeriod = std::clamp(_strafingStrikesAutoPeriod, 0.12f, 8.0f);
		_strafingStrikesChargedPeriod = std::clamp(_strafingStrikesChargedPeriod, 0.18f, 8.0f);
		_strafingStrikesAdded = (std::clamp)(_strafingStrikesAdded, 0u, 12u);
		_strafingStrikesBroadside = std::clamp(_strafingStrikesBroadside, 0.25f, 12.0f);
		_strafingStrikesSpread = std::clamp(_strafingStrikesSpread, 0.0f, 1.50f);
		_strafingStrikesMaxProjectiles = (std::clamp)(_strafingStrikesMaxProjectiles, 1u, 12u);
		if (_strafingStrikesRange < 0.0f) {
			_strafingStrikesRange = 0.0f;
		}
		_deviceMineEnergy = std::max(0.0f, _deviceMineEnergy);
		_deviceTurretEnergy = std::max(0.0f, _deviceTurretEnergy);
		_deviceDroneEnergy = std::max(0.0f, _deviceDroneEnergy);
		_deviceMineArm = std::max(0.0f, _deviceMineArm);
		_deviceTurretArm = std::max(0.0f, _deviceTurretArm);

		_imbueEnabled = ini.GetBool("Imbue", "bEnabled", _imbueEnabled);
		_imbueDuration = ini.GetFloat("Imbue", "fDuration", _imbueDuration);
		_imbueMeleeRange = ini.GetFloat("Imbue", "fMeleeRange", _imbueMeleeRange);
		_imbueMinDrop = ini.GetFloat("Imbue", "fMinDrop", _imbueMinDrop);
		_imbueHitCooldown = ini.GetFloat("Imbue", "fHitCooldown", _imbueHitCooldown);
		if (_imbueDuration < 0.25f) {
			_imbueDuration = 0.25f;
		}
		if (_imbueMeleeRange <= 0.0f) {
			_imbueMeleeRange = 240.0f;
		}
		if (_imbueMinDrop < 0.05f) {
			_imbueMinDrop = 0.05f;
		}
		if (_imbueHitCooldown < 0.05f) {
			_imbueHitCooldown = 0.05f;
		}

		_sawEnabled = ini.GetBool("Saw", "bEnabled", _sawEnabled);
		_sawHurtsCaster = ini.GetBool("Saw", "bHurtsCaster", _sawHurtsCaster);
		_sawMaxLive = static_cast<std::size_t>(ini.GetUInt("Saw", "uMaxLive", _sawMaxLive));
		_sawMass = ini.GetFloat("Saw", "fMass", _sawMass);
		_sawSpeed = ini.GetFloat("Saw", "fSpeed", _sawSpeed);
		_sawOmega = ini.GetFloat("Saw", "fOmega", _sawOmega);
		_sawRadius = ini.GetFloat("Saw", "fRadius", _sawRadius);
		_sawInertia = ini.GetFloat("Saw", "fInertiaScale", _sawInertia);
		_sawLife = ini.GetFloat("Saw", "fLifetime", _sawLife);
		_sawLaunchHeight = ini.GetFloat("Saw", "fLaunchHeight", _sawLaunchHeight);
		_sawSpread = ini.GetFloat("Saw", "fSpread", _sawSpread);
		_sawDrag = ini.GetFloat("Saw", "fDrag", _sawDrag);
		_sawSpinDrag = ini.GetFloat("Saw", "fSpinDrag", _sawSpinDrag);
		_sawEnergyToDamage = ini.GetFloat("Saw", "fEnergyToDamage", _sawEnergyToDamage);
		_sawEnergyToShove = ini.GetFloat("Saw", "fEnergyToShove", _sawEnergyToShove);
		_sawMaxDamage = ini.GetFloat("Saw", "fMaxDamage", _sawMaxDamage);
		_sawHitCooldown = ini.GetFloat("Saw", "fHitCooldown", _sawHitCooldown);
		_sawImpactStress = ini.GetFloat("Saw", "fImpactStress", _sawImpactStress);
		_sawGrindRate = ini.GetFloat("Saw", "fGrindRate", _sawGrindRate);
		_sawGrindStress = ini.GetFloat("Saw", "fGrindStress", _sawGrindStress);
		_sawRestitution = ini.GetFloat("Saw", "fRestitution", _sawRestitution);
		_sawPierceLoss = ini.GetFloat("Saw", "fPierceLoss", _sawPierceLoss);
		_sawBounces = static_cast<std::uint32_t>(
			ini.GetUInt("Saw", "uBounces", _sawBounces));
		_sawPierces = static_cast<std::uint32_t>(
			ini.GetUInt("Saw", "uPierces", _sawPierces));
		_sawClusterCount = static_cast<std::uint32_t>(
			ini.GetUInt("Saw", "uClusterCount", _sawClusterCount));
		_sawClusterSpread = ini.GetFloat("Saw", "fClusterSpread", _sawClusterSpread);
		_sawClusterLife = ini.GetFloat("Saw", "fClusterLifetime", _sawClusterLife);
		_sawBounceRange = ini.GetFloat("Saw", "fBounceRange", _sawBounceRange);
		_sawHomingRange = ini.GetFloat("Saw", "fHomingRange", _sawHomingRange);
		_sawHomingTurn = ini.GetFloat("Saw", "fHomingTurnRate", _sawHomingTurn);
		_sawOrbitRadius = ini.GetFloat("Saw", "fOrbitRadius", _sawOrbitRadius);
		_sawOrbitRate = ini.GetFloat("Saw", "fOrbitRate", _sawOrbitRate);
		_sawSpiralRadius = ini.GetFloat("Saw", "fSpiralRadius", _sawSpiralRadius);
		_sawSpiralRate = ini.GetFloat("Saw", "fSpiralRate", _sawSpiralRate);
		_sawPullRange = ini.GetFloat("Saw", "fPullRange", _sawPullRange);
		_sawPullForce = ini.GetFloat("Saw", "fPullForce", _sawPullForce);
		_sawPullDrain = ini.GetFloat("Saw", "fPullPotentialDrain", _sawPullDrain);
		_sawOverspinOmega = ini.GetFloat("Saw", "fOverspinOmega", _sawOverspinOmega);
		_sawOverspinFraction = ini.GetFloat("Saw", "fOverspinFraction", _sawOverspinFraction);
		_sawOverspinRadius = ini.GetFloat("Saw", "fOverspinRadius", _sawOverspinRadius);
		_sawPhaseDamage = ini.GetFloat("Saw", "fPhaseDamageScale", _sawPhaseDamage);
		_sawPhaseArcane = ini.GetFloat("Saw", "fPhaseArcaneCost", _sawPhaseArcane);
		_sawEntropyDurability = ini.GetFloat("Saw", "fEntropyDurability", _sawEntropyDurability);
		_sawEntropyDrain = ini.GetFloat("Saw", "fEntropyPotentialDrain", _sawEntropyDrain);
		_sawEntropyFieldLife = ini.GetFloat("Saw", "fEntropyFieldLife", _sawEntropyFieldLife);
		_sawRendPotential = ini.GetFloat("Saw", "fRendPotentialFraction", _sawRendPotential);
		_sawRendDamage = ini.GetFloat("Saw", "fRendDamageScale", _sawRendDamage);
		_sawBounceDamageStep = ini.GetFloat("Saw", "fBounceDamageStep", _sawBounceDamageStep);
		_sawEchoDelay = ini.GetFloat("Saw", "fEchoDelay", _sawEchoDelay);
		_sawEchoEnergy = ini.GetFloat("Saw", "fEchoEnergyFraction", _sawEchoEnergy);
		_sawSpinSoundOmega = ini.GetFloat("Saw", "fSpinSoundThreshold", _sawSpinSoundOmega);
		if (_sawMaxLive < 1) {
			_sawMaxLive = 1;
		}
		if (_sawMass <= 0.0f) {
			_sawMass = 24.0f;
		}
		if (_sawSpeed <= 0.0f) {
			_sawSpeed = 1600.0f;
		}
		if (_sawOmega < 0.0f) {
			_sawOmega = 0.0f;
		}
		if (_sawRadius <= 0.0f) {
			_sawRadius = 48.0f;
		}
		if (_sawInertia <= 0.0f) {
			_sawInertia = 1.0f;
		}
		if (_sawLife < 0.25f) {
			_sawLife = 0.25f;
		}
		_sawRestitution = std::clamp(_sawRestitution, 0.0f, 1.0f);
		_sawPierceLoss = std::clamp(_sawPierceLoss, 0.0f, 1.0f);
		if (_sawHitCooldown < 0.05f) {
			_sawHitCooldown = 0.05f;
		}
		if (_sawBounces < 1) {
			_sawBounces = 1;
		}
		if (_sawPierces < 1) {
			_sawPierces = 1;
		}
		if (_sawClusterCount < 2) {
			_sawClusterCount = 2;
		}
		_sawOverspinFraction = std::clamp(_sawOverspinFraction, 0.0f, 1.0f);
		_sawPhaseArcane = std::clamp(_sawPhaseArcane, 0.0f, 1.0f);
		_sawEntropyDurability = std::clamp(_sawEntropyDurability, 0.0f, 1.0f);
		_sawEntropyDrain = std::clamp(_sawEntropyDrain, 0.0f, 1.0f);
		_sawRendPotential = std::clamp(_sawRendPotential, 0.0f, 1.0f);
		_sawEchoEnergy = std::clamp(_sawEchoEnergy, 0.0f, 1.0f);
		if (_sawEchoDelay < 0.0f) {
			_sawEchoDelay = 0.0f;
		}

		_flailMass = ini.GetFloat("Flail", "fMass", _flailMass);
		_flailLength = ini.GetFloat("Flail", "fLength", _flailLength);
		_flailRadius = ini.GetFloat("Flail", "fRadius", _flailRadius);
		_flailPull = ini.GetFloat("Flail", "fPull", _flailPull);
		_flailDuration = ini.GetFloat("Flail", "fDuration", _flailDuration);
		_flailLaunchSpeed = ini.GetFloat("Flail", "fLaunchSpeed", _flailLaunchSpeed);
		_flailMaxSpeed = ini.GetFloat("Flail", "fMaxSpeed", _flailMaxSpeed);
		_flailSpawnOffset = ini.GetFloat("Flail", "fSpawnOffset", _flailSpawnOffset);
		_flailLaunchHeight = ini.GetFloat("Flail", "fLaunchHeight", _flailLaunchHeight);
		_flailGravity = ini.GetFloat("Flail", "fGravity", _flailGravity);
		_flailDamping = ini.GetFloat("Flail", "fDamping", _flailDamping);
		_flailSpinAccel = ini.GetFloat("Flail", "fSpinAccel", _flailSpinAccel);
		_flailSpinOnSights = ini.GetBool("Flail", "bSpinOnIronSights", _flailSpinOnSights);
		_flailRestitution = ini.GetFloat("Flail", "fRestitution", _flailRestitution);
		_flailHitCooldown = ini.GetFloat("Flail", "fHitCooldown", _flailHitCooldown);
		_flailMaxDamage = ini.GetFloat("Flail", "fMaxDamage", _flailMaxDamage);
		_flailJumpRange = ini.GetFloat("Flail", "fJumpRange", _flailJumpRange);
		_flailTrailRadius = ini.GetFloat("Flail", "fTrailRadius", _flailTrailRadius);
		_flailTrailInterval = ini.GetFloat("Flail", "fTrailInterval", _flailTrailInterval);
		_flailWrapPull = ini.GetFloat("Flail", "fWrapPull", _flailWrapPull);
		_flailSingularityBonus = ini.GetFloat("Flail", "fSingularityBonus", _flailSingularityBonus);
		_flailHurtsCaster = ini.GetBool("Flail", "bHurtsCaster", _flailHurtsCaster);
		_flailImpactExpl = ini.GetString("Flail", "sImpactExplosion", _flailImpactExpl);

		if (_flailMass <= 0.0f) {
			REX::WARN("[Config] Flail fMass must be > 0; got {}. Using 160.", _flailMass);
			_flailMass = 160.0f;
		}
		if (_flailLength <= 0.0f) {
			REX::WARN("[Config] Flail fLength must be > 0; got {}. Using 520.", _flailLength);
			_flailLength = 520.0f;
		}
		if (_flailRadius <= 0.0f) {
			_flailRadius = 70.0f;
		}
		if (_flailDuration <= 0.0f) {
			_flailDuration = 10.0f;
		}
		_flailMaxSpeed = std::max(_flailMaxSpeed, _flailLaunchSpeed);
		_flailRestitution = std::clamp(_flailRestitution, 0.0f, 1.0f);
		if (_flailHitCooldown < 0.05f) {
			_flailHitCooldown = 0.05f;
		}
		if (_flailTrailInterval < 0.05f) {
			_flailTrailInterval = 0.45f;
		}
		_flailPull = std::max(0.0f, _flailPull);
		_flailSingularityBonus = std::max(1.0f, _flailSingularityBonus);

		// Reeling dispatches one Papyrus impulse per link per interval, so a
		// zero interval would mean one dispatch per link per frame.
		if (_reelInterval < 0.05f) {
			REX::WARN("[Config] fReelInterval must be >= 0.05; got {}. Using 0.1.", _reelInterval);
			_reelInterval = 0.1f;
		}
		if (_reelMaxSpeed <= 0.0f) {
			_reelMaxSpeed = _chainMaxSpeed;
		}

		_rankAV = ini.GetString("Conduit", "sRankActorValue", _rankAV);
		_playerRankOverride = static_cast<std::uint32_t>(std::min<std::uint64_t>(
			ini.GetUInt("Conduit", "uPlayerRankOverride", 0), std::numeric_limits<std::uint32_t>::max()));
		_enforceCapacity = ini.GetBool("Conduit", "bEnforceCapacity", _enforceCapacity);
		_enforceNodeCap = ini.GetBool("Conduit", "bEnforceNodeCap", _enforceNodeCap);
		_nodeCeiling = static_cast<std::uint32_t>(ini.GetUInt("Conduit", "uNodeCeiling", _nodeCeiling));
		if (_nodeCeiling < 1) {
			REX::WARN("[Config] uNodeCeiling must be >= 1; got {}. Using 12.", _nodeCeiling);
			_nodeCeiling = 12;
		}

		if (const auto raw = ini.GetString("Conduit", "sRankMaxNodes", std::string{}); !raw.empty()) {
			std::vector<std::uint32_t> parsed;
			std::size_t                at = 0;
			while (at <= raw.size()) {
				const auto comma = raw.find(',', at);
				const auto piece = raw.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
				std::uint32_t value = 0;
				if (ReadUInt32(piece, value, "sRankMaxNodes", "rank max nodes")) {
					parsed.push_back(std::max<std::uint32_t>(1, value));
				}
				if (comma == std::string::npos) {
					break;
				}
				at = comma + 1;
			}
			if (parsed.empty()) {
				REX::WARN("[Config] sRankMaxNodes parsed to nothing; keeping the defaults.");
			} else {
				_rankMaxNodes = std::move(parsed);
			}
		}
		for (auto& n : _rankMaxNodes) {
			n = std::min(n, _nodeCeiling);
		}

		// One comma-separated list rather than fCapacityRank1..5, so adding a
		// rank is an edit rather than a new key the plugin has to learn.
		if (const auto raw = ini.GetString("Conduit", "sRankCapacities", std::string{}); !raw.empty()) {
			std::vector<float> parsed;
			std::size_t        at = 0;
			while (at <= raw.size()) {
				const auto comma = raw.find(',', at);
				const auto piece = raw.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
				float      value = 0.0f;
				if (ReadFloat(piece, value, "sRankCapacities", "rank capacity")) {
					parsed.push_back(value);
				}
				if (comma == std::string::npos) {
					break;
				}
				at = comma + 1;
			}
			// A malformed list must not leave the Conduit with no ranks at all,
			// which would make every loadout over budget.
			if (parsed.empty()) {
				REX::WARN("[Config] sRankCapacities parsed to nothing; keeping the defaults.");
			} else {
				_rankCapacities = std::move(parsed);
			}
		}

		// Capacity that falls with rank would mean a better Conduit holding a
		// smaller spell. Sorting is friendlier than refusing the list, and the
		// warning still says something was wrong.
		for (std::size_t i = 1; i < _rankCapacities.size(); ++i) {
			if (_rankCapacities[i] < _rankCapacities[i - 1]) {
				REX::WARN("[Config] sRankCapacities is not ascending; sorting it.");
				std::sort(_rankCapacities.begin(), _rankCapacities.end());
				break;
			}
		}

		_dualEnabled = ini.GetBool("DualCast", "bEnabled", _dualEnabled);
		_modifierKey = static_cast<std::uint32_t>(ini.GetUInt("DualCast", "uModifierKey", _modifierKey));
		_switchKey = static_cast<std::uint32_t>(ini.GetUInt("DualCast", "uSwitchKey", _switchKey));
		_suppressSwitchKey = ini.GetBool("DualCast", "bSuppressSwitchKey", _suppressSwitchKey);
		_fusionHold = ini.GetFloat("DualCast", "fHoldSeconds", _fusionHold);
		_tapSeconds = ini.GetFloat("DualCast", "fTapSeconds", _tapSeconds);
		_fusionCapacityBonus = ini.GetFloat("DualCast", "fCapacityBonus", _fusionCapacityBonus);
		_minFusionRank = static_cast<std::uint32_t>(ini.GetUInt("DualCast", "uMinRank", _minFusionRank));
		_fusionEssencePerCapacity = ini.GetFloat("DualCast", "fEssencePerCapacity", _fusionEssencePerCapacity);
		_fusionAmmoCost = static_cast<std::uint32_t>(ini.GetUInt("DualCast", "uAmmoCost", _fusionAmmoCost));

		// A bonus below 1.0 would give a fused cast less room than either
		// loadout alone, so fusing would be strictly worse than not.
		if (_fusionCapacityBonus < 1.0f) {
			REX::WARN(
				"[Config] DualCast fCapacityBonus must be >= 1.0; got {}. Using 1.0.",
				_fusionCapacityBonus);
			_fusionCapacityBonus = 1.0f;
		}
		// Zero would fuse on the lightest brush of the modifier, which is the
		// one thing the hold is there to prevent.
		_fusionHold = std::max(_fusionHold, 0.05f);
		_tapSeconds = std::max(_tapSeconds, 0.05f);

		_spellPagesEnabled = ini.GetBool("SpellPages", "bEnabled", _spellPagesEnabled);
		_suppressPageKeys = ini.GetBool("SpellPages", "bSuppressPageKeys", _suppressPageKeys);
		_pageKeyUp = static_cast<std::uint32_t>(ini.GetUInt("SpellPages", "uDirUp", _pageKeyUp));
		_pageKeyLeft = static_cast<std::uint32_t>(ini.GetUInt("SpellPages", "uDirLeft", _pageKeyLeft));
		_pageKeyDown = static_cast<std::uint32_t>(ini.GetUInt("SpellPages", "uDirDown", _pageKeyDown));
		_pageKeyRight = static_cast<std::uint32_t>(ini.GetUInt("SpellPages", "uDirRight", _pageKeyRight));
		_pageBankOffense = static_cast<std::size_t>(ini.GetUInt("SpellPages", "uPageA", static_cast<std::uint32_t>(_pageBankOffense)));
		_pageBankUtility = static_cast<std::size_t>(ini.GetUInt("SpellPages", "uPageB", static_cast<std::uint32_t>(_pageBankUtility)));
		_pageBankChaos = static_cast<std::size_t>(ini.GetUInt("SpellPages", "uPageC", static_cast<std::uint32_t>(_pageBankChaos)));
		_pageBankOffense = std::min(_pageBankOffense, static_cast<std::size_t>(7));
		_pageBankUtility = std::min(_pageBankUtility, static_cast<std::size_t>(7));
		_pageBankChaos = std::min(_pageBankChaos, static_cast<std::size_t>(7));
		_pageOxygenTax = ini.GetBool("SpellPages", "bOxygenTax", _pageOxygenTax);
		_pageSwapO2 = ini.GetFloat("SpellPages", "fSwapO2", _pageSwapO2);
		_pageRapidSwapO2 = ini.GetFloat("SpellPages", "fRapidSwapO2", _pageRapidSwapO2);
		_pageMidCastSwapO2 = ini.GetFloat("SpellPages", "fMidCastSwapO2", _pageMidCastSwapO2);
		_pageInstabilitySwapO2 = ini.GetFloat("SpellPages", "fInstabilitySwapO2", _pageInstabilitySwapO2);
		_pageChaosSwapO2 = ini.GetFloat("SpellPages", "fChaosSwapO2", _pageChaosSwapO2);
		_pageLoadSwapO2 = ini.GetFloat("SpellPages", "fLoadSwapO2", _pageLoadSwapO2);
		_pageHydraSwapO2 = ini.GetFloat("SpellPages", "fHydraSwapO2", _pageHydraSwapO2);
		_pageClusterSwapO2 = ini.GetFloat("SpellPages", "fClusterSwapO2", _pageClusterSwapO2);
		_pageSeekingSwapO2 = ini.GetFloat("SpellPages", "fSeekingSwapO2", _pageSeekingSwapO2);
		_pageGrenadeSwapO2 = ini.GetFloat("SpellPages", "fGrenadeSwapO2", _pageGrenadeSwapO2);
		_pageSplitterSwapO2 = ini.GetFloat("SpellPages", "fSplitterSwapO2", _pageSplitterSwapO2);
		_pageMagmaSwapO2 = ini.GetFloat("SpellPages", "fMagmaSwapO2", _pageMagmaSwapO2);
		_pageGravityMatrixSwapO2 = ini.GetFloat(
			"SpellPages", "fGravityMatrixSwapO2", _pageGravityMatrixSwapO2);
		_pageSpirallySwapO2 = ini.GetFloat("SpellPages", "fSpirallySwapO2", _pageSpirallySwapO2);
		_pageTwiningSwapO2 = ini.GetFloat("SpellPages", "fTwiningSwapO2", _pageTwiningSwapO2);
		_pageEnergyLeachSwapO2 = ini.GetFloat(
			"SpellPages", "fEnergyLeachSwapO2", _pageEnergyLeachSwapO2);
		_pageShadowphaseSwapO2 = ini.GetFloat(
			"SpellPages", "fShadowphaseSwapO2", _pageShadowphaseSwapO2);
		_pageRapidWindow = ini.GetFloat("SpellPages", "fRapidWindow", _pageRapidWindow);
		_pageStrainedO2 = ini.GetFloat("SpellPages", "fStrainedO2", _pageStrainedO2);
		_pageHypoxicO2 = ini.GetFloat("SpellPages", "fHypoxicO2", _pageHypoxicO2);
		_pageCriticalO2 = ini.GetFloat("SpellPages", "fCriticalO2", _pageCriticalO2);
		_pageLockoutRelease = ini.GetFloat("SpellPages", "fLockoutRelease", _pageLockoutRelease);
		_pageStrainedDelay = ini.GetFloat("SpellPages", "fStrainedDelay", _pageStrainedDelay);
		_pageHypoxicDelay = ini.GetFloat("SpellPages", "fHypoxicDelay", _pageHypoxicDelay);
		_pageStrainedInstability = ini.GetFloat("SpellPages", "fStrainedInstability", _pageStrainedInstability);
		_pageHypoxicInstability = ini.GetFloat("SpellPages", "fHypoxicInstability", _pageHypoxicInstability);
		_pageCriticalInstability = ini.GetFloat("SpellPages", "fCriticalInstability", _pageCriticalInstability);
		_pageHypoxicEssenceMul = ini.GetFloat("SpellPages", "fHypoxicEssenceMul", _pageHypoxicEssenceMul);
		_pageCriticalEssenceMul = ini.GetFloat("SpellPages", "fCriticalEssenceMul", _pageCriticalEssenceMul);
		_pageCriticalSpeed = ini.GetFloat("SpellPages", "fCriticalSpeed", _pageCriticalSpeed);
		_pageCueSeconds = ini.GetFloat("SpellPages", "fCueSeconds", _pageCueSeconds);
		_pageBlackoutSeconds = ini.GetFloat("SpellPages", "fBlackoutSeconds", _pageBlackoutSeconds);
		_pageSwapO2 = std::clamp(_pageSwapO2, 0.0f, 0.08f);
		_pageRapidSwapO2 = std::clamp(_pageRapidSwapO2, 0.0f, 0.08f);
		_pageMidCastSwapO2 = std::clamp(_pageMidCastSwapO2, 0.0f, 0.08f);
		_pageInstabilitySwapO2 = std::clamp(_pageInstabilitySwapO2, 0.0f, 0.08f);
		_pageChaosSwapO2 = std::clamp(_pageChaosSwapO2, 0.0f, 0.12f);
		_pageLoadSwapO2 = std::clamp(_pageLoadSwapO2, 0.0f, 0.08f);
		_pageHydraSwapO2 = std::clamp(_pageHydraSwapO2, 0.0f, 0.04f);
		_pageClusterSwapO2 = std::clamp(_pageClusterSwapO2, 0.0f, 0.04f);
		_pageSeekingSwapO2 = std::clamp(_pageSeekingSwapO2, 0.0f, 0.04f);
		_pageGrenadeSwapO2 = std::clamp(_pageGrenadeSwapO2, 0.0f, 0.04f);
		_pageSplitterSwapO2 = std::clamp(_pageSplitterSwapO2, 0.0f, 0.04f);
		_pageMagmaSwapO2 = std::clamp(_pageMagmaSwapO2, 0.0f, 0.04f);
		_pageGravityMatrixSwapO2 = std::clamp(_pageGravityMatrixSwapO2, 0.0f, 0.08f);
		_pageSpirallySwapO2 = std::clamp(_pageSpirallySwapO2, 0.0f, 0.04f);
		_pageTwiningSwapO2 = std::clamp(_pageTwiningSwapO2, 0.0f, 0.04f);
		_pageEnergyLeachSwapO2 = std::clamp(_pageEnergyLeachSwapO2, 0.0f, 0.04f);
		_pageShadowphaseSwapO2 = std::clamp(_pageShadowphaseSwapO2, 0.0f, 0.04f);
		_pageRapidWindow = std::clamp(_pageRapidWindow, 0.016f, 0.25f);
		_pageStrainedO2 = std::clamp(_pageStrainedO2, 0.50f, 0.95f);
		_pageHypoxicO2 = std::clamp(_pageHypoxicO2, 0.20f, 0.60f);
		_pageCriticalO2 = std::clamp(_pageCriticalO2, 0.02f, 0.30f);
		if (_pageHypoxicO2 >= _pageStrainedO2) {
			_pageHypoxicO2 = _pageStrainedO2 - 0.05f;
		}
		if (_pageCriticalO2 >= _pageHypoxicO2) {
			_pageCriticalO2 = _pageHypoxicO2 - 0.05f;
		}
		_pageLockoutRelease = std::clamp(
			_pageLockoutRelease, _pageCriticalO2 + 0.02f, _pageHypoxicO2);
		_pageStrainedDelay = std::clamp(_pageStrainedDelay, 0.0f, 0.12f);
		_pageHypoxicDelay = std::clamp(_pageHypoxicDelay, 0.0f, 0.16f);
		_pageStrainedInstability = std::clamp(_pageStrainedInstability, 0.0f, 0.40f);
		_pageHypoxicInstability = std::clamp(_pageHypoxicInstability, 0.0f, 0.60f);
		_pageCriticalInstability = std::clamp(_pageCriticalInstability, 0.0f, 0.80f);
		_pageHypoxicEssenceMul = std::clamp(_pageHypoxicEssenceMul, 1.0f, 2.0f);
		_pageCriticalEssenceMul = std::clamp(_pageCriticalEssenceMul, 1.0f, 2.5f);
		_pageCriticalSpeed = std::clamp(_pageCriticalSpeed, 0.40f, 1.0f);
		_pageCueSeconds = std::clamp(_pageCueSeconds, 0.40f, 6.0f);
		_pageBlackoutSeconds = std::clamp(_pageBlackoutSeconds, 0.0f, 2.0f);

		_overheatEnabled = ini.GetBool("Overheat", "bEnabled", _overheatEnabled);
		_heatPerCapacity = ini.GetFloat("Overheat", "fHeatPerCapacity", _heatPerCapacity);
		_normalHeatFraction = ini.GetFloat("Overheat", "fNormalHeatFraction", _normalHeatFraction);
		_maxHeat = ini.GetFloat("Overheat", "fMaxHeat", _maxHeat);
		_heatDecay = ini.GetFloat("Overheat", "fDecayPerSecond", _heatDecay);
		_heatDecayDelay = ini.GetFloat("Overheat", "fDecayDelay", _heatDecayDelay);
		_searFraction = ini.GetFloat("Overheat", "fSearFraction", _searFraction);
		_searDamage = ini.GetFloat("Overheat", "fSearDamagePerSecond", _searDamage);
		_overheatDamage = ini.GetFloat("Overheat", "fOverheatDamage", _overheatDamage);
		_restartFraction = ini.GetFloat("Overheat", "fRestartFraction", _restartFraction);
		_instabilityThreshold = ini.GetFloat("Overheat", "fInstabilityThreshold", _instabilityThreshold);
		_instabilityAtCapacity = ini.GetFloat("Overheat", "fInstabilityAtCapacity", _instabilityAtCapacity);
		_misfireHeat = ini.GetFloat("Overheat", "fMisfireHeat", _misfireHeat);

		// A zero ceiling would trip the Conduit on its first cast and never let
		// it restart, since the restart line is a fraction of the ceiling.
		if (_maxHeat <= 0.0f) {
			REX::WARN("[Config] Overheat fMaxHeat must be > 0; got {}. Using 100.", _maxHeat);
			_maxHeat = 100.0f;
		}
		_normalHeatFraction = std::clamp(_normalHeatFraction, 0.0f, 1.0f);
		_searFraction = std::clamp(_searFraction, 0.0f, 1.0f);
		// At 1.0 the Conduit could never restart: it would have to cool to the
		// very line that tripped it.
		_restartFraction = std::clamp(_restartFraction, 0.0f, 0.95f);
		_instabilityThreshold = std::clamp(_instabilityThreshold, 0.0f, 1.0f);
		_instabilityAtCapacity = std::clamp(_instabilityAtCapacity, 0.0f, 1.0f);
		// Heat that never falls means one overheat ends the Conduit for the
		// rest of the save.
		if (_heatDecay <= 0.0f && _overheatEnabled) {
			REX::WARN("[Config] Overheat fDecayPerSecond must be > 0; got {}. Using 7.", _heatDecay);
			_heatDecay = 7.0f;
		}

		_impactEnabled = ini.GetBool("Impact", "bEnabled", _impactEnabled);
		_impactTrackSeconds = ini.GetFloat("Impact", "fTrackSeconds", _impactTrackSeconds);
		_impactMinSpeed = ini.GetFloat("Impact", "fMinSpeed", _impactMinSpeed);
		_impactDecelFraction = ini.GetFloat("Impact", "fDecelFraction", _impactDecelFraction);
		_impactMaxDamage = ini.GetFloat("Impact", "fMaxDamage", _impactMaxDamage);
		_impactRadius = ini.GetFloat("Impact", "fRadius", _impactRadius);
		_impactTransferShare = ini.GetFloat("Impact", "fTransferShare", _impactTransferShare);
		_impactFallShare = ini.GetFloat("Impact", "fFallShare", _impactFallShare);
		_impactTeleportDistance = ini.GetFloat("Impact", "fTeleportDistance", _impactTeleportDistance);
		_impactHurtsCaster = ini.GetBool("Impact", "bHurtsCaster", _impactHurtsCaster);

		// A fraction of 1.0 or more would fire on the first sample, since a body
		// is always travelling at no more than its own peak speed.
		_impactDecelFraction = std::clamp(_impactDecelFraction, 0.05f, 0.95f);
		_impactTransferShare = std::clamp(_impactTransferShare, 0.0f, 1.0f);
		_impactFallShare = std::clamp(_impactFallShare, 0.0f, 1.0f);
		if (_impactTrackSeconds <= 0.0f) {
			_impactTrackSeconds = 4.0f;
		}

		REX::INFO(
			"[Config] loaded: enabled={} av='{}' max={} regen/s={} strain={}",
			_enabled,
			_essenceAV,
			_maxEssence,
			_regenPerSecond,
			_castStrain);

		// Spell DB (tools/spell_db.py pack) before the rune tables read it.
		g_compareSpellDB = ini.GetBool("SpellDB", "bCompareIni", true);
		SpellDB::Load(
			ini.GetBool("SpellDB", "bEnabled", true),
			static_cast<int>(ini.GetInt("SpellDB", "iThreads", 0)));
		NativeCast::Configure(ini.GetBool("SpellDB", "bNativeCast", true));
		{
			const auto testRune = ini.GetString("SpellDB", "sTestRuntimeSpell", "");
			const auto testProjectile = ini.GetString("SpellDB", "sTestProjectile", "");
			SpellForms::Settings pool;
			pool.poolSize = static_cast<std::size_t>((std::max)(std::int64_t{ 8 }, ini.GetInt("SpellDB", "iActivePool", 128)));
			pool.hardCap = static_cast<std::size_t>((std::max)(std::int64_t{ 0 }, ini.GetInt("SpellDB", "iPoolHardCap", 0)));
			pool.reuseMargin = ini.GetFloat("SpellDB", "fReuseMargin", 10.0f);
			pool.runtimeSpells = ini.GetBool("SpellDB", "bRuntimeSpells", true);
			const auto genericTemplate = ini.GetString("SpellDB", "sGenericTemplate", "Arc_Spell_Emberlance");
			pool.genericTemplate = genericTemplate;
			pool.testRune = testRune;
			pool.testCast = ini.GetBool("SpellDB", "bTestRuntimeCast", false);
			pool.testProjectile = testProjectile;
			pool.starbornPower = ini.GetBool("SpellDB", "bCountAsStarbornPower", false);
			const auto testPerk = ini.GetString("SpellDB", "sTestPerk", "");
			pool.testPerk = testPerk;
			const auto testDelivery = ini.GetString("SpellDB", "sTestDelivery", "");
			pool.testDelivery = testDelivery;
			SpellForms::Install(pool);
		}

		LoadForms();
		LoadElements();
		LoadShotPatches();
		LoadPartMods();
		LoadEssenceSources();
		LoadModifiers();
		LoadTriggers();
		LoadRecordTweaks();

		// The whole point of the axis model is that the spell space is the
		// product of the axes, so log it -- it is the quickest sanity check that
		// a config edit did what the author expected.
		const auto combos = static_cast<std::uint64_t>(_forms.size()) *
		                    (_elements.empty() ? 1u : _elements.size()) *
		                    (_triggers.empty() ? 1u : _triggers.size() + 1u);
		REX::INFO(
			"[Config] spell space: {} form(s) x {} element(s) x {} trigger option(s) = {} base combination(s), "
			"before {} modifier(s) across {} slot(s).",
			_forms.size(),
			_elements.size(),
			_triggers.size() + 1,
			combos,
			_modifiers.size(),
			_modifierSlots);

		ConvertLegacyUnits();
	}

	// Keys below were authored in legacy units (70 per metre) and their INI
	// comments still say so. World positions and Havok are metres, so each is
	// divided once here; modules then work in metres and m/s throughout.
	// Keys documented as metres (the old "plugin x70" ones) are not listed.
	void Config::ConvertLegacyUnits()
	{
		if (_legacyUnitsConverted) {
			return;
		}
		_legacyUnitsConverted = true;

		for (float* v : {
			     // [Motion]: carried-body integrator (u/s, u/s^2, u).
			     &_motionGravity, &_motionMinSpeed, &_motionMaxSpeed, &_motionMaxStep,
			     &_motionStopTolerance, &_motionShoveSpeed,
			     // [ChargedRunes]
			     &_chargedRunesBurstRadius,
			     // [Chain] / [Tether] speed caps (u/s)
			     &_chainMaxSpeed, &_reelMaxSpeed,
			     // [Impact]
			     &_impactTeleportDistance,
			     // [ArcingBolt]
			     &_arcingBoltLaunchHeight, &_arcingBoltSpeed, &_arcingBoltRadius, &_arcingBoltConeRange, &_arcingBoltHarvestRadius, &_arcingBoltOverloadRadius, &_arcingBoltLodDistance,
			     // [Frostwall]
			     &_frostwallLaunchHeight, &_frostwallSeedSpeed, &_frostwallSeedRadius, &_frostwallGravity, &_frostwallGroundDrop, &_frostwallShardSpeed, &_frostwallShardRadius,
			     // [ElectricCharge]
			     &_electricChargeLaunchHeight, &_electricChargeNoiseAmp,
			     // [CatchProjectile] / [ReflectEnergy] momentum (kg u/s)
			     &_catchProjectileMomentumLimit, &_reflectEnergyMomentumThreshold,
			     // [Mortar]
			     &_mortarMinRange, &_mortarMaxRange, &_mortarBaseApex, &_mortarMaxApex, &_mortarObstacleStep, &_mortarColumnHeight, &_mortarSplashRadius, &_mortarClearRadius,
			     // [NeedleShower]
			     &_needleShowerLaunchHeight,
			     // [LobbingGrenade] / [Magma]
			     &_lobbingGrenadeProximityRange, &_magmaGroundDrop,
			     // [Portal]
			     &_portalLaunchHeight, &_portalRadius, &_portalEjectSpeed,
			     // [Spirally]
			     &_spirallyRadius,
		     }) {
			*v = FromLegacyUnits(*v);
		}

		// Kinetic energy is m v^2; v is now 70x smaller, so the KE->PE
		// coefficient scales by 70^2 to keep the tuned balance.
		constexpr float kEnergyScale = kLegacyUnitsPerMetre * kLegacyUnitsPerMetre;
		_energyLeachKineticToPE *= kEnergyScale;
		_fluxEnergyToDamage *= kEnergyScale;  // Flux bolt KE from profile speeds
		_fluxEnergyToShove *= kEnergyScale;
	}

	const ShotPatchDef* Config::FindShotPatch(std::string_view a_name) const
	{
		if (a_name.empty()) {
			return nullptr;
		}
		for (const auto& patch : _shotPatches) {
			if (patch.displayName == a_name) {
				return &patch;
			}
		}
		return nullptr;
	}

	const PartModDef* Config::FindPartMod(std::string_view a_editorID) const
	{
		if (a_editorID.empty()) {
			return nullptr;
		}
		for (const auto& row : _partMods) {
			if (row.editorID == a_editorID) {
				return &row;
			}
		}
		return nullptr;
	}

	bool Config::IsConductorStreamEditorID(std::string_view a_id) const noexcept
	{
		return !a_id.empty() && a_id == _conductorEditorID;
	}

	bool Config::IsVoltspikeEditorID(std::string_view a_id) const noexcept
	{
		return !a_id.empty() && a_id == _voltspikeEditorID;
	}

	bool Config::IsArcingBoltEditorID(std::string_view a_id) const noexcept
	{
		return !a_id.empty() && a_id == _arcingBoltEditorID;
	}

	bool Config::IsFrostwallEditorID(std::string_view a_id) const noexcept
	{
		return !a_id.empty() && a_id == _frostwallEditorID;
	}

	bool Config::KnowsSpell(std::string_view a_editorID) const
	{
		if (a_editorID.empty()) {
			return false;
		}
		for (const auto& f : _forms) {
			if (f.spellEditorID == a_editorID) {
				return true;
			}
		}
		for (const auto& e : _elements) {
			if (e.payloadSpellEditorID == a_editorID) {
				return true;
			}
		}
		for (const auto& m : _modifiers) {
			if (m.addSpellEditorID == a_editorID || m.overrideSpellEditorID == a_editorID) {
				return true;
			}
		}
		return false;
	}

	void Config::AppendForm(FormDef a_def)
	{
		if (a_def.spellEditorID.empty() || KnowsSpell(a_def.spellEditorID)) {
			return;
		}
		if (a_def.lifeSeconds < 0.25f) {
			a_def.lifeSeconds = _defaultFormLife;
		}
		_forms.push_back(std::move(a_def));
	}

	const FormDef* Config::FindFormByEditorID(std::string_view a_editorID) const
	{
		if (a_editorID.empty()) {
			return nullptr;
		}
		for (const auto& f : _forms) {
			if (f.spellEditorID == a_editorID) {
				return &f;
			}
		}
		return nullptr;
	}

	float Config::FormLifeSeconds(std::string_view a_editorID) const
	{
		if (const auto* form = FindFormByEditorID(a_editorID)) {
			return form->lifeSeconds >= 0.25f ? form->lifeSeconds : _defaultFormLife;
		}
		return _defaultFormLife;
	}

	float Config::FormLifeSeconds(const RE::SpellItem* a_spell) const
	{
		if (!a_spell) {
			return _defaultFormLife;
		}
		// The engine drops SPEL EditorIDs (GetFormEditorID returns ""), so fall
		// back to the plugin index; it also answers for runtime copies (alias).
		const char*      raw = SpellForms::ProfileEditorID(a_spell);
		std::string_view edid = raw ? raw : "";
		if (edid.empty()) {
			edid = SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>(a_spell->GetFormID()));
		}
		if (edid.empty()) {
			return _defaultFormLife;
		}
		return FormLifeSeconds(edid);
	}

	void Config::AppendElement(ElementDef a_def)
	{
		if (a_def.payloadSpellEditorID.empty() || KnowsSpell(a_def.payloadSpellEditorID)) {
			return;
		}
		_elements.push_back(std::move(a_def));
	}

	void Config::AppendModifier(ModifierDef a_def)
	{
		if (a_def.displayName == "Thornbear Split Quills" || a_def.displayName == "Thornbear Barbed Hide" ||
			a_def.displayName == "Thornbear Stampede") {
			if (std::ranges::none_of(_modifiers,[&](const auto& m){return m.displayName == a_def.displayName;}))
				_modifiers.push_back(std::move(a_def));
			return;
		}
		if (a_def.addSpellEditorID.empty() && a_def.overrideSpellEditorID.empty()) {
			return;
		}
		if (!a_def.addSpellEditorID.empty() && KnowsSpell(a_def.addSpellEditorID)) {
			return;
		}
		_modifiers.push_back(std::move(a_def));
	}

	std::uint32_t Config::ConduitVisualShader(std::string_view a_material) const
	{
		std::string key{ a_material };
		std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) {
			return static_cast<char>(std::tolower(c));
		});
		std::string edid = _conduitVisualDefaultShader;
		if (const auto it = _conduitVisualShaders.find(key); it != _conduitVisualShaders.end()) {
			edid = it->second;
		}
		if (edid.empty()) {
			return 0;
		}
		if (auto* form = SFCF::Forms::ByEditorID(edid.c_str())) {
			return form->GetFormID();
		}
		return 0;
	}
}
