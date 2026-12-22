#include "Hooks.h"

#include "Config.h"
#include "Game.h"
#include "Planner.h"

#include "Util/EngineSlotProbe.h"

#include "RE/A/Actor.h"
#include "RE/P/PlayerCharacter.h"
#include "../../CombatShields/Gate.h"
#include "REL/Trampoline.h"
#include "REX/LOG.h"

#include <Windows.h>
#include "REL/Relocation.h"
#include "../../ArcaneConduit/src/ProjectileHooks.h"

#include <chrono>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace FFR::Game
{
	std::uintptr_t Base() { return SFCF::EngineSlotProbe::Base(); }

	bool GroupIsTarget(void* a_group, const RE::Actor* a_actor)
	{
		using Fn = bool (*)(void*, const RE::Actor*);
		return a_group && reinterpret_cast<Fn>(Base() + kGroupIsTarget)(a_group, a_actor);
	}

	bool IsHostile(const RE::Actor* a_self, const RE::Actor* a_other)
	{
		using Fn = bool (*)(const RE::Actor*, const RE::Actor*);
		return reinterpret_cast<Fn>(Base() + kIsHostileToActor)(a_self, a_other);
	}

	int IntSetting(std::uintptr_t a_rva)
	{
		return *reinterpret_cast<const std::int32_t*>(Base() + a_rva + 8);
	}

	float FloatSetting(std::uintptr_t a_rva)
	{
		return *reinterpret_cast<const float*>(Base() + a_rva + 8);
	}
}

