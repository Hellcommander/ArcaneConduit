#include "Combat.h"
#include "AetherguardControls.h"
#include "Reactions.h"
#include "Loadout.h"
#include "Combinations.h"
#include "Tactics.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace aetherguard;
namespace fs = std::filesystem;

namespace
{
void Check(bool condition, std::string_view label)
{
    if (!condition) {
        throw std::runtime_error(std::string(label));
    }
}

struct SimHost final : Host
{
    std::vector<std::string> starts;
    std::vector<std::string> ends;
    std::vector<std::string> strikes;
    std::vector<Sequence> pulls;
    std::vector<Sequence> cancels;
    Side lastSide{};
    Sequence lastSequence{};
    Result outcome{Result::hit};
    Result PollStrike(const Strike&) override { return outcome; }
    bool validTarget{true};
    bool allowStrike{true};
    unsigned weaponRequests{};
    Swing lastSwing{};
    std::vector<std::string> events;
    bool acceptWeapon{true};
    SwingTiming timing{};
    bool animating{};
    Gear gear{};
    bool PairedMelee(Side side) const override { return gear.Paired(side); }
    SwingTiming WeaponTiming() const override { return timing; }
    bool WeaponAnimating() const override { return animating; }
    bool RequestMelee(Swing swing) override { ++weaponRequests; lastSwing=swing; return acceptWeapon; }
    bool meterUnavailable{};
    float remaining{100.f}, co2{}, health{100.f};
    ExertionRules rules{2.f,1.f,.1f};
    double oxygen{};
    const Catalog* prices{};
    bool Spend(Action action,Time from,Time to,Time duration) override
    {
        if (meterUnavailable) return false;
        const auto amount=Slice(prices ? 40.f*prices->Cost(action.move) : 48.f,from,to,duration);
        const auto change=ActorExertion(amount,{remaining,co2,100.f,health,100.f},rules);
        if (!change) return false;
        remaining-=change->oxygenUsed;
        co2+=change->co2Added;
        health-=change->healthLost;
        oxygen+=amount;
        return true;
    }
    std::vector<Input> costs;
    Sequence pendingBoot{},bootSequence{};

    bool BeginStrike(Action action, Input input) override
    {
        if (!allowStrike) return false;
        costs.push_back(input);
        pendingBoot=FootInput(input) ? action.sequence : 0;
        return true;
    }

