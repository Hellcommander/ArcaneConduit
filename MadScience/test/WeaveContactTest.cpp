#include "../plugins/ArcaneConduit/src/WeaveBody.h"
#include "../plugins/ArcaneConduit/src/WeaveTerrain.h"
#include "../plugins/ArcaneConduit/src/WeaveRender.h"
#include "../plugins/ArcaneConduit/src/WeaveSpread.h"
#include "../plugins/ArcaneConduit/src/WeaveDeformation.h"
#include "../plugins/ArcaneConduit/src/WeaveVisual.h"
#include "../plugins/ArcaneConduit/src/WeaveSkin.h"
#include "../plugins/ArcaneConduit/src/WeaveGrowth.h"
#include "../plugins/ArcaneConduit/src/AstralCrystal.h"
#include <cassert>
#include <cstdio>
#include <chrono>
using namespace ARC;
using WeaveSpatial::Point;
constexpr WeaveMesh::Basis axes{{0,0,1},{1,0,0},{0,1,0}};
// Drive the thermal ledger with swept moving triangles, including an
// obstruction before contact. No synthetic exposure windows.
static void TestMovingTransfer(double limit)
{
	using namespace AstralFire;
	const Motion motion{{},{0,0,16},{},{1,0,0},{0,1,0},.45,.3,6};
	const auto a=motion.At(0), b=motion.At(dt);
	const auto cold=WeaveSurface::SweepRegion(axes,{a.cryonic,b.cryonic});
	const auto hot=WeaveSurface::SweepRegion(axes,{a.ember,b.ember});
	std::array<Patch,3> regions{};
	for(unsigned i=0;i<regions.size();++i) {
		WeaveSkin::Body body;
		auto& part=body.skin.emplace_back(std::make_shared<WeaveSkin::Shape>());
		part.shape->indices={0,1,2};
		const auto x=i==0?.45:i==1?-.45:0.;
		for(Point v:{Point{x-.03,-.03,.51},Point{x+.03,-.03,.51},Point{x,.03,.51}}) {
			const auto end=v+Point{.01,.01,-.04};
			part.points.push_back({v,end});
			part.bounds.Add(v);
			part.bounds.Add(end);
		}
		part.Refit();
		auto& region=regions[i];
		region.key=i+1;
		region.animated=true;
		region.material.capacity=5;
		region.joules=100;
		region.coldWindow=body.Test(cold,0,1,limit,false);
		region.hotWindow=body.Test(hot,0,1,limit,false);
	}
	Converter converter(91,384);
	assert(converter.Step({91,0,a,b,limit,limit<1},regions,&axes,true));
	assert(regions[2].joules==100);
	if(limit==1) {
		assert(regions[0].joules<100 && regions[1].joules>100);
		assert(std::abs(converter.Energy().Balance()-384)<1e-7);
		std::printf("Animated transfer: %.4f J extracted, %.4f J deposited\n",
			100-regions[0].joules,regions[1].joules-100);
	} else assert(regions[0].joules==100 && regions[1].joules==100);
}
static void TestBodyOwnership()
{
	unsigned char collision[48]{}, handle[40]{}, system[64]{}, world[72]{}, bodies[190*176]{};
	unsigned ids[]={0x010000bdu,0xffffffffu};
	auto put=[](unsigned char* p, unsigned offset, auto v){std::memcpy(p+offset,&v,sizeof(v));};
	put(collision,32,handle);
	put(handle,32,system);
	put(system,40,world+24);
	put(system,48,ids);
	put(system,56,2u);
	put(world,56,bodies);
	put(world,64,190u);
	auto body=bodies+189*176;
	put(body,80,ids[0]);
	put(body,84,1u);
	auto resolve=[&]{return ARC::WeaveBody::Resolve(collision,world);};
	constexpr auto bad=0xffffffffu;
	assert(resolve()==0x010000bdu);
	put(collision,40,1u); assert(resolve()==bad);
	put(collision,40,2u); assert(resolve()==bad);
	put(collision,40,0u);
	put(body,80,189u); assert(resolve()==bad);
	put(body,80,ids[0]);
	put(body,84,0u); assert(resolve()==bad);
	put(body,84,2u); assert(resolve()==ids[0]);
	put(world,64,189u); assert(resolve()==bad);
	put(world,64,190u);
	put(system,40,world); assert(resolve()==bad);
}

