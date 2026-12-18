#include "Knockout.h"

#include "Config.h"

#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/B/BSScriptUtil.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/F/FormTypes.h"
#include "RE/G/GameVM.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESObjectWEAP.h"
#include "RE/T/TESRace.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <unordered_map>
#include <vector>

namespace MKO
{
	namespace
	{
		// Bethesda ACTOR_LIFE_STATE::kUnconscious. Papyrus SetUnconscious is
		// the preferred path; this is the native fallback if the VM is down.
		constexpr std::uint32_t kLifeUnconscious = 3;

		bool g_installed{ false };
		bool g_busy{ false };

		struct Pending
		{
			std::chrono::steady_clock::time_point until{};
			bool                                  convert{ false };
		};

		struct HealthSnap
		{
			float                                 health{ 0.0f };
			float                                 dmgMod{ 0.0f };
			float                                 maxHealth{ 0.0f };
			std::chrono::steady_clock::time_point when{};
		};

		std::unordered_map<RE::TESFormID, Pending> g_pending;
		std::unordered_map<RE::TESFormID, std::chrono::steady_clock::time_point> g_cool;
		std::unordered_map<RE::TESFormID, HealthSnap> g_snap;
		bool g_ticking{ false };

		[[nodiscard]] const Settings& Cfg()
		{
			return Config::Get().GetSettings();
		}

		[[nodiscard]] RE::Actor* Player()
		{
			return RE::PlayerCharacter::GetSingleton();
		}

		[[nodiscard]] RE::ActorValueInfo* HealthAV()
		{
			const auto av = RE::ActorValue::GetSingleton();
			return av ? av->health : nullptr;
		}

		void Snapshot(RE::Actor* a_actor, std::chrono::steady_clock::time_point a_now)
		{
			auto* health = HealthAV();
			if (!a_actor || !health || a_actor->IsDead()) {
				return;
			}
			HealthSnap snap;
			snap.health = a_actor->GetActorValue(*health);
			snap.dmgMod = a_actor->GetModifier(RE::ACTOR_VALUE_MODIFIER::kDamage, *health);
			snap.maxHealth = a_actor->GetPermanentActorValue(*health);
			snap.when = a_now;
			if (snap.maxHealth <= 0.0f) {
				snap.maxHealth = snap.health;
			}
			if (snap.health <= Cfg().threshold) {
				return;
			}
			g_snap[a_actor->GetFormID()] = snap;
		}

		[[nodiscard]] RE::Actor* CombatTarget(RE::Actor* a_caster)
		{
			if (!a_caster || a_caster->currentCombatTarget == 0) {
				return nullptr;
			}
			RE::BSPointerHandle<RE::TESObjectREFR> handle{};
			static_assert(sizeof(handle) == sizeof(RE::BSUntypedPointerHandle<>));
			reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle) =
				RE::BSUntypedPointerHandle<>{ a_caster->currentCombatTarget };
			auto* refr = RE::BSPointerHandleManagerInterface<RE::TESObjectREFR>::GetSmartPointer(handle).get();
			auto* actor = refr ? refr->As<RE::Actor>() : nullptr;
			if (!actor || actor->IsDead() || actor == a_caster) {
				return nullptr;
			}
			return actor;
		}

