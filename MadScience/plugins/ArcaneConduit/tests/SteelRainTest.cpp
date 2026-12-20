#include "../src/SteelRain.h"
#include "../src/SpellLimits.h"
#include "../src/Disaster.h"
#include "../src/FieldContact.h"
#include <cassert>
#include <limits>

int main() {
    using namespace ARC;
    using json = nlohmann::json;
    SpellLimits::Progress start{}, advanced{101,2}, end{65535,1000};
    assert(start.Magnitude()==100000 && start.Power()==10000);
    assert(advanced.Magnitude()==250000 && advanced.Power()==11500);
    assert(end.Magnitude()==10000000 && end.Power()==100000);
    auto high=R"(["Wind",[],{"effects":[["Contact",250000,0]],"payload":["Arc",240000,1]}])";
    assert(advanced.Allows(high) && !start.Allows(high));
    assert(!advanced.Allows(R"(["Wind",[],{"payload":[["Arc",250001,1]]}])"));
    assert(!advanced.Allows(R"(["Power",[["Fire",11501,100]]])"));
    Disaster::WindMarks wind;
    wind.Add(10,10);
    assert(wind.shear==5 && wind.momentum==6 && wind.Spend(Disaster::Kind::BLance)==3);
    assert(wind.Spend(Disaster::Kind::BLance)==0 && wind.Spend(Disaster::Kind::BSky)==5);
    wind.Add(1,1);
    assert(wind.Age(4.f) && !wind.shear && wind.momentum && !wind.Age(4.f));
    SpellForms::FieldTicks deep;
    deep.Prepare(R"(["Deep",[],{"field":"SteelRain","effects":[["Contact",100000,0]]}])",4.f,1.f);
    assert(json::parse(deep.instant)[2]["effects"][0][1] == 25000.);
    for (bool hail : {false,true})
    for (float scale : {.5f,.75f,1.f,1.5f}) {
        for (int fps : {1,15,30,60,144}) {
            SteelRain::Sequence seq(scale,hail);
            assert(std::abs(seq.duration - (hail ? 3.08f : 2.56f)*scale)<.00001f);
            SpellForms::FieldTicks ticks;
            auto recipe = R"(["Rain",[],{"field":"SteelRain","effects":[["Contact",12,0],["Slow",10,3]]}])";
            ticks.Prepare(recipe,static_cast<float>(seq.count),1.f);
            assert(ticks.count == seq.count);
            const double value=json::parse(ticks.instant)[2]["effects"][0][1].get<double>();
            assert(json::parse(ticks.timed)[2]["effects"][0][0]=="Slow");
            int hits=0;
            auto impact = [&](int n) { ++hits; assert(n==hits && ticks.Next(31)==n); };
            assert(seq.Advance(-1.f,impact));
            assert(seq.Advance(std::numeric_limits<float>::quiet_NaN(),impact));
            assert(hits==0);
            for (int frame=0; frame<fps*5; ++frame) {
                if (!seq.Advance(1.f/fps,impact)) break;
                assert(seq.Progress()>=0 && seq.Progress()<=1);
            }
            assert(hits==static_cast<int>(std::round((hail ? 10 : 8)*scale)));
            assert(std::abs(hits*value-12.)<.00001 && !ticks.Next(31));
            assert(!seq.Advance(1.f,[](int){assert(false);}));
        }
    }
    Disaster::WeatherMark mark;
    assert(!mark.Spend(0.f));
    for (int stacks=2;stacks<=10;stacks+=2) {
        mark.AddWater(stacks);
        assert(mark.Spend(0.f)==stacks/2 && !mark.Spend(1.f));
    }
    assert(!mark.Age(5.1f) && mark.Spend(.8f)==4);
    mark.AddWater(14);
    mark.rimeTime=5.f;
    assert(mark.Charge(0)==10 && mark.Age(4.f) && !mark.Age(1.1f) && !mark.Charge(0));
    using Disaster::Kind;
    for (int stacks=1;stacks<=12;++stacks) {
        Disaster::WeatherMark mixed;
        mixed.AddHeat(stacks);
        mixed.AddRime(stacks);
        mixed.AddWater(4);
        const int n=std::clamp(stacks/2,1,5);
        assert(mixed.Harvest(Kind::Flare,0)==n && !mixed.Harvest(Kind::Flare,1));
        assert(mixed.Harvest(Kind::Freeze,0)==n && !mixed.Harvest(Kind::Freeze,1));
        assert(mixed.Harvest(Kind::Sheet,0)==2);
        mixed.AddRime(3);
        mixed.Age(3);
        mixed.AddHeat(4);
        assert(mixed.Age(2.01f) && !mixed.rimed && mixed.parched==4);
        assert(!mixed.Age(3.f));
    }
    Disaster::WeatherMark cap;
    cap.AddHeat(9); cap.AddWater(10); cap.AddRime(10);
    assert(!cap.Break(Kind::Flare) && cap.parched==9);
    assert(cap.Break(Kind::Sheet) && !cap.Break(Kind::Sheet) && cap.rimed==10);
    cap.AddHeat(1);
    assert(cap.Break(Kind::Flare) && cap.Break(Kind::Freeze));
    assert(!cap.Break(Kind::Freeze) && !cap.Break(Kind::Flare));
    Disaster::Shelter shelter;
    shelter.previous=100.f;
    assert(shelter.Refund(80.f)>4.59f && shelter.Refund(80.f)==0.f);
    assert(shelter.Refund(200.f)==0.f && shelter.Refund(1.f)<20.41f && shelter.remaining==0.f);
    assert(Disaster::EyePhase(1)==Kind::Rain && Disaster::EyePhase(2)==Kind::Sun);
    assert(Disaster::EyePhase(3)==Kind::Fog && Disaster::EyePhase(4)==Kind::Rain);
    assert(std::abs(Disaster::Power(true,true)-1.476)<.00001);
    for (auto key:{"Weatherwise","EyeOfTheTempest","RainShadow","HeartOfTheTempest","BreakingWeather","Heatstroke"})
        assert(Disaster::Find(key)->Aura());
    for (auto key:{"Whiteout","StormCell","Rainfront","FreezingFog","SunDog","BlackIce"})
        assert(!Disaster::Find(key)->Aura());
    {
        Disaster::FieldSlots normal{2,false};
        assert(normal.Full(2) && normal.Limit(2)==2);
        Disaster::FieldSlots entering{2,true};
        assert(!entering.Full(2) && entering.Limit(2)==6);
        Disaster::FieldSlots live;
        live.Include(*Disaster::Find("Weatherwise"));
        live.Include(*Disaster::Find("RainShadow"));
        assert(live.used==0 && live.Limit(2)==6);
        for (auto key:{"Rainfront","HighSun","FreezingFog","StormCell","Whiteout","BlackIce"}) {
            assert(!live.Full(2));
            live.Include(*Disaster::Find(key));
        }
        assert(live.Full(2) && live.used==6 && !live.Full(8) && live.Limit(8)==8);
        Disaster::FieldSlots after{3,false};
        assert(after.Limit(2)==2 && after.Full(2));
    }
    assert(!Disaster::Find("FlashFreeze"));
    std::string hydraulic=R"(["Mixed",[],{"effects":[["Arc_MGEF_Contact",26,0],["Arc_MGEF_Arc",7,0],["Arc_MGEF_Slow",30,2]]}])";
    assert(SpellForms::ExtractPressure(hydraulic)==26.);
    assert(json::parse(hydraulic)[2]["effects"].size()==2 && SpellForms::ExtractPressure(hydraulic)==0.);
    assert(Disaster::Hydraulic::Physical(30,100,false)==20);
    assert(Disaster::Hydraulic::Physical(30,100,true)==24);
    assert(Disaster::Hydraulic::Wounds(20,.3f)==6 && Disaster::Hydraulic::Wounds(20,.2f)==4);
    Disaster::Hydraulic bleed;
    bleed.Cut(6,false);
    assert(bleed.Bleed(.5f)==0 && bleed.Bleed(.5f)==6 && bleed.Bleed(2.f)==12);
    assert(bleed.Cut(0,true)==3 && !bleed.Bleed(1.f));
    Disaster::WeatherMark water;
    water.AddWater(10);
    assert(!water.hydraulic.Soak(11) && water.Break(Kind::Sheet));
    assert(water.hydraulic.Soak(1) && !water.hydraulic.saturation);
    assert(!water.hydraulic.Cut(3,false) && !water.hydraulic.Cut(2,false));
    assert(water.hydraulic.Cut(0,true)==2 && !water.hydraulic.Cut(0,true));
    assert(water.hydraulic.Cut(30,false)==6);
    water.hydraulic.Cut(2,false);
    water.hydraulic.Soak(5);
    assert(water.Age(6.1f) && !water.hydraulic.saturation && water.hydraulic.cuts==2);
    assert(!water.Age(2.f));
    int hydros=0;
    for (const auto& item:Disaster::patterns) if (item.Water()) ++hydros;
    assert(hydros==22);
    int windCount=0,kitCount=0,petCount=0;
    for (const auto& item:Disaster::patterns) if (item.Wind()) {
        ++windCount;
        if (item.GaleKit()) ++kitCount;
        if (item.AirPet()) { ++petCount; assert(item.Aura()); }
        assert(!item.Water() && !item.Weather());
        assert(Disaster::Find(item.key)==&item);
        Disaster::Plan plan;
        plan.Set(item,1,1);
        if (item.kind==Disaster::Kind::BHeart) assert(plan.Hits()==6);
        if (item.kind==Disaster::Kind::BGale) assert(item.Aura() && plan.Life()==25.f);
        if (item.kind==Disaster::Kind::BStorm) assert(plan.Hits()==50);
    }
    assert(windCount==29 && kitCount==22 && petCount==2);
    assert(!Disaster::Find("Storm"));
    for (const auto& p:Disaster::patterns) {
        assert(Disaster::Find(p.key)==&p);
        for (float size : {.5f,1.f,1.5f}) for (float life : {.5f,.75f,1.f,1.5f})
        for (float dt : {1.f/144,1.f/30,.2f,20.f}) {
            Disaster::Plan plan;
            plan.Set(p,size,life);
            assert(plan.lanes>=1 && plan.lanes<=9);
            assert(plan.reach==size*p.reach);
            assert(plan.Hits()>=1 && plan.Due(plan.Total())<=plan.Life()+.0001f);
            if (p.Weather() && life==1.f) {
                if (p.kind==Kind::Cell || p.kind==Kind::Dog) {
                    assert(plan.steps==12 && p.Repeats()==2 && plan.Hits()==12);
                    Disaster::Plan hot;
                    hot.Set(p,size,life,true);
                    assert(hot.steps==15 && hot.Life()==plan.Life());
                }
                if (p.Tempest()) assert(p.Aura() && !p.Aimed());
                if (p.kind==Kind::Eye) assert(plan.steps==40 && plan.Hits()==40);
                if (p.kind==Kind::Wise) assert(plan.steps==15 && plan.Hits()==15);
                if (p.kind==Kind::Heart) assert(plan.steps==150 && plan.Hits()==1);
                if (p.kind==Kind::Shadow) assert(plan.steps==20 && plan.Hits()==20);
                if (p.kind==Kind::Heat) assert(plan.steps==16 && plan.Hits()==16);
                if (p.kind==Kind::Breaking) assert(plan.steps==150 && plan.Hits()==1);
                if (p.kind==Kind::White) assert(p.reach==12.f && plan.lanes==8);
                if (p.kind==Disaster::Kind::Dust)
                    assert(plan.lanes>=3 && plan.lanes<=7 && plan.steps==9 && p.Repeats()==2);
                if (p.kind==Disaster::Kind::Rod)
                    assert(p.Aimed() && plan.steps==12 && plan.Due(1)==.48f && p.Repeats()==3);
                if (p.StormPatch())
                    assert(p.Aimed() && plan.steps==26 && plan.Hits()==13 && plan.Due(1)==.16f);
                if (p.Finisher())
                    assert(plan.steps==5 && plan.Hits()==1 && p.Repeats()==5);
            }
            if (p.Spokes()) {
                assert(plan.lanes==8 && !p.Overhead() && p.Trail());
                if (life==1.f) {
                    assert(plan.Hits()==(p.kind==Disaster::Kind::Jagged ? 8 :
                        p.kind==Disaster::Kind::Shards ? 3 : 6));
                }
            }
            if (p.Ring()) assert(plan.Hits()==1);
            if (p.kind==Disaster::Kind::Thunder && life==1.f) assert(plan.Hits()==17);
            int ticks=0;
            float last=0.f;
            while (plan.Advance(dt,[&](int n){
                assert(n==++ticks && plan.Due(n)>last);
                last=plan.Due(n);
            })) assert(plan.elapsed<=plan.Life());
            assert(ticks==plan.Total());
            assert(!plan.Advance(1.f,[](int){assert(false);}));
            SpellForms::FieldTicks budget;
            const auto row=json::array({"Mix",json::array(),json{
                {"field",p.key},{"effects",{{"Contact",12,0},{"Arc",6,0},{"Slow",30,2}}}}});
            budget.Prepare(row.dump(),float(plan.Hits()),1.f);
            assert(json::parse(budget.timed)[2]["effects"].size()==1);
            auto hits=json::parse(budget.instant)[2]["effects"];
            assert(hits.size()==2 && std::abs(hits[1][1].get<double>()*plan.Hits()-6.)<.0001);
            for(int i=1;i<=plan.Hits();++i) assert(budget.Next(1)==i);
            assert(!budget.Next(1) && budget.Next(2)==1);
            if (p.Weather()) {
                SpellForms::FieldTicks powered;
                powered.Prepare(row.dump(),float(plan.Hits()),1.f,1,1.23);
                assert(powered.timed==budget.timed);
                const auto magnitude=json::parse(powered.instant)[2]["effects"][0][1].get<double>();
                assert(std::abs(magnitude*plan.Hits()-14.76)<.0001);
                SpellForms::FieldTicks bonus;
                bonus.Prepare(row.dump(),float(plan.Hits()),1.f,p.Repeats());
                assert(bonus.instant==budget.instant && bonus.timed==budget.timed);
                for (int i=1;i<=plan.Hits()*p.Repeats();++i) assert(bonus.Next(9)==i);
                assert(!bonus.Next(9));
                SpellForms::FieldTicks timed;
                timed.Prepare(R"(["Slow",[],{"field":"LightningRod","effects":[["Slow",30,2]]}])",12,1,3);
                assert(timed.Next(9)==1 && !timed.Next(9));
            }
        }
    }
    SteelRain::Sequence hitch;
    int n=0;
    assert(!hitch.Advance(10.f,[&](int){++n;}));
    assert(n==8);
}