namespace FFR::Hooks
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		[[nodiscard]] RE::Actor* Player()
		{
			return RE::PlayerCharacter::GetSingleton();
		}

		// ---- 1. damage gate ---------------------------------------------------

		// Should a hit the game refused (target not in the attacker's combat
		// targets) go through anyway?
		[[nodiscard]] bool LetFriendlyHitThrough(const RE::Actor* a_attacker, const RE::TESObjectREFR* a_target)
		{
			const auto& cfg = Cfg();
			if (!cfg.enabled || !a_attacker || !Game::IsActor(a_target) || a_target == a_attacker) {
				return false;
			}
			const auto* player = Player();
			if (a_attacker == player) {
				return false;  // the player's own hits never come through here
			}
			if (a_target == player && !cfg.hitPlayer) {
				return false;
			}
			if (!cfg.followersHitAllies && Game::IsPlayerTeammate(a_attacker)) {
				return false;
			}
			return true;
		}

		bool (*previousProjectile)(RE::Actor*,RE::TESObjectREFR*){};
        bool (*previousMelee)(void*,const RE::Actor*){};
        bool ProjectileGate(RE::Actor* a_shooter, RE::TESObjectREFR* a_target)
		{
			const bool vanilla = previousProjectile ? previousProjectile(a_shooter,a_target) : Game::VCall<bool>(a_shooter, Game::kVSlotMayHitInCombat, a_target);
			const bool allowed = vanilla || (Cfg().projectiles && LetFriendlyHitThrough(a_shooter, a_target));
			return allowed && !CombatShields::intercept(a_shooter, a_target, CombatShields::Strike::projectile);
		}

		bool MeleeGate(void* a_group, RE::Actor* a_victim, RE::Actor* a_attacker)
		{
			const bool vanilla = a_group && previousMelee(a_group, a_victim);
			const bool allowed = vanilla || (Cfg().melee && LetFriendlyHitThrough(a_attacker, a_victim));
			return allowed && !CombatShields::intercept(a_attacker, a_victim, CombatShields::Strike::melee);
		}

		// ---- 2. hit tolerance ---------------------------------------------------

		struct HitMemory
		{
			int               count{ 0 };
			Clock::time_point last{};
		};
		std::mutex                                       g_hitLock;
		std::unordered_map<std::uint64_t, HitMemory>     g_hits;  // (victim << 32) | attacker

		using ReactionFn = void (*)(RE::Actor*, RE::Actor*, void*, void*);
		ReactionFn g_reaction[std::size(Game::kSiteReaction)]{};

		[[nodiscard]] int Allowed(bool a_victimInCombat)
		{
			const auto& cfg = Cfg();
			auto pick = [](int a_ini, std::uintptr_t a_setting) { return a_ini >= 0 ? a_ini : Game::IntSetting(a_setting); };
			if (cfg.relation == Relation::Ally) {
				return a_victimInCombat ? pick(cfg.allyHitCombatAllowed, Game::kSetAllyHitCombat) :
				                          pick(cfg.allyHitNonCombatAllowed, Game::kSetAllyHitNonCombat);
			}
			return a_victimInCombat ? pick(cfg.friendHitCombatAllowed, Game::kSetFriendHitCombat) :
			                          pick(cfg.friendHitNonCombatAllowed, Game::kSetFriendHitNonCombat);
		}

		// True: swallow this hit's reaction (the victim lets it go).
		[[nodiscard]] bool Tolerate(RE::Actor* a_victim, RE::Actor* a_attacker)
		{
			const auto& cfg = Cfg();
			if (!cfg.enabled || !cfg.tolerance || !a_victim || !a_attacker || a_victim == a_attacker) {
				return false;
			}
			const auto* player = Player();
			// The player and the player's teammates already get the game's own friend counting.
			if (a_attacker == player || a_victim == player || Game::IsPlayerTeammate(a_attacker)) {
				return false;
			}
			if (a_victim->IsDead() || a_attacker->IsDead()) {
				return false;
			}
			// Genuine enemies react as before.
			if (Game::IsHostile(a_victim, a_attacker)) {
				return false;
			}
			if (void* g = Game::CombatGroup(a_victim); g && Game::GroupIsTarget(g, a_attacker)) {
				return false;
			}

			const int allowed = Allowed(Game::InCombat(a_victim));
			if (allowed >= 1000) {
				return true;  // same rule as the game: 1000+ = ignore every hit
			}
			if (allowed <= 0) {
				return false;
			}
			float memory = cfg.hitMemorySeconds >= 0.0f ? cfg.hitMemorySeconds : Game::FloatSetting(Game::kSetFriendHitTimer);
			if (!(memory > 0.0f) || memory > 600.0f) {
				memory = 5.0f;
			}

			const auto key = (static_cast<std::uint64_t>(a_victim->GetFormID()) << 32) | a_attacker->GetFormID();
			const auto now = Clock::now();
			std::scoped_lock lock(g_hitLock);
			auto& h = g_hits[key];
			if (h.count > 0 && now - h.last > std::chrono::duration<float>(memory)) {
				h.count = 0;
			}
			++h.count;
			h.last = now;
			if (g_hits.size() > 2048) {
				std::erase_if(g_hits, [&](const auto& kv) { return now - kv.second.last > std::chrono::duration<float>(memory); });
			}
			const bool keep = h.count <= allowed;
			if (cfg.verbose) {
				REX::INFO("[FriendlyFire] {:08X} hit by {:08X}: {}/{} -> {}", a_victim->GetFormID(), a_attacker->GetFormID(),
					h.count, allowed, keep ? "tolerated" : "turns hostile");
			}
			return keep;
		}

		template<std::size_t I> void Reaction(RE::Actor* a_victim, RE::Actor* a_attacker, void* a_weapon, void* a_extra)
		{
			if (Tolerate(a_victim, a_attacker)) {
				return;
			}
			g_reaction[I](a_victim, a_attacker, a_weapon, a_extra);
		}

		// ---- 3. careful aim -----------------------------------------------------

		using LineOfFireFn = char (*)(void*, void*, RE::TESObjectREFR*, float*, float*, float*, float*);
		LineOfFireFn g_lineOfFire[std::size(Game::kSiteLineOfFire)]{};

		template<std::size_t I> char LineOfFire(void* a_ctl, void* a_shooterInfo, RE::TESObjectREFR* a_target, float* a_muzzle, float* a_aim, float* a_shooterPos, float* a_outHit)
		{
			const char clear = g_lineOfFire[I](a_ctl, a_shooterInfo, a_target, a_muzzle, a_aim, a_shooterPos, a_outHit);
			const auto& cfg = Cfg();
			if (!clear || !cfg.enabled || !cfg.carefulAim || !a_shooterInfo || !a_muzzle || !a_aim) {
				return clear;
			}
			const auto* shooter = *reinterpret_cast<RE::Actor* const*>(reinterpret_cast<std::uintptr_t>(a_shooterInfo) + 8);
			if (!Game::IsActor(shooter)) {
				return clear;
			}
			const Planner::Vec muzzle{ a_muzzle[0], a_muzzle[1], a_muzzle[2] };
			const Planner::Vec aim{ a_aim[0], a_aim[1], a_aim[2] };
			return Planner::WouldHitFriendlies(shooter, a_target, muzzle, aim) ? 0 : clear;
		}

		// ---- installing -----------------------------------------------------------

		[[nodiscard]] bool BytesAre(std::uintptr_t a_site, std::initializer_list<std::uint8_t> a_bytes)
		{
			return std::memcmp(reinterpret_cast<const void*>(a_site), a_bytes.begin(), a_bytes.size()) == 0;
		}

		// Stub for the melee site: the attacker is in r15 there, not in an argument.
		//   mov r8, r15 ; jmp [rip+0] ; dq MeleeGate
		[[nodiscard]] std::uintptr_t MakeMeleeStub(REL::Trampoline& a_tramp)
		{
			constexpr std::uint8_t code[] = { 0x4D, 0x8B, 0xC7, 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
			auto* mem = static_cast<std::uint8_t*>(a_tramp.allocate(sizeof(code) + 8));
			std::memcpy(mem, code, sizeof(code));
			const auto target = reinterpret_cast<std::uintptr_t>(&MeleeGate);
			std::memcpy(mem + sizeof(code), &target, 8);
			return reinterpret_cast<std::uintptr_t>(mem);
		}
	}

	void Install()
	{
		const auto base = Game::Base();
		if (!base) {
			REX::INFO("[FriendlyFire] not Starfield 1.16.244: left alone.");
			return;
		}
		const auto& cfg = Cfg();

		using ARC::ProjectileHooks::predecessor;
        auto& tramp=REL::GetTrampoline();
        const auto projectile=base+Game::kSiteProjectileGate;
        const auto melee=base+Game::kSiteMeleeGate;
        static bool installed{};
        if (installed) return;
        installed=true;
        previousProjectile=reinterpret_cast<decltype(previousProjectile)>(predecessor(projectile,true));
        const bool projOk=BytesAre(projectile-3,{0x49,0x8b,0xcf}) && BytesAre(projectile+6,{0x84,0xc0}) &&
            (BytesAre(projectile,{0xff,0x90,8,11,0,0}) || (previousProjectile && previousProjectile!=&ProjectileGate));
        if (projOk) tramp.write_call<6>(projectile,reinterpret_cast<std::uintptr_t>(&ProjectileGate));
        previousMelee=reinterpret_cast<decltype(previousMelee)>(predecessor(melee));
        const bool meleeOk=previousMelee && BytesAre(melee+5,{0x84,0xc0,0x0f,0x84});
        if (meleeOk) tramp.write_call<5>(melee,MakeMeleeStub(tramp));

        // Each site may have a different owner. Never share its predecessor.
        auto install=[&](auto rva,auto& previous,auto hook,std::initializer_list<std::uint8_t> after) {
            const auto site=base+rva;
            auto next=predecessor(site);
            if (!next || next==reinterpret_cast<std::uintptr_t>(hook) || !BytesAre(site+5,after)) return false;
            previous=reinterpret_cast<decltype(hook)>(next);
            tramp.write_call<5>(site,reinterpret_cast<std::uintptr_t>(hook));
            return true;
        };
        int reactions=0, aims=0;
        if (cfg.tolerance) {
            reactions+=install(Game::kSiteReaction[0],g_reaction[0],&Reaction<0>,{0x49,0x8b,6});
            reactions+=install(Game::kSiteReaction[1],g_reaction[1],&Reaction<1>,{0x90,0x48,0x8b});
        }
        if (cfg.carefulAim) {
            aims+=install(Game::kSiteLineOfFire[0],g_lineOfFire[0],&LineOfFire<0>,{0x0f,0xb6,0xf0});
            aims+=install(Game::kSiteLineOfFire[1],g_lineOfFire[1],&LineOfFire<1>,{0x0f,0xb6,0xf8});
            aims+=install(Game::kSiteLineOfFire[2],g_lineOfFire[2],&LineOfFire<2>,{0x0f,0xb6,0xd8});
            if (aims) Planner::Install();
        }
        REX::INFO("[FriendlyFire] MadScience reaction sites {}/2, aim sites {}/3",reactions,aims);
        const bool reactOk=reactions==2, lofOk=aims==3;
        REX::INFO("[FriendlyFire] projectile gate {}, melee gate {}, hit tolerance {}, careful aim {}.",
			projOk ? "on" : "SITE MISMATCH", meleeOk ? "on" : "SITE MISMATCH",
			!cfg.tolerance ? "off" : (reactOk ? "on" : (reactions ? "partial" : "SITE MISMATCH")),
			!cfg.carefulAim ? "off" : (lofOk ? "on" : (aims ? "partial" : "SITE MISMATCH")));
	}
}
