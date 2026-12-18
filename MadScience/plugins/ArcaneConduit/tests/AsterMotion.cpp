// Standalone test of the live animation state machine. Build with C++20.
#include "../src/AsterMotion.h"
#include <cassert>
#include "../src/SummonMotion.h"
#include <cstdio>
using namespace ARC::ConduitVisuals;
int main()
{
	using namespace ARC::SummonMotion;
	static_assert(IsDeployment("Arc_Spell_ElinDeployTurret") && !IsDeployment("Arc_Spell_ElinScannerDrone"));
	static_assert(Gather(0,1) == .32f && Gather(0,3)<Gather(1,3) && Gather(2,3)==.50f);
	static_assert(Step(.05f,10.f,.1f)==.05f);
	for (int fps : { 15, 30, 60, 144 }) {
		AsterMotion m;
		const float dt = 1.f / fps;
		auto tick = [&](bool held=false, bool ward=false, bool cloak=false, bool aim=false, float charge=-1.f) {
			m.Tick(dt, false, held, charge >= 0.f, charge, aim, ward, cloak, 8.f);
			assert(.039f + m.RingOffset(-1) - m.RingOffset(1) >= .02499f);
			assert(std::abs(m.LensOffset()) <= .01801f);
			for (int i=0; i<6; ++i) {
				auto p = m.Particle(i);
				assert(p.scale >= 0 && p.scale <= 1 && std::hypot(p.x,p.z) <= .03001f);
			}
			for (int i=0; i<8; ++i) {
				for (bool close : { false, true }) {
					float a=m.Hinge(i,close,cloak,3);
					assert(a>=0.f && a<=1.f);
					if (m.Strand(i)>0.f) assert(a>.9999f);
				}
				if (m.focus>0.f && !m.recall) assert(m.Strand(i)>.9999f);
			}
		};
		for (int j=0; j<=fps; ++j) tick(true,false,false,false,float(j)/fps);
		assert(m.focus>.87f && m.spin>0.f && m.speed>0.f);
		m.Begin(Pattern::Outward,1.f,true);
		tick();
		assert(m.focus>.99f);
		for (int j=0; j<fps; ++j) tick();
		assert(!m.casting && !m.focus && !m.progress && m.speed<.01f);
		for (int j=0; j<fps; ++j) tick(false,false,false,true);
		assert(m.marker==1 && !m.rays && m.Hinge(2,true,false,1)>.5f);
		m.Begin(Pattern::Place,.5f,false);
		bool formed=false;
		for (int j=0; j<fps; ++j) { tick(); formed |= m.focus>.8f; }
		assert(formed && !m.progress);
		m.Begin(Pattern::Channel,.9f,true);
		for (int j=0; j<fps*3; ++j) {
			if (j%3==0) m.Begin(Pattern::Channel,.9f,true);
			tick(true);
			if (j>=fps) assert(m.focus>.70f && m.channel);
		}
		for (int j=0; j<fps; ++j) tick();
		assert(!m.casting && !m.channel && m.progress==0);
		m.Begin(Pattern::Self,.8f,false);
		bool returning=false;
		for (int j=0; j<fps; ++j) { tick(); returning |= m.recall>0 && m.focus>0 && m.rays==0; }
		assert(returning);
		for (int j=0; j<fps; ++j) tick(false,true);
		assert(m.Hinge(0,true,false,1)>.4f && !m.rays);
		tick(false,false,true);
		assert(m.Hinge(0,true,true,1)!=m.Hinge(2,true,true,1));
		m.Tick(dt,true,true,true,1,true,true,true,8);
		assert(!m.guard && !m.marker && !m.progress && !m.focus);
		m.Tick(dt,false,true,true,.74f,false,false,false,8,true);
		assert(m.Strand(0)>m.Strand(1));
		tick();
		assert(!m.focus && !m.rays && !m.fused);
		m = {};
		m.Begin(Pattern::Outward,1,true);
		m.Tick(.15f,false,false,false,0,false,false,false,8);
		m.Tick(.05f,false,false,false,0,false,false,false,8);
		assert(m.Strand(0)>m.Strand(1));
		m = {};
		m.Begin(Pattern::Channel,1,false);
		for (int j=0; j<fps*2; ++j)
			m.Tick(dt,false,true,false,0,false,false,false,8,false,.32f);
		assert(m.staged && m.progress == .32f && !m.focus && !m.rays);
		formed=false;
		for (int j=0; j<fps; ++j) { tick(); formed |= m.focus>.8f; }
		assert(formed && !m.staged && !m.casting && !m.progress);
		for (auto summon : {Pattern::Creature, Pattern::Turret}) {
			m={};
			m.kind=summon;
			for (int j=0;j<fps;++j) tick(false,false,false,true);
			assert(m.Hinge(0,false,false,1)>m.Hinge(7,false,false,1) && !m.focus);
			if (summon==Pattern::Turret) assert(m.Hinge(0,false,false,1)==m.Hinge(4,false,false,1));
			m.Begin(summon,1,true);
			formed=false;
			for (int j=0;j<fps;++j) {
				tick();
				formed |= m.focus>.95f;
				assert(m.recoil==0);
			}
			assert(formed && !m.casting && !m.progress);
			m.kind=summon;
			tick(false,false,false,true);
			m.Tick(dt,true,false,false,0,false,false,false,8);
			assert(!m.focus && !m.rays && !m.casting);
		}
		std::printf("PASS Aster at %d fps\n",fps);
	}
}
