#include "PassiveStats.h"
#include "Storm.h"
#include "FieldContact.h"
#include "FieldImpact.h"
#include "MaterialCatalog.h"
#include "SpellForms.h"
#include "Air.h"

#include "ArcPath.h"
#include "AstralRuntime.h"
#include "WeaveGrowth.h"
#include "Audio.h"
#include "BurgeoningGrowth.h"
#include "Config.h"
#include "Construct.h"
#include "ElectricCharge.h"
#include "Essence.h"
#include "HostOfChains.h"
#include "Kinetics.h"
#include "Liquid.h"
#include "MagneticTwister.h"
#include "Motion.h"
#include "Orbit.h"
#include "Overheat.h"
#include "Parts.h"
#include "Shadowphase.h"
#include "Spells.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "Wildmagic.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::Disaster { static void Attach(RE::Actor*,RE::SpellItem*); }
#include "SteelRain.inl"
#include "Disaster.inl"
namespace ARC::Thornblight {
    using P=RE::NiPoint3;
    bool Component(RE::Actor*,RE::SpellItem*,int,const P*);
    using namespace Disaster;
    static std::unordered_map<std::uint64_t,unsigned> props;
    // Papyrus can report a destruction off the simulation thread.
    static std::mutex breakLock;
    static std::unordered_set<unsigned> broken;
    void NotifyBreak(unsigned ref) {
        std::scoped_lock lock(breakLock);
        if(broken.size()<128)broken.insert(ref);
    }
    int WallState(std::uint64_t id) {
        auto it=props.find(id);
        if(it==props.end())return -1;
        if(!it->second)return 0;
        std::scoped_lock lock(breakLock);
        return broken.erase(it->second)?2:1;
    }
    void StressWall(std::uint64_t id,float damage) {
        auto it=props.find(id);
        if(it==props.end()||!it->second)return;
        auto* r=RE::TESForm::LookupByID<RE::TESObjectREFR>(it->second);
        if(r && Refs::Data(r)==id)(void)VmBridge::DamageConstruct(r,damage);
    }
    void RemoveProp(std::uint64_t id) {
        auto it=props.find(id);
        if(it==props.end())return;
        if(auto* r=RE::TESForm::LookupByID<RE::TESObjectREFR>(it->second); r && Refs::Data(r)==id)
            (void)Refs::Remove(r,r->GetBaseObject().get()==SFCF::Forms::ByEditorID("Arc_ACTI_DrivingSpine"));
        {std::scoped_lock lock(breakLock);broken.erase(it->second);}
        props.erase(it);
    }
    std::uint64_t Prop(RE::Actor* actor,int skill,P pos) {
        if(!Forms::Available())return 0;
        const bool wall=skill==4;
        const char* mesh=skill==8?"d2_fx_qr_bramble":Find("ThornQuillPack")->mesh;
        auto* base=wall?SFCF::Forms::ByEditorID("Arc_ACTI_DrivingSpine"):Forms::Find(owner,mesh);
        if(wall){
            if(!base || base->GetFormType()!=RE::FormType::kACTI)return 0;
        }else{
            if(!base){
                base=Forms::CreateNew(owner,RE::FormType::kSTAT,mesh,mesh);
                if(!Model(base,mesh))return 0;
            }
            if(base->GetFormType()!=RE::FormType::kSTAT)return 0;
            Forms::Touch(base);
        }
        Refs::Spot s;
        s.at=actor;s.usePosition=s.persistent=true;
        s.x=pos.x;s.y=pos.y;s.z=pos.z;s.rz=actor->GetAngleZ()*360.f/tau;s.scale=1.f;
        const auto id=++serial;
        props.emplace(id,0);
        if(!Refs::Place(owner,base,s,id,[id,wall](RE::TESObjectREFR* r){
            if(!r || Refs::Data(r)!=id){props.erase(id);return;}
            if(auto it=props.find(id);it!=props.end())it->second=r->GetFormID();
            else (void)Refs::Remove(r,wall);
        })){props.erase(id);return 0;}
        return id;
    }
    bool Ground(RE::Actor* actor,P& pos){return WorldRay::Ready() && Floor(actor,pos);}
    bool ClearShot(RE::Actor* actor,P from,P to){return Open(actor,from,to,.6f);}
    void Thorns(P at,int count,bool spores){
        for(int i=0;i<count;i++){
            auto dir=Bearing(tau*i/count);dir.z=.28f;
            Spray(at+dir*.35f,dir,spores?Mat::Mist:Mat::Gel,spores?2.f:7.f,3);
        }
    }
    void Dart(P from,P to){
        P dir=to-from;
        int steps=std::clamp(int(dir.Unitize()*1.5f),2,16);
        for(int i=0;i<steps;i++)Spray(from+(to-from)*(float(i)/steps),dir,Mat::Gel,7.f,1);
    }
}


