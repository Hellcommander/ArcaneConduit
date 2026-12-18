#include "../plugins/ArcaneConduit/src/ThermalWind.h"
#include <cassert>
#include <limits>
int main()
{
	using namespace ARC::ThermalWind;
	Field f;
	Vec p{30.f,0.f,0.f};
	f.Heat({},50.f,70.f);
	float up=f.Sample(p,1.225f).z;
	assert(up>0 && f.Sample({},1.f).z==0 && f.Sample(p,0.f).z==0);
	assert(f.Sample({500.f,0,0},1.f).z==0 && f.Sample(p,0.6125f).z==up/2);
	f.Heat({},50.f,-70.f);
	assert(f.Sample(p,1.f).z==0);
	f.Advance(.01f);
	f.Heat({},50.f,-70.f);
	assert(f.Sample(p,1.225f).z==-up);
	f.Pulse({},60.f,false);
	assert(f.Sample(p,1.f).x==0);
	f.Advance(.01f);
	auto v=f.Sample(p,1.f);
	assert(v.x>0 && v.z==0 && f.Sample({-30,0,0},1.f).x==-v.x);
	f.Advance(.16f);
	assert(std::abs(f.Sample(p,1.f).x-v.x*.5f)<1e-5f);
	f.Advance(.17f);
	assert(f.Sample(p,1.f).x==0);
	f.Pulse({},60.f,true);
	f.Advance(.01f);
	assert(f.Sample(p,1.f).x<0);
	f.Advance(1.f);
	f.Heat({},30.f,std::numeric_limits<float>::infinity());
	assert(f.Sample(p,1.f).z==0);
	for(int i=0;i<1000;i++) {f.Heat({},70.f,500.f); f.Pulse({},50.f,false);}
	assert(f.Sample(p,2.f).z<=5.001f);
	f.Advance(.01f);
	assert(f.Sample(p,2.f).x<=5.001f);
	f.Advance(1.f);
	assert(f.Sample(p,1.f).x==0);
}