		// True when this blow spent more Health than they had left by more than
		// Slack, or they were still too healthy for a finishing KO.
		[[nodiscard]] bool IsOverkill(RE::Actor* a_victim, std::chrono::steady_clock::time_point a_now)
		{
			if (!a_victim) {
				return true;
			}

			const auto& cfg = Cfg();
			auto*       health = HealthAV();
			const auto  it = g_snap.find(a_victim->GetFormID());
			const bool  haveSnap = it != g_snap.end() &&
				(a_now - it->second.when) < std::chrono::seconds(3);

			float preHP = 0.0f;
			float maxHP = 0.0f;
			float dealt = 0.0f;

			if (haveSnap) {
				preHP = std::max(0.0f, it->second.health);
				maxHP = std::max(0.0f, it->second.maxHealth);
				const float postHP = health ? std::max(0.0f, a_victim->GetActorValue(*health)) : 0.0f;
				const float healthDelta = std::max(0.0f, preHP - postHP);
				float       modDelta = 0.0f;
				if (health) {
					modDelta = it->second.dmgMod -
						a_victim->GetModifier(RE::ACTOR_VALUE_MODIFIER::kDamage, *health);
					modDelta = std::abs(modDelta);
				}
				dealt = std::max(healthDelta, modDelta);
			} else if (a_victim->IsDead()) {
				// Never sampled them alive: treat a killing blow as a full-health
				// one-shot so we do not KO on overkill we cannot measure.
				maxHP = health ? std::max(0.0f, a_victim->GetPermanentActorValue(*health)) : 0.0f;
				preHP = maxHP;
				dealt = maxHP;
			} else {
				// Alive but untracked, already at the floor: a last-tick tap.
				return false;
			}

			if (cfg.overkillHealthFraction > 0.0f && maxHP > 0.0f) {
				if ((preHP / maxHP) > cfg.overkillHealthFraction) {
					if (cfg.verbose) {
						REX::INFO(
							"[MeleeKnockout] overkill '{}': {:.0f}/{:.0f} HP left ({:.0f}%).",
							a_victim->GetDisplayFullName(),
							preHP,
							maxHP,
							100.0f * preHP / maxHP);
					}
					return true;
				}
			}

			const float excess = dealt - preHP;
			if (excess > cfg.overkillSlack) {
				if (cfg.verbose) {
					REX::INFO(
						"[MeleeKnockout] overkill '{}': dealt {:.0f} into {:.0f} HP (excess {:.0f} > slack {:.0f}).",
						a_victim->GetDisplayFullName(),
						dealt,
						preHP,
						excess,
						cfg.overkillSlack);
				}
				return true;
			}
			return false;
		}

		[[nodiscard]] bool Roll(float a_chance)
		{
			if (a_chance >= 1.0f) {
				return true;
			}
			if (a_chance <= 0.0f) {
				return false;
			}
			static thread_local std::mt19937 rng{ std::random_device{}() };
			std::uniform_real_distribution<float> dist(0.0f, 1.0f);
			return dist(rng) < a_chance;
		}

		void Prune(std::chrono::steady_clock::time_point a_now)
		{
			for (auto it = g_pending.begin(); it != g_pending.end();) {
				if (it->second.until <= a_now) {
					it = g_pending.erase(it);
				} else {
					++it;
				}
			}
			for (auto it = g_cool.begin(); it != g_cool.end();) {
				if (it->second <= a_now) {
					it = g_cool.erase(it);
				} else {
					++it;
				}
			}
			const auto snapLife = std::chrono::seconds(4);
			for (auto it = g_snap.begin(); it != g_snap.end();) {
				if (a_now - it->second.when > snapLife) {
					it = g_snap.erase(it);
				} else {
					++it;
				}
			}
		}

		[[nodiscard]] bool OnCooldown(RE::TESFormID a_id, std::chrono::steady_clock::time_point a_now)
		{
			const auto it = g_cool.find(a_id);
			return it != g_cool.end() && it->second > a_now;
		}

