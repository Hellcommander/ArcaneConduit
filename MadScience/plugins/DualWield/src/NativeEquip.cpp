#include "DualWield.h"
#include "WeaponRunes.h"
#include "LiveProjectile.h"
#include "Essence.h"

#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorEquipManager.h"
#include "RE/B/BGSEquipSlot.h"
#include "RE/B/BGSEquipType.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSObjectInstance.h"
#include "RE/B/BSFixedString.h"
#include "RE/G/GameVM.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"
#include "REL/Utility.h"

#include <Windows.h>
#include <atomic>
#include <cstring>
#include <map>

#include <format>
#include <vector>
#include <mutex>
#include <string>
#include <unordered_map>

// Native dual wield experiment (MAP-DualWield.md, pass 4).
//
// Starfield kept Skyrim's / Fallout 4's hand slots: EQUP LeftHand is index 1 of the
// human race's equip-slot list and maps to the skeleton node "WeaponLeft". Vanilla
// one-handed melee weapons are BothHands (fill both hands), so nothing ever lands
// there. The experiment:
//   RetagOneHanded(true)  one-handed melee weapons in the player's inventory get
//                         equip slot RightHand instead of BothHands (memory only;
//                         RetagOneHanded(false) puts the originals back)
//   EquipLeft(weapon)     ActorEquipManager::EquipObject with slot LeftHand
//   UnequipLeft(weapon)   UnequipObject with slot LeftHand
//   LeftProbe()           what hangs on WeaponLeft (3rd and 1st person) and the
//                         equipped weapons with their raw slot-index flags
// The experiment proved it in game (MAP-DualWield.md): left weapon first, then the
// right one with EquipObject(RightHand) -> both equipped, models on WEAPON and
// WeaponLeft. The DW::Native functions at the end are what DualWield.cpp uses.

namespace DW
{
	namespace
	{
		constexpr auto          kNatives = "sfcf_dualwield";
		constexpr RE::TESFormID kBothHands = 0x13F45;
		constexpr RE::TESFormID kRightHand = 0x13F42;
		constexpr RE::TESFormID kLeftHand = 0x13F43;
		constexpr RE::TESFormID kBothHandsLeftOptional = 0x4334D;  // every vanilla gun
		// Actor vfunc 171 (0xAB) = Get3D(out, firstPerson) on 1.16.244 (Muzzle.cpp).
		constexpr std::size_t kGet3DSlot = 171;

		std::mutex                                                g_lock;
		std::unordered_map<RE::TESFormID, RE::BGSEquipSlot*>      g_retagged;  // weapon -> original slot
		std::string                                               g_lastEquip;

		[[nodiscard]] RE::BGSEquipSlot* Slot(RE::TESFormID a_id)
		{
			auto* form = RE::TESForm::LookupByID(a_id);
			return form ? form->As<RE::BGSEquipSlot>() : nullptr;
		}

		[[nodiscard]] RE::BGSEquipType* EquipTypeOf(RE::TESObjectWEAP* a_weap)
		{
			return a_weap ? static_cast<RE::BGSEquipType*>(a_weap) : nullptr;
		}

		[[nodiscard]] std::string SlotName(const RE::BGSEquipSlot* a_slot)
		{
			if (!a_slot) {
				return "none";
			}
			const char* edid = a_slot->GetFormEditorID();
			return (edid && *edid) ? std::string(edid) : std::format("{:08X}", a_slot->GetFormID());
		}

		[[nodiscard]] std::string NameOf(RE::TESForm* a_form)
		{
			auto* weap = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr;
			const char* name = weap ? weap->GetFullName() : nullptr;
			return (name && *name) ? std::string(name) : (a_form ? std::format("{:08X}", a_form->GetFormID()) : "none");
		}

		[[nodiscard]] RE::NiAVObject* Root(RE::Actor* a_actor, bool a_firstPerson)
		{
			if (!a_actor) {
				return nullptr;
			}
			if (!a_firstPerson) {
				const auto lock = a_actor->loadedData.LockRead();
				const auto* data = *lock;
				return data ? data->data3D.get() : nullptr;
			}
			using Fn = RE::NiPointer<RE::NiAVObject>* (*)(RE::Actor*, RE::NiPointer<RE::NiAVObject>*, bool);
			auto**                        vtbl = *reinterpret_cast<void***>(a_actor);
			RE::NiPointer<RE::NiAVObject> out;
			reinterpret_cast<Fn>(vtbl[kGet3DSlot])(a_actor, &out, true);
			return out.get();
		}

