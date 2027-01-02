#include "../plugins/ArcaneConduit/src/AstralCrystal.h"
#include "../plugins/ArcaneConduit/src/WeaveShadow.h"
#include <cassert>
#include <cstdio>
#include <random>

using namespace ARC::AstralFire;
namespace Surface=ARC::WeaveSurface;
constexpr ARC::WeaveMesh::Basis axes{{0,0,1},{1,0,0},{0,1,0}};

// Match the diagnostic water dose and the default rotating template. Compare
// with an identical dry launch, including the final partial collision tick.
static void TestMovingCrystal(double coat)
{
	const Motion motion{{},{0,0,16},{},{1,0,0},{0,1,0},.45,.3,6};
	Crystal ice;
	ice.Charge(coat,20);
	Converter c(17,384);
	Lamp lamp;
	double peak=0,emitted=0;
	unsigned lit=0;
	for(unsigned tick=0;tick<40;++tick) {
		const auto a=motion.At(tick*dt),b=motion.At((tick+1)*dt);
		const bool last=tick==39;
		const auto limit=last?.5:1.;
		ice.Exchange(20,1,dt*limit);
		ice.water.surface={{a.cryonic.center,0},{b.cryonic.center,0}};
		assert(c.Step({17,tick,a,b,limit,last},std::span<Patch>(&ice.water,coat>0?1u:0u),&axes,true));
		peak=std::max(peak,ice.Radius());
		emitted+=c.LightJ();
		if(lamp.Tick(c.LightJ(),dt,false)>0) ++lit;
	}
	assert(c.Done() && std::abs(emitted-lamp.spent-lamp.buffer)<1e-7);
	const auto pieces=ice.Break();
	if(coat==0) {
		assert(!lit && peak==0 && pieces[0].grams==0);
		return;
	}
	assert(lit>1 && peak>.002 && pieces[2].grams>0);
	assert(std::abs(pieces[0].grams+pieces[1].grams+pieces[2].grams+ice.runoff-10*coat)<1e-7);
	ARC::WeaveShadow::Cube shadow;
	const auto mesh=Surface::Evaluate(axes,{{.45,0,0},peak});
	for(auto face:Surface::faces)
		shadow.Triangle(mesh.vertices[face[0]],mesh.vertices[face[1]],mesh.vertices[face[2]]);
	assert(shadow.hits && shadow.blocks);
	std::printf("Moving crystal peak %.5f m, %u lit ticks, %.5f g fragmented, %u depth hits\n",
		peak,lit,ice.fractured,shadow.hits);
}

int main()
{
	TestMovingCrystal(0);
	TestMovingCrystal(.015);
	static_assert(Surface::faces.size()==16 && Surface::vertices.size()==10);
	const Sphere full{{},1}, seed{{},.002}, point{{0,0,1},0};
	const auto mesh=Surface::SweepRegion(axes,{full,full});
	const Sphere outside{{.55,0,.7},0};
	assert(!mesh.Contact({outside,outside}).Hit());
	const auto grow=Surface::SweepRegion(axes,{seed,full}).Contact({point,point});
	const auto melt=Surface::SweepRegion(axes,{full,seed}).Contact({point,point});
	assert(grow.Hit() && grow.enter>.66 && grow.enter<.67 && melt.Hit());
	assert(std::abs(grow.enter+melt.leave-1)<1e-8);
	const Track moving{{{0,0,3},0},{{0,0,-3},0}};
	assert(!mesh.Contact(moving,.24).Hit() && mesh.Contact(moving,.26).Hit());
	auto rotated=mesh;
	rotated.end=Surface::Evaluate({{1,0,0},{0,1,0},{0,0,1}},full);
	assert(rotated.Contact(moving).result==ARC::WeaveSpatial::Result::Unknown);
	// Independent pentagon cross sections, avoiding quantization boundaries.
	std::mt19937 rng(154);
	std::uniform_real_distribution<double> dist(-1.6,1.6);
	int checks=0;
	for (int i=0;i<12000;++i) {
		const Point a{dist(rng),dist(rng),dist(rng)}, b{dist(rng),dist(rng),dist(rng)};
		const auto hit=mesh.Contact({{a,0},{b,0}});
		assert(hit.result!=ARC::WeaveSpatial::Result::Unknown);
		for (int j=0;j<=12;++j) {
			const auto t=j/12.;
			const auto p=a+(b-a)*t;
			const auto scale=(1-.875*(p.z+.75)/2.25);
			double edge=std::max(-.75-p.z,p.z-1.5);
			for (int k=0;k<5;++k) {
				const double angle=3.141592653589793*(.7+.4*k);
				edge=std::max(edge,p.x*std::cos(angle)+p.y*std::sin(angle)-.809016994*scale);
			}
			if (std::abs(edge)<.001) continue;
			assert((edge<0)==(hit.Hit() && hit.enter<=t && t<=hit.leave));
			++checks;
		}
	}
	Crystal ice;
	ice.Charge(0,20);
	assert(ice.Solid()==0);
	ice.Charge(1,20);
	assert(ice.grams==1.5 && ice.Solid()==0);
	ice.Exchange(-80,0,1);
	assert(ice.ambientJ==0);
	Converter c(1,384);
	const Pose pose{{{0,.45,0},.16},{{0,-.45,0},.16},{}};
	ice.water.surface={{{0,.45,0},0},{{0,.45,0},0}};
	Lamp glow;
	double photons=0;
	for (unsigned i=0;i<60;++i) {
		const auto radius=ice.Radius();
		assert(c.Step({1,i,pose,pose,1},{&ice.water,1},&axes,true));
		assert(ice.Radius()>=radius);
		photons+=c.LightJ();
		const double strength=glow.Tick(c.LightJ(),dt,false);
		assert(strength>=0 && strength<=1);
	}
	assert(glow.spent>0 && std::abs(photons-glow.buffer-glow.spent)<1e-7);
	Lamp pulse;
	for (int i=0;i<10;++i) pulse.Tick(i ? 0 : 100,dt,true);
	assert(std::abs(pulse.spent-100)<1e-7);
	assert(ice.Solid()>1.49 && ice.water.joules<0);
	auto warm=ice;
	for (int i=0;i<600;++i) warm.Exchange(200,2,dt);
	assert(warm.Solid()==0);
	for (double heat : {0.,300.}) {
		auto sample=ice;
		sample.water.Apply(heat);
		const double energy=sample.water.joules;
		double mass=0,q=0;
		for (auto f : sample.Break()) { mass+=f.grams; q+=f.joules; }
		assert(mass>0 && std::abs(mass+sample.runoff-1.5)<1e-7);
		assert(std::abs(q+sample.water.joules-energy)<1e-7 && sample.Break()[0].grams==0);
	}
	std::printf("WeaveSurface passed %d samples, growth, melt, fracture, lights\n",checks);
}
