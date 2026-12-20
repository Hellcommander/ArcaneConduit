#include "../src/SteelRain.h"
#include "../src/Disaster.h"
#include "../src/FieldContact.h"
#include <cassert>
#include <limits>

int main() {
    using namespace ARC;
    using json = nlohmann::json;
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
                if (p.kind==Disaster::Kind::Dust)
                    assert(plan.lanes>=3 && plan.lanes<=7 && plan.steps==9 && p.Repeats()==2);
                if (p.kind==Disaster::Kind::Rod)
                    assert(p.Aimed() && plan.steps==12 && plan.Due(1)==.48f && p.Repeats()==3);
                if (p.kind==Disaster::Kind::Sheet)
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
