#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <set>
#include <vector>

namespace ARC::ConduitClone::Recipes
{
		inline bool ValidRecipe(const nlohmann::json& a_recipe)
		{
			if (!a_recipe.is_array() || (a_recipe.size() < 5 || a_recipe.size() > 7) || !a_recipe[0].is_string()) {
				return false;
			}
			const auto& name = a_recipe[0].get_ref<const std::string&>();
			if (name.empty() || name.size() > 40 ||
				std::ranges::any_of(name, [](unsigned char ch) { return ch < 32; })) {
				return false;
			}
			constexpr int limits[]{ 10000, 10000, 90, 1000000 };
			for (std::size_t i = 0; i < std::size(limits); ++i) {
				const auto& value = a_recipe[i + 1];
				if (!value.is_number_integer() ||
					(value.is_number_unsigned() ? value.get<std::uint64_t>() > static_cast<std::uint64_t>(limits[i]) :
						value.get<std::int64_t>() < 0 || value.get<std::int64_t>() > limits[i])) {
					return false;
				}
			}
			if (a_recipe.size() == 5) return true;
			if (!a_recipe[5].is_number_unsigned() || a_recipe[5].get<std::uint64_t>() > 5u) return false;
			if (a_recipe.size() == 6) return true;
			if (!a_recipe[6].is_array() || a_recipe[6].size() > 64) return false;
			std::set<std::string> seen;
			for (const auto& value : a_recipe[6]) {
				if (!value.is_string()) return false;
				const auto& key = value.get_ref<const std::string&>();
				if (key.size() > 384 || key.find('\0') != std::string::npos ||
					!((key.starts_with("arc7:") && key.size() > 5) || (key.starts_with("omod:") && key.size() > 5) ||
					  (key.starts_with("assembly:") && key.size() > 9)) || !seen.insert(key).second) return false;
			}
			return true;
		}
	struct SourceState
	{
		std::uint64_t copies{};
		bool protectedItem{};

		void Stack(std::uint32_t count, bool blocked)
		{
			copies += count;
			protectedItem |= blocked;
		}

		[[nodiscard]] bool Eligible() const { return copies == 1 && !protectedItem; }
	};

	// Never interpret an invalid refit as a request to craft another gun.
	inline bool RefitRequest(const nlohmann::json& request)
	{
		return request.is_object() && request.size() == 2 && request.contains("refit") &&
			request["refit"].is_string() && !request["refit"].get_ref<const std::string&>().empty() &&
			request.contains("recipe") && ValidRecipe(request["recipe"]);
	}

	inline int Cost(const nlohmann::json& recipe)
	{
		return 12 + recipe[1].get<int>() + 2 * recipe[2].get<int>() +
			recipe[3].get<int>() + (recipe[4].get<int>() + 9) / 10;
	}

	// Static weapons use their EditorID. Dynamic IDs are restored by this
	// save's form registry and must also match the saved weapon payload.
	inline nlohmann::json SourceIdentity(std::string weapon, nlohmann::json state, std::vector<std::string> mods)
	{
		if (weapon.empty() || mods.size() > 64 || !state.is_object()) return nullptr;
		state.erase("conduitAwayDay");
		std::ranges::sort(mods);
		if (std::adjacent_find(mods.begin(), mods.end()) != mods.end()) return nullptr;
		for (const auto& key : mods)
			if (key.size() > 384 || key.find('\0') != std::string::npos ||
				!((key.starts_with("arc7:") && key.size() > 5) || (key.starts_with("omod:") && key.size() > 5) ||
				  (key.starts_with("assembly:") && key.size() > 9))) return nullptr;
		return {{"weapon",weapon},{"state",std::move(state)},{"mods",std::move(mods)}};
	}

	inline bool ValidSource(const nlohmann::json& source, bool legacy)
	{
		if (source == "") return true;
		if (legacy) return source.is_string() && source.get_ref<const std::string&>().size() <= 128;
		if (!source.is_object() || source.size() != 3 || !source.contains("weapon") ||
			!source["weapon"].is_string() || !source.contains("state") || !source.contains("mods") ||
			!source["mods"].is_array() || source["mods"].size() > 64) return false;
		for (const auto& m : source["mods"]) if (!m.is_string()) return false;
		return source == SourceIdentity(source["weapon"].get<std::string>(), source["state"],
			source["mods"].get<std::vector<std::string>>());
	}

