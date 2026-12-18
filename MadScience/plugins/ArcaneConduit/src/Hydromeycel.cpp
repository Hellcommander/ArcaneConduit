#include "XenoMaster.h"
#include "Hydromeycel.h"

#include "Audio.h"
#include "BodyMaterial.h"
#include "Config.h"

#include "Util/BusPlan.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/ProcessActors.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSListForm.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/P/ProcessLists.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <cmath>
#include <memory>
#include <unordered_map>
#include <vector>

namespace ARC::Hydromeycel
{
	namespace
	{
		bool        g_enabled{ true };
		bool        g_mist{ true };
		float       g_alertRange{ 780.0f };
		float       g_huntRange{ 280.0f };
		float       g_mistRadius{ 320.0f };
		float       g_quietSpeed{ 55.0f };
		float       g_quietScale{ 0.42f };
		float       g_mistCooldown{ 8.0f };
		float       g_huntMistInterval{ 6.5f };
		float       g_alertHold{ 1.8f };
		float       g_hitCooldown{ 1.4f };
		std::string g_speciesEditorID{ "KW_HydromeycelSpecies" };
		std::string g_mistSpell{ "Arc_Spell_HydroMist" };
		std::string g_tissueSpell{ "Arc_Spell_HydroTissueToxin" };
		std::string g_enzymeSpell{ "Arc_Spell_HydroEnzyme" };
		std::string g_membraneSpell{ "Arc_Spell_HydroMembrane" };
		std::string g_mistHazd{ "Arc_Hazd_HydroMist" };
		std::string g_poolHazd{ "Arc_Hazd_HydroMistPool" };
		std::string g_burstExpl{ "Arc_Expl_HydroMistBurst" };
		std::string g_xmList{ "Arc_FLST_XM_Hydromeycel" };
		std::string g_npcEditorID{ "Arc_NPC_HydromeycelMistCrawler" };

		RE::BGSKeyword* g_species{ nullptr };
		RE::SpellItem*  g_slow{ nullptr };
		RE::SpellItem*  g_tissue{ nullptr };
		RE::SpellItem*  g_enzyme{ nullptr };
		RE::SpellItem*  g_membrane{ nullptr };
		RE::TESForm*    g_puff{ nullptr };
		RE::TESForm*    g_pool{ nullptr };
		RE::TESForm*    g_burst{ nullptr };

		enum class Phase : std::uint8_t
		{
			Rest = 0,
			Alert = 1,
			Mist = 2,
			Hunt = 3,
		};

		struct ActorState
		{
			Phase phase{ Phase::Rest };
			float alertAge{ 0.0f };
			float mistCool{ 0.0f };
			float huntPulse{ 0.0f };
			bool  deadHandled{ false };
			std::uint32_t loopSound{ 0 };
		};

		std::unordered_map<std::uint32_t, ActorState> g_actors;
		std::unordered_map<std::uint32_t, float>      g_hitCool;
		std::vector<RE::Actor*>                       g_live;
		bool                                          g_installed{ false };
		bool                                          g_injected{ false };
		float                                         g_scanCool{ 0.0f };
		RE::NiPoint3                                  g_lastPlayerPos{};
		bool                                          g_havePlayerPos{ false };

		[[nodiscard]] bool IsHydromeycel(RE::Actor* a_actor)
		{
			return a_actor && g_species && a_actor->HasKeyword(g_species);
		}

		void PlaceExpl(RE::TESForm* a_form, RE::TESObjectREFR* a_at)
		{
			if (a_form && a_at) {
				(void)VmBridge::PlaceExplosion(a_form->GetFormID(), a_at);
			}
		}

		void PlaceHaz(RE::TESForm* a_form, RE::TESObjectREFR* a_at)
		{
			if (a_form && a_at) {
				(void)VmBridge::PlaceHazard(a_form->GetFormID(), a_at);
			}
		}

		void StopMistLoop(ActorState& a_st)
		{
			Audio::Release(a_st.loopSound);
		}

