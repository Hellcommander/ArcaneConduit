#include "../plugins/ArcaneConduit/src/PhaseChange.h"
#include <cassert>
#include <cmath>
#include <limits>

int main()
{
	using namespace ARC::MaterialThermal;
	FLP::Catalog::Def defs[23]{};
	auto get = [&](unsigned id) -> const auto& { assert(id < 23); return defs[id]; };
	for (auto i : {0,2,8,18,22}) defs[i].defined = true;
	auto& lava = defs[2];
	lava.becomeSolid = 22;
	lava.meltC = 700.f;
	auto& water = defs[0];
	water.becomeSolid = 8;
	water.freezeC = 0.f;
	water.becomeGas = 18;
	water.vaporizeC = 100.f;
	defs[18].gas = true;
	auto near = [](float a,float b){return std::abs(a-b)<0.002f;};
	auto cooling = OneWay(2,660.f,false,get);
	assert(cooling.material==2 && cooling.temperatureC==700.f && near(cooling.stored,-30.f));
	auto glass = OneWay(2,540.f,false,get);
	assert(glass.material==22 && near(glass.temperatureC,700.f-20.f/.75f) && !glass.stored);
	assert(OneWay(22,1500.f,false,get).material==22);
	assert(OneWay(0,-100.f,true,get).material==0);
	assert(OneWay(0,100.f,true,get).stored==0.f);
	auto steam = OneWay(0,100.f+2274.64f/4.184f,true,get);
	assert(steam.material==18 && near(steam.temperatureC,110.f));
	assert(OneWay(18,-100.f,false,get).material==18);
	auto half = OneWay(0,100.f+1128.f/4.184f,true,get);
	assert(half.material==0 && near(half.stored,1128.f) && half.temperatureC==100.f);
	for (float mass : {40.f,20.f,5.f}) {
		const auto p=FlightProfile(mass,0,8,0,0.f);
		auto s=Step({100.f,1.f},p,mass*1146.64f,100.f,1.f,0.f);
		s=FromEnthalpy(Enthalpy(s,p)+half.stored*mass,p);
		auto result=OneWay(0,s.temperatureC,true,get);
		assert(result.material==18 && near(result.temperatureC,110.f));
	}
	auto undo=OneWay(2,700.f+(cooling.stored+45.f)/SpecificHeat(2),false,get);
	assert(!undo.stored && near(undo.temperatureC,720.f));
	lava.becomeSolid=2;
	assert(!OneWay(2,550.f,false,get).stored);
	lava.becomeSolid=5000;
	assert(OneWay(2,550.f,false,get).material==2);
	defs[18].gas=false;
	assert(OneWay(0,900.f,true,get).material==0);
	assert(OneWay(0,std::numeric_limits<float>::infinity(),true,get).material==0);
}