	// A changed attachment list prevents recovery, but cannot release the
	// underlying source for a second exchange. Old opaque tokens fail closed.
	inline bool Reserves(const nlohmann::json& receipt, const std::string& weapon)
	{
		if (weapon.empty()) return false;
		if (!receipt.contains("source")) return true;
		const auto& s = receipt["source"];
		if (s == "") return false;
		return !s.contains("weapon") || !s["weapon"].is_string() || s["weapon"] == weapon;
	}

	// Private per-save receipt attached to the provisional weapon. Never
	// import payment data from the editable character recipe catalogue.
	inline bool ValidReceipt(const nlohmann::json& r, std::uint64_t player)
	{
		if (!player || !r.is_object() || r.size() != 7 || !r.contains("v") || !r["v"].is_number_integer() || (r["v"] != 1 && r["v"] != 2) ||
			!r.contains("owner") || !r["owner"].is_number_unsigned() || r["owner"] != player ||
			!r.contains("recipe") || !ValidRecipe(r["recipe"]) ||
			!r.contains("cells") || !r["cells"].is_number_unsigned() || r["cells"] != Cost(r["recipe"]) ||
			!r.contains("source") || !ValidSource(r["source"], r["v"] == 1) ||
			!r.contains("ammo") || !r["ammo"].is_string() ||
			!r.contains("paid") || !r["paid"].is_object() || r["paid"].size() > 1024) return false;
		const auto validKey = [](const std::string& key) {
			return !key.empty() && key.size() <= 384 && key.find('\0') == std::string::npos;
		};
		if (!validKey(r["ammo"].get_ref<const std::string&>())) return false;
		if (r["source"] == "" && r["paid"].empty()) return false;
		for (const auto& [key, n] : r["paid"].items())
			if (!validKey(key) || !n.is_number_unsigned() || !n.get<std::uint64_t>() ||
				n.get<std::uint64_t>() > 1000000) return false;
		return true;
	}

	// Consuming a provisional weapon is the only authority for a credit.
	// Erase the receipt before calling inventory code that may re-enter.
	template<class Remove, class Clear, class Refund>
	bool CancelPending(nlohmann::json& data, std::uint64_t player, Remove remove, Clear clear, Refund refund)
	{
		if (!data.contains("pendingRefit") || !ValidReceipt(data.at("pendingRefit"), player)) return false;
		auto record = data.at("pendingRefit");
		if (!remove()) return false;
		data.erase("pendingRefit");
		clear(data);
		refund(record);
		return true;
	}

	inline int Budget(float capacity)
	{
		return std::isfinite(capacity) ? static_cast<int>(std::clamp(capacity / 5.0f, 0.0f, 130102.0f)) : 0;
	}

	inline bool Unlocked(const nlohmann::json& recipe, std::uint32_t rank, const std::vector<int>& budgets)
	{
		return rank && rank <= budgets.size() && ValidRecipe(recipe) && Cost(recipe) <= budgets[rank - 1];
	}

	inline bool Add(nlohmann::json& list, const nlohmann::json& recipe, bool replace)
	{
		if (!ValidRecipe(recipe)) return false;
		auto it = std::ranges::find_if(list, [&](const auto& old) { return old[0] == recipe[0]; });
		if (it == list.end()) list.push_back(recipe);
		else if (replace) *it = recipe;
		return true;
	}

	inline bool Write(const std::filesystem::path& path, const nlohmann::json& list)
	{
		if (path.empty()) return false;
		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);
		if (ec) return false;
		auto tmp = path;
		tmp += ".tmp";
		std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
		if (!file) return false;
		file << list.dump(2);
		file.close();
		if (!file) return false;
		std::filesystem::rename(tmp, path, ec);
		return !ec;
	}

	inline bool Read(const std::filesystem::path& path, nlohmann::json& list)
	{
		if (path.empty()) return true;
		std::error_code ec;
		if (!std::filesystem::exists(path, ec)) return !ec;
		std::ifstream file(path, std::ios::binary);
		if (!file) return false;
		const auto data = nlohmann::json::parse(file, nullptr, false);
		if (!data.is_array()) return false;
		bool valid = true;
		for (const auto& recipe : data) if (!Add(list, recipe, true)) valid = false;
		return valid;
	}
}