		void EnsureMistLoop(ActorState& a_st, RE::TESObjectREFR* a_at)
		{
			if (!a_at) {
				return;
			}
			if (!a_st.loopSound) {
				a_st.loopSound = Audio::Play("hydromeycel_loop", a_at->GetPosition(), true);
			} else {
				Audio::Move(a_st.loopSound, a_at->GetPosition());
			}
		}

		void ApplyToxinsToPrey(RE::Actor* a_crawler, RE::Actor* a_prey, bool a_includePeptide)
		{
			if (!a_crawler || !a_prey) {
				return;
			}
			const float dist = a_crawler->GetPosition().GetDistance(a_prey->GetPosition());
			if (dist > g_mistRadius) {
				return;
			}
			// Distinct families: peptide hitch + oxygen, then enzyme decay + corrosive.
			if (a_includePeptide && g_slow) {
				(void)VmBridge::CastSpell(a_crawler, g_slow, a_prey);
			}
			if (g_tissue) {
				(void)VmBridge::CastSpell(a_crawler, g_tissue, a_prey);
			}
		}

		void ApplyMist(RE::Actor* a_crawler, RE::Actor* a_prey, ActorState* a_st)
		{
			if (!g_mist || !a_crawler) {
				return;
			}
			PlaceHaz(g_puff, a_crawler);
			PlaceExpl(g_burst, a_crawler);
			Audio::Play("hydromeycel_mist", a_crawler->GetPosition(), false);
			if (a_st) {
				EnsureMistLoop(*a_st, a_crawler);
			}
			ApplyToxinsToPrey(a_crawler, a_prey, true);
		}

		void ApplyPool(RE::Actor* a_crawler, ActorState* a_st)
		{
			PlaceHaz(g_pool, a_crawler);
			PlaceExpl(g_burst, a_crawler);
			if (a_crawler) {
				Audio::Play("hydromeycel_settle", a_crawler->GetPosition(), false);
			}
			if (a_st) {
				StopMistLoop(*a_st);
			}
			// Residual corpse / settle cloud stays poisonous.
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				ApplyToxinsToPrey(a_crawler, player, true);
			}
		}

		void ApplyEnzyme(RE::Actor* a_crawler, RE::Actor* a_prey)
		{
			if (!a_crawler || !a_prey) {
				return;
			}
			Audio::Play("hydromeycel_enzyme", a_crawler->GetPosition(), false);
			if (g_enzyme) {
				(void)VmBridge::CastSpell(a_crawler, g_enzyme, a_prey);
			}
			// Spicule inject is its own toxin family (stagger + precursor hitch).
			// Do not piggyback peptide mist / tissue enzyme here.
		}

		void ApplyMembrane(RE::Actor* a_crawler, RE::Actor* a_striker)
		{
			if (!a_crawler || !a_striker || !g_membrane) {
				return;
			}
			(void)VmBridge::CastSpell(a_crawler, g_membrane, a_striker);
		}

		void Enter(ActorState& a_st, Phase a_phase, RE::Actor* a_crawler, RE::Actor* a_player)
		{
			if (a_st.phase == a_phase) {
				return;
			}
			const auto prev = a_st.phase;
			a_st.phase = a_phase;
			a_st.alertAge = 0.0f;
			if (a_phase == Phase::Mist || a_phase == Phase::Hunt) {
				if (a_st.mistCool <= 0.0f) {
					ApplyMist(a_crawler, a_player, &a_st);
					a_st.mistCool = g_mistCooldown;
					a_st.huntPulse = g_huntMistInterval;
				} else if (a_crawler) {
					EnsureMistLoop(a_st, a_crawler);
				}
			}
			if (a_phase == Phase::Rest) {
				if (prev == Phase::Mist || prev == Phase::Hunt) {
					ApplyPool(a_crawler, &a_st);
				} else {
					StopMistLoop(a_st);
				}
			}
		}

