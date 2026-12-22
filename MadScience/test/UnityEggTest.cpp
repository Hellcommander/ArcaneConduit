#include "../plugins/ShipWeaponPowers/src/UnityEgg.h"
#include "../plugins/ShipWeaponPowers/src/ShipBlueprintData.h"
#include "../plugins/ShipWeaponPowers/src/EggStorageData.h"
#include <cassert>
#include <chrono>
#include <iostream>

int main(){
    using namespace SWP::Egg;
    Json traits={{"level",27},{"xp",25.5},{"xpTotal",2500.5},{"trust",.88},
        {"mutations",{1,4,9}},{"abilityFavs",{2,3}},{"researchInvested",4},
        {"organs",Json::array()},{"armor",Json::array()},{"spineIds",{12345}},
        {"baseVisualScale",2},{"tempScaleLeft",17}};
    Strings design={"layout","Call sign","2","0.4","token","2","0","0","0","0","-3","20|4|5","3","Barrel|20|3|4"};
    auto first=make(10,0x14b,"a",traits,design);
    assert(valid(first) && !ready(first,10) && !ready(first,9) && ready(first,11));
    assert(cycle(11)==11 && cycle(34)==34 && cycle(NAN)==-1);
    assert(!first["traits"].contains("spineIds") && !first["traits"].contains("baseVisualScale"));
    assert(first["traits"]["level"]==27 && first["traits"]["mutations"]==traits["mutations"]);
    auto second=make(11,0x14f,"b",traits,design);
    {
        using namespace SWP::Storage;
        auto loaded=first;
        Json ammo={{"base",{{"plugin","Starfield.esm"},{"local",123},{"type",49}}},
                   {"mods",Json::array()},{"count",40}};
        Json gun={{"base",{{"plugin","Weapon.esm"},{"local",45},{"type",48}}},
                  {"mods",Json::array({{{"plugin","Upgrade.esm"},{"local",12},{"type",152}}})},{"count",1}};
        Rows hold,locker,empty;
        assert(merge(hold,ammo) && merge(hold,ammo) && hold.size()==1);
        assert(merge(locker,gun));
        auto other=gun;
        other["mods"][0]["local"]=13;
        assert(merge(locker,other) && locker.size()==2);
        assert(snapshot(loaded,10,"hold",hold) && snapshot(loaded,10,"box1",locker));
        assert(snapshot(loaded,10,"box2",hold));
        assert(snapshot(loaded,10,"box2",empty));
        assert(!snapshot(loaded,11,"hold",empty));
        assert(refresh(loaded,10,"a",traits) && rebind(loaded,11,"a"));
        assert(!snapshot(loaded,11,"box1",empty) && !snapshot(loaded,11,"hold",empty));
        Rows present;
        assert(merge(present,ammo));
        auto& cargo=loaded["storage"]["hold"];
        assert(next(cargo,11,present)["count"]==40);
        auto resumed=Json::parse(cargo.dump());
        assert(merge(present,ammo));
        assert(next(resumed,11,present).is_null());
        assert(next(resumed,11,empty).is_null());
        assert(next(cargo,11,present).is_null() && snapshot(loaded,11,"hold",empty));
        auto& bin=loaded["storage"]["box1"];
        auto firstGrant=next(bin,11,empty);
        assert(firstGrant["count"]==1);
        Rows received;
        assert(merge(received,firstGrant));
        auto secondGrant=next(bin,11,received);
        auto interrupted=Json::parse(bin.dump());
        assert(interrupted["items"].size()==2 && next(interrupted,12,empty)==firstGrant);
        Rows mismatched;
        assert(merge(mismatched,firstGrant) && merge(mismatched,firstGrant));
        assert(next(bin,11,mismatched)==false);
        assert(secondGrant!=firstGrant && merge(received,secondGrant));
        assert(next(bin,11,received).is_null() && bin["items"].size()==2);
        assert(next(loaded["storage"]["box2"],11,empty).is_null());
        assert(rebind(loaded,12,"a") && next(bin,12,empty).is_object());
        assert(next(cargo,12,empty).is_null() && !second.contains("storage"));
        Json orphan={{"cycle",10},{"items",Json::array({ammo})}};
        assert(next(orphan,11,present,true)["count"]==40);
        auto retry=Json::parse(orphan.dump());
        assert(next(retry,11,present,true)["count"]==40);
        assert(merge(present,ammo) && next(retry,11,present,true).is_null());
        assert(retry["items"].empty() && next(retry,11,present,true).is_null());
        assert(present.begin()->second["count"]==120);
        auto overflow=Json{{"cycle",10},{"items",Json::array({ammo})}};
        overflow["items"][0]["count"]=INT32_MAX;
        assert(next(overflow,11,present,true)==false);
        auto bad=ammo;
        bad["count"]=-1;
        assert(!merge(hold,bad));
        bad["count"]=INT32_MAX;
        assert(!merge(hold,bad));
        std::cout<<"Cargo, individual lockers, attachments, emptying, retries and repeated Unity passed\n";
    }
    Json list=Json::array({first,second});
    assert(select(list,9)==-1 && select(list,10)==0 && select(list,11,0)==1 && select(list,11,1)==0);
    const auto dir=fs::temp_directory_path()/("UnityEggTest-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto file=dir/"eggs.json";
    assert(write(file,list) && read(file)==list);
    auto autoBook=list;
    Json module={{"plugin","Starfield.esm"},{"local",0x226642},{"type",65}};
    Json state=std::vector<unsigned>(17);
    Json part={{"module",module},{"extra",nullptr},{"state",state},{"paint",{{"DEFAULT",std::vector<unsigned>(10)}}}};
    Json layout={{"format",1},{"next",37},{"flags",4},{"name","Aurora"},{"guns",{3,1,UINT32_MAX}},
        {"blocks",Json::array({{1,2,3,4,5,6}})},{"parts",Json::array({part,part})}};
    layout["parts"][1]["state"][0]=std::bit_cast<unsigned>(-9.65f);
    layout["parts"][1]["state"][3]=std::bit_cast<unsigned>(1.57f);
    layout["parts"][1]["state"][6]=36;
    assert(SWP::Hull::valid(layout));
    for(auto bad:{Json(-1),Json(UINT64_MAX),Json(0x7fc00000),Json("x")}){
        auto damaged=layout;
        damaged["parts"][0]["state"][1]=bad;
        assert(!SWP::Hull::valid(damaged));
    }
    auto brokenPart=layout;
    brokenPart["parts"][0]["module"]["local"]=0xff123456;
    assert(!SWP::Hull::valid(brokenPart));
    brokenPart=layout;
    brokenPart["parts"][1]["paint"]["DEFAULT"].push_back(1);
    assert(!SWP::Hull::valid(brokenPart));
    autoBook[0]["shipbuilder"]=layout;
    autoBook[0]["rest"]=true;
    auto upgraded=traits;
    upgraded["level"]=28;
    upgraded["xpTotal"]=3125.5;
    upgraded["mutations"]={1,4,9,12};
    assert(refresh(autoBook[0],10,"a",upgraded));
    assert(autoBook[0]["traits"]["level"]==28 && autoBook[0]["traits"]["mutations"].size()==4);
    assert(!autoBook[0]["traits"].contains("spineIds") && autoBook[0]["design"]==design);
    assert(!refresh(autoBook[0],10,"a",traits));
    assert(!refresh(autoBook[0],10,"b",upgraded));
    assert(!refresh(autoBook[0],11,"a",upgraded));
    assert(!refresh(autoBook[0],9,"a",upgraded));
    Strings changed=design;
    changed[0]="2,0";
    for(int i=0;i<63;i++) changed[0]+=",1,0,0,0,0,0,0,0,100,1,0,0,0";
    changed[0]+=",3,132,0,0,0,0,0,0,100,1,0,0,0";
    changed[1]="Aurora";
    changed[4]="a";
    assert(refresh(autoBook[0],10,"a",upgraded,&changed));
    assert(autoBook[0]["rest"]==true && autoBook[1]==second && autoBook[0]["design"]==changed);
    auto invalid=changed;
    invalid.pop_back();
    assert(!refresh(autoBook[0],10,"a",upgraded,&invalid));
    assert(autoBook[0]["design"]==changed);
    assert(write(file,autoBook) && read(file)==autoBook);
    assert(rebind(autoBook[0],11,"a") && !ready(autoBook[0],11) && ready(autoBook[0],12));
    assert(!rebind(autoBook[0],11,"a") && autoBook[0]["design"][5]=="3");
    assert(refresh(autoBook[0],11,"a",upgraded));
    assert(!refresh(autoBook[0],10,"a",upgraded));
    assert(write(file,autoBook) && read(file)[0]["design"][1]=="Aurora");
    assert(read(file)[0]["shipbuilder"]==layout && !read(file)[1].contains("shipbuilder"));
    assert(rebind(autoBook[0],12,"a") && autoBook[0]["shipbuilder"]==layout);
    assert(autoBook[0]["design"][0]==changed[0]);
    std::cout<<"Repeated modules, placement, paint, weapon groups and second Unity crossing passed\n";
    auto legacy=first;
    legacy["hatched"]=true;
    assert(!refresh(legacy,11,"a",upgraded) && rebind(legacy,11,"a") && refresh(legacy,11,"a",upgraded));
    std::cout<<"Automatic growth, mutation, design, stale save, roster isolation and re-hatch checks passed\n";
    list[0]["hatched"]=true;
    assert(write(file,list) && !ready(read(file)[0],12) && select(read(file),12)==1);
    assert(read(file)[1]["design"]==design && read(file)[1]["traits"]["trust"]==.88);
    auto broken=list;
    broken[1]["design"][10]="1000";
    assert(!roster(broken));
    broken=list;
    broken[1]["traits"]["spineIds"]={777};
    assert(!write(file,broken) && read(file)==list);
    broken[1]=nullptr;
    assert(!roster(broken) && select(broken,11)==-1);
    assert(inbound(-1000,2500,400,6) && !inbound(1000,2500,400,6));
    assert(!inbound(-1000,2500,500,6) && !inbound(-100,1,10000,6));
    fs::remove(file);
    fs::remove(dir);
    std::cout<<"Unity egg round trip, roster, post-NG+10 hatching, invalid data and threat projection passed\n";
}
