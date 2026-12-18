#include "ChargeMode.h"
#include "WeaponRunes.h"
#include "../../DualWield/src/DualWield.h"

#include "Behaviour.h"
#include "DualCast.h"
#include <atomic>

#include "Config.h"
#include "Essence.h"
#include "Input.h"
#include "LiveProjectile.h"
#include "SpellGrid.h"
#include "Targeting.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSContainer.h"
#include "RE/B/BSFixedString.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <format>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace ARC::ChargeMode
{
	namespace
	{
		struct ChargeBlock
		{
			void*         head[2];       // 0x00 (component header, untouched)
			float         fullSeconds;   // 0x10
			float         minPower;      // 0x14
			float         critBonus;     // 0x18
			std::uint8_t  chargeAttack;  // 0x1C
			std::uint8_t  secondFlag;    // 0x1D
		};
		static_assert(offsetof(ChargeBlock, fullSeconds) == 0x10);
		static_assert(offsetof(ChargeBlock, chargeAttack) == 0x1C);

		struct Saved
		{
			float        fullSeconds;
			float        minPower;
			float        critBonus;
			std::uint8_t chargeAttack;
			std::uint8_t secondFlag;
		};

		constexpr float kPollSeconds = 0.25f;
		std::atomic<float> g_progress{ 0.0f };
		bool g_fusionPull{ false };
		bool g_latchedFusion{ false };
		bool g_lastFusion{ false };

		std::unordered_map<ChargeBlock*, Saved> g_saved;  // blocks we changed, with their own values
		ChargeBlock*                            g_current{ nullptr };
		bool                                    g_active{ false };
		float                                   g_poll{ 0.0f };
		float                                   g_hold{ 0.0f };
		float                                   g_sinceRelease{ 1.0e9f };
		bool                                    g_wasHeld{ false };
		float                                   g_castPower{ 1.0f };
		std::string                             g_reason;
		float                                   g_full{ 0.85f };
		float                                   g_min{ 0.3f };
		Behaviour::Kind                         g_kind{ Behaviour::Kind::Tap };

		[[nodiscard]] bool Writable(const void* a_ptr, std::size_t a_size)
		{
			if (!a_ptr) {
				return false;
			}
			MEMORY_BASIC_INFORMATION mbi{};
			if (!::VirtualQuery(a_ptr, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) {
				return false;
			}
			constexpr DWORD rw = PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
			if ((mbi.Protect & rw) == 0 || (mbi.Protect & PAGE_GUARD)) {
				return false;
			}
			const auto end = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
			return reinterpret_cast<std::uintptr_t>(a_ptr) + a_size <= end;
		}

		[[nodiscard]] RE::TESObjectWEAPInstanceData* EquippedInstance(RE::Actor* a_player)
		{
			auto* weapon = WeaponRunes::Weapon(false);
			if (!a_player || !WeaponRunes::IsCaster(weapon)) {
				return nullptr;
			}
			const RE::BGSInventoryItem* found = nullptr;
			const auto                  id = weapon->GetFormID();
			a_player->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
				if (a_item.object && a_item.object->GetFormID() == id && a_item.IsEquipped() &&
                    DW::Native::HandOf(a_item.flags.underlying()) != 1) {
					found = &a_item;
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			if (!found) {
				return nullptr;
			}
			if (found->instanceData) {
				return reinterpret_cast<RE::TESObjectWEAPInstanceData*>(found->instanceData.get());
			}
			return weapon->weaponData.get();
		}

		void Restore(ChargeBlock* a_block)
		{
			const auto it = g_saved.find(a_block);
			if (it == g_saved.end()) {
				return;
			}
			if (Writable(a_block, sizeof(ChargeBlock))) {
				a_block->fullSeconds = it->second.fullSeconds;
				a_block->minPower = it->second.minPower;
				a_block->critBonus = it->second.critBonus;
				a_block->chargeAttack = it->second.chargeAttack;
				a_block->secondFlag = it->second.secondFlag;
			}
			g_saved.erase(it);
		}

		void RestoreAll()
		{
			while (!g_saved.empty()) {
				Restore(g_saved.begin()->first);
			}
			g_current = nullptr;
			g_active = false;
			g_kind = Behaviour::Kind::Tap;
			CancelPull();
		}

		void Apply(ChargeBlock* a_block, float a_full, float a_min)
		{
			const auto& cfg = Config::Get();
			g_saved.try_emplace(a_block, Saved{ a_block->fullSeconds, a_block->minPower, a_block->critBonus,
											 a_block->chargeAttack, a_block->secondFlag });
			a_block->fullSeconds = a_full;
			a_block->minPower = a_min;
			a_block->critBonus = cfg.ChargeCritBonus();
			a_block->chargeAttack = 1;
			a_block->secondFlag = 1;
		}
	}

	void Init()
	{
		Input::Watch(Input::kMouseLeft);
		Input::Watch(Input::kGamepadRT);
		REX::INFO("[ChargeMode] {}: engine charge follows the docked spell (full power {:.2f}s, min power {:.2f}).",
			Config::Get().ChargeModeEnabled() ? "on" : "off",
			Config::Get().ChargeFullSeconds(),
			Config::Get().ChargeMinPower());
	}

	float Progress() { return g_progress.load(std::memory_order_relaxed); }
	bool Gathering() { return g_active && g_wasHeld; }
	bool GatheringFusion() { return Gathering() && g_fusionPull; }
	bool PendingPull()
	{
		return g_active && (g_wasHeld || g_sinceRelease <= Config::Get().ChargeReleaseWindow());
	}
	bool LatchedFusion() { return g_latchedFusion; }

	void CancelPull()
	{
		g_hold = 0.0f;
		g_wasHeld = g_fusionPull = g_latchedFusion = false;
		g_sinceRelease = 1.0e9f;
		g_progress.store(0.0f, std::memory_order_relaxed);
	}

	void Update(float a_seconds)
	{
		// Hold tracking every frame: the release frame is when a charge weapon fires.
		const bool held = Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		const bool fusion = DualCast::FusionRequested();
		if (held && !g_wasHeld) {
			g_fusionPull = fusion;
		}
		if (held && !g_wasHeld && g_active) {
			LiveProjectile::PrimeRound();  // the round spawns on release, before the cast is seen
		}
		if (held) {
			g_fusionPull = g_fusionPull || fusion;
			g_hold = (std::max)({ g_wasHeld ? g_hold + std::max(a_seconds, 0.0f) : 0.0f,
				Input::HeldSeconds(Input::kMouseLeft),
				Input::HeldSeconds(Input::kGamepadRT) });
			g_sinceRelease = 0.0f;
		} else {
			g_sinceRelease += a_seconds;
		}
		g_wasHeld = held;
		g_progress.store(Gathering() ? std::clamp(g_hold / g_full, 0.0f, 1.0f) : 0.0f, std::memory_order_relaxed);

		g_poll += a_seconds;
		if (g_poll < kPollSeconds && g_lastFusion == fusion) {
			return;
		}
		g_poll = 0.0f;

		const auto& cfg = Config::Get();
		if (!cfg.ChargeModeEnabled()) {
			if (!g_saved.empty() || g_active) {
				RestoreAll();
				REX::INFO("[ChargeMode] disabled in the INI; charge values restored.");
			}
			return;
		}
		// Never switch mid-pull: the engine is charging or channelling right now.
		if (held || (g_active && g_sinceRelease < cfg.ChargeReleaseWindow())) {
			return;
		}
		g_lastFusion = fusion;

		auto* inst = EquippedInstance(Essence::PlayerActor());
		auto* block = inst ? reinterpret_cast<ChargeBlock*>(inst->WeaponDataCharge) : nullptr;
		if (!inst) {
			if (g_current || g_active) {
				// Unequipped or swapped out: give every block back its own values.
				RestoreAll();
			}
			return;
		}
		if (g_current != block) {
			Restore(g_current);
			g_active = false;
		}
		g_current = block;

		auto candidate = WeaponRunes::Compile(fusion);
		if (!candidate.valid && fusion) candidate = WeaponRunes::Compile(false);
		const auto rule = Behaviour::ResolveRoot(candidate);
		const bool usable = block && Writable(block, sizeof(ChargeBlock));
		const bool want = Behaviour::EngineCharges(rule.kind);
		g_kind = rule.kind;
		const auto reason = std::format("{} {}: {}", Behaviour::Name(rule.kind), rule.spell.empty() ? "-" : rule.spell, rule.why);
		if ((!want || !usable || g_saved.contains(block)) && want == g_active && reason == g_reason && (!want || (rule.fullSeconds == g_full && rule.minPower == g_min))) {
			return;
		}
		if (want) {
			if (usable) Apply(block, rule.fullSeconds, rule.minPower);
			g_full = rule.fullSeconds;
			g_min = rule.minPower;
		} else {
			Restore(block);
		}
		g_active = want;
		g_reason = reason;
		if (want) {
			REX::INFO("[ChargeMode] Conduit charges: fires on release, full power {:.2f}s, min {:.2f} ({}).", g_full, g_min, reason);
		} else {
			REX::INFO("[ChargeMode] Conduit fires on press ({}).", reason);
		}
	}

	void LatchShot()
	{
		g_castPower = 1.0f;
		g_latchedFusion = false;
		if (!g_active) {
			return;
		}
		const auto& cfg = Config::Get();
		// The engine fires on the release frame; a stale hold from long ago is not this shot.
		if (g_sinceRelease > cfg.ChargeReleaseWindow() && !g_wasHeld) {
			return;
		}
		g_latchedFusion = g_fusionPull;
		const float t = std::clamp(g_hold / g_full, 0.0f, 1.0f);
		g_castPower = g_min + (1.0f - g_min) * t;
		REX::INFO("[ChargeMode] cast after {:.2f}s hold: power {:.2f}.", g_hold, g_castPower);
		g_hold = 0.0f;
		g_fusionPull = false;
		g_sinceRelease = 1.0e9f;
	}

	void EndShot()
	{
		g_latchedFusion = false;
		g_castPower = 1.0f;
	}

	float CastPower()
	{
		return WeaponRunes::IsLeft() ? WeaponRunes::LeftPower() : g_castPower;
	}

	bool Active()
	{
		return g_active;
	}

	int CurrentKind()
	{
		return static_cast<int>(g_kind);
	}

	void AfterCast(bool a_cast)
	{
		if (!a_cast || g_kind != Behaviour::Kind::Self || !Config::Get().SelfCastAnimation()) {
			return;
		}
		auto* player = Essence::PlayerActor();
		if (!player) {
			return;
		}
		// gunactions.agx: CastSelfStart -> the grip's CastSelf clip (Starborn powers use it with a gun drawn).
		static int logged = 0;
		const bool handled = player->NotifyAnimationGraphImpl(RE::BSFixedString("CastSelfStart"));
		if (logged < 10) {
			++logged;
			REX::INFO("[ChargeMode] self cast: CastSelfStart {}.", handled ? "handled by the graph" : "NOT handled");
		}
	}
}
