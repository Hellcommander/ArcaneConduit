#include "../plugins/ShipWeaponPowers/src/LivingVitals.h"
#include <cassert>
#include <string_view>

int main()
{
    using namespace std::literals;
    SWP::Animal::Vitals animal, second;
    assert(animal.Mood(1,0,false,false) == "Calm"sv);
    assert(animal.Mood(1,0,false,true) == "Alert"sv);
    for (int i=0; i<4000; ++i) animal.Tick(.25f,true);
    assert(animal.stamina == 0 && animal.hunger == 1);
    assert(animal.Mood(1,0,false,false) == "Exhausted"sv);
    for (int i=0; i<800; ++i) animal.Tick(.25f,false);
    assert(animal.stamina == 1 && animal.Mood(1,0,false,false) == "Hungry"sv);
    animal.Feed(1.2f);
    assert(animal.hunger == 0 && animal.stamina == 1);
    assert(animal.Mood(1,1,false,false) == "Agitated"sv);
    assert(animal.Mood(1,1,true,true) == "Feeding"sv);
    animal.Hit(.5f);
    animal.Hit(.001f);
    assert(animal.flinch == 1 && animal.Mood(1,1,true,true) == "Hurt"sv);
    animal.Tick(1,false);
    assert(animal.flinch == 0 && animal.Mood(.25f,0,false,false) == "Hurt"sv);
    assert(second.hunger == .2f && second.stamina == 1 && second.flinch == 0);
}
