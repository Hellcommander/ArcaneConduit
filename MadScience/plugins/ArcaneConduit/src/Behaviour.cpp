#include "Behaviour.h"

#include "Config.h"
#include "ImportedSpellRuntime.h"
#include "SpellGrid.h"
#include "CraftPayload.h"
#include "Targeting.h"

#include "RE/S/SpellItem.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace ARC::Behaviour
{
	namespace
	{
		struct Entry
		{
			std::optional<Kind>  kind;
			std::optional<float> fullSeconds;
			std::optional<float> minPower;
		};

		Entry                                  g_default{ Kind::Charge, 0.5f, 0.3f };
		std::unordered_map<int, Entry>         g_kinds;    // per Kind
		std::unordered_map<std::string, Entry> g_schools;  // school name
		std::unordered_map<std::string, Entry> g_spells;   // EditorID or rune name
		std::unordered_map<std::string, Kind>  g_catalog;
		bool                                   g_loaded{ false };

		[[nodiscard]] std::optional<Kind> ParseKind(const std::string& a_text)
		{
			std::string t = a_text;
			std::ranges::transform(t, t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (t == "tap") return Kind::Tap;
			if (t == "charge") return Kind::Charge;
			if (t == "channel") return Kind::Channel;
			if (t == "self") return Kind::Self;
			if (t == "place") return Kind::Place;
			return std::nullopt;
		}

		[[nodiscard]] Entry ParseEntry(const nlohmann::json& a_obj)
		{
			Entry e;
			if (!a_obj.is_object()) {
				return e;
			}
			if (a_obj.contains("kind") && a_obj["kind"].is_string()) {
				e.kind = ParseKind(a_obj["kind"].get<std::string>());
			}
			if (a_obj.contains("full") && a_obj["full"].is_number()) {
				e.fullSeconds = std::clamp(a_obj["full"].get<float>(), 0.05f, 10.0f);
			}
			if (a_obj.contains("minPower") && a_obj["minPower"].is_number()) {
				e.minPower = std::clamp(a_obj["minPower"].get<float>(), 0.0f, 1.0f);
			}
			return e;
		}

		[[nodiscard]] std::filesystem::path PluginFolder()
		{
			wchar_t buf[MAX_PATH]{};
			HMODULE self = nullptr;
			if (!GetModuleHandleExW(
					GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
					reinterpret_cast<LPCWSTR>(&PluginFolder),
					&self) ||
				!GetModuleFileNameW(self, buf, MAX_PATH)) {
				return {};
			}
			return std::filesystem::path(buf).parent_path();
		}

		// A hold module reads the attack button after the cast: the trigger must fire on press.
		[[nodiscard]] const char* HoldOwner(RE::SpellItem* a_spell)
		{
			using namespace Targeting;
			if (IsConductorStreamSpell(a_spell)) return "Conductor Stream";
			if (IsDragonBreathSpell(a_spell)) return "Dragon Breath";
			if (IsElectricChargeSpell(a_spell)) return "Electric Charge";
			if (IsFluxSpell(a_spell) && std::string_view(FluxRuntime::ModeName(a_spell)) == "beam") return "Flux beam";
			if (IsFlameLanceSpell(a_spell)) return "Flame Lance";
			if (IsFlightSpell(a_spell)) return "Flight release tracking";
			if (IsFloraSpell(a_spell)) return "Flora";
			if (IsNeedleShowerSpell(a_spell)) return "Needle Shower";
			if (IsShrinkwarpSpell(a_spell)) return "Shrinkwarp";
			if (IsVineOrbSpell(a_spell)) return "Vine Orb";
			if (IsWaveSpell(a_spell) && !a_spell->HasKeywordString(kPulseKeyword)) return "Wave";
			return nullptr;
		}

		[[nodiscard]] const char* SelfOwner(RE::SpellItem* a_spell)
		{
			using namespace Targeting;
			if (IsFluxSpell(a_spell)) {
				const std::string_view mode = FluxRuntime::ModeName(a_spell);
				if (mode == "ward" || mode == "cloak") return "Flux ward/cloak";
			}
			if (IsWardSpell(a_spell)) return "ward";
			if (IsCloakSpell(a_spell)) return "cloak";
			if (IsSelfSpell(a_spell)) return "self";
			return nullptr;
		}

		[[nodiscard]] const char* PlaceOwner(RE::SpellItem* a_spell)
		{
			using namespace Targeting;
			if (IsFluxSpell(a_spell)) {
				const std::string_view mode = FluxRuntime::ModeName(a_spell);
				if (mode == "field" || mode == "bloom" || mode == "summon") return "Flux field/bloom/summon";
			}
			if (IsGlyphSpell(a_spell)) return "glyph";
			if (IsWatchRuneSpell(a_spell)) return "watch rune";
			if (IsWellSpell(a_spell)) return "well";
			if (IsFieldSpell(a_spell)) return "field";
			if (IsFrostwallSpell(a_spell)) return "frost wall";
			if (IsPortalSpell(a_spell)) return "portal";
			if (IsLatticeSpell(a_spell)) return "lattice";
			if (IsDeviceSpell(a_spell) && !a_spell->HasKeywordString(kDroneKeyword)) return "device";
			if (IsStakeSpell(a_spell) || IsLaneSpell(a_spell)) return "emplacement";
			return nullptr;
		}

		void Fill(Resolved& a_out, const Entry& a_entry)
		{
			if (a_entry.fullSeconds) {
				a_out.fullSeconds = *a_entry.fullSeconds;
			}
			if (a_entry.minPower) {
				a_out.minPower = *a_entry.minPower;
			}
		}

		[[nodiscard]] const Entry* Find(const std::unordered_map<std::string, Entry>& a_map, const std::string& a_key)
		{
			if (a_key.empty()) {
				return nullptr;
			}
			const auto it = a_map.find(a_key);
			return it == a_map.end() ? nullptr : &it->second;
		}
	}

	Aura AuraOf(RE::SpellItem* a_spell)
	{
		if (!a_spell) return Aura::None;
		// A secondary ward keyword on a mine, fence or marked surface is not a caster aura.
		if (Targeting::IsFieldSpell(a_spell) || Targeting::IsDeviceSpell(a_spell) ||
			Targeting::IsLaneSpell(a_spell) || Targeting::IsPilotSealSpell(a_spell) ||
			Targeting::IsUmbraSpell(a_spell) || Targeting::IsCatchProjectileSpell(a_spell)) return Aura::None;
		if (Targeting::IsWardSpell(a_spell) || Targeting::IsPrismSpell(a_spell)) return Aura::Ward;
		if (Targeting::IsCloakSpell(a_spell)) return Aura::Cloak;
		if (Targeting::IsFluxSpell(a_spell)) {
			const std::string_view mode = FluxRuntime::ModeName(a_spell);
			if (mode == "ward") return Aura::Ward;
			if (mode == "cloak") return Aura::Cloak;
		}
		return Aura::None;
	}

	void Load()
	{
		g_loaded = true;
		g_kinds.clear();
		g_schools.clear();
		g_spells.clear();
		g_catalog.clear();
		g_default = { Kind::Charge, Config::Get().ChargeFullSeconds(), Config::Get().ChargeMinPower() };

		const auto    path = PluginFolder() / "ArcaneConduit" / "behaviours.json";
		std::ifstream in(path);
		if (!in) {
			REX::INFO("[Behaviour] no {}; every non-hold spell charges ({:.2f}s).", path.string(), *g_default.fullSeconds);
			return;
		}
		nlohmann::json doc;
		try {
			doc = nlohmann::json::parse(in, nullptr, true, true);
		} catch (const nlohmann::json::exception& e) {
			REX::WARN("[Behaviour] {}: {}", path.string(), e.what());
			return;
		}
		// Generated from the actual primary dispatch order. Unknown community
		// runes continue through the keyword and school fallbacks.
		if (const auto it = doc.find("catalog"); it != doc.end() && it->is_object()) {
			for (auto group = it->begin(); group != it->end(); ++group) {
				const auto kind = ParseKind(group.key());
				if (!kind || !group.value().is_array()) continue;
				for (const auto& id : group.value()) {
					if (id.is_string()) g_catalog.emplace(id.get<std::string>(), *kind);
				}
			}
		}
		if (doc.contains("default")) {
			const auto d = ParseEntry(doc["default"]);
			if (d.kind) g_default.kind = d.kind;
			if (d.fullSeconds) g_default.fullSeconds = d.fullSeconds;
			if (d.minPower) g_default.minPower = d.minPower;
		}
		if (doc.contains("kinds") && doc["kinds"].is_object()) {
			for (auto it = doc["kinds"].begin(); it != doc["kinds"].end(); ++it) {
				if (const auto k = ParseKind(it.key())) {
					g_kinds[static_cast<int>(*k)] = ParseEntry(it.value());
				}
			}
		}
		for (const char* section : { "schools", "spells" }) {
			if (!doc.contains(section) || !doc[section].is_object()) {
				continue;
			}
			auto& map = std::string_view(section) == "schools" ? g_schools : g_spells;
			for (auto it = doc[section].begin(); it != doc[section].end(); ++it) {
				map[it.key()] = ParseEntry(it.value());
			}
		}
		REX::INFO("[Behaviour] {}: default {} {:.2f}s, {} kind(s), {} school(s), {} spell override(s).",
			path.filename().string(), Name(*g_default.kind), *g_default.fullSeconds,
			g_kinds.size(), g_schools.size(), g_spells.size());
	}

	Resolved ResolveRoot(const Grid::CompiledSpell& a_compiled)
	{
		if (!g_loaded) {
			Load();
		}
		Resolved out;
		out.fullSeconds = *g_default.fullSeconds;
		out.minPower = *g_default.minPower;
		if (!a_compiled.valid || a_compiled.branches.empty()) {
			out.kind = Kind::Tap;
			out.why = "no valid grid";
			return out;
		}
		const auto& root = a_compiled.branches.front();

		auto* primary = root.spells.empty() ? nullptr : root.spells.front();
		if (primary) {
			if (const char* edid = primary->GetFormEditorID()) {
				out.spell = edid;
			}
		}

		// An attack carried by a shield is a return effect, not a second trigger owner.
		if (AuraOf(primary) != Aura::None) {
			out.kind = Kind::Self;
			out.why = "caster aura";
			return out;
		}

		// 1. Any hold module in the root branch: the trigger must fire on press and stay held.
		if (root.chargedFrostshard) {
			out.kind = Kind::Channel;
			out.why = "Charged Frostshard has its own hold-charge";
			return out;
		}
		const auto profile = g_catalog.find(out.spell);
		if (profile != g_catalog.end() && profile->second == Kind::Channel) {
			out.kind = Kind::Channel;
			out.why = "catalog hold";
			return out;
		}
		if (profile == g_catalog.end() && primary) {
			if (const char* owner = HoldOwner(primary)) {
				out.kind = Kind::Channel;
				out.why = std::string(owner) + " needs the trigger held";
				return out;
			}
		}

		const std::string label = root.label;

		auto finish = [&](Kind a_kind, std::string a_why, const Entry* a_entry) {
			out.kind = a_kind;
			out.why = std::move(a_why);
			if (const auto it = g_kinds.find(static_cast<int>(a_kind)); it != g_kinds.end()) {
				Fill(out, it->second);
			}
			if (a_entry) {
				Fill(out, *a_entry);
			}
			return out;
		};

        // A newly authored recipe has no catalog behaviour to inherit.
        // Its user-selected delivery determines charge/input behaviour.
        if (const auto* recipe = Grid::CraftPayload::At(root, 0); recipe && !primary) {
            return finish(recipe->delivery == "self" ? Kind::Self : Kind::Charge,
                "crafted spell delivery", nullptr);
        }
		// 2. Spell entry by EditorID, then by the rune's label.
		for (const auto& key : { out.spell, label }) {
			if (const auto* e = Find(g_spells, key); e && e->kind) {
				return finish(*e->kind, "spells[" + key + "]", e);
			}
		}

		if (profile != g_catalog.end()) {
			const auto* timing = Find(g_schools, root.school);
			return finish(profile->second, "catalog delivery",
				timing && timing->kind == profile->second ? timing : nullptr);
		}

		// 3. What the spell is.
		if (primary) {
			if (const char* owner = SelfOwner(primary)) {
				return finish(Kind::Self, std::string(owner) + " spell", nullptr);
			}
			if (const char* owner = PlaceOwner(primary)) {
				return finish(Kind::Place, std::string(owner) + " spell", nullptr);
			}
		}

		// 4. School, then the default.
		if (const auto* e = Find(g_schools, root.school); e && e->kind) {
			return finish(*e->kind, "school " + root.school, e);
		}
		return finish(*g_default.kind, root.school.empty() ? "default" : "default (school " + root.school + ")", nullptr);
	}

	bool EngineCharges(Kind a_kind)
	{
		// With the two-pull aim marker (PlaceAim) a place spell fires on press.
		return a_kind == Kind::Charge || (a_kind == Kind::Place && !Config::Get().PlaceAimEnabled());
	}

	const char* Name(Kind a_kind)
	{
		switch (a_kind) {
		case Kind::Tap:
			return "tap";
		case Kind::Charge:
			return "charge";
		case Kind::Channel:
			return "channel";
		case Kind::Self:
			return "self";
		case Kind::Place:
			return "place";
		}
		return "?";
	}
}
