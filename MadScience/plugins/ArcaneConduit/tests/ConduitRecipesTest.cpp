#include "../src/ConduitRecipes.h"
#include <cassert>
#include "../src/Arc7Mods.h"
#include "../src/WeaponKeywordProfiles.h"
#include "../src/Arc7Arms.h"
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
	auto sling = bow;
	sling[5] = 5u;
	assert(ValidRecipe(sling) && Cost(sling) == Cost(bow));
	auto patterned=sling;
    patterned.push_back(json::array({"arc7:2:810","arc7:0:80D"}));
    assert(ValidRecipe(patterned));
    patterned[6].push_back("arc7:2:810");
    assert(!ValidRecipe(patterned));
    sling[5] = 6u;
	assert(!ValidRecipe(sling));
	using namespace ARC::Arc7;
    static_assert(Unlocked(0,0,0,0,false,0,0));
    static_assert(Unlocked(6,4,3,3,true,1,0));
    static_assert(!Unlocked(2,4,4,3,true,1,0));
    static_assert(!Unlocked(4,4,2,3,true,1,0));
    static_assert(!Unlocked(4,4,3,3,true,0,0));
    static_assert(Unlocked(1,1,0,0,true,42,42));
    static_assert(!Unlocked(1,1,0,0,true,1,42));
	assert(Drop(.25f,0.f)==0.f && std::abs(Drop(30.f/speed,1.f)-.306458f)<.0001f);
	assert(std::abs(Drop(.25f,2.f)-2*Drop(.25f,1.f))<.0001f);
	assert(Sample(1,0).spread < 0 && Sample(1,0).crystal == 0);
	assert(Sample(0,1).pull == .016f && Sample(.044f,1).pull < 0);
	assert(Sample(.06f,1).crystal == 0 && Sample(.28f,1).pull == .016f);
	for (int i = 0; i <= 300; ++i) {
		auto pose = Sample(i*.001f,1);
		assert(pose.crystal >= 0 && pose.crystal <= 1 && pose.spread > -.036f);
	}
    namespace P = ARC::WeaponKeywordProfiles;
    for (const auto& profile : P::profiles) {
        const auto expected=P::FromIdentity(profile.identity);
        assert(expected != P::Role::Count);
        assert(P::KeywordRole(json{{"role",profile.identity}})==expected);
        assert(P::KeywordRole(json{{"editorID",profile.dynamicKeyword}})==expected);
        assert(P::KeywordRole(json{{"role",profile.identity},{"editorID","bad"}})==P::Role::Count);
    }
    assert(P::KeywordRole(json::object())==P::Role::Count);
    assert(P::KeywordRole(json{{"role",false}})==P::Role::Count);
    assert(P::KeywordRole(json{{"role","unknown"}})==P::Role::Count);
    std::puts("All 16 owner/key roles and legacy keyword labels passed");
    for (const auto& item : P::items) {
        assert(P::ForCraft(item.editorID, 0) == item.role);
        assert(P::ForPayload(json{{"base",item.editorID}}, "") == item.role);
    }
    for (unsigned i = 0; i < P::craftRoles.size(); ++i) {
        auto role = P::craftRoles[i];
        const auto frame = P::FrameBase(i);
        if (i>0 && i<5) {
            assert(P::ForCraft(frame,i)==role);
            assert(P::RestoreBase(json{{"base",frame},{"conduitWeaponForm",i}})==frame);
        } else assert(frame.empty());
        const auto base = i == 5 ? "ARC7_Weapon_Cryogrenade" : "Arc_Weap_Conduit";
        assert(P::ForCraft(base, i) == role);
        assert(P::ForPayload(json{{"conduitWeaponForm",i}}, "") == role);
        assert(P::ForPayload(json{{"weaponRole",P::Of(role).identity}}, "") == role);
    }
    assert(P::ForCraft("Arc_Weap_Conduit",5) == P::Role::Count);
    assert(P::ForCraft("ARC7_Weapon_",5) == P::Role::Count);
    assert(P::ForCraft("MS_CS770A",3) == P::Role::Count);
    assert(P::ForCraft("Arc_Weap_MagitechStaff",2) == P::Role::Forearm);
    assert(P::ForPayload(json{{"weaponRole","arc7.sling"},{"conduitWeaponForm",0u}}, "") == P::Role::Sling);
    assert(P::ForPayload(json{{"weaponRole","unknown"},{"conduitWeaponForm",3u}}, "") == P::Role::SMG);
    assert(P::ForCraft("Eon",0) == P::Role::Count);
    assert(P::ForPayload(json{{"type","Eon"},{"base","Arc_Weap_Conduit"}}, "") == P::Role::HeavyConduit);
    assert(P::ForPayload(json{{"conduitWeaponForm",256u}}, "") == P::Role::Count);
    for (const auto& item:P::items) {
        const auto data=json{{"base",item.editorID},{"conduitWeaponForm",0}};
        assert(P::ForPayload(data,"")==item.role);
        assert(P::RestoreBase(data)==item.editorID);
    }
    assert(P::RestoreBase(json{{"base","Eon"},{"conduitWeaponForm",5}}).empty());
    assert(P::RestoreBase(json{{"base","Arc_Weap_Conduit"},{"conduitWeaponForm",5},{"type","Eon"}}).empty());
    assert(P::RestoreBase(json{{"base","ARC7_Weapon_Cryogrenade"},{"conduitWeaponForm",5},{"type","Eon"}})=="ARC7_Weapon_Cryogrenade");
    assert(P::RestoreBase(json{{"base","Arc_Weap_Conduit"},{"conduitWeaponForm",3},{"type","Grendel"}})=="Arc_Weap_Conduit");
    assert(P::RestoreBase(json{{"base","MS_CS770A"},{"weaponRole","conduit.smg"}}).empty());
    assert(P::RestoreBase(json{{"base",42}}).empty());
    for (auto bad: {json(-1),json(6),json(1.5),json("3")})
        assert(P::RestoreBase(json{{"base","Arc_Weap_Conduit"},{"conduitWeaponForm",bad}}).empty());
    struct Points : std::vector<int*> {
        using std::vector<int*>::vector;
        bool HasKeyword(int* k) const {return std::find(begin(),end(),k)!=end();}
        void AddKeyword(int* k) {push_back(k);}
    };
    int barrel{},fuse{},projectile{};
    Points stock, own;
    stock.push_back(&barrel);
    assert(!BindSockets(stock,stock,&fuse,&projectile) && stock.size()==1);
    assert(!BindSockets(own,stock,(int*)nullptr,&projectile));
    Points corrupt{&barrel,nullptr};
    assert(!BindSockets(own,corrupt,&fuse,&projectile) && own.empty());
    Points complete{&barrel,&fuse};
    assert(BindSockets(complete,complete,&fuse,&projectile) && complete.size()==2);
    assert(BindSockets(own,stock,&fuse,(int*)nullptr) && own.size()==2);
    assert(BindSockets(own,stock,&fuse,&projectile));
    assert(BindSockets(own,stock,&fuse,&projectile) && own.size()==3 && stock.size()==1);
	// Matched hands mirror cant and elbow roll, never the other trigger.
	for (bool first : {false,true}) for (bool paired : {false,true}) {
		auto rest=GestureAt(1,1,0,first,paired,false,false);
		auto peak=GestureAt(.042f,1,0,first,paired,false,false);
		auto off=GestureAt(.042f,1,0,first,paired,true,false);
		auto sight=GestureAt(.042f,1,0,first,paired,false,true);
		auto settled=GestureAt(.28f,1,0,first,paired,false,false);
		assert(peak.pitch>0 && peak.back>0 && sight.pitch<peak.pitch);
		assert(peak.cant == -off.cant && peak.elbow == -off.elbow);
		assert(peak.trigger>rest.trigger && settled.trigger==rest.trigger);
		assert(settled.pitch==rest.pitch && settled.back==rest.back);
		assert(GestureAt(1,.085f,0,first,paired,false,false).lift<0);
		assert(GestureAt(1,1,1,first,paired,false,false).grip>rest.grip);
	}
	assert(GestureAt(.042f,1,0,true,true,false,false).back<GestureAt(.042f,1,0,false,true,false,false).back);
	assert(GestureAt(.042f,1,0,true,true,false,false).back>GestureAt(.042f,1,0,true,false,false,false).back);
	for (float a : {.19f,.30f,.42f}) for (float b : {.18f,.28f,.39f})
		for (float r : {.05f,.30f,.42f,.58f,.95f}) {
			auto tri=Triangle(a,b,r);
			assert(std::abs(std::hypot(tri.along,tri.across)-a)<1e-5f);
			assert(std::abs(std::hypot(tri.reach-tri.along,tri.across)-b)<1e-5f);
		}
	assert(!Triangle(0,.3f,.45f).reach && !Triangle(.32f,.28f,0).reach);
	std::puts("ARC-7 arms: single, dual, mirrored, ADS, draw, recovery and reach passed");
	ARC::Arc7::Motion right, left;
	ARC::Arc7::Fire(true);
	left.Tick(.04f, ARC::Arc7::shots[1], true);
	right.Tick(.04f, ARC::Arc7::shots[0], true);
	assert(right.age == 1 && right.angle == 0 && left.age == 0 && left.angle == 0);
	left.Tick(.105f,1,true);
    assert(std::abs(left.angle-17.f*.01745329252f)<.0001f);
    left.Tick(.4f,3,true);
    left.Tick(.4f,3,true);
	assert(std::abs(left.angle - 2.35619449f) < .001f);
	left.Tick(.01f, 5, false);
	left.Tick(.01f, 5, true);
	assert(left.angle == 0 && left.age == 1);
	std::puts("ARC-7 recipe, independent fire, drum travel and unequip passed");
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
