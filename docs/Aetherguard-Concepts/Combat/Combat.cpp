#include "Combat.h"

#include <algorithm>
#include <utility>

namespace aetherguard
{
namespace
{
std::size_t Index(Input input) { return static_cast<std::size_t>(input); }

bool GuardInput(Input input) { return input == Input::highGuard || input == Input::lowGuard; }

bool Matches(Condition condition, Result result)
{
    return condition == Condition::any ||
           (condition == Condition::hit && result == Result::hit) ||
           (condition == Condition::blocked && result == Result::blocked) ||
           (condition == Condition::whiff && result == Result::whiff);
}
}

bool Combat::Equip(std::string_view style, Side side, Time now, Combination gear)
{
    const auto it = catalog_.styles.find(style);
    const auto* next = it == catalog_.styles.end() ? nullptr : &it->second;
    // Equipment changes take precedence over pending hit delivery on this tick.
    if (next != style_ || (next && (side != side_ || gear!=gear_))) {
        now_ = std::max(now_, now);
        Reset();
        style_ = next;
        side_ = side;
        gear_=std::move(gear);
        meleeWindows_.fill(0);
        longestMeleeWindow_=0;
        if (style_) {
            for (const auto& [id,link] : catalog_.meleeLinks) {
                if (link.style!=style_->id || (link.requiresGear && !link.requiresGear->matches(gear_))) continue;
                auto& window=meleeWindows_[Index(link.input)];
                window=std::max(window,link.afterHit);
                longestMeleeWindow_=std::max(longestMeleeWindow_,window);
            }
        }
    } else {
        Advance(now);
    }
    return next != nullptr;
}

bool Combat::EquipWeapon(std::string_view plugin, std::uint32_t localForm, Time now)
{
    if (const auto* weapon = catalog_.FindWeapon(plugin, localForm)) {
        return Equip(weapon->style, weapon->side, now);
    }
    return Equip({}, side_, now);
}

void Combat::Interrupt(Time now)
{
    now_ = std::max(now_, now);
    Reset();
}

bool Combat::PreferRoute(std::string_view routeId, bool preferred)
{
    if (!catalog_.routes.contains(routeId)) {
        return false;
    }
    if (preferred) {
        preferredRoutes_.emplace(routeId);
    } else {
        preferredRoutes_.erase(std::string(routeId));
    }
    return true;
}

const MeleeLink* Combat::Entry(Input input) const
{
    if (!style_ || !meleeHit_ || phase_!=Phase::idle) return nullptr;
    const MeleeLink* best=nullptr;
    for (const auto& [id,link] : catalog_.meleeLinks) {
        if (link.requiresGear && !link.requiresGear->matches(gear_)) continue;
        if (link.input!=input || link.style!=style_->id || now_-*meleeHit_>link.afterHit) continue;
        if (!best || link.priority>best->priority) best=&link;
    }
    return best;
}

void Combat::ClearMelee()
{
    queuedReturn_.reset();
    linked_=nullptr;
    returnDeclined_=false;
    meleeHit_.reset();
    awaitingHit_.reset();
    preHit_.reset();
}

void Combat::MeleeContact(Time now)
{
    if (!longestMeleeWindow_ || now<now_) return;
    Advance(now);
    if (phase_!=Phase::idle || now_<recoverUntil_) return;
    awaitingHit_.reset();
    meleeHit_=now_;
    const auto queued=std::exchange(preHit_,std::nullopt);
    if (queued && Entry(queued->input)) StartNeutral(queued->input);
}

bool Combat::CanMeleeReturn() const
{
    return linked_ && !returnDeclined_ && phase_==Phase::action && result_==Result::hit &&
        now_-started_>=linked_->returnOpen && now_-started_<=linked_->returnClose;
}

void Combat::ReturnToWeapon()
{
    buffer_.reset();
    Finish(Exit::toMelee);
    if (longestMeleeWindow_) awaitingHit_=now_;
}

bool Combat::MeleePressed(Time now)
{
    if ((!longestMeleeWindow_ && !linked_) || now<now_) return false;
    Advance(now);
    // Physical primary input has already gone to Starfield. Only end the
    // limb layer here. Replaying the attack would produce two weapon swings.
    if (CanMeleeReturn()) {
        ReturnToWeapon();
        return true;
    }
    if (result_==Result::submitted && linked_ && !returnDeclined_ && phase_==Phase::action &&
        now_-started_>=linked_->returnOpen && now_-started_<=linked_->returnClose) {
        queuedReturn_=now_;
        buffer_.reset();
    }
    if (phase_==Phase::idle && longestMeleeWindow_) {
        ClearMelee();
        awaitingHit_=now_;
    }
    return false;
}

bool Combat::TryNpcMelee()
{
    if (!longestMeleeWindow_) return false;
    if (phase_==Phase::idle && !meleeHit_ && !awaitingHit_ && now_>=recoverUntil_) {
        if (!host_.RequestMelee(Swing::opener)) return false;
        awaitingHit_=now_;
        return true;
    }
    if (!CanMeleeReturn()) return false;
    if (!host_.RequestMelee(Swing::followUp)) {
        // Keep the existing strike. A rejected graph event must not be
        // issued again on every decision tick in the same return window.
        returnDeclined_=true;
        return false;
    }
    ReturnToWeapon();
    return true;
}

const Move* Combat::StrikeOption(Input input) const
{
    if (!style_ || input>Input::lowKick || now_<recoverUntil_) return nullptr;
    if (const auto* link=Entry(input)) return &catalog_.moves.at(link->move);
    if (awaitingHit_) return nullptr;
    if (phase_==Phase::idle) return &catalog_.moves.at(style_->neutral[Index(input)]);
    if (phase_!=Phase::action) return nullptr;
    const auto* route=SelectRoute(input,false);
    return route ? &catalog_.moves.at(route->to) : nullptr;
}

float Combat::RemainingFraction() const
{
    if (phase_!=Phase::action) return 0.f;
    return static_cast<float>(move_->duration-chargedThrough_)/static_cast<float>(move_->duration);
}

bool Combat::CanGuardCancel(Time now) const
{
    if (phase_!=Phase::action || now<now_) return false;
    const auto [first,last]=catalog_.guardCancels.equal_range(move_->id);
    const auto elapsed=now-started_;
    return std::any_of(first,last,[&](const auto& item) {
        return elapsed>=item.second.first && elapsed<=item.second.second;
    });
}

void Combat::PressOnSide(Input input, Side side, Time now)
{
    requestedSide_=side;
    Press(input,now);
    requestedSide_.reset();
}

void Combat::Press(Input input, Time now)
{
    // Give a fresh defensive input priority over a buffered attack on this tick.
    // Advance still delivers any contact already due on the outgoing move.
    const bool cancel=GuardInput(input) && !held_[Index(input)] && CanGuardCancel(now);
    if (cancel) { buffer_.reset(); queuedReturn_.reset(); }
    Advance(now);
    if (!style_ || Index(input) >= held_.size() || std::exchange(held_[Index(input)], true)) {
        return;
    }
    if (GuardInput(input)) {
        lastGuard_ = input;
        if (phase_==Phase::pulling) buffer_.reset();
        if (cancel && phase_==Phase::action) Finish(Exit::guardCancel);
        if (phase_ == Phase::guard || phase_ == Phase::idle) {
            UpdateGuard();
        }
        return;
    }
    if (phase_ == Phase::guard && guardContact_ && TryRoute(input)) {
        return;
    }
    if (phase_ == Phase::idle || phase_ == Phase::guard) {
        if (awaitingHit_ && input<=Input::lowKick && meleeWindows_[Index(input)]) {
            preHit_=Buffered{input,now_};
            return;
        }
        if (now_ >= recoverUntil_) {
            StartNeutral(input);
        } else {
            buffer_ = Buffered{input, now_};
        }
        return;
    }
    if (phase_ == Phase::pulling && input == Input::chain) {
        return;
    }
    buffer_ = Buffered{input, now_};
    queuedReturn_.reset();
    if (phase_ == Phase::action && TryRoute(input)) {
        buffer_.reset();
    }
}

void Combat::Release(Input input, Time now)
{
    Advance(now);
    if (Index(input) >= held_.size()) {
        return;
    }
    held_[Index(input)] = false;
    if (GuardInput(input) && phase_ == Phase::guard) {
        UpdateGuard();
    }
}

void Combat::Tick(Time now) { Advance(now); }

void Combat::LungeFinished(Sequence sequence, bool arrived, Time now)
{
    Advance(now);
    if (phase_ != Phase::pulling || sequence != seq_) {
        return;
    }
    const Route* route = nullptr;
    if (arrived) {
        if (buffer_) {
            route = SelectRoute(buffer_->input, true);
        }
        if (!route) {
            if (auto guard = HeldGuard()) {
                route = SelectRoute(*guard, true);
            }
        }
    }
    const Time recovery = move_->recovery;
    const bool landing=mixedChain_ && route && route->input<=Input::lowKick;
    buffer_.reset();
    Finish();
    if (route) {
        Start(catalog_.moves.at(route->to), route->input,landing ? ReturnLink(*route) : nullptr,landing);
    } else {
        recoverUntil_ = now_ + recovery;
        UpdateGuard();
    }
}

bool Combat::GuardCovers(Side contactSide, Height contactHeight) const
{
    const auto input = contactHeight == Height::high ? Input::highGuard : Input::lowGuard;
    return phase_ == Phase::guard && contactSide == side_ && held_[Index(input)] &&
           move_->id == style_->neutral[Index(input)];
}

bool Combat::ConfirmGuard(Sequence sequence, Side contactSide, Height contactHeight, Time now)
{
    if (now < now_) {
        return false;
    }
    Advance(now);
    if (sequence != seq_ || !GuardCovers(contactSide, contactHeight)) {
        return false;
    }
    guardContact_ = now_;
    return true;
}

Action Combat::ActiveAction() const
{
    return {seq_, move_->id, move_->cue, side_,linked_!=nullptr && !mixedChain_,mixedChain_};
}

void Combat::Start(const Move& move, Input input, const MeleeLink* entry, bool arriving)
{
    if (move.kind == Kind::lunge && now_ < chainReady_) {
        return;
    }
    // The host can decline a pull for any reason (no safe target, movement owner,
    // line of sight). A failed request leaves the current attack or guard intact.
    const bool mixed=arriving || (move.kind==Kind::lunge && host_.PairedMelee(side_));
    const Action candidate{++lastSequence_, move.id, move.cue, requestedSide_.value_or(side_),entry!=nullptr && !mixed,mixed};
    if (move.kind == Kind::strike && !host_.BeginStrike(candidate, input)) {
        return;
    }
    if (move.kind == Kind::lunge &&
        !host_.BeginPlayerPull({candidate, move.duration, move.reach, move.value})) {
        return;
    }
    Finish();
    side_=candidate.side;
    linked_=entry;
    mixedChain_=mixed;
    seq_ = candidate.sequence;
    started_ = now_;
    chargedThrough_ = 0;
    result_ = Result::pending;
    phase_ = move.kind == Kind::strike ? Phase::action :
             move.kind == Kind::guard ? Phase::guard : Phase::pulling;
    move_ = &move;
    if (!host_.OnActionStarted(ActiveAction())) {
        if (move.kind==Kind::lunge) host_.CancelPlayerPull(seq_);
        if (move.kind==Kind::guard) held_[Index(input)]=false;
        move_=nullptr;
        linked_=nullptr;
        mixedChain_=false;
        phase_=Phase::idle;
        buffer_.reset();
        return;
    }
    if (move.kind==Kind::lunge) chainReady_=now_+move.cooldown;
}

void Combat::StartNeutral(Input input)
{
    if (style_) {
        if (const auto* link=Entry(input)) {
            Start(catalog_.moves.at(link->move),input,link);
            return;
        }
        const auto& move = style_->neutral[Index(input)];
        if (!move.empty()) {
            Start(catalog_.moves.at(move), input);
        }
    }
}

void Combat::Finish(Exit reason)
{
    if (move_) {
        host_.OnActionEnded(ActiveAction(),reason);
    }
    ClearMelee();
    mixedChain_=false;
    guardContact_.reset();
    move_ = nullptr;
    phase_ = Phase::idle;
}

void Combat::Reset()
{
    // An interrupt can arrive between gameplay ticks. Account for elapsed
    // time without resolving an outstanding hit or starting a buffered move.
    (void)SpendElapsed();
    if (phase_ == Phase::pulling) {
        host_.CancelPlayerPull(seq_);
    }
    Finish(Exit::interrupt);
    buffer_.reset();
    held_.fill(false);
    lastGuard_.reset();
    recoverUntil_ = 0;
}

std::optional<Input> Combat::HeldGuard() const
{
    if (lastGuard_ && held_[Index(*lastGuard_)]) {
        return lastGuard_;
    }
    for (const Input input : {Input::highGuard, Input::lowGuard}) {
        if (held_[Index(input)]) {
            return input;
        }
    }
    return std::nullopt;
}

void Combat::UpdateGuard()
{
    if (phase_ != Phase::idle && phase_ != Phase::guard) {
        return;
    }
    const auto guard = HeldGuard();
    if (!guard) {
        if (phase_ == Phase::guard) {
            Finish();
        }
    } else if (now_ >= recoverUntil_ && (phase_ != Phase::guard || move_->id != style_->neutral[Index(*guard)])) {
        StartNeutral(*guard);
    }
}

const Route* Combat::SelectRoute(Input input, bool arrival) const
{
    const Route* best = nullptr;
    for (const auto& [id, route] : catalog_.routes) {
        if (route.style != style_->id || route.from != move_->id || route.input != input) {
            continue;
        }
        if (route.requiresGear && !route.requiresGear->matches(gear_)) continue;
        if (arrival) {
            if (route.when != Condition::arrival) {
                continue;
            }
        } else if (route.when == Condition::guarded) {
            if (!guardContact_ || now_ - *guardContact_ < route.open || now_ - *guardContact_ > route.close) {
                continue;
            }
        } else {
            const Time elapsed = now_ - started_;
            // A button pressed inside the window remains valid on the
            // confirmation tick even if the queued hit crossed its close.
            const bool bufferedHit = route.when==Condition::hit && buffer_ &&
                buffer_->input==input && buffer_->pressed-started_>=route.open &&
                buffer_->pressed-started_<=route.close && now_-buffer_->pressed<=bufferMs_;
            if (elapsed < route.open || (elapsed > route.close && !bufferedHit) || !Matches(route.when, result_)) {
                continue;
            }
        }
        const auto rank = [&](const Route& option) {
            return std::pair{preferredRoutes_.contains(option.id), option.priority};
        };
        if (!best || rank(route) > rank(*best)) {
            best = &route;
        }
    }
    return best;
}

const MeleeLink* Combat::ReturnLink(const Route& route) const
{
    if (auto it=catalog_.landingReturns.find(route.id); it!=catalog_.landingReturns.end())
        return &it->second;
    const MeleeLink* best=nullptr;
    for (const auto& [id,link] : catalog_.meleeLinks) {
        if (link.style==style_->id && link.input==route.input && link.move==route.to &&
            (!link.requiresGear || link.requiresGear->matches(gear_)) &&
            (!best || link.priority>best->priority)) best=&link;
    }
    return best;
}

bool Combat::TryRoute(Input input)
{
    if (const auto* route = SelectRoute(input, false)) {
        // Keep a confirmed weapon combo through another landed limb move.
        // Never substitute a different move or borrow its return window.
        const auto* continuation=(linked_ || mixedChain_) && result_==Result::hit && !returnDeclined_ ?
            ReturnLink(*route) : nullptr;
        Start(catalog_.moves.at(route->to), route->input,continuation);
        return true;
    }
    return false;
}

bool Combat::SpendElapsed()
{
    if (phase_!=Phase::action && phase_!=Phase::pulling) return true;
    const auto through=std::min(now_-started_,move_->duration);
    if (through<=chargedThrough_) return true;
    const auto from=std::exchange(chargedThrough_,through);
    return host_.Spend(ActiveAction(),from,through,move_->duration);
}

void Combat::Advance(Time now)
{
    const Time previous=now_;
    now_ = std::max(now_, now);
    if (awaitingHit_) {
        const auto timing=host_.WeaponTiming();
        if (preHit_ && now_-preHit_->pressed>timing.buffer) preHit_.reset();
        const auto elapsed=now_-*awaitingHit_;
        // Replacers may keep IsAttacking active past 600 ms. Bound stuck
        // graphs, and never treat animation state alone as weapon contact.
        if (timing.windup ? elapsed>timing.windup :
            elapsed>600 && (elapsed>1800 || !host_.WeaponAnimating())) ClearMelee();
    }
    if (meleeHit_ && now_-*meleeHit_>longestMeleeWindow_) meleeHit_.reset();
    if (!SpendElapsed()) {
        if (phase_==Phase::pulling) host_.CancelPlayerPull(seq_);
        Finish(Exit::interrupt);
        buffer_.reset();
        UpdateGuard();
        return;
    }
    if (phase_ == Phase::pulling && now_ - started_ >= move_->duration) {
        host_.CancelPlayerPull(seq_);
        recoverUntil_ = now_ + move_->recovery;
        buffer_.reset();
        Finish();
    }
    // A pull keeps the latest strike for its arrival. Ordinary combo inputs age
    // out so a late press does not accidentally start a new attack after recovery.
    if (buffer_ && phase_ != Phase::pulling && now_ - buffer_->pressed > bufferMs_) {
        buffer_.reset();
    }
    if (phase_ == Phase::action) {
        const Time elapsed = now_ - started_;
        // Only poll after dispatch. Repeating ResolveStrike would hit twice.
        if (result_==Result::submitted && elapsed<move_->duration) {
            result_=host_.PollStrike({ActiveAction(),move_->reach,move_->value});
            if (result_==Result::hit && queuedReturn_ && now_-*queuedReturn_<=bufferMs_ &&
                host_.ResumeMelee()) {
                ReturnToWeapon();
                return;
            }
        }
        if (result_ == Result::pending && elapsed >= move_->startup) {
            result_ = Result::whiff;
            // A mesh can arrive just after the animation marker. Pending means
            // no impact yet. Bound retries by game time, never a frame count.
            const bool first=previous-started_<move_->startup;
            if (elapsed < move_->duration && (first || elapsed-move_->startup<=75)) {
                result_ = host_.ResolveStrike({ActiveAction(), move_->reach, move_->value});
                if (result_==Result::pending && elapsed-move_->startup>=75) result_=Result::whiff;
            }
        }
        if (elapsed < move_->duration && buffer_ && TryRoute(buffer_->input)) {
            buffer_.reset();
            return;
        }
        if (elapsed >= move_->duration) {
            Finish();
            buffer_.reset();
        }
    }
    if (phase_ == Phase::idle && buffer_ && now_ >= recoverUntil_) {
        const Input input = buffer_->input;
        buffer_.reset();
        StartNeutral(input);
    }
    UpdateGuard();
}
}


