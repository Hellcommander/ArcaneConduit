#include "../plugins/ArcaneConduit/src/AstralFire.h"
#include <cassert>
#include <limits>
#include <random>

using namespace ARC::AstralFire;
using namespace ARC::WeaveSpatial;

static Track Fixed(double x, double y = 0, double radius = 0)
{
	const Sphere s{ {x,y,0}, radius };
	return {s,s};
}

static void Geometry()
{
	const Track shot{ {{0,0,0},1}, {{10,0,0},1} };
	auto hit = Sweep(shot, Fixed(5));
	assert(hit.enter == 0.4 && hit.leave == 0.6);
	assert(Sweep(shot, Fixed(5,1)).enter == 0.5);
	assert(!Sweep(shot, Fixed(5),0.61,1).Hit());
	assert(Sweep(shot, Fixed(5)).enter < Sweep(shot, Fixed(4.9,0.999)).enter);
	assert(!Sweep(shot, { {{5,0,0},0}, {{5,8,0},0} }).Hit());
	assert(Sweep(shot, { {{5,-5,0},0}, {{5,5,0},0} }).Hit());
	assert(Sweep({ {{},0}, {{},2} }, Fixed(1)).enter == 0.5);
	assert(Sweep({ {{},2}, {{},0} }, Fixed(1)).leave == 0.5);
	assert(Sweep(shot, Fixed(0,0,-1)).result == Result::Unknown);
	assert(Sweep(shot, Fixed(NAN)).result == Result::Unknown);
	const Point a{}, b{10,0,0}, axis{1,0,0}, target{5,0,0};
	assert(Validate(target,a,b,1,hit) == Check::ValidHit);
	assert(Validate(target,a,b,1,{Result::Clear}) == Check::Missed);
	assert(Validate(Point{5,2,0},a,b,1,hit) == Check::Phantom);
	assert(Validate(target,a,b,1,{Result::Contact,0.5,0.6}) == Check::WrongTime);
	const std::array path{a,Point{5,3,0},b};
	assert(PathEntry(target,path,0.25) < 0);
	assert(PathEntry(path[1],path,0.25) < 1);
	auto cone = Cone(target,a,b,axis,2,0.8);
	assert(cone.Hit() && cone.enter == 0.3 && cone.leave == 0.5);
	assert(!Cone(Point{5,1.9,0},a,b,axis,2,0.8).Hit());
	assert(!Cone(Point{-1,0,0},a,b,axis,2,0.8).Hit());
	assert(Cone(Point{1,0,0},a,a,axis,2,0.8).leave == 1);
	// Independent direct distance oracle, including relative motion and growth.
	std::mt19937 gen(1357);
	std::uniform_real_distribution<double> r(-5,5);
	auto sphere = [&] { return Sphere{ {r(gen),r(gen),r(gen)}, std::abs(r(gen))*0.5 }; };
	auto at = [](Track t, double u) {
		return Sphere{ t.start.center*(1-u)+t.end.center*u, std::lerp(t.start.radius,t.end.radius,u) };
	};
	for (int i=0; i<20000; ++i) {
		Track first{sphere(),sphere()}, second{sphere(),sphere()};
		const auto w = Sweep(first,second);
		for (int k=0; k<=64; ++k) {
			const double u = k/64.0;
			const auto p = at(first,u), q = at(second,u);
			const auto d = p.center-q.center;
			assert((std::hypot(d.x,d.y,d.z) <= p.radius+q.radius) ==
				(w.Hit() && w.enter <= u && u <= w.leave));
		}
	}
}

static void Thermal(bool smooth)
{
	Converter c(41,20000,smooth);
	Patch a{1}, b{2};
	a.material = { 10, 100, 0, true, 20 };
	a.joules = 300;
	a.surface = Fixed(0,1);
	b.surface = Fixed(0,-1);
	std::array patches{b,a};
	Pose pose{ {{0,1,0},0.2}, {{0,-1,0},0.2}, {} };
	Frame f{41,0,pose,pose};
	assert(!c.Step(f,patches)); // unknown world
	f.clearUntil = 1;
	patches[0].key = 1;
	assert(!c.Step(f,patches));
	patches[0].key = 2;
	for (unsigned i=0; i<240; ++i) {
		f.tick = i;
		assert(c.Step(f,patches));
		assert(!c.Step(f,patches));
		const auto& e = c.Energy();
		assert(std::abs(e.Balance()-20000) < 1e-7);
		assert(std::abs(patches[0].joules + patches[1].joules - 300 + e.extracted - e.deposited) < 1e-7);
		assert(e.photons <= 300 && e.hot <= 500 && e.work >= 0);
		assert(c.LightJ() <= (smooth ? 450 : 100/0.06)*dt);
		if (i==0) {
			assert(c.Evidence()[0].removed == 50 && c.Evidence()[1].added == 27.5);
			assert(c.LightJ() == (smooth ? 3.75 : 0));
		}
	}
	assert(c.Energy().emitted > 0 && patches[1].State().liquidFraction == 0);
	c.Expire();
	c.Expire();
	assert(c.Done() && c.Energy().Stored() == 0 && std::abs(c.Energy().Balance()-20000)<1e-7);
	double sum = patches[0].joules+patches[1].joules;
	Conduct(patches[0],patches[1]);
	assert(std::abs(sum-patches[0].joules-patches[1].joules)<1e-8 && patches[0].stress > 0);
	Patch cycle{3};
	cycle.Apply(-300);
	assert(cycle.stress == 0);
	cycle.Apply(150);
	assert(cycle.stress > 0);
}