		void MarkCooldown(RE::TESFormID a_id, std::chrono::steady_clock::time_point a_now)
		{
			const float seconds = Cfg().cooldown;
			if (seconds <= 0.0f) {
				return;
			}
			g_cool[a_id] = a_now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
				std::chrono::duration<float>(seconds));
		}

		[[nodiscard]] RE::TESObjectWEAP* WeaponOf(const RE::TESHitEvent& a_event)
		{
			if (a_event.usesHitData) {
				if (auto* form = a_event.hitData.weapon.object) {
					if (auto* weap = form->As<RE::TESObjectWEAP>()) {
						return weap;
					}
				}
			}
			if (a_event.sourceFormID == 0) {
				return nullptr;
			}
			return RE::TESForm::LookupByID<RE::TESObjectWEAP>(a_event.sourceFormID);
		}

		[[nodiscard]] bool KeywordOnWeapon(RE::TESObjectWEAP* a_weap, const std::vector<std::string>& a_names)
		{
			if (!a_weap || a_names.empty()) {
				return false;
			}
			for (const auto& name : a_names) {
				if (a_weap->HasKeywordString(name)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool LooksLikeMeleeWeapon(RE::TESObjectWEAP* a_weap)
		{
			if (!a_weap || !a_weap->weaponData) {
				return false;
			}
			const auto& data = a_weap->weaponData;
			return data->WeapDataMelee && !data->WeaponAmmoData;
		}

		[[nodiscard]] bool IsMeleeHit(const RE::TESHitEvent& a_event)
		{
			if (a_event.projectileFormID != 0) {
				return false;
			}

			const auto& cfg = Cfg();
			auto*       weap = WeaponOf(a_event);

			if (a_event.sourceFormID != 0) {
				auto* form = RE::TESForm::LookupByID(a_event.sourceFormID);
				if (form && !form->IsWeapon() && !weap) {
					// Explosion, spell, hazard — not a melee swing.
					return false;
				}
			}

			if (!weap) {
				return cfg.unarmed;
			}
			if (KeywordOnWeapon(weap, cfg.meleeKeywords)) {
				return true;
			}
			if (LooksLikeMeleeWeapon(weap)) {
				return true;
			}
			return cfg.includeBash;
		}

		[[nodiscard]] bool HasSkipKeyword(RE::Actor* a_actor)
		{
			const auto& names = Cfg().skipKeywords;
			auto*       npc = a_actor ? a_actor->GetNPC() : nullptr;
			if (!npc || names.empty()) {
				return false;
			}
			for (const auto& name : names) {
				if (npc->HasKeyword(name)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool InRange(RE::Actor* a_attacker, RE::Actor* a_victim)
		{
			const float range = Cfg().range;
			if (range <= 0.0f || !a_attacker || !a_victim) {
				return true;
			}
			const float distSq = a_attacker->GetPosition().GetSquaredDistance(a_victim->GetPosition());
			return distSq <= range * range;
		}

		[[nodiscard]] bool EligibleVictim(RE::Actor* a_victim, RE::Actor* a_attacker)
		{
			if (!a_victim || !a_attacker || a_victim == a_attacker) {
				return false;
			}

			const auto& cfg = Cfg();
			auto*       player = Player();

			if (player && a_victim == player && !cfg.affectPlayer) {
				return false;
			}
			if (cfg.playerOnly && a_attacker != player) {
				return false;
			}
			if (cfg.sneakOnly && !a_attacker->IsSneaking()) {
				return false;
			}
			if (cfg.skipTeammates && a_victim->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate)) {
				return false;
			}
			if (cfg.skipEssential &&
				(a_victim->boolFlags.all(RE::Actor::BOOL_FLAGS::kEssential) ||
				 a_victim->boolFlags.all(RE::Actor::BOOL_FLAGS::kProtected))) {
				return false;
			}
			if (HasSkipKeyword(a_victim)) {
				return false;
			}
			return true;
		}

		[[nodiscard]] RE::BSScript::IVirtualMachine* VM()
		{
			const auto game = RE::GameVM::GetSingleton();
			return game ? game->GetVM() : nullptr;
		}

		template <class... Args>
		bool CallActor(RE::Actor* a_actor, const char* a_function, Args... a_args)
		{
			auto* vm = VM();
			if (!vm || !a_actor) {
				return false;
			}

			auto&       policy = vm->GetObjectHandlePolicy();
			const auto  handle = policy.GetHandleForObject(
				RE::BSScript::GetVMTypeID<RE::Actor>(),
				a_actor);
			if (handle == policy.EmptyHandle()) {
				return false;
			}

			const RE::BSFixedString typeName{ "Actor" };
			const RE::BSFixedString funcName{ a_function };
			return vm->DispatchMethodCall(
				handle,
				typeName,
				funcName,
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					const auto push = [&](auto a_value) {
						RE::BSScript::Variable var;
						RE::BSScript::PackVariable(var, a_value);
						a_out.push_back(var);
					};
					(push(a_args), ...);
					return true;
				},
				nullptr,
				0);
		}

		void RestoreHealth(RE::Actor* a_victim)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			const float floor = Cfg().healthFloor;
			const float hp = a_victim->GetActorValue(*av->health);
			if (hp < floor) {
				a_victim->RestoreActorValue(*av->health, floor - hp);
			}
		}

		void DrainEM(RE::Actor* a_victim)
		{
			if (!Cfg().drainEM) {
				return;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->electromagneticHealth) {
				return;
			}
			const float em = a_victim->GetActorValue(*av->electromagneticHealth);
			if (em > 0.0f) {
				a_victim->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->electromagneticHealth, -em);
			}
		}

		[[nodiscard]] bool HealthAtOrBelowThreshold(RE::Actor* a_victim)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return a_victim->IsDead();
			}
			return a_victim->GetActorValue(*av->health) <= Cfg().threshold;
		}

		void KnockOut(RE::Actor* a_victim)
		{
			if (!a_victim || g_busy) {
				return;
			}

			g_busy = true;

			if (a_victim->IsDead()) {
				a_victim->Resurrect(false, false);
			}

			RestoreHealth(a_victim);
			DrainEM(a_victim);

			a_victim->StopCombat();
			(void)CallActor(a_victim, "StopCombatAlarm");
			if (!CallActor(a_victim, "SetUnconscious", true)) {
				a_victim->SetLifeState(kLifeUnconscious);
			}

			if (Cfg().verbose) {
				REX::INFO("[MeleeKnockout] KO '{}'.", a_victim->GetDisplayFullName());
			}

			g_busy = false;
		}

		void RememberHit(RE::Actor* a_victim, bool a_convert, std::chrono::steady_clock::time_point a_now)
		{
			const float window = std::max(Cfg().cooldown, 0.75f);
			Pending     pending;
			pending.convert = a_convert;
			pending.until = a_now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
				std::chrono::duration<float>(window));
			g_pending[a_victim->GetFormID()] = pending;
		}

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESHitEvent& a_event,
				RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				if (!Cfg().enabled) {
					return RE::BSEventNotifyControl::kContinue;
				}

				const auto now = std::chrono::steady_clock::now();
				Prune(now);

				auto* cause = a_event.cause.get();
				auto* target = a_event.target.get();
				auto* attacker = cause ? cause->As<RE::Actor>() : nullptr;
				auto* victim = target ? target->As<RE::Actor>() : nullptr;
				if (!victim) {
					return RE::BSEventNotifyControl::kContinue;
				}

				const bool melee = IsMeleeHit(a_event) &&
					EligibleVictim(victim, attacker) &&
					InRange(attacker, victim);

				if (melee) {
					const auto id = victim->GetFormID();
					if (!OnCooldown(id, now)) {
						const bool lethal = victim->IsDead() || HealthAtOrBelowThreshold(victim);
						const bool overkill = lethal && IsOverkill(victim, now);
						const bool convert = !overkill && Roll(Cfg().chance);
						RememberHit(victim, convert, now);

						if (convert && (Cfg().mode == Mode::AnyHit || lethal)) {
							KnockOut(victim);
							MarkCooldown(id, now);
						}
					}
				}

				if (!victim->IsDead() && !HealthAtOrBelowThreshold(victim)) {
					Snapshot(victim, now);
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class DeathSink final : public RE::BSTEventSink<RE::TESDeathEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESDeathEvent& a_event,
				RE::BSTEventSource<RE::TESDeathEvent>*) override
			{
				if (!Cfg().enabled || g_busy) {
					return RE::BSEventNotifyControl::kContinue;
				}

				auto* victim = a_event.actorDying.get();
				if (!victim) {
					return RE::BSEventNotifyControl::kContinue;
				}

				const auto now = std::chrono::steady_clock::now();
				Prune(now);

				const auto id = victim->GetFormID();
				if (OnCooldown(id, now)) {
					return RE::BSEventNotifyControl::kContinue;
				}

				const auto it = g_pending.find(id);
				if (it == g_pending.end() || !it->second.convert) {
					return RE::BSEventNotifyControl::kContinue;
				}

				auto* killer = a_event.actorKiller.get();
				if (killer && !EligibleVictim(victim, killer)) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (IsOverkill(victim, now)) {
					it->second.convert = false;
					return RE::BSEventNotifyControl::kContinue;
				}

				KnockOut(victim);
				MarkCooldown(id, now);
				g_pending.erase(it);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		HitSink   g_hits{};
		DeathSink g_deaths{};
	}

	void Install()
	{
		if (g_installed) {
			return;
		}

		auto* hits = RE::TESHitEvent::GetEventSource();
		auto* deaths = RE::TESDeathEvent::GetEventSource();
		if (!hits || !deaths) {
			REX::WARN("[MeleeKnockout] TESHitEvent / TESDeathEvent source missing.");
			return;
		}

		hits->RegisterSink(&g_hits);
		deaths->RegisterSink(&g_deaths);
		g_installed = true;

		if (!g_ticking && SFCF::MainThread::Available()) {
			g_ticking = true;
			SFCF::MainThread::PostPermanent([]() {
				if (!Cfg().enabled) {
					return;
				}
				auto* player = Player();
				if (!player) {
					return;
				}
				const auto now = std::chrono::steady_clock::now();
				if (auto* target = CombatTarget(player)) {
					Snapshot(target, now);
				}
			}, "TASK MeleeKnockout");
		}

		REX::INFO("[MeleeKnockout] TESHitEvent + TESDeathEvent sinks registered.");
	}
}