namespace ARC::Storm
{
	namespace
	{
		bool          g_inited{ false };
		bool          g_haveImpact{ false };
		RE::NiPoint3  g_lastImpact{};

		RE::NiPoint3 g_lockPos{};
		float        g_lockLeft{ 0.0f };

		enum class Mode
		{
			Field,
			Seed,
			Channel
		};

		struct Debuff
		{
			float original{ 100.0f };
			float remaining{ 0.0f };
			bool  applied{ false };
		};

		struct StrikeTip {
			unsigned victim;
			RE::NiPoint3 sky;
			float damage;
			WeaveGrowth::Leader leader{};
		};
		struct Node
		{
			SpellForms::FieldContact contact;
			std::vector<StrikeTip> tips;
			RE::TESFormID caster{ 0 };
			RE::NiPoint3  pos{};
			float         radius{ 6.0f };  // metres
			float         remaining{ 6.0f };
			float         life0{ 6.0f };
			float         pulseWait{ 0.0f };
			float         arcane{ 0.0f };
			float         potential{ 0.0f };
			float         stored{ 0.0f };
			float         fatten{ 1.0f };
			std::uint32_t material{ 14 };
			std::uint32_t loopSound{ 0 };
			std::uint32_t pulseIndex{ 0 };
			std::uint32_t seed{ 1 };
			Mode          mode{ Mode::Field };
			bool          follow{ false };
			bool          invert{ false };
			bool          magnetize{ false };
			bool          phaseSkip{ false };
			bool          capacitor{ false };
			std::unordered_map<RE::TESFormID, Debuff> debuffs;
			std::unordered_map<RE::TESFormID, float>  cool;
		};

		std::vector<Node> g_fields;

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().StormEnabled();
		}

		[[nodiscard]] std::uint32_t Hash(std::uint32_t a_x)
		{
			a_x ^= a_x << 13;
			a_x ^= a_x >> 17;
			a_x ^= a_x << 5;
			return a_x ? a_x : 1u;
		}

		[[nodiscard]] float U01(std::uint32_t& a_seed)
		{
			a_seed = Hash(a_seed);
			return static_cast<float>(a_seed & 0xFFFFFFu) / 16777215.0f;
		}

