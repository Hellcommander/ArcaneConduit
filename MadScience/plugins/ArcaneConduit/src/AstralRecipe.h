#pragma once
#include <algorithm>
#include <array>
#include <optional>
#include <nlohmann/json.hpp>

namespace ARC::AstralFire
{
	struct Settings
	{
		int speed{100}, width{100}, separation{100}, spin{100};
		bool inverted{}, pulses{};
		int Cost() const
		{
			return 32 + (std::max(0,speed-100) + 2*std::max(0,width-100) +
				std::max(0,separation-100) + std::max(0,spin-100) + 9)/10;
		}
	};

	// The scratch envelope owns the name. All fields including the two
	// intrinsic regions are versioned together. No hidden MGEF payload.
	inline std::optional<Settings> Parse(const nlohmann::json& o)
	{
		using json = nlohmann::json;
		if (!o.is_object() || o.size()!=6 || !o.contains("astral") ||
			!o.contains("delivery") || o["delivery"]!="touch" ||
			!o.contains("school") || o["school"]!="Pyrolysis" ||
			!o.contains("material") || o["material"]!="ember" ||
			!o.contains("effects") || o["effects"]!=json::array() ||
			!o.contains("mod") || o["mod"]!=json::array({1,0,0,100,100})) return {};
		const auto& x = o["astral"];
		if (!x.is_array() || x.size()!=7) return {};
		constexpr std::array<int,7> lo{1,50,75,75,0,0,0}, hi{1,150,125,150,200,1,1};
		for (std::size_t i=0; i<x.size(); ++i)
			if (!x[i].is_number_integer() || x[i]<lo[i] || x[i]>hi[i]) return {};
		// A minimum open gap of 12 cm remains between the two girdles.
		if (45*x[3].get<int>() - 30*x[2].get<int>() < 600) return {};
		return Settings{x[1].get<int>(),x[2].get<int>(),x[3].get<int>(),x[4].get<int>(),x[5]==1,x[6]==1};
	}

	// Directional fusion takes motion and geometry from the shape bank.
	// Element polarity and emission policy stay with the live bank. Work
	// belongs to this launch and cannot be injected through a saved recipe.
	struct Launch
	{
		Settings settings;
		int cost;
	};
	inline Launch Compose(Settings element, const Settings* shape = nullptr)
	{
		if (!shape) return {element,element.Cost()};
		auto result = *shape;
		result.inverted = element.inverted;
		result.pulses = element.pulses;
		return {result,element.Cost()+shape->Cost()};
	}
}
