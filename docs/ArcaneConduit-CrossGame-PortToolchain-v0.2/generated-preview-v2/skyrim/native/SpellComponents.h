#pragma once
#include "SpellLimits.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <set>
#include <string>
#include <unordered_map>

namespace ARC::SpellComponents
{
	using json = nlohmann::json;

	// Resolve the whole document before publishing any changes. Only IDs
	// declared by this pack can reach the engine. Preserve the rune order,
	// delivery data, balance and legacy indices of the original catalog.
	inline bool Apply(json& db, const json& parts, const std::string& digest)
	{
		try {
			if (digest.size() != 32 || parts.at("version") != 1 || parts.at("pack") != digest) return false;
			const auto& presets = parts.at("presets");
			const auto& patterns = parts.at("patterns");
			const auto& payloads = parts.at("payloads");
			auto rows = db.at("forms");
			if (!rows.is_array() || !presets.is_object() || presets.size() != rows.size() ||
				!patterns.is_object() || !payloads.is_object()) return false;
			std::unordered_map<std::string, std::string> effects, flags;
			for (const auto& e : db.at("archetypes"))
				if (!effects.emplace(e.at("key").get<std::string>(), e.at("edid").get<std::string>()).second) return false;
			for (const auto& b : db.at("behaviors"))
				if (!flags.emplace(b.at("key").get<std::string>(), b.at("keyword").get<std::string>()).second) return false;
			std::set<std::string> materials, schools, runes;
			for (const auto& row : rows) {
				materials.insert(row.at("material").get<std::string>());
				schools.insert(row.at("school").get<std::string>());
			}
			const auto bounded = [](const json& v, double limit) {
				if (!v.is_number()) return false;
				const double n = v.get<double>();
				return std::isfinite(n) && n >= 0 && n <= limit;
			};
			for (auto& row : rows) {
				const auto rune = row.at("rune").get<std::string>();
				if (!runes.insert(rune).second) return false;
				const auto& preset = presets.at(rune);
				const auto& payload = payloads.at(preset.at("payload").get<std::string>());
				const auto& pattern = patterns.at(preset.at("pattern").get<std::string>());
				if (preset.size() != 4 || !payload.is_array() || payload.empty() || payload.size() > SpellLimits::effectsPerStage ||
					!pattern.is_array() || pattern.size() > 7 ||
					!schools.contains(preset.at("school").get<std::string>()) ||
					!materials.contains(preset.at("material").get<std::string>())) return false;
				auto fx = json::array(), kw = json::array();
				for (const auto& e : payload) {
					if (!e.is_array() || e.size() != 4 || !bounded(e[1], SpellLimits::magnitude) || !bounded(e[2], 1400) ||
						!bounded(e[3], 60)) return false;
					auto found = effects.find(e[0].get<std::string>());
					if (found == effects.end()) return false;
					fx.push_back({{"mgef",found->second},{"magnitude",e[1]},{"area",e[2]},{"duration",e[3]}});
				}
				std::set<std::string> used;
				for (const auto& part : pattern) {
					auto found = flags.find(part.get<std::string>());
					if (found == flags.end() || !used.insert(found->second).second) return false;
					kw.push_back(found->second);
				}
				row["effects"] = std::move(fx);
				row["archetype"] = payload[0][0];
				row["behaviors"] = pattern;
				row["behaviorKeywords"] = std::move(kw);
				row["material"] = preset.at("material");
				row["school"] = preset.at("school");
			}
			db["forms"] = std::move(rows);
			return true;
		} catch (const json::exception&) {
			return false;
		}
	}
}
