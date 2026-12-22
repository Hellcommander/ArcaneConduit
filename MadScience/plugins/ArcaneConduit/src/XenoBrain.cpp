#include "XenoBrain.h"

#include "Config.h"
#include "Targeting.h"
#include "VmBridge.h"
#include "WorldRay.h"
#include "XenoMaster.h"
#include <format>
#include <map>
#include <set>
#include <nlohmann/json.hpp>

namespace ARC::XenoMaster
{
    void DeclareReserved(const std::string& list, std::uint32_t id)
    {
        // Declare seeds as well as updating the active lists. DynamicAV restores
        // declared seeds when starting a game or switching to another save.
        static std::map<std::string, std::set<std::string>> seeds;
        for (const auto& name : { std::string("ArcXMReserved"), list + ".Reserved" }) {
            auto& forms = seeds[name];
            if (!forms.insert(std::format("0x{:08X}", id)).second) continue;
            nlohmann::json row = { {"name", name}, {"forms", forms} };
            nlohmann::json doc = { {"lists", nlohmann::json::array({row})} };
            SFCF::DynamicAV::DeclareJson(doc.dump(), "ArcaneConduit");
            SFCF::DynamicAV::ListAdd(name, id);
        }
    }
}

#include "DynamicAV.h"

#include "Util/Bus.h"
#include "Util/BusPlan.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/Jobs.h"
#include "Util/ProcessActors.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BSFixedString.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/S/SpellItem.h"

