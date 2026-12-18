#include "../plugins/ArcaneConduit/src/MaterialHeat.h"
#include <cassert>
#include <cmath>

int main()
{
	using namespace ARC::MaterialThermal;
	const auto near = [](float a, float b) { return std::abs(a-b) < 0.001f; };
	const Profile p{ 10.f, 100.f, 0.f, true };
	State s{-10.f,0.f};
	s = Step(s,p,100.f,-10.f,1.f,0.f);
	assert(near(s.temperatureC,0.f) && near(s.liquidFraction,0.f));
	s = Step(s,p,50.f,0.f,1.f,0.f);
	assert(near(s.temperatureC,0.f) && near(s.liquidFraction,0.5f));
	assert(near(Enthalpy(s,p),50.f));
	s = Step(s,p,70.f,0.f,1.f,0.f);
	assert(near(s.temperatureC,2.f) && near(s.liquidFraction,1.f));
	// Remove heat through cooling: the plateau must solidify before cooling below melt.
	auto cooled = Step(State{0.f,0.5f},p,0.f,-10.f,1.f,std::log(2.f));
	assert(near(cooled.temperatureC,0.f) && near(cooled.liquidFraction,0.f));
	cooled = Step(cooled,p,0.f,-10.f,1.f,std::log(2.f));
	assert(near(cooled.temperatureC,-5.f));
	assert(DragHeatPower(0.f,1.f,30.f)==0.f);
	assert(near(DragHeatPower(1.f,0.1f,60.f)/DragHeatPower(1.f,0.1f,30.f),8.f));
	assert(near(DragHeatPower(1.f,0.2f,30.f)/DragHeatPower(1.f,0.1f,30.f),4.f));
	const float density = MixedDensity(0.9f,1.f,0.5f);
	assert(near(1.f/density,0.5f/0.9f+0.5f));
	assert(near(MixedDensity(0.9f,1.f,0.f),0.9f));
	assert(near(MixedDensity(0.9f,1.f,1.f),1.f));
	const Profile unphased{ 10.f,100.f,0.f,false };
	assert(near(Step({10.f,0.f},unphased,20.f,10.f,1.f,0.f).temperatureC,12.f));
	FLP::Catalog::Def ice{}, water{};
	ice.granular = true;
	ice.meltC = water.meltC = 0.f;
	ice.becomeLiquid = waterId;
	water.becomeSolid = iceId;
	assert(Reversible(iceId,waterId,ice,water));
	assert(!Reversible(7,waterId,ice,water));
	assert(LaunchTemperature(iceId,ice,25.f) == -10.f);
	assert(LaunchTemperature(waterId,water,-20.f) == 0.f);
	const auto pair = FlightProfile(2.f,iceId,iceId,waterId,0.f);
	assert(near(pair.capacity,4.186f) && near(pair.latent,668.f));
	const auto half = Step({-10.f,0.f},pair,375.86f,0.f,1.f,0.f);
	assert(near(half.temperatureC,0.f) && near(half.liquidFraction,0.5f));
	const auto warm = Step(half,pair,417.68f,0.f,1.f,0.f);
	assert(near(warm.temperatureC,10.f) && warm.liquidFraction == 1.f);
	const auto cold = FromEnthalpy(Enthalpy(warm,pair)-793.54f,pair);
	assert(near(cold.temperatureC,-10.f) && cold.liquidFraction == 0.f);
	const auto child = FlightProfile(1.f,waterId,iceId,waterId,0.f);
	assert(near(2.f*Enthalpy(warm,child),Enthalpy(warm,pair)));
	assert(near(SpecificHeat(25),0.449f) && near(SpecificHeat(999),0.75f));
	water.becomeSolid = 0;
	assert(!Reversible(iceId,waterId,ice,water));
}
