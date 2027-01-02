#include "../../../MadScience/plugins/ArcaneConduit/src/AdaptiveWhip.h"
#include <cassert>
#include <iostream>
using namespace ARC::AdaptiveWhip;

int main() {
    GestureDatabase db;
    const std::set<std::string> styles{"ag_tkd:taekwondo","test:style"};
    const auto packs=std::filesystem::path(__FILE__).parent_path()/"../../../docs/Aetherguard-Concepts/Combat/Movesets";
    db.load(packs,styles,[](auto path,unsigned line) {
        std::cerr<<path<<" invalid row "<<line<<"\n"; assert(false);
    });
    assert(db.get("ag_tkd:taekwondo").limb[6]==Limb::highKick);
    assert(db.get("ag_tkd:taekwondo").limb[2]==Limb::lowKick);
    assert(db.get("test:style").limb[6]==Limb::high);
    assert(!db.add("unknown|limb|R|kick",styles));
    assert(!db.add("test:style|blade|DR|reap",styles));
    assert(!db.add("test:style|guard|X|low",styles));
    assert(!db.add("test:style|limb|U|kick|extra",styles));
    assert(db.add("test:style|limb|R|highPunch",styles));
    assert(!db.add("test:style|limb|R|lowPunch",styles));
    assert(db.get("test:style").limb[0]==Limb::kick);
    assert(db.add("test:style|blade|UR|cut",styles));
    assert(db.add("test:style|guard|UR|low",styles));
    assert(db.add("test:style|limb|UR|lowPunch",styles));
    assert(db.add("test:style|segment|UR|hook",styles));
    for(int i=1;i<=500;i++) {
        const float span=i*.001f;
        const auto t=braidTransform(span);
        assert(std::abs(t.axial*t.bound*.086f-span)<.00001f);
        assert(t.radial*t.bound>.77f && t.radial*t.bound<1.09f);
        assert(t.axial<=1 && t.radial<=1);
    }
    assert(braidTransform(0).bound<.001f && braidTransform(NAN).bound<.001f);
    assert(validSocket(4.64f,.133f) && validSocket(1,.0296f));
    assert(!validSocket(6,.074f) && !validSocket(1,.4f) && !validSocket(NAN,.074f));
    State cast; cast.bound=true; cast.weapon=1; cast.begin(crack,.38f,.9f);
    cast.age=.24f;
    assert(cast.terminal(cast.age).exit()==.074f);
    assert(cast.shift(0,[](float){return true;}));
    float prior=.074f;
    for(int i=0;i<=140;++i) {
        float now=cast.terminal(.24f+.001f*i).exit();
        assert(now>=prior && now-prior<.004f); prior=now;
    }
    assert(prior==.133f);
    cast.guard=true;
    assert(cast.terminal(.38f).exit()<.03f);
    constexpr float rad=.01745329252f;
    for(int fps:{15,24,30,60,120,144,240}) {
        const float dt=1.f/fps;
        for(unsigned sector=0;sector<8;++sector) {
            for(float offset:{-22.f,0.f,22.f}) {
                const float angle=(45.f*sector+offset)*rad;
                Look frame{0,0,dt,3.5f,0,1,true};
                Gesture test;
                frame.feed(test,false);
                frame.motion=1;
                frame.yaw=6*rad*std::cos(angle);
                frame.pitch=6*rad*std::sin(angle);
                frame.feed(test,true);
                assert(test.sector==sector && test.resolve(false,false)==defaults.segment[sector]);
            }
        }
        {
            Look frame{0,0,dt,3.5f,0,1,true,&db.get("test:style")};
            DirectGesture strike;
            GuardGesture guard;
            Gesture whip;
            strike.update(frame,false,false);
            guard.update(frame,true,false);
            frame.feed(whip,false);
            frame.motion=1; frame.yaw=5*rad; frame.pitch=-5*rad;
            const auto cmd=strike.update(frame,true,true,true,false);
            frame.feed(whip,true);
            assert(cmd.fire && cmd.low && !cmd.kick && !cmd.reverse(true));
            assert(guard.update(frame,true,false) && whip.resolve(false,false)==hook);
        }
        auto direct=[&](float x,float y,bool foot,bool low) {
            DirectGesture input;
            Look look{0,0,dt,3.5f,0,1,true};
            assert(!input.update(look,false,false).fire);
            assert(!input.update(look,true,true,foot,low).fire);
            look.motion++;
            look.yaw=x*rad;
            look.pitch=y*rad;
            const auto command=input.update(look,false,true);
            assert(command.fire && !input.update(look,false,false).fire);
            return command;
        };
        auto down=direct(0,6,true,false);
        assert(down.kick && down.low && !down.reverse(true));
        auto up=direct(0,-6,false,true);
        assert(!up.kick && !up.low && up.reverse(false));
        assert(direct(6,0,false,false).kick && !direct(-6,0,true,true).kick);
        assert(direct(-6,6,true,false).low);
        DirectGesture plain;
        Look camera{0,0,dt,3.5f};
        assert(plain.update(camera,true,true).fire);
        camera.modified=true;
        assert(!plain.update(camera,false,false).fire);
        assert(!plain.update(camera,true,true,true,true).fire);
        auto tap=plain.update(camera,false,false);
        assert(tap.fire && tap.kick && tap.low && tap.reverse(true) && !tap.reverse(false));
        GuardGesture defense;
        assert(!defense.update(camera,true,false));
        camera.pitch=6*rad; camera.motion++;
        assert(defense.update(camera,true,false));
        camera.pitch=0; camera.motion++;
        assert(!defense.update(camera,true,true));
        camera.modified=false;
        assert(defense.update(camera,true,true));
        assert(!defense.update(camera,false,false));
        auto stroke=[&](float dx,float dy,bool turn=false,float threshold=3.5f) {
            Gesture input;
            input.sample(0,0,0,dt,false,threshold,true);
            const int frames=std::max(1,fps/10);
            for(int f=1;f<=frames;++f) {
                input.sample(dx*rad*f/frames,dy*rad*f/frames,2*f,dt,f==1,threshold,true);
                assert(input.resolve(true,false)==idle);
            }
            if(turn) input.sample((dx-5)*rad,dy*rad,99,dt,false,threshold,true);
            return input.resolve(false,false);
        };
        assert(stroke(6,0)==slash && stroke(-6,0)==wave);
        assert(stroke(0,6)==crack && stroke(0,-6)==hook);
        assert(stroke(-6,6)==cut && stroke(0,6,true)==reap);
        assert(stroke(1,-1)==crack && stroke(6,0,false,0)==crack);
        assert(stroke(6,0,false,8)==crack);
        Gesture g;
        g.sample(359*rad,0,0,dt,false,3.5f,true);
        g.sample(1*rad,0,1,dt,true,3.5f,true);
        assert(g.resolve(false,true)==slash && g.resolve(false,false)==crack);
        g.sample(4*rad,0,2,dt,false,3.5f,true);
        assert(g.resolve(false,false)==slash);
        g={};
        g.sample(0,0,0,dt,false,3.5f,true);
        g.sample(15*rad,0,0,dt,true,3.5f,true);
        assert(g.resolve(false,false)==crack); // look movement without mouse
        while(g.age<.32f) g.sample(15*rad,0,0,dt,false,3.5f,true);
        assert(g.resolve(true,false)==reap);
        g={};
        assert(g.resolve(false,true)==idle);
        g.sample(0,0,0,dt,false,3.5f,false);
        g.sample(-10*rad,0,1,dt,true,3.5f,false);
        assert(g.resolve(false,false)==crack && !g.choice);
        g.sample(-25*rad,0,2,dt,false,3.5f,true,1);
        assert(!g.choice && g.x==0); // no pre-modifier movement
        g.sample(-27*rad,0,3,dt,false,3.5f,true,1);
        g.sample(-27*rad,0,4,dt,false,3.5f,false,1);
        g.sample(-27*rad,0,5,dt,false,3.5f,true,2);
        g.sample(-29*rad,0,6,dt,false,3.5f,true,2);
        assert(!g.choice); // partial strokes cannot join
        g.sample(-34*rad,0,7,dt,false,3.5f,true,3);
        assert(!g.choice); // rapid release and repress between frames
        g.sample(-39*rad,0,8,dt,false,3.5f,true,3);
        g.sample(-15*rad,0,9,dt,false,3.5f,false,3);
        assert(g.resolve(false,false)==wave);
        g.sample(0,0,10,dt,true,3.5f,true,4);
        g.sample(0,6*rad,11,dt,false,3.5f,true,4);
        g.sample(0,6*rad,12,dt,false,3.5f,false,4);
        g.sample(0,6*rad,13,dt,false,3.5f,true,5);
        g.sample(-6*rad,6*rad,14,dt,false,3.5f,true,5);
        assert(g.choice==crack); // no quarter turn across separate holds
        g.sample(0,0,15,dt,true,3.5f,false);
        while(g.age<.32f) g.sample(0,0,16,dt,false,3.5f,false);
        assert(g.resolve(true,false)==reap);
    }
    std::cout<<"Eight sectors, style overrides, conflict fallback, modifier gating, interrupted strokes, quarter turn, dead zone, wrap, hold and reset passed at 15-240 FPS.\n";
    State w{};
    w.weapon=123; w.bound=true;
    constexpr float start[]={0,.17f,.24f,.30f,.38f,.33f,.41f};
    constexpr float total[]={0,.44f,.50f,.567f,.667f,.60f,1.12f};
    float pool=12;
    int calls=0;
    auto debit=[&](float amount) {
        ++calls;
        if(pool<amount) return false;
        pool-=amount;
        return true;
    };
    for(auto m:{cut,slash,crack,wave,hook}) {
        w.begin(m,start[m],total[m]);
        assert(w.deploy(12,debit) && calls==0);
    }
    w.begin(reap,start[reap],total[reap]);
    for(float age:{0.f,.41f,.76f,1.1f}) {
        w.age=age;
        assert(w.deploy(12,debit) && pool==0 && calls==1);
    }
    w.stop();
    assert(!w.bladePaid && w.deploy(12,debit) && calls==1);
    w.begin(reap,start[reap],total[reap]);
    assert(!w.deploy(12,debit) && !w.bladePaid && pool==0 && calls==2);
    w.stop();
    assert(!w.window());
    std::cout<<"Essence charged once per blade deployment, free tips and recovery, empty pool rejected.\n";
    for(auto m:{slash,crack,wave,hook}) {
        w.begin(m,start[m],total[m]);
        w.age=w.startup+State::contactTail;
        assert(w.window()==0 && w.pose(1).extension==1);
        w.age+=.06f;
        assert(!w.window() && std::abs(w.pose(1).extension-.5f)<.001f);
        w.age+=.06f;
        assert(w.age<w.duration && w.pose(1).extension<.001f && !w.window());
    }
    for(int fps:{15,24,30,60,120,144,240}) {
        for(Move move:{cut,slash,crack,wave,hook,reap}) {
            w.begin(move,start[move],total[move]);
            int first=0,second=0,late=0;
            for(int f=1; f<=int(w.duration*fps); ++f) {
                w.previous=w.age;
                w.age=float(f)/fps;
                auto phase=w.window();
                for(int i=1;i<=11;++i) {
                    auto p=w.pose(i/11.f);
                    assert(p.extension>=0 && p.extension<=1 && std::isfinite(p.bend));
                    assert(move==reap || p.edge==0);
                    if(move==hook) assert(p.tip==Tip::barb);
                    if(move==wave) assert(p.tip==Tip::blade);
                    if(move==cut) assert(p.extension==0);
                    if(phase && move!=cut && move!=reap) {
                        // The long whip finishes paying out 15 ms into contact.
                        // Verify both the deployment floor and full reach.
                        assert(p.extension>.90f);
                        if(w.age>=w.startup-.069f) assert(p.extension==1);
                    }
                    if(phase==2) assert(move==reap && p.edge>.98f);
                    if(w.accept(phase,55)) { if(phase==1) ++first; else ++second; }
                    if(phase==2 && w.accept(phase,66)) ++late;
                }
            }
            assert(first==1 && second==(move==reap) && late==second);
            w.stop();
            assert(!w.window() && !w.accept(2,55));
        }
    }
    w.begin(reap,.41f,1.12f);
    w.previous=.7f; w.age=.74f;
    assert(w.window()==2);
    w.stowed=true; assert(!w.window() && w.pose(1).tip==Tip::closed);
    w.stowed=false; w.guard=true; assert(!w.window());
    w.guard=false; w.bound=false; assert(!w.window());
    w.bound=true; w.stop(); assert(!w.window());
    assert(returnScale==.65f);
    std::cout<<"Whip forms, guard, interrupts and distinct multi-target windows passed at 15-240 FPS.\n";
    pool=12; calls=0;
    w.begin(wave,.38f,.667f);
    w.age=.30f;
    assert(w.accept(1,42) && w.shift(12,debit));
    w.age+=.055f;
    auto base=w.pose(1.f/11).edge,tip=w.pose(1).edge;
    assert(base>tip && w.shift(12,debit));
    assert(std::abs(base-w.pose(1.f/11).edge)<1e-5f && w.pose(1).edge==tip);
    w.age+=.02f;
    assert(w.shift(12,debit) && calls==1 && pool==0 && !w.accept(1,42));
    w.age+=.12f;
    assert(w.pose(1).edge>.99f);
    w.age=w.duration;
    assert(w.pose(1).edge==0);
    w.begin(crack,.30f,.567f);
    w.age=.24f;
    assert(!w.shift(12,debit) && !w.blades && w.window()==1 && w.pose(.5f).edge==0);
    w.begin(reap,.41f,1.12f);
    pool=12;
    assert(w.deploy(12,debit));
    w.age=.50f;
    assert(w.shift(12,debit));
    w.age=.75f;
    assert(!w.window() && w.pose(1).edge==0 && calls==3);
    std::cout<<"Mid-swing reversal, ledger, failed debit and smooth return passed\n";
    Fittings parts;
    assert(!parts.material() && !parts.bonus());
    parts.read("atbb_omod_mod_Tanto_Handle_Weighted_Snapfreeze_60");
    assert(!parts.material()); // do not replace chance-based effects
    parts.read("atbb_omod_mod_Tanto_Handle_Weighted_Iceshard_60");
    assert(parts.element()==Element::rime && parts.bonus()==2);
    parts.read("atbb_omod_mod_Tanto_Blade_AlloyedSteel_Stormrend_100");
    assert(parts.element()==Element::arc && parts.bonus()==3);
    parts.read("mod_Arc_Whip_Ember");
    assert(parts.element()==Element::ember && parts.bonus()==6);
    parts.blade=parts.handle=Element::none;
    assert(parts.element()==Element::ember);
    parts={};
    assert(!parts.material());
    w.begin(wave,.38f,.667f);
    w.age=.38f;
    const auto original=w.pose(1);
    w.fittings.read("Arc_Whip_Snare");
    assert(std::abs(w.pose(1).bend)>std::abs(original.bend));
    w.fittings.read("mod_Arc_Whip_Snap");
    assert(std::abs(w.pose(1).bend)<std::abs(original.bend));
    w.age=.59f;
    assert(w.pose(1).extension==0);
    w.fittings.read("Arc_Whip_Crescent");
    assert(w.fittings.multiplier(false,true,1)==1.25f && w.fittings.multiplier(false,false,1)==1);
    assert(w.fittings.multiplier(true,true,1)==1 && w.fittings.multiplier(true,false,2)==1.30f);
    w.begin(reap,.41f,1.12f);
    w.age=.55f;
    const auto wide=w.pose(1);
    w.fittings.read("mod_Arc_Whip_Breaker");
    assert(std::abs(w.pose(1).sweep)<std::abs(wide.sweep));
    assert(w.fittings.multiplier(true,true,2)==1);
    std::cout<<"Whip attachment priority, stock fallback, form-specific reach, sweep and damage passed\n";
}