		[[nodiscard]] std::string NodeReport(RE::Actor* a_actor, bool a_firstPerson)
		{
			auto* root = Root(a_actor, a_firstPerson);
			if (!root) {
				return std::format("{}: no 3D", a_firstPerson ? "1st" : "3rd");
			}
			std::string out = std::format("{}:", a_firstPerson ? "1st" : "3rd");
			for (const char* name : { "WEAPON", "WeaponLeft" }) {
				auto* obj = root->GetObjectByName(RE::BSFixedString{ name });
				auto* node = obj ? obj->GetAsNiNode() : nullptr;
				if (!node) {
					out += std::format(" {}=missing", name);
					continue;
				}
				std::string kids;
				int         n = 0;
				for (auto& child : node->Children()) {
					if (!child) {
						continue;
					}
					const char* cn = child->name.c_str();
					kids += std::format("{}{}", n++ ? "," : "", (cn && *cn) ? cn : "<unnamed>");
				}
				out += std::format(" {}=[{}]", name, kids);
                if (node->GetObjectByName(RE::BSFixedString{"CS770_Body"}))
                    out += " CS770_Body";
			}
			// Where the weapon nodes really are: world positions, their parent bones and
			// the distances to each wrist (a gun graph may park WeaponLeft on the right).
			auto pos = [&](const char* a_name, RE::NiPoint3& a_out, std::string* a_parent) {
				auto* obj = root->GetObjectByName(RE::BSFixedString{ a_name });
				if (!obj) {
					return false;
				}
				a_out = obj->world.translate;
				if (a_parent) {
					const char* pn = obj->parent ? obj->parent->name.c_str() : nullptr;
					*a_parent = (pn && *pn) ? pn : "-";
				}
				return true;
			};
			RE::NiPoint3 w, wl, lw, rw;
			std::string  wp, wlp;
			if (pos("WEAPON", w, &wp) && pos("WeaponLeft", wl, &wlp) && pos("L_Wrist", lw, nullptr) && pos("R_Wrist", rw, nullptr)) {
				out += std::format(" | WEAPON under {} {:.2f} m from R_Wrist; WeaponLeft under {} {:.2f} m from L_Wrist, {:.2f} m from R_Wrist, {:.2f} m from WEAPON",
					wp, w.GetDistance(rw), wlp, wl.GetDistance(lw), wl.GetDistance(rw), wl.GetDistance(w));
			}
			return out;
		}

		// ---- natives ----------------------------------------------------------

		std::int32_t NativeRetagOneHanded(std::monostate, bool a_apply)
		{
			auto* both = Slot(kBothHands);
			auto* right = Slot(kRightHand);
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!both || !right || !player) {
				REX::WARN("[DualWield] retag: equip slots or player missing.");
				return -1;
			}
			std::scoped_lock lock(g_lock);
			std::int32_t     changed = 0;
			if (!a_apply) {
				for (auto& [id, original] : g_retagged) {
					auto* form = RE::TESForm::LookupByID(id);
					if (auto* type = EquipTypeOf(form ? form->As<RE::TESObjectWEAP>() : nullptr)) {
						type->equipSlot = original;
						++changed;
					}
				}
				g_retagged.clear();
				REX::INFO("[DualWield] retag undone: {} weapon(s) back to their own equip slot.", changed);
				return changed;
			}
			player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				auto* weap = a_item.object ? a_item.object->As<RE::TESObjectWEAP>() : nullptr;
				auto* type = EquipTypeOf(weap);
				if (!type || RequiresBothHands(weap) || type->equipSlot != both || weap->HasKeywordString("MS_CombatShield") || !weap->HasKeywordString("WeaponTypeMelee1H")) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				g_retagged.try_emplace(weap->GetFormID(), type->equipSlot);
				type->equipSlot = right;
				++changed;
				REX::INFO("[DualWield] retag: {} BothHands -> RightHand.", NameOf(weap));
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return changed;
		}