#include "REX/LOG.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ARC::XenoBrain
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		constexpr auto  kPlanTopic = "AI.Xeno.Plan.Result";
		constexpr auto  kModeTopic = "Creature.Xeno.Mode";
		constexpr auto  kActionTopic = "Creature.Xeno.Action";
		constexpr float kPlanInterval = 0.3f;  // s between snapshots
		constexpr float kPlanFresh = 1.2f;     // s a decision stays usable
		constexpr float kLaneWidth = 1.2f;     // m: another xeno this close to the line of fire blocks it

		// Per-species rules. Plain data: the worker reads it, never TES forms.
		namespace DAV=SFCF::DynamicAV;
        DAV::Handle attackRate{},nerve{};
        float Stat(RE::Actor* actor,DAV::Handle h){
            return h?std::clamp(DAV::Get(actor,h),.25f,4.f):1.f;
        }
        struct Profile
		{
			const char* tag;
			const char* keyword;
			float       fleeHealth{ 0.25f };  // share of base health; 0 = never flees
			float       fleeNear{ 15.0f };    // m: only from a target this close
			// Ranged weapon fired through the behaviour graph.
			const char* fireEvent{ nullptr };
			float       minRange{ 0.0f }, maxRange{ 0.0f }, corner{ 0.0f };
			float       shotCool{ 0.0f };     // s between shots (the fire clip's length)
			int         burst{ 1 };
			float       burstPause{ 0.0f };
			float       muzzleUp{ 0.5f }, chestUp{ 0.9f };  // m, for the line-of-fire ray
			// Species spell on the player (the old per-module harass casts).
			const char* spell{ nullptr };
			float       spellRange{ 0.0f };   // m
			float       spellCool{ 0.0f };    // s, shared by the whole species (as before)
			int         needNear{ -1 };       // species index that must be within needRange, if any is around
			float       needRange{ 0.0f };    // m
		};

		enum Species : int
		{
			kThornquillRat,
			kRatSwarm,
			kFogWisp,
			kMycohydra,
			kHydromeycel,
			kMyconidra,
			kBoneGarden,
			kBurrowback,
			kIronShell,
			kSporeFlier,
			kCryofoam,
			kSilicaraptor,
			kAmmoniaWraith,
			kCryoleviathan,
			kCeramicSentinel,
			kSpeciesCount
		};

		Profile MakeRat()
		{
			Profile p{ "ThornquillRat", "KW_ThornquillRatSpecies" };
			// Vanilla quill weapon: QuadrupedC graph, FireSingle_Mouth1 clip, WeaponFire on
			// frame 22 with payload 5 = race equip slot 5 (CreatureRangedMouth1).
			p.fireEvent = "FireSingleStart_Mouth1";
			p.minRange = 4.0f;
			p.maxRange = 28.0f;  // the quill projectile flies 30 m
			p.corner = 2.5f;
			p.shotCool = 2.2f;   // the fire clip runs ~1.9 s
			p.burst = 3;
			p.burstPause = 3.0f;
			p.muzzleUp = 0.55f;  // back crest at in-game size (NPC height 2.8)
			return p;
		}

		Profile MakeWisp()
		{
			Profile p{ "FogWisp", "KW_FogWispSpecies" };
			p.spell = "Arc_Spell_SporeCloudBurst";
			p.spellRange = FromLegacyUnits(220.0f);
			p.spellCool = 6.0f;
			p.needNear = kHydromeycel;  // congregates in a Hydromeycel's mist
			p.needRange = FromLegacyUnits(900.0f);
			return p;
		}

		Profile MakeMycohydra()
		{
			Profile p{ "Mycohydra", "KW_MycohydraSpecies" };
			p.spell = "Arc_Spell_ChemicalFlicker";
			p.spellRange = FromLegacyUnits(420.0f);
			p.spellCool = 4.5f;
			return p;
		}

		const std::array<Profile, kSpeciesCount> kProfiles{
			MakeRat(),
			Profile{ "RatSwarm", "KW_RatSwarmSpecies" },
			MakeWisp(),
			MakeMycohydra(),
			Profile{ "Hydromeycel", "KW_HydromeycelSpecies" },
			Profile{ "Myconidra", "KW_MyconidraSpecies", 0.15f },
			Profile{ "BoneGarden", "KW_BoneGardenSpecies" },
			Profile{ "Burrowback", "KW_BurrowbackSpecies" },
			Profile{ "IronShell", "KW_IronShellSpecies", 0.35f },
			Profile{ "SporeFlier", "KW_SporeFlierSpecies" },
			Profile{ "Cryofoam", "KW_CryofoamDrifter" },
			Profile{ "Silicaraptor", "KW_Silicaraptor", 0.15f },
			Profile{ "AmmoniaWraith", "KW_AmmoniaWraith" },
			Profile{ "Cryoleviathan", "KW_Cryoleviathan", 0.0f },  // apex: never breaks off
			Profile{ "CeramicSentinel", "KW_CeramicSentinel", 0.0f },
		};

		// Xeno Master lists for species without a module of their own to inject them.
		struct XmEntry
		{
			const char* tag;
			const char* list;
			const char* keyword;
			const char* npc;
			bool        injected{ false };
		};
		std::array<XmEntry, 2> g_xm{ {
			{ "ThornquillRat", "Arc_FLST_XM_ThornquillRat", "KW_ThornquillRatSpecies", "Arc_NPC_ThornquillRat" },
			{ "RatSwarm", "Arc_FLST_XM_RatSwarm", "KW_RatSwarmSpecies", "Arc_NPC_RatSwarm" },
		} };

		struct Xeno
		{
			std::uint32_t id;
			int           species;
			float         x, y, z;
			float         health;      // 0..1
			std::uint32_t target;      // combat target, 0 = none
			float         tx, ty, tz;
			bool          lineClear;   // ranged species only
			int           shotsInBurst;
			float         cool;        // s until the next shot
		};

		struct Decision
		{
			std::uint32_t xeno;
			std::uint32_t target;
			Mode          mode;
			Action        action;
			float         distance;
		};

		struct Batch : SFCF::BusPlan::BatchBase
		{
			std::vector<Xeno>     xenos;
			std::uint32_t         player{ 0 };
			float                 px{ 0 }, py{ 0 }, pz{ 0 };
			std::array<float, kSpeciesCount> spellCool{};  // species cooldowns at snapshot time
			std::vector<Decision> out;   // written by the worker only
		};

		struct Plan
		{
			Decision          d{};
			Clock::time_point at{};
		};

		struct State
		{
			Mode  mode{ Mode::kIdle };
			float cool{ 0.0f };
			int   shotsInBurst{ 0 };
			float confidence{ -1.0f };  // original Confidence while fleeing; -1 = untouched
		};

		std::array<RE::BGSKeyword*, kSpeciesCount> g_keywords{};
		std::array<RE::SpellItem*, kSpeciesCount>  g_spells{};
		std::array<float, kSpeciesCount>           g_spellCool{};
		std::unordered_map<std::uint32_t, Plan>    g_plans;
		std::unordered_map<std::uint32_t, State>   g_state;
		float                                      g_timer{ 0.0f };
		std::uint64_t                              g_stateEra{ 0 };
		std::uint64_t                              g_actions{ 0 };

		[[nodiscard]] std::uint32_t IdOf(const RE::TESForm* a_form)
		{
			return a_form ? static_cast<std::uint32_t>(a_form->GetFormID()) : 0;
		}

		[[nodiscard]] int SpeciesOf(RE::Actor* a_actor)
		{
			for (int i = 0; i < kSpeciesCount; ++i) {
				if (g_keywords[i] && a_actor->HasKeyword(g_keywords[i])) {
					return i;
				}
			}
			return -1;
		}

		[[nodiscard]] float Dist(float ax, float ay, float az, float bx, float by, float bz)
		{
			const float dx = bx - ax, dy = by - ay, dz = bz - az;
			return std::sqrt(dx * dx + dy * dy + dz * dz);
		}

		[[nodiscard]] float LaneDist(float px, float py, float ax, float ay, float bx, float by)
		{
			const float vx = bx - ax, vy = by - ay;
			const float len2 = vx * vx + vy * vy;
			const float t = std::clamp(len2 > 1e-6f ? ((px - ax) * vx + (py - ay) * vy) / len2 : 0.0f, 0.0f, 1.0f);
			const float cx = ax + vx * t - px, cy = ay + vy * t - py;
			return std::sqrt(cx * cx + cy * cy);
		}

		// Worker thread. Pure function of the snapshot.
		void PlanOnWorker(Batch& a_batch)
		{
			std::array<bool, kSpeciesCount> spellTaken{};  // one species cast per batch, as the old modules did
			a_batch.out.reserve(a_batch.xenos.size());
			for (const auto& x : a_batch.xenos) {
				const auto& p = kProfiles[x.species];
				Decision    d{ x.id, x.target, Mode::kIdle, Action::kNone, 0.0f };
				if (x.target) {
					d.distance = Dist(x.x, x.y, x.z, x.tx, x.ty, x.tz);
					d.mode = Mode::kEngage;
					if (p.fleeHealth > 0.0f && x.health < p.fleeHealth && d.distance < p.fleeNear) {
						d.mode = Mode::kFlee;
					} else if (p.fireEvent) {
						bool lane = false;
						for (const auto& o : a_batch.xenos) {
							if (o.id != x.id && Dist(x.x, x.y, x.z, o.x, o.y, o.z) < d.distance &&
								LaneDist(o.x, o.y, x.x, x.y, x.tx, x.ty) < kLaneWidth) {
								lane = true;
								break;
							}
						}
						if (d.distance < p.corner) {
							d.mode = Mode::kCornered;
						} else if (d.distance > p.maxRange) {
							d.mode = Mode::kApproach;
						} else if (!x.lineClear || lane || d.distance < p.minRange) {
							d.mode = Mode::kReposition;
						} else if (x.cool <= 0.0f) {
							d.action = Action::kFire;
						}
					}
				}
				// Species spell on the player (harass; does not need combat, as before).
				if (p.spell && d.action == Action::kNone && d.mode != Mode::kFlee && a_batch.player &&
					!spellTaken[x.species] && a_batch.spellCool[x.species] <= 0.0f) {
					const float toPlayer = Dist(x.x, x.y, x.z, a_batch.px, a_batch.py, a_batch.pz);
					bool        near = true;
					if (p.needNear >= 0) {
						bool any = false, close = false;
						for (const auto& o : a_batch.xenos) {
							if (o.species != p.needNear) {
								continue;
							}
							any = true;
							close = close || Dist(x.x, x.y, x.z, o.x, o.y, o.z) <= p.needRange;
						}
						near = !any || close;
					}
					if (near && toPlayer <= p.spellRange) {
						d.action = Action::kCast;
						d.target = a_batch.player;
						d.distance = toPlayer;
						spellTaken[x.species] = true;
					}
				}
				a_batch.out.push_back(d);
			}
		}

		void ApplyPlan(Batch& a_batch)
		{
			const auto now = Clock::now();
			std::erase_if(g_plans, [&](const auto& kv) { return now - kv.second.at > std::chrono::seconds(30); });
			for (const auto& d : a_batch.out) {
				g_plans[d.xeno] = Plan{ d, a_batch.made };
			}
		}

		SFCF::BusPlan::Planner<Batch> g_planner{ kPlanTopic, &PlanOnWorker, &ApplyPlan };

		[[nodiscard]] const Decision* Fresh(std::uint32_t a_id)
		{
			const auto it = g_plans.find(a_id);
			if (it == g_plans.end()) {
				return nullptr;
			}
			const auto age = std::chrono::duration<float>(Clock::now() - it->second.at).count();
			return age <= kPlanFresh ? &it->second.d : nullptr;
		}

		void SetConfidence(RE::Actor* a_actor, State& a_state, bool a_flee)
		{
			const auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->confidence) {
				return;
			}
			if (a_flee && a_state.confidence < 0.0f) {
				a_state.confidence = a_actor->GetActorValue(*av->confidence);
				a_actor->SetActorValue(*av->confidence, 0.0f);  // Cowardly: the engine breaks off
			} else if (!a_flee && a_state.confidence >= 0.0f) {
				a_actor->SetActorValue(*av->confidence, a_state.confidence);
				a_state.confidence = -1.0f;
			}
		}

		void PublishAction(std::uint32_t a_xeno, const Decision& a_d, int a_species, bool a_took)
		{
			SFCF::Bus::Event e;
			e.topic = kActionTopic;
			e.form = a_xeno;
			e.other = a_d.target;
			e.value = static_cast<std::int64_t>(a_d.action);
			e.x = a_d.distance;
			e.y = a_took ? 1.0f : 0.0f;
			e.text = kProfiles[a_species].tag;
			(void)SFCF::Bus::Publish(std::move(e));
			++g_actions;
			if (g_actions <= 5 || g_actions % 200 == 0) {
				REX::INFO("[XenoBrain] {} {:08X} {} -> {:08X} at {:.1f} m: {} ({} actions so far).", kProfiles[a_species].tag,
					a_xeno, a_d.action == Action::kFire ? "fires" : "casts", a_d.target, a_d.distance,
					a_took ? "taken" : "refused", g_actions);
			}
		}

		// Tick thread: act on the live xeno.
		void Apply(RE::Actor* a_actor, int a_species, State& a_state, float a_seconds)
		{
			a_state.cool = (std::max)(0.0f, a_state.cool - a_seconds);
			const auto  id = IdOf(a_actor);
			const auto* d = Fresh(id);
			const Mode  mode = d ? d->mode : Mode::kIdle;
			if (mode != a_state.mode) {
				a_state.mode = mode;
				if (mode != Mode::kEngage) {
					a_state.shotsInBurst = 0;
				}
				SFCF::Bus::Event e;
				e.topic = kModeTopic;
				e.form = id;
				e.other = d ? d->target : 0;
				e.value = static_cast<std::int64_t>(mode);
				e.text = kProfiles[a_species].tag;
				e.coalesce = true;
				(void)SFCF::Bus::Publish(std::move(e));
			}
			SetConfidence(a_actor, a_state, mode == Mode::kFlee);
			if (!d || d->action == Action::kNone) {
				return;
			}
			const auto& p = kProfiles[a_species];
			if (d->action == Action::kFire) {
				if (a_state.cool > 0.0f) {
					return;
				}
				// The decision is up to kPlanFresh old: re-check the live actor.
				auto* target = Targeting::CombatTarget(a_actor);
				if (!target || IdOf(target) != d->target || target->IsDead()) {
					return;
				}
				const bool took = a_actor->NotifyAnimationGraphImpl(RE::BSFixedString(p.fireEvent));
				if (++a_state.shotsInBurst >= p.burst) {
					a_state.shotsInBurst = 0;
					a_state.cool = (p.shotCool + p.burstPause)/Stat(a_actor,attackRate);
				} else {
					a_state.cool = p.shotCool/Stat(a_actor,attackRate);
				}
				PublishAction(id, *d, a_species, took);
			} else if (d->action == Action::kCast) {
				if (g_spellCool[a_species] > 0.0f || !g_spells[a_species]) {
					return;
				}
				auto* player = RE::PlayerCharacter::GetSingleton();
				if (!player || player->IsDead() || IdOf(player) != d->target) {
					return;
				}
				const bool took = VmBridge::CastSpell(a_actor, g_spells[a_species], player);
				g_spellCool[a_species] = p.spellCool;
				PublishAction(id, *d, a_species, took);
			}
			// One action per decision: wait for the next plan.
			g_plans.erase(id);
		}
	}

	void Load()
	{
		int found = 0;
		for (int i = 0; i < kSpeciesCount; ++i) {
			g_keywords[i] = SFCF::Forms::ByEditorID<RE::BGSKeyword>(kProfiles[i].keyword);
			found += g_keywords[i] ? 1 : 0;
			g_spells[i] = kProfiles[i].spell ? SFCF::Forms::ByEditorID<RE::SpellItem>(kProfiles[i].spell) : nullptr;
			if (kProfiles[i].spell && !g_spells[i]) {
				REX::WARN("[XenoBrain] {} spell '{}' missing.", kProfiles[i].tag, kProfiles[i].spell);
			}
		}
		REX::INFO("[XenoBrain] {} of {} xeno species found; planning on the event bus.", found, static_cast<int>(kSpeciesCount));
	}

	void Init()
    {
        auto declare=[](const char* name){
            if(auto h=DAV::Find(name))return h;
            DAV::Declaration stat;
            stat.name=name;stat.defaultValue=1;stat.minValue=.25f;stat.maxValue=4;
            stat.source="ArcaneConduit";
            return DAV::Declare(stat)?DAV::Find(name):DAV::kNone;
        };
        attackRate=declare("ArcXenoAttackRate");
        nerve=declare("ArcXenoResolve");
		for (auto& e : g_xm) {
			XenoMaster::Inject(e.tag, e.list, e.keyword, e.npc, e.injected);
		}
	}

	void Update(float a_seconds)
	{
		// [XenoBrain] bEnabled=0 stops the brain (diagnosis switch, 2026-12-07: does it keep our xenos out of combat?).
		static const bool enabled = SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetBool("XenoBrain", "bEnabled", true);
		if (!Config::Get().Enabled() || !enabled) {
			return;
		}
		if (const auto era = SFCF::Bus::Era(); era != g_stateEra) {
			g_stateEra = era;
			g_plans.clear();
			g_state.clear();
			g_spellCool.fill(0.0f);
			g_timer = 0.0f;
		}
		for (auto& c : g_spellCool) {
			c = (std::max)(0.0f, c - a_seconds);
		}
		std::shared_ptr<Batch> snap;
		g_timer -= a_seconds;
		if (g_timer <= 0.0f) {
			g_timer = kPlanInterval;
			snap = std::make_shared<Batch>();
			snap->spellCool = g_spellCool;
			if (auto* player = RE::PlayerCharacter::GetSingleton(); player && !player->IsDead()) {
				const auto pp = player->GetPosition();
				snap->player = IdOf(player);
				snap->px = pp.x, snap->py = pp.y, snap->pz = pp.z;
			}
		}
		const auto* av = RE::ActorValue::GetSingleton();
		SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kHighAndMiddleHigh, [&](RE::Actor* actor) {
			if (!actor || actor->IsDead()) {
				return;
			}
			const int species = SpeciesOf(actor);
			if (species < 0) {
				return;
			}
			auto& state = g_state[IdOf(actor)];
			if (snap) {
				const auto& p = kProfiles[species];
				const auto  pos = actor->GetPosition();
				Xeno        x{};
				x.id = IdOf(actor);
				x.species = species;
				x.x = pos.x, x.y = pos.y, x.z = pos.z;
				x.health = 1.0f;
				if (av && av->health) {
					const float base = actor->GetPermanentActorValue(*av->health);
					if (base > 0.0f) {
						x.health = std::clamp(actor->GetActorValue(*av->health) / base * Stat(actor,nerve), 0.0f, 1.0f);
					}
				}
				x.lineClear = true;
				if (actor->IsInCombat()) {
					if (auto* target = Targeting::CombatTarget(actor); target && !target->IsDead()) {
						const auto t = target->GetPosition();
						x.target = IdOf(target);
						x.tx = t.x, x.ty = t.y, x.tz = t.z;
						if (p.fireEvent && WorldRay::Ready()) {
							const RE::NiPoint3 from{ pos.x, pos.y, pos.z + p.muzzleUp };
							const RE::NiPoint3 to{ t.x, t.y, t.z + p.chestUp };
							const auto         hit = WorldRay::Cast(from, to);
							x.lineClear = !hit.hit || hit.distance >= Dist(from.x, from.y, from.z, to.x, to.y, to.z) - 0.6f;
						}
					}
				}
				x.shotsInBurst = state.shotsInBurst;
				x.cool = state.cool;
				snap->xenos.push_back(x);
			}
			Apply(actor, species, state, a_seconds);
		});
		if (snap && !snap->xenos.empty()) {
			static bool logged = false;
			g_planner.Run(std::move(snap));
			if (!std::exchange(logged, true)) {
				REX::INFO("[XenoBrain] planning {} on the event bus.", SFCF::BusPlan::Planner<Batch>::Available() ? "on Jobs workers" : "inline (Jobs off)");
			}
		}
	}
}
