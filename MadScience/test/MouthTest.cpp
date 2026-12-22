#include "../plugins/ShipWeaponPowers/src/LivingVitals.h"
#include "../plugins/ArcaneConduit/src/MouthInput.h"
#include <cassert>
#include <limits>
#include <cstdio>

int main(){
    using SWP::Animal::progression;
    const auto first=progression(0);
    assert(first.cap==20 && first.xpMultiplier==1.f && first.cycles==0);
    const auto second=progression(1);
    assert(second.cap==22 && second.xpMultiplier==1.1f);
    const auto fifth=progression(5);
    assert(fifth.cap==30 && fifth.xpMultiplier==1.5f);
    assert(progression(10).cap==40 && progression(100).xpMultiplier==2.f);
    assert(progression(100).cap==40 && progression(-1).cap==20);
    assert(progression(NAN).cycles==0 && progression(INFINITY).cycles==0);
    assert(progression(5,30,0,0).cap==30 && progression(5,30,0,0).xpMultiplier==1.f);
    assert(progression(3,25,1,.25f).cap==28 && progression(3,25,1,.25f).xpMultiplier==1.75f);
    assert(progression(10,INT_MAX).cap==INT_MAX);
    puts("Unity cap, XP bonus, custom settings and fallback checks passed");
    SWP::Animal::Exploration trip;
    assert(trip.sample(1,0,0,.25f)==0);
    assert(trip.sample(1,0,0,.25f)==0);
    assert(trip.sample(1,.1f,0,.25f)==0 && trip.metres==0);
    assert(trip.sample(1,1000,0,.25f)==0 && trip.metres==0);
    assert(trip.sample(1,1012,0,.25f)==0);
    assert(trip.sample(1,1024,0,.25f)==0);
    assert(trip.sample(1,1024,3,.25f)==1 && trip.metres==2);
    assert(trip.sample(2,1040,3,.25f)==0 && trip.metres==0);
    assert(trip.sample(2,1050,3,.1f)==0);
    assert(trip.sample(2,1054,3,.15f)==0 && trip.metres==14);
    assert(trip.sample(2,1070,3,1.f)==0 && !trip.body);
    assert(trip.sample(0,1070,3,.25f)==0 && !trip.body);
    assert(trip.sample(2,NAN,3,.25f)==0 && !trip.body);
    using namespace ARC::Mouth;
    Pull input;
    auto tick=[&](bool down,float dt=.1f){return input.update(1,2,3,down,dt,5);};
    assert(input.start(1,2,3,Mode::Tap)==Action::Fire);
    assert(tick(true)==Action::None && tick(false)==Action::None);
    assert(input.start(1,2,3,Mode::Channel)==Action::Fire);
    for(int i=0;i<20;i++) assert(tick(true)==Action::None && input.active);
    assert(tick(false)==Action::None && !input.active);
    assert(input.start(1,2,3,Mode::Charge)==Action::None);
    assert(input.power(.5f,.3f)==.3f);
    assert(tick(true,.25f)==Action::None);
    assert(std::abs(input.power(.5f,.3f)-.65f)<.0001f);
    assert(tick(false,.25f)==Action::Fire && input.power(.5f,.3f)==1.f);
    assert(tick(false)==Action::None);
    assert(input.start(1,2,3,Mode::Place)==Action::Aim);
    assert(tick(true)==Action::Aim && tick(false)==Action::Fire);
    assert(input.power(.5f,.3f)==1.f && tick(false)==Action::None);
    input.start(1,2,3,Mode::Place);
    assert(input.update(1,2,3,true,.2f,.1f)==Action::Cancel && tick(false)==Action::None);
    for(auto mode:{Mode::Charge,Mode::Place,Mode::Channel}){
        input.start(1,2,3,mode);
        assert(input.update(4,2,3,false,.1f,5)==Action::Cancel);
        input.start(1,2,3,mode);
        assert(input.update(1,5,3,true,.1f,5)==Action::Cancel);
        input.start(1,2,3,mode);
        assert(input.update(1,2,4,false,.1f,5)==Action::Cancel);
        assert(!input.active && tick(false)==Action::None);
    }
    std::puts("Tap, hold, release, charge curve, placement, timeout and ownership changes passed");
    float ship=12.f;
    int payments=0;
    auto debit=[&](float amount){ship-=amount;++payments;return true;};
    assert(sustain(ship,0,debit) && payments==0);
    for(int i=0;i<4;++i) assert(sustain(ship,3,debit));
    assert(!sustain(ship,3,debit) && payments==4 && ship==0);
    assert(!sustain(ship,-1,debit));
    assert(!sustain(5,2,[](float){return false;}));
    std::puts("Channel upkeep, exhaustion and failed debits passed");
    using namespace SWP::Animal;
    static_assert(essenceMax==1000.f);
    float balance=1000;
    int attempts=0;
    auto pay=[&](float n){balance-=n;return true;};
    auto refund=[&](float n){balance+=n;};
    auto fire=[&]{++attempts;return true;};
    assert(cast(balance,1001,pay,fire,refund)==CastResult::insufficient);
    assert(cast(balance,5,[](float){return false;},fire,refund)==CastResult::insufficient);
    assert(attempts==0 && balance==1000);
    assert(cast(balance,60,pay,[]{return false;},refund)==CastResult::refused);
    assert(balance==1000);
    assert(cast(balance,60,pay,fire,refund)==CastResult::fired);
    assert(attempts==1 && balance==940);
    std::puts("Ship cast payment, refusal, refund and single dispatch passed");
    Vitals a,b;
    assert(!a.conversionDue(.75f));
    assert(!b.conversionDue(.75f));
    assert(a.conversionDue(.75f));
    assert(!a.conversionDue(.01f));
    assert(!b.conversionDue(0));
    assert(!convert(essenceMax,200,1).essence);
    assert(!convert(0,20,1).essence);
    assert(!convert(0,200,.2f).essence);
    assert(!convert(0,std::numeric_limits<float>::quiet_NaN(),1).essence);
    auto full=convert(0,200,1);
    assert(full.essence==30 && full.power==6 && full.effort==.015f);
    auto last=convert(essenceMax-5,200,1);
    assert(last.essence==5 && last.power==1);
    for(float power:{0.f,19.f,21.f,23.f,200.f})
        for(float stamina:{0.f,.2f,.205f,.21f,1.f})
            for(float current:{0.f,970.f,995.f,1000.f}){
                auto c=convert(current,power,stamina);
                assert(current+c.essence<=essenceMax);
                assert(power-c.power>=std::min(power,20.f)-.00001f);
                assert(stamina-c.effort>=std::min(stamina,.2f)-.00001f);
                assert(std::abs(c.essence-5*c.power)<.00001f);
                assert(std::abs(c.essence-2000*c.effort)<.00001f);
            }
    std::puts("Ship essence capacity, isolated timers, conversion ratios and reserve floors passed");
}