		// EquipObject / UnequipObject of a_weap in a_slot (main thread). False when the
		// engine refused or something is missing.
		bool LeftBlocked(RE::Actor* actor, RE::TESObjectWEAP* weapon)
		{
			if (!actor || RequiresBothHands(weapon)) return true;
			bool blocked=false;
			actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
				blocked=item.object && item.IsEquipped() && RequiresBothHands(item.object->As<RE::TESObjectWEAP>());
				return blocked ? RE::BSContainer::ForEachResult::kStop : RE::BSContainer::ForEachResult::kContinue;
			});
			return blocked;
		}

		bool EquipCall(RE::Actor* a_actor, RE::TESObjectWEAP* a_weap, RE::TESFormID a_slot, bool a_equip)
		{
			if (a_equip && a_slot==kLeftHand && LeftBlocked(a_actor,a_weap)) return false;
			if (a_equip && RequiresBothHands(a_weap)) a_slot=kBothHands;
			if (a_equip && a_slot!=kLeftHand && a_weap && a_weap->HasKeywordString("MS_CombatShield")) return false;
            auto* slot = Slot(a_slot);
			auto* mgr = RE::ActorEquipManager::GetSingleton();
			if (!a_actor || !a_weap || !slot || !mgr) {
				return false;
			}
			RE::TBO_InstanceData* data = nullptr;
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (a_item.object == a_weap) {
					data = a_item.instanceData.get();
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			RE::BGSObjectInstance instance{ a_weap, data };
			return a_equip ? mgr->EquipObject(a_actor, instance, slot, false, true, false, true, false)
			               : mgr->UnequipObject(a_actor, instance, slot, false, true, false, true, nullptr);
		}

		void EquipLeftNow(RE::TESFormID a_id, bool a_equip, RE::TESFormID a_slot = kLeftHand)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* form = RE::TESForm::LookupByID(a_id);
			auto* weap = form ? form->As<RE::TESObjectWEAP>() : nullptr;
			if (a_equip && a_slot==kLeftHand && LeftBlocked(player,weap)) return;
			if (a_equip && RequiresBothHands(weap)) a_slot=kBothHands;
			if (a_equip && a_slot!=kLeftHand && weap && weap->HasKeywordString("MS_CombatShield")) return;
            auto* left = Slot(a_slot);
			auto* mgr = RE::ActorEquipManager::GetSingleton();
			std::string result;
			if (!player || !weap || !left || !mgr) {
				result = std::format("{}: player/weapon/LeftHand/manager missing", a_equip ? "equip" : "unequip");
			} else {
				RE::TBO_InstanceData* data = nullptr;
				player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
					if (a_item.object == weap) {
						data = a_item.instanceData.get();
						return RE::BSContainer::ForEachResult::kStop;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
				RE::BGSObjectInstance instance{ weap, data };
				const bool ok = a_equip
					? mgr->EquipObject(player, instance, left, false, true, true, true, false)
					: mgr->UnequipObject(player, instance, left, false, true, true, true, nullptr);
				result = std::format("{} {} in {} (its own slot: {}): {}", a_equip ? "equip" : "unequip", NameOf(weap), SlotName(left),
					SlotName(EquipTypeOf(weap)->equipSlot), ok ? "accepted" : "refused");
			}
			REX::INFO("[DualWield] native {}.", result);
			std::scoped_lock lock(g_lock);
			g_lastEquip = result;
		}

		bool NativeEquipLeft(std::monostate, RE::TESForm* a_weapon)
		{
			if (!a_weapon || RequiresBothHands(a_weapon->As<RE::TESObjectWEAP>())) {
				return false;
			}
			const auto id = a_weapon->GetFormID();
			SFCF::MainThread::Post([id] { EquipLeftNow(id, true); });
			return true;
		}

		bool NativeUnequipLeft(std::monostate, RE::TESForm* a_weapon)
		{
			if (!a_weapon) {
				return false;
			}
			const auto id = a_weapon->GetFormID();
			SFCF::MainThread::Post([id] { EquipLeftNow(id, false); });
			return true;
		}

		bool NativeEquipRight(std::monostate, RE::TESForm* a_weapon)
		{
			if (!a_weapon) {
				return false;
			}
			const auto id = a_weapon->GetFormID();
			SFCF::MainThread::Post([id] { EquipLeftNow(id, true, kRightHand); });
			return true;
		}

		// Actor per-hand weapon table (FUN_14199cac0: actor + 0x328 + hand * 8, four
		// hands): which hands hold an entry, and which share one.
		[[nodiscard]] std::string HandTable(RE::Actor* a_actor)
		{
			auto* table = reinterpret_cast<void* const*>(reinterpret_cast<const std::byte*>(a_actor) + 0x328);
			std::string out = "hands:";
			for (int i = 0; i < 4; ++i) {
				const void* e = table[i];
				int same = -1;
				for (int j = 0; j < i; ++j) {
					if (e && table[j] == e) {
						same = j;
					}
				}
				out += e ? (same >= 0 ? std::format(" {}=same as {}", i, same) : std::format(" {}=set", i)) : std::format(" {}=empty", i);
			}
			return out;
		}

		RE::BSFixedString NativeLeftProbe(std::monostate)
		{
			auto*       player = RE::PlayerCharacter::GetSingleton();
			std::string out;
			{
				std::scoped_lock lock(g_lock);
				out = std::format("last: {} | ", g_lastEquip.empty() ? "none" : g_lastEquip);
			}
			if (player) {
				std::string equipped;
				player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
					auto* weap = a_item.object ? a_item.object->As<RE::TESObjectWEAP>() : nullptr;
					if (weap && a_item.IsEquipped()) {
						equipped += std::format("{}{} flags={:#x} slot={}", equipped.empty() ? "" : "; ", NameOf(weap),
							a_item.flags.underlying(), SlotName(EquipTypeOf(weap)->equipSlot));
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
				out += std::format("equipped: {} | {} | {} | {}", equipped.empty() ? "none" : equipped, HandTable(player),
					NodeReport(player, false), NodeReport(player, true));
                if(out.find("CS770_Body")!=std::string::npos)
                    out+=std::format(" | shieldPoseViews={}",Akimbo::PlateViews());
			}
			REX::INFO("[DualWield] probe: {}", out);
			return RE::BSFixedString{ out.c_str() };
		}
	}

	void RegisterNativeEquip(RE::BSScript::IVirtualMachine* a_vm)
	{
		a_vm->BindNativeMethod(kNatives, "RetagOneHanded", &NativeRetagOneHanded, std::nullopt, false);
		a_vm->BindNativeMethod(kNatives, "EquipLeft", &NativeEquipLeft, std::nullopt, false);
		a_vm->BindNativeMethod(kNatives, "UnequipLeft", &NativeUnequipLeft, std::nullopt, false);
		a_vm->BindNativeMethod(kNatives, "EquipRight", &NativeEquipRight, std::nullopt, false);
		a_vm->BindNativeMethod(kNatives, "LeftProbe", &NativeLeftProbe, std::nullopt, false);
	}

	// ---- used by DualWield.cpp ----------------------------------------------------

	namespace Native
	{
		namespace
		{
			// HitFrameHandler (RTTI) vtable at RVA 0x4CC5AE0, slot 1 = Handle =
			// FUN_141ae58f0(this, Actor*, event). It reads the hand from the event and
			// calls FUN_1418bef30(service, actor, hand), which runs the attack for that
			// hand. MAP-DualWield.md "Pass 2-3".
			constexpr std::uintptr_t kHandleSlotRva = 0x4CC5AE8;
			constexpr std::uintptr_t kHandleFnRva = 0x1AE58F0;
			constexpr std::uintptr_t kStartAttackRva = 0x18BEF30;
			constexpr std::uintptr_t kServiceRva = 0x5E71728;

			using HandleFn = std::uint64_t (*)(void*, RE::Actor*, void*);
			using StartFn = void (*)(void*, RE::Actor*, std::uint32_t);

			std::uintptr_t    g_base{ 0 };
			HandleFn          g_handle{ nullptr };
			std::atomic<bool> g_hookOn{ false };
			std::atomic<bool> g_leftWindow{ false };
			std::atomic<int>  g_leftHits{ 0 };

			// WeaponFireHandler (RTTI) vtable RVA 0x4CC5398, slot 1 = Handle = FUN_141aea620:
			// hand from the event (FUN_141ae4ef0), then FUN_141aea510(actor, hand, 0) fires
			// that hand's weapon. MAP-DualWield.md "Ranged".
			constexpr std::uintptr_t kFireSlotRva = 0x4CC53A0;
			constexpr std::uintptr_t kFireFnRva = 0x1AEA620;
			constexpr std::uintptr_t kFireHandRva = 0x1AEA510;
			using FireFn = void (*)(RE::Actor*, std::uint32_t, char);
			HandleFn          g_fire{ nullptr };
			std::atomic<bool> g_fireHookOn{ false };
			std::atomic<int>  g_leftShots{ 0 };

			// ReloadCompleteHandler (RTTI) vtable RVA 0x4CC5410, slot 1 = FUN_141aea840:
			// hand from the event, then actor vfunc 0xAD8 refills that hand's weapon.
			// Hooked only to count the player's completed reloads (DualWield's reload rule).
			constexpr std::uintptr_t kReloadSlotRva = 0x4CC5418;
			constexpr std::uintptr_t kReloadFnRva = 0x1AEA840;
			HandleFn          g_reload{ nullptr };
			std::atomic<bool> g_reloadHookOn{ false };
			std::atomic<int>  g_reloadsDone{ 0 };

			std::uint64_t ReloadHook(void* a_this, RE::Actor* a_actor, void* a_event)
			{
				const auto r = g_reload(a_this, a_actor, a_event);
				if (a_actor && a_actor == RE::PlayerCharacter::GetSingleton()) {
					g_reloadsDone.fetch_add(1);
				}
				return r;
			}

			// Graph float setter (Climb: rva 0xF0A450, holder = actor + 0x60), checked by its
			// first bytes before use.
			constexpr std::uintptr_t kSetFloatRva = 0xF0A450;
			constexpr std::uint8_t   kSetFloatBytes[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x50, 0xC5, 0xF8, 0x29 };
			using SetFloatFn = bool (*)(void*, const RE::BSFixedString*, float, bool);
			SetFloatFn g_setFloat{ nullptr };
			bool       g_setFloatChecked{ false };

			// Aim-model pool (MadScience_DualWield.esm DW_AimPool_*): marker ANAM values
			// 7001.0.. find where a BGSAimModel keeps its numbers.
			constexpr std::size_t kAimBlock = 68;   // ANAM: 11 f32, u32, 4 f32, u8 (+pad)
			std::ptrdiff_t        g_aimOffset{ -1 };
			std::vector<RE::TESForm*> g_aimPool;
			struct AimSwap
			{
				void**       slot{ nullptr };      // WeaponDataAim + 0x28
				void*        original{ nullptr };
				RE::TESForm* pooled{ nullptr };
			};
			std::map<const void*, AimSwap> g_aimSwaps;  // by WeaponDataAim*

			std::uint64_t FireHook(void* a_this, RE::Actor* a_actor, void* a_event)
			{
				// One left shot per off-hand press: the first weapon-fire event after it
				// takes (and closes) the window, so a left-click fired soon after is the
				// right gun's again (it used to fire the left pistol too).
				if (a_actor && a_actor == RE::PlayerCharacter::GetSingleton() && g_leftWindow.exchange(false)) {
					// The mirrored off-hand shot: fire the LEFT pistol.
					auto* weapon = ARC::WeaponRunes::Weapon(true);
                    if (!weapon) weapon = DW::Offhand();
                    // Hand 1's vanilla pistol call can report success without creating a missile.
                    // Route standalone slings exclusively through their real PMIS launcher.
                    if(weapon && weapon->HasKeywordString("ma_ARC7")){
                        const auto id=weapon->GetFormID();
                        SFCF::MainThread::Post([id]{ARC::LiveProjectile::FireLeftCrystal(id);});
                        return 1;
                    }
                    ARC::WeaponRunes::LeftScope firingHand(weapon);
                    const auto before = ARC::Essence::CellCount(a_actor);
                    reinterpret_cast<FireFn>(g_base + kFireHandRva)(a_actor, 1, 0);
                    const auto after = ARC::Essence::CellCount(a_actor);
                    if (before > after) ARC::WeaponRunes::NotePaidLeft(weapon, before - after);
					if (g_leftShots.fetch_add(1) < 5) {
						REX::INFO("[DualWield] weapon fire of the off-hand shot -> engine fires hand 1.");
					}
					return 1;
				}
				return g_fire(a_this, a_actor, a_event);
			}

			std::uint64_t HandleHook(void* a_this, RE::Actor* a_actor, void* a_event)
			{
				if (a_actor && g_leftWindow.load() && a_actor == RE::PlayerCharacter::GetSingleton()) {
					// The mirrored off-hand swing: its HitFrame is the left hand's.
					auto start = reinterpret_cast<StartFn>(g_base + kStartAttackRva);
					void* service = *reinterpret_cast<void**>(g_base + kServiceRva);
					start(service, a_actor, 1);
					if (g_leftHits.fetch_add(1) < 5) {
						REX::INFO("[DualWield] HitFrame of the off-hand swing -> engine attack with hand 1.");
					}
					return 1;
				}
				return g_handle(a_this, a_actor, a_event);
			}
		}

		bool LeftSlot(RE::TESObjectWEAP* weapon)
        {
            auto* type=EquipTypeOf(weapon);
            return type && type->equipSlot && type->equipSlot==Slot(kLeftHand);
        }

        int HandOf(std::uint32_t a_flags)
		{
			switch (a_flags & 0x7) {
			case 1:
				return 0;
			case 2:
				return 1;
			default:
				return -1;
			}
		}

		int RetagInventory(RE::Actor* a_actor)
		{
			auto* both = Slot(kBothHands);
			auto* bothLeftOpt = Slot(kBothHandsLeftOptional);
			auto* right = Slot(kRightHand);
			if (!a_actor || !both || !right) {
				return 0;
			}
			std::scoped_lock lock(g_lock);
			int              changed = 0;
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				auto* weap = a_item.object ? a_item.object->As<RE::TESObjectWEAP>() : nullptr;
				auto* type = EquipTypeOf(weap);
				// One-handed melee (BothHands) and pistols (BothHandsLeftOptional, grip
				// AnimGripPistol) become right-hand-only so a second one fits the left hand.
				const bool melee = type && type->equipSlot == both && weap->HasKeywordString("WeaponTypeMelee1H");
				const bool pistol = type && bothLeftOpt && type->equipSlot == bothLeftOpt && weap->HasKeywordString("AnimGripPistol");
				if ((melee || pistol) && !RequiresBothHands(weap)) {
					g_retagged.try_emplace(weap->GetFormID(), type->equipSlot);
					type->equipSlot = right;
					++changed;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			if (changed) {
				REX::INFO("[DualWield] {} one-handed weapon(s) (melee, pistols) -> RightHand.", changed);
			}
			return changed;
		}

		bool Equip(RE::Actor* a_actor, RE::TESObjectWEAP* a_weap, bool a_left)
		{
			const bool ok = EquipCall(a_actor, a_weap, a_left ? kLeftHand : kRightHand, true);
			REX::INFO("[DualWield] equip {} in the {} hand: {}.", NameOf(a_weap), a_left ? "left" : "right", ok ? "accepted" : "refused");
			return ok;
		}

		bool Unequip(RE::Actor* a_actor, RE::TESObjectWEAP* a_weap, bool a_left)
		{
			return EquipCall(a_actor, a_weap, a_left ? kLeftHand : kRightHand, false);
		}

		bool InstallHitHook()
		{
			if (g_hookOn.load()) {
				return true;
			}
			g_base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
			auto* slot = reinterpret_cast<std::uintptr_t*>(g_base + kHandleSlotRva);
			if (*slot != g_base + kHandleFnRva) {
				REX::WARN("[DualWield] HitFrameHandler slot holds {:#x}, expected {:#x}: not hooked (other game version?). Off-hand hits use the DLL's own check.",
					*slot - g_base, kHandleFnRva);
				return false;
			}
			g_handle = reinterpret_cast<HandleFn>(*slot);
			if (!REL::WriteSafeData(reinterpret_cast<std::uintptr_t>(slot), reinterpret_cast<std::uintptr_t>(&HandleHook))) {
				REX::WARN("[DualWield] could not write the HitFrameHandler slot.");
				return false;
			}
			g_hookOn.store(true);
			REX::INFO("[DualWield] HitFrameHandler hooked: off-hand swings hit with the engine's hand-1 attack.");
			return true;
		}

		bool HitHookInstalled()
		{
			return g_hookOn.load();
		}

		bool InstallFireHook()
		{
			if (g_fireHookOn.load()) {
				return true;
			}
			if (!g_base) {
				g_base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
			}
			auto* slot = reinterpret_cast<std::uintptr_t*>(g_base + kFireSlotRva);
			if (*slot != g_base + kFireFnRva) {
				REX::WARN("[DualWield] WeaponFireHandler slot holds {:#x}, expected {:#x}: not hooked; left pistols cannot fire.",
					*slot - g_base, kFireFnRva);
				return false;
			}
			g_fire = reinterpret_cast<HandleFn>(*slot);
			if (!REL::WriteSafeData(reinterpret_cast<std::uintptr_t>(slot), reinterpret_cast<std::uintptr_t>(&FireHook))) {
				REX::WARN("[DualWield] could not write the WeaponFireHandler slot.");
				return false;
			}
			g_fireHookOn.store(true);
			REX::INFO("[DualWield] WeaponFireHandler hooked: off-hand shots fire the left pistol (hand 1).");
			return true;
		}

		bool FireHookInstalled()
		{
			return g_fireHookOn.load();
		}

		bool InstallReloadHook()
		{
			if (g_reloadHookOn.load()) {
				return true;
			}
			if (!g_base) {
				g_base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
			}
			auto* slot = reinterpret_cast<std::uintptr_t*>(g_base + kReloadSlotRva);
			if (*slot != g_base + kReloadFnRva) {
				REX::WARN("[DualWield] ReloadCompleteHandler slot holds {:#x}, expected {:#x}: not hooked; the pistol reload rule uses timeouts.",
					*slot - g_base, kReloadFnRva);
				return false;
			}
			g_reload = reinterpret_cast<HandleFn>(*slot);
			if (!REL::WriteSafeData(reinterpret_cast<std::uintptr_t>(slot), reinterpret_cast<std::uintptr_t>(&ReloadHook))) {
				return false;
			}
			g_reloadHookOn.store(true);
			REX::INFO("[DualWield] ReloadCompleteHandler hooked (counts the player's reloads).");
			return true;
		}

		int ReloadsDone()
		{
			return g_reloadsDone.load();
		}

		bool SetGraphFloat(RE::Actor* a_actor, const char* a_name, float a_value)
		{
			if (!g_setFloatChecked) {
				g_setFloatChecked = true;
				if (!g_base) {
					g_base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
				}
				if (std::memcmp(reinterpret_cast<const void*>(g_base + kSetFloatRva), kSetFloatBytes, sizeof(kSetFloatBytes)) == 0) {
					g_setFloat = reinterpret_cast<SetFloatFn>(g_base + kSetFloatRva);
				} else {
					REX::WARN("[DualWield] graph float setter bytes differ at {:#x}: reload speed cannot be slowed.", kSetFloatRva);
				}
			}
			if (!g_setFloat || !a_actor) {
				return false;
			}
			const RE::BSFixedString name{ a_name };
			return g_setFloat(reinterpret_cast<std::byte*>(a_actor) + 0x60, &name, a_value, false);
		}

		bool CalibrateAimPool()
		{
			g_aimPool.clear();
			for (int i = 0; i < 16; ++i) {
				auto* form = RE::TESForm::LookupByEditorID(RE::BSFixedString{ std::format("DW_AimPool_{}", i).c_str() });
				if (!form) {
					break;
				}
				g_aimPool.push_back(form);
			}
			if (g_aimPool.empty()) {
				REX::WARN("[DualWield] no DW_AimPool aim models (is MadScience_DualWield.esm enabled?): no dual-pistol recoil penalty.");
				return false;
			}
			// Find 7001.0, 7002.0, 7003.0 in a row in the first slot's memory.
			const auto* bytes = reinterpret_cast<const std::byte*>(g_aimPool.front());
			for (std::ptrdiff_t off = 0x20; off < 0x400; off += 4) {
				float f[3];
				std::memcpy(f, bytes + off, sizeof(f));
				if (f[0] == 7001.0f && f[1] == 7002.0f && f[2] == 7003.0f) {
					g_aimOffset = off;
					REX::INFO("[DualWield] aim models keep their numbers at +{:#x}; {} pool slots.", off, g_aimPool.size());
					return true;
				}
			}
			REX::WARN("[DualWield] aim-model markers not found: no dual-pistol recoil penalty.");
			return false;
		}

		bool ApplyAimPenalty(RE::TESObjectWEAP* a_weap, RE::TBO_InstanceData* a_data, const AimPenalty& a_p)
		{
			if (g_aimOffset < 0 || !a_weap) {
				return false;
			}
			auto* inst = a_data ? reinterpret_cast<RE::TESObjectWEAPInstanceData*>(a_data) : a_weap->weaponData.get();
			auto* aim = inst ? inst->WeaponDataAim : nullptr;
			if (!aim) {
				return false;
			}
			if (g_aimSwaps.contains(aim)) {
				return true;
			}
			auto** slot = reinterpret_cast<void**>(reinterpret_cast<std::byte*>(aim) + 0x28);
			auto*  original = reinterpret_cast<RE::TESForm*>(*slot);
			if (!original || original->GetFormType() != RE::FormType::kAMDL) {
				return false;
			}
			RE::TESForm* free = nullptr;
			for (auto* p : g_aimPool) {
				bool used = false;
				for (auto& [k, s] : g_aimSwaps) {
					used = used || s.pooled == p;
				}
				if (!used) {
					free = p;
					break;
				}
			}
			if (!free) {
				return false;
			}
			auto* dst = reinterpret_cast<std::byte*>(free) + g_aimOffset;
			std::memcpy(dst, reinterpret_cast<const std::byte*>(original) + g_aimOffset, kAimBlock);
			auto f = [&](int i) -> float& { return *reinterpret_cast<float*>(dst + i * 4); };
			// 0 cone min, 1 cone max, 2 cone increase, 3 cone decrease, 6 recoil spring,
			// 7 recoil sights, 8 recoil x, 9 recoil y, 10 recoil hip, 14 cone iron sights,
			// 15 recoil stability (field names from PluginForge AMDL).
			f(0) *= a_p.cone;
			f(1) *= a_p.cone;
			f(2) *= a_p.cone;
			f(14) *= a_p.cone;
			if (a_p.cone > 0.0f) {
				f(3) /= a_p.cone;
			}
			f(7) *= a_p.recoil;
			f(8) *= a_p.recoil;
			f(9) *= a_p.recoil;
			f(10) *= a_p.recoil;
			if (a_p.recovery > 0.0f) {
				f(6) /= a_p.recovery;
				f(15) /= a_p.recovery;
			}
			g_aimSwaps[aim] = AimSwap{ slot, original, free };
			*slot = free;
			REX::INFO("[DualWield] {}: aim model {:08X} -> pool slot {:08X} (cone x{:.2f}, recoil x{:.2f}, recovery /{:.2f}).", NameOf(a_weap),
				original->GetFormID(), free->GetFormID(), a_p.cone, a_p.recoil, a_p.recovery);
			return true;
		}

		void RestoreAimModels()
		{
			for (auto& [aim, s] : g_aimSwaps) {
				if (s.slot && *s.slot == s.pooled) {
					*s.slot = s.original;
				}
			}
			if (!g_aimSwaps.empty()) {
				REX::INFO("[DualWield] {} pistol aim model(s) restored.", g_aimSwaps.size());
			}
			g_aimSwaps.clear();
		}

		bool AimPenaltyActive()
		{
			return !g_aimSwaps.empty();
		}

		void SetLeftHitWindow(bool a_on)
		{
			g_leftWindow.store(a_on);
		}
	}
}