		void InjectXenoMaster()
		{
			XenoMaster::Inject("Hydromeycel", g_xmList, g_speciesEditorID, g_npcEditorID, g_injected);
		}

		void ScanLive()
		{
			SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kAll, [](RE::Actor* a_actor) {
				if (IsHydromeycel(a_actor) && !a_actor->IsDead()) {
					RegisterActor(a_actor);
				}
			});
		}

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESHitEvent& a_event,
				RE::BSTEventSource<RE::TESHitEvent>* /*a_source*/) override
			{
				if (!g_enabled) {
					return RE::BSEventNotifyControl::kContinue;
				}

				auto* cause = a_event.cause.get();
				auto* target = a_event.target.get();
				auto* attacker = cause ? cause->As<RE::Actor>() : nullptr;
				auto* victim = target ? target->As<RE::Actor>() : nullptr;
				if (!attacker || !victim || victim == attacker) {
					return RE::BSEventNotifyControl::kContinue;
				}

				auto* player = RE::PlayerCharacter::GetSingleton();

				if (IsHydromeycel(victim) && !IsHydromeycel(attacker)) {
					RegisterActor(victim);
					const auto id = static_cast<std::uint32_t>(victim->GetFormID());
					auto&      st = g_actors[id];
					// Membrane contact toxin — striking the mat is chemically hostile.
					ApplyMembrane(victim, attacker);
					Enter(st, Phase::Hunt, victim, player);
					if (st.mistCool <= 0.0f) {
						ApplyMist(victim, attacker, &st);
						st.mistCool = g_mistCooldown;
					}
				}

				if (victim->IsDead()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (!IsHydromeycel(attacker)) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (a_event.projectileFormID != 0) {
					return RE::BSEventNotifyControl::kContinue;
				}

				const auto preyID = static_cast<std::uint32_t>(victim->GetFormID());
				if (g_hitCool.contains(preyID)) {
					return RE::BSEventNotifyControl::kContinue;
				}
				RegisterActor(attacker);
				ApplyEnzyme(attacker, victim);
				g_hitCool[preyID] = g_hitCooldown;
				const auto id = static_cast<std::uint32_t>(attacker->GetFormID());
				Enter(g_actors[id], Phase::Hunt, attacker, player);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		HitSink g_sink;

		// --- Phase planning on the event bus (SFCF::BusPlan) -------------------
		// main tick: crawlers (phase, timers, position) and the player, as plain data;
		// worker: Rest/Alert/Mist/Hunt transitions and when to pulse mist;
		// main tick: Enter() / ApplyMist() on the live crawler, Creature.Xeno.Hydromeycel.* events.
		// Timers, the mist loop and death handling stay per frame in Update.
		struct Crawler
		{
			std::uint32_t id;
			float         x, y, z;
			Phase         phase;
			float         alertAge, mistCool, huntPulse;
		};

		struct Step
		{
			std::uint32_t id;
			Phase         from;
			Phase         next;
			bool          pulse;
		};

		struct Batch : SFCF::BusPlan::BatchBase
		{
			std::vector<Crawler> crawlers;
			bool                 player{ false };
			float                px{ 0 }, py{ 0 }, pz{ 0 };
			float                detect{ 0 }, hunt{ 0 }, alertHold{ 0 };
			std::vector<Step>    out;
		};

		void Work(Batch& a_batch)
		{
			for (const auto& c : a_batch.crawlers) {
				Step step{ c.id, c.phase, c.phase, false };
				if (!a_batch.player) {
					step.next = Phase::Rest;
					a_batch.out.push_back(step);
					continue;
				}
				const float dx = a_batch.px - c.x, dy = a_batch.py - c.y, dz = a_batch.pz - c.z;
				const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
				switch (c.phase) {
				case Phase::Rest:
					if (dist <= a_batch.detect) {
						step.next = Phase::Alert;
					}
					break;
				case Phase::Alert:
					if (dist > a_batch.detect * 1.35f) {
						step.next = Phase::Rest;
					} else if (c.alertAge >= a_batch.alertHold) {
						step.next = Phase::Mist;
					}
					break;
				case Phase::Mist:
					if (dist > a_batch.detect * 1.35f) {
						step.next = Phase::Rest;
					} else if (dist <= a_batch.hunt || c.alertAge >= 2.4f) {
						step.next = Phase::Hunt;
					}
					break;
				case Phase::Hunt:
					if (dist > a_batch.detect * 1.6f) {
						step.next = Phase::Rest;
					} else {
						step.pulse = c.huntPulse <= 0.0f && c.mistCool <= 0.0f;
					}
					break;
				}
				a_batch.out.push_back(step);
			}
		}

		void ApplySteps(Batch& a_batch)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			for (const auto& step : a_batch.out) {
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(step.id);
				if (!actor || actor->IsDead()) {
					continue;
				}
				auto it = g_actors.find(step.id);
				if (it == g_actors.end() || it->second.phase != step.from) {
					continue;
				}
				auto& st = it->second;
				if (step.next != st.phase) {
					Enter(st, step.next, actor, player);
					SFCF::Bus::Event e;
					e.topic = "Creature.Xeno.Hydromeycel.Phase";
					e.form = step.id;
					e.value = static_cast<std::int64_t>(step.next);
					e.coalesce = true;
					(void)SFCF::Bus::Publish(std::move(e));
				} else if (step.pulse && st.phase == Phase::Hunt && st.huntPulse <= 0.0f && st.mistCool <= 0.0f && player) {
					ApplyMist(actor, player, &st);
					st.mistCool = g_mistCooldown;
					st.huntPulse = g_huntMistInterval;
					SFCF::Bus::Event e;
					e.topic = "Creature.Xeno.Hydromeycel.Mist";
					e.form = step.id;
					e.other = static_cast<std::uint32_t>(player->GetFormID());
					(void)SFCF::Bus::Publish(std::move(e));
				}
			}
		}

		SFCF::BusPlan::Planner<Batch> g_planner{ "AI.Xeno.Hydromeycel.Plan.Result", &Work, &ApplySteps };
		float                         g_planCool{ 0.0f };
		constexpr float               kPlanInterval{ 0.3f };
	}

	void Load()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		if (ini.Exists()) {
			g_enabled = ini.GetBool("Hydromeycel", "bEnabled", g_enabled);
			g_mist = ini.GetBool("Hydromeycel", "bMist", g_mist);
			g_alertRange = ini.GetFloat("Hydromeycel", "fAlertRange", g_alertRange);
			g_huntRange = ini.GetFloat("Hydromeycel", "fHuntRange", g_huntRange);
			g_mistRadius = ini.GetFloat("Hydromeycel", "fMistRadius", g_mistRadius);
			g_quietSpeed = ini.GetFloat("Hydromeycel", "fQuietSpeed", g_quietSpeed);
			g_quietScale = ini.GetFloat("Hydromeycel", "fQuietDetectScale", g_quietScale);
			g_mistCooldown = ini.GetFloat("Hydromeycel", "fMistCooldown", g_mistCooldown);
			g_huntMistInterval = ini.GetFloat("Hydromeycel", "fHuntMistInterval", g_huntMistInterval);
			g_alertHold = ini.GetFloat("Hydromeycel", "fAlertHold", g_alertHold);
			g_hitCooldown = ini.GetFloat("Hydromeycel", "fHitCooldown", g_hitCooldown);
			g_speciesEditorID = ini.GetString("Hydromeycel", "sSpeciesKeyword", g_speciesEditorID);
			g_mistSpell = ini.GetString("Hydromeycel", "sMistSpell", g_mistSpell);
			g_tissueSpell = ini.GetString("Hydromeycel", "sTissueSpell", g_tissueSpell);
			g_enzymeSpell = ini.GetString("Hydromeycel", "sEnzymeSpell", g_enzymeSpell);
			g_membraneSpell = ini.GetString("Hydromeycel", "sMembraneSpell", g_membraneSpell);
			g_mistHazd = ini.GetString("Hydromeycel", "sMistHazard", g_mistHazd);
			g_poolHazd = ini.GetString("Hydromeycel", "sMistPoolHazard", g_poolHazd);
			g_burstExpl = ini.GetString("Hydromeycel", "sMistBurstExplosion", g_burstExpl);
		}
		// Ranges and the quiet speed are authored in legacy units (70 per metre); positions are
		// metres on 1.16.244, so 780 "units" was a 780 m alert range. Convert once here.
		g_alertRange = FromLegacyUnits(g_alertRange);
		g_huntRange = FromLegacyUnits(g_huntRange);
		g_mistRadius = FromLegacyUnits(g_mistRadius);
		g_quietSpeed = FromLegacyUnits(g_quietSpeed);
	}

	void Init()
	{
		g_species = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_speciesEditorID);
		g_slow = SFCF::Forms::ByEditorID<RE::SpellItem>(g_mistSpell);
		g_tissue = SFCF::Forms::ByEditorID<RE::SpellItem>(g_tissueSpell);
		g_enzyme = SFCF::Forms::ByEditorID<RE::SpellItem>(g_enzymeSpell);
		g_membrane = SFCF::Forms::ByEditorID<RE::SpellItem>(g_membraneSpell);
		g_puff = SFCF::Forms::ByEditorID(g_mistHazd);
		g_pool = SFCF::Forms::ByEditorID(g_poolHazd);
		g_burst = SFCF::Forms::ByEditorID(g_burstExpl);
		g_actors.clear();
		g_live.clear();
		g_hitCool.clear();
		g_havePlayerPos = false;
		g_injected = false;

		if (!g_enabled) {
			REX::INFO("[Hydromeycel] disabled.");
			return;
		}
		if (!g_species) {
			REX::WARN("[Hydromeycel] species keyword '{}' missing.", g_speciesEditorID);
		}
		if (!g_slow) {
			REX::WARN("[Hydromeycel] mist spell '{}' missing.", g_mistSpell);
		}
		if (!g_enzyme) {
			REX::WARN("[Hydromeycel] enzyme spell '{}' missing.", g_enzymeSpell);
		}
		if (!g_tissue) {
			REX::WARN("[Hydromeycel] tissue spell '{}' missing.", g_tissueSpell);
		}
		if (!g_membrane) {
			REX::WARN("[Hydromeycel] membrane spell '{}' missing.", g_membraneSpell);
		}
		if (!g_puff || !g_pool) {
			REX::WARN("[Hydromeycel] mist hazards missing.");
		}
		REX::INFO(
			"[Hydromeycel] enabled={} mist={} alert={:.0f} hunt={:.0f} "
			"puff={} pool={} burst={} slow={} tissue={} enzyme={} membrane={}",
			g_enabled,
			g_mist,
			g_alertRange,
			g_huntRange,
			g_puff != nullptr,
			g_pool != nullptr,
			g_burst != nullptr,
			g_slow != nullptr,
			g_tissue != nullptr,
			g_enzyme != nullptr,
			g_membrane != nullptr);
		InjectXenoMaster();
	}

	void Install()
	{
		if (g_installed) {
			return;
		}
		auto* source = RE::TESHitEvent::GetEventSource();
		if (!source) {
			REX::WARN("[Hydromeycel] TESHitEvent source missing.");
			return;
		}
		source->RegisterSink(&g_sink);
		g_installed = true;
		REX::INFO("[Hydromeycel] TESHitEvent sink registered.");
	}

	void RegisterActor(RE::Actor* a_actor)
	{
		if (!g_enabled || !a_actor) {
			return;
		}
		const auto id = static_cast<std::uint32_t>(a_actor->GetFormID());
		g_actors.try_emplace(id);
		if (std::find(g_live.begin(), g_live.end(), a_actor) == g_live.end()) {
			g_live.push_back(a_actor);
		}
	}

	void OnDeath(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return;
		}
		BodyMaterial::OnDeath(a_actor);
		const auto id = static_cast<std::uint32_t>(a_actor->GetFormID());
		if (auto it = g_actors.find(id); it != g_actors.end()) {
			StopMistLoop(it->second);
			it->second.deadHandled = true;
			it->second.phase = Phase::Rest;
		}
		PlaceHaz(g_pool, a_actor);
		PlaceExpl(g_burst, a_actor);
		Audio::Play("hydromeycel_death", a_actor->GetPosition(), false);
		if (auto* player = RE::PlayerCharacter::GetSingleton()) {
			ApplyToxinsToPrey(a_actor, player, true);
		}
		std::erase(g_live, a_actor);
	}

	std::int32_t State(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return -1;
		}
		const auto it = g_actors.find(static_cast<std::uint32_t>(a_actor->GetFormID()));
		if (it == g_actors.end()) {
			return -1;
		}
		return static_cast<std::int32_t>(it->second.phase);
	}

	void Update(float a_seconds)
	{
		if (!g_enabled || a_seconds <= 0.0f) {
			return;
		}

		for (auto it = g_hitCool.begin(); it != g_hitCool.end();) {
			it->second -= a_seconds;
			if (it->second <= 0.0f) {
				it = g_hitCool.erase(it);
			} else {
				++it;
			}
		}

		g_scanCool -= a_seconds;
		if (g_scanCool <= 0.0f) {
			ScanLive();
			g_scanCool = 0.45f;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		float playerSpeed = 0.0f;
		if (player) {
			const auto pos = player->GetPosition();
			if (g_havePlayerPos) {
				playerSpeed = pos.GetDistance(g_lastPlayerPos) / a_seconds;
			}
			g_lastPlayerPos = pos;
			g_havePlayerPos = true;
		}
		const float detect = (playerSpeed < g_quietSpeed) ? (g_alertRange * g_quietScale) : g_alertRange;

		std::shared_ptr<Batch> snap;
		g_planCool -= a_seconds;
		if (g_planCool <= 0.0f) {
			g_planCool = kPlanInterval;
			snap = std::make_shared<Batch>();
			snap->detect = detect;
			snap->hunt = g_huntRange;
			snap->alertHold = g_alertHold;
			if (player && !player->IsDead()) {
				const auto pp = player->GetPosition();
				snap->player = true;
				snap->px = pp.x, snap->py = pp.y, snap->pz = pp.z;
			}
		}

		std::erase_if(g_live, [](RE::Actor* actor) {
			return !actor;
		});

		for (auto* actor : g_live) {
			const auto id = static_cast<std::uint32_t>(actor->GetFormID());
			auto&      st = g_actors[id];
			st.mistCool = std::max(0.0f, st.mistCool - a_seconds);
			st.huntPulse = std::max(0.0f, st.huntPulse - a_seconds);

			if (actor->IsDead()) {
				if (!st.deadHandled) {
					OnDeath(actor);
				}
				continue;
			}

			if (!player || player->IsDead()) {
				if (st.phase != Phase::Rest) {
					Enter(st, Phase::Rest, actor, nullptr);
				}
				continue;
			}

			// Timers and the mist loop run every frame; the transitions are planned on the bus.
			if (st.phase == Phase::Alert || st.phase == Phase::Mist) {
				st.alertAge += a_seconds;
			}
			if (st.phase == Phase::Mist || st.phase == Phase::Hunt) {
				EnsureMistLoop(st, actor);
			}
			if (snap) {
				const auto p = actor->GetPosition();
				snap->crawlers.push_back({ id, p.x, p.y, p.z, st.phase, st.alertAge, st.mistCool, st.huntPulse });
			}
		}
		if (snap && !snap->crawlers.empty()) {
			g_planner.Run(std::move(snap));
		}
	}
}
