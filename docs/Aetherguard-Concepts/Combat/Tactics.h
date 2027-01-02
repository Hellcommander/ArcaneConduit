#pragma once
#include "Loadout.h"

namespace aetherguard
{
// Approximate delivered energy using a 4 kg effective striking mass.
// Transfer factors stand in for sole stiffness, not measured material data.
enum class Footwear { bare, shoe, suit, guard };
inline float KickScale(float speed,Footwear material) {
    if(!std::isfinite(speed) || speed<1.f) return 0;
    const float transfer=material==Footwear::guard ? 1.f : material==Footwear::suit ? .88f :
                         material==Footwear::shoe ? .68f : .48f;
    const float joules=2.f*speed*speed;
    return transfer*std::min(joules/98.f,1.6f);
}

struct LimbCondition
{
    // Left then right. An absent actor value has no injury information.
    std::array<float,2> arms{1,1}, legs{1,1};
    static float fraction(float current,float maximum) {
        return maximum>0 && std::isfinite(maximum) && std::isfinite(current)
            ? std::clamp(current/maximum,0.f,1.f) : 1.f;
    }
    float fitness(Side side,Input input) const {
        const int i=side==Side::right;
        if (!FootInput(input)) return arms[i]>.15f ? arms[i] : 0.f;
        const bool high=input==Input::highKick;
        // A high kick needs a stronger support leg than a short low kick.
        if (legs[i]<=(high?.45f:.20f) || legs[1-i]<(high?.65f:.40f)) return 0.f;
        return .65f*legs[i]+.35f*legs[1-i];
    }
    float grip(const Gear& gear) const {
        return gear.grip==Grip::longWeapon ? std::min(arms[0],arms[1]) : arms[!gear.leftPrimary];
    }
};

struct Encounter
{
    ExertionMeters meters;
    ExertionRules rules;
    float distance;
    float activeCost; // snapshot at action start, before elapsed slices
    bool feetOnly;
    bool weaponGuard;
    bool canEngage;   // visible, in front and free to act
    std::optional<Height> incoming;
    std::optional<WeaponStats> weapon{};
    const Gear& gear;
    LimbCondition limbs{};
    bool basic{};
};

// One instance per autonomous fighter. The host ticks the combat clock and
// reads the updated meters before calling Decide. Commands go through Press
// and Release, so the AI has the same commitment and contact rules as a player.
class Tactics
{
public:
    bool Due(Time now) const { return now>=next_; }

    void ReleaseGuard(Combat& fight,Time now)
    {
        if (held_) fight.Release(*held_,now);
        held_.reset();
    }