    bool acceptGraph{true};
    bool OnActionStarted(Action action) override
    {
        starts.emplace_back(action.move);
        bootSequence=pendingBoot;
        events.push_back(GraphEvent(action,bootSequence==action.sequence,{},gear.grip,gear.Paired(action.side)));
        lastSide = action.side;
        lastSequence = action.sequence;
        return acceptGraph;
    }
    void OnActionEnded(Action action, Exit reason) override
    {
        ends.emplace_back(action.move);
        events.push_back(GraphEvent(action,bootSequence==action.sequence,reason,gear.grip,gear.Paired(action.side)));
    }
    Result ResolveStrike(const Strike& strike) override
    {
        Check(strike.reach > 0 && strike.damageFactor > 0, "invalid strike sent to host");
        strikes.emplace_back(strike.action.move);
        return outcome;
    }
    bool BeginPlayerPull(const Lunge& pull) override
    {
        Check(pull.stopDistance > 0 && pull.stopDistance < pull.range, "invalid pull envelope");
        pulls.push_back(pull.action.sequence);
        return validTarget;
    }
    void CancelPlayerPull(Sequence sequence) override { cancels.push_back(sequence); }
};

void Tap(Combat& combat, Input input, Time time)
{
    combat.Press(input, time);
    combat.Release(input, time + 1);
}

void MirrorAndGuard(const Catalog& data)
{
    for(int fps:{120,144,240}) {
        SimHost probe;
        Combat sequence(data,probe);
        sequence.Equip("aetherguard:default",Side::right,0);
        Tap(sequence,Input::highPunch,1);
        const auto frame=1+data.moves.at("aetherguard:jab").startup;
        probe.outcome=Result::pending;
        int landed=0;
        for(int i=0;i<fps/8;++i) {
            const Time delta=1000*i/fps;
            if(delta>=38) probe.outcome=Result::hit;
            const auto before=probe.strikes.size();
            sequence.Tick(frame+delta);
            if(delta>=38 && probe.strikes.size()!=before) ++landed;
        }
        Check(landed==1 && !sequence.PendingStrike(),"mesh window missed or repeated contact");
    }
    SimHost host;
    Combat combat(data, host);
    Tap(combat, Input::highPunch, 0);
    Check(host.starts.empty(), "inputs ran while unequipped");
    Check(combat.Equip("aetherguard:default", Side::left, 10), "equip failed");
    combat.Press(Input::highGuard, 11);
    Check(combat.ActiveMove() == "aetherguard:guard-high" && host.lastSide == Side::left, "left high guard");
    Check(combat.GuardCovers(Side::left, Height::high) &&
          !combat.GuardCovers(Side::right, Height::high) &&
          !combat.GuardCovers(Side::left, Height::low), "guard covered the wrong side or height");
    combat.Press(Input::lowGuard, 12);
    Check(combat.ActiveMove() == "aetherguard:guard-low", "left low guard");
    combat.Release(Input::lowGuard, 15);
    Check(combat.ActiveMove() == "aetherguard:guard-high", "held high guard did not resume");
    combat.Equip("aetherguard:default", Side::right, 16);
    Check(combat.GetPhase() == Phase::idle, "side swap retained guard");
    for (const auto [press, id, time] : std::array{
             std::tuple{Input::highPunch, "aetherguard:jab", 30},
             std::tuple{Input::lowPunch, "aetherguard:body", 900},
             std::tuple{Input::highKick, "aetherguard:roundhouse", 1700},
             std::tuple{Input::lowKick, "aetherguard:sweep", 2500}}) {
        Tap(combat, press, time);
        Check(combat.ActiveMove() == id && host.lastSide == Side::right, "right neutral input mapping");
    }
    combat.Interrupt(2520);
    combat.Tick(3100);
    Check(combat.GetPhase() == Phase::idle && host.strikes.empty(), "interrupted actions gained a delayed hit");
}

void ComboAndLunge(const Catalog& data)
{
    for(auto verdict:{Result::hit,Result::blocked,Result::whiff,Result::submitted}) {
        SimHost delayed;
        Combat fight(data,delayed);
        fight.Equip("aetherguard:default",Side::left,0);
        delayed.outcome=Result::submitted;
        Tap(fight,Input::lowPunch,0);
        fight.Tick(120);
        Tap(fight,Input::lowKick,245);
        fight.Tick(300);
        Check(fight.ActiveMove()=="aetherguard:body","unconfirmed hit opened combo");
        delayed.outcome=verdict;
        fight.Tick(315);
        Check((fight.ActiveMove()=="aetherguard:sweep")==(verdict==Result::hit) &&
              delayed.strikes.size()==1,"late hit lost, duplicated or misattributed");
    }
    SimHost host;
    Combat combat(data, host);
    combat.Equip("aetherguard:default", Side::left, 0);
    Tap(combat, Input::highPunch, 0);
    Tap(combat, Input::lowPunch, 70);
    combat.Tick(106);
    Check(combat.ActiveMove() == "aetherguard:body", "buffered jab-body route");
    Tap(combat, Input::lowKick, 200);
    combat.Tick(247);
    Check(combat.ActiveMove() == "aetherguard:sweep", "hit confirmed body-sweep route");
    Tap(combat, Input::chain, 370);
    combat.Tick(444);
    Check(combat.GetPhase() == Phase::pulling && host.pulls.size() == 1, "sweep-chain route");
    const auto chain = host.pulls.back();
    Tap(combat, Input::highPunch, 470);
    Tap(combat, Input::chain, 475);
    combat.LungeFinished(chain + 1, true, 725);
    Check(combat.GetPhase() == Phase::pulling, "incorrect ticket resolved pull");
    combat.LungeFinished(chain, true, 726);
    Check(combat.ActiveMove() == "aetherguard:jab", "arrival did not retain buffered jab");
    combat.Tick(816);
    combat.Tick(822);
    Check(host.strikes == std::vector<std::string>{
        "aetherguard:jab", "aetherguard:body", "aetherguard:sweep", "aetherguard:jab"
    }, "strike resolved more than once or out of order");
    combat.Tick(1080);
    combat.Equip({}, Side::left, 1090);
    combat.Equip("aetherguard:default", Side::left, 1100);
    Tap(combat, Input::chain, 1110);
    Check(host.pulls.size() == 1, "equip change reset chain cooldown");
    Tap(combat, Input::chain, 2690);
    combat.Press(Input::lowGuard, 2700);
    combat.LungeFinished(host.pulls.back(), true, 2830);
    Check(combat.ActiveMove() == "aetherguard:guard-low", "guard arrival did not engage");
    Check(combat.GuardCovers(Side::left, Height::low), "arrival guard did not cover its lane");
    combat.Release(Input::lowGuard, 2860);
    Check(combat.GetPhase() == Phase::idle, "guard release after arrival");
}

void MixedChain(const Catalog& data)
{
    Check(PullSeconds(100,.016f,true)==0 && PullSeconds(134,.033f,true)==0 &&
          std::abs(PullSeconds(140,.016f,true)-.006f)<.0001f &&
          PullSeconds(170,.016f,true)==.016f && PullSeconds(0,.016f,false)==.016f,"cast travel timing");
    for (const auto side : {Side::left,Side::right}) {
        const bool right=side==Side::right;
        const std::string prefix=right ? "Aetherguard_Chain_R_" : "Aetherguard_Chain_L_";
        Gear pair;
        pair.primary=true;
        pair.fists[right]=WeaponStats{};
        pair.leftPrimary=right;
        pair.grip=Grip::sword;
        Check(pair.LeadIndex()==int(right) && pair.Paired(side) && pair.Source(side,Input::chain),
              "opposite hand melee pairing");
        auto invalid=pair;
        invalid.leftPrimary=!right;
        Check(!invalid.Paired(side) && invalid.LeadIndex()<0 && !invalid.Source(side,Input::chain),"same hand collision");
        invalid=pair;
        invalid.grip=Grip::longWeapon;
        Check(!invalid.Paired(side) && !invalid.Source(side,Input::chain),"two-handed chain");
        invalid=pair;
        invalid.ranged=true;
        Check(!invalid.Paired(side) && !invalid.Source(side,Input::chain),"ranged chain");

        for (const auto& [id,route] : data.routes) {
            if (route.when!=Condition::arrival) continue;
            SimHost host;
            host.gear=pair;
            Combat fight(data,host);
            fight.Equip(route.style,side,0);
            Tap(fight,Input::chain,0);
            const auto ticket=host.lastSequence;
            fight.Press(route.input,40);
            fight.LungeFinished(ticket,true,500);
            const auto& dest=data.moves.at(route.to);
            const auto expected=dest.kind==Kind::strike ? prefix+dest.cue :
                std::string(right ? "Aetherguard_Free_R_" : "Aetherguard_Free_L_")+dest.cue;
            Check(host.events==std::vector<std::string>{prefix+"chain_lunge",prefix+"chain_lunge_End",expected}
                  && fight.ActiveMove()==route.to && host.strikes.empty(),id+" wrong arrival layer");
            if (dest.kind==Kind::strike) {
                fight.Tick(500+dest.startup);
                Check(host.strikes.size()==1 && host.weaponRequests==0,id+" arrival hit count");
                Check(fight.LinkedStrike(),id+" has no landing return");
                if (auto custom=data.landingReturns.find(id); custom!=data.landingReturns.end()) {
                    const auto& link=custom->second;
                    Check(!fight.MeleePressed(500+link.returnOpen-1) &&
                          fight.MeleePressed(500+link.returnOpen) && host.events.back()=="Aetherguard_ToMelee" &&
                          !host.weaponRequests,id+" invalid custom weapon return");
                    continue;
                } else {
                    const auto it=std::find_if(data.meleeLinks.begin(),data.meleeLinks.end(),[&](auto& item){
                        const auto& link=item.second;
                        return link.style==route.style && link.input==route.input && link.move==route.to;
                    });
                    Check(it!=data.meleeLinks.end() && fight.MeleePressed(500+it->second.returnOpen) &&
                          host.events.back()=="Aetherguard_ToMelee" && !host.weaponRequests,id+" missing weapon return");
                    continue;
                }
            }
            fight.Interrupt(900);
            Check(host.events.back()=="Aetherguard_Interrupt",id+" chain interruption");
        }

        SimHost host;
        host.gear=pair;
        Combat fight(data,host);
        fight.Equip("aetherguard:default",side,0);
        fight.MeleeContact(0);
        Tap(fight,Input::highPunch,5);
        Tap(fight,Input::chain,136);
        const auto ticket=host.lastSequence;
        Tap(fight,Input::highPunch,175);
        fight.LungeFinished(ticket,true,436);
        Tap(fight,Input::lowPunch,556);
        Tap(fight,Input::highKick,716);
        Check(fight.MeleePressed(1011) && host.strikes.size()==4 && !host.weaponRequests &&
              host.events[2]==prefix+"chain_lunge" && host.events[4]==prefix+"jab_high" &&
              host.events.back()=="Aetherguard_ToMelee","weapon to chain to multi-hit return");
        fight.Interrupt(1100);
        Tap(fight,Input::chain,2500);
        Tap(fight,Input::highKick,2550);
        fight.Press(Input::lowGuard,2580);
        fight.LungeFinished(host.lastSequence,true,2800);
        Check(fight.Guarding(Height::low),"late guard did not replace queued kick");
        fight.Interrupt(2801);
        Tap(fight,Input::chain,4800);
        Tap(fight,Input::lowKick,4900);
        fight.LungeFinished(host.lastSequence,false,5070);
        fight.Tick(5350);
        Check(host.strikes.size()==4 && fight.GetPhase()==Phase::idle &&
              host.events.back()==prefix+"chain_lunge_End","failed pull leaked strike");
        host.outcome=Result::blocked;
        Tap(fight,Input::chain,7200);
        Tap(fight,Input::highKick,7240);
        fight.LungeFinished(host.lastSequence,true,7500);
        Check(!fight.MeleePressed(7800),"blocked landing gave weapon return");
        fight.Interrupt(7801);
        Tap(fight,Input::chain,9600);
        const auto stale=host.lastSequence;
        Tap(fight,Input::highPunch,9640);
        fight.Equip({},side,9700);
        fight.LungeFinished(stale,true,9900);
        Check(host.events.back()=="Aetherguard_Interrupt" && host.cancels.back()==stale &&
              fight.GetPhase()==Phase::idle && host.strikes.size()==5,"swapped weapon retained pull");
    }
}

void ConfirmAndAbort(const Catalog& data)
{
    SimHost host;
    Combat combat(data, host);
    combat.Equip("aetherguard:default", Side::right, 0);
    host.outcome = Result::blocked;
    Tap(combat, Input::lowPunch, 0);
    Tap(combat, Input::lowKick, 90);
    combat.Tick(170);
    Check(combat.ActiveMove() == "aetherguard:body", "blocked punch canceled through hit-only route");
    combat.Tick(405);
    Check(combat.GetPhase() == Phase::idle, "expired input carried across recovery");
    host.outcome = Result::whiff;
    Tap(combat, Input::lowKick, 410);
    Tap(combat, Input::chain, 600);
    combat.Tick(625);
    Check(host.pulls.empty(), "whiff canceled through hit-only route");
    combat.Tick(955);
    host.validTarget = false;
    Tap(combat, Input::chain, 960);
    Check(combat.GetPhase() == Phase::idle && host.pulls.size() == 1, "declined target changed move");
    const auto rejected = host.pulls.back();
    host.validTarget = true;
    Tap(combat, Input::chain, 975);
    const auto accepted = host.pulls.back();
    Check(accepted != rejected && combat.GetPhase() == Phase::pulling, "lunge token reused after decline");
    Tap(combat, Input::highKick, 1000);
    combat.LungeFinished(rejected, true, 1010);
    combat.Tick(1830);
    Check(combat.GetPhase() == Phase::idle && host.cancels == std::vector<Sequence>{accepted}, "pull timeout");
    combat.LungeFinished(accepted, true, 1840);
    Check(combat.GetPhase() == Phase::idle, "timed-out pull started arrival attack");
    Tap(combat, Input::chain, 3200);
    const auto equipped = host.pulls.back();
    combat.Equip({}, Side::right, 3220);
    Check(host.cancels.back() == equipped, "unequip did not cancel pull");
}

Combination ExampleGear(const std::optional<Combination>& request) {
    auto c=request.value_or(Combination{});
    if(c.left=="*") c.left="empty";
    if(c.right=="*") c.right="empty";
    if(c.feet=="*") c.feet="none";
    if(c.feet=="any") c.feet="both";
    if(c.overlay=="*") c.overlay="no";
    return c;
}

void TechniqueChecks(const Catalog& data)
{
    SimHost host;
    Combat fight(data,host);
    const Combination paired{"fist","sword","none","no"};
    const Combination other{"fist","knife","none","no"};
    fight.Equip("ag_gate:iron_gate",Side::left,0,paired);
    fight.MeleePressed(1);
    Tap(fight,Input::highPunch,90);
    fight.MeleeContact(180);
    Check(fight.ActiveMove()=="ag_gate:forearm-turn" && fight.LinkedStrike(),"paired sword entry");
    fight.Equip("ag_gate:iron_gate",Side::left,200,other);
    Check(fight.GetPhase()==Phase::idle && !fight.CanMeleeReturn(),"same style gear change retained action");
    fight.MeleePressed(210);
    fight.MeleeContact(390);
    Check(fight.StrikeOption(Input::highPunch)->id=="ag_gate:long-punch","wrong weapon inherited sword entry");
    fight.Equip("ag_gate:iron_gate",Side::left,400,paired);
    fight.MeleePressed(410);
    Tap(fight,Input::highPunch,470);
    fight.Equip("ag_gate:iron_gate",Side::left,490,other);
    fight.MeleeContact(510);
    Check(fight.GetPhase()==Phase::idle,"pending paired input survived equipment change");
    for (auto boots : {"none","right"}) {
        SimHost guns;
        Combat test(data,guns);
        test.Equip("ag_tkd:taekwondo",Side::right,0,{"empty","ranged",boots,"no"});
        Tap(test,Input::lowKick,0);
        test.Tick(310);
        auto* option=test.StrikeOption(Input::lowKick);
        Check((option && option->id=="ag_tkd:mireo-chagi")== (std::string_view(boots)=="right"),
              "NPC option ignored foot requirement");
    }
    std::cout<<"Equipment-gated routes, delayed entry, swap cancellation and NPC options passed.\n";
}

void CombinationChecks(const Catalog& data,const fs::path& dir)
{
    Combinations db;
    db.load(dir,data,[](auto path,unsigned n){
        throw std::runtime_error(path.string()+" invalid combination row "+std::to_string(n));
    });
    Gear g;
    g.primary=true;
    g.grip=Grip::sword;
    g.fists[0]=WeaponStats{};
    auto pair=Describe(g);
    auto expect=[&](Combination c,std::string_view id){
        auto* r=db.match(c);
        Check(r && r->style==id,"wrong combination style");
    };
    expect(pair,"ag_gate:iron_gate");
    g.leftPrimary=true;
    std::swap(g.fists[0],g.fists[1]);
    expect(Describe(g),"ag_gate:iron_gate");
    g.grip=Grip::knife;
    expect(Describe(g),"ag_wing:centerline");
    g={};
    g.primary=true;
    g.grip=Grip::sword;
    Check(!db.match(Describe(g)),"ordinary sword inherited a paired moveset");
    g.feet[0]=WeaponStats{};
    auto boots=Describe(g);
    expect(boots,"ag_turn:turning_gate");
    g.ranged=true;
    expect(Describe(g),"ag_tkd:taekwondo");
    g.ranged=false;
    expect(Describe(g,"rope"),"ag_tai:yang");
    expect(Describe(g,"chain"),"ag_turn:turning_gate");
    expect(Describe(g,"whip"),"ag_tkd:taekwondo");
    expect(Describe(g,"flail"),"ag_gate:iron_gate");
    expect(Describe(g,"nunchaku"),"ag_jow:jow_ga");
    Check(Describe(g,"sword","shield").left=="shield","offhand ignored");
    expect(Describe(g,"sword","shield"),"ag_gate:iron_gate");
    expect(Describe(g,"knife","knife"),"ag_hap:hapkido");
    const auto a=pair.key("sword"), b=boots.key("sword");
    Check(a!=b && a!=pair.key("other"),"combination key collision");
    std::map<std::string,std::string> saved{{"sword","native"},{a,"ag_tai:yang"}};
    Check(SelectedStyle(saved,"player",a,"sword","auto")=="ag_tai:yang" &&
          SelectedStyle(saved,"player",b,"sword","auto")=="native" &&
          SelectedStyle(saved,"npc",a,"sword","auto")=="auto","actor or legacy selection leaked");
    saved[b]="@auto";
    Check(SelectedStyle(saved,"player",b,"sword","ag_turn:turning_gate")=="ag_turn:turning_gate","reset lost");
    Check(!db.add("x|*|*|none|*|ag_gate:iron_gate",data) &&
          !db.add("1|*|unknown|*|*|ag_gate:iron_gate",data) &&
          !db.add("1|*|*|*|*|bad:style",data),"invalid combination");
    Check(db.add("0|empty|sword|left|*|ag_mma:standup",data),"specific rule");
    expect(boots,"ag_mma:standup");
    Check(db.add("0|empty|sword|left|*|ag_gate:iron_gate",data) && !db.match(boots),"ambiguous pairing");
    Check(db.add("1|*|sword|*|*|ag_tai:yang",data),"priority rule");
    expect(boots,"ag_tai:yang");
    std::cout<<"Combination matching, conflicts, actor and legacy style choices passed.\n";
}

void MappedControls(const Catalog& data)
{
    SimHost host;
    Combat combat(data, host);
    Controls controls;
    combat.Equip("ag_gate:iron_gate", Side::left, 0);
    controls.Update(combat, {.guard = true}, 5);
    Check(combat.GuardCovers(Side::left, Height::high), "guard input");
    controls.Update(combat, {.guard = true, .low = true}, 10);
    Check(combat.GuardCovers(Side::left, Height::low), "held guard did not change height");
    Check(CoversImpact(Side::left, Height::low, -.3f, .1f, .8f) &&
          !CoversImpact(Side::right, Height::low, -.3f, .1f, .8f) &&
          !CoversImpact(Side::left, Height::high, -.3f, .1f, .8f) &&
          !CoversImpact(Side::left, Height::low, -.3f, -.6f, .8f) &&
          !CoversImpact(Side::left, Height::low, -2.f, .1f, .8f), "guard impact lanes");
    Check(combat.ConfirmGuard(host.lastSequence, Side::left, Height::low, 20), "mapped block");
    controls.Update(combat, {.attack = true, .guard = true, .kick = true, .low = true}, 40);
    Check(combat.ActiveMove() == "ag_gate:outer-reap", "mapped low counter");
    controls.Update(combat, {}, 50);
    controls.Update(combat, {.chain = true}, 250);
    Check(combat.GetPhase() == Phase::pulling, "counter chain cancel");
    controls.Update(combat, {.attack = true, .low = true}, 270);
    combat.LungeFinished(host.lastSequence, true, 550);
    Check(combat.ActiveMove() == "ag_gate:short-punch", "mapped low punch arrival");
    controls.Update(combat, {}, 1000);
    Check(combat.GetPhase() == Phase::idle, "released guard resumed");
    controls.Update(combat, {.attack = true, .chain = true, .kick = true}, 2600);
    Check(combat.GetPhase() == Phase::pulling, "simultaneous input lost lunge");
    combat.LungeFinished(host.lastSequence, true, 2800);
    Check(combat.ActiveMove() == "ag_gate:knee", "simultaneous input lost kick");
    controls.Update(combat, {}, 3400);
    controls.Update(combat, {.attack = true}, 3405);
    Check(combat.ActiveMove() == "ag_gate:long-punch", "mapped high punch");
}

void CounterWindows(const Catalog& data)
{
    SimHost host;
    Combat combat(data, host);
    Check(combat.Equip("ag_gate:iron_gate", Side::left, 0), "missing Iron Gate");
    combat.Press(Input::highGuard, 5);
    const auto guard = host.lastSequence;
    Check(!combat.ConfirmGuard(guard, Side::right, Height::high, 10), "off-side counter");
    Check(!combat.ConfirmGuard(guard, Side::left, Height::low, 15), "wrong-height counter");
    Tap(combat, Input::highPunch, 20);
    Check(combat.ActiveMove() == "ag_gate:long-punch", "unearned counter");
    combat.Tick(500);
    Check(!combat.ConfirmGuard(guard, Side::left, Height::high, 510), "stale guard ticket");
    Check(combat.ConfirmGuard(host.lastSequence, Side::left, Height::high, 900), "held guard contact");
    Tap(combat, Input::highPunch, 1210);
    Check(combat.ActiveMove() == "ag_gate:forearm-turn", "counter at closing boundary");
    combat.Tick(1600);
    Tap(combat, Input::highPunch, 1605);
    Check(combat.ActiveMove() == "ag_gate:long-punch", "contact reused after guard resumed");
    combat.Tick(2100);
    Check(combat.ConfirmGuard(host.lastSequence, Side::left, Height::high, 2110), "fresh contact");
    Tap(combat, Input::highPunch, 2421);
    Check(combat.ActiveMove() == "ag_gate:long-punch", "expired counter");
    combat.Tick(3000);
    combat.ConfirmGuard(host.lastSequence, Side::left, Height::high, 3010);
    combat.Press(Input::lowGuard, 3020);
    Tap(combat, Input::lowKick, 3030);
    Check(combat.ActiveMove() == "ag_gate:foot-sweep", "guard switch retained counter");
}

void ThaiBranch(const Catalog& data)
{
    for (const auto [outcome, expected] : std::array{
             std::pair{Result::hit, "ag_thai:knee"},
             std::pair{Result::blocked, "ag_thai:teep"},
             std::pair{Result::whiff, "ag_thai:inside-kick"}}) {
        SimHost host;
        Combat combat(data, host);
        combat.Equip("ag_thai:muay_thai", Side::right, 0);
        host.outcome = outcome;
        Tap(combat, Input::lowKick, 0);
        Tap(combat, Input::highKick, 100);
        combat.Tick(225);
        Check(combat.ActiveMove() == expected, "inside kick ignored contact result");
    }
}

void EquipmentChecks(const Catalog& data)
{
    Check(ResolveGrip(1)==Grip::sword && ResolveGrip(2)==Grip::knife &&
          ResolveGrip(3)==Grip::impact && ResolveGrip(4)==Grip::impact &&
          ResolveGrip(5)==Grip::longWeapon && ResolveGrip(6)==Grip::longWeapon &&
          ResolveGrip(8)==Grip::longWeapon && ResolveGrip(0)==Grip::generic &&
          ResolveGrip(2,Grip::longWeapon)==Grip::longWeapon,"weapon family or override");
    Gear gear;
    gear.primary=true;
    gear.fists[0]=WeaponStats{21,14,1};
    gear.feet[0]=WeaponStats{32,23,1.15f};
    Check(gear.Source(Side::left,Input::highPunch)->damage==21,"left fist stats");
    Check(gear.Source(Side::left,Input::lowKick)->damage==32,"foot modifier leaked");
    Check(!gear.Source(Side::right,Input::highPunch),"phantom right fist");
    gear.grip=Grip::longWeapon;
    Check(gear.LeadIndex()==2 && gear.WeaponGuard() && !gear.Source(Side::left,Input::highPunch) &&
          gear.Source(Side::left,Input::lowKick),"two-handed weapon did not preserve grip");
    gear.grip=Grip::generic;
    gear.ranged=true;
    Check(!gear.Source(Side::left,Input::highPunch) && gear.Source(Side::left,Input::highKick),
          "gun did not reserve hands");
    Check(Price(*gear.feet[0],1,1)->oxygen==23,"unexpected quote");
    Check(!Price(*gear.feet[0],1,-1),"negative cost");
    auto paid=Price(*gear.feet[0],1.5f,.5f);
    Check(paid && paid->damage==48 && paid->oxygen==11.5f,"dynamic actor value scaling");
    Check(data.Cost("ag_tkd:yeop-chagi")>data.Cost("ag_tkd:ap-chagi") &&
          data.Cost("aetherguard:chain")==1.5f && data.Cost("addon:other")==1,"cost selection");
    Check(ChoiceKey("player","knife")!=ChoiceKey("npc","knife") &&
          ChoiceKey("npc","axe")!=ChoiceKey("npc","knife"),"selection collision");
    std::string current="native";
    std::set<std::string> seen;
    for (size_t i=0;i<data.styles.size();++i) {
        current=NextStyle(data,current);
        Check(data.styles.contains(current) && seen.insert(current).second,"skipped style");
    }
    Check(NextStyle(data,current)=="native","missing native fallback");
    SimHost host;
    Combat combat(data,host);
    combat.Equip("ag_tkd:taekwondo",Side::left,0);
    host.allowStrike=false;
    Tap(combat,Input::lowKick,0);
    Check(host.starts.empty(),"declined strike played");
    host.allowStrike=true;
    Tap(combat,Input::lowKick,50);
    Tap(combat,Input::highKick,210);
    Check(host.costs.size()==1,"charged buffer");
    combat.Tick(305);
    combat.Tick(306);
    Check(combat.ActiveMove()=="ag_tkd:dollyeo-chagi" &&
          host.costs==std::vector<Input>{Input::lowKick,Input::highKick},"kick sequence charge");
    Check(data.loadouts.at("ag_slots:foot-l").slot==Slot::foot,"foot record lost");
}

void RejectedGraph(const Catalog& data)
{
    SimHost host;
    host.acceptGraph=false;
    Combat fight(data,host);
    fight.Equip("aetherguard:default",Side::left,0);
    fight.MeleeContact(10);
    Tap(fight,Input::highKick,12);
    fight.Tick(350);
    Check(!fight.LinkedStrike() && fight.GetPhase()==Phase::idle && host.strikes.empty() &&
          host.oxygen==0 && host.ends.empty(),"missing graph produced invisible strike or cost");
    fight.Press(Input::highGuard,400);
    fight.Tick(410);
    Check(host.starts.size()==2 && !fight.Guarding(Height::high),"rejected block stuck or retried");
    fight.Release(Input::highGuard,420);
    Tap(fight,Input::chain,500);
    Check(host.pulls==host.cancels && host.pulls.size()==1 && fight.GetPhase()==Phase::idle,
          "rejected lunge left travel active");
    host.acceptGraph=true;
    Tap(fight,Input::chain,510);
    Check(fight.GetPhase()==Phase::pulling,"missing graph consumed chain cooldown");
    fight.Interrupt(520);
}

void MixedMelee(const Catalog& data)
{
    WeaponContact hit{1,2,3};
    Check(hit.Matches(1,3,0,false) && hit.Matches(1,3,2,false) &&
          !hit.Matches(1,3,2,true) && !hit.Matches(2,3,0,false) &&
          !hit.Matches(1,4,0,false) && !hit.Matches(1,3,4,false),"weapon contact ownership");
    Check(data.meleeLinks.size()>=44,"missing mixed weapon links");
    for (const auto& [id,link] : data.meleeLinks) {
        for (const auto side : {Side::left,Side::right}) {
            for (const auto t : {link.returnOpen-1,link.returnOpen,link.returnClose,link.returnClose+1}) {
                SimHost host;
                host.prices=&data;
                Combat fight(data,host);
                fight.Equip(link.style,side,0,ExampleGear(link.requiresGear));
                fight.MeleePressed(0);
                fight.MeleeContact(190);
                const auto start=190+link.afterHit;
                Tap(fight,link.input,start);
                Check(fight.LinkedStrike() && fight.ActiveMove()==link.move,id+" missed entry");
                std::string tag=FootInput(link.input) ? "Aetherguard_Boot_" : "Aetherguard_";
                tag+=side==Side::left ? "L_" : "R_";
                tag+=data.moves.at(link.move).cue;
                Check(host.events==std::vector<std::string>{tag+"_FromMelee"},id+" wrong melee entry event");
                const Action linkedAction{1,link.move,data.moves.at(link.move).cue,side,true};
                for (auto grip : {Grip::knife,Grip::sword,Grip::impact,Grip::longWeapon}) {
                    if (grip==Grip::longWeapon && !FootInput(link.input)) continue;
                    const auto actual=GraphEvent(linkedAction,FootInput(link.input),{},grip);
                    Check(actual==tag+"_FromMelee"+std::string(gripTags[static_cast<int>(grip)]) &&
                          GraphEvent(linkedAction,FootInput(link.input),Exit::complete,grip)==tag+"_End" &&
                          GraphEvent(linkedAction,FootInput(link.input),Exit::toMelee,grip)=="Aetherguard_ToMelee",
                          id+" incorrect weapon-specific entry or release");
                }
                const bool linked=fight.MeleePressed(start+t);
                Check(linked==(t>=link.returnOpen && t<=link.returnClose),id+" return boundary");
                if (!linked) continue;
                Check(host.events.back()=="Aetherguard_ToMelee",id+" wrong return event");
                fight.Tick(start+t+1);
                const double cost=40.*data.Cost(link.move)*t/data.moves.at(link.move).duration;
                Check(host.weaponRequests==0 && host.starts.size()==1 && host.ends.size()==1 &&
                      host.strikes.size()==1 && host.costs.size()==1 && std::abs(host.oxygen-cost)<.0001,
                      id+" replayed sword or double billed");
                fight.MeleeContact(start+t+110);
                Tap(fight,link.input,start+t+150);
                Check(fight.LinkedStrike() && host.starts.size()==2,id+" second swing cannot link");
            }
        }
    }
    for (auto verdict : {Result::whiff,Result::blocked,Result::hit}) {
        SimHost delayed;
        delayed.outcome=Result::submitted;
        Combat fight(data,delayed);
        fight.Equip("ag_tkd:taekwondo",Side::right,0);
        fight.MeleePressed(0);
        Tap(fight,Input::highKick,90);
        fight.MeleeContact(280);
        Check(!fight.MeleePressed(660),"unconfirmed kick returned to weapon");
        delayed.outcome=verdict;
        fight.Tick(690);
        Check(fight.WaitingForMelee()==(verdict==Result::hit) && delayed.strikes.size()==1 &&
              delayed.weaponRequests==0,"delayed kick replayed or lost weapon return");
    }
    for (auto result : {Result::whiff,Result::blocked,Result::hit}) {
        SimHost host;
        host.outcome=result;
        Combat fight(data,host);
        fight.Equip("ag_tkd:taekwondo",Side::right,0);
        fight.MeleePressed(0);
        Tap(fight,Input::highKick,90);
        Check(host.starts.empty(),"attack press fabricated contact");
        fight.MeleeContact(280);
        Check(fight.ActiveMove()=="ag_tkd:yeop-chagi","buffered slash to side kick");
        Check(fight.MeleePressed(660)==(result==Result::hit),"miss or block opened sword return");
        fight.Interrupt(700);
        Check(!fight.WaitingForMelee() && !fight.LinkedStrike(),"stale link on interrupt");
    }
    SimHost host;
    Combat fight(data,host);
    fight.Equip("ag_tkd:taekwondo",Side::left,0);
    fight.MeleePressed(0);
    Tap(fight,Input::highKick,100);
    fight.MeleeContact(291);
    Check(host.starts.empty(),"stale pre-contact press");
    Tap(fight,Input::highKick,712);
    Check(!fight.LinkedStrike() && fight.ActiveMove()=="ag_tkd:dollyeo-chagi","expired hit replaced neutral kick");
    fight.Interrupt(730);
    fight.MeleeContact(900);
    Tap(fight,Input::highKick,905);
    fight.Press(Input::lowGuard,1000);
    Check(host.events.size()>=2 && host.events[host.events.size()-2]=="Aetherguard_GuardCancel",
          "cancel did not release attack graph before guard");
    Check(fight.Guarding(Height::low) && !fight.LinkedStrike() && !fight.MeleePressed(1300),
          "guard leaked a return");
    fight.Interrupt(1350);
    Check(host.events.back()=="Aetherguard_Interrupt","guard graph left active on interruption");
    fight.MeleePressed(1400);
    Tap(fight,Input::lowKick,1900);
    fight.Tick(2001);
    Check(!fight.WaitingForMelee() && fight.GetPhase()==Phase::idle,"weapon whiff played a buffered attack");
    host.acceptWeapon=false;
    fight.MeleeContact(2100);
    Tap(fight,Input::highKick,2110);
    fight.Tick(2500);
    Check(!fight.TryNpcMelee() && !fight.TryNpcMelee() && host.weaponRequests==1 &&
          fight.GetPhase()==Phase::action,"rejected swing repeated or erased kick");
    auto legacy=data;
    legacy.meleeLinks.clear();
    Combat plain(legacy,host);
    plain.Equip("ag_tkd:taekwondo",Side::left,0);
    plain.MeleePressed(0);
    Tap(plain,Input::highKick,100);
    Check(plain.ActiveMove()=="ag_tkd:dollyeo-chagi" && !plain.LinkedStrike(),"legacy style swallowed kick");
}

void ModdedSwing(const Catalog& data)
{
    const auto test=[](const Catalog& db,SwingTiming timing,bool animating,Time press,Time hit,bool expected) {
        SimHost host;
        host.timing=timing;
        host.animating=animating;
        Combat fight(db,host);
        fight.Equip("ag_tkd:taekwondo",Side::right,0);
        fight.MeleePressed(0);
        Tap(fight,Input::highKick,press);
        Check(host.starts.empty() && !fight.HasMeleeOpening(),"graph flag fabricated an attack");
        fight.MeleeContact(hit);
        Check(fight.LinkedStrike()==expected && host.starts.size()==(expected ? 1u : 0u),
              "wrong pre-hit window for replacement swing");
    };
    test(data,{},true,1610,1800,true);
    test(data,{},true,1611,1801,false);
    test(data,{},false,520,601,false);
    test(data,{120,45},true,75,120,true);
    test(data,{120,45},true,74,120,false);
    test(data,{2500,300},false,2200,2500,true);
    test(data,{2500,300},true,2201,2501,false);

    SimHost host;
    Combat fight(data,host);
    fight.Equip("aetherguard:default",Side::left,0);
    fight.MeleeContact(1);
    Tap(fight,Input::highPunch,10);
    Tap(fight,Input::lowPunch,122);
    Check(fight.LinkedStrike() && fight.ActiveMove()=="aetherguard:body","jab lost weapon link");
    Tap(fight,Input::highKick,275);
    Check(fight.LinkedStrike() && fight.ActiveMove()=="aetherguard:roundhouse","kick lost weapon link");
    Check(!fight.MeleePressed(569) && fight.MeleePressed(570) && host.strikes.size()==3 &&
          host.weaponRequests==0 && host.events.back()=="Aetherguard_ToMelee","multi-hit return timing");
    fight.Interrupt(580);
    fight.MeleeContact(600);
    host.outcome=Result::blocked;
    Tap(fight,Input::highPunch,610);
    Tap(fight,Input::lowPunch,725);
    Check(!fight.LinkedStrike() && fight.ActiveMove()=="aetherguard:body","blocked jab carried weapon return");
    fight.Interrupt(800);
    host.outcome=Result::hit;
    fight.Equip("ag_tkd:taekwondo",Side::left,810);
    fight.MeleeContact(815);
    Tap(fight,Input::lowPunch,820);
    Tap(fight,Input::lowKick,1050);
    Check(!fight.LinkedStrike() && fight.ActiveMove()=="ag_tkd:ap-chagi","link changed authored destination");
    const Action arm{1,"aetherguard:jab","jab_high",Side::left,false};
    Check(GraphEvent(arm,false,{},Grip::knife,true)=="Aetherguard_Free_L_jab_high" &&
          GraphEvent(arm,false,Exit::complete,Grip::knife,true)=="Aetherguard_Free_L_jab_high_End" &&
          GraphEvent(arm,false,Exit::guardCancel,Grip::knife,true)=="Aetherguard_GuardCancel",
          "free arm switch or release");
}

void TacticalChoices(const Catalog& data)
{
    struct Fighter {
        const Catalog& db;
        SimHost host;
        Combat fight{db,host};
        Tactics ai;
        Gear gear;
        Side side{Side::right};
        LimbCondition limbs;
        bool basic{};
        float distance{1.5f};
        float footMult{1};
        bool ready{true};
        std::optional<WeaponStats> blade;
        Fighter(const Catalog& catalog, std::string_view style="aetherguard:default") : db(catalog)
        {
            gear.fists[1]=WeaponStats{};
            host.prices=&db;
            fight.Equip(style,side,0);
        }
        void Think(Time now,std::optional<Height> threat={})
        {
            fight.Tick(now);
            const auto lead=gear.LeadIndex();
            if (lead<0 && !basic) return;
            ai.Decide(fight,now,{{host.remaining,host.co2,100,host.health,100},host.rules,
                distance,40*db.Cost(fight.ActiveMove()),basic || lead>=2,gear.WeaponGuard(),ready,threat,blade,gear,limbs,basic},
                [&](Side candidate,const Move& move,Input input)->std::optional<WeaponStats> {
                    if (basic) return WeaponStats{8,18,1};
                    auto weapon=gear.Source(candidate,input);
                    if (!weapon) return {};
                    return Price(*weapon,1,(FootInput(input) ? footMult : 1)*db.Cost(move.id));
                });
        }
    };
    Fighter fresh(data),low(data),empty(data),strained(data),upgraded(data);
    Check(LimbCondition::fraction(20,80)==.25f && LimbCondition::fraction(0,0)==1,
          "injury normalization");
    Fighter hurt(data);
    hurt.gear.fists[0]=WeaponStats{};
    hurt.distance=.75f;
    hurt.limbs.arms[1]=0;
    hurt.Think(0);
    Check(hurt.host.lastSide==Side::left && !FootInput(hurt.host.costs.at(0)),
          "injured arm used or crowded high kick");
    Fighter badLeg(data);
    badLeg.limbs.legs[0]=.1f;
    badLeg.Think(0);
    Check(!FootInput(badLeg.host.costs.at(0)),"kicked off crippled support leg");
    Fighter noGrip(data);
    noGrip.gear={};
    noGrip.gear.primary=true;
    noGrip.gear.grip=Grip::longWeapon;
    noGrip.gear.feet[0]=WeaponStats{};
    noGrip.limbs.arms[0]=0;
    noGrip.blade=WeaponStats{26,15,2};
    noGrip.Think(0);
    Check(noGrip.host.weaponRequests==0 && noGrip.host.lastSide==Side::left &&
          FootInput(noGrip.host.costs.at(0)),"broken second grip used two-handed weapon");
    Fighter soldier(data);
    soldier.gear={};
    soldier.gear.primary=soldier.gear.ranged=true;
    soldier.basic=true;
    soldier.Think(0);
    Check(soldier.host.starts.empty(),"basic kick beyond tactical range");
    soldier.distance=1;
    soldier.Think(150);
    soldier.Think(330);
    soldier.Think(700);
    soldier.Think(1500);
    Check(soldier.host.costs==std::vector<Input>{Input::lowKick} &&
          soldier.host.weaponRequests==0,"basic kick chained, repeated early or used rifle");
    soldier.host.co2=93;
    soldier.Think(3200);
    Check(soldier.host.starts.size()==1,"exhausted basic fighter attacked or guarded with rifle");
    Check(KickScale(7,Footwear::guard)==1 && KickScale(7,Footwear::suit)<1 &&
          KickScale(7,Footwear::suit)>KickScale(7,Footwear::shoe) &&
          KickScale(7,Footwear::shoe)>KickScale(7,Footwear::bare) &&
          KickScale(3.5f,Footwear::guard)==.25f && KickScale(0,Footwear::guard)==0 &&
          KickScale(15,Footwear::guard)<=1.6f,"kick transfer or energy curve");
    for (bool exhausted : {false,true}) {
        Fighter sword(data,"ag_gate:iron_gate");
        sword.gear={};
        sword.gear.primary=sword.gear.overlay=true;
        sword.blade=WeaponStats{22,22,2};
        sword.Think(0);
        Check(sword.host.weaponRequests==1 && sword.host.lastSwing==Swing::opener &&
              sword.host.starts.empty(),"NPC failed weapon opener");
        sword.fight.MeleeContact(200);
        sword.Think(200);
        Check(sword.fight.LinkedStrike() && FootInput(sword.host.costs.at(0)),"NPC did not link weapon to boot");
        if (exhausted) {
            sword.host.remaining=0;
            sword.host.co2=85;
        }
        for (int t=240;t<=610;t+=40) sword.Think(t);
        Check(sword.host.weaponRequests==(exhausted ? 1u : 2u),"NPC sword return ignored exhaustion or repeated");
        if (!exhausted) Check(sword.host.lastSwing==Swing::followUp,"NPC replayed opener on return");
    }
    low.host.remaining=19;
    empty.host.remaining=0;
    strained.host.co2=82;
    upgraded.footMult=4;
    for (auto* f : {&fresh,&low,&empty,&strained,&upgraded}) f->Think(0);
    Check(fresh.fight.ActiveMove()=="aetherguard:roundhouse","fresh opener");
    Check(low.fight.ActiveMove()=="aetherguard:jab" && empty.fight.ActiveMove()=="aetherguard:jab",
          "low O2 should favor a cheap strike without a reserve gate");
    Check(strained.fight.Guarding(Height::high),"high CO2 failed to cause guard");
    Check(upgraded.fight.ActiveMove()!="aetherguard:roundhouse","ignored foot cost modifier");
    low.Think(155);
    Check(low.host.starts.size()==1,"tired fighter extended a combo");
    strained.host.co2=55;
    strained.Think(400,Height::low);
    Check(strained.fight.Guarding(Height::low),"lost low guard during recovery");
    strained.host.co2=20;
    strained.Think(900);
    Check(strained.fight.GetPhase()==Phase::action,"actor never resumed after recovery");

    Fighter noKit(data);
    noKit.gear={};
    noKit.gear.primary=true;
    noKit.Think(0);
    Check(noKit.gear.LeadIndex()<0 && noKit.host.starts.empty(),"primary alone enabled combat");
    noKit.gear.feet[0]=WeaponStats{};
    Check(noKit.gear.LeadIndex()==2 && noKit.gear.WeaponGuard(),"left core alone failed");
    noKit.gear.feet[0].reset();
    noKit.gear.overlay=true;
    Check(noKit.gear.LeadIndex()==5 && noKit.gear.WeaponGuard(),"melee plus overshoes");
    noKit.gear.ranged=true;
    Check(!noKit.gear.WeaponGuard(),"gun received weapon guard");
    noKit.host.co2=95;
    noKit.Think(200);
    Check(noKit.host.starts.empty(),"gun user used a fist or melee guard");

    Fighter boots(data,"ag_tkd:taekwondo");
    boots.gear={};
    boots.gear.primary=boots.gear.overlay=true;
    boots.distance=2.1f;
    boots.Think(0);
    boots.Think(300);
    boots.Think(350);
    Check(boots.host.costs==std::vector<Input>{Input::highKick,Input::lowKick} &&
          boots.fight.ActiveMove()=="ag_tkd:yeop-chagi","overshoes missed a legal kick combo");
    boots.host.remaining=0;
    boots.host.co2=68;
    boots.Think(390,Height::low);
    Check(boots.fight.GetPhase()==Phase::action,"forced cancellation outside authored window");
    boots.Think(440,Height::low);
    Check(boots.fight.Guarding(Height::low) && boots.host.strikes.size()==1,
          "boot guard missed pre-contact cancel on follow-up");
    const double spent=boots.host.oxygen;
    boots.Think(1200);
    Check(boots.host.oxygen==spent && boots.host.starts.size()==3,"guard leaked attack or oxygen");

    Fighter interrupted(data,"ag_tkd:taekwondo");
    interrupted.distance=2.1f;
    interrupted.Think(0);
    interrupted.Think(300);
    interrupted.host.remaining=4;
    interrupted.host.co2=50;
    interrupted.Think(350);
    Check(interrupted.host.starts.size()==1,"unsafe combo started");
    interrupted.Think(400);
    Check(interrupted.fight.Guarding(Height::high) && interrupted.host.strikes.size()==1,
          "post-contact cancellation lost impact");
    Fighter cautious(data);
    cautious.ready=false;
    cautious.Think(0);
    cautious.ready=true;
    cautious.distance=5;
    cautious.Think(200);
    Check(cautious.host.starts.empty(),"attacked without line of sight or reach");
    Fighter knife(data,data.loadouts.at("ag_slots:knife").style);
    knife.gear={};
    knife.gear.primary=knife.gear.overlay=true;
    knife.distance=1;
    knife.Think(0);
    Check(knife.fight.ActiveMove().starts_with("ag_gate:") && FootInput(knife.host.costs.at(0)),
          "melee preference did not select a boot move");
    for (const auto& [id,style] : data.styles) {
        for (auto side : {Side::left,Side::right}) {
            for (bool ranged : {false,true}) {
                Fighter single(data,id);
                single.side=side;
                single.fight.Equip(id,side,0);
                single.gear={};
                single.gear.primary=true;
                single.gear.ranged=ranged;
                single.gear.feet[side==Side::right]=WeaponStats{};
                single.distance=1;
                for (int t=0;t<=1400;t+=16) single.Think(t);
                Check(!single.host.costs.empty() &&
                      std::all_of(single.host.costs.begin(),single.host.costs.end(),FootInput),
                      id+" single boot offered a non-kick");
                Check(single.gear.WeaponGuard()==!ranged,id+" weapon guard eligibility");
            }
        }
    }
}

void AllMoveCosts(Catalog data)
{
    // Expose every follow-up as an opener to test its own clock independently
    // of the route tests. Drive both sides through the public input API.
    auto& style=data.styles.at("aetherguard:default");
    for (const auto& [id,mult] : data.costs) {
        const auto& move=data.moves.at(id);
        const auto button=move.kind==Kind::lunge ? Input::chain : Input::highPunch;
        style.neutral[static_cast<size_t>(button)]=id;
        for (auto side : {Side::left,Side::right}) {
            SimHost host;
            host.prices=&data;
            Combat combat(data,host);
            combat.Equip(style.id,side,0);
            combat.Press(button,0);
            Check(host.oxygen==0 && combat.ActiveMove()==id,id+" invalid opener");
            for (Time t=13;t<move.duration;t+=13) {
                combat.Tick(t);
                Check(std::abs(host.oxygen-40.*mult*t/move.duration)<.0001,id+" uneven drain");
            }
            combat.Tick(move.duration+10);
            Check(std::abs(host.oxygen-40.*mult)<.0001,id+" final cost");
            auto [first,last]=data.guardCancels.equal_range(id);
            for (;first!=last;++first) {
                for (auto stop : {first->second.first,first->second.second}) {
                    SimHost cancelled;
                    cancelled.prices=&data;
                    Combat test(data,cancelled);
                    test.Equip(style.id,side,0);
                    test.Press(button,0);
                    test.Press(Input::highGuard,stop);
                    test.Tick(move.duration+1);
                    Check(test.GuardCovers(side,Height::high) &&
                          cancelled.strikes.size()==(stop>move.startup ? 1u : 0u) &&
                          std::abs(cancelled.oxygen-40.*mult*stop/move.duration)<.0001,
                          id+" guard window contact or oxygen");
                }
            }
        }
    }
}

void OxygenOverflow(const Catalog& data)
{
    for (auto side : {Side::left,Side::right}) {
        for (auto initial : {0.f,5.f,24.f,48.f,90.f}) {
            for (auto step : {7,16,33,171}) {
                SimHost host;
                host.remaining=initial;
                Combat combat(data,host);
                combat.Equip("ag_tkd:taekwondo",side,0);
                combat.Press(Input::highKick,0);
                Check(combat.GetPhase()==Phase::action && host.remaining==initial && host.co2==0,
                      "opening strike checked or reserved oxygen");
                for (int t=step;t<730;t+=step) combat.Tick(t);
                combat.Tick(730);
                Check(host.strikes.size()==1 && std::abs(host.remaining-std::max(0.f,initial-48))<.001f &&
                      std::abs(host.co2-2*std::max(0.f,48-initial))<.001f,"O2 crossing lost cost or hit");
            }
        }
    }
    SimHost host;
    Combat combat(data,host);
    combat.Equip("ag_tkd:taekwondo",Side::right,0);
    host.remaining=5;
    host.co2=10;
    combat.Press(Input::highKick,0);
    combat.Tick(365);
    combat.Tick(365);
    Check(host.remaining==0 && host.co2==48 && host.strikes.size()==1,"split or duplicate drain");
    host.remaining=2; // recovery from another source before a guard cancel
    combat.Press(Input::highGuard,430);
    combat.Tick(900);
    Check(host.remaining==0 && std::abs(host.co2-(48.+2*(48.*65/730-2)))<.001,
          "guard billed unplayed CO2 or ignored recovered oxygen");
    combat.Release(Input::highGuard,910);
    host.co2=0;
    Tap(combat,Input::chain,1000);
    Tap(combat,Input::lowKick,1100);
    combat.LungeFinished(host.pulls.at(0),true,1210);
    Check(combat.ActiveMove()=="ag_tkd:ap-chagi" && std::abs(host.co2-96.*210/850)<.001,
          "zero oxygen pull or arrival failed");
    combat.Tick(1430);
    combat.Tick(1800);
    Check(host.strikes.size()==2 && host.co2==100,"full CO2 interrupted follow-up or exceeded cap");
    const auto scaled=ActorExertion(12,{2,3,80,100,100},{.5f,1,.1f});
    Check(scaled && scaled->oxygenUsed==2 && scaled->co2Added==5,"custom conversion multiplier");
}

void ExertionHealth(const Catalog& data)
{
    constexpr ExertionRules rules{2,1,.1f};
    constexpr ExertionMeters almostFull{5,90,100,200,200};
    const auto exact=ActorExertion(10,almostFull,rules);
    Check(exact && exact->oxygenUsed==5 && exact->co2Added==10 && exact->healthLost==0,
          "health charged on exact CO2 fill");
    const auto cross=ActorExertion(16,almostFull,rules);
    Check(cross && cross->oxygenUsed==5 && cross->co2Added==10 && cross->healthLost==6,
          "CO2 excess charged in wrong units");
    const auto tuned=ActorExertion(12,{1,79,80,200,200},{.5f,3,.25f});
    Check(tuned && tuned->healthLost==27,"custom CO2 or health multiplier");
    const auto limited=ActorExertion(12,{0,80,80,52,200},{2,3,.25f},[](float x){return 2*x;});
    Check(limited && limited->healthLost==2,"perk crossed health floor");
    const auto low=ActorExertion(12,{0,80,80,15,200},rules);
    Check(low && low->healthLost==0,"damage or healing below floor");
    const auto reduced=ActorExertion(16,almostFull,rules,[](float x){return .5f*x;});
    Check(reduced && reduced->oxygenUsed==2.5f && reduced->co2Added==5 && reduced->healthLost==3,
          "oxygen-use perk did not scale each portion once");
    const auto disabled=ActorExertion(16,almostFull,{0,1,.1f});
    Check(disabled && disabled->co2Added==0 && disabled->healthLost==0,"disabled CO2 conversion");

    for (auto side : {Side::left,Side::right}) {
        for (auto step : {7,16,33,171}) {
            SimHost npc,other;
            npc.remaining=5;
            npc.co2=90;
            Combat combat(data,npc), independent(data,other);
            combat.Equip("ag_tkd:taekwondo",side,0);
            independent.Equip("ag_tkd:taekwondo",side,0);
            combat.Press(Input::highKick,0);
            for (int t=step;t<730;t+=step) combat.Tick(t);
            combat.Tick(730);
            combat.Tick(730);
            independent.Tick(730);
            Check(npc.remaining==0 && npc.co2==100 && std::abs(npc.health-62)<.001f &&
                  npc.strikes.size()==1,"frame-dependent health penalty");
            Check(other.remaining==100 && other.co2==0 && other.health==100,"another actor was charged");
            npc.health=12;
            combat.Release(Input::highKick,800);
            combat.Press(Input::highKick,900);
            combat.Press(Input::highGuard,1005);
            combat.Tick(2000);
            Check(npc.health==10 && npc.strikes.size()==1,"full meter guard cancel or floor");
        }
    }
    SimHost npc;
    npc.remaining=0;
    npc.co2=100;
    Combat combat(data,npc);
    combat.Equip("ag_tkd:taekwondo",Side::right,0);
    combat.Press(Input::highKick,0);
    combat.Press(Input::lowGuard,105);
    combat.Tick(1200);
    Check(std::abs(npc.health-(100.-48.*105/730))<.001 && npc.strikes.empty(),
          "guard billed unplayed health cost");
}

void FrameCosts(const Catalog& data)
{
    {
        SimHost host;
        host.prices=&data;
        Combat combat(data,host);
        combat.Equip("ag_tkd:taekwondo",Side::right,0);
        Tap(combat,Input::lowKick,0);
        Tap(combat,Input::highKick,180);
        combat.Tick(255);
        const double front=26.*255/555;
        Check(std::abs(host.oxygen-front)<.0001,"buffer billed before follow-up");
        combat.Press(Input::highGuard,360);
        combat.Tick(900);
        Check(std::abs(host.oxygen-front-48.*105/730)<.0001,"combo changed prior price or billed guard");
        combat.Release(Input::highGuard,950);
        Tap(combat,Input::highKick,1000);
        combat.Equip({},Side::right,1100);
        combat.Tick(2000);
        Check(std::abs(host.oxygen-front-48.*205/730)<.0001,"equipment change lost elapsed frames");
    }
    for (auto step : {7,16,33,67,171,900}) {
        SimHost host;
        Combat combat(data,host);
        combat.Equip("ag_tkd:taekwondo",Side::right,0);
        combat.Press(Input::highKick,0);
        Check(host.oxygen==0,"up-front oxygen charge");
        for (int t=step;t<365;t+=step) combat.Tick(t);
        combat.Tick(365);
        combat.Tick(365);
        Check(std::abs(host.oxygen-24)<.0001,"halfway or duplicate frame");
        for (int t=365+step;t<730;t+=step) combat.Tick(t);
        combat.Tick(850);
        Check(std::abs(host.oxygen-48)<.0001,"frame-dependent total");
    }
    {
        SimHost stalled;
        Combat combat(data,stalled);
        combat.Equip("ag_tkd:taekwondo",Side::left,0);
        combat.Press(Input::highKick,0);
        combat.Tick(900);
        Check(std::abs(stalled.oxygen-48)<.0001 && stalled.strikes.empty(),
              "stall must cap drain and suppress a stale hit");
    }
    for (auto stop : {105,430}) {
        SimHost host;
        Combat combat(data,host);
        combat.Equip("ag_tkd:taekwondo",Side::left,0);
        Tap(combat,Input::highKick,0);
        combat.Press(Input::highGuard,stop);
        combat.Tick(1200);
        Check(std::abs(host.oxygen-48.*stop/730)<.0001,"guard billed unplayed frames");
    }
    SimHost host;
    Combat combat(data,host);
    combat.Equip("ag_tkd:taekwondo",Side::right,0);
    Tap(combat,Input::highKick,0);
    combat.Interrupt(100);
    Check(std::abs(host.oxygen-48.*100/730)<.0001,"interruption drain");
    combat.Press(Input::highKick,200);
    host.meterUnavailable=true;
    combat.Tick(500);
    Check(combat.GetPhase()==Phase::idle && host.strikes.empty(),"hit after host failure");
    host.meterUnavailable=false;
    host.oxygen=0;
    Tap(combat,Input::chain,1000);
    combat.LungeFinished(host.lastSequence,true,1210);
    combat.Tick(2500);
    Check(std::abs(host.oxygen-48.*210/850)<.0001,"arrival charged full pull");
}

void GuardCancels(const Catalog& data)
{
    for (auto side : {Side::left,Side::right}) {
        for (auto t : {69,70,180,181,300,379,380,565,566}) {
            SimHost host;
            Combat fight(data,host);
            fight.Equip("ag_tkd:taekwondo",side,0);
            Tap(fight,Input::highKick,0);
            const bool cancel=(t>=70 && t<=180) || (t>=380 && t<=565);
            fight.Press(Input::lowGuard,t);
            Check(fight.GuardCovers(side,Height::low)==cancel,"incorrect guard window boundary");
            if (t<300) fight.Tick(300);
            fight.Tick(750);
            Check(host.costs.size()==1 && host.strikes.size()==(cancel && t<300 ? 0u : 1u),
                  "guard refunded, duplicated or dropped contact");
        }
        SimHost host;
        Combat fight(data,host);
        fight.Equip("ag_tkd:taekwondo",side,0);
        Tap(fight,Input::highKick,0);
        Tap(fight,Input::lowKick,220);
        Controls controls;
        controls.Update(fight,{.attack=true,.guard=true},380);
        Check(fight.GuardCovers(side,Height::high) && host.strikes.size()==1 &&
              host.costs.size()==1,"guard lost priority over buffered kick or simultaneous attack");
        controls.Update(fight,{},400);
        fight.Tick(800);
        Check(fight.GetPhase()==Phase::idle && host.strikes.size()==1,"stale buffered attack");
    }
}

void PairedReactions(const Catalog& data)
{
    const auto& small = data.reactions.at("ag_turn:small-reap");
    const auto& large = data.reactions.at("ag_turn:large-reap");
    Contact c{.65f,0,1,1,true,true,true};
    Check(CanReact(small,Result::hit,c) && CanReact(large,Result::hit,c),"valid pair declined");
    for (auto result : {Result::blocked,Result::whiff,Result::pending})
        Check(!CanReact(small,result,c),"unconfirmed reaction");
    for (const auto flag : {&Contact::human,&Contact::grounded,&Contact::clear}) {
        c.*flag=false;
        Check(!CanReact(large,Result::hit,c),"unsafe reaction");
        c.*flag=true;
    }
    for (const auto field : {&Contact::gap,&Contact::elevation,&Contact::forward,&Contact::facing}) {
        auto bad=c;
        bad.*field = field==&Contact::gap ? 1.1f : .35f;
        Check(!CanReact(large,Result::hit,bad),"misaligned reaction");
    }
    Reactions active;
    std::vector<std::string> events;
    auto send=[&](std::uint32_t target,const std::string& event) {
        events.push_back(std::to_string(target)+event);
        return target!=3;
    };
    Check(active.Begin(small,Side::left,1,100,send),"stumble");
    active.Tick(899,true,send);
    Check(active.target==1,"early stop");
    Check(active.Begin(large,Side::right,2,900,send),"breakfall");
    active.Tick(2899,true,send);
    Check(active.target==2,"early breakfall stop");
    active.Tick(2900,true,send);
    active.Stop(send);
    Check(events==std::vector<std::string>{"1Aetherguard_NPC_L_ag_turn_stumble",
        "1Aetherguard_NPC_L_ag_turn_stumble_End","2Aetherguard_NPC_R_ag_turn_breakfall",
        "2Aetherguard_NPC_R_ag_turn_breakfall_End"},"reaction replacement/expiry");
    Check(!active.Begin(large,Side::left,3,3000,send) && !active.target,"declined graph event");
    active.Begin(large,Side::left,2,4000,send);
    active.Tick(4100,false,send);
    Check(!active.target && events.back()=="2Aetherguard_NPC_L_ag_turn_breakfall_End","interruption");
}

void ManualSequences(const Catalog& data)
{
    for (const Side lead : {Side::left, Side::right}) {
        SimHost host;
        Combat combat(data, host);
        Check(combat.Equip("ag_tai:yang", lead, 0), "missing Yang style");
        combat.Press(Input::highGuard, 5);
        Check(combat.ConfirmGuard(host.lastSequence, lead, Height::high, 100), "ward off");
        Tap(combat, Input::highPunch, 425);
        Check(combat.ActiveMove() == "ag_tai:cloud-hands", "cloud hands at counter boundary");
        combat.Release(Input::highGuard, 430);
        Tap(combat, Input::highPunch, 700);
        Tap(combat, Input::highKick, 1005);
        Tap(combat, Input::highPunch, 1340);
        Check(combat.ActiveMove() == "ag_tai:push" && host.lastSide == lead, "Yang finish");
        Check(host.strikes.size() == 3 && host.strikes[0] == "ag_tai:cloud-hands" &&
              host.strikes[1] == "ag_tai:single-whip" && host.strikes[2] == "ag_tai:golden-rooster",
              "unexpected contacts before Push");

        for (const auto [outcome, expected] : std::array{
                 std::pair{Result::hit, "ag_mma:head-round"},
                 std::pair{Result::blocked, "ag_mma:probe-kick"},
                 std::pair{Result::whiff, "ag_mma:outer-thigh"}}) {
            SimHost mmaHost;
            Combat mma(data, mmaHost);
            mma.Equip("ag_mma:standup", lead, 0);
            mmaHost.outcome = outcome;
            Tap(mma, Input::lowKick, 0);
            Tap(mma, Input::highKick, 155);
            mma.Tick(280);
            Check(mma.ActiveMove() == expected, "outer thigh ignored contact result");
        }
    }
}

// Replay the shortest input path to each move before testing its outgoing routes.
// Reach strikes without spending the lunge so its cooldown cannot hide a broken cancel.
void CheckStyle(const Catalog& data, const Style& style, Side side)
{
    struct Path {
        Input opener;
        std::vector<const Route*> steps;
    };
    std::map<std::string, Path> paths;
    std::vector<std::string> pending;
    for (std::size_t i = 0; i < inputCount; ++i) {
        paths.emplace(style.neutral[i], Path{static_cast<Input>(i), {}});
        pending.push_back(style.neutral[i]);
    }
    std::size_t checked = 0;
    std::set<Input> arrivals;
    for (std::size_t i = 0; i < pending.size(); ++i) {
        const auto& path = paths.at(pending[i]);
        bool hasChain = false;
        for (const auto& [id, route] : data.routes) {
            if (route.style != style.id || route.from != pending[i]) {
                continue;
            }
            SimHost host;
            Combat combat(data, host);
            combat.Equip(style.id, side, 0,ExampleGear(route.requiresGear));
            if (path.opener == Input::highGuard || path.opener == Input::lowGuard) {
                combat.Press(path.opener, 0);
            } else {
                Tap(combat, path.opener, 0);
            }
            Time now = 0;
            auto next = path;
            next.steps.push_back(&route);
            for (const auto* step : next.steps) {
                Check(combat.ActiveMove() == step->from, step->id);
                if (step->when == Condition::arrival) {
                    combat.Press(step->input, now + 30);
                    now += 280;
                    combat.LungeFinished(host.lastSequence, true, now);
                    arrivals.insert(step->input);
                } else {
                    if (step->when == Condition::guarded) {
                        const auto height = path.opener == Input::highGuard ? Height::high : Height::low;
                        now += 500;
                        Check(combat.ConfirmGuard(host.lastSequence, side, height, now), step->id);
                    }
                    host.outcome = step->when == Condition::blocked ? Result::blocked : Result::hit;
                    now += (step->open + step->close) / 2;
                    Tap(combat, step->input, now);
                }
                Check(combat.ActiveMove() == step->to && host.lastSide == side, step->id);
            }
            if (!route.requiresGear && route.when != Condition::arrival && paths.emplace(route.to, next).second) {
                pending.push_back(route.to);
            }
            hasChain |= route.input == Input::chain && route.when == Condition::hit;
            ++checked;
        }
        if (data.moves.at(pending[i]).kind == Kind::strike) {
            Check(hasChain, "strike missing hit-confirmed Chain Lunge");
        }
    }
    const auto total = std::count_if(data.routes.begin(), data.routes.end(),
        [&](const auto& row) { return row.second.style == style.id; });
    Check(checked == total, "unreachable moveset route");
    Check(arrivals.size() == inputCount - 1, "missing lunge arrival option");
}

void StagedKits(const Catalog& data)
{
    SimHost host;
    Combat combat(data, host);
    for (const auto [local, side] : std::array{std::pair{0x800u, Side::right}, std::pair{0x801u, Side::left}}) {
        Check(combat.EquipWeapon("ArcaneConduit-Aetherguard.esm", local, 0), "kit mapping missing");
        Tap(combat, Input::highPunch, 0);
        Check(host.lastSide == side && combat.ActiveMove() == "aetherguard:jab", "wrong kit lead");
    }
    Check(!combat.EquipWeapon("ArcaneConduit-Aetherguard.esm", 0x802, 20), "recipe activated combat");
    combat.Tick(200);
    Check(host.strikes.empty(), "kit switch leaked pending contact");
}

void AddOns(const fs::path& source)
{
    const auto tag = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = fs::current_path() / ("catalog-check-" + std::to_string(tag));
    fs::create_directory(directory);
    const auto base = directory / "aetherguard.aeg";
    const auto addOn = directory / "example-knee.aeg";
    const auto broken = directory / "broken.aeg";
    const auto mapped = directory / "mapped.aeg";
    const auto tkd = directory / "taekwondo.aeg";
    const auto dynamicFile = directory / "dynamic.aeg";
    const auto techniqueFile = directory / "bad.techniques";
    const auto cleanUp = [&] {
        for (const auto& file : {base, addOn, broken, mapped, tkd, dynamicFile, techniqueFile}) {
            fs::remove(file);
        }
        fs::remove(directory);
    };
    try {
        fs::copy_file(source / "aetherguard.aeg", base);
        std::ofstream(techniqueFile)<<"pack|1|badpair\n"
            "require|empty|sword|both|*|melee_link|badpair:kick|aetherguard:default|low_kick|aetherguard:sweep|360|240|380|20\n"
            "require|empty|sword|typo|*|melee_link|badpair:other|aetherguard:default|low_kick|aetherguard:sweep|360|240|380|20\n";
        const auto rejected=Catalog::Load(directory);
        Check(rejected.diagnostics.size()==1 && !rejected.meleeLinks.contains("badpair:kick"),
              "invalid technique pack leaked a partial rule");
        fs::remove(techniqueFile);
        std::ofstream(dynamicFile)<<"pack|1|alt\n"
            "loadout|alt:sword|primary|plugin|Other.esm|0x808|right|inherit|sword|Mod_Open|Mod_Return\n"
            "loadout|alt:pike|primary|dynamic|Other|Staff|right|inherit|long|-|-|1325|225\n";
        const auto custom=Catalog::Load(directory);
        Gear external;
        external.primary=true;
        external.primaryRule=&custom.loadouts.at("alt:sword");
        Check(custom.diagnostics.empty() && external.primaryRule->grip==Grip::sword &&
              std::string_view(external.SwingEvent(Swing::opener))=="Mod_Open" &&
              std::string_view(external.SwingEvent(Swing::followUp))=="Mod_Return","external graph events");
        external.primaryRule=&custom.loadouts.at("alt:pike");
        Check(!external.SwingEvent(Swing::opener) && !external.SwingEvent(Swing::followUp) &&
              external.primaryRule->grip==Grip::longWeapon && external.primaryRule->timing.windup==1325 &&
              external.primaryRule->timing.buffer==225,"external NPC ownership or timing");
        for (auto timing : {"|50|51","|0|501","|4001|80","|-1|0","|140"}) {
            std::ofstream(dynamicFile)<<"pack|1|alt\nloadout|alt:bad|primary|plugin|Other.esm|0x801|right|inherit|auto|-|-"
                                      <<timing<<'\n';
            Check(Catalog::Load(directory).diagnostics.size()==1,"invalid swing timing accepted");
        }
        std::ofstream(dynamicFile)<<"pack|1|alt\nloadout|alt:bad|primary|plugin|Other.esm|0x801|left|inherit|invalid\n";
        Check(Catalog::Load(directory).diagnostics.size()==1,"invalid grip accepted");
        std::ofstream(dynamicFile)<<"pack|1|alt\nmelee_link|alt:early|aetherguard:default|low_kick|aetherguard:sweep|350|1|30|0\n";
        const auto bad=Catalog::Load(directory);
        Check(bad.diagnostics.size()==1 && !bad.meleeLinks.contains("alt:early"),"pre-impact return accepted");
        std::ofstream(dynamicFile)<<"pack|1|alt\nroute|alt:bad|aetherguard:default|aetherguard:chain|high_punch|aetherguard:jab|0|0|arrival|1|20|100\n";
        Check(Catalog::Load(directory).diagnostics.size()==1,"pre-impact landing return accepted");
        fs::copy_file(source / "taekwondo.aeg",tkd);
        std::ofstream(dynamicFile)<<"pack|1|alt\nloadout|alt:glove|fist|dynamic|MyMod|Test Glove|left|ag_tkd:taekwondo\n";
        auto combo=Catalog::Load(directory);
        Check(combo.diagnostics.empty() && combo.loadouts.at("alt:glove").key=="Test Glove","dynamic binding");
        fs::remove(tkd);
        combo=Catalog::Load(directory);
        Check(combo.styles.size()==1 && combo.loadouts.empty() && combo.diagnostics.size()==1,"style removal");
        fs::remove(dynamicFile);
        fs::copy_file(source.parent_path() / "example-knee.aeg", addOn);
        std::ofstream(broken) << "pack|1|broken\n"
            "move|broken:temp|strike|temp|50|100|0|2|1|0\n"
            "route|broken:temp-route|aetherguard:default|broken:missing|low_punch|broken:temp|0|10|hit|0\n";
        std::ofstream(mapped) << "pack|1|gear\nweapon|ThirdParty.esm|0xA37|aetherguard:default|left\n"
            "route|gear:counter|aetherguard:default|aetherguard:guard-low|high_kick|example_knee:knee|0|200|guarded|0\n";
        const auto catalog = Catalog::Load(directory);
        Check(catalog.diagnostics.size() == 1 && !catalog.moves.contains("broken:temp"),
              "bad extension partially changed the registry");
        Check(catalog.moves.contains("example_knee:knee") && catalog.moves.contains("aetherguard:roundhouse"),
              "add-on could not extend the existing style");
        SimHost host;
        Combat combat(catalog, host);
        Check(combat.EquipWeapon("THIRDPARTY.ESM", 0xA37, 0), "local FormID lookup failed");
        Tap(combat, Input::chain, 5);
        Tap(combat, Input::highKick, 10);
        combat.LungeFinished(host.pulls.back(), true, 130);
        Check(combat.ActiveMove() == "aetherguard:roundhouse", "optional add-on displaced the default");
        Check(host.lastSide == Side::left && combat.PreferRoute("example_knee:arrival-knee"), "selecting add-on route");
        combat.Tick(1500);
        Tap(combat, Input::chain, 2400);
        Tap(combat, Input::highKick, 2500);
        combat.LungeFinished(host.pulls.back(), true, 2700);
        Check(combat.ActiveMove() == "example_knee:knee", "stable route preference ignored");
        combat.Press(Input::lowGuard, 3300);
        Check(combat.ConfirmGuard(host.lastSequence, Side::left, Height::low, 3310), "add-on guard");
        Tap(combat, Input::highKick, 3410);
        Check(combat.ActiveMove() == "example_knee:knee", "third-party guard counter");
        fs::remove(addOn);
        const auto removed = Catalog::Load(directory);
        Check(!removed.routes.contains("example_knee:arrival-knee") &&
              !removed.routes.contains("gear:counter") && removed.diagnostics.size() == 2 &&
              removed.routes.contains("aetherguard:arrival-kick"), "uninstall broke dependency handling");
        std::ofstream(mapped) << "pack|1|gear\n"
            "route|gear:bad|aetherguard:default|aetherguard:jab|high_kick|aetherguard:sweep|0|200|guarded|0\n";
        const auto invalid = Catalog::Load(directory);
        Check(!invalid.routes.contains("gear:bad") && invalid.diagnostics.size() == 2,
              "accepted counter from an attack");
    } catch (...) {
        cleanUp();
        throw;
    }
    cleanUp();
}
}

