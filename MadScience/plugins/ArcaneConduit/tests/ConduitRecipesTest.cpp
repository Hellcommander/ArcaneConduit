#include "../src/ConduitRecipes.h"
#include <cassert>
#include <cstdio>
#include <chrono>

int main()
{
	using namespace ARC::ConduitClone::Recipes;
	using json = nlohmann::json;
	const auto root = std::filesystem::temp_directory_path() /
		("conduit-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	const auto first = root / "A" / "conduit_recipes.json";
	const auto other = root / "B" / "conduit_recipes.json";
	auto list = json::array();
	const auto bow = json::parse(R"(["Star",100,25,10,100,4])");
	const auto simple = json::parse(R"(["Starter",38,0,0,0])");
	const std::vector<int> caps{Budget(250), Budget(420), Budget(750), Budget(1250), Budget(2100)};
	assert(Cost(bow) == 182 && !Unlocked(bow, 1, caps) && !Unlocked(bow, 3, caps));
	assert(Unlocked(bow, 4, caps) && Unlocked(simple, 1, caps));
	assert(!Unlocked(bow, 0, caps) && !Unlocked(bow, 6, caps));
	SourceState single;
	assert(!single.Eligible());
	single.Stack(1, false);
	assert(single.Eligible());
	single.Stack(1, false);
	assert(!single.Eligible());
	SourceState locked;
	locked.Stack(1, true);
	assert(!locked.Eligible());
	const json refit{{"refit","current"}, {"recipe",bow}};
	assert(RefitRequest(refit) && !Unlocked(refit["recipe"], 1, caps));
	assert(Unlocked(refit["recipe"], 4, caps));
	assert(!RefitRequest(json{{"refit",""}, {"recipe",bow}}));
	assert(!RefitRequest(json{{"refit","old"}, {"save",bow}, {"recipe",bow}}));
	assert(!RefitRequest(json{{"refit",123}, {"recipe",bow}}));
	std::puts("Refit: single source, protected stacks, malformed requests and rank checks passed");
	assert(Add(list, bow, true) && Write(first, list));
	auto read = json::array();
	assert(Read(other, read) && read.empty());
	assert(Read(first, read) && read == list);
	assert(!Unlocked(read[0], 1, caps) && Unlocked(read[0], 4, caps));
	auto revised = bow;
	revised[1] = 150;
	assert(Add(read, revised, true) && Add(read, bow, false) && read.size() == 1 && read[0] == revised);
	assert(Add(read, simple, false) && Write(first, read));
	list.clear();
	assert(Read(first, list) && list == read);
	for (const char* bad : {"[]", R"(["X",0,0,100,0])", R"(["X",0,0,0,0,7])", R"(["X",-1,0,0,0])"})
		assert(!Add(list, json::parse(bad), true));
	auto modded = bow;
	modded.push_back(json::array({"omod:Optic","assembly:Scope"}));
	assert(Add(list, modded, true) && Write(first, list));
	assert(Read(first, read) && read == list);
	json record{{"v",1}, {"owner",42u}, {"recipe",modded}, {"cells",182u},
		{"source","42-FF123456-abc"}, {"ammo","FuseCell"}, {"paid",{{"Steel",3u},{"Lens",1u}}}};
	auto data = json::parse(json{{"pendingRefit",record},{"name","Star"}}.dump());
	assert(ValidReceipt(data["pendingRefit"],42));
	assert(!ValidReceipt(data["pendingRefit"],0));
	assert(!ValidReceipt(data["pendingRefit"],43));
	for (const auto& key : {"source","recipe","cells","paid","ammo","v","owner"}) {
		auto bad = record;
		bad.erase(key);
		assert(!ValidReceipt(bad,42));
	}
	auto stable = record;
	stable["v"] = 2;
	assert(!ValidReceipt(stable,42));
	const auto state = json{{"name","Star"},{"conduitAwayDay",30.0}};
	const auto identity = SourceIdentity("dynamic:FF123456",state,{"omod:Optic","assembly:Scope"});
	stable["source"] = identity;
	assert(ValidReceipt(json::parse(stable.dump()),42));
	assert(identity == SourceIdentity("dynamic:FF123456",json{{"name","Star"}},{"assembly:Scope","omod:Optic"}));
	assert(identity != SourceIdentity("dynamic:FF123456",json{{"name","Other"}},{"assembly:Scope","omod:Optic"}));
	assert(identity != SourceIdentity("dynamic:FF123456",state,{"omod:Optic"}));
	assert(identity != SourceIdentity("dynamic:FF123457",state,{"omod:Optic","assembly:Scope"}));
	assert(Reserves(stable,"dynamic:FF123456") && !Reserves(stable,"dynamic:FF123457"));
	assert(!Reserves(stable,"") && Reserves(record,"base:Conduit"));
	stable["source"] = SourceIdentity("base:Conduit",json::object(),{});
	assert(ValidReceipt(stable,42) && Reserves(stable,"base:Conduit"));
	stable["source"]["mods"] = json::array({"omod:Optic","omod:Optic"});
	assert(!ValidReceipt(stable,42));
	stable["source"]["mods"] = json::array({123u});
	assert(!ValidReceipt(stable,42));
	stable["source"] = "";
	assert(ValidReceipt(stable,42) && !Reserves(stable,"base:Conduit"));
	std::puts("Refit identity: legacy, attachment reordering, changed weapon, isolation and damaged keys passed");
	auto invalid = record;
	invalid["cells"] = 183u;
	assert(!ValidReceipt(invalid,42));
	for (auto n : json::array({0u, -1, 1000001u, "3", nullptr})) {
		invalid = record;
		invalid["paid"]["Steel"] = n;
		assert(!ValidReceipt(invalid,42));
	}
	unsigned removed = 0, credits = 0;
	auto remove = [&] { ++removed; return true; };
	auto clear = [&](const json& clean) { assert(clean.size() == 1 && clean.at("name") == "Star"); };
	auto credit = [&](const json& r) {
		assert(!data.contains("pendingRefit") && removed == 1);
		assert(r.at("paid") == record.at("paid") && r.at("cells") == 182);
		++credits;
	};
	assert(!CancelPending(data,43,remove,clear,credit));
	assert(!CancelPending(data,42,[]{ return false; },clear,credit));
	assert(!removed && !credits && data.contains("pendingRefit"));
	assert(CancelPending(data,42,remove,clear,credit));
	assert(!CancelPending(data,42,remove,clear,credit));
	assert(removed == 1 && credits == 1);
	record["source"] = "";
	assert(ValidReceipt(record,42));
	record["paid"].clear();
	assert(!ValidReceipt(record,42));
	std::puts("Recovery: saved payment, character isolation, malformed receipt, blocked removal and replay passed");
	modded[6].push_back("omod:Optic");
	assert(!Add(list, modded, true));
	modded[6] = json::array({"FF000123"});
	assert(!Add(list, modded, true));
	std::ofstream(root / "bad.json") << "{";
	assert(!Read(root / "bad.json", list));
	std::filesystem::remove(first);
	std::filesystem::remove(first.parent_path());
	std::filesystem::remove(root / "bad.json");
	std::filesystem::remove(root);
	std::puts("Conduit recipes: progression, persistence, isolation, migration and validation passed");
}
