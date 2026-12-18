#include "../plugins/ShipWeaponPowers/src/WasteBlast.h"
#include <cassert>
#include <cstdio>
#include <limits>

int main()
{
	using namespace SWP::WasteBlast;
	Meter a, b;
	a.Feed(25); a.Feed(25); a.Feed(25); a.Feed(20);
	assert(a.percent == 95 && b.percent == 0 && !a.Tick(1, true));
	a.Feed(10);
	assert(a.Full() && a.remaining == 10);
	assert(!a.Tick(9.5f, false));
	a.Feed(20);
	assert(a.remaining == 0.5f && a.Tick(0.5f, false));
	a.Request(12);
	assert(!a.Tick(0.1f, true) && a.Matches(12) && !a.Matches(11));
	a.Hold();
	assert(a.Full() && !a.Matches(12) && !a.Tick(0.5f, false));
	assert(a.Tick(0.25f, false));
	a.Fire();
	assert(!a.Full() && a.percent == 0 && !a.Tick(100, true));
	b.Restore(100, 7.0f);
	assert(b.Tick(0.1f, true));
	b.Request(13);
	assert(!b.Tick(2.5f, false) && !b.Matches(13) && b.Full());
	b.Restore(180, 99.0f);
	assert(b.remaining == 10 && b.Full());
	b.Restore(-20, 0);
	assert(!b.Full() && b.percent == 0);

	// A normal countdown resumes. A saved safety hold never fires at a
	// different camera direction on load, even for old zero-second saves.
	Meter resumedTimer;
	resumedTimer.Restore(100, 4.0f);
	resumedTimer.Interrupt(false);
	assert(!resumedTimer.needsAim && !resumedTimer.Tick(3.9f, false));
	assert(resumedTimer.Tick(0.2f, false));
	resumedTimer.Restore(100, 0.0f);
	assert(resumedTimer.needsAim && !resumedTimer.Tick(20, false));
	resumedTimer.Retarget();
	assert(resumedTimer.Tick(0, true));
	resumedTimer.Request(21);
	const bool savedHold = resumedTimer.Interrupted(false);
	resumedTimer.Restore(100, 4.0f, savedHold);
	assert(savedHold && resumedTimer.Full() && !resumedTimer.Matches(21));
	assert(!resumedTimer.Tick(10, false) && resumedTimer.remaining == 4.0f);
	resumedTimer.Retarget();
	resumedTimer.Request(22);
	resumedTimer.Interrupt(true);
	assert(resumedTimer.needsAim && !resumedTimer.Matches(22));
	resumedTimer.Retarget();
	assert(resumedTimer.Tick(0, true));
	resumedTimer.Request(23);
	assert(resumedTimer.Matches(23) && !resumedTimer.Matches(22));
	resumedTimer.Fire();
	assert(!resumedTimer.needsAim && !resumedTimer.Full());
	resumedTimer.Restore(100, std::numeric_limits<float>::quiet_NaN());
	assert(resumedTimer.needsAim);
	resumedTimer.Restore(75, 0.0f, true);
	assert(!resumedTimer.needsAim && resumedTimer.percent == 75);

	const Point o{}, y{0,1,0};
	const Contact enemy{{0,800,0},true};
	const Contact far{{0,1300,0},true};
	const Contact offAxis{{400,100,0},true};
	assert(Aim(o,o,y,{}).impact.y == Range);
	const auto aim = Aim(o,o,y,{far,enemy,offAxis});
	assert(aim.safe && aim.impact.y == 800);
	assert(!Aim(o,o,y,{enemy,{{0,400,0},false}}).safe);
	assert(!Aim(o,o,y,{enemy,{{150,800,0},false}}).safe);
	assert(!Aim(o,o,y,{enemy,{{0,950,0},false}}).safe);
	assert(Aim(o,o,y,{enemy,{{0,1100,0},false}}).safe);
	assert(Aim(o,o,y,{enemy,{{350,400,0},false}}).safe);
	assert(!Aim(o,o,y,{{{0,1500,0},false}}).safe);
	assert(!Aim(o,o,y,{{{0,50,0},true}}).safe);
	assert(!Aim(o,o,{},{}).safe);
	assert(!Aim(o,{240,0,0},y,{{{240,800,0},true},{{120,400,0},false}}).safe);
	assert(Aim(o,o,{1,0,0},{{{520,0,0},true}}).impact.x == 520);
	const Contact picked{{0,900,0},true,42};
	const Contact escort{{0,400,0},false,25};
	const auto held = Aim(o,o,y,{picked,escort});
	assert(!held.safe && held.target == 42);
	const Contact moving{{140,900,0},true,42};
	const Contact replacement{{0,700,0},true,41};
	const auto resumed = Aim(o,o,y,{moving,replacement},held.target);
	assert(resumed.safe && resumed.target == 42 && resumed.impact.x == 140);
	assert(Aim(o,o,y,{moving,replacement}).target == 41);
	assert(!Aim(o,o,y,{moving,{{70,450,0},false,25}},42).safe);
	assert(!Aim(o,o,y,{moving,{{250,900,0},false,25}},42).safe);
	assert(!Aim(o,o,y,{replacement},42).safe);
	assert(!Aim(o,o,y,{{{0,900,0},false,42}},42).safe);
	assert(!Aim(o,o,y,{{{0,2600,0},true,42}},42).safe);
	assert(!Aim(o,o,y,{{{900,600,0},true,42}},42).safe);
	assert(!Aim(o,o,y,{{{0,-600,0},true,42}},42).safe);
	assert(Aim(o,{0,-180,0},y,{}).impact.y == Range);
	assert(Aim(o,{0,-180,0},y,{{{0,2440,0},true,42}}).target == 42);
	assert(Aim(o,{0,130,0},y,{}).impact.y == Range);
	assert(Obstructed(900,430) && !Obstructed(900,860));
	assert(Obstructed(900,std::numeric_limits<float>::quiet_NaN()));
	std::puts("Waste charge, timing, retargeting, moving locks, obstructions, range and friendly safety passed.");
}