int main(int argc, char** argv)
{
    try {
        Check(argc == 2 || argc == 3, "expected source movesets and optional staged directory");
        const fs::path directory(argv[1]);
        const auto catalog = Catalog::Load(argc == 3 ? fs::path(argv[2]) : directory);
        Check(catalog.styles.contains("aetherguard:default") && catalog.diagnostics.empty(), "base catalog failed");
        if (argc == 3) StagedKits(catalog);
        if (argc==2 || fs::exists(fs::path(argv[2])/"paired.techniques")) TechniqueChecks(catalog);
        if (argc==2 || fs::exists(fs::path(argv[2])/"aetherguard.combos"))
            CombinationChecks(catalog,argc==3 ? fs::path(argv[2]) : directory);
        MirrorAndGuard(catalog);
        ComboAndLunge(catalog);
        MixedChain(catalog);
        ConfirmAndAbort(catalog);
        CounterWindows(catalog);
        MappedControls(catalog);
        ThaiBranch(catalog);
        ManualSequences(catalog);
        PairedReactions(catalog);
        EquipmentChecks(catalog);
        TacticalChoices(catalog);
        MixedMelee(catalog);
        ModdedSwing(catalog);
        RejectedGraph(catalog);
        GuardCancels(catalog);
        FrameCosts(catalog);
        OxygenOverflow(catalog);
        ExertionHealth(catalog);
        AllMoveCosts(catalog);
        for (const auto id : {"ag_wing:centerline", "ag_karate:kyokushin", "ag_hap:hapkido",
                              "ag_jow:jow_ga", "ag_mma:standup", "ag_turn:turning_gate",
                              "ag_thai:muay_thai", "ag_gate:iron_gate", "ag_tai:yang"}) {
            Check(catalog.styles.contains(id), id);
        }
        for (const auto& [id, style] : catalog.styles) {
            if (id == "aetherguard:default") continue;
            CheckStyle(catalog, style, Side::left);
            CheckStyle(catalog, style, Side::right);
        }
        AddOns(directory);
        std::cout << "Passed off-game combat and catalog checks for " << catalog.styles.size()
                  << " styles, " << catalog.moves.size() << " moves, " << catalog.routes.size()
                  << " routes, " << catalog.meleeLinks.size() << " melee links, "
                  << catalog.landingReturns.size() << " landing overrides, "
                  << catalog.costs.size() << " prices and " << catalog.guardCancels.size()
                  << " guard windows.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

