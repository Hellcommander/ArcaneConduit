#include "../src/HydroDelivery.h"
#include <cassert>
#include <utility>

int main()
{
	using namespace ARC::Hydro::Delivery;
	const std::pair<std::string_view, Mode> cases[]{
		{"WaterBolt", Mode::Jet}, {"WaterJet", Mode::Jet}, {"WaterSplash", Mode::Splash},
		{"GeyserBurst", Mode::Geyser}, {"SplashStep", Mode::Step}, {"Undertow", Mode::Undertow},
		{"WaterVortex", Mode::Vortex}, {"WhirlpoolBlast", Mode::Whirlpool},
		{"TidalWave", Mode::Wave}, {"Deluge", Mode::Wave}, {"Mistform", Mode::Fog},
		{"FogBank", Mode::Fog}, {"BrineSkin", Mode::Brine}, {"Riptide", Mode::Riptide},
		{"FlashFreeze", Mode::Freeze}, {"IceLance", Mode::IceLance}, {"SteamBurst", Mode::Boil}
	};
	for (const auto& [key, mode] : cases) {
		const auto direct = Resolve(key, "Waterfall", "Icefall Mistform Deluge Bolt", false);
		assert(direct && direct->mode == mode);
		assert(direct->self == (key == "Mistform"));
		assert(direct->deluge == (key == "Deluge"));
		assert(direct->bolt == (key == "WaterBolt"));
		const auto column = Resolve(key, "Icefall", "Mortar", true);
		assert(column && column->mode == Mode::Fall && !column->self && !column->deluge && !column->bolt);
		assert(column->freezeGround == (key == "IceLance"));
		const auto ice = Resolve(key, "", "Arc_Icefall", true);
		assert(ice && ice->mode == Mode::Fall && ice->freezeGround);
	}
	assert(!Resolve("FakeWaterJet", "", "", false));
	assert(!Resolve("FakeWaterJet", "", "", true));
	assert(Resolve("", "Arc_Maelstrom", "", false)->mode == Mode::Vortex);
	assert(Resolve("", "Arc_Ice_Lance", "", true)->freezeGround);
	assert(Resolve("", "Arc_WaterBolt", "", false)->bolt);
	assert(Resolve("", "Arc_Cascade", "", false)->mode == Mode::Fall);
}
