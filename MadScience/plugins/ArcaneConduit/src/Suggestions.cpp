#include "Templates.h"

#include <Windows.h>

#include "Config.h"
#include "Conduit.h"
#include "DualCast.h"
#include "SpellGrid.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ARC::Templates
{
	namespace
	{
		struct Suggestion
		{
			Entry                  entry;
			Grid::LayoutSnapshot   layout;
		};

		std::vector<Suggestion>                  g_suggested;
		std::unordered_map<std::string, std::string> g_schools;
		bool                                     g_schoolsLoaded{ false };

		[[nodiscard]] std::filesystem::path PluginFolder()
		{
			wchar_t buf[MAX_PATH]{};
			HMODULE self = nullptr;
			if (!GetModuleHandleExW(
					GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
					reinterpret_cast<LPCWSTR>(&PluginFolder),
					&self)) {
				return {};
			}
			if (!GetModuleFileNameW(self, buf, MAX_PATH)) {
				return {};
			}
			return std::filesystem::path(buf).parent_path();
		}

		void LoadSchools()
		{
			if (g_schoolsLoaded) {
				return;
			}
			g_schoolsLoaded = true;
			const auto plugin = PluginFolder();
			std::vector<std::filesystem::path> paths = {
				plugin / "ArcaneConduit" / "schools.json",
				plugin.parent_path().parent_path().parent_path() / "ArcaneConduit" / "spells" / "catalog.json",
			};
			for (const auto& path : paths) {
				std::ifstream in(path);
				if (!in) {
					continue;
				}
				nlohmann::json doc;
				try {
					doc = nlohmann::json::parse(in);
				} catch (const nlohmann::json::exception&) {
					continue;
				}
				if (doc.is_object() && !doc.contains("spells")) {
					for (auto it = doc.begin(); it != doc.end(); ++it) {
						if (it.value().is_string()) {
							g_schools[it.key()] = it.value().get<std::string>();
						}
					}
					if (!g_schools.empty()) {
						REX::INFO("[Suggestions] {} school tag(s) from {}", g_schools.size(), path.string());
						return;
					}
				}
				if (doc.contains("spells") && doc["spells"].is_array()) {
					for (const auto& spell : doc["spells"]) {
						const auto school = spell.value("school", std::string{});
						if (school.empty()) {
							continue;
						}
						if (spell.contains("name") && spell["name"].is_string()) {
							g_schools[spell["name"].get<std::string>()] = school;
						}
						if (spell.contains("id") && spell["id"].is_string()) {
							const auto id = spell["id"].get<std::string>();
							g_schools[id] = school;
							g_schools["Arc_Spell_" + id] = school;
						}
					}
					if (!g_schools.empty()) {
						REX::INFO("[Suggestions] {} school tag(s) from catalog {}", g_schools.size(), path.string());
						return;
					}
				}
			}
			REX::INFO("[Suggestions] no school map found; affinity uses form names as schools.");
		}

		[[nodiscard]] std::string SchoolOf(const FormDef& a_form)
		{
			if (!a_form.school.empty()) {
				return a_form.school;
			}
			LoadSchools();
			if (auto it = g_schools.find(a_form.displayName); it != g_schools.end()) {
				return it->second;
			}
			if (auto it = g_schools.find(a_form.spellEditorID); it != g_schools.end()) {
				return it->second;
			}
			return {};
		}

		[[nodiscard]] std::int32_t FindNamed(Grid::RuneType a_type, std::string_view a_name)
		{
			const auto& cfg = Config::Get();
			const auto match = [&](const std::string& a_display) {
				return a_display == a_name;
			};
			switch (a_type) {
			case Grid::RuneType::kForm:
				for (std::size_t i = 0; i < cfg.Forms().size(); ++i) {
					if (match(cfg.Forms()[i].displayName)) {
						return static_cast<std::int32_t>(i);
					}
				}
				break;
			case Grid::RuneType::kElement:
				for (std::size_t i = 0; i < cfg.Elements().size(); ++i) {
					if (match(cfg.Elements()[i].displayName)) {
						return static_cast<std::int32_t>(i);
					}
				}
				break;
			case Grid::RuneType::kModifier:
				for (std::size_t i = 0; i < cfg.Modifiers().size(); ++i) {
					if (match(cfg.Modifiers()[i].displayName)) {
						return static_cast<std::int32_t>(i);
					}
				}
				break;
			case Grid::RuneType::kTrigger:
				for (std::size_t i = 0; i < cfg.Triggers().size(); ++i) {
					if (match(cfg.Triggers()[i].displayName)) {
						return static_cast<std::int32_t>(i);
					}
				}
				break;
			default:
				break;
			}
			return -1;
		}

		[[nodiscard]] bool InSnap(
			const Grid::LayoutSnapshot& a_snap,
			std::int32_t                a_x,
			std::int32_t                a_y)
		{
			return a_x >= 0 && a_y >= 0 &&
			       static_cast<std::uint32_t>(a_x) < a_snap.width &&
			       static_cast<std::uint32_t>(a_y) < a_snap.height;
		}

		[[nodiscard]] Grid::Cell& At(
			Grid::LayoutSnapshot& a_snap,
			std::size_t           a_bank,
			std::int32_t          a_x,
			std::int32_t          a_y)
		{
			const auto flat =
				static_cast<std::size_t>(a_y) * a_snap.width + static_cast<std::size_t>(a_x);
			return a_snap.banks[a_bank][flat];
		}

		[[nodiscard]] const Grid::Cell& At(
			const Grid::LayoutSnapshot& a_snap,
			std::size_t                 a_bank,
			std::int32_t                a_x,
			std::int32_t                a_y)
		{
			const auto flat =
				static_cast<std::size_t>(a_y) * a_snap.width + static_cast<std::size_t>(a_x);
			return a_snap.banks[a_bank][flat];
		}

		bool Place(
			Grid::LayoutSnapshot& a_snap,
			std::size_t           a_bank,
			std::int32_t          a_x,
			std::int32_t          a_y,
			Grid::RuneType        a_type,
			std::int32_t          a_index)
		{
			if (!InSnap(a_snap, a_x, a_y) || a_index < 0 || a_bank >= Grid::kBankCount) {
				return false;
			}
			At(a_snap, a_bank, a_x, a_y) = Grid::Cell{ a_type, a_index };
			return true;
		}

		[[nodiscard]] bool SameLayout(
			const Grid::LayoutSnapshot& a_lhs,
			const Grid::LayoutSnapshot& a_rhs)
		{
			if (a_lhs.width != a_rhs.width || a_lhs.height != a_rhs.height) {
				return false;
			}
			for (std::size_t b = 0; b < Grid::kBankCount; ++b) {
				if (a_lhs.banks[b].size() != a_rhs.banks[b].size()) {
					return false;
				}
				for (std::size_t i = 0; i < a_lhs.banks[b].size(); ++i) {
					if (a_lhs.banks[b][i].type != a_rhs.banks[b][i].type ||
					    a_lhs.banks[b][i].index != a_rhs.banks[b][i].index) {
						return false;
					}
				}
			}
			return true;
		}

		[[nodiscard]] std::int32_t CheapestFormInSchool(const std::string& a_school)
		{
			const auto& forms = Config::Get().Forms();
			std::int32_t best = -1;
			float        cost = 1.0e9f;
			for (std::size_t i = 0; i < forms.size(); ++i) {
				if (SchoolOf(forms[i]) != a_school) {
					continue;
				}
				if (forms[i].essenceCost < cost) {
					cost = forms[i].essenceCost;
					best = static_cast<std::int32_t>(i);
				}
			}
			return best;
		}

		[[nodiscard]] std::int32_t NextCheapestForm(const std::string& a_school, std::int32_t a_skip)
		{
			const auto& forms = Config::Get().Forms();
			std::int32_t best = -1;
			float        cost = 1.0e9f;
			for (std::size_t i = 0; i < forms.size(); ++i) {
				if (static_cast<std::int32_t>(i) == a_skip) {
					continue;
				}
				if (!a_school.empty() && SchoolOf(forms[i]) != a_school) {
					continue;
				}
				if (forms[i].essenceCost < cost) {
					cost = forms[i].essenceCost;
					best = static_cast<std::int32_t>(i);
				}
			}
			if (best < 0 && !a_school.empty()) {
				return NextCheapestForm({}, a_skip);
			}
			return best;
		}

		struct Usage
		{
			std::unordered_map<std::string, int> schools;
			std::unordered_map<std::int32_t, int> forms;
			std::unordered_map<std::int32_t, int> triggers;
			std::unordered_map<std::int32_t, int> elements;
			int unstable{ 0 };
			int drawbacks{ 0 };
			int formsSeen{ 0 };
		};

		[[nodiscard]] Usage CountUsage(const Grid::LayoutSnapshot& a_live)
		{
			Usage u;
			std::array<int, Grid::kBankCount> weight{};
			weight.fill(1);
			for (std::size_t i = 0; i < DualCast::FavoriteCount(); ++i) {
				const auto live = DualCast::FavoriteLive(i);
				const auto stored = DualCast::FavoriteStored(i);
				if (live >= 0 && static_cast<std::size_t>(live) < Grid::kBankCount) {
					weight[static_cast<std::size_t>(live)] += 1;
				}
				if (stored >= 0 && static_cast<std::size_t>(stored) < Grid::kBankCount) {
					weight[static_cast<std::size_t>(stored)] += 1;
				}
			}

			const auto& cfg = Config::Get();
			for (std::size_t b = 0; b < Grid::kBankCount; ++b) {
				const int w = weight[b];
				for (std::uint32_t y = 0; y < a_live.height; ++y) {
					for (std::uint32_t x = 0; x < a_live.width; ++x) {
						const auto& cell = At(a_live, b, static_cast<std::int32_t>(x), static_cast<std::int32_t>(y));
						if (cell.type == Grid::RuneType::kEmpty || cell.index < 0) {
							continue;
						}
						const auto idx = static_cast<std::size_t>(cell.index);
						if (cell.type == Grid::RuneType::kForm && idx < cfg.Forms().size()) {
							u.forms[cell.index] += w;
							u.formsSeen += w;
							const auto school = SchoolOf(cfg.Forms()[idx]);
							if (!school.empty()) {
								u.schools[school] += w;
							}
						} else if (cell.type == Grid::RuneType::kTrigger && idx < cfg.Triggers().size()) {
							u.triggers[cell.index] += w;
						} else if (cell.type == Grid::RuneType::kElement && idx < cfg.Elements().size()) {
							u.elements[cell.index] += w;
						} else if (cell.type == Grid::RuneType::kModifier && idx < cfg.Modifiers().size()) {
							const auto& mod = cfg.Modifiers()[idx];
							if (mod.instability > 0.0f) {
								u.unstable += w;
							}
							if (mod.capacity < 0.0f) {
								u.drawbacks += w;
							}
						}
					}
				}
			}
			return u;
		}

		template <class K>
		[[nodiscard]] K TopKey(const std::unordered_map<K, int>& a_counts, K a_fallback)
		{
			K   best = a_fallback;
			int n = -1;
			for (const auto& [key, count] : a_counts) {
				if (count > n) {
					n = count;
					best = key;
				}
			}
			return best;
		}

		[[nodiscard]] bool Fits(const Grid::LayoutSnapshot& a_snap, std::size_t a_bank)
		{
			if (!Config::Get().EnforceCapacity()) {
				return true;
			}
			const auto compiled = Grid::CompileLayoutBank(a_snap, a_bank);
			if (!compiled.valid) {
				return true;
			}
			return compiled.capacity <= Conduit::Capacity() + 0.01f;
		}

		[[nodiscard]] std::pair<std::int32_t, std::int32_t> FirstForm(
			const Grid::LayoutSnapshot& a_snap,
			std::size_t                 a_bank)
		{
			for (std::uint32_t y = 0; y < a_snap.height; ++y) {
				for (std::uint32_t x = 0; x < a_snap.width; ++x) {
					const auto& cell = At(a_snap, a_bank, static_cast<std::int32_t>(x), static_cast<std::int32_t>(y));
					if (cell.type == Grid::RuneType::kForm) {
						return { static_cast<std::int32_t>(x), static_cast<std::int32_t>(y) };
					}
				}
			}
			return { -1, -1 };
		}

		bool PlaceSouth(
			Grid::LayoutSnapshot& a_snap,
			std::size_t           a_bank,
			std::int32_t          a_x,
			std::int32_t          a_y,
			Grid::RuneType        a_type,
			std::int32_t          a_index)
		{
			const std::pair<std::int32_t, std::int32_t> tries[] = {
				{ a_x, a_y + 1 },
				{ a_x + 1, a_y },
				{ a_x - 1, a_y },
				{ a_x, a_y + 2 },
			};
			for (const auto& [x, y] : tries) {
				if (!InSnap(a_snap, x, y)) {
					continue;
				}
				if (At(a_snap, a_bank, x, y).type != Grid::RuneType::kEmpty) {
					continue;
				}
				return Place(a_snap, a_bank, x, y, a_type, a_index);
			}
			return false;
		}

		void Push(
			Grid::LayoutSnapshot        a_layout,
			std::string                 a_id,
			std::string                 a_name,
			std::string                 a_desc,
			const Grid::LayoutSnapshot& a_live)
		{
			if (SameLayout(a_layout, a_live)) {
				return;
			}
			Suggestion s;
			s.layout = std::move(a_layout);
			s.entry.id = std::move(a_id);
			s.entry.name = std::move(a_name);
			s.entry.description = std::move(a_desc);
			s.entry.author = "suggestion";
			s.entry.source = "suggested";
			s.entry.tags = { "suggested" };
			s.entry.capsLine = Grid::DescribeCaps(Grid::MeasureCaps(s.layout));
			g_suggested.push_back(std::move(s));
		}

		void SuggestAffinity(const Grid::LayoutSnapshot& a_live, const Usage& a_use)
		{
			const auto school = TopKey(a_use.schools, std::string{});
			if (school.empty()) {
				return;
			}
			const auto form = CheapestFormInSchool(school);
			if (form < 0) {
				return;
			}
			auto snap = a_live;
			const auto bank = snap.activeBank < Grid::kBankCount ? snap.activeBank : 0;
			snap.banks[bank].assign(snap.banks[bank].size(), Grid::Cell{});
			const auto cx = static_cast<std::int32_t>(snap.width / 2);
			Place(snap, bank, cx, 0, Grid::RuneType::kForm, form);
			const auto elem = TopKey(a_use.elements, std::int32_t{ -1 });
			if (elem >= 0) {
				Place(snap, bank, cx, 1, Grid::RuneType::kElement, elem);
			}
			Push(
				std::move(snap),
				"suggest_affinity",
				school + " affinity",
				"Most of your sockets are " + school +
					". This hangs that school's cheapest form on the live bank.",
				a_live);
		}

		void SuggestTrigger(const Grid::LayoutSnapshot& a_live, const Usage& a_use)
		{
			auto trigger = TopKey(a_use.triggers, std::int32_t{ -1 });
			if (trigger < 0) {
				trigger = FindNamed(Grid::RuneType::kTrigger, "OnImpact");
			}
			if (trigger < 0) {
				return;
			}
			const auto school = TopKey(a_use.schools, std::string{});
			auto       root = TopKey(a_use.forms, std::int32_t{ -1 });
			if (root < 0) {
				root = CheapestFormInSchool(school);
			}
			if (root < 0) {
				return;
			}
			const auto hang = NextCheapestForm(school, root);
			auto       snap = a_live;
			const auto bank = snap.activeBank < Grid::kBankCount ? snap.activeBank : 0;
			const auto cx = static_cast<std::int32_t>(snap.width / 2);
			snap.banks[bank].assign(snap.banks[bank].size(), Grid::Cell{});
			Place(snap, bank, cx, 0, Grid::RuneType::kForm, root);
			Place(snap, bank, cx, 1, Grid::RuneType::kTrigger, trigger);
			if (hang >= 0) {
				Place(snap, bank, cx, 2, Grid::RuneType::kForm, hang);
			}
			const auto& trigName = Config::Get().Triggers()[static_cast<std::size_t>(trigger)].displayName;
			Push(
				std::move(snap),
				"suggest_trigger",
				trigName + " chain",
				"Built around the trigger you socket most. The hanging form fires when " +
					trigName + " hits.",
				a_live);
		}

		void SuggestBudget(const Grid::LayoutSnapshot& a_live)
		{
			const auto bank = a_live.activeBank < Grid::kBankCount ? a_live.activeBank : 0;
			const auto compiled = Grid::CompileLayoutBank(a_live, bank);
			const float budget = Conduit::Capacity();
			if (!compiled.valid) {
				return;
			}

			if (Config::Get().EnforceCapacity() && compiled.capacity > budget + 0.01f) {
				static constexpr const char* kDrawbacks[] = { "Lossy", "HeatLeak", "Unstable", "Backlash" };
				const auto [fx, fy] = FirstForm(a_live, bank);
				if (fx < 0) {
					return;
				}
				for (const char* name : kDrawbacks) {
					const auto idx = FindNamed(Grid::RuneType::kModifier, name);
					if (idx < 0) {
						continue;
					}
					auto snap = a_live;
					if (!PlaceSouth(snap, bank, fx, fy, Grid::RuneType::kModifier, idx)) {
						continue;
					}
					if (!Fits(snap, bank)) {
						continue;
					}
					Push(
						std::move(snap),
						"suggest_budget",
						std::string("Fit with ") + name,
						"The live bank is over capacity. " + std::string(name) +
							" hands budget back so this loadout can actually cast.",
						a_live);
					return;
				}
				return;
			}

			if (compiled.capacity > budget * 0.45f) {
				return;
			}
			const auto [fx, fy] = FirstForm(a_live, bank);
			if (fx < 0) {
				return;
			}
			const auto impact = FindNamed(Grid::RuneType::kTrigger, "OnImpact");
			if (impact < 0) {
				return;
			}
			auto snap = a_live;
			if (!PlaceSouth(snap, bank, fx, fy, Grid::RuneType::kTrigger, impact)) {
				return;
			}
			const auto skip = At(a_live, bank, fx, fy).index;
			const auto hang = NextCheapestForm({}, skip);
			if (hang >= 0) {
				PlaceSouth(snap, bank, fx, fy + 1, Grid::RuneType::kForm, hang);
			}
			if (Config::Get().EnforceCapacity() && !Fits(snap, bank)) {
				return;
			}
			Push(
				std::move(snap),
				"suggest_spend",
				"Spend leftover capacity",
				"This loadout leaves the emitter array mostly idle. An OnImpact branch uses the spare budget.",
				a_live);
		}

		void SuggestStability(const Grid::LayoutSnapshot& a_live, const Usage& a_use)
		{
			const auto bank = a_live.activeBank < Grid::kBankCount ? a_live.activeBank : 0;
			const auto compiled = Grid::CompileLayoutBank(a_live, bank);
			if (!compiled.valid) {
				return;
			}

			if (compiled.instability > 0.04f || a_use.unstable > 0) {
				auto snap = a_live;
				const auto& mods = Config::Get().Modifiers();
				for (auto& cell : snap.banks[bank]) {
					if (cell.type != Grid::RuneType::kModifier || cell.index < 0) {
						continue;
					}
					const auto idx = static_cast<std::size_t>(cell.index);
					if (idx < mods.size() && mods[idx].instability > 0.0f) {
						cell = {};
					}
				}
				Push(
					std::move(snap),
					"suggest_stable",
					"Stable channel",
					"Your live bank is leaking misfires. This strips Unstable/Backlash so the same spell actually lands.",
					a_live);
				return;
			}

			if (a_use.drawbacks > 0 || compiled.capacity <= 0.0f) {
				return;
			}
			if (!Config::Get().EnforceCapacity()) {
				return;
			}
			if (compiled.capacity + 40.0f <= Conduit::Capacity()) {
				return;
			}
			const auto backlash = FindNamed(Grid::RuneType::kModifier, "Unstable");
			const auto [fx, fy] = FirstForm(a_live, bank);
			if (backlash < 0 || fx < 0) {
				return;
			}
			auto snap = a_live;
			if (!PlaceSouth(snap, bank, fx, fy, Grid::RuneType::kModifier, backlash)) {
				return;
			}
			Push(
				std::move(snap),
				"suggest_overclock",
				"Overclock with Unstable",
				"Close to the capacity ceiling. Unstable buys room for a heavier trigger at the cost of occasional misfires.",
				a_live);
		}
	}

	void RefreshSuggestions()
	{
		g_suggested.clear();
		if (Grid::Width() == 0 || Grid::Height() == 0) {
			return;
		}
		LoadSchools();
		const auto live = Grid::ExportLayout();
		const auto usage = CountUsage(live);
		SuggestAffinity(live, usage);
		SuggestTrigger(live, usage);
		SuggestBudget(live);
		SuggestStability(live, usage);
		if (Config::Get().Verbose()) {
			REX::INFO("[Suggestions] {} proposal(s)", g_suggested.size());
		}
	}

	std::string DominantSchool()
	{
		LoadSchools();
		if (Grid::Width() == 0 || Grid::Height() == 0) {
			return {};
		}
		const auto usage = CountUsage(Grid::ExportLayout());
		return TopKey(usage.schools, std::string{});
	}

	std::vector<Entry> ListSuggested()
	{
		RefreshSuggestions();
		std::vector<Entry> out;
		out.reserve(g_suggested.size());
		for (const auto& s : g_suggested) {
			out.push_back(s.entry);
		}
		return out;
	}

	ApplyResult ApplySuggested(const std::string& a_id)
	{
		RefreshSuggestions();
		for (const auto& s : g_suggested) {
			if (s.entry.id == a_id) {
				return ApplyLayout(s.layout);
			}
		}
		ApplyResult result;
		result.error = "suggestion not found: " + a_id;
		return result;
	}

	ApplyResult KeepSuggested(const std::string& a_id)
	{
		RefreshSuggestions();
		for (const auto& s : g_suggested) {
			if (s.entry.id != a_id) {
				continue;
			}
			return SavePersonalFromLayout(s.entry.name, s.entry.description, s.layout);
		}
		ApplyResult result;
		result.error = "suggestion not found: " + a_id;
		return result;
	}
}