int main(int argc,char** argv)
{
	TestBodyOwnership();
	TestMovingTransfer(1);
	TestMovingTransfer(.2);
	{
		WeaveShadow::Cube cube;
		auto depth=[&](unsigned side,unsigned u,unsigned v) {
			auto index=side*1024+v*32+u;
			return (cube.data[index/4]>>(8*(index%4)))&255;
		};
		for(unsigned side=0;side<6;++side) {
			const auto point=[&](double d,double x,double y){
				d*=side%2?-1:1;
				return side/2==0?Point{d,x,y}:side/2==1?Point{y,d,x}:Point{x,y,d};
			};
			cube={};
			for(double d:{.7,.25,.9}) cube.Triangle(point(d,-.2,-.2),point(d,.2,-.2),point(d,0,.2));
			assert(depth(side,16,16)==40 && depth(side,31,31)==0 && depth(side^1,16,16)==0);
			cube.Triangle(point(.125,0,.2),point(.125,.2,-.2),point(.125,-.2,-.2));
			assert(depth(side,16,16)==20);
		}
		cube={};
		cube.Triangle({.1,-1,-1},{.1,1,-1},{.1,0,1});
		assert(depth(0,16,16)==16 && depth(2,16,26)>0);
		while(!cube.Full()) cube.Triangle({.1,-1,-1},{.1,1,-1},{.1,0,1});
		assert(cube.samples<=49152 && cube.triangles<=12288);
		// Compare projected triangle bounds and cube face conventions against
		// independent Moller-Trumbore rays including triangles across seams.
		unsigned seed=412;
		auto value=[&](){seed=1664525u*seed+1013904223u;return double(seed>>8)/8388608.-1;};
		for(unsigned trial=0;trial<80;++trial) {
			cube={};
			const Point a{value(),value(),value()},b{value(),value(),value()},c{value(),value(),value()};
			cube.Triangle(a,b,c);
			const auto e=b-a,f=c-a,t=a*(-1),q=WeaveMesh::Cross(t,e);
			for(unsigned side=0;side<6;++side) for(unsigned y=0;y<32;++y) for(unsigned x=0;x<32;++x) {
				const double i=(x-15.5)/16,j=(y-15.5)/16,d=side%2?-1:1;
				const Point ray=side<2?Point{d,i,j}:side<4?Point{j,d,i}:Point{i,j,d};
				const auto h=WeaveMesh::Cross(ray,f);
				const double det=e.Dot(h);
				if(std::abs(det)<1e-10) continue;
				const double u=t.Dot(h)/det,v=ray.Dot(q)/det,z=f.Dot(q)/det;
				const unsigned expected=u>=0 && v>=0 && u+v<=1 && z>.01 && z<1.6 ?
					std::min(255u,unsigned(z*160+.5)):0u;
				assert(depth(side,x,y)==expected);
				if(expected) assert(cube.blocks & (1u<<((side*1024+y*32+x)/192)));
			}
		}
		WeaveShadow::Cube fixed,dynamic;
		fixed.data[0]=0x0c000607;fixed.blocks=1;fixed.hits=3;
		dynamic.data[0]=0x04100008;
		dynamic.Merge(fixed);
		assert(!fixed.Changed(&fixed) && fixed.Changed(&dynamic)==1);
		fixed.blocks|=1u<<31;
		assert(fixed.Changed(nullptr)==0x80000001u);
		assert(fixed.Changed(&dynamic)==0x80000001u);
		assert(dynamic.data[0]==0x04100607 && dynamic.blocks==1 && dynamic.hits==3);
		using Stage=WeaveGrowth::Destruction;
		assert(Stage::Health(0x24314,"TRP_PressurizedTankExplode02")==10);
		assert(!Stage::Health(0x24314,"override") && !Stage::Health(0x19af61,"MotionDetector02_Activator"));
		assert(Stage::Crossing(.74,.75,1) && Stage::Crossing(0,1,1));
		assert(!Stage::Crossing(.75,.91,1) && !Stage::Crossing(0,.74,1));
		using Wear=WeaveGrowth::Wear;
		assert(Wear::Depth(2,1,1,0)==0 && Wear::Depth(2,0,1,0)==.01);
		assert(Wear::Depth(7,1,1,1)>Wear::Depth(2,1,1,1));
		Wear dent;
		dent.sites[0]={{},{0,0,1},.01,.15};
		dent.sites[1]=dent.sites[0];
		assert(dent.Recede({}).z==-.01);
		assert(dent.Recede({.075,0,0}).z<0 && dent.Recede({.075,0,0}).z>-.01);
		assert(dent.Recede({.15,0,0}).z==0 && dent.Recede({0,0,-.03}).z==-.03);
		auto sheet=std::make_shared<WeaveSkin::Shape>();
		sheet->positions={{-1,-1,0},{1,-1,0},{0,1,0}};
		sheet->indices={0,1,2};sheet->scale=.5f;
		assert(dent.Refine(*sheet) && sheet->extra.size()==4 && sheet->indices.size()==27);
		double projected=0;
		for(unsigned i=0;i<27;i+=3) {
			const auto a=sheet->Local(sheet->indices[i]);
			const auto b=sheet->Local(sheet->indices[i+1]);
			const auto c=sheet->Local(sheet->indices[i+2]);
			const auto area=WeaveMesh::Cross(b-a,c-a).z;
			assert(area>0);
			projected+=area;
		}
		assert(std::abs(projected-1)<1e-10);
		WeaveSkin::Part worn{sheet};
		assert(worn.Stationary([&](Point p){return dent.Recede(p);}));
		assert(worn.points.size()==7 && worn.bounds.lo.z==-.01);
		unsigned remaining=0;
		worn.Visit(worn.bounds,[&](auto begin,auto end){remaining+=unsigned(end-begin);},6);
		assert(remaining==21);
		assert(worn.Pose([&](unsigned,Point p){
			auto x=dent.Recede(p);return WeaveContact::Vertex{x,x+Point{.1,0,0}};
		}));
		assert(worn.points[3].b.z==-.01 && worn.points[3].b.x==.1);
		WeaveGrowth::Scorch plastic,timber;
		plastic.Age(7,200,420,.5);
		timber.Age(2,200,310,.5);
		assert(plastic.loss>0 && timber.loss==0 && plastic.Ignition(7,420)<420);
		const double retained=plastic.loss;
		plastic.Age(7,20,420,10);
		assert(plastic.loss==retained && WeaveGrowth::Damage::From(7,1,1,plastic).amount>0);
		WeaveVisual::Occlusion shadow;
		shadow.Set(2,{0,-1,0},.25);
		assert(shadow.words[5]==2500 && ((shadow.words[4]>>8)&255)==1);
		shadow.Set(0,{},.5);
		shadow.Set(1,{1,0,0},2);
		assert(!shadow.words[1] && !shadow.words[3]);
		auto wood=WeaveGrowth::Damage::From(2,0,1);
		assert(wood.amount==1 && wood.radius>.14);
		assert(WeaveGrowth::Damage::From(2,1,1).Transfer(2)==1);
		assert(wood.Transfer(2)<wood.Transfer(7) && wood.Transfer(2)>0);
		WeaveGrowth::Fuel fresh,partlyBurned;
		fresh.Heat(.08,1000,310,1);
		partlyBurned.Heat(.08*WeaveGrowth::Damage::From(2,.25,1).Transfer(2),1000,310,1);
		assert(fresh.burning && !partlyBurned.burning);
		assert(WeaveGrowth::Damage::From(7,0,1).amount<wood.amount);
		assert(WeaveGrowth::Damage::From(2,1,1).amount==0);
		assert(WeaveGrowth::Damage::From(2,.5,1).radius<wood.radius);
		int world{},manager{},cell{},other{};
		auto& h=WeaveTerrain::heights;
		h.Observe({&world,&manager,&cell,17});
		std::array<std::uint16_t,256> tile{};
		h.Publish(0,0,16,tile.data(),&manager);
		h.Publish(1,0,16,tile.data(),&other);
		assert(h.Levels(0,0,17)==8 && !h.Levels(0,0,18));
		assert(h.Levels(1,0,18)==8);
		tile.fill(21845);
		h.Publish(1,0,16,tile.data(),&other,nullptr,23);
		std::array<Point,4> points;
		assert(h.Quad(128,0,points,8,nullptr,23) && points[0].z==0);
		assert(h.Quad(128,0,points,8,nullptr,17) && points[0].z==-500);
		WeaveTerrain::Heights::Ticket live;
		assert(h.Quad(128,0,points,8,&live,23));
		h.Publish(9,0,16,tile.data(),nullptr,nullptr,99);
		assert(h.Bind(live));
		h.Publish(1,0,16,tile.data(),nullptr,nullptr,23);
		assert(!h.Bind(live));
		h.Publish(2,0,16,tile.data(),nullptr,nullptr,0,&other);
		h.Publish(3,0,16,tile.data(),&other,nullptr,23);
		assert(h.Quad(256,0,points,8,&live,17));
		h.Loaded({&world,&other,&cell,29});
		assert(!h.Bind(live) && !h.Levels(2,0,17) && h.Levels(2,0,29));
		assert(h.Levels(3,0,23) && !h.Levels(3,0,29));
		h.Publish(5,0,16,tile.data(),&other);
		assert(h.Levels(5,0,29) && !h.Levels(5,0,17));
		h.Publish(6,0,16,tile.data(),&manager,&other);
		assert(!h.Levels(6,0,29) && !h.Levels(6,0,17));
		h.Clear();
		h.Publish(4,0,16,tile.data(),&other);
		for(int j=0;j<31;++j) h.Observe({});
		h.Loaded({&world,&other,&cell,29});
		assert(h.Levels(4,0,17));
		h.Clear();
	}
	assert(WeaveVisual::FireLevel(.25,0)==4);
	assert(WeaveVisual::FireLevel(.19,4)==4);
	assert(WeaveVisual::FireLevel(.19,3)==3);
	assert(WeaveVisual::FireLevel(.1,4)==2);
	assert(WeaveVisual::FireLevel(.05,2)==1);
	assert(WeaveVisual::FireLevel(.001,4)==0);
	{
		const auto smoothed=WeaveVisual::Smooth(.5,1.,.1);
		assert(smoothed>.5 && smoothed<1.);
		assert(std::abs(smoothed-WeaveVisual::Smooth(WeaveVisual::Smooth(.5,1.,.05),1.,.05))<1e-12);
		assert(WeaveVisual::FireScale(.08,2)<WeaveVisual::FireScale(.11,2));
		WeaveGrowth::Sites sites;
		assert(sites.Locate({},1)==0);
		sites.centers[sites.count++]={};
		assert(sites.Locate({.27,0,0},1)==0 && sites.Locate({.27,0,0},2)==1);
		sites.centers[sites.count++]={.4,0,0};
		assert(sites.Locate({.25,0,0},1)==1 && sites.Locate({1,0,0},1)==2);
	}
	{
		WeaveDeformation::Frame frame;
		WeaveDeformation::XYZ vertices[15]{};
		for(unsigned i=0;i<5;++i) {
			vertices[i*3]={-.5f,-.5f,.5f};
			vertices[i*3+1]={.5f,-.5f,.5f};
			vertices[i*3+2]={0.f,.5f,i==1 ? -.5f:.5f};
		}
		std::uint16_t idx[]={0,1,2};
		assert(frame.Submit(1,2,"Root","Cloth",vertices,3,idx,3));
		assert(!frame.Submit(1,2,"Root","Cloth",vertices,3,idx,3));
		idx[2]=3;
		assert(!frame.Submit(1,2,"Root","Bad",vertices,3,idx,3));
		frame.Begin();
		WeaveSkin::Part cloth{};
		assert(!frame.Take(1,3,"Root","Cloth",cloth));
		assert(frame.Take(1,2,"Root","Cloth",cloth));
		assert(!frame.Take(1,2,"Root","Cloth",cloth));
		assert(cloth.Ray({0,0,-.1},{0,0,.1},2,.25)<1);
		assert(cloth.Ray({0,0,-.1},{0,0,.1},2,.5)>1);
		WeaveSkin::Ball probe({},{},.01);
		cloth.SweepBall(probe);
		assert(probe.first>.24 && probe.first<.25);
		frame.Begin();
		assert(frame.active.empty());
	}
	{
		WeaveTerrain::Grid grid;
		WeaveContact::SpinSweep terrain(axes,{0,.7,0},{{.04,.04,.06},.012},{{.04,.04,-.04},.012},0,1);
		unsigned casts=0,faces=0;
		auto floorProbe=[&](Point a,Point) {
			++casts;
			return WeaveTerrain::Sample{{a.x,a.y,0},{0,0,1},7};
		};
		grid.Scan(1,terrain.bounds,floorProbe,[&](const auto& t){++faces;terrain.Add(t,1);});
		assert(casts==5 && faces==4 && terrain.first>.3 && terrain.first<.6);
		grid.Scan(1,terrain.bounds,floorProbe,[](const auto&){});
		assert(casts==5);
		grid.Scan(2,terrain.bounds,[&](Point a,Point b){
			auto v=floorProbe(a,b);
			if(a.x!=.04) v.body=8;
			return v;
		},[](const auto&){assert(false);});
		assert(casts==10);
		grid.Reset();
		for(unsigned id=1;id<100;++id) grid.Scan(id,terrain.bounds,floorProbe,[](const auto&){});
		assert(grid.samples.size()==WeaveTerrain::Grid::budget);
	}
	{
		WeaveSkin::Part sheet{std::make_shared<WeaveSkin::Shape>()};
		sheet.shape->indices={0,1,2,2,1,3,4,5,6};
		for(Point p:{Point{0,0,0},{.12,0,0},{0,.12,0},{.36,.12,.1},{0,0,.01},{.36,0,.01},{0,.36,.01}})
			sheet.points.push_back({p,p});
		for(auto& v:sheet.points) sheet.bounds.Add(v.b);
		sheet.Refit();
		WeaveSkin::Plume source({.01,.01,-.01},{},.03,false);
		sheet.Sample(source,1);
		assert(source.found && source.face==0);
		// Use the runtime paper profile and pulse cadence. Only the adjoining
		// triangle may receive conduction, even with another sheet 1 cm away.
		for(double air:{0.,1.}) {
			WeaveGrowth::Fuel paper,receiver[3]{};
			paper.Heat(.2,850,230,air);
			double mass=.32,energy=0,exposure=0;
			unsigned pulses=0;
			for(int i=1;i<=240 && mass>0;++i) {
				const auto paid=WeaveGrowth::Combustion::Step(paper,mass,.32,.01,air,850);
				if(!paid.paid) continue;
				energy+=paid.heat*paid.exposure/paid.paid;
				exposure+=paid.exposure;
				if(i%12 && mass>0) continue;
				++pulses;
				const auto reached=WeaveSpread::Next(sheet,source.face,source.hit,.42,
					[&](unsigned face,Point p,Point){
						assert(face==1 && p.z>0);
						receiver[face].Heat(exposure*.45,energy/exposure,230,air);
						return true;
					});
				assert(reached);
				exposure=energy=0;
			}
			assert(!receiver[0].burning && receiver[2].temperature==20);
			assert(air>0 ? pulses>0 && receiver[1].burning && mass<.32 : pulses==0 && mass==.32);
		}
		assert(WeaveSpread::Next(sheet,source.face,source.hit,.42,[](unsigned face,Point p,Point){
			assert(face==1 && p.z>0);
			return true;
		}));
		assert(!WeaveSpread::Next(sheet,0,source.hit,.281,[](unsigned,Point,Point){return true;}));
		sheet.shape->neighbors.clear();
		sheet.shape->indices.insert(sheet.shape->indices.end(),{1,2,6});
		assert(!WeaveSpread::Next(sheet,0,source.hit,.42,[](unsigned,Point,Point){return true;}));
	}
	{
		std::array<std::uint16_t,128*128> tile{};
		tile.fill(21845);
		WeaveTerrain::heights.Publish(-1,0,128,tile.data());
		std::array<Point,4> quad;
		assert(!WeaveTerrain::heights.Quad(-1,0,quad));
		WeaveTerrain::heights.Publish(0,0,128,tile.data());
		assert(WeaveTerrain::heights.Quad(-1,0,quad) && quad[0].z==0);
		WeaveTerrain::Grid grid;
		unsigned calls=0;
		WeaveContact::SpinSweep ice(axes,{.1,.7,0},{{.5,.5,.06},.012},{{.5,.5,-.04},.012},0,1);
		auto floorHit=[&](Point a,Point) {
			++calls;
			return WeaveTerrain::Sample{{a.x,a.y,0},{0,0,1},3};
		};
		unsigned faces=0;
		grid.Native(1,ice.bounds,floorHit,[&](const auto& t){++faces;ice.Add(t,1);});
		assert(faces==2 && ice.first>.3 && ice.first<.6);
		assert(calls==6 && grid.Current({1,0,0,1}));
		auto once=calls;
		grid.Native(1,ice.bounds,floorHit,[](const auto&){});
		assert(calls==once);
		grid.Native(2,ice.bounds,floorHit,[](const auto&){assert(false);});
		assert(calls==once);
		WeaveTerrain::Heights::Ticket stale;
		assert(WeaveTerrain::heights.Quad(0,0,quad,1,&stale,1));
		WeaveTerrain::heights.Publish(0,0,128,tile.data());
		assert(!WeaveTerrain::heights.Bind(stale));
		assert(!grid.Current({1,0,0,1}));
		grid.Reset();
		grid.Native(2,ice.bounds,[](Point a,Point){
			return WeaveTerrain::Sample{{a.x,a.y,.01},{0,0,1},3};
		},[](const auto&){assert(false);});
	}
	{
		WeaveTerrain::heights.Clear();
		std::array<Point,4> empty{};
		assert(!WeaveTerrain::heights.Quad(0,0,empty));
		const WeaveContact::Axes rest{axes.right,axes.up,axes.forward};
		const auto stretched=WeaveDeformation::Mid(rest,{axes.up*2,axes.right*(-1),axes.forward});
		assert(std::abs(stretched[0].Dot(stretched[0])-2.25)<1e-9);
		assert(std::abs(stretched[0].x-stretched[0].y)<1e-9);
		WeaveSkin::Part skin{std::make_shared<WeaveSkin::Shape>()};
		auto& s=*skin.shape;
		s.bones.resize(2);
		for(auto& b:s.bones) b.m[0]=b.m[4]=b.m[8]=1;
		s.positions={{0,0,0},{1,0,0},{0,1,0}};
		s.indices={0,1,2};
		s.width=2;s.scale=1;
		s.weights={{0,1},{0,0},{1,1},{0,0},{0,1},{1,1}};
		assert(skin.Pose([](unsigned,Point p){return WeaveContact::Vertex{p-Point{0,0,1},p};}));
		unsigned work=0;
		std::vector<unsigned char> dirty{0,1};
		assert(skin.Pose([&](unsigned i,Point p){
			++work;
			return WeaveContact::Vertex{p,p+Point{0,0,double(i)}};
		},&dirty));
		assert(work==3 && skin.points[0].a.z==0 && skin.points[1].b.z==1 && skin.points[2].b.z==.5);
	}
	{
		WeaveSkin::Part left{std::make_shared<WeaveSkin::Shape>()};
		WeaveSkin::Part right{std::make_shared<WeaveSkin::Shape>()};
		auto make=[](WeaveSkin::Part& part,Point a,Point b,Point c) {
			part.shape->indices={0,1,2};
			for(auto p:{a,b,c}) {part.points.push_back({p,p});part.bounds.Add(p);}
			part.Refit();
		};
		make(left,{0,0,0},{.1,0,0},{0,.1,0});
		make(right,{0,.1,0},{.1,0,0},{.1,.1,.15});
		unsigned budget=100;
		assert(WeaveSpread::Walk(left,0,{.02,.02,0},.42,[](unsigned,Point,Point){return false;},
			[&](WeaveSpread::Seam seam){
				seam.Match(right,budget);
				if(!seam.matches) return false;
				assert(seam.matches==1 && seam.point.z>0 && seam.face==0);
				seam.Match(right,budget);
				assert(seam.matches==2);
				return true;
			}));
		WeaveSpread::Seam gap{{0,.1,.003},{.1,0,.003},.1};
		gap.Match(right,budget);
		assert(!gap.matches);
		WeaveSpread::Seam corner{{0,.1,0},{.1,.1,0},.1};
		corner.Match(right,budget);
		assert(!corner.matches);
		// A dense cluster at only one endpoint must not consume the last
		// two triangle tests before the actual adjoining edge is examined.
		WeaveSkin::Part crowded{std::make_shared<WeaveSkin::Shape>()};
		make(crowded,{0,.1,0},{0,.11,0},{.01,.1,0});
		for(unsigned j=1;j<32;++j)
			crowded.shape->indices.insert(crowded.shape->indices.end(),{0,1,2});
		for(auto v:right.points) {crowded.points.push_back(v);crowded.bounds.Add(v.b);}
		crowded.shape->indices.insert(crowded.shape->indices.end(),{3,4,5});
		crowded.Refit();
		unsigned tiny=2;
		WeaveSpread::Seam dense{{0,.1,0},{.1,0,0},.1};
		dense.Match(crowded,tiny);
		assert(dense.matches==1 && dense.face==32 && tiny==1);
		WeaveSpread::Seam away{{0,.1,0},{.1,0,.003},.1};
		away.Match(crowded,tiny);
		assert(away.matches==0);
	}
	{
		WeaveRender::NativeWindow native;
		WeaveSkin::Part predicted;
		predicted.shape=std::make_shared<WeaveSkin::Shape>();
		predicted.shape->indices={0,1,2};
		native.stamp=WeaveRender::Clock::now();
		native.data.resize(16+32*16);
		for(unsigned i=0;i<32;++i) {
			Point p{2.+i*.07,3.,4.};
			predicted.points.push_back({p,p});
			WeaveDeformation::XYZ xyz{float(p.x),3.005f,4.f};
			std::memcpy(native.data.data()+16+i*16,&xyz,12);
		}
		assert(!native.Fit(predicted,native.stamp+std::chrono::milliseconds(71)));
		const auto buffer=native.data;
		native.data.insert(native.data.end(),buffer.begin(),buffer.end());
		assert(!native.Fit(predicted,native.stamp));
		native.data=buffer;
		WeaveDeformation::XYZ bad{1,2,3};
		std::memcpy(native.data.data()+32,&bad,12);
		assert(!native.Fit(predicted,native.stamp) && predicted.points[0].b.y==3.);
		native.data=buffer;
		assert(native.Fit(predicted,native.stamp));
		assert(predicted.points[0].b.y>3.004 && predicted.points[0].a.y==3. && predicted.bounds.hi.y>3.);
		assert(!native.Fit(predicted,native.stamp));
		native.Reset();
		assert(native.attempts==0 && native.data.empty());
		native.data=buffer;
		const WeaveRender::NativeWindow::Basis basis{{4,5,6},{0,1.5,0},{-1.5,0,0},{0,0,1.5}};
		for(auto& point:predicted.points) point.a=point.b=basis.Apply(point.a);
		assert(!native.Fit(predicted,native.stamp));
		assert(native.Fit(predicted,native.stamp,&basis) && native.matched);
		assert(std::abs(predicted.points.front().b.x+.5075)<.00001);
		native.Reset();
		assert(!native.matched);
		native.data=buffer;
		for(int i=0;i<5;++i) assert(!native.Fit(predicted,native.stamp));
		native.Reset();
		assert(native.skip==3);
		native.data=buffer;
		for(int i=0;i<3;++i) assert(!native.Fit(predicted,native.stamp,&basis));
		assert(native.Fit(predicted,native.stamp,&basis));
		native.Reset(true);
		assert(!native.skip);
		assert(native.Half(0x3c00)==1 && native.Half(0xc000)==-2);
		assert(native.Half(1)==0x1p-24f && !std::isfinite(native.Half(0x7c00)));
		native.data.resize(32*8);
		for(unsigned i=0;i<32;++i) {
			const std::uint16_t xyz[]={std::uint16_t(0x4000+i*8),0x4201,0x4400};
			std::memcpy(native.data.data()+8*i,xyz,6);
			const Point point{2.+i/64.,3.,4.};
			predicted.points[i]={point,point};
		}
		assert(!native.Fit(predicted,native.stamp,nullptr,19) && native.matched);
		assert(predicted.points[0].b.y==3);
		assert(!native.Fit(predicted,native.stamp,nullptr,19));
		native.stamp+=std::chrono::milliseconds(20);
		assert(!native.Fit(predicted,native.stamp,nullptr,20));
		const auto packed=native.data;
		native.Reset();native.data=packed;
		assert(native.Fit(predicted,native.stamp,nullptr,19));
		assert(predicted.points[0].b.y==3.+1./512);
		native.Reset(true);
		assert(native.observations.empty());
		WeaveRender::Registry ids;
		int geometry{};
		auto serial=ids.See(&geometry,1,2,"bone","part");
		assert(serial && ids.Get(&geometry).actor==1);
		ids.Advance(false);
		assert(ids.See(&geometry,1,2,"bone","part")==serial);
		assert(ids.See(&geometry,1,3,"bone","part")!=serial);
		ids.Advance(false);ids.Advance(false);
		assert(!ids.Get(&geometry).serial);
		WeaveRender::Endpoint last;
		std::vector<WeaveDeformation::XYZ> points(3),samples;
		assert(last.Expand(points,{0,1,2},1,samples));
		points[1].x=1;
		assert(last.Expand(points,{0,1,2},2,samples) && samples[4].x==.25f);
		assert(!last.Expand(points,{0,1,2},2,samples));
		points[1].x=2;
		assert(last.Expand(points,{1,0,2},3,samples) && samples[1].x==2);
		points[1].x=3;
		assert(last.Expand(points,{1,0,2},5,samples) && samples[1].x==3);
		assert(!last.Expand(points,{0,1,3},6,samples));
		WeaveRender::Layout layout{3,16,4,64};
		std::array<float,76> data{};
		for(unsigned t=0;t<5;++t) for(unsigned i=0;i<3;++i) data[t*16+1+i*4]=float(10*t+i);
		std::vector<WeaveDeformation::XYZ> out;
		assert(layout.Extract(data.data(),sizeof(data),out));
		assert(out.size()==15 && out[14].x==42 && out[4].x==11);
		assert(!layout.Extract(data.data(),sizeof(data)-1,out));
		layout.pitch=UINT64_MAX;
		assert(!layout.Extract(data.data(),sizeof(data),out));
		WeaveRender::Channel channel;
		WeaveRender::Surface sample;
		float matrix[4][4]={{1},{0,1},{},{0,0,1}};
		unsigned token=0;
		channel.Request(42);
		assert(channel.Start(sample,token,matrix,256,144));
		std::vector<std::uint16_t> depth(256*144,200);
		channel.Finish(sample,token,depth);
		const Point at{0,0,1.01};
		const auto& surface=channel.latest;
		assert(surface.Refine(42,at,surface.stamp).z==1);
		assert(surface.Refine(41,at,surface.stamp).z==at.z);
		assert(surface.Refine(42,at,surface.stamp+std::chrono::milliseconds(101)).z==at.z);
		channel.latest.depth[72*256+129]=0;
		assert(surface.Refine(42,at,surface.stamp).z==at.z);
		channel.Request(42);
		assert(channel.Start(sample,token,matrix,256,144));
		channel.Reset();
		channel.Finish(sample,token,depth);
		assert(!channel.latest.cell);
	}
	{
		std::array<std::uint16_t,64*64> tile{};
		tile.fill(21845);
		for(unsigned edge:{64u,32u,16u}) {
			WeaveTerrain::heights.Clear();
			WeaveTerrain::heights.Publish(-11,2,edge,tile.data());
			WeaveTerrain::Grid grid;
			WeaveContact::Box box;
			box.Add({-1407.2,256.1,-.05});box.Add({-1406.1,257.2,.05});
			unsigned hits=0;
			grid.Native(7,box,[](Point p,Point){return WeaveTerrain::Sample{{p.x,p.y,0},{0,0,1},5};},
				[&](const auto& tri){
					++hits;
					assert(std::abs(tri[0].a.x-tri[2].a.x)==128/edge);
				});
			assert(hits==2 && grid.casts==6);
		}
		WeaveTerrain::heights.Clear();
	}
	// Compare substepped rigid rotation to one full quarter turn.
	const Point omega{0,1.5707963267948966,0};
	const int chords=WeaveSurface::SpinChords(omega,.08,.07,.003);
	assert(chords>1 && chords<64);
	auto corner=[&](double t) {
		return WeaveSurface::Evaluate(WeaveSurface::Spin(axes,omega,t),
			{WeaveSurface::Ballistic({},{1,0,-.0015},.003,t),.08-.01*t}).vertices[2];
	};
	for(int n=0;n<chords;++n) {
		auto middle=(corner(double(n)/chords)+corner(double(n+1)/chords))*.5;
		assert(WeaveGrowth::Length(middle-corner((n+.5)/chords))<.0001);
	}
	auto spin=axes;
	for(int i=0;i<400;++i) spin=WeaveSurface::Spin(spin,omega,.0025);
	assert(WeaveGrowth::Length(spin.forward-Point{1,0,0})<1e-10);
	assert(std::abs(spin.forward.Dot(spin.right))<1e-10);
	assert(WeaveGrowth::Length(WeaveSurface::Spin(spin,omega,-1).forward-axes.forward)<1e-10);
	const WeaveContact::Axes identity{axes.right,axes.up,axes.forward};
	const auto halfway=WeaveContact::HalfTurn(identity,{spin.right,spin.up,spin.forward});
	assert(WeaveGrowth::Length(halfway[2]-WeaveSurface::Spin(axes,omega,.5).forward)<1e-9);
	const auto antipodal=WeaveContact::HalfTurn(identity,{axes.right*(-1),axes.up,axes.forward*(-1)});
	assert(std::abs(antipodal[2].x-1)<1e-9);
	const auto rotated=WeaveSurface::Evaluate(spin,{{},1});
	assert(rotated.vertices[2].x>1.49);
	// An edge projection must stay on the segment, even when its
	// extension toward the origin would be closer.
	const auto outside=WeaveSkin::Nearest({1,0,0},{2,0,0},{1,1,0});
	assert(outside.x==1 && outside.y==0);
	const auto edge=WeaveSkin::Nearest({1,2,0},{1,-1,0},{2,0,0});
	assert(edge.x==1 && std::abs(edge.y)<1e-10);
	// Hits an interior patch although every corner is out of reach.
	WeaveSkin::Plume jet({},{0,0,1},1,true);
	jet.Test({-3,-3,.8},{3,-3,.8},{0,3,.8});
	assert(jet.found && std::abs(jet.distance2-.64)<1e-9);
	WeaveSkin::Plume rear({},{0,0,1},1,true);
	rear.Test({-.1,0,-.1},{.1,0,-.1},{0,.1,-.1});
	assert(!rear.found);
	WeaveSkin::Plume radial({},{},1,false);
	radial.Test({-.1,0,-.1},{.1,0,-.1},{0,.1,-.1});
	assert(radial.found);
	// Built-in oil, volatile oil and water ignition temperatures.
	WeaveGrowth::Fuel oil,volatileOil,water;
	oil.Heat(.005,1100,80,1);
	volatileOil.Heat(.005,1100,40,1);
	water.Heat(.005,1100,9999,1);
	assert(volatileOil.burning && !oil.burning && !water.burning);
	oil.Heat(.01,1100,80,1);
	assert(oil.burning);
	WeaveGrowth::Fuel fire{140,true};
	assert(fire.Quench(1,.01,1,80)==.01 && fire.burning);
	assert(std::abs(fire.temperature-134)<1e-8);
	assert(std::abs(fire.Quench(1,1,1,80)-.19)<1e-8 && !fire.burning);
	assert(fire.Quench(1,1,1,80)==0);
	{
		auto run=[](int count) {
			WeaveGrowth::Fuel wood{330,true};
			double mass=1.2,heat=0;
			for(int i=0;i<count;++i)
				heat+=WeaveGrowth::Combustion::Step(wood,mass,1.2,8./count,1,1000).heat;
			assert(mass>0 && mass<.216 && wood.burning);
			assert(!WeaveGrowth::Combustion::Step(wood,mass,1.2,1,0,1000).paid);
			assert(!wood.burning);
			return std::pair{mass,heat};
		};
		auto a=run(1),b=run(960);
		assert(std::abs(a.first-b.first)<1e-9 && std::abs(a.second-b.second)<1e-8);
	}
	WeaveGrowth::Fuel cold,hot;
	cold.Heat(1,1100,9999,1);
	assert(!cold.burning);
	cold.Heat(1,1100,210,0);
	assert(!cold.burning);
	hot.Heat(.05,1100,450,1);
	assert(!hot.burning);
	hot.Heat(.05,1100,450,1);
	assert(hot.burning && std::abs(hot.Consume(.25,1,1100)-.045)<1e-8);
	assert(hot.Consume(1,0,1100)==0 && !hot.burning);
	const WeaveSpatial::Sphere full{{},1};
	auto mesh=WeaveSurface::SweepRegion(axes,{full,full});
	// A swinging face enters only during the first quarter-frame.
	WeaveContact::Triangle whip{};
	for(int j=0;j<3;++j) {
		const Point p{double(j-1),j==1 ? 1. : -1.,3};
		whip[j]={p,p,{},{0,0,-3},{}};
	}
	WeaveContact::Sweep quarter(mesh);
	quarter.Add(whip);
	const auto earlyContact=quarter.First(true);
	assert(earlyContact.Hit() && earlyContact.enter>.12 && earlyContact.enter<.13 && earlyContact.leave<.38);
	WeaveSkin::Ball earlyBall({},{},.1,.3);
	earlyBall.Test(whip);
	assert(earlyBall.first>.8 && earlyBall.first<.81);
	WeaveContact::SpinSweep whipSpin(axes,{},full,full,0,1);
	whipSpin.Add(whip,1);
	assert(whipSpin.first>.12 && whipSpin.first<.13);
	for(auto& v:whip) {v.early={};v.a.z=v.b.z=1.6;}
	WeaveContact::SpinSweep arc(axes,{},full,full,0,1,1);
	arc.Add(whip,1);
	assert(arc.first>.27 && arc.first<.29);
	WeaveContact::SpinSweep chord(axes,{},full,full,0,1);
	chord.Add(whip,1);
	assert(chord.first>1);
	// A stationary shard sweeps through a patch between both endpoints.
	// A midpoint-only orientation misses this quarter-of-step contact.
	const auto target=WeaveSurface::Spin(axes,omega,.25).forward*1.43;
	WeaveContact::Triangle patch{};
	for(int i=0;i<3;++i) {
		const auto p=target+Point{.002*(i-1),.002*(i==1),0};
		patch[i]={p,p};
	}
	for(auto p:WeaveSurface::vertices) assert(p.Dot(p)<1.51*1.51);
	for(auto [i,j,k]:WeaveSurface::faces) {
		const auto& v=WeaveSurface::vertices;
		const auto n=WeaveMesh::Cross(v[j]-v[i],v[k]-v[i]);
		assert(std::abs(n.Dot(v[i]))>.5*WeaveGrowth::Length(n));
	}
	const WeaveSpatial::Sphere sample{target,.004};
	auto heat=WeaveSurface::SpinOverlap(axes,{sample,sample},axes,omega,{full,full},1);
	assert(heat.Hit() && heat.enter>.1 && heat.enter<.25 && heat.leave>.25 && heat.leave<.5);
	for(int i=0;i<=100;++i) {
		const double t=std::lerp(heat.enter,heat.leave,i/100.);
		auto orientation=WeaveSurface::Spin(axes,omega,t);
		assert(WeaveSurface::Overlap(WeaveSurface::SweepRegion(axes,{sample,sample}),
			WeaveSurface::SweepRegion(orientation,{full,full}),1).Hit());
	}
	WeaveContact::SpinSweep angular(axes,omega,full,full,0,1);
	angular.Add(patch,.1);
	assert(angular.first>1);
	angular.Add(patch,1);
	assert(angular.first>.1 && angular.first<.25);
	// Contact lasts much less than 1/1024th of the sweep. The hull
	// translates and spins past a small face between the old sample times.
	const WeaveSpatial::Sphere tinyA{{-500.234,0,0},.005},tinyB{{499.766,0,0},.005};
	WeaveContact::SpinSweep narrow(axes,omega,tinyA,tinyB,0,1);
	WeaveContact::Triangle sliver{};
	for(unsigned j=0;j<3;++j) {
		const Point p{0,.001*(int(j)-1),.001*(j==1 ? 1:-1)};
		sliver[j]={p,p};
	}
	narrow.Add(sliver,1);
	assert(narrow.first>.50022 && narrow.first<.50024);
	const auto half=WeaveSurface::Spin(axes,omega,.5);
	WeaveContact::Sweep midpoint(WeaveSurface::SweepRegion(half,{full,full}));
	midpoint.Add(patch);
	assert(!midpoint.First(true).Hit());
	WeaveGrowth::Fuel diluted{100,true};
	diluted.Mix({},1,3,80);
	assert(!diluted.burning && diluted.temperature==40);
	// A fully enclosed smaller lobe has no contact with the outer skin
	// but overlaps the solid ice. Check both containment directions.
	const auto tiny=WeaveSurface::SweepRegion(axes,{{{},.01},{{},.03}});
	assert(WeaveSurface::Overlap(mesh,tiny,.7).leave==.7);
	assert(WeaveSurface::Overlap(tiny,mesh,1).leave==1);
	const auto falling=WeaveSurface::SweepRegion(axes,{{{0,0,4},.1},{{0,0,-4},.1}});
	const auto span=WeaveSurface::Overlap(mesh,falling,1);
	assert(span.Hit() && std::abs(span.enter-(4-1.575)/8)<.00001);
	assert(std::abs(span.leave-(4+.9)/8)<.00001);
	assert(!WeaveSurface::Overlap(mesh,falling,.25).Hit());
	const auto glancing=WeaveSurface::SweepRegion(axes,{{{.9,.9,0},.01},{{.9,.9,0},.01}});
	assert(!WeaveSurface::Overlap(mesh,glancing,1).Hit());
	using V=WeaveContact::Vertex;
	// All corners miss. Only the face interior crosses the lobe.
	const WeaveContact::Triangle face{V{{-5,-5,3},{-5,-5,-3}},
		V{{5,-5,3},{5,-5,-3}},V{{0,6,3},{0,6,-3}}};
	WeaveContact::Sweep sweep(mesh);
	sweep.Add(face,.24);
	assert(!sweep.First().Hit());
	sweep.Add(face);
	auto hit=sweep.First();
	assert(hit.Hit() && std::abs(hit.enter-.25)<.004 && std::abs(hit.leave-.625)<.004);
	WeaveContact::Sweep partial(mesh,0,.2);
	partial.Add(face);
	assert(!partial.First(true).Hit());
	auto bent=face;
	bent[0].b.z=2;
	bent[2].b.x=1;
	WeaveContact::Sweep deform(mesh);
	deform.Add(bent);
	assert(deform.First().Hit());
	// Both endpoints miss. Only the middle pose of this swinging plate hits.
	auto swing=face;
	for(auto& v:swing) {v.b=v.a;v.bend={0,0,-3};}
	WeaveContact::Sweep swept(mesh);
	swept.Add(swing);
	const auto crossing=swept.First();
	assert(crossing.Hit() && std::abs(crossing.enter-.25)<.003 && std::abs(crossing.leave-.75)<.003);
	WeaveSkin::Ball ballSwing({},{},.3);
	ballSwing.Test(swing);
	assert(std::abs(ballSwing.first-.45)<1e-6);
	WeaveSkin::Ball clipped({},{},.3,.4),later({},{},.3,.75);
	clipped.Test(swing);
	later.Test(swing);
	assert(clipped.first>1 && std::abs(later.first-.6)<1e-6);
	WeaveSkin::Part reset{std::make_shared<WeaveSkin::Shape>()};
	reset.shape->indices={0,1,2};
	reset.shape->scale=1;
	reset.shape->positions={{0,0,0},{1,0,0},{0,1,0}};
	assert(reset.Pose([](unsigned,Point p){return V{p+Point{1+2*p.x,0,0},p};}));
	assert(reset.bounds.hi.x==1 && reset.points[0].At(0).x==0);
	WeaveContact::SpinSweep swingIce(axes,{},full,full,0,1);
	swingIce.Add(swing,1);
	assert(std::abs(swingIce.first-.25)<.001);
	WeaveContact::Sweep gap(mesh);
	gap.spans={{WeaveSpatial::Result::Contact,.6,.9},{WeaveSpatial::Result::Contact,.1,.3}};
	assert(gap.First().leave==.3);

	WeaveSkin::Part panel{std::make_shared<WeaveSkin::Shape>()};
	panel.shape->indices={0,1,2};
	panel.points.assign(face.begin(),face.end());
	for(auto x:face) panel.bounds.Add(x.b);
	assert(panel.Ray({0,0,0},{0,0,-6},2)==.5);
	assert(panel.Ray({0,0,-6},{0,0,0},2)==.5);
	assert(panel.Ray({4,4,0},{4,4,-6},2)==2);
	assert(panel.Ray({0,0,0},{0,0,-2},2)==2);
	panel.Refit();
	WeaveSkin::Plume moving({},{0,0,1},.5,true);
	for(auto x:face) panel.bounds.Add(x.a);
	WeaveSkin::Ball still({},{},.3);
	panel.SweepBall(still);
	WeaveSkin::Ball current({},{},.3);
	panel.SweepBall(current,true);
	assert(current.first>1);
	WeaveContact::SpinSweep translating(axes,{},full,full,0,1);
	translating.Add(face,1);
	assert(std::abs(translating.first-.25)<.001);
	assert(std::abs(still.first-.45)<1e-6);
	WeaveSkin::Ball incoming({0,0,-3},{0,0,3},.6);
	panel.SweepBall(incoming);
	assert(std::abs(incoming.first-.45)<1e-6);
	WeaveSkin::Ball wide({5,5,0},{5,5,0},.1);
	panel.SweepBall(wide);
	assert(wide.first==2);
	panel.Sample(moving,.4);
	assert(!moving.found);
	panel.Sample(moving,.45);
	assert(moving.found && std::abs(moving.hit.z-.3)<1e-8);
	for(auto x:face) panel.bounds.Add(x.a);
	assert(panel.Ray({0,0,0},{0,0,6},2,0)==.5);
	assert(panel.Ray({0,0,0},{0,0,-6},2,.25)==2);
	// A .5 roll at .5 probability takes 1/30 s from entry.
	const auto birth=WeaveGrowth::Acquire(.5,.5,.1,.5,.9);
	assert(std::abs(birth-5./6)<1e-7);
	assert(WeaveGrowth::Acquire(.5,.5,.1,.5,.8)>1);
	WeaveGrowth::Branch late{7,{},Point{2,0,0}};
	late.acquired=birth;
	late.Step({},{},{2,0,0},.1*(1-late.StartFraction()),4,true);
	assert(std::abs(late.offset.x-.2)<1e-7 && late.StartFraction()==0);
	WeaveGrowth::Branch branch{1,{},Point{3,0,0}};
	for(int i=0;i<9;++i) assert(!branch.Step({},{},{3,0,0},.025,4,true).Hit());
	assert(branch.Step({},{},{3,0,0},.025,4,true).Hit());
	for(int i=0;i<8;++i) assert(!branch.Step({},{},{},.025,4,false).Hit());
	assert(!branch.target);
	branch={2,{},Point{1,0,0}};
	assert(!branch.Step({},{.2,0,0},{1,1,0},.05,4,true).Hit());
	assert(WeaveGrowth::Length(branch.offset)<=.60001);
	for(int steps:{1,7,121}) {
		WeaveGrowth::Flame flame;
		double elapsed=0;
		unsigned count=0;
		for(int i=0;i<steps;++i)
			flame.Pulses(.53/steps,3,.1,elapsed,[&]{
				++count;
				assert(std::abs(flame.reach-std::min(.8*count,3.))<1e-7);
			});
		assert(count==5 && std::abs(elapsed-.03)<1e-7);
	}
	WeaveGrowth::Flame front;
	assert(front.Advance(.5,2)==.25 && front.reach==2);
	const Point p{1,0,0},axis{1,0,0};
	assert(!WeaveSpatial::Cone(p,Point{},Point{},axis,0,.65,.9).Hit());
	assert(WeaveSpatial::Cone(p,Point{},Point{},axis,0,.65,2).enter==.5);
	AstralFire::Crystal::Piece shard{1,0};
	const auto r=shard.Radius();
	AstralFire::Converter pump(3,120);
	auto source=shard.Thermal(2),sink=shard.Thermal(1ull<<32);
	source.coldWindow=sink.hotWindow={WeaveSpatial::Result::Contact,0,1};
	source.hotWindow=sink.coldWindow={WeaveSpatial::Result::Clear};
	std::array patches{source,sink};
	assert(pump.Step({3,0,{},{},1,false},patches));
	assert(patches[0].joules<0 && patches[1].joules>0);
	assert(std::abs(patches[1].joules-pump.Energy().deposited)<1e-7);
	assert(std::abs(patches[0].joules+pump.Energy().extracted)<1e-7);
	assert(std::abs(pump.Energy().Balance()-120)<1e-7);
	shard.Exchange(300,0,.5);
	assert(shard.Radius()==r);
	shard.Exchange(300,1,.5);
	assert(shard.Radius()<r && shard.Radius()>0);
	shard.Exchange(300,2,2);
	assert(shard.Radius()==0);

	assert(argc>=2 && argc<=4);
	for(int arg=2;arg<argc;++arg) {
		const auto opened=std::chrono::steady_clock::now();
		WeaveSkin::Catalog scenery(argv[arg]);
		const auto indexed=std::chrono::steady_clock::now();
		std::printf("Directory load %.2f ms\n",std::chrono::duration<double,std::milli>(indexed-opened).count());
		assert(!scenery.entries.empty());
		if(arg==2) {
			// Starfield.esm 00001263, adjacent sections Mesh197:2 and :10.
			// Local-space replay with the same object transform for both parts.
			WeaveSkin::Part sourcePart{scenery.Find("geometries/3f37013d331e3d18f89d/6c0eee6638d67a6f5123.mesh")};
			WeaveSkin::Part receiver{scenery.Find("geometries/5cb67f7ccc68f4e2feb6/3f193517327847a70a38.mesh")};
			assert(sourcePart.shape && receiver.shape);
			assert(sourcePart.Stationary([](Point v){return v;}));
			assert(receiver.Stationary([](Point v){return v;}));
			WeaveSpread::Build(*sourcePart.shape);
			const auto& ids=sourcePart.shape->indices;
			unsigned linked=0,ignitions=0;
			for(unsigned j=0;j<ids.size();++j) {
				if(sourcePart.shape->neighbors[j]!=~0u) continue;
				const auto a=sourcePart.points[ids[j]].b,b=sourcePart.points[ids[j-j%3+(j+1)%3]].b;
				if((a-b).Dot(a-b)<.000004) continue;
				unsigned budget=2048;
				WeaveSpread::Seam contact{a,b,.42};
				contact.Match(receiver,budget);
				if(contact.matches!=1 || !budget) continue;
				++linked;
				WeaveGrowth::Fuel burning,seamFuel,vacuum;
				burning.Heat(.5,1030,420,1.225);
				double mass=.52;
				for(int pulse=0;pulse<6 && !seamFuel.burning;++pulse) {
					const auto paid=WeaveGrowth::Combustion::Step(burning,mass,.52,.12,1.225,1030);
					assert(paid.paid>0);
					unsigned remaining=2048;
					WeaveSpread::Walk(sourcePart,j/3,(a+b)*.5,.42,[](unsigned,Point,Point){return false;},
						[&](WeaveSpread::Seam seam){
							seam.Match(receiver,remaining);
							if(!remaining || seam.matches!=1 || seam.face!=contact.face) return false;
							seamFuel.Heat(paid.exposure*.45,paid.heat/paid.paid,370,1.225);
							vacuum.Heat(paid.exposure*.45,paid.heat/paid.paid,370,0);
							return true;
						});
				}
				assert(!vacuum.burning);
				if(seamFuel.burning) ++ignitions;
			}
			std::printf("Mesh197 material 7 to 8: %u seams, %u ignition trials passed\n",linked,ignitions);
			assert(linked && ignitions==linked);
			// The actual cardboard carton used by weave_systems_fire (base
			// 0000851D). Test in local metres without inventing a Havok hit.
			auto box=scenery.Find("geometries/bd719071d879487ae0cf/3272d81a0604f7bd8efb.mesh");
			if(box) {
				WeaveSkin::Part carton{box};
				assert(carton.Stationary([](Point p){return p;}));
				WeaveSkin::Plume far({0,-9.25,1},{},2.4,false);
				carton.Sample(far,1);
				assert(!far.found);
				WeaveSkin::Plume planted({0,0,1},{},2.4,false);
				carton.Sample(planted,1);
				assert(planted.found);
				WeaveGrowth::Flame cartonFront{};
				int first=0;
				for(int tick=1;tick<=180;++tick) {
					cartonFront.Advance(1./120,2.4);
					WeaveSkin::Plume flying({0,-6.+tick/30.,.14},{0,1,0},cartonFront.reach,true);
					carton.Sample(flying,1);
					if(flying.found) { first=tick; break; }
				}
				assert(first>90 && first<120);
				WeaveGrowth::Fuel src{},neighbor{};
				src.Heat(.45,1100,230,1.225);
				assert(src.burning);
				double mass=.32;
				unsigned connections=0;
				for(int i=0;i<32 && mass>0 && !neighbor.burning;++i) {
					const auto pulse=WeaveGrowth::Combustion::Step(src,mass,.32,.12,1.225,850);
					if(!pulse.paid) break;
					WeaveSpread::Next(carton,planted.face,planted.hit,.42,[&](unsigned face,Point p,Point){
						if(face==planted.face || WeaveGrowth::Length(p-planted.hit)<=.28) return false;
						++connections;
						neighbor.Heat(pulse.exposure*.45,pulse.heat/pulse.paid,230,1.225);
						return true;
					});
				}
				std::printf("Cardboard: planted face %u, flying tick %d, conductive pulses %u, ignition %d\n",
					planted.face,first,connections,int(neighbor.burning));
				assert(neighbor.burning);
			}
		}
		std::size_t triangles=0;
		std::size_t measured=0,measuredTris=0;
		double refitMs=0,staticMs=0;
		std::vector<const std::string*> order;
		for(const auto& row:scenery.entries) order.push_back(&row.first);
		std::sort(order.begin(),order.end(),[&](auto a,auto b){
			return scenery.entries.at(*a).start<scenery.entries.at(*b).start;
		});
		for(auto* key:order) {
			const auto& name=*key;
			auto& entry=scenery.entries.at(name);
			auto shape=scenery.Find(name.c_str());
			assert(shape);
			if(arg==3) assert(name.find(char(31))!=std::string::npos);
			else assert(!shape->width);
			triangles+=shape->indices.size()/3;
			WeaveSkin::Part part{shape};
			if(!shape->width) assert(part.Stationary([](Point p){return p;}));
			else assert(part.Pose([](unsigned,Point p){return WeaveContact::Vertex{p,p};}));
			const auto& idx=shape->indices;
			const auto a=part.points[idx[0]].b,b=part.points[idx[1]].b,c=part.points[idx[2]].b;
			const auto mid=(a+b+c)*(1./3);
			auto normal=WeaveMesh::Cross(b-a,c-a);
			if(WeaveGrowth::Length(normal)>1e-8) {
				normal=normal*(.05/WeaveGrowth::Length(normal));
				assert(part.Ray(mid-normal,mid+normal,2)<=.500001);
			}
			if(arg==2 && measured<512 && shape->indices.size()>=3000) {
				auto same=[](Point p){return p+Point{7,-1,3};};
				using Clock=std::chrono::steady_clock;
				const auto t0=Clock::now();
				assert(part.Pose([&](unsigned,Point p){return V{same(p),same(p)};}));
				const auto t1=Clock::now();
				const auto box=part.bounds;
				const auto groups=part.groups;
				const auto t2=Clock::now();
				assert(part.Stationary(same));
				const auto t3=Clock::now();
				assert(WeaveGrowth::Length(box.lo-part.bounds.lo)<1e-9);
				assert(WeaveGrowth::Length(box.hi-part.bounds.hi)<1e-9);
				assert(groups.size()==part.groups.size());
				for(std::size_t j=0;j<groups.size();++j) {
					assert(WeaveGrowth::Length(groups[j].lo-part.groups[j].lo)<1e-9);
					assert(WeaveGrowth::Length(groups[j].hi-part.groups[j].hi)<1e-9);
				}
				++measured;
				measuredTris+=shape->indices.size()/3;
				refitMs+=std::chrono::duration<double,std::milli>(t1-t0).count();
				staticMs+=std::chrono::duration<double,std::milli>(t3-t2).count();
			}
			entry.shape.reset();
		}
		scenery.Trim();
		assert(scenery.resident.empty());
		if(measured) std::printf("Warm buffers, %zu models / %zu faces: animated %.3f ms, stationary %.3f ms\n",
			measured,measuredTris,refitMs,staticMs);
		std::printf("%s %zu meshes, %zu triangles validated\n",arg==2 ? "Scenery":"Attachments",scenery.entries.size(),triangles);
	}
	WeaveSkin::Catalog catalog(argv[1]);
	assert(catalog.Find("Naked_M:0") && catalog.Find("CS770_Plate0"));
	unsigned shields=0,skins=0;
	std::size_t tris=0,visited=0,total=0;
	for(auto& [name,entry]:catalog.entries) {
		auto s=catalog.Find(name.c_str());
		assert(s);
		tris+=s->indices.size()/3;
		if(s->width) ++skins;
		else {assert(name.starts_with("CS770_")); ++shields;}
		if(name=="Naked_M:0" || !s->width) {
			WeaveSkin::Part part{s};
			assert(part.Pose([](unsigned,Point v){return V{v,v+Point{.1,0,0}};}));
			for(auto x:part.points) assert(std::abs(x.b.x-x.a.x-.1)<1e-6);
			if(!s->width) {
				// Target a point on the moving face at the actual midpoint
				// of the sweep. An endpoint-only anchor drifts away in flight.
				auto at=[&](int j){return part.points[s->indices[j]].At(.5);};
				const auto center=(at(0)+at(1)+at(2))*(1./3.);
				const Point step{0,0,.25};
				auto probe=[&](Point origin) {
					auto path=WeaveSurface::SweepRegion(axes,{{origin-step,.012},{origin+step,.012}});
					WeaveContact::Sweep query(path,0,1);
					part.Test(query,1);
					return query.First(true).Hit();
				};
				assert(probe(center));
				assert(!probe(center+Point{0,0,3}));
			}
			if(name=="CS770_Plate0") {
				// Replay the actual translated plate relative to a stationary
				// lamp, then translate both and verify identical depth texels.
				const auto center=(part.bounds.lo+part.bounds.hi)*.5;
				auto shadows=[&](double t,Point light){
					WeaveShadow::Cube map;
					const auto& idx=part.shape->indices;
					auto at=[&](std::size_t i){return part.points[idx[i]].At(t)-light;};
					for(std::size_t i=0;i<idx.size() && !map.Full();i+=3)
						map.Triangle(at(i),at(i+1),at(i+2));
					return map;
				};
				const auto lamp=center+Point{.42,.32,.27};
				const auto start=shadows(0,lamp),moved=shadows(1,lamp);
				const auto together=shadows(1,lamp+Point{.1,0,0});
				assert(start.hits && moved.hits && moved.Changed(&start));
				assert(start.data==together.data && start.blocks==together.blocks);
				std::printf("Moving CS770 plate shadow samples %u -> %u, co-motion invariant\n",start.hits,moved.hits);
			}
			WeaveContact::Sweep actual(mesh);
			part.Test(actual,1);
			assert(actual.First(true).Hit());
			auto brute=part;
			brute.groups.clear();
			for(int k=0;k<12;++k) {
				const double t=k/12.;
				const auto center=part.points[s->indices[(k*117)%s->indices.size()]].At(t);
				const Point dz{0,0,2};
				WeaveSkin::Ball ball(center-dz,center+dz,.06),reference=ball;
				part.SweepBall(ball);
				brute.SweepBall(reference);
				assert(ball.first==reference.first && ball.first<=1);
				WeaveSkin::Plume flame(center-Point{0,0,.02},{0,0,1},.06,true),fullScan=flame;
				part.Sample(flame,t);
				brute.Sample(fullScan,t);
				assert(flame.found && flame.distance2==fullScan.distance2);
				assert(part.Ray(center-dz,center+dz,2,t)==brute.Ray(center-dz,center+dz,2,t));
				const auto tip=WeaveSurface::SweepRegion(axes,{{center,.012},{center+Point{.01,0,0},.02}});
				WeaveContact::Sweep fast(tip,.15,.85),slow(tip,.15,.85);
				part.Visit(fast.bounds,[&](auto l,auto h){visited+=(h-l)/3;});
				total+=s->indices.size()/3;
				part.Test(fast,.75);
				brute.Test(slow,.75);
				assert(fast.spans.size()==slow.spans.size());
				for(std::size_t j=0;j<fast.spans.size();++j) {
					assert(fast.spans[j].enter==slow.spans[j].enter);
					assert(fast.spans[j].leave==slow.spans[j].leave);
				}
			}
		}
		entry.shape.reset();
	}
	assert(visited<total);
	std::printf("Candidate triangles %zu / %zu\n",visited,total);
	assert(shields==16 && skins>2000);
	std::printf("WeaveContact OK: %u skins, %u shield parts, %zu triangles\n",skins,shields,tris);
}
