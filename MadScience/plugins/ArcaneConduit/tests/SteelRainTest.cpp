#include "../src/SteelRain.h"
#include "../src/FieldContact.h"
#include <cassert>
#include <limits>

int main() {
    using namespace ARC;
    using json = nlohmann::json;
    for (float scale : {.5f,.75f,1.f,1.5f}) {
        for (int fps : {1,15,30,60,144}) {
            SteelRain::Sequence seq(scale);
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
            assert(hits==static_cast<int>(8*scale));
            assert(std::abs(hits*value-12.)<.00001 && !ticks.Next(31));
            assert(!seq.Advance(1.f,[](int){assert(false);}));
        }
    }
    SteelRain::Sequence hitch;
    int n=0;
    assert(!hitch.Advance(10.f,[&](int){++n;}));
    assert(n==8);
}
