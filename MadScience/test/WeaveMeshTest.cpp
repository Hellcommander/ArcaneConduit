#include "../plugins/ArcaneConduit/src/AstralFire.h"
#include "../plugins/ArcaneConduit/src/AstralRecipe.h"
#include <cassert>
#include <fstream>
#include <random>

using namespace ARC::AstralFire;
using namespace ARC::WeaveMesh;

int main(int argc, char** argv)
{
	const Basis axes{{1,0,0},{0,1,0},{0,0,1}};
	auto fixed = [](Point p) -> Track { return {{p,0},{p,0}}; };
	const auto a = axes.Evaluate({{},1}), b = axes.Evaluate({{10,0,0},1});
	const auto h = Clip(a,b,flameFaces,fixed({5,0,0}));
	assert(h.Hit() && std::abs(h.enter-.35)<1e-9 && std::abs(h.leave-.75)<1e-9);
	assert(!Clip(a,b,flameFaces,fixed({5,0,0}),.34).Hit());
	assert(!Clip(a,b,flameFaces,fixed({5,.6,.6})).Hit());
	auto bad = b;
	bad.vertices[2].x += 1;
	assert(Clip(a,bad,flameFaces,fixed({5,0,0})).result == Result::Unknown);
	// Radius grows from 1 to 2 over 2 m, then remains at 2.
	// At x=6 the tip arrives at x=3 and the tail leaves at x=11.
	assert(std::abs(ARC::WeaveMesh::Exposure(axes,{},{12,0,0},{6,0,0},1,6,2)-8./12)<1e-9);
	// x=2.375 enters during growth at x=.5 and leaves at x=7.375.
	assert(std::abs(ARC::WeaveMesh::Exposure(axes,{},{12,0,0},{2.375,0,0},1,6,2)-6.875/12)<1e-9);
	std::mt19937 gen(734);
	std::uniform_real_distribution<double> r(-3,3);
	auto point = [&]() -> Point { return {r(gen),r(gen),r(gen)}; };
	for (int i=0;i<10000;++i) {
		const Sphere first{point(),.01+std::abs(r(gen))}, last{point(),.01+std::abs(r(gen))};
		const Track target{{point(),0},{point(),0}};
		const auto interval = Clip(axes.Evaluate(first),axes.Evaluate(last),flameFaces,target);
		assert(interval.result != Result::Unknown);
		for (int j=0;j<=64;++j) {
			const double t = j/64.;
			const auto p=(target.start.center-first.center)*(1-t)+(target.end.center-last.center)*t;
			const double d = (p.x>=0 ? p.x/1.5 : -p.x/2.5)+std::abs(p.y)+std::abs(p.z);
			assert((d<=first.radius*(1-t)+last.radius*t)==
				(interval.Hit() && t>=interval.enter && t<=interval.leave));
		}
	}
	Pose pose{{{0,.45,0},.30},{{0,-.45,0},.30},{}};
	for (int flip=0;flip<2;++flip) {
		Converter c(1,1000);
		Patch p{1};
		p.material={10,100,0,true,20};
		p.joules=300;
		std::array patches{p,p,p};
		patches[0].surface=fixed(pose.cryonic.center);
		patches[1].key=2;
		patches[1].surface=fixed({});
		patches[2].key=3;
		patches[2].surface=fixed(pose.ember.center);
		Frame frame{1,0,pose,pose,1};
		assert(c.Step(frame,patches,&axes));
		assert(!c.Step(frame,patches,&axes));
		assert(patches[0].joules<300 && patches[1].joules==300 && patches[2].joules>300);
		assert(std::abs(c.Energy().Balance()-1000)<1e-7);
		std::swap(pose.cryonic,pose.ember);
	}
	const Settings live{50,75,100,0,true,true}, stored{150,125,150,200,false,false};
	const auto one = Compose(live), pair = Compose(live,&stored), reverse = Compose(stored,&live);
	assert(one.cost==32 && pair.cost==89 && reverse.cost==pair.cost);
	assert(pair.settings.speed==150 && pair.settings.width==125 && pair.settings.separation==150);
	assert(pair.settings.spin==200 && pair.settings.inverted && pair.settings.pulses);
	assert(reverse.settings.speed==50 && reverse.settings.spin==0);
	assert(!reverse.settings.pulses && !reverse.settings.inverted);
	assert(Compose(live,&live).cost==64);
	if (argc>1) {
		std::ifstream file(argv[1]);
		const auto fixtures=nlohmann::json::parse(file);
		assert(fixtures.size()>=7);
		for (auto& row : fixtures) {
			const auto settings=Parse(row[0]);
			assert((settings ? settings->Cost() : 0)==row[1]);
		}
	}
}