    template<class Quote>
    void Decide(Combat& fight,Time now,const Encounter& view,Quote quote)
    {
        const bool active=fight.GetPhase()==Phase::action;
        if (!Due(now)) return;
        next_=now+(active ? 32 : 100);
        if (!active && depth_) {
            depth_=0;
            restUntil_=now+300;
        }
        const auto& m=view.meters;
        if (!view.canEngage || !(m.oxygenMax>0) || !(m.healthMax>0) || !(view.distance>0)) {
            ReleaseGuard(fight,now);
            return;
        }

        const float o2=std::clamp(m.oxygen/m.oxygenMax,0.f,1.f);
        const float co2=std::clamp(m.co2/m.oxygenMax,0.f,1.f);
        const bool tired=o2<.35f || co2>=.40f;
        const float grip=view.limbs.grip(view.gear);
        const bool armed=view.weapon && !view.gear.ranged && grip>.25f;
        std::optional<Side> guardSide;
        if (!view.basic && view.weaponGuard && grip>.15f && !view.gear.ranged)
            guardSide=view.gear.leftPrimary ? Side::left : Side::right;
        else if (!view.feetOnly) {
            float strongest=0;
            for(auto side:{Side::right,Side::left}) {
                const float arm=view.limbs.fitness(side,Input::highPunch);
                if (arm>strongest && view.gear.Source(side,Input::highPunch)) {
                    strongest=arm;
                    guardSide=side;
                }
            }
        }
        if (held_ && (!guardSide || fight.ActionSide()!=*guardSide)) ReleaseGuard(fight,now);
        // Different thresholds for entering and leaving recovery keep actors
        // from alternating between guard and attack with every regen tick.
        if (co2>=.80f || (o2<=.12f && co2>=.60f)) recovering_=true;
        if (co2<=.35f && o2>=.25f) recovering_=false;
        const auto risky=[&](float effort) {
            const auto delta=ActorExertion(effort,m,view.rules);
            return !delta || delta->healthLost>0 ||
                   (effort>m.oxygen && (m.co2+delta->co2Added)>=.80f*m.oxygenMax);
        };
        const auto defend=[&]() {
            if (!guardSide || (active && !fight.CanGuardCancel(now))) return;
            const auto guard=view.incoming ? (*view.incoming==Height::low ? Input::lowGuard : Input::highGuard)
                                           : held_.value_or(Input::highGuard);
            if (held_!=guard) {
                ReleaseGuard(fight,now);
                fight.PressOnSide(guard,*guardSide,now);
                if (fight.GetPhase()==Phase::guard) held_=guard;
            }
            guardUntil_=now+320;
        };

        const bool injured=active && fight.PendingStrike() && last_ &&
            view.limbs.fitness(fight.ActionSide(),*last_)==0;
        if (recovering_ || injured || (active && risky(view.activeCost*fight.RemainingFraction())) ||
            (view.incoming && (tired || !active || !fight.PendingStrike()))) {
            defend();
            return;
        }
        if (held_ && now<guardUntil_) return;
        ReleaseGuard(fight,now);
        if (fight.WaitingForMelee()) return;
        if (view.basic && (active || now<basicAt_ || view.distance>1.35f || view.incoming)) return;
        const bool canSwing=armed && !tired && view.distance<=view.weapon->reach &&
            !risky(view.weapon->oxygen);
        const bool crowded=view.distance<(view.gear.grip==Grip::longWeapon ? 1.2f : .85f) &&
            view.gear.grip!=Grip::knife;
        if (canSwing && (!crowded || fight.CanMeleeReturn()) && grip>=.55f) {
            const bool opener=!active && !fight.HasMeleeOpening() && now>=restUntil_ && now>=weaponAt_;
            if (opener || fight.CanMeleeReturn()) {
                weaponAt_=now+1400;
                if (fight.TryNpcMelee()) {
                    if (!opener) restUntil_=now+700;
                    depth_=0;
                    next_=now+32;
                    return;
                }
            }
        }
        // Give the return swing its own hit-confirm window instead of
        // spending the same contact on the first available limb route.
        if (fight.LinkedStrike() && canSwing && grip>=.55f) return;
        if (now<restUntil_ || (active && depth_>=(tired ? 1u : 3u))) return;

        std::optional<Input> choice;
        Side chosen=fight.ActionSide();
        float best{};
        bool unsafe=false;
        for (auto input : {Input::highPunch,Input::lowPunch,Input::highKick,Input::lowKick}) {
            if (view.basic && input!=Input::lowKick) continue;
            if (view.feetOnly && !FootInput(input)) continue;
            const auto* move=fight.StrikeOption(input);
            if (!move || move->kind!=Kind::strike) continue;
            for (auto side:{fight.ActionSide(),fight.ActionSide()==Side::right ? Side::left : Side::right}) {
                const float condition=view.limbs.fitness(side,input);
                if (condition<=0.f) continue;
                const auto stats=quote(side,*move,input);
                if (!stats || view.distance>move->reach*stats->reach) continue;
                if (risky(stats->oxygen)) {
                    unsafe=true;
                    continue;
                }
                // Fresh fighters favor impact and can build longer strings. Under
                // strain, favor cheaper, faster options, including gear modifiers.
                const float cost=stats->oxygen/m.oxygenMax;
                const bool kick=FootInput(input);
                const bool high=input==Input::highKick;
                const bool close=view.distance<1.15f;
                const float score=condition*stats->damage*move->value/18.f
                    -(1.f-condition)*.75f
                    -(close && kick ? (high?1.25f:.45f) : 0.f)
                    +(kick && view.gear.feet[side==Side::right] ? .12f : 0.f)
                    -(kick && high && tired ? .4f : 0.f)
                    +(kick && view.distance>1.7f ? .25f : 0.f)
                    -(last_ && side==fight.ActionSide() && active ? .1f : 0.f)
                    -cost*(tired ? 4.f : .45f)
                    -static_cast<float>(move->startup)*(tired ? .001f : .0003f)
                    -(last_==input ? .35f : 0.f);
                if (!choice || score>best) {
                    choice=input;
                    chosen=side;
                    best=score;
                }
            }
        }
        if (!choice) {
            if (canSwing && !active && !fight.HasMeleeOpening() && now>=weaponAt_) {
                weaponAt_=now+1400;
                if (fight.TryNpcMelee()) return;
            }
            if (unsafe) defend();
            return;
        }
        fight.PressOnSide(*choice,chosen,now);
        fight.Release(*choice,now);
        if (view.basic) basicAt_=now+2500;
        last_=choice;
        ++depth_;
        next_=now+32;
    }

private:
    Time next_{},restUntil_{},guardUntil_{},weaponAt_{},basicAt_{};
    unsigned depth_{};
    bool recovering_{};
    std::optional<Input> held_,last_;
};
}
