#include "AlchemyBind.h"

#include "Magitech/Masters.h"
#include "Util/FormLookup.h"

#include "RE/B/BGSConstructibleObject.h"
#include "RE/B/BGSCraftableForm.h"
#include "RE/B/BGSCurveForm.h"
#include "RE/B/BGSHazard.h"
#include "RE/B/BGSTypedFormValuePair.h"
#include "RE/B/BSTArray.h"
#include "RE/B/BSTTuple3.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <Windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace ARC::AlchemyBind
{
	namespace
	{
		namespace fs = std::filesystem;

		using Comp = RE::BSTTuple3<
			RE::TESForm*,
			RE::BGSCurveForm*,
			RE::BGSTypedFormValuePair::SharedVal>;

		std::size_t g_patched{ 0 };
		std::size_t g_hazards{ 0 };
		bool        g_applied{ false };

		[[nodiscard]] fs::path PluginDir()
		{
			HMODULE    mod{ nullptr };
			wchar_t    buffer[MAX_PATH]{};
			const auto flags =
				GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
			static int anchor = 0;
			if (::GetModuleHandleExW(flags, reinterpret_cast<LPCWSTR>(&anchor), &mod) && mod) {
				const auto len = ::GetModuleFileNameW(mod, buffer, MAX_PATH);
				if (len > 0 && len < MAX_PATH) {
					return fs::path(std::wstring(buffer, static_cast<std::size_t>(len))).parent_path();
				}
			}
			return {};
		}

		[[nodiscard]] fs::path GameRoot()
		{
			wchar_t    path[MAX_PATH]{};
			const auto n = ::GetModuleFileNameW(nullptr, path, MAX_PATH);
			if (n == 0 || n >= MAX_PATH) {
				return {};
			}
			return fs::path(std::wstring(path, static_cast<std::size_t>(n))).parent_path();
		}

		// Every bind document to apply: the original AlchemyBind.json (alchemist
		// bombs -> poisons.esm) plus one file per companion plugin in Binds\.
		[[nodiscard]] std::vector<fs::path> BindFiles()
		{
			std::vector<fs::path> out;
			std::error_code       ec;
			const auto            dir = PluginDir() / "MadScience";

			const auto installed = dir / "AlchemyBind.json";
			const auto assets = GameRoot() / "ArcaneConduit" / "Assets" / "AlchemyBind.json";
			if (fs::exists(installed, ec)) {
				out.push_back(installed);
			} else if (fs::exists(assets, ec)) {
				out.push_back(assets);
			}

			const auto binds = dir / "Binds";
			if (fs::is_directory(binds, ec)) {
				std::vector<fs::path> extra;
				for (const auto& entry : fs::directory_iterator(binds, ec)) {
					if (entry.is_regular_file(ec) && entry.path().extension() == ".json") {
						extra.push_back(entry.path());
					}
				}
				std::ranges::sort(extra);
				out.insert(out.end(), extra.begin(), extra.end());
			}
			return out;
		}

		// "plugin": one required plugin (legacy key), "requires": more of them.
		// A small master cannot list other mods as masters, so a bind file is
		// the only place its cross-plugin links live; skip it when its plugins
		// are not in the load order.
		[[nodiscard]] bool RequirementsMet(const nlohmann::json& a_doc, std::string& a_missing)
		{
			std::vector<std::string> needed;
			if (const auto plugin = a_doc.value("plugin", std::string{}); !plugin.empty()) {
				needed.push_back(plugin);
			}
			if (a_doc.contains("requires") && a_doc["requires"].is_array()) {
				for (const auto& name : a_doc["requires"]) {
					if (name.is_string()) {
						needed.push_back(name.get<std::string>());
					}
				}
			}
			for (const auto& name : needed) {
				if (!Magitech::PluginLoaded(name)) {
					a_missing = name;
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] bool AlreadyHas(const RE::BSTArray<Comp>& a_arr, RE::TESForm* a_form)
		{
			for (const auto& row : a_arr) {
				if (row.first == a_form) {
					return true;
				}
			}
			return false;
		}

		bool BindRecipe(const nlohmann::json& a_recipe)
		{
			if (!a_recipe.is_object()) {
				return false;
			}
			const auto cobjEdid = a_recipe.value("cobj", std::string{});
			const auto adds = a_recipe.contains("add") ? a_recipe["add"] : nlohmann::json{};
			if (cobjEdid.empty() || !adds.is_array() || adds.empty()) {
				return false;
			}

			auto* cobj = SFCF::Forms::ByEditorID<RE::BGSConstructibleObject>(cobjEdid);
			if (!cobj) {
				REX::WARN("[AlchemyBind] missing COBJ {}", cobjEdid);
				return false;
			}

			if (!cobj->components) {
				cobj->components = new RE::BSTArray<Comp>();
			}
			auto& arr = *cobj->components;

			std::size_t added = 0;
			for (const auto& row : adds) {
				if (!row.is_object()) {
					continue;
				}
				const auto edid = row.value("edid", std::string{});
				const auto count = row.value("count", 0);
				if (edid.empty() || count <= 0) {
					continue;
				}
				auto* form = SFCF::Forms::ByEditorID(edid);
				if (!form) {
					REX::WARN("[AlchemyBind] {} missing ingredient {}", cobjEdid, edid);
					continue;
				}
				if (AlreadyHas(arr, form)) {
					continue;
				}
				RE::BGSTypedFormValuePair::SharedVal qty{};
				qty.i = static_cast<std::uint32_t>(count);
				arr.push_back(Comp(form, static_cast<RE::BGSCurveForm*>(nullptr), qty));
				++added;
			}
			return added > 0;
		}

		// {"hazd": "<HAZD EditorID>", "spell": "<SPEL EditorID>"}: the hazard's
		// DNAM effect slot is a SPEL (MagicItem), left empty in the plugin.
		bool BindHazard(const nlohmann::json& a_row)
		{
			if (!a_row.is_object()) {
				return false;
			}
			const auto hazdEdid = a_row.value("hazd", std::string{});
			const auto spellEdid = a_row.value("spell", std::string{});
			auto*      hazd = SFCF::Forms::ByEditorID<RE::BGSHazard>(hazdEdid);
			if (!hazd) {
				REX::WARN("[AlchemyBind] missing HAZD {}", hazdEdid);
				return false;
			}
			auto* spell = SFCF::Forms::ByEditorID<RE::SpellItem>(spellEdid);
			if (!spell) {
				REX::WARN("[AlchemyBind] {} missing spell {}", hazdEdid, spellEdid);
				return false;
			}
			if (hazd->data.spell == spell) {
				return false;
			}
			hazd->data.spell = spell;
			return true;
		}

		void ApplyFile(const fs::path& a_path)
		{
			nlohmann::json doc;
			{
				std::ifstream in(a_path);
				if (!in) {
					REX::WARN("[AlchemyBind] failed to open {}", a_path.string());
					return;
				}
				try {
					in >> doc;
				} catch (const nlohmann::json::exception& e) {
					REX::WARN("[AlchemyBind] {} parse failed: {}", a_path.filename().string(), e.what());
					return;
				}
			}

			std::string missing;
			if (!RequirementsMet(doc, missing)) {
				REX::INFO("[AlchemyBind] {} skipped: {} not loaded", a_path.filename().string(), missing);
				return;
			}

			std::size_t recipes = 0;
			std::size_t recipeTotal = 0;
			if (doc.contains("recipes") && doc["recipes"].is_array()) {
				recipeTotal = doc["recipes"].size();
				for (const auto& recipe : doc["recipes"]) {
					recipes += BindRecipe(recipe) ? 1 : 0;
				}
			}
			std::size_t hazards = 0;
			std::size_t hazardTotal = 0;
			if (doc.contains("hazards") && doc["hazards"].is_array()) {
				hazardTotal = doc["hazards"].size();
				for (const auto& row : doc["hazards"]) {
					hazards += BindHazard(row) ? 1 : 0;
				}
			}
			g_patched += recipes;
			g_hazards += hazards;

			REX::INFO(
				"[AlchemyBind] {}: patched {} / {} recipes, {} / {} hazards",
				a_path.filename().string(),
				recipes,
				recipeTotal,
				hazards,
				hazardTotal);
		}
	}

	void Apply()
	{
		if (g_applied) {
			return;
		}
		g_applied = true;
		g_patched = 0;
		g_hazards = 0;

		const auto files = BindFiles();
		if (files.empty()) {
			REX::INFO("[AlchemyBind] no bind files; companion recipes keep Starfield mats only");
			return;
		}
		for (const auto& path : files) {
			ApplyFile(path);
		}
	}

	std::size_t RecipesPatched()
	{
		return g_patched;
	}

	std::size_t HazardsBound()
	{
		return g_hazards;
	}
}