		[[nodiscard]] Mode ParseMode(std::string_view a_raw)
		{
			std::string token;
			token.reserve(a_raw.size());
			for (const char c : a_raw) {
				token.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			if (token == "seed" || token == "detonate" || token == "burst") {
				return Mode::Seed;
			}
			if (token == "channel" || token == "follow" || token == "ride") {
				return Mode::Channel;
			}
			return Mode::Field;
		}

		[[nodiscard]] Mode LiveMode()
		{
			return ParseMode(Config::Get().StormCastMode());
		}

		[[nodiscard]] float ClampMetres(float a_metres)
		{
			return std::clamp(a_metres, 0.50f, 14.0f);
		}

		[[nodiscard]] float BaseRadius()
		{
			return ClampMetres(Config::Get().StormRadius());
		}

		[[nodiscard]] float BaseDuration()
		{
			return std::clamp(Config::Get().StormDuration(), 0.40f, 14.0f);
		}

		[[nodiscard]] float PulseInterval()
		{
			return std::clamp(Config::Get().StormPulseInterval(), 0.18f, 2.40f);
		}

		[[nodiscard]] float PulseDamage()
		{
			return std::clamp(Config::Get().StormPulseDamage(), 1.0f, 80.0f);
		}

		[[nodiscard]] std::uint32_t StrikeCount()
		{
			return std::clamp(Config::Get().StormStrikeCount(), 1u, 8u);
		}

		[[nodiscard]] float WindForce()
		{
			return ClampMetres(std::clamp(Config::Get().StormWindForce(), 0.20f, 6.0f));  // m/s
		}

		[[nodiscard]] float DebuffSlow()
		{
			return std::clamp(Config::Get().StormDebuffSlow(), 0.04f, 0.55f);
		}

		[[nodiscard]] float DebuffLife()
		{
			return std::clamp(Config::Get().StormDebuffDuration(), 0.40f, 6.0f);
		}

		[[nodiscard]] float ChaosVar()
		{
			return std::clamp(Config::Get().StormChaosVariance(), 0.0f, 0.60f);
		}

		[[nodiscard]] float HitCooldown()
		{
			return std::clamp(Config::Get().StormHitCooldown(), 0.08f, 1.20f);
		}

		[[nodiscard]] std::size_t MaxLive()
		{
			return std::max<std::size_t>(1, Config::Get().StormMaxLive());
		}

		[[nodiscard]] float EmitterFatten()
		{
			const float n = static_cast<float>(1u + Parts::Get().extraPellets);
			return std::sqrt(std::max(1.0f, n));
		}

		[[nodiscard]] bool RecentlyOpened(const RE::NiPoint3& a_pos)
		{
			if (g_lockLeft <= 0.0f) {
				return false;
			}
			const auto d = a_pos - g_lockPos;
			return d.SqrLength() <= (2.0f * 2.0f);  // metres
		}

		void MarkOpened(const RE::NiPoint3& a_pos)
		{
			g_lockPos = a_pos;
			g_lockLeft = 0.22f;
		}

		[[nodiscard]] bool HostileTo(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor || a_actor == a_caster || a_actor->IsDead()) {
				return false;
			}
			return a_actor->IsHostileToActor(a_caster);
		}

