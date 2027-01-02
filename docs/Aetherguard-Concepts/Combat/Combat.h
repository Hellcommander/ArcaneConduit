#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace aetherguard
{
using Time = std::int64_t; // active gameplay milliseconds
using Sequence = std::uint64_t;

enum class Side { left, right };
enum class Height { high, low };
enum class Input { highPunch, lowPunch, highKick, lowKick, highGuard, lowGuard, chain, count };
enum class Kind { strike, guard, lunge };
enum class Result { pending, whiff, blocked, hit, submitted };
enum class Condition { any, hit, blocked, whiff, arrival, guarded };
enum class Phase { idle, action, guard, pulling };
enum class Exit { complete, guardCancel, toMelee, interrupt };
enum class Swing { opener, followUp };
inline constexpr std::size_t inputCount = static_cast<std::size_t>(Input::count);

struct Move
{
    std::string id;
    Kind kind;
    std::string cue; // animation interface key, plus Side supplied separately
    Time startup;
    Time duration;   // total for strikes, timeout for lunge
    Time recovery;   // lunge arrival/abort recovery
    float reach;     // strike range or lunge acquisition range in metres
    float value;     // authored strike damage factor or lunge stop distance in metres
    Time cooldown;
};

struct Style
{
    std::string id;
    std::array<std::string, inputCount> neutral;
};

struct Combination {
    std::string left="empty",right="empty",feet="none",overlay="no";
    bool operator==(const Combination&) const = default;
    bool valid() const {
        auto hand=[](auto s) {
            for(auto name:{"*","empty","fist","knife","sword","impact","long","melee","ranged",
                           "whip","chain","flail","nunchaku","rope","shield"})
                if(s==name) return true;
            return false;
        };
        if(!hand(left) || !hand(right) ||
           !(feet=="*" || feet=="none" || feet=="left" || feet=="right" || feet=="both" || feet=="any") ||
           !(overlay=="*" || overlay=="yes" || overlay=="no")) return false;
        return true;
    }
    bool matches(const Combination& c) const {
        auto fits=[](std::string_view a,std::string_view b){return a=="*" || a==b;};
        return fits(left,c.left) && fits(right,c.right) && fits(overlay,c.overlay) &&
               (fits(feet,c.feet) || (feet=="any" && c.feet!="none"));
    }
    std::string key(std::string_view base) const {
        return "combo/"+std::string(left)+"/"+std::string(right)+"/"+std::string(feet)+"/"+
            std::string(overlay)+"/"+std::string(base);
    }
};
struct Route
{
    std::string id;
    std::string style;
    std::string from;
    Input input;
    std::string to;
    Time open;
    Time close;
    Condition when;
    int priority;
    std::optional<Combination> requiresGear{};
};

// A native swing owns its hit and cost. This row links a confirmed hit
// to an authored limb move and back to a fresh native swing.
struct MeleeLink
{
    std::string id,style;
    Input input;
    std::string move;
    Time afterHit,returnOpen,returnClose;
    int priority;
    std::optional<Combination> requiresGear{};
};

struct Weapon
{
    std::string plugin;
    std::uint32_t localForm;
    std::string style;
    Side side;
};

struct Reaction
{
    std::string id; // triggering move, one optional response per strike
    std::string cue;
    Time frames;
    float minimum;
    float maximum;
    float clearance;
};

enum class Slot { fist, foot, primary, overlay };
enum class Grip { automatic, generic, knife, sword, impact, longWeapon };
inline constexpr std::array<std::string_view,6> gripTags{"","","Knife","Sword","Impact","Long"};

// WEAP.WGEN type is shared by full, small, medium and runtime forms.
inline Grip ResolveGrip(std::uint32_t type, Grip requested=Grip::automatic)
{
    if (requested!=Grip::automatic) return requested;
    switch (type) {
    case 1: return Grip::sword;
    case 2: return Grip::knife;
    case 3: case 4: return Grip::impact;
    case 5: case 6: case 8: return Grip::longWeapon;
    default: return Grip::generic;
    }
}
struct SwingTiming
{
    // Zero follows the native graph after the normal 600 ms windup.
    Time windup{}, buffer{190};
};

struct Loadout
{
    std::string id;
    Slot slot;
    std::string provider; // plugin or DynamicForms owner
    std::string key;      // named dynamic record, empty for a plugin form
    std::uint32_t local;
    Side side;
    std::string style;
    Grip grip{Grip::automatic};
    std::string opener{"MeleeAttack01"}, followUp{"MeleeAttack02"};
    SwingTiming timing{};
};

struct Catalog
{
    std::map<std::string, Move, std::less<>> moves;
    std::map<std::string, Style, std::less<>> styles;
    std::map<std::string, Route, std::less<>> routes;
    std::map<std::string, MeleeLink, std::less<>> meleeLinks;
    // Keyed by arrival route. These never open a combo from a weapon hit.
    std::map<std::string, MeleeLink, std::less<>> landingReturns;
    std::map<std::string, Reaction, std::less<>> reactions;
    std::map<std::string, Loadout, std::less<>> loadouts;
    std::map<std::string, float, std::less<>> costs;
    std::multimap<std::string, std::pair<Time,Time>, std::less<>> guardCancels;
    [[nodiscard]] float Cost(std::string_view id) const
    {
        const auto it=costs.find(id);
        return it==costs.end() ? 1.f : it->second;
    }
    std::vector<Weapon> weapons;
    std::vector<std::string> diagnostics;
    [[nodiscard]] const Weapon* FindWeapon(std::string_view plugin, std::uint32_t localForm) const;
    [[nodiscard]] static Catalog Load(const std::filesystem::path& directory);
};

struct Action
{
    Sequence sequence;
    std::string_view move;
    std::string_view cue;
    Side side;
    bool fromMelee{};
    bool mixedChain{}; // paired launch or first strike at the end of a pull
};

// tools/aetherguard/graphs.py binds linked entries to separate transition
// clips. Their ordinary completion events match the neutral equivalents.
inline std::string GraphEvent(Action action, bool boot, std::optional<Exit> exit = {},
                              Grip grip=Grip::generic, bool freeArm=false)
{
    if (exit == Exit::guardCancel) return "Aetherguard_GuardCancel";
    if (exit == Exit::toMelee) return "Aetherguard_ToMelee";
    if (exit == Exit::interrupt) return "Aetherguard_Interrupt";
    std::string name = action.mixedChain ? "Aetherguard_Chain_" : boot ? "Aetherguard_Boot_" :
        freeArm && !action.fromMelee ? "Aetherguard_Free_" : "Aetherguard_";
    name += action.side == Side::left ? "L_" : "R_";
    name += action.cue;
    if (exit) name += "_End";
    else if (action.fromMelee && !action.mixedChain) {
        name += "_FromMelee";
        name += gripTags[static_cast<std::size_t>(grip)];
    }
    return name;
}

struct Strike
{
    Action action;
    float reach;
    float damageFactor;
};

struct Lunge
{
    Action action;
    Time timeout;
    float range;
    float stopDistance;
};

// Frame four of the mixed launch at 30 Hz. Use only the part of the
// current tick after the gauntlet has reached its braced pose.
inline constexpr Time mixedLaunchMs=134;
inline float PullSeconds(Time age,float elapsed,bool mixed)
{
    if (!mixed) return elapsed;
    if (age<=mixedLaunchMs) return 0.f;
    const float available=static_cast<float>(age-mixedLaunchMs)*.001f;
    return elapsed<available ? elapsed : available;
}

// Callbacks run on the caller's gameplay thread. Post asynchronous lunge results
// after the callback returns. The host owns equipment, animation, collision and hits.
struct Host
{
    virtual ~Host() = default;
    // False means the graph rejected this start. No hit, spend or travel.
    virtual bool OnActionStarted(Action action) = 0;
    virtual void OnActionEnded(Action action, Exit reason) = 0;
    // Quote the limb cost. A decline leaves the current action alone.
    virtual bool BeginStrike(Action, Input) { return true; }
    // Elapsed gameplay time, not render frames. Charge only [from,to).
    virtual bool Spend(Action, Time, Time, Time) { return true; }
    // NPCs can request one native follow-up. Player input already goes to the game.
    virtual bool RequestMelee(Swing) { return false; }
    virtual SwingTiming WeaponTiming() const { return {}; }
    virtual bool WeaponAnimating() const { return false; }
    virtual bool PairedMelee(Side) const { return false; }
    virtual Result ResolveStrike(const Strike& strike) = 0;
    virtual Result PollStrike(const Strike&) { return Result::whiff; }
    // Only a host that captured primary input should start a new animation.
    virtual bool ResumeMelee() { return true; }
    virtual bool BeginPlayerPull(const Lunge& lunge) = 0;
    virtual void CancelPlayerPull(Sequence sequence) = 0;
};

class Combat
{
public:
    Combat(const Catalog& catalog, Host& host) : catalog_(catalog), host_(host) {}
    Combat(const Combat&) = delete;
    Combat& operator=(const Combat&) = delete;

    // Set the equipped style and the limb side once the world/equipment are valid.
    // Empty style tears down the current action, held inputs, and pending follow-up.
    bool Equip(std::string_view style, Side side, Time now, Combination gear={});
    bool EquipWeapon(std::string_view plugin, std::uint32_t localForm, Time now);
    void Interrupt(Time now);
    void Press(Input input, Time now);
    // Choose a side for the next accepted NPC action without re-equipping
    // the style or changing the outgoing animation's side.
    void PressOnSide(Input input, Side side, Time now);
    [[nodiscard]] Side ActionSide() const { return side_; }
    void Release(Input input, Time now);
    void Tick(Time now);
    void MeleeContact(Time now);
    bool MeleePressed(Time now);
    bool TryNpcMelee();
    [[nodiscard]] bool LinkedStrike() const { return linked_!=nullptr; }
    [[nodiscard]] bool CanMeleeReturn() const;
    [[nodiscard]] bool WaitingForMelee() const { return awaitingHit_.has_value(); }
    [[nodiscard]] bool HasMeleeOpening() const { return meleeHit_.has_value(); }
    void LungeFinished(Sequence sequence, bool arrived, Time now);
    bool PreferRoute(std::string_view routeId, bool preferred = true);
    [[nodiscard]] bool CanGuardCancel(Time now) const;
    // Read the controller after Tick. Only expose a follow-up when its real
    // route, outcome and input window permit it. No speculative input buffer.
    [[nodiscard]] const Move* StrikeOption(Input input) const;
    [[nodiscard]] float RemainingFraction() const;
    [[nodiscard]] bool PendingStrike() const { return phase_==Phase::action && result_==Result::pending; }
    [[nodiscard]] bool Guarding(Height height) const { return GuardCovers(side_,height); }

    // Contact side and height are measured in the defender's frame by the host.
    [[nodiscard]] bool GuardCovers(Side contactSide, Height contactHeight) const;
    // Report a resolved block against this guard action to open a manual counter.
    bool ConfirmGuard(Sequence sequence, Side contactSide, Height contactHeight, Time now);
    [[nodiscard]] Phase GetPhase() const { return phase_; }
    [[nodiscard]] std::string_view ActiveMove() const { return move_ ? move_->id : std::string_view{}; }

private:
    struct Buffered { Input input; Time pressed; };
    static constexpr Time bufferMs_ = 190;

    [[nodiscard]] Action ActiveAction() const;
    void Start(const Move& move, Input input, const MeleeLink* entry = nullptr, bool arriving=false);
    void StartNeutral(Input input);
    void Finish(Exit reason = Exit::complete);
    void Reset();
    void UpdateGuard();
    void Advance(Time now);
    bool SpendElapsed();
    const MeleeLink* Entry(Input input) const;
    const MeleeLink* ReturnLink(const Route& route) const;
    void ClearMelee();
    void ReturnToWeapon();
    bool TryRoute(Input input);
    [[nodiscard]] const Route* SelectRoute(Input input, bool arrival) const;
    [[nodiscard]] std::optional<Input> HeldGuard() const;

    const Catalog& catalog_;
    Host& host_;
    const Style* style_{};
    const Move* move_{};
    Side side_{Side::right};
    Combination gear_{};
    std::optional<Side> requestedSide_;
    Phase phase_{Phase::idle};
    Sequence seq_{};
    Sequence lastSequence_{};
    Time now_{};
    Time started_{};
    Time chargedThrough_{};
    Time chainReady_{};
    Time recoverUntil_{};
    Result result_{Result::pending};
    std::optional<Time> guardContact_;
    const MeleeLink* linked_{};
    bool returnDeclined_{};
    bool mixedChain_{};
    std::array<Time,4> meleeWindows_{};
    Time longestMeleeWindow_{};
    std::optional<Time> meleeHit_,awaitingHit_;
    std::optional<Time> queuedReturn_;
    std::optional<Buffered> preHit_;
    std::optional<Buffered> buffer_;
    std::array<bool, inputCount> held_{};
    std::optional<Input> lastGuard_;
    std::set<std::string, std::less<>> preferredRoutes_;
};
}


