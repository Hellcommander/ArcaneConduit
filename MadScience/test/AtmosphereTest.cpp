#include "../plugins/CreatureMount/src/Atmosphere.h"
#include "../plugins/ShipWeaponPowers/src/SurfaceBattery.h"
#include <cassert>
#include <cstdio>
#include <limits>

int main()
{
    using namespace CMT::Atmosphere;
    assert(driveable(.1f,1.f,.1f));
    assert(driveable(-.28f,.85f,.3f));
    assert(!driveable(-.8f,1.f,.4f));
    assert(!driveable(.5f,.99f,.1f));
    assert(!driveable(.05f,.6f,.4f));
    assert(!driveable(std::numeric_limits<float>::quiet_NaN(),1.f,.2f));
    using namespace SWP::Battery;
    assert(cost(0,false)==8.f && cost(0,true)==2.f);
    assert(cost(20,false)==20.f && cost(20,true)==5.f);
    assert(cost(-1,true)==2.f);
    assert(surfaceDamage(1000.f)==35.f && surfaceDamage(0)==12.f);
    assert(std::abs(surfaceDamage(50.f)-15.f)<.001f);
    assert(impact(.5f,true)==.5f && impact(.5f,false)==.15f);
    assert(std::abs(surfaceBite(0,0)-3.6f)<.001f);
    assert(std::abs(surfaceBite(1,0)-7.2f)<.001f);
    assert(std::abs(surfaceBite(1,2)-8.4f)<.001f);
    assert(surfaceBite(2,99)==surfaceBite(1,2));
    assert(surfaceBite(std::numeric_limits<float>::quiet_NaN(),-1)==surfaceBite(0,0));
    std::puts("Ground slope, step, cliff, weapon costs and damage caps passed.");
    assert(speed(true, true) == 8.f);
    assert(speed(false, false) == 24.f);
    assert(speed(true, false) == 48.f);
    assert(!safeLanding(.64f) && safeLanding(.65f));
    assert(!safeLanding(std::numeric_limits<float>::quiet_NaN()));
    for (float dt : {.016f, .05f, .12f, .5f}) {
        float z = .05f;
        for (int i=0; i<100; ++i) z += vertical(z,0,false,dt);
        assert(z==hover);
        for (int i=0; i<10000; ++i) {
            const float dz=vertical(z,1,false,dt);
            assert(dz >= 0 && dz <= 1.441f);
            z+=dz;
        }
        assert(z==probe-8.f);
        assert(vertical(z,0,false,dt)==0.f);
        for (int i=0; i<3000; ++i) z+=vertical(z,-1,false,dt);
        assert(z==hover);
        z=300.f;
        for (int i=0; i<3000; ++i) {
            z+=vertical(z,0,true,dt);
            assert(z>=.049f);
        }
        assert(std::abs(z-.05f)<.001f);
    }
    std::puts("Cruise, precision, boost, climb, altitude hold, descent and landing passed.");
}
