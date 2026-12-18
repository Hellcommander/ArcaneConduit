#include "../src/SpellComponents.h"
#include <fstream>
#include <cassert>
#include <iostream>

int main(int argc, char** argv)
{
	using namespace ARC::SpellComponents;
	assert(argc == 4);
	const auto original = json::parse(std::ifstream(argv[1]));
	const auto parts = json::parse(std::ifstream(argv[2]));
	const std::string digest = argv[3];
	auto db = original;
	assert(!Apply(db, parts, std::string(32,'0')) && db == original);
	assert(Apply(db, parts, digest) && db == original);
	const auto& forms = db.at("forms");
	unsigned areas = 0;
	for (const auto& form : forms)
		for (const auto& e : form.at("effects")) areas += e.at("area") != 0;
	std::cout << forms.size() << " presets identical, including " << areas << " area effects\n";
	auto edit = parts;
	auto& first = edit["presets"][forms.front()["rune"].get<std::string>()];
	auto& last = edit["presets"][forms.back()["rune"].get<std::string>()];
	first["payload"] = "pair";
	first["pattern"] = last["pattern"];
	first["material"] = last["material"];
	edit["payloads"]["pair"] = json::array({json::array({"contact",33,100,2}),json::array({"decay",2,0,6})});
	assert(Apply(db, edit, digest));
	assert(forms.front()["effects"].size() == 2 && forms.front()["effects"][0]["area"] == 100);
	assert(forms.front()["effects"][1]["mgef"] == "Arc_MGEF_Decay");
	assert(forms.front()["behaviorKeywords"] == forms.back()["behaviorKeywords"]);
	assert(forms.front()["material"] == forms.back()["material"]);
	assert(forms.front()["rune"] == original["forms"].front()["rune"]);
	assert(forms.back() == original["forms"].back());
	db = original;
	last["pattern"] = "missing";
	assert(!Apply(db, edit, digest) && db == original);
	last["pattern"] = first["pattern"];
	for (auto v : json::array({-1,61,"2"})) {
		edit["payloads"]["pair"][1][3] = v;
		assert(!Apply(db, edit, digest) && db == original);
	}
	edit["payloads"]["pair"][1] = json::array({"unknown",1,0,0});
	assert(!Apply(db, edit, digest) && db == original);
	std::cout << "Recomposition, stale pack, invalid keys, bounds and atomic fallback passed\n";
}