		[[nodiscard]] bool MayStrike(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor || a_actor->IsDead()) {
				return false;
			}
			if (a_actor == a_caster) {
				return Config::Get().StormHurtsCaster();
			}
			if (HostileTo(a_caster, a_actor)) {
				return true;
			}
			return Config::Get().StormRiskMode();
		}

		[[nodiscard]] std::uint32_t StormMat(std::uint32_t a_fallback)
		{
			if (a_fallback != 0) {
				return a_fallback;
			}
			return Construct::LastMaterial() ? Construct::LastMaterial() : 14u;
		}

		void RestoreDebuff(Node& a_node, RE::TESFormID a_id)
		{
			auto it = a_node.debuffs.find(a_id);
			if (it == a_node.debuffs.end() || !it->second.applied) {
				return;
			}
			auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_id);
			auto* av = RE::ActorValue::GetSingleton();
			if (actor && av && av->speedMult) {
				actor->SetActorValue(*av->speedMult, it->second.original);
			}
			it->second.applied = false;
		}

		void RestoreAll(Node& a_node)
		{
			for (auto& [id, _] : a_node.debuffs) {
				RestoreDebuff(a_node, id);
			}
			a_node.debuffs.clear();
			a_node.cool.clear();
			Audio::Release(a_node.loopSound);
		}

		void ApplySlow(Node& a_node, RE::Actor* a_actor)
		{
			if (!a_actor) {
				return;
			}
			auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->speedMult) {
				return;
			}
			const auto id = a_actor->GetFormID();
			auto& debuff = a_node.debuffs[id];
			if (!debuff.applied) {
				debuff.original = a_actor->GetActorValue(*av->speedMult);
				debuff.applied = true;
			}
			debuff.remaining = DebuffLife();
			const float keep = a_node.invert ? (1.0f + DebuffSlow()) : (1.0f - DebuffSlow());
			a_actor->SetActorValue(*av->speedMult, debuff.original * keep);
		}

		void AdvanceTips(Node& a_node,RE::Actor* caster,float seconds)
		{
			std::erase_if(a_node.tips,[&](StrikeTip& tip) {
				auto* victim=RE::TESForm::LookupByID<RE::Actor>(tip.victim);
				if(!MayStrike(caster,victim) || a_node.remaining<=0) return true;
				const auto at=victim->GetPosition();
				if(at.GetDistance(a_node.pos)>a_node.radius) return true;
				// Give even large storms time to cross their own diameter.
				if(!AstralFire::GrowOrb(tip.leader,caster,victim,tip.sky,2*a_node.radius+5,
					seconds,a_node.material,.72f,std::max(12.f,4*a_node.radius+10)))
					return !tip.leader.tip.target;
				VisualFx::OverlayBurst(at,a_node.material,.42f);
				Audio::Play("lightning_arc",at,false);
				const auto dmg=tip.damage;
				a_node.contact.Apply(caster, victim);
				Kinetics::ApplyDamage(victim, dmg);
				ApplySlow(a_node, victim);

				auto delta = at - a_node.pos;
				if (delta.Unitize() <= 0.0f) {
					delta = { 0.0f, 1.0f, 0.0f };
				}
				RE::NiPoint3 kick = {
					-delta.y * WindForce(),
					delta.x * WindForce(),
					WindForce() * 0.22f
				};
				if (a_node.magnetize || MagneticTwister::Encloses(at)) {
					kick = kick + ((a_node.pos - at) * 0.35f);
				}
				Motion::Push(victim, kick + Air::Flow(at));
				Kinetics::Track(victim, caster);
				a_node.cool[victim->GetFormID()] = HitCooldown();
				return true;
			});
		}

		void Gust(Node& a_node, RE::Actor* a_caster, float a_radiusMul, float a_damageMul)
		{
			if (!a_caster) {
				return;
			}
			const float radius = a_node.radius * a_radiusMul;
			const float dmg = (PulseDamage() * a_damageMul) + a_node.stored;
			const auto  bodies = Targeting::ActorsNearPoint(a_caster, a_node.pos, radius, nullptr);
			for (auto* actor : bodies) {
				if (!MayStrike(a_caster, actor)) {
					continue;
				}
				auto delta = actor->GetPosition() - a_node.pos;
				if (delta.Unitize() <= 0.0f) {
					delta = { 0.0f, 0.0f, 1.0f };
				}
				Kinetics::ApplyDamage(actor, dmg);
				Motion::Push(actor, delta * (WindForce() * 1.35f));
				Kinetics::Track(actor, a_caster);
			}
			VisualFx::OverlayBurst(a_node.pos, a_node.material, 1.15f);
			Audio::Play("field_burst", a_node.pos, false);
			Liquid::Stir(a_node.pos, radius, { 0.0f, 0.0f, 1.0f }, 110.0f);  // m/s
			a_node.stored = 0.0f;
		}

		void Pulse(Node& a_node, float)
		{
			auto* caster = a_node.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_node.caster) :
				Essence::PlayerActor();
			if (!caster) {
				return;
			}

			++a_node.pulseIndex;
			if (a_node.phaseSkip && (a_node.pulseIndex & 1u) == 0u) {
				return;
			}

			std::uint32_t rng = Hash(a_node.seed + a_node.pulseIndex * 2654435761u);
			const float   variance = ChaosVar() * (a_node.invert ? 1.65f : 1.0f);
			const float   intervalJitter = 1.0f + ((U01(rng) * 2.0f) - 1.0f) * variance;
			a_node.pulseWait = PulseInterval() * std::clamp(intervalJitter, 0.45f, 1.65f);

			std::uint32_t strikes = StrikeCount();
			strikes = static_cast<std::uint32_t>(
				std::round(static_cast<float>(strikes) * a_node.fatten));
			if (BurgeoningGrowth::Count() > 0) {
				strikes += 1;
			}
			strikes = std::clamp(strikes, 1u, 10u);

			const auto bodies = Targeting::ActorsNearPoint(caster, a_node.pos, a_node.radius, nullptr);
			std::vector<RE::Actor*> picks;
			picks.reserve(bodies.size());
			for (auto* actor : bodies) {
				if (!MayStrike(caster, actor)) {
					continue;
				}
				const auto id = actor->GetFormID();
				auto cool = a_node.cool.find(id);
				if (cool != a_node.cool.end() && cool->second > 0.0f) {
					continue;
				}
				picks.push_back(actor);
			}

			const float dmg = PulseDamage() * (0.85f + U01(rng) * 0.30f);
			std::uint32_t fired = 0;
			while (fired < strikes && !picks.empty()) {
				const auto idx = static_cast<std::size_t>(
					U01(rng) * static_cast<float>(picks.size()));
				auto* victim = picks[idx];
				picks.erase(picks.begin() + static_cast<std::ptrdiff_t>(idx));
				if (!victim) {
					continue;
				}

				if(a_node.tips.size()>=10) break;
				if(std::any_of(a_node.tips.begin(),a_node.tips.end(),[&](const auto& t){return t.victim==victim->GetFormID();})) continue;
				RE::NiPoint3 sky = a_node.pos;
				sky.x += (U01(rng) - 0.5f) * a_node.radius * 0.55f;
				sky.y += (U01(rng) - 0.5f) * a_node.radius * 0.55f;
				sky.z += 2.3f + U01(rng) * 1.15f;  // metres
				a_node.tips.push_back({victim->GetFormID(),sky,dmg});

				++fired;
			}

			if (fired == 0) {
				VisualFx::OverlayBurst(a_node.pos, a_node.material, 0.28f);
			}

			if (a_node.capacitor || ElectricCharge::Encloses(a_node.pos) ||
			    ElectricCharge::Count() > 0) {
				a_node.stored += PulseDamage() * 0.28f;
			}

			if (!a_node.contact.projectile) HostOfChains::TryProc(a_node.pos, "OnPulse");
			Liquid::Stir(a_node.pos, a_node.radius, { 0.26f, -0.17f, 0.4f }, 55.0f);  // m/s
			if (!a_node.contact.projectile) Triggers::RememberHit(a_node.pos);
		}

		void TickDebuffs(Node& a_node, float a_seconds)
		{
			std::vector<RE::TESFormID> done;
			for (auto& [id, debuff] : a_node.debuffs) {
				if (!debuff.applied) {
					continue;
				}
				debuff.remaining -= a_seconds;
				if (debuff.remaining <= 0.0f) {
					done.push_back(id);
				}
			}
			for (const auto id : done) {
				RestoreDebuff(a_node, id);
				a_node.debuffs.erase(id);
			}
			for (auto it = a_node.cool.begin(); it != a_node.cool.end();) {
				it->second -= a_seconds;
				if (it->second <= 0.0f) {
					it = a_node.cool.erase(it);
				} else {
					++it;
				}
			}
		}

		void TickNode(Node& a_node, float a_seconds)
		{
			a_node.remaining -= a_seconds;
			a_node.pulseWait -= a_seconds;
			TickDebuffs(a_node, a_seconds);

			auto* caster = a_node.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_node.caster) :
				Essence::PlayerActor();
			if (caster) {
				const float tax = std::max(0.0f, a_node.arcane) *
					Config::Get().StormEnergyCostMul() *
					Config::Get().StormAetherCostMod() * a_seconds;
				if (tax > 0.0f) {
					(void)Essence::Spend(caster, tax);
				}
				const float heat = Config::Get().StormInstabilityPerSecond() * a_seconds;
				if (heat > 0.0f) {
					(void)Overheat::Add(heat, 1.0f, false);
				}
			}

			AdvanceTips(a_node,caster,a_seconds);
			if (a_node.pulseWait <= 0.0f && a_node.remaining > 0.0f) {
				Pulse(a_node, a_seconds);
			}
		}

		void Announce(const RE::NiPoint3& a_pos, std::uint32_t a_mat)
		{
			VisualFx::OverlayBurst(a_pos, StormMat(a_mat), 0.92f);
			Audio::Play("field_open", a_pos, false);
			Triggers::RememberHit(a_pos);
		}
	}

	void Init()
	{
		SteelRain::Init();
		Disaster::Init();
		g_inited = true;
		g_haveImpact = false;
		g_fields.clear();
		g_lockLeft = 0.0f;
		(void)g_inited;
	}

	void Update(float a_seconds)
	{
		if (a_seconds > 0.0f && g_lockLeft > 0.0f) {
			g_lockLeft = std::max(0.0f, g_lockLeft - a_seconds);
		}
		if (a_seconds <= 0.0f) {
			return;
		}
		SteelRain::Update(a_seconds);
		Disaster::Update(a_seconds);
		for (auto it = g_fields.begin(); it != g_fields.end();) {
			TickNode(*it, a_seconds);
			if (it->remaining <= 0.0f) {
				auto* caster = it->caster ?
					RE::TESForm::LookupByID<RE::Actor>(it->caster) :
					Essence::PlayerActor();
				Gust(*it, caster, 1.20f, 1.60f);
				RestoreAll(*it);
				it = g_fields.erase(it);
			} else {
				++it;
			}
		}
	}

	bool SpellHasStorm(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kStormKeyword);
	}

	float ExtraInstability()
	{
		if (g_fields.empty()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().StormInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasStorm(spell)) {
				return std::max(0.0f, Config::Get().StormInstabilityGain());
			}
		}
		return 0.0f;
	}

	std::size_t Count()
	{
		// Other systems use Count as an electrical storm signal.
		return g_fields.size() + SteelRain::active.size();
	}

	static bool AtCapacity(bool incomingWeather=false)
	{
		// Count() includes Hailstorm, Steel Rain and ordinary storms.
		Disaster::FieldSlots slots{Count(),incomingWeather};
		for (const auto& cast:Disaster::active) slots.Include(*cast.plan.pattern);
		for (const auto& rain:SteelRain::active) slots.weather |= rain.hail;
		return slots.Full(MaxLive());
	}

	bool Encloses(const RE::NiPoint3& a_pos)
	{
		for (const auto& node : g_fields) {
			const auto d = a_pos - node.pos;
			if (d.SqrLength() <= node.radius * node.radius) {
				return true;
			}
		}
		return false;
	}

	float ProjectileSlow(const RE::NiPoint3& a_pos)
	{
		if (!Encloses(a_pos)) {
			return 1.0f;
		}
		return 1.0f - DebuffSlow();
	}

	bool OpenStorm(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential,
		std::uint32_t       a_material,
		bool                a_follow,
		float               a_fatten,
		RE::SpellItem*      a_spell)
	{
		if (!Enabled() || !a_caster) {
			return false;
		}
		Node node;
		node.contact.Bind(a_spell);
		if (!node.contact.Bound() && !a_follow && RecentlyOpened(a_pos)) {
			return true;
		}
		if (AtCapacity()) {
			return false;
		}

		const bool impact = node.contact.projectile;
		const Mode mode = impact ? Mode::Field : LiveMode();
		float fatten = a_fatten > 0.01f ? a_fatten : EmitterFatten();
		float radius = BaseRadius() * fatten * node.contact.radius;
		float life = BaseDuration() * node.contact.duration;
		if (BurgeoningGrowth::Count() > 0) {
			radius *= 1.20f;
			fatten *= 1.10f;
		}
		if (mode == Mode::Seed) {
			radius *= 0.55f;
			life *= 0.55f;
		}

		RE::NiPoint3 at = a_pos;
		if (!impact && !a_follow && Orbit::Wanted()) {
			std::uint32_t rng = Hash(a_caster->GetFormID() ^ static_cast<std::uint32_t>(at.x * 1190.0f));  // hash at ~cm resolution
			const float ang = U01(rng) * 6.2831853f;
			const float ring = radius * 0.38f;
			at.x += std::cos(ang) * ring;
			at.y += std::sin(ang) * ring;
			at.z += 0.26f;
		}

		const float tax = std::max(0.0f, a_arcane) *
			Config::Get().StormEnergyCostMul() *
			Config::Get().StormAetherCostMod();
		if (tax > 0.0f && !a_follow && !impact) {
			(void)Essence::Spend(a_caster, tax);
		}

		node.caster = a_caster->GetFormID();
		node.pos = at;
		node.radius = std::clamp(radius, 1.15f, 20.0f);  // metres
		node.remaining = life;
		node.life0 = life;
		node.contact.Prepare(life, std::max(PulseInterval(), HitCooldown()));
		node.pulseWait = 0.05f;
		node.arcane = std::max(0.0f, a_arcane);
		node.potential = std::max(0.0f, a_potential);
		node.fatten = fatten;
		node.material = StormMat(a_material);
		node.mode = mode;
		node.follow = a_follow || mode == Mode::Channel;
		node.invert = !impact && Wildmagic::Active();
		node.magnetize = MagneticTwister::Count() > 0;
		node.phaseSkip = (!impact && (Shadowphase::Active() || Shadowphase::Armed())) || Shadowphase::Count() > 0;
		node.capacitor = ElectricCharge::Count() > 0;
		node.seed = Hash(node.caster ^ static_cast<std::uint32_t>((at.x + at.y * 13.0f) * 100.0f));  // hash at cm resolution
		if (!a_follow) {
			node.loopSound = Audio::Play("field_loop", at, true);
		}
		g_fields.push_back(std::move(node));

		if (!a_follow) {
			MarkOpened(at);
			Announce(at, a_material);
			g_lastImpact = at;
			g_haveImpact = true;
			(void)Overheat::Add(6.0f, 1.0f, false);
		}
		return true;
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>*,
		std::string_view,
		const RE::NiPoint3*                a_origin)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		if (!Enabled()) {
			return false;
		}
		const auto traits = SpellForms::TraitsFor(a_spell);
		const bool paired = traits.paired.tuning.variant == "Storm";
		const auto tuning = paired ? traits.paired.tuning : SpellForms::TuningFor(a_spell, 'v');
		const auto variant = tuning.variant;
		if (tuning.projectileImpact) {
			if (!a_origin) return false;
            if (const auto* pattern=Disaster::Find(variant)) {
                if (pattern->Thorn()) return pattern->ThornImpact() && Thornblight::Component(
                    a_caster,a_spell,int(pattern->kind)-int(Disaster::Kind::Q0),a_origin);
                if (!pattern->Aura() && AtCapacity(true)) return false;
                return Disaster::Start(a_caster,a_spell,*pattern,*a_origin,-1,1,true);
            }
			const auto material = FLP::Catalog::Lookup(traits.impactMaterial).value_or(14u);
			if (variant == "SteelRain" || variant == "Hailstorm") {
				const bool hail = variant == "Hailstorm";
				return !AtCapacity(hail) && SteelRain::Start(a_caster, a_spell, *a_origin, material, hail);
			}
			return variant == "Storm" && OpenStorm(a_caster, *a_origin, paired ? traits.paired.cost : traits.impactCost, 0.f,
				material, false, 1.f, a_spell);
		}
		if (const auto* pattern = Disaster::Find(variant)) {
			if (pattern->Thorn()) return Thornblight::Component(a_caster,a_spell,
                int(pattern->kind)-int(Disaster::Kind::Q0),Spells::TriggerBranch()?a_origin:nullptr);
            if (!pattern->Aura() && AtCapacity(true)) return false;
			auto point = a_caster->GetPosition();
			if (Spells::TriggerBranch() && a_origin) point = *a_origin;
			else if (pattern->Aimed() && !WorldRay::AimPoint(a_caster,45.f,point)) return false;
			return Disaster::Start(a_caster,a_spell,*pattern,point);
		}
		// A placed field must use this cast's aim, never an earlier projectile hit.
		if (variant == "Hailstorm" && !Spells::TriggerBranch()) {
			RE::NiPoint3 point;
			if (AtCapacity(true) || !WorldRay::AimPoint(a_caster, 45.f, point)) return false;
			return SteelRain::Start(a_caster, a_spell, point, Construct::LastMaterial(), true);
		}
		if (!Spells::TriggerBranch()) {
			REX::WARN(
				"[Storm] '{}' is a spell trigger: it only fires from a hanging branch, not a root tap.",
				a_spell->GetFullName());
			return false;
		}

		if (variant == "SteelRain" || variant == "Hailstorm") {
			RE::NiPoint3 hit;
			if (AtCapacity(variant == "Hailstorm") || (!a_origin && !Triggers::LastHit(hit))) return false;
			return SteelRain::Start(a_caster, a_spell, a_origin ? *a_origin : hit, Construct::LastMaterial(), variant == "Hailstorm");
		}
		auto origin = a_caster->GetPosition();
		origin.z += 0.57f;  // metres
		if (a_origin) {
			origin = *a_origin;
			origin.z += 0.26f;
		} else {
			RE::NiPoint3 hit;
			if (Triggers::LastHit(hit)) {
				origin = hit;
				origin.z += 0.26f;
			}
		}

		const float fatten = std::sqrt(static_cast<float>(std::max(1u, a_projectiles)));
		return OpenStorm(
			a_caster,
			origin,
			Construct::LastCost(),
			0.0f,
			Construct::LastMaterial(),
			false,
			fatten, a_spell);
	}

	bool LastImpact(RE::NiPoint3& a_out)
	{
		if (!g_haveImpact) {
			return false;
		}
		a_out = g_lastImpact;
		return true;
	}

	float TotalPotential()
	{
		float sum = 0.0f;
		for (const auto& node : g_fields) {
			sum += node.potential;
		}
		return sum;
	}

	float DrainPotential(float a_fraction)
	{
		if (g_fields.empty() || a_fraction <= 0.0f) {
			return 0.0f;
		}
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float taken = 0.0f;
		for (auto& node : g_fields) {
			const float slice = node.potential * frac;
			node.potential -= slice;
			taken += slice;
		}
		return taken;
	}

	void Collapse()
	{
		SteelRain::Clear();
		Disaster::Clear();
		for (auto& node : g_fields) {
			auto* caster = node.caster ?
				RE::TESForm::LookupByID<RE::Actor>(node.caster) :
				Essence::PlayerActor();
			Gust(node, caster, 1.20f, 1.60f);
			RestoreAll(node);
		}
		g_fields.clear();
	}

	void Clear()
	{
		SteelRain::Clear();
		Disaster::Clear();
		for (auto& node : g_fields) {
			RestoreAll(node);
		}
		g_fields.clear();
		g_haveImpact = false;
		g_lockLeft = 0.0f;
	}
}
