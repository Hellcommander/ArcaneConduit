#include "PassiveStats.h"
#include "RiftVisuals.h"
#include "Field.h"
#include "VoidMagic.h"
#include "Sanguimancy.h"
#include "WorldRay.h"
#include "LiveProjectile.h"
#include "RE/A/ActorValues.h"
#include "SpellArt.h"
#include "Essence.h"
#include <random>
#include "RiftCompression.h"
#include "Kinetics.h"
#include "Motion.h"
#include "SpellForms.h"
#include "SpellCraft.h"
#include "FieldContact.h"
#include "DimRift.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Host.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Forking.h"
#include "GravityMatrix.h"
#include "Liquid.h"
#include "PlaceAim.h"
#include "MaterialFx.h"
#include "PlanetContext.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"
#include "GridSummon.h"
#include "Vortex.h"

#include "MaterialCatalog.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace ARC::Field
{
	namespace
	{
		// A standing zone.
		//
		// Held by FormID like everything else that outlives a frame, so a cell
		// change or a save load turns into a failed lookup rather than a
		// dangling read.
		struct Zone
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			float                      radius{ 0.0f };
			float                      compressionStart{ 0.0f };
            int compressionPulses{};
            VoidMagic::Kind fold{};
            int surge{}, convergence{}, extra{}, harvest{}, seedDamage{};
            float capLife{10.f},drain{};
            bool mend{}, reaction{}, empowered{}, power{}, choir{}, eternal{};
            RE::TESObjectCELL* foldCell{};
            bool strip{}, echo{}, spread{}, affinity{};
            bool ward{},hunger{},criticalPoison{};
            float expose{};
            Passive::Mask bloodMods{};
            std::string sporeShot;
            SpellArt::Ticket foldArt{};
            bool tear{}, horizon{}, impact{};
            SpellForms::FieldContact slow;
            float slowDelay{};
            SpellForms::FieldContact contact;
			float                      remaining{ 0.0f };
			// Time since the payload last ticked. Kept per zone rather than
			// globally so two fields placed a moment apart do not sync up.
			float sinceTick{ 0.0f };
			float pull{ 0.0f };
			std::uint32_t loopSound{ 0 };
			std::uint32_t material{ 14 };
			float         life0{ 0.0f };
			float         arcane{ 0.0f };
			std::uint32_t hydraGen{ 0 };
			bool          hydraGrew{ false };
			std::uint32_t clusterBombGen{ 0 };
			bool          clusterBombGrew{ false };
			std::uint32_t forkingGen{ 0 };
			bool          forkingGrew{ false };
		};

		std::vector<Zone> g_zones;
		std::vector<Zone> g_pending;
        std::unordered_map<RE::TESFormID,VoidMagic::Corrosion> corrosion;
#include "DeathCaps.inl"
        std::unordered_map<std::uint64_t,Sanguimancy::Vessel> vessels;
#include "BloodEffects.inl"
        void BloodHit(Zone& zone,RE::Actor* caster,RE::Actor* v) {
            if (!v || v->IsDead() || v->parentCell!=caster->parentCell) return;
            auto* av=RE::ActorValue::GetSingleton();
            if (!av || !av->health) return;
            auto has=[&](int id){return Passive::Rank(caster,zone.bloodMods,id)>0;};
            auto& vessel=vessels[(std::uint64_t(zone.caster)<<32)|v->GetFormID()];
            const bool dump=zone.fold==VKind::Dump;
            const float before=v->GetActorValue(*av->health);
            auto& h=hearts[zone.caster];
            float direct=zone.drain+((dump || zone.fold==VKind::Spike)?2.f*vessel.pressure:0.f);
            if (vessel.exposure>0) direct*=1.15f;
            if (has(Passive::SgmBurst)) {
                direct+=3.f*vessel.pressure;
                if (!dump) vessel.pressure=0;
            }
            if (before<.5f*v->GetPermanentActorValue(*av->health)) {
                if (has(Passive::SgmExecute)) direct*=1.1f;
                if (has(Passive::SgmShallow)) direct*=1.05f;
            }
            if (has(Passive::SgmExecute) && Chance(10)) direct*=2;
            if (vessel.bleed && has(Passive::SgmFeedback) && Chance(1)) direct*=2;
            const float ratio=.5f+.3f*has(Passive::SgmTap)+.3f*has(Passive::SgmChain)+
                .5f*has(Passive::SgmPierce)+.9f*has(Passive::SgmJump);
            const int wounds=int(std::clamp(direct*ratio+4*has(Passive::SgmTap)+has(Passive::SgmChain)+
                6*has(Passive::SgmCut),0.f,100.f));
            if (has(Passive::SgmJump)) direct=std::max(0.f,.3f*direct-1);
            auto hit=vessel.Strike(direct,wounds,dump,1+(zone.fold==VKind::HypertensiveField)+has(Passive::SgmTick));
            if (has(Passive::SgmOrgan)) vessel.exposure=6;
            if (zone.fold==VKind::BloodPuppetry) {
                vessel.beats=3;
                vessel.pulse=1;
                vessel.recoil=direct*.5f;
            }
            if (zone.fold==VKind::SanguineCorruption) {
                h.puppet=v->GetFormID();
                h.control=has(Passive::SgmAscension)?20.f:8.f;
                h.shot=0;
                h.history={};
                h.history.Sample(caster->GetActorValue(*av->health));
            }
            const float damage=direct+(dump?hit.spent:0);
            if (damage>0) Kinetics::ApplyDamage(v,damage);
            const float loss=std::max(0.f,before-std::max(0.f,v->GetActorValue(*av->health)));
            const float siphon=(zone.fold==VKind::SanguineChannel?.4f:0.f)+(h.ward>0?.1f:0.f)+
                (has(Passive::SgmLeech)?.02f:0.f)+(zone.fold==VKind::Rupture?.15f:0.f)+(has(Passive::SgmSiphon)?.04f:0.f);
            if (siphon>0 && loss>0) caster->RestoreActorValue(*av->health,siphon*loss);
            if (has(Passive::SgmRebound) && av->oxygen && (dump || hit.burst>0)) {
                const float regain=(hit.prior?4.f:0.f)+(hit.spent?2.f:0.f);
                if (regain>0) caster->RestoreActorValue(*av->oxygen,regain);
            }
            if (hit.burst>0) {
                for (auto* target:Targeting::HostilesNearPoint(caster,v->GetPosition(),3.f))
                    if (target && target!=caster && !target->IsDead() && target->parentCell==caster->parentCell &&
                        !target->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor))
                        Kinetics::ApplyDamage(target,hit.burst);
            }
            if (v->IsDead()) {
                if (has(Passive::SgmCascade) && (wounds || hit.spent) && av->oxygen)
                    caster->RestoreActorValue(*av->oxygen,5);
                return;
            }
            if (has(Passive::SgmPact) && Chance(50)) {
                constexpr auto spike=R"(["Pulse Pact",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Contact",12,0]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_sgm_needle",36,14,0,"",0,0,"",0,0],"motion":[50,0,0,0],"impactShape":["PressureSpike",100,100],"payload":null}])";
                LiveProjectile::LaunchSpore(caster,v,caster->GetPosition()+RE::NiPoint3{0,0,1.2f},spike);
            }
            zone.contact.Apply(caster,v);
            if (!dump && wounds) {
                SpellForms::FieldContact bleed;
                const float multiplier=(has(Passive::SgmCascade)?1.25f:1.f)*(has(Passive::SgmIntense)?1.15f:1.f)*(has(Passive::SgmVascular) && Chance(40)?2.f:1.f);
                bleed.Reaction("Arc_MGEF_Decay",std::max(1,int(std::round(.5f*wounds*multiplier))),2);
                bleed.Apply(caster,v);
            }
            if (zone.fold==VKind::Lock || has(Passive::SgmHeart) || has(Passive::SgmThrombus)) {
                SpellForms::FieldContact lock;
                lock.Reaction("Arc_MGEF_Slow",95,has(Passive::SgmThrombus)?3:zone.fold==VKind::Lock?2:1);
                lock.Apply(caster,v);
            }
        }

		void Tick(Zone& a_zone, RE::Actor* a_caster);

		void EnqueueHydraZones(Zone& a_zone, RE::Actor* a_caster)
		{
			if (!a_caster || a_zone.hydraGrew || !Hydra::CanGrow(a_zone.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, a_zone.arcane, heads, a_zone.hydraGen)) {
				return;
			}
			const float strength = Hydra::HeadStrength();
			std::vector<RE::NiPoint3> dirs;
			Hydra::FillHeadDirs(
				a_caster,
				a_zone.pos,
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
				heads,
				Hydra::ResolvePattern(Hydra::Condition::Break),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_zones.size() + g_pending.size() >= cfg.FieldMaxZones()) {
					break;
				}
				Zone child = a_zone;
				child.loopSound = 0;
				child.sinceTick = 0.0f;
				child.hydraGen = a_zone.hydraGen + 1;
				child.hydraGrew = true;
				child.remaining = std::max(0.40f, a_zone.life0 * strength);
				child.life0 = child.remaining;
				child.radius = std::max(24.0f, a_zone.radius * std::sqrt(strength));
				child.pull *= strength;
				child.arcane *= strength;
				const auto mut = Hydra::MutateHead(a_zone.material, spawned, a_zone.hydraGen);
				child.radius = std::max(24.0f, child.radius * mut.radiusMul);
				if (mut.material) {
					child.material = mut.material;
				}
				child.pos = a_zone.pos + dir * std::max(a_zone.radius * 0.85f, 48.0f);
				g_pending.push_back(std::move(child));
				Hydra::Crackle(g_pending.back().pos, dir, g_pending.back().material);
				++spawned;
			}
			if (spawned > 0) {
				a_zone.hydraGrew = true;
				Hydra::Announce(a_zone.pos);
			}
		}

		void EnqueueClusterBombZones(Zone& a_zone, RE::Actor* a_caster)
		{
			if (!a_caster || a_zone.clusterBombGrew ||
			    !ClusterBomb::CanSplit(a_zone.clusterBombGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  subs = ClusterBomb::SubCount();
			const float n = static_cast<float>(std::max(subs, 1u));
			const float even = 1.0f / n;
			const float strength = std::min(even, ClusterBomb::SubStrength());
			std::vector<RE::NiPoint3> dirs;
			ClusterBomb::FillSubDirs(
				a_caster,
				a_zone.pos,
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
				subs,
				ClusterBomb::ResolvePattern(ClusterBomb::Condition::Break),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_zones.size() + g_pending.size() >= cfg.FieldMaxZones()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				Zone child = a_zone;
				child.loopSound = 0;
				child.sinceTick = 0.0f;
				child.clusterBombGen = a_zone.clusterBombGen + 1;
				child.clusterBombGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.remaining = std::max(0.40f, a_zone.life0 * even);
				child.life0 = child.remaining;
				child.radius = std::max(24.0f, a_zone.radius * std::sqrt(even));
				child.pull *= strength;
				child.arcane *= strength;
				child.pos = a_zone.pos + dir * std::max(a_zone.radius * 0.85f, 48.0f);
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_zone.clusterBombGrew = true;
				ClusterBomb::Announce(a_zone.pos);
			}
		}

		void EnqueueForkingZones(Zone& a_zone, RE::Actor* a_caster)
		{
			if (!a_caster || a_zone.forkingGrew) {
				return;
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster,
					a_zone.pos,
					RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
					a_zone.forkingGen,
					Forking::Condition::Impact,
					share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_zones.size() + g_pending.size() >= cfg.FieldMaxZones()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				Zone child = a_zone;
				child.loopSound = 0;
				child.sinceTick = 0.0f;
				child.forkingGen = a_zone.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.clusterBombGen = 0;
				child.clusterBombGrew = true;
				child.remaining = std::max(0.40f, a_zone.life0 * share.even);
				child.life0 = child.remaining;
				child.radius = std::max(24.0f, a_zone.radius * std::sqrt(share.even));
				child.pull *= share.strength;
				child.arcane *= share.strength;
				child.pos = a_zone.pos + dir * std::max(a_zone.radius * 0.85f, 48.0f);
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_zone.forkingGrew = true;
			}
		}

		void FlushPending()
		{
			const auto cap = Config::Get().FieldMaxZones();
			if (g_pending.empty()) return;
			// A tick can synchronously fire a hanging spell and enqueue a new zone.
			std::vector<Zone> ready;
			ready.swap(g_pending);
			for (auto& child : ready) {
				if (g_zones.size() >= cap) {
					break;
				}
				if (child.fold != VoidMagic::Kind::None) {
                    auto* caster=RE::TESForm::LookupByID<RE::Actor>(child.caster);
                    if (!caster || caster->IsDead() || caster->parentCell!=child.foldCell || GravityMatrix::Nullifying(child.pos)) continue;
                    Audio::Play("field_open",child.pos,false);
                    if (child.fold==VoidMagic::Kind::Collapse) Tick(child,caster);
                    g_zones.push_back(std::move(child));
                    continue;
                }
                if (child.compressionStart > 0.0f) {
					if (auto* caster = RE::TESForm::LookupByID<RE::Actor>(child.caster)) {
						auto* form = RE::TESForm::LookupByID<RE::SpellItem>(child.spell);
						if (!form) continue;
						if (const auto hazard = SpellForms::ProfileHazard(form)) {
							(void)VmBridge::PlaceHazardAt(hazard, caster, child.pos);
						}
						child.loopSound = Audio::Play("field_loop", child.pos, true);
						g_zones.push_back(std::move(child));
					}
					continue;
				}
				Audio::Play("field_open", child.pos, false);
				child.loopSound = Audio::Play("field_loop", child.pos, true);
				if (auto* caster = child.caster ?
						RE::TESForm::LookupByID<RE::Actor>(child.caster) :
						nullptr) {
					Tick(child, caster);
				}
				g_zones.push_back(std::move(child));
			}
			g_pending.clear();
		}

		void Crush(Zone& zone, RE::Actor* caster)
		{
			const auto start = zone.compressionStart;
			const float at = zone.compressionPulses * RiftCompression::interval;
            zone.radius = RiftCompression::Radius(start, (zone.life0-at) * RiftCompression::duration / zone.life0);
			auto victims = Targeting::ActorsNearPoint(caster, zone.pos, zone.radius, caster);
			std::erase_if(victims, [&](RE::Actor* actor) {
				return !actor || actor == caster || actor->IsDead() ||
					actor->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor) ||
					!(actor->IsHostileToActor(caster) || caster->IsHostileToActor(actor));
			});
			const float pressure = RiftCompression::Pressure(static_cast<unsigned>(victims.size()), start, zone.radius);
			for (auto* actor : victims) {
				auto dir = zone.pos - actor->GetPosition();
				const float speed = RiftCompression::Pull(dir.Unitize(), zone.radius);
				bool resisted = false;
				if (speed > 0.0f) {
					resisted = !Motion::Push(actor, dir * std::min(speed, Config::Get().VortexMaxImpulse()));
					if (!resisted) Kinetics::Track(actor, caster);
				}
				zone.contact.Apply(caster, actor);
                // Divide the well's 20-point base budget over ten pulses.
				Kinetics::ApplyDamage(actor, Passive::Vulnerability(actor) * RiftCompression::Damage(pressure,resisted));
			}
		}

		// Applies the zone's spell and its mutation payloads to everyone caught.
		void Tick(Zone& a_zone, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();

			// The caster is excluded from the search rather than filtered after
			// it, so they cannot even be chosen as the pull anchor. Standing in
			// your own cryo storm should be survivable by default; standing in
			// somebody else's should not.
			const auto caught = Targeting::ActorsNearPoint(
				a_caster,
				a_zone.pos,
				a_zone.radius,
				cfg.FieldHurtsCaster() ? nullptr : a_caster);

			if (caught.empty()) {
				return;
			}

			// One OnImpact per payload tick, not per body -- coalesced further
			// to one per graphics frame by Triggers::ReportImpact.
			if (!a_zone.impact) Triggers::ReportImpact();

			auto* spell = a_zone.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_zone.spell) : nullptr;

			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
                if (((!a_zone.impact && (a_zone.tear || a_zone.horizon)) || a_zone.fold!=VoidMagic::Kind::None) &&
                    (victim==a_caster || victim->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor) ||
                     !(victim->IsHostileToActor(a_caster) || a_caster->IsHostileToActor(victim)))) continue;
				if (a_zone.contact.Bound()) {
                    if (a_zone.fold>=VKind::Spike) {
                        BloodHit(a_zone,a_caster,victim);
                        continue;
                    }
                    if (a_zone.fold==VKind::Pulse || a_zone.fold==VKind::Wail) {
                        auto dir=victim->GetPosition()-a_zone.pos;
                        dir.z=0;
                        auto axis=a_zone.pos-a_caster->GetPosition();
                        axis.z=0;
                        if (dir.Unitize()>.8f && axis.Unitize()>.1f && dir.x*axis.x+dir.y*axis.y<.5f) continue;
                    }
                    if (!victim->IsDead() && a_zone.remaining<=0 && a_zone.seedDamage>0)
                        a_zone.harvest=std::min(10,a_zone.harvest+a_zone.seedDamage);
                    if (a_zone.fold==VKind::Drain) {
                        auto* av=RE::ActorValue::GetSingleton();
                        if (!av || !av->health || victim->IsDead()) continue;
                        const float before=victim->GetActorValue(*av->health);
                        // VM spells are asynchronous. Measure only the synchronous direct damage.
                        Kinetics::ApplyDamage(victim,a_zone.drain);
                        const float loss=before-std::max(0.f,victim->GetActorValue(*av->health));
                        if (loss>0) a_caster->RestoreActorValue(*av->health,.6f*loss);
                        a_zone.contact.Apply(a_caster,victim);
                        break;
                    }
                    if (a_zone.fold==VKind::Wail) {
                        Motion::Shove(a_caster,victim,4.f);
                        SpellForms::FieldContact fear;
                        fear.Reaction("Arc_MGEF_Dazzle",50,2);
                        fear.Apply(a_caster,victim);
                    }
                    if (a_zone.fold==VKind::Leach || a_zone.fold==VKind::Spectral) {
                        if (a_zone.fold==VKind::Leach && !victim->IsDead()) Purge(a_caster);
                        SpellForms::FieldContact chill;
                        chill.Reaction("Arc_MGEF_Slow",25,2);
                        chill.Apply(a_caster,victim);
                    }
                    a_zone.contact.Apply(a_caster, victim);
                    if (a_zone.fold!=VKind::None && a_zone.fold!=VKind::Spawn && a_zone.fold!=VKind::Burst && a_zone.remaining<=0 && !victim->IsDead()) {
                        if (a_zone.echo) {
                            a_zone.contact.Rearm(victim->GetFormID());
                            a_zone.contact.Apply(a_caster,victim);
                            if (victim->IsDead()) continue;
                        }
                        const int base=corrosion[victim->GetFormID()].Apply(a_zone.fold,a_zone.surge,a_zone.convergence,a_zone.strip);
                        auto& mark=corrosion[victim->GetFormID()];
                        const int amount=int(std::round(base*(a_zone.affinity?1.1:1.)*(1.+mark.bonus)))+int(a_zone.spread);
                        if (a_zone.expose>0) {
                            mark.bonus=std::max(mark.bonus,a_zone.expose);
                            mark.exposed=6.f;
                        }
                        if (a_zone.hunger) poisoned[victim->GetFormID()]={a_zone.caster,2.f};
                        if (a_zone.criticalPoison) {
                            SpellForms::FieldContact dot;
                            dot.Reaction("Arc_MGEF_Decay",6,3);
                            dot.Apply(a_caster,victim);
                        }
                        SpellForms::FieldContact poison;
                        poison.Reaction("Arc_MGEF_Decay",amount,2);
                        poison.Apply(a_caster,victim);
                    }
                    if (a_zone.slow.Bound() && a_zone.slowDelay<=0 &&
                        (victim->IsHostileToActor(a_caster) || a_caster->IsHostileToActor(victim))) {
                        a_zone.slow.Rearm(victim->GetFormID());
                        a_zone.slow.Apply(a_caster,victim);
                    }
                } else if (spell) {
                    (void)VmBridge::CastSpell(a_caster, spell, victim);
				}
				for (const auto id : a_zone.payloads) {
					if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
						(void)VmBridge::CastSpell(a_caster, payload, victim);
					}
				}
			}
		}

		void Drag(const Zone& a_zone, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			Vortex::ForceDesc desc;
			desc.pos = a_zone.pos;
			desc.innerRadius = a_zone.radius * 0.30f;
			desc.outerRadius = a_zone.radius;
			desc.strength = a_zone.pull;
			desc.linearFalloff = true;
			desc.omegaMax = 0.0f;
			desc.dt = a_seconds;
			desc.maxImpulse = cfg.VortexMaxImpulse();
			desc.hurtsCaster = a_zone.fold==VoidMagic::Kind::None && cfg.FieldHurtsCaster();
			desc.projectiles = a_zone.fold==VoidMagic::Kind::None;
			desc.debris = false;
			Vortex::ApplyForces(a_caster, desc);
		}

		// The HAZD a spell puts down, looked up from its [Spells] entry.
		//
		// Resolved by Editor ID on demand and cached, the same as every other
		// record this plugin touches: the form does not exist until the master
		// is loaded, and a miss should degrade the spell rather than the plugin.
		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			return SpellForms::ProfileHazard(a_spell);
		}

		[[nodiscard]] RE::NiPoint3 Placement(RE::Actor* a_caster)
		{
			// Two-pull aim marker (PlaceAim): the confirmed floor point wins.
			if (RE::NiPoint3 marked; PlaceAim::TakePoint(marked)) {
				return marked;
			}
			// Thrown at whoever is being fought, since a zone dropped at the
			// caster's feet is a zone the caster is standing in.
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				return target->GetPosition();
			}
			return a_caster->GetPosition();
		}

		bool PlaceZone(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const RE::NiPoint3&                a_pos,
			std::uint32_t                      a_projectiles,
			const std::vector<RE::SpellItem*>* a_payloads,
			float                              a_duration)
		{
			const auto& cfg = Config::Get();

			const auto fold=VoidMagic::Identify(SpellForms::TraitsFor(a_spell).tuning.variant);
            if (fold!=VoidMagic::Kind::None && g_pending.size()+g_zones.size()>=cfg.FieldMaxZones()) return false;
			if (g_zones.size() >= cfg.FieldMaxZones()) {
				auto& oldest = g_zones.front();
				auto* caster = oldest.caster ? RE::TESForm::LookupByID<RE::Actor>(oldest.caster) : nullptr;
				if (!oldest.impact) Construct::Dump(caster, oldest.pos, 0.0f, 0.0f);
				SpellArt::Hide(oldest.foldArt);
                g_zones.erase(g_zones.begin());
			}

			auto traits = SpellForms::TraitsFor(a_spell);
			// AtPoint receives the parent spell even for a companion zone.
			if (traits.paired.tuning.mode == 'F') {
				traits.tuning = traits.paired.tuning;
				traits.impactCost = traits.paired.cost;
			}
			const bool impact = traits.tuning.projectileImpact && traits.tuning.mode == 'F';
			const bool well = impact && traits.tuning.variant == "Well";
			Zone zone;
			zone.impact = impact;
			zone.caster = a_caster->GetFormID();
			zone.spell = impact ? 0u : a_spell->GetFormID();
			zone.pos = a_pos;
			zone.contact.Bind(a_spell);
            const auto& variant = traits.tuning.variant;
            zone.tear = variant == "RiftSeed";
            zone.horizon = well || variant == "EventHorizon";
            const auto tuning = impact ? traits.tuning : SpellForms::TuningFor(a_spell, zone.contact.Bound() ? 'v' : 'F');
			if (impact && !well) zone.contact.BindActorEffects(traits.piercePayload);
			zone.remaining = (a_duration > 0.0f ? a_duration : cfg.FieldDuration()) * tuning.secondary;
			zone.life0 = zone.remaining;
            if (fold==VKind::None)
                zone.contact.Prepare(zone.life0, std::max(0.05f, cfg.FieldTickInterval()),1,Passive::Mastery(a_caster,traits.passives));
            if (int rank=Passive::Rank(a_caster,traits.passives,Passive::Horizon))
                zone.slow.Reaction("Arc_MGEF_Slow",Passive::Slow(rank),1);
			zone.material = impact ? FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u) : Construct::LastMaterial();
			zone.arcane = impact ? traits.impactCost : Construct::LastCost();
			if (!impact && Hydra::Active()) {
				zone.hydraGen = 1;
			}
			if (!impact && ClusterBomb::Active()) {
				zone.clusterBombGen = 1;
			}
			if (!impact && Forking::Active()) {
				zone.forkingGen = 1;
			}

			const float emitters = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
			zone.radius = PlanetContext::Radius(cfg.FieldRadius() * tuning.extent * std::sqrt(emitters));

			if (impact || zone.tear || zone.horizon) zone.radius = FromLegacyUnits(zone.radius);
			if (well || (!impact && Targeting::IsWellSpell(a_spell))) {
				zone.pull = PlanetContext::Impulse(cfg.FieldPull() * emitters);
			}

			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						zone.payloads.push_back(payload->GetFormID());
					}
				}
			}

			if (fold!=VoidMagic::Kind::None) {
                if (!zone.contact.Bound()) return false;
                zone.fold=fold;
                zone.foldCell=a_caster->parentCell;
                if (!zone.foldCell) return false;
                zone.impact=traits.tuning.projectileImpact;
                if (fold>=VKind::Spike) {
                    zone.bloodMods=traits.passives;
                    zone.drain=float(zone.contact.StormDamage(true));
                    zone.contact.Prepare(1,1);
                    zone.life0=zone.remaining=.18f*tuning.secondary;
                    auto enabled=[&](int id){return Passive::Rank(a_caster,traits.passives,id)>0;};
                    zone.radius=PlanetContext::Radius((VoidMagic::Radius(fold)+float(enabled(Passive::SgmLinger))+
                        float(enabled(Passive::SgmReach)))*tuning.extent);
                    if (Passive::Rank(a_caster,traits.passives,Passive::SgmReserve))
                        if (auto* av=RE::ActorValue::GetSingleton(); av && av->oxygen)
                            a_caster->RestoreActorValue(*av->oxygen,2.f);
                    g_pending.push_back(std::move(zone));
                    return true;
                }
                zone.surge=Passive::Rank(a_caster,traits.passives,Passive::VoidPoisonSurge);
                auto has=[&](int id){ return Passive::Rank(a_caster,traits.passives,id)>0; };
                static thread_local std::mt19937 rng{std::random_device{}()};
                zone.echo=has(Passive::VdmEcho) && std::uniform_int_distribution<int>(1,100)(rng)<=8;
                zone.strip=has(Passive::VdmFlesh);
                if (has(Passive::VdmVigil)) Passive::Shroud(a_caster,Passive::Vigil,10.f);
                if (has(Passive::VdmEthereal)) Passive::Shroud(a_caster,Passive::Ethereal,10.f);
                if (has(Passive::VdmStep)) Passive::Shroud(a_caster,Passive::Step,3.f);
                if (has(Passive::VdmAscend)) Passive::Shroud(a_caster,Passive::Ascend,10.f);
                zone.ward=has(Passive::VdmWard);
                zone.hunger=has(Passive::VdmHunger);
                zone.expose=has(Passive::VdmDeath)?.3f:has(Passive::VdmPressure)?.1f:0.f;
                if (zone.expose) zone.contact.ConvertToArc();
                const bool over=has(Passive::VdmOver), resonance=has(Passive::VdmResonance);
                const bool critical=(resonance || has(Passive::VdmDetonation)) && Chance(resonance?7:5);
                zone.criticalPoison=critical && has(Passive::VdmDetonation);
                float delay=0;
                if (over) {
                    auto& strain=GardenFor(a_caster).strain;
                    if (strain.Charge()) Cloud(a_caster,false);
                    delay=.02f*strain.stacks;
                }
                if (fold==VKind::Backlash) zone.pos=a_caster->GetPosition();
                if (fold==VKind::Beam || has(Passive::VdmConverge)) {
                    zone.convergence=int(std::min(20.,.5*zone.contact.StormDamage(false)));
                }
                zone.spread=has(Passive::VdmSpread);
                zone.affinity=has(Passive::VdmAffinity);
                if (fold==VKind::Relay || fold==VKind::Spectral || fold==VKind::Chain || (fold==VKind::Pulse && zone.spread)) {
                    // Copy editable effects only. The child has no branching, summon or trigger.
                    using J=nlohmann::json;
                    J spec={{"delivery","aimed"},{"school","Phasics"},{"material","prismatic_solvent"},
                        {"mod",{1,0,0,100,100}},{"when",nullptr},{"motion",{50,0,0,0}},
                        {"record",{"Arc_Proj_Imported_d2_fx_vdm_voidspore",36,14,0,"",0,0,"",0,0}},
                        {"impactShape",{"SporeLash",100,100}}};
                    if (fold==VKind::Spectral) {
                        spec["record"][0]="Arc_Proj_Imported_d2_fx_vdm_chillshard";
                        spec.erase("impactShape");
                    }
                    zone.sporeShot=zone.contact.EffectsOn(J::array({"Corruption spore",J::array(),spec}).dump());
                    if (fold==VKind::Spectral) {
                        auto child=J::parse(zone.sporeShot);
                        auto& effects=child[2]["effects"];
                        if (effects.size()<4) effects.push_back({"Arc_MGEF_Slow",25,2});
                        if (SpellCraft::Decode(child.dump(),0)) zone.sporeShot=child.dump();
                    }
                }
                zone.choir=has(Passive::VdmChoir);
                zone.eternal=has(Passive::VdmEternal);
                zone.power=has(Passive::VdmPower);
                zone.mend=has(Passive::VdmMend);
                zone.empowered=has(Passive::VdmEmpowered);
                zone.reaction=has(Passive::VdmReaction);
                zone.extra=has(Passive::VdmSurge)?3:0;
                for (int i=Passive::VdmLife1;i<=Passive::VdmLife5;++i) if (has(i)) zone.capLife+=2.5f;
                zone.capLife*=tuning.secondary;
                const bool feed=has(Passive::VdmFeed);
                const double raw=zone.contact.StormDamage(fold==VKind::Drain);
                if (fold==VKind::Drain) zone.drain=float(raw);
                if (feed || fold==VKind::Lash || fold==VKind::Bloom || fold==VKind::Chain || fold==VKind::Pulse)
                    zone.seedDamage=int(std::min(10.,raw*(feed?.5:1.)));
                const bool tempo=has(Passive::VdmTempo);
                if (tempo) Essence::RefillActive(a_caster,1.f);
                zone.life0=zone.remaining=VoidMagic::Delay(fold)*tuning.secondary*(tempo?.75f:1.f)+delay;
                zone.radius=PlanetContext::Radius((VoidMagic::Radius(fold)+float(has(Passive::VdmReach))+float(has(Passive::VdmConverge)))*tuning.extent);
                zone.pull=PlanetContext::Impulse(cfg.FieldPull());
                // Split instant rows across strikes, but deliver timed rows once per victim.
                const int nearby=Nearby(a_caster,a_pos,10.f);
                const double bonus=(zone.choir?nearby:0)+((fold==VKind::Bloom || fold==VKind::Relay)?nearby:0)+(resonance?2:0);
                const double factor=(over?1.25:1.)*(critical?1.5:1.)*(has(Passive::VdmMastery)?1.1:1.)*(zone.affinity?1.1:1.)*(zone.convergence?.5:1.)*(feed?.5:1.)*(1.+bonus/std::max(1.,raw));
                zone.contact.Prepare(float(VoidMagic::Hits(fold)),1.f,1,factor);
                g_pending.push_back(std::move(zone));
                return true;
            }
            if (const auto hazard = impact ? 0u : HazardFor(a_spell)) {
				// The hazard is the field you see: put it where the zone is (the aim
				// marker, a combat target or the caster), not on the caster.
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, a_pos);
			}

			Tick(zone, a_caster);

			g_zones.push_back(std::move(zone));
			auto& live = g_zones.back();
			Audio::Play("field_open", live.pos, false);
			live.loopSound = Audio::Play("field_loop", live.pos, true);

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Field] placed {} r={:.0f} for {:.1f}s ({} emitter(s), pull {:.0f}).",
					a_spell->GetFullName(),
					g_zones.back().radius,
					g_zones.back().remaining,
					a_projectiles,
					g_zones.back().pull);
			}

			if (!impact) Construct::SpawnAt(a_caster, live.pos, live.remaining);
			return true;
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		return AtPoint(
			a_caster,
			a_spell,
			Placement(a_caster),
			a_projectiles,
			a_payloads,
			-1.0f);
	}

	bool AtPoint(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		const RE::NiPoint3&                a_point,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		float                              a_duration)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto variant = SpellForms::TraitsFor(a_spell).tuning.variant;
        if (variant == "RiftCollapse")
            return DimRift::DetonateOrOpen(a_caster, a_point, a_spell);
        const bool ok = variant == "SpatialCompression" ? Compress(a_caster, a_spell, a_point) :
            PlaceZone(a_caster, a_spell, a_point, a_projectiles, a_payloads, a_duration);
        if (ok) {
            if (variant == "RiftSeed") Audio::Play("d2_rfc_seed", a_point, false);
            if (variant == "EventHorizon") Audio::Play("d2_rfc_anchor", a_point, false);
            if (variant == "SpatialCompression") Audio::Play("d2_rfc_link", a_point, false);
        }
        return ok;
	}

	bool Compress(RE::Actor* caster, RE::SpellItem* spell, const RE::NiPoint3& point)
	{
		const auto& cfg = Config::Get();
		if (!caster || !spell || g_zones.size() + g_pending.size() >= cfg.FieldMaxZones()) return false;
		Zone zone;
		zone.caster = caster->GetFormID();
		zone.spell = spell->GetFormID();
		zone.pos = point;
		zone.contact.Bind(spell);
        zone.radius = zone.compressionStart = PlanetContext::Radius(FromLegacyUnits(cfg.FieldRadius()) * zone.contact.radius);
		zone.life0 = zone.remaining = RiftCompression::duration * zone.contact.duration;
        zone.contact.Prepare(zone.life0, RiftCompression::interval,1,Passive::Mastery(caster,SpellForms::TraitsFor(spell).passives));
		g_pending.push_back(std::move(zone));
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}

		std::erase_if(corrosion,[&](auto& entry){ return entry.second.Expired(a_seconds); });
        AgeBlood(a_seconds);
        AgeCaps(a_seconds);
        FlushPending();
		if (g_zones.empty()) {
			return;
		}

		const auto& cfg = Config::Get();
		const float interval = std::max(0.05f, cfg.FieldTickInterval());

		for (auto it = g_zones.begin(); it != g_zones.end();) {
			auto& zone = *it;

			zone.remaining -= a_seconds;
            if (zone.fold!=VoidMagic::Kind::None) {
                auto* caster=RE::TESForm::LookupByID<RE::Actor>(zone.caster);
                if (!caster || caster->IsDead() || caster->parentCell!=zone.foldCell || GravityMatrix::Nullifying(zone.pos)) {
                    SpellArt::Hide(zone.foldArt);
                    it=g_zones.erase(it);
                    continue;
                }
                const bool collapse=zone.fold==VoidMagic::Kind::Collapse;
                const float progress=std::clamp(1.f-zone.remaining/zone.life0,0.f,1.f);
                const auto art=zone.fold>=VKind::Spike?SpellArt::Kind::Pressure:zone.fold==VKind::Wail || zone.fold==VKind::Ghost?SpellArt::Kind::HollowMask:
                    zone.fold>=VKind::Relay?SpellArt::Kind::HollowRing:collapse?SpellArt::Kind::VoidCollapse:zone.fold==VKind::Unmake?SpellArt::Kind::Unmake:
                    zone.fold==VKind::Bloom?SpellArt::Kind::BloomBud:SpellArt::Kind::CapRing;
                SpellArt::Show(zone.foldArt,art,
                    zone.caster,zone.pos+RE::NiPoint3{0,0,.25f},{0,1,0},{0,0,1},
                    std::clamp(zone.radius*(collapse ? 1.f-.5f*progress : 1.f),.5f,5.f));
                if (collapse) Drag(zone,caster,std::max(0.f,std::min(a_seconds,zone.remaining+a_seconds)));
                RiftVisuals::Add(collapse ? RiftVisuals::Kind::Collapse : RiftVisuals::Kind::Fracture,
                    zone.pos,zone.radius*(collapse ? 1.f-.5f*progress : 1.f),
                    progress*zone.life0,std::max(.01f,zone.remaining),{0,0,1});
                if (zone.remaining>0) { ++it; continue; }
                SpellArt::Hide(zone.foldArt);
                if (collapse) zone.radius*=.5f;
                if (zone.fold==VKind::Burst) {
                    for (auto& cap:caps) if (cap.owner==zone.caster && cap.cell==zone.foldCell && cap.life>0) {
                        cap.life=0;
                        zone.pos=cap.pos;
                        Tick(zone,caster);
                    }
                } else {
                    if (zone.fold>=VKind::Spike) BloodImpact(zone,caster);
                    Tick(zone,caster);
                    if (!zone.sporeShot.empty() && zone.fold==VKind::Relay) {
                        for (const auto& cap:caps) {
                            if (cap.owner!=zone.caster || cap.cell!=zone.foldCell || cap.life<=0 || cap.pos.GetDistance(zone.pos)>10.f) continue;
                            for (auto* v:Targeting::HostilesNearPoint(caster,zone.pos,8.f))
                                if (LiveProjectile::LaunchSpore(caster,v,cap.pos+RE::NiPoint3{0,0,.45f},zone.sporeShot)) break;
                        }
                    } else if (!zone.sporeShot.empty()) {
                        int left=(zone.fold==VKind::Chain || zone.fold==VKind::Spectral?2:0)+(zone.spread?2:0);
                        auto origin=zone.pos+RE::NiPoint3{0,0,.3f};
                        std::vector<RE::TESFormID> seen;
                        for (auto* v:Targeting::HostilesNearPoint(caster,origin,10.f)) {
                            if (!v || v->GetPosition().GetDistance(zone.pos)<=zone.radius ||
                                std::find(seen.begin(),seen.end(),v->GetFormID())!=seen.end()) continue;
                            if (LiveProjectile::LaunchSpore(caster,v,origin,zone.sporeShot)) {
                                seen.push_back(v->GetFormID());
                                if (--left==0) break;
                            }
                        }
                    }
                    if (zone.fold<VKind::Spike) ResolveCaps(zone,caster);
                }
                it=g_zones.erase(it);
                continue;
            }
            if (zone.compressionStart>0.f) {
                auto* caster=RE::TESForm::LookupByID<RE::Actor>(zone.caster);
                const auto due=RiftCompression::Pulses(zone.life0,zone.remaining);
                const bool apply=caster && due>zone.compressionPulses && !GravityMatrix::Nullifying(zone.pos);
                while (zone.compressionPulses<due) {
                    ++zone.compressionPulses;
                    if (apply) Crush(zone,caster);
                }
                if (!caster || zone.remaining<=0.f) {
                    Audio::Release(zone.loopSound);
                    it=g_zones.erase(it);
                    continue;
                }
                // Smooth presentation between exact simulation boundaries.
                zone.radius=RiftCompression::Radius(zone.compressionStart,
                    zone.remaining*RiftCompression::duration/zone.life0);
            }
            if (zone.impact || zone.compressionStart > 0.f || zone.tear || zone.horizon) {
                using K = RiftVisuals::Kind;
                RiftVisuals::Add(zone.tear ? K::Tear : zone.horizon ? K::Vortex : K::Pressure,
                    zone.pos + RE::NiPoint3{0,0,zone.impact ? (zone.horizon ? .45f : .12f) : 0.f},
                    zone.radius * (zone.tear ? .28f : zone.horizon ? .48f : 1.f),
                    zone.life0 - zone.remaining, zone.remaining, zone.impact ? RE::NiPoint3{0,0,1} : RE::NiPoint3{});
            }
            if (zone.compressionStart>0.f) { ++it; continue; }
			if (zone.remaining <= 0.0f) {
				auto* caster = zone.caster ? RE::TESForm::LookupByID<RE::Actor>(zone.caster) : nullptr;
				EnqueueHydraZones(zone, caster);
				EnqueueClusterBombZones(zone, caster);
				EnqueueForkingZones(zone, caster);
				Audio::Release(zone.loopSound);
				it = g_zones.erase(it);
				continue;
			}

			auto* caster = zone.caster ? RE::TESForm::LookupByID<RE::Actor>(zone.caster) : nullptr;
			if (!caster) {
				// The caster is gone, so there is nobody to attribute the field
				// to and no cell to search from.
				Audio::Release(zone.loopSound);
				it = g_zones.erase(it);
				continue;
			}

			// The pull is a rate, so it runs every frame. The payload is a
			// discrete application, so it runs on the interval -- casting a
			// damage spell sixty times a second would be sixty times the
			// intended effect and would flood the VM.
			const bool nullified = GravityMatrix::Nullifying(zone.pos);
			if (zone.pull > 0.0f && !nullified) {
				Drag(zone, caster, a_seconds);
			}

			RE::NiPoint3 wind{ 48.0f, 22.0f, 10.0f };
			if (zone.pull > 0.0f) {
				wind = { 0.0f, 0.0f, -55.0f };
			}
			if (!nullified) {
				Liquid::Stir(zone.pos, zone.radius, wind, 90.0f * a_seconds);
				SurfaceFlow::Stir(zone.pos, zone.radius, wind, 90.0f * a_seconds);
				Host::Stir(zone.pos, zone.radius, wind, 90.0f * a_seconds);
			}

			zone.slowDelay-=a_seconds;
			zone.sinceTick += a_seconds;
			if (!nullified && zone.sinceTick >= interval) {
				zone.sinceTick -= interval;
				Tick(zone, caster);
                if (zone.slowDelay<=0) zone.slowDelay=.8f;
				if (FLP::Catalog::MagneticAffinity(zone.material) > 0.20f) {
					MaterialFx::ArcChain(caster, zone.pos, zone.material, 48.0f);
				}
			}

			++it;
		}

		FlushPending();
	}

	std::size_t Count()
	{
		return g_zones.size();
	}

	float DevourNear(const RE::NiPoint3& a_origin, float a_radius)
	{
		if (g_zones.empty() || a_radius <= 0.0f) {
			return 0.0f;
		}
		const float rangeSq = a_radius * a_radius;
		float taken = 0.0f;
		for (auto it = g_zones.begin(); it != g_zones.end();) {
			const auto d = it->pos - a_origin;
			if (d.SqrLength() > rangeSq) {
				++it;
				continue;
			}
			taken += std::max(0.0f, it->arcane);
			Audio::Release(it->loopSound);
			it = g_zones.erase(it);
		}
		return taken;
	}

	void NudgeZones(
		const RE::NiPoint3& a_origin,
		float               a_radius,
		const RE::NiPoint3& a_delta)
	{
		if (g_zones.empty() || a_radius <= 0.0f) {
			return;
		}
		const float rangeSq = a_radius * a_radius;
		for (auto& zone : g_zones) {
			const auto d = zone.pos - a_origin;
			if (d.SqrLength() > rangeSq) {
				continue;
			}
			zone.pos = zone.pos + a_delta;
		}
	}

	void Collapse()
	{
		Clear();
	}

	void Clear()
	{
		for (auto& zone : g_zones) {
			Audio::Release(zone.loopSound);
		}
		for (auto& zone:g_zones) SpellArt::Hide(zone.foldArt);
        g_zones.clear();
        for (auto& c:caps) { c.body.Close(); SpellArt::Hide(c.art); }
        caps.clear();
        for (auto& pair:gardens) SpellArt::Hide(pair.second.halo);
        for (auto& slime:slimes) { slime.body.Close(); SpellArt::Hide(slime.art); }
        for (auto& entry:hearts) SpellArt::Hide(entry.second.art);
        slimes.clear();
        hearts.clear();
        vessels.clear();
        poisoned.clear();
        gardens.clear();
        corrosion.clear();
		g_pending.clear();
	}
}
