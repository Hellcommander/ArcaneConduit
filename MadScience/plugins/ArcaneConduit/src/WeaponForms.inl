// Included inside ARC::ConduitVisuals' anonymous namespace.
// Inventory reads belong on the equip bus. Only the visual tick owns these poses.
using Kit = ConduitClone::WeaponForm;
std::atomic<Kit> g_requestedKit{ Kit::Standard };
Kit g_visibleKit = Kit::Standard;
std::atomic<Kit> g_requestedLeft{ Kit::Standard };
Kit g_visibleLeft = Kit::Standard;
Arc7::Motion g_sling[2];
float g_indexAngle = 0.f;
float g_indexLeft = 0.f;
float g_recoilAge = 1.f;
bool g_kitFired = false;

float KitSmooth(float t)
{
    t = std::clamp(t,0.f,1.f);
    return t*t*(3.f-2.f*t);
}
float KitStroke(float age,float peak,float end)
{
    return age<peak ? KitSmooth(age/peak) : 1.f-KitSmooth((age-peak)/(end-peak));
}
struct KitPose
{
    RE::NiPointer<RE::NiAVObject> object;
    RE::NiPoint3 position;
    RE::NiMatrix3 rotation;
    float scale;
    bool hidden;
    explicit KitPose(RE::NiAVObject* o) :
        object(o), position(o->local.translate), rotation(o->local.rotate),
        scale(o->local.scale), hidden((o->flags & 1) != 0) {}
    void Show(bool visible) const
    {
        if (visible) object->flags &= ~std::uint64_t{1};
        else object->flags |= 1;
    }
    void Restore() const
    {
        Show(!hidden);
        object->local.translate = position;
        object->local.rotate = rotation;
        object->local.scale = scale;
    }
    void Turn(float angle, RE::NiPoint3 axis) const
    {
        RE::NiQuaternion q;
        q.FromAngleAxis(angle, axis);
        RE::NiMatrix3 r;
        q.ToMatrix(r);
        object->local.rotate = rotation * r;
    }
};
struct KitRig
{
    std::vector<KitPose> stock, moving;
    std::optional<KitPose> muzzlePose;
    // The actor root can survive a weapon rebuild or workbench refit.
    // Retain the frame for identity only, never write a pose through it.
    RE::NiPointer<RE::NiAVObject> frame{};
    static RE::NiAVObject* Frame(RE::NiAVObject* root, bool left=false)
    {
        static const RE::BSFixedString weapon{"Weapon"};
        static const RE::BSFixedString stockFrame{"ArcStock_frame"};
        static const RE::BSFixedString off{"WeaponLeft"};
        auto* hand = root ? root->GetObjectByName(left ? off : weapon) : nullptr;
        return hand ? hand->GetObjectByName(stockFrame) : nullptr;
    }
    RE::NiPoint3 tip{};
    void Clear()
    {
        for (const auto& p : stock) p.Show(!p.hidden);
        for (const auto& p : moving) p.Restore();
        if (muzzlePose) muzzlePose->Restore();
        muzzlePose.reset();
        stock.clear();
        moving.clear();
        frame = RE::NiPointer<RE::NiAVObject>{};
    }
    void Bind(RE::NiAVObject* root, Kit form, bool left=false)
    {
        Clear();
        frame = RE::NiPointer<RE::NiAVObject>(Frame(root,left));
        if (!root || form == Kit::Standard) return;
        const char* group = form == Kit::Sling ? "ArcKit_sling" :
            form == Kit::SMG ? "ArcKit_smg" :
            form == Kit::Launcher ? "ArcKit_launcher" :
            form == Kit::Bow ? "ArcKit_bow" : "ArcKit_forearm";
        static const RE::BSFixedString handName{"Weapon"};
        static const RE::BSFixedString off{"WeaponLeft"};
        auto* hand = root->GetObjectByName(left ? off : handName);
        if (!hand) return;
        if (!frame || !frame->parent) return;
        // Live NIF has a direct marker and variant sibling beside ArcStock_frame.
        // A recursive search may instead find a barrel attachment's muzzle.
        RE::NiAVObject* kit=nullptr;
        RE::NiAVObject* marker=nullptr;
        for (auto& child : frame->parent->Children()) {
            if (!child) continue;
            const auto key=NodeName(child.get());
            if (key==group) kit=child.get();
            else if (child->name == RE::BSFixedString{"ProjectileNode"}) marker=child.get();
        }
        // The assembled weapon may consume or reparent its generic marker.
        // Only move a sibling in spine space. The authored exit drives Muzzle.
        if (!kit) {
            REX::WARN("[ConduitVisuals] {} missing from stock spine",group);
            return;
        }
        auto* exit = kit->GetObjectByName(RE::BSFixedString{(std::string(group)+"_ProjectileNode").c_str()});
        if (!exit) {
            REX::WARN("[ConduitVisuals] {} missing authored exit",group);
            return;
        }
        // The forearm exit inherits the reciprocating barrel's rest offset.
        tip = exit->local.translate;
        if (exit->parent != kit) {
            if (!exit->parent || exit->parent->parent != kit) return;
            tip = tip + exit->parent->local.translate;
        }
        auto findStock = [&](auto&& self, RE::NiAVObject* obj, int depth) -> void {
            if (!obj || depth > 48) return;
            auto key = NodeName(obj);
            if (key.starts_with("ArcKit_")) return;
            if (key.starts_with("ArcStock_")) {
                stock.emplace_back(obj);
                return;
            }
            if (auto* node = obj->GetAsNiNode())
                for (auto& ch : node->Children()) self(self,ch.get(),depth+1);
        };
        findStock(findStock,frame->parent,0);
        if (stock.empty()) return;
        moving.emplace_back(kit);
        if (marker) muzzlePose.emplace(marker);
        if (auto* node = kit->GetAsNiNode())
            for (auto& ch : node->Children())
                if (ch && ch->GetAsNiNode()) moving.emplace_back(ch.get());
        REX::INFO("[ConduitVisuals] bound {} over {} stock groups (hand={}, sibling muzzle={})",group,stock.size(),left?"left":"right",marker!=nullptr);
    }
    void Tick(Kit form, float recoil, float draw, bool left=false)
    {
        if (moving.empty()) return;
        for (auto& p : stock) p.Show(false);
        moving.front().Show(true);
        auto muzzle = tip;
        const float age = g_recoilAge;
        const float ram = -.034f*KitStroke(age,.055f,.225f);
        const float arm = .012f*draw-.022f*recoil;
        for (std::size_t i=1; i<moving.size(); ++i) {
            auto& p = moving[i];
            auto& pose = p.object->local;
            const auto name = NodeName(p.object.get());
            if (form == Kit::Sling) {
                const auto& m = g_sling[left];
                const auto cycle = Arc7::Sample(m.age, m.equippedTime);
                const float pull = cycle.pull;
                const float hover = .0028f*std::sin(m.phase)*cycle.crystal;
                const float handed = left ? -1.f : 1.f;
                if (name.ends_with("_Gem") || name.ends_with("_Halo")) {
                    pose.translate.z = p.position.z + hover;
                    pose.translate.y = p.position.y - pull;
                    // The native missile owns the crystal from the init event through drum feed.
                    pose.scale = p.scale * (.001f + .999f*(m.age < .084f ? 0.f : cycle.crystal));
                    const float spin = handed*(m.phase + cycle.spin);
                    p.Turn(name.ends_with("_Gem") ? spin : -2.f*spin,{0,0,1});
                } else if (name.ends_with("_CordA") || name.ends_with("_CordB")) {
                    const float sign = name.ends_with("_CordA") ? 1.f : -1.f;
                    const float half = .036f + cycle.spread - sign*hover;
                    pose.translate.z = p.position.z + sign*cycle.spread;
                    pose.scale = p.scale*std::hypot(half,pull)/.036f*Arc7::CordFraction(m.age);
                    p.Turn(-sign*std::atan2(pull,half),{1,0,0});
                } else if (name.ends_with("_Piston")) {
                    pose.translate.y = p.position.y + cycle.piston;
                } else if (name.ends_with("_Carousel")) {
                    p.Turn(handed*m.angle,{0,1,0});
                } else if (name.ends_with("_Upper") || name.ends_with("_Lower")) {
                    pose.translate.z = p.position.z + (name.ends_with("_Upper") ? cycle.spread : -cycle.spread);
                }
            } else if (name.ends_with("_ReleaseFlux")) {
                // A broken ring of luminous inserts follows the bore or nock.
                // Use the existing discharge clock. Never advance it per camera.
                const float pulse = KitStroke(age,.034f,.214f);
                const float prime = std::clamp(draw,0.f,1.f);
                const bool bow = form == Kit::Bow;
                const bool drum = form == Kit::Launcher;
                const float drive = std::max(prime,pulse);
                pose.translate = p.position;
                pose.scale = p.scale * (1.f + (bow ? .26f : .085f)*drive);
                p.Turn((drum ? g_indexAngle : 0.f) + .57f*prime + .88f*pulse,{0,1,0});
                if (drum) {
                    pose.translate.y += .52f*ram;
                } else if (bow) {
                    p.Show(drive > .025f);
                    pose.translate.y += .026f*pulse;
                } else {
                    if (form == Kit::Forearm) pose.translate.y += arm;
                    pose.translate.y += .017f*pulse;
                }
            } else if (name.ends_with("_Cycle")) {
                const float offset = form == Kit::Forearm ? arm :
                    -.019f*KitStroke(age,.028f,.112f) + .002f*KitStroke(age-.11f,.014f,.046f);
                pose.translate.y = p.position.y + offset;
                if (form == Kit::Forearm) muzzle.y += offset;
            } else if (name.starts_with("ArcKit_smg_Ring") || name.ends_with("_Sleeve")) {
                // Rings converge against the barrel as the upper slide kicks back.
                const float delay = name.ends_with("_Sleeve") ? 0.f : .009f * float('2'-name.back());
                const float load = KitStroke(age-delay,.045f,.139f);
                const float index = name.ends_with("_Sleeve") ? 0.f : float(name.back()-'1');
                pose.translate.y = p.position.y + load*(.008f-.005f*index);
            } else if (name.ends_with("_Ram")) {
                pose.translate.y = p.position.y + ram;
                muzzle.y += ram;
            } else if (name.ends_with("_Drum_index")) {
                p.Turn(g_indexAngle,{0,1,0});
                pose.translate.y = p.position.y - .009f*KitStroke(age,.08f,.31f)
                    + .0015f*KitStroke(age-.265f,.052f,.139f);
            } else if (name.starts_with("ArcKit_forearm_Fin")) {
                // Back-to-front vent wave. Each scale pivots at its upper edge.
                const float delay = .035f*float('3'-name.back());
                const float open = std::max(.45f*draw,KitStroke(age-delay,.065f,.34f));
                p.Turn((p.position.x>0 ? -1.f : 1.f)*open*.59f,{0,1,0});
            } else if (name.starts_with("ArcKit_bow_")) {
                const float side = p.position.z > 0 ? 1.f : -1.f;
                const float pull = draw*.208f*1.68f;
                if (name.ends_with("_Arrow")) {
                    // Aim the nocked shaft through the shelf at every draw length.
                    p.Show(draw>.025f && age>.16f);
                    pose.translate.y = p.position.y - pull;
                    const float rise = tip.z - p.position.z;
                    const float lateral = tip.x - p.position.x;
                    const float radial = std::hypot(rise,lateral);
                    if (radial>1e-5f) p.Turn(std::atan2(radial,tip.y-pose.translate.y),
                        {rise/radial,0.f,-lateral/radial});
                } else if (name.starts_with("ArcKit_bow_Cam")) {
                    p.Turn(side*draw*1.4f,{1,0,0});
                } else if (name.starts_with("ArcKit_bow_Energy_string")) {
                    constexpr float half = .389f*1.68f;
                    pose.translate.y = p.position.y - .5f*pull;
                    pose.scale = p.scale*std::hypot(half,pull)/half;
                    p.Turn(-side*std::atan2(pull,half),{1,0,0});
                }
            }
        }
        if (muzzlePose) muzzlePose->object->local.translate = muzzle;
    }
};
KitRig g_bodyKit, g_viewKit, g_leftBody, g_leftView;
float g_bowDraw = 0.f;
float g_releaseDraw = 0.f;
void ResetKitMotion()
{
    g_indexAngle = g_indexLeft = 0.f;
    g_bowDraw = g_releaseDraw = 0.f;
    g_recoilAge = 1.f;
}
void ClearKits()
{
    g_bodyKit.Clear();
    g_viewKit.Clear();
    g_leftBody.Clear();
    g_leftView.Clear();
    g_visibleLeft = Kit::Standard;
    g_visibleKit = Kit::Standard;
    ResetKitMotion();
    for(unsigned h=0;h<2;++h)g_sling[h].Tick(0.f,Arc7::shots[h].load(),false);
    g_kitFired = false;
}
void DriveKits(float dt)
{
    constexpr float notch = .785398163f;
    if (g_kitFired) {
        g_recoilAge = 0.f;
        if (g_visibleKit == Kit::Launcher) g_indexLeft += notch;
        g_releaseDraw = std::max(g_bowDraw,.23f);
        g_kitFired = false;
    }
    const float start = g_recoilAge;
    g_recoilAge = std::min(1.f,start+dt);
    // Unlock after the barrel kicks. Retain outstanding travel on rapid shots.
    // Recoil age saturates at one second. The drum can still have queued
    // travel after a fast volley, so only subtract the initial unlock delay.
    const float travelTime = std::max(0.f,dt-std::max(0.f,.075f-start));
    const float step = std::min(g_indexLeft,travelTime*notch/.235f);
    g_indexLeft -= step;
    g_indexAngle = std::fmod(g_indexAngle+step,6.28318531f);
    const float kick = KitStroke(g_recoilAge,.065f,.32f);
    float draw = std::clamp(g_charge,0.f,1.f);
    if (g_visibleKit == Kit::Bow) {
        if (g_recoilAge < .16f) {
            const float t = g_recoilAge;
            g_bowDraw = g_releaseDraw*(1.f-KitSmooth(t/.056f)) -
                .085f*KitStroke(t-.056f,.022f,.052f) + .024f*KitStroke(t-.108f,.016f,.052f);
        } else {
            g_bowDraw += (draw-g_bowDraw)*(1.f-std::exp(-22.f*dt));
        }
        draw = g_bowDraw;
    }
    g_sling[0].Tick(dt,Arc7::shots[0].load(),g_visibleKit == Kit::Sling);
    g_sling[1].Tick(dt,Arc7::shots[1].load(),g_visibleLeft == Kit::Sling);
    g_leftBody.Tick(g_visibleLeft,0,0,true);
    g_leftView.Tick(g_visibleLeft,0,0,true);
    g_bodyKit.Tick(g_visibleKit,kick,draw);
    g_viewKit.Tick(g_visibleKit,kick,draw);
}