static void Allocation()
{
	std::mt19937 gen(789);
	std::uniform_real_distribution<double> unit(0,1);
	for (int run=0; run<200; ++run) {
		const double work = 5000*unit(gen);
		Converter one(1,work), two(1,work);
		std::array<Patch,8> targets{};
		double initial = 0;
		for (std::size_t i=0; i<targets.size(); ++i) {
			auto& p = targets[i];
			p.key = i+1;
			p.response = unit(gen);
			p.joules = std::lerp(p.Floor(),p.Ceiling(),unit(gen));
			initial += p.joules;
		}
		auto reversed = targets;
		std::reverse(reversed.begin(),reversed.end());
		Pose pose{ {{0,1,0},0.25}, {{0,-1,0},0.25}, {} };
		for (unsigned i=0; i<64; ++i) {
			for (std::size_t j=0; j<targets.size(); ++j) {
				const double y = unit(gen)<0.5 ? -1 : 1;
				targets[j].surface = reversed[targets.size()-1-j].surface = Fixed(0,y);
			}
			const Frame f{1,i,pose,pose,1};
			assert(one.Step(f,targets) && two.Step(f,reversed));
			const auto& e = one.Energy();
			assert(e.extracted == two.Energy().extracted && e.deposited == two.Energy().deposited);
			assert(std::abs(e.Balance()-work) < 1e-7);
			assert(e.work >= 0 && e.hot >= 0 && e.storage >= 0 && e.photons >= 0);
			double total = 0;
			for (std::size_t j=0; j<targets.size(); ++j) {
				assert(targets[j].Valid() && targets[j].joules == reversed[targets.size()-1-j].joules);
				total += targets[j].joules;
			}
			assert(std::abs(total-initial+e.extracted-e.deposited)<1e-7);
		}
	}
}

static Ledger Replay(unsigned hz)
{
	Clock clock;
	Motion m{ {}, {12,0,0}, {}, {0,1,0}, {0,0,1} };
	const std::array walls{ Plane{ {-1,0,0}, -6 }, Plane{ {-1,0,0}, -4 } };
	Converter c(77, 3000);
	std::array surfaces{Patch{1},Patch{2},Patch{3}};
	const auto pass = m.At(0.15);
	surfaces[0].surface = {pass.cryonic,pass.cryonic};
	surfaces[1].surface = {pass.ember,pass.ember};
	const auto behind = m.At(0.4);
	surfaces[2].surface = {behind.cryonic,behind.cryonic};
	const auto step = [&](unsigned tick, double t0, double t1) {
		if (c.Done()) return false;
		const auto a = m.At(t0), b = m.At(t1);
		const auto w = FirstBlock(a,b,walls);
		assert(w.result != Result::Unknown);
		if (w.Hit()) assert(std::abs(12*(t0+w.enter*dt)+m.radius-4)<1e-10);
		assert(c.Step({77,tick,a,b,w.enter,w.Hit()},surfaces));
		return true;
	};
	for (unsigned i=0; i<hz && !c.Done(); ++i) clock.Advance(1.0/hz,false,step);
	assert(c.Done() && clock.tick == 39);
	assert(surfaces[0].joules < 0 && surfaces[1].joules > 0 && surfaces[2].joules == 0);
	assert(std::abs(c.Energy().Balance()-3000)<1e-8);
	return c.Energy();
}

static void Timing()
{
	const auto baseline = Replay(120);
	for (auto hz : { 30u, 60u, 144u, 240u }) {
		const auto run = Replay(hz);
		assert(run.extracted == baseline.extracted && run.deposited == baseline.deposited &&
			run.emitted == baseline.emitted && run.waste == baseline.waste);
	}
	Clock clock;
	unsigned expected = 0;
	auto advance = [&](unsigned tick, double, double) { assert(tick == expected++); return true; };
	assert(clock.Advance(1,true,advance) == 0 && clock.debt == 0);
	assert(clock.Advance(1,false,advance) == 8 && clock.discarded == 0.75);
	assert(clock.Advance(dt,false,advance) == 8);
	assert(clock.Advance(NAN,false,advance) == 0 && expected == 16);
	assert(FirstBlock({}, {}, std::array{Plane{}}).result == Result::Unknown);
}

int main()
{
	Geometry();
	Timing();
	Allocation();
	Thermal(true);
	Thermal(false);
	Motion m{ {}, {12,0,0}, {}, {0,1,0}, {0,0,1} };
	Converter c(7,100);
	std::array patches{Patch{1}};
	patches[0].surface = Fixed(0.05);
	assert(c.Step({7,0,m.At(0),m.At(dt),1},patches));
	assert(c.Energy().extracted == 0 && c.Energy().deposited == 0);
	patches[0].surface = Fixed(0.15,0.55);
	assert(c.Step({7,1,m.At(dt),m.At(2*dt),0.5},patches));
	assert(c.Energy().extracted == 25 && c.Done());
	// Hot crosses first, with no initial reserve. Can't spend future heat.
	Converter early(8,100);
	patches[0].surface = Fixed(0);
	Pose start{ {{-3,0,0},0.3}, {{-1,0,0},0.3}, {} };
	Pose end{ {{1,0,0},0.3}, {{3,0,0},0.3}, {} };
	assert(early.Step({8,0,start,end,1},patches));
	assert(early.Energy().extracted > 0 && early.Energy().deposited == 0);
}
