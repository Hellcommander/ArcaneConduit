#include "DualWield.h"
#include "RE/B/BGSEquipSlot.h"
#include "RE/B/BGSEquipType.h"
#include "Arc7Arms.h"
#include "../../ArcaneConduit/src/Parts.h"
#include "../../CombatShields/Field.h"
#include "../../CombatShields/Motion.h"
#include "../../CombatShields/MoveInput.h"
#include "../../ArcaneConduit/src/ChainMoves.h"
#include "../../CombatShields/ShieldGraph.h"
#include "../../CombatShields/ShieldStates.h"
#include "../../CombatShields/Rush.h"
namespace DW::Native { bool LeftSlot(RE::TESObjectWEAP*); }
namespace DW::Akimbo { void PlateRequest(bool,bool,bool); void PlateBash(CombatShields::Motion::Strike); void PlateDrive(bool); CombatShields::Bash::Pose ShieldPose(); CombatShields::Bash::V TargetChest(RE::Actor*); void ShieldPulse(const float (&)[4]); }
#include "WeaponRunes.h"
#include "WorldRay.h"
#include "../../ArcaneConduit/src/Kinetics.h"
#include "VmBridge.h"
#include "RE/N/NiNode.h"
#include "RE/E/ExtraDataList.h"
namespace EI::Hook { bool InstallShield(); void PrepareShield(); }

#include "Input.h"  // ARC::Input (plugins/ArcaneConduit/src): the shared key hook

#include "SaveSidecar.h"
#include "VirtualIds.h"
#include "DynamicForms.h"
#include <charconv>
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/MainThread.h"
#include "Util/ProcessActors.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSScriptUtil.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/G/GameVM.h"
#include "RE/P/PlayerCamera.h"
#include "RE/P/PlayerCharacter.h"
#include "../../CombatShields/Gate.h"
#include <SFSE/InputMap.h>
#include "../../FriendlyFire/src/Game.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectWEAP.h"
#include "RE/U/UI.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <format>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace std::literals;

namespace DW::Akimbo { bool SecurityPose(RE::Actor*,CombatShields::Motion::Key,bool); }
namespace DW
{
	static RE::TESFormID whipID{};
	bool RequiresBothHands(RE::TESObjectWEAP* weapon)
	{
		return weapon && whipID && weapon->GetFormID()==whipID;
	}
	namespace
	{
		using Clock = std::chrono::steady_clock;
		CombatShields::Field g_field;
        CombatShields::Rush g_rush;
        using CombatShields::Motion::Strike;
        Strike g_strike{Strike::bash};
        struct MoveButton { std::uint32_t code{}; };
        MoveButton chargeKey,sweepKey,riseKey;
        std::uint32_t moveModifier{0x38};
		CombatShields::InventorySlots g_shieldSlots;
		RE::TESFormID g_bashWeapon{};
		std::string g_bashItem;
		CombatShields::Bash::Pose g_previousPlate{};

		constexpr auto kNatives = "sfcf_dualwield";
		constexpr auto kActions = "sfcf_dualwield_act";
		constexpr auto kSection = "DualWield"sv;
		// The mirror switch in the patched graphs (tools/dualwield_graphs.py). Declared
		// Fallout 4 leftover graph events: graphs ignore names missing from
		// anim_events.xtbl, and nothing else sends these two.
		constexpr auto kMirrorOn = "PipboyOpened";
		constexpr auto kMirrorOff = "PipboyClosed";

		struct Settings
		{
			bool                     enabled{ true };
			bool                     verbose{ false };
			std::uint32_t            key{ ARC::Input::kKeyZ };
			std::uint32_t            leftKey{ 0x38 };  // Left Alt: held while equipping = left hand; Alt+Z switches the slot
			std::uint32_t            attackKey{ 259 }; // mouse button 4: swings the left-hand weapon
			bool                     notify{ true };
			bool                     native{ true };       // real left-hand weapon via the engine's LeftHand slot
			bool                     engineHits{ true };   // off-hand HitFrame -> engine attack for hand 1
			// Two pistols: one reloads while the other is holstered, slower than usual;
			// one-armed, unbraced shooting kicks harder and settles slower.
			std::uint32_t            reloadKey{ 0x13 };    // R
			float                    reloadSpeed{ 0.6f };  // ReloadSpeedMult while dual reloading
			float                    reloadTimeout{ 6.0f };
			Native::AimPenalty       aim{};
			Akimbo::Settings         akimbo{};
			std::vector<std::string> clips{ "meleeattack_b", "meleeattack_d" };
			float                    cooldown{ 0.45f };
			float                    hitDelay{ 0.22f };
			bool                     mirror{ true };        // mirrored right-hand swing (graph patch)
			float                    mirrorSeconds{ 0.8f }; // how long the graph stays mirrored
			float                    reach{ 2.2f };       // metres, before the weapon's reach factor
			bool                     weaponReach{ true };
			float                    cone{ 40.0f };       // degrees either side of the view
			float                    damageMult{ 1.0f };
			float                    minDamage{ 5.0f };
			bool                     hitTeammates{ false };
			bool                     assaultAlarm{ true };
			std::vector<std::string> offhandKeywords{ "WeaponTypeMelee1H", "AnimGripPistol" };
			std::vector<std::string> mainKeywords{ "WeaponTypeMelee1H", "AnimGripPistol" };
		};

		Settings g_cfg;

		// All state below is the main thread's except where g_lock says otherwise:
		// the F7 tab and the natives reach it from the Papyrus VM thread.
		std::mutex  g_lock;
		std::string g_offhandKey;  // "Plugin.esm:LLLLLL", "" = none
		bool        g_weaponMode{ true };  // Z = left-hand weapon (true) or the Starborn power (false); Alt+Z flips it
		std::string g_result;      // message of the last UI action, "" = it worked
		int         g_seq{ 0 };

		bool               g_deferred{ false };
		bool               g_keyDown{ false };       // the power key's current press has been seen
		bool               g_altPress{ false };      // ...and it began with the left-hand key held: switch the slot
		bool               g_attackHeld{ false };    // the attack button is held back from the game
		bool               g_attackDown{ false };
		bool               g_attackSwung{ false };
		bool               g_loggedUserEvent{ false };
		std::size_t        g_clip{ 0 };
		Clock::time_point  g_lastSwing{};
		bool               g_hitPending{ false };
		bool               g_mirrored{ false };   // the graph is playing an off-hand swing
		Clock::time_point  g_mirrorOffAt{};
		Clock::time_point  g_hitAt{};
		std::string        g_whyNot;  // why dual wielding is off right now

		// Skyrim-style left-hand equip: the right-hand weapon before the last
		// equip, and a re-equip of it we asked for (its event is not a choice).
		RE::TESFormID g_rightHand{ 0 };
		RE::TESFormID g_reequip{ 0 };

		// Native left hand: our own EquipObject calls raise equip events too; those are
		// not player choices. Ensure() retries a pair at most a few times.
		std::unordered_map<RE::TESFormID, Clock::time_point> g_selfEquip;
		Clock::time_point                                     g_nextEnsure{};
		std::pair<RE::TESFormID, RE::TESFormID>               g_ensurePair{ 0, 0 };
		int                                                   g_ensureTries{ 0 };
		bool                                                  g_leftReal{ false };  // the chosen weapon is in the left hand

		// Dual-pistol reload rule: the left pistol is holstered while the right one
		// reloads; then the right one is holstered and the left one reloads in the right
		// hand; then both go back (left first). Ensure() and shots wait meanwhile.
		enum class Reload
		{
			kIdle,
			kRight,      // right pistol reloading, left holstered
			kSwap,       // left pistol moved into the right hand
			kLeft,       // left pistol reloading (in the right hand)
		};
		Reload            g_reload{ Reload::kIdle };
		Clock::time_point g_reloadUntil{};
		int               g_reloadBase{ 0 };
		bool              g_reloadKeyDown{ false };
		RE::TESFormID     g_reloadMain{ 0 };
		RE::TESFormID     g_reloadLeft{ 0 };
		// The left pistol equipped while the guns are out gets no model until the next
		// draw (seen after the dual reload): then holster and draw once.
		Clock::time_point g_leftMissingSince{};
		bool              g_leftMissing{ false };
		Clock::time_point g_nextRedraw{};
		int               g_redraws{ 0 };  // tries in this episode (at most 2)
		int               g_redrawStage{ 0 };  // 1 = holstering, waiting to draw
		Clock::time_point g_redrawUntil{};

		// Papyrus Actor.SheatheWeapon / DrawWeapon (natives at 0x1FCA870 / 0x1FCBDA0) are
		// thunks to actor vfunc 0x9B0 (slot 0x136, CommonLibSF DrawWeaponMagicHands) with
		// false / true; IsWeaponDrawn (0x1FD1490) = (byte at actor + 0xFC & 7) >= 3.
		constexpr std::size_t kDrawSlot = 0x9B0 / 8;
		void SetDrawn(RE::Actor* a_actor, bool a_draw)
		{
			using Fn = void (*)(RE::Actor*, bool);
			auto** vtbl = *reinterpret_cast<void***>(a_actor);
			reinterpret_cast<Fn>(vtbl[kDrawSlot])(a_actor, a_draw);
		}
		[[nodiscard]] bool WeaponDrawn(RE::Actor* a_actor)
		{
			return a_actor && (*(reinterpret_cast<const std::uint8_t*>(a_actor) + 0xFC) & 7) >= 3;
		}
		std::atomic<bool> g_reloadRequest{ false };  // ReloadNow(): as if the reload key was pressed

		// ---- config ---------------------------------------------------------

		[[nodiscard]] std::vector<std::string> SplitCSV(std::string_view a_csv)
		{
			std::vector<std::string> out;
			std::size_t              start = 0;
			while (start <= a_csv.size()) {
				auto end = a_csv.find(',', start);
				if (end == std::string_view::npos) {
					end = a_csv.size();
				}
				std::string t{ a_csv.substr(start, end - start) };
				const auto  notSpace = [](unsigned char c) { return std::isspace(c) == 0; };
				t.erase(t.begin(), std::find_if(t.begin(), t.end(), notSpace));
				t.erase(std::find_if(t.rbegin(), t.rend(), notSpace).base(), t.end());
				if (!t.empty()) {
					out.push_back(std::move(t));
				}
				start = end + 1;
			}
			return out;
		}

		void LoadConfig()
		{
			const auto ini = SFCF::Ini::FromPluginModule("DualWield.ini"sv);
			auto&      s = g_cfg;
			s.enabled = ini.GetBool("General", "Enabled", s.enabled);
			s.verbose = ini.GetBool("General", "Verbose", s.verbose);
            CombatShields::traceGuard.store(s.verbose ||
                SFCF::Ini::FromPluginModule("MadScience.ini"sv).GetUInt("DualWield","bTraceShieldMount",0)!=0);

			// Codes in ARC::Input's space (keyboard scancodes, 256+ mouse, 266+ pad); hex or decimal.
			const auto key = ini.GetString("Keys", "PowerKey", "0x2C");
			try {
				s.key = static_cast<std::uint32_t>(std::stoul(key, nullptr, 0));
			} catch (...) {
				REX::WARN("[DualWield] PowerKey '{}' is not a number; using Z.", key);
			}
			const auto left = ini.GetString("Keys", "LeftHandKey", "0x38");
			try {
				s.leftKey = static_cast<std::uint32_t>(std::stoul(left, nullptr, 0));
			} catch (...) {
				REX::WARN("[DualWield] LeftHandKey '{}' is not a number; using Left Alt.", left);
			}
			s.notify = ini.GetBool("General", "Notify", s.notify);
			s.native = ini.GetBool("Native", "Enabled", s.native);
			s.engineHits = ini.GetBool("Native", "EngineHits", s.engineHits);
			const auto reload = ini.GetString("Pistols", "ReloadKey", "0x13");
			try {
				s.reloadKey = static_cast<std::uint32_t>(std::stoul(reload, nullptr, 0));
			} catch (...) {
			}
			s.reloadSpeed = std::clamp(ini.GetFloat("Pistols", "ReloadSpeed", s.reloadSpeed), 0.1f, 2.0f);
			s.reloadTimeout = std::clamp(ini.GetFloat("Pistols", "ReloadTimeout", s.reloadTimeout), 2.0f, 20.0f);
			s.aim.cone = std::clamp(ini.GetFloat("Pistols", "ConeMult", s.aim.cone), 0.5f, 5.0f);
			s.aim.recoil = std::clamp(ini.GetFloat("Pistols", "RecoilMult", s.aim.recoil), 0.5f, 5.0f);
			s.aim.recovery = std::clamp(ini.GetFloat("Pistols", "RecoveryMult", s.aim.recovery), 0.5f, 5.0f);
			s.akimbo.enabled = ini.GetBool("Akimbo", "Enabled", s.akimbo.enabled);
			s.akimbo.spreadFirst = std::clamp(ini.GetFloat("Akimbo", "HandGapFirstPerson", s.akimbo.spreadFirst), 0.0f, 0.8f);
			s.akimbo.spreadThird = std::clamp(ini.GetFloat("Akimbo", "HandGapThirdPerson", s.akimbo.spreadThird), 0.0f, 0.8f);
			s.akimbo.sightDropDeg = std::clamp(ini.GetFloat("Akimbo", "SightedDropDegrees", s.akimbo.sightDropDeg), 0.0f, 80.0f);
			s.akimbo.sightBlend = std::clamp(ini.GetFloat("Akimbo", "SightedBlendSeconds", s.akimbo.sightBlend), 0.0f, 1.0f);
			const auto attack = ini.GetString("Keys", "AttackKey", "259");
			try {
				s.attackKey = static_cast<std::uint32_t>(std::stoul(attack, nullptr, 0));
			} catch (...) {
				REX::WARN("[DualWield] AttackKey '{}' is not a number; using mouse button 4.", attack);
			}

			auto binding=[&](const char* name,const char* fallback){
                const auto value=ini.GetString("ShieldMoves",name,fallback);
                try {
                    size_t end{};
                    const auto code=std::stoul(value,&end,0);
                    if(code<=281 && value.find_first_not_of(" \t",end)==std::string::npos) return std::uint32_t(code);
                } catch (...) {}
                REX::WARN("[DualWield] invalid {} '{}', using {}",name,value,fallback);
                return std::uint32_t(std::stoul(fallback,nullptr,0));
            };
            moveModifier=binding("Modifier","0x38");
            auto bind=[&](const char* name,const char* fallback,MoveButton& button){
                const auto code=binding(name,fallback);
                if(!code) return;
                if(code==s.key || code==s.attackKey || code==s.leftKey || code==s.reloadKey ||
                   code==moveModifier || code==257 || code==SFSE::InputMap::kGamepadButtonOffset_LT ||
                   code==chargeKey.code || code==sweepKey.code || (moveModifier==0x38 && code==0xB8)){
                    REX::WARN("[DualWield] conflicting {} {}, move disabled",name,code);
                    return;
                }
                button.code=code;
            };
            bind("ChargeKey","260",chargeKey);
            bind("SweepKey","258",sweepKey);
            bind("RiseKey","0x2F",riseKey);

            if (auto clips = SplitCSV(ini.GetString("Swing", "Clips", "meleeattack_b,meleeattack_d")); !clips.empty()) {
				s.clips = std::move(clips);
			}
			s.cooldown = std::max(0.1f, ini.GetFloat("Swing", "Cooldown", s.cooldown));
			s.hitDelay = std::clamp(ini.GetFloat("Swing", "HitDelay", s.hitDelay), 0.0f, 2.0f);
			s.mirror = ini.GetBool("Swing", "Mirror", s.mirror);
			s.mirrorSeconds = std::clamp(ini.GetFloat("Swing", "MirrorSeconds", s.mirrorSeconds), 0.2f, 3.0f);

			s.reach = std::max(0.5f, ini.GetFloat("Hit", "Reach", s.reach));
			s.weaponReach = ini.GetBool("Hit", "UseWeaponReach", s.weaponReach);
			s.cone = std::clamp(ini.GetFloat("Hit", "ConeDegrees", s.cone), 5.0f, 90.0f);
			s.damageMult = std::max(0.0f, ini.GetFloat("Hit", "DamageMult", s.damageMult));
			s.minDamage = std::max(0.0f, ini.GetFloat("Hit", "MinDamage", s.minDamage));
			s.hitTeammates = ini.GetBool("Hit", "HitTeammates", s.hitTeammates);
			s.assaultAlarm = ini.GetBool("Hit", "AssaultAlarm", s.assaultAlarm);

			if (auto k = SplitCSV(ini.GetString("Weapons", "OffhandKeywords", "WeaponTypeMelee1H,AnimGripPistol")); !k.empty()) {
				s.offhandKeywords = std::move(k);
			}
			if (auto k = SplitCSV(ini.GetString("Weapons", "MainKeywords", "WeaponTypeMelee1H,AnimGripPistol")); !k.empty()) {
				s.mainKeywords = std::move(k);
			}

			REX::INFO("[DualWield] {} '{}': key {} ({}), attack {} ({}), left-hand key {}, clips {}, reach {:.1f} m, cone {:.0f} deg.",
				ini.Exists() ? "loaded" : "no ini, defaults; looked for",
				ini.Path(), s.key, ARC::Input::Name(s.key), s.attackKey, ARC::Input::Name(s.attackKey),
				ARC::Input::Name(s.leftKey), s.clips.size(), s.reach, s.cone);
		}

		// Key names as players know them: SFSE counts mouse buttons from 0, so its
		// "Mouse Button 3" (code 259) is the side button usually called Mouse 4.
		[[nodiscard]] std::string ButtonName(std::uint32_t a_code)
		{
			if (a_code >= 259 && a_code <= 263) {
				return std::format("Mouse {}", a_code - 255);
			}
			return ARC::Input::Name(a_code);
		}

		// ---- forms ----------------------------------------------------------

		[[nodiscard]] bool HasAny(RE::TESObjectWEAP* a_weap, const std::vector<std::string>& a_keywords)
		{
			if (!a_weap || RequiresBothHands(a_weap)) {
				return false;
			}
			return std::ranges::any_of(a_keywords, [&](const std::string& a_kw) { return a_weap->HasKeywordString(a_kw); });
		}

		// The left hand plays the right weapon's own animation mirrored, so both hands
		// hold the same kind: one-handed melee with melee, pistol with pistol.
		bool IsShield(RE::TESObjectWEAP* weapon)
		{
			return weapon && weapon->HasKeywordString("MS_CombatShield");
		}

		enum class Family
		{
			kNone,
			kShield,
			kMelee,
			kPistol
		};

		[[nodiscard]] Family FamilyOf(RE::TESObjectWEAP* a_weap)
		{
			if (!a_weap || RequiresBothHands(a_weap)) {
				return Family::kNone;
			}
			if (IsShield(a_weap)) return Family::kShield;
			if (a_weap->HasKeywordString("WeaponTypeMelee1H")) {
				return Family::kMelee;
			}
			if (a_weap->HasKeywordString("AnimGripPistol")) {
				return Family::kPistol;
			}
			return Family::kNone;
		}

		[[nodiscard]] RE::TESObjectWEAPInstanceData* DataOf(RE::TESObjectWEAP* a_weap)
		{
			return a_weap ? a_weap->weaponData.get() : nullptr;
		}

		[[nodiscard]] float BaseDamage(RE::TESObjectWEAP* a_weap)
		{
			auto* data = DataOf(a_weap);
			return (data && data->WeaponDamage) ? data->WeaponDamage->attackDamage : 0.0f;
		}

		// The weapon's own reach factor (vanilla melee keeps it near 1). Anything
		// outside 0.3 - 3 is not a factor and is ignored.
		[[nodiscard]] float ReachFactor(RE::TESObjectWEAP* a_weap)
		{
			auto* data = DataOf(a_weap);
			const float r = (data && data->WeapDataMelee) ? data->WeapDataMelee->reach : 1.0f;
			return (r >= 0.3f && r <= 3.0f) ? r : 1.0f;
		}

		[[nodiscard]] std::string KeyOf(RE::TESForm* a_form)
		{
			if (!a_form) return {};
            auto key = SFCF::VirtualIds::NameString(a_form->GetFormID());
            if (key.empty() && SFCF::DynamicForms::IsDynamic(a_form))
                if (auto* weapon = a_form->As<RE::TESObjectWEAP>()) key = ARC::WeaponRunes::Key(weapon);
            return key;
		}

		[[nodiscard]] RE::TESObjectWEAP* WeaponOfKey(std::string_view a_key)
		{
			if (a_key.empty()) {
				return nullptr;
			}
			std::uint32_t id = 0;
            if (a_key.starts_with("dynamic:") && a_key.size() == 16) {
                const auto* begin = a_key.data() + 8;
                const auto* end = a_key.data() + a_key.size();
                const auto parsed = std::from_chars(begin, end, id, 16);
                if (parsed.ec != std::errc{} || parsed.ptr != end || (id >> 24) != 0xFF) return nullptr;
                auto* form = RE::TESForm::LookupByID(id);
                return form && SFCF::DynamicForms::IsDynamic(form) ? form->As<RE::TESObjectWEAP>() : nullptr;
            }
            id = SFCF::VirtualIds::Resolve(a_key);
			auto*      form = id ? RE::TESForm::LookupByID(id) : nullptr;
			return form ? form->As<RE::TESObjectWEAP>() : nullptr;
		}

		[[nodiscard]] std::string Name(RE::TESForm* a_form)
		{
			auto* weap = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr;
			const char* name = weap ? weap->GetFullName() : nullptr;
			return (name && *name) ? std::string(name) : KeyOf(a_form);
		}

		// ---- the player's hands ---------------------------------------------

		struct Hands
		{
			std::string shieldKey;
			CombatShields::Modules shieldMods{};
			RE::TESObjectWEAP* main{ nullptr };     // the weapon in the right hand (or the only one)
			RE::TESObjectWEAP* left{ nullptr };     // the weapon the engine holds in the left hand
			RE::TESObjectWEAP* offhand{ nullptr };  // the chosen one, when carried
			std::uint32_t      offhandCount{ 0 };
		};

		[[nodiscard]] Hands ReadHands(RE::Actor* a_player, RE::TESObjectWEAP* a_offhand)
		{
			Hands h;
			if (!a_player) {
				return h;
			}
			std::uint32_t ordinal=0;
			a_player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				auto* weap = a_item.object ? a_item.object->As<RE::TESObjectWEAP>() : nullptr;
				if (!weap) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				// Flag 1 selects the record's own slot. A LeftHand shield and a
                // RightHand weapon can both have this flag in the same frame.
                const bool equipped=a_item.IsEquipped();
                const int hand=equipped ? Native::HandOf(a_item.flags.underlying()) : -1;
                const auto* slot=static_cast<RE::BGSEquipType*>(weap)->equipSlot;
                if (slot && (slot->GetFormID()==0x49BE1 || slot->GetFormID()==0x49BE2))
                    return RE::BSContainer::ForEachResult::kContinue;
                const bool left=equipped && Native::LeftSlot(weap) ? hand==0 : hand==1;
                if (equipped) {
                    (left ? h.left : h.main) = weap;
				}
				if (weap == a_offhand) {
					for (const auto& stack : a_item.stacks) {
						if (equipped && left &&
							h.shieldKey.empty() && IsShield(weap)) {
							// ExtraUniqueID equality compares these two payload fields on 1.16.244.
							if (stack.extra && FFR::Game::Base()) {
								ARC::Parts::ForEachAttachment(stack.extra.get(),&h.shieldMods,[](void* result,const char* edid) {
									static_cast<CombatShields::Modules*>(result)->apply(edid);
								});
								auto* id=stack.extra->GetByType(RE::ExtraDataType::kUniqueID);
								if (id) {
									auto* bytes=reinterpret_cast<const unsigned char*>(id);
									std::uint16_t serial{};
									std::uint32_t source{};
									std::memcpy(&serial,bytes+0x18,sizeof(serial));
									std::memcpy(&source,bytes+0x1C,sizeof(source));
									if (serial) h.shieldKey=std::format("{}#{}:{}",g_offhandKey,source,serial);
								}
							}
							if (h.shieldKey.empty()) {
								auto token=reinterpret_cast<std::uintptr_t>(stack.extra.get());
								if (!token) token=reinterpret_cast<std::uintptr_t>(a_item.instanceData.get());
								h.shieldKey=g_shieldSlots.identify(g_offhandKey,token,ordinal);
							}
						}
						ordinal+=stack.count;
						h.offhandCount += stack.count;
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			// The same weapon in both hands takes two of it.
			const std::uint32_t need = (h.main && h.main == a_offhand) ? 2u : 1u;
			if (a_offhand && h.offhandCount >= need) {
				h.offhand = a_offhand;
			}
			return h;
		}

		[[nodiscard]] bool MenuOpen()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui) {
				return true;
			}
			static constexpr const char* kMenus[]{
				"PauseMenu", "DialogueMenu", "ContainerMenu", "DataMenu", "LoadingMenu", "MessageBoxMenu",
				"WorkshopMenu", "MainMenu", "SpaceshipEditorMenu", "PhotoModeMenu", "Console", "BarterMenu",
				"InventoryMenu", "FavoritesMenu"
			};
			return std::ranges::any_of(kMenus, [&](const char* a_name) { return ui->IsMenuOpen(RE::BSFixedString{ a_name }); });
		}

		// Whether a tap would swing right now; g_whyNot says why not.
		[[nodiscard]] bool Ready(RE::Actor* a_player, Hands& a_hands)
		{
			auto* chosen = WeaponOfKey(g_offhandKey);
			a_hands = ReadHands(a_player, chosen);
			if (!g_cfg.enabled) {
				g_whyNot = "Dual wield is switched off in DualWield.ini.";
			} else if (!a_player) {
				g_whyNot = "No player.";
			} else if (RequiresBothHands(a_hands.main) || RequiresBothHands(chosen)) {
				g_whyNot = "The segmented whip requires both hands.";
			} else if (g_offhandKey.empty()) {
				g_whyNot = "No off-hand weapon chosen.";
			} else if (!chosen) {
				g_whyNot = "The chosen off-hand weapon's plugin is not loaded.";
			} else if (!a_hands.offhand) {
				g_whyNot = (a_hands.main == chosen) ? "Using the same weapon in both hands takes two of it." : "The off-hand weapon is not in your inventory.";
			} else if (IsShield(a_hands.main) || !HasAny(a_hands.main, g_cfg.mainKeywords)) {
				g_whyNot = "Hold a one-handed melee weapon or a pistol in your right hand.";
			} else if (!IsShield(chosen) && FamilyOf(a_hands.main) != FamilyOf(a_hands.offhand)) {
				g_whyNot = "Both hands need the same kind of weapon: melee with melee, pistol with pistol.";
			} else if (!g_weaponMode) {
				g_whyNot = "The power slot holds your Starborn power (Alt+Z puts the left-hand weapon there).";
			} else {
				g_whyNot.clear();
				return true;
			}
			return false;
		}

		// ---- Papyrus --------------------------------------------------------

		template <class... Args>
		bool DispatchScript(const char* script, const char* a_function, Args... a_args)
		{
			auto* game = RE::GameVM::GetSingleton();
			auto* vm = game ? game->GetVM() : nullptr;
			if (!vm) {
				return false;
			}
			return vm->DispatchStaticCall(
				RE::BSFixedString{ script },
				RE::BSFixedString{ a_function },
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

		template <class... Args>
		bool Dispatch(const char* function, Args... args)
		{
			return DispatchScript(kActions, function, args...);
		}

		// ---- swing and hit ----------------------------------------------------

		[[nodiscard]] bool FirstPerson()
		{
			auto* cam = RE::PlayerCamera::GetSingleton();
			return cam && cam->IsInFirstPerson();
		}

		[[nodiscard]] bool GraphEvent(RE::Actor* a_actor, const char* a_event)
		{
			return a_actor && a_actor->NotifyAnimationGraphImpl(RE::BSFixedString{ a_event });
		}

		void MirrorOff(RE::Actor* a_player, const char* a_why)
		{
			if (!g_mirrored) {
				return;
			}
			g_mirrored = false;
			Native::SetLeftHitWindow(false);
			const bool ok = GraphEvent(a_player, kMirrorOff);
			if (g_cfg.verbose) {
				REX::INFO("[DualWield] mirror off ({}){}.", a_why, ok ? "" : ", not handled");
			}
		}

		// The mirrored swing: MadScience_DualWield - Main.ba2 patches Player_Melee /
		// 1stPerson_Melee with a switch that mirrors the attack subgraph on
		// DW_MirrorOn. Then the ordinary MeleeAttackStart plays the drawn weapon's
		// own combo on the left arm. False when the graph does not take it (weapons
		// away, or the archive is not installed): the caller falls back.
		bool MirroredSwing(RE::Actor* a_player, const Clock::time_point a_now, Family a_family)
		{
			if (!g_cfg.mirror || !GraphEvent(a_player, kMirrorOn)) {
				return false;
			}
			// Pistols: the gun graph's GunActions branch (patched like MeleeAttacks) plays
			// the right pistol's single-shot fire mirrored; its weapon-fire event then fires
			// the left pistol through the WeaponFireHandler hook.
			if (!GraphEvent(a_player, a_family == Family::kPistol ? "FireSingleStart" : "MeleeAttackStart")) {
				(void)GraphEvent(a_player, kMirrorOff);
				return false;
			}
			g_mirrored = true;
			g_mirrorOffAt = a_now + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(g_cfg.mirrorSeconds));
			return true;
		}

		bool Swing(RE::Actor* a_player,Strike move=Strike::bash)
		{
			const auto now = Clock::now();
			if (g_hitPending || now - g_lastSwing < std::chrono::duration<float>(g_cfg.cooldown) || g_reload != Reload::kIdle) {
				return false;
			}
			Family family = Family::kNone;
			{
				std::scoped_lock lock(g_lock);
				const auto hands = ReadHands(a_player, WeaponOfKey(g_offhandKey));
                if (hands.offhand && hands.offhand->HasKeywordString("Arc_kw_AetherguardFist")) return false;
				family = IsShield(hands.offhand) ? Family::kShield : FamilyOf(hands.main);
				g_previousPlate = {};
				g_bashItem = hands.shieldKey;
				g_bashWeapon = IsShield(hands.offhand) ? hands.offhand->GetFormID() : 0;
			}
            if (g_bashWeapon) {
                if (!g_leftReal || !Akimbo::ShieldPose().valid()) return false;
                g_strike=move;
                Akimbo::PlateBash(move);
                if(move!=Strike::bash) g_field.addHeat(move==Strike::rise ? 15.f : 9.f);
                g_lastSwing=now;
                g_hitPending=true;
                g_hitAt=now+std::chrono::milliseconds(move==Strike::rise ? 285 : move==Strike::sweep ? 245 : 217);
                return true;
            }
			if (family == Family::kPistol) {
				if (!g_leftReal || !Native::FireHookInstalled()) {
					REX::INFO("[DualWield] no off-hand shot: the left pistol is not in the left hand (or the fire hook is missing).");
					return false;
				}
				{
					// A left pistol without a model has no muzzle: its shot spawned broken
					// hits (target floating, bleeding in mid-air; user, 2026-12-15).
					bool shownRight = false, shownLeft = false;
					Akimbo::GunsShown(shownRight, shownLeft);
					if (!shownLeft) {
						REX::INFO("[DualWield] no off-hand shot: the left pistol has no model (not drawn).");
						return false;
					}
				}
				if (!MirroredSwing(a_player, now, family)) {
					REX::INFO("[DualWield] no off-hand shot: the gun graph did not take the mirrored fire (weapons away, or the graph archive is missing).");
					return false;
				}
				g_lastSwing = now;
				Native::SetLeftHitWindow(true);
				REX::INFO("[DualWield] shot (mirrored right-hand fire, {} person).", FirstPerson() ? "1st" : "3rd");
				return true;
			}
			if (family == Family::kMelee && MirroredSwing(a_player, now, family)) {
				g_lastSwing = now;
				if (g_leftReal && Native::HitHookInstalled()) {
					// The mirrored clip's own HitFrame becomes the left hand's engine hit.
					Native::SetLeftHitWindow(true);
				} else {
					g_hitPending = true;
					g_hitAt = now + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(g_cfg.hitDelay));
				}
				REX::INFO("[DualWield] swing (mirrored right-hand attack, {} person).", FirstPerson() ? "1st" : "3rd");
				return true;
			}
			const auto& clip = g_cfg.clips[g_clip++ % g_cfg.clips.size()];
			const auto  edid = std::format("DW_Swing{}_{}", FirstPerson() ? "1P" : "3P", clip);
			auto*       idle = SFCF::Forms::ByEditorID(edid);
			if (!idle) {
				static bool warned = false;
				if (!std::exchange(warned, true)) {
					REX::WARN("[DualWield] idle {} not found: is MadScience_DualWield.esm enabled?", edid);
				}
			}
			// sfcf_dualwield_act.Swing draws the weapons first when they are away
			// (then CancelSwing() drops the hit) and plays the idle; None = no animation.
			if (!Dispatch("Swing", a_player, static_cast<RE::TESForm*>(idle))) {
				REX::WARN("[DualWield] sfcf_dualwield_act.Swing did not dispatch: is sfcf_dualwield_act.pex installed?");
				return false;
			}
			g_lastSwing = now;
			g_hitPending = true;
			g_hitAt = now + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(g_cfg.hitDelay));
			REX::INFO("[DualWield] swing ({}{}).", edid, idle ? "" : ", idle missing");
			return true;
		}

		struct Vec
		{
			float x, y, z;
		};

		[[nodiscard]] RE::Actor* PickTarget(RE::Actor* a_player, float a_reach)
		{
			const auto  pos = a_player->GetPosition();
			const Vec   eye{ pos.x, pos.y, pos.z + 1.5f };
			const float yaw = a_player->GetAngleZ();
			const Vec   fwd{ std::sin(yaw), std::cos(yaw), 0.0f };
			const float cosCone = std::cos(g_cfg.cone * 3.14159265f / 180.0f);

			RE::Actor* best = nullptr;
			float      bestScore = 1e9f;
			SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kHighAndMiddleHigh, [&](RE::Actor* a_actor) {
				if (a_actor == a_player || a_actor->IsDead()) {
					return;
				}
				if (!g_cfg.hitTeammates && a_actor->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate)) {
					return;
				}
				const auto p = a_actor->GetPosition();
				const Vec  v{ p.x - eye.x, p.y - eye.y, (p.z + 1.0f) - eye.z };
				const float flat = std::sqrt(v.x * v.x + v.y * v.y);
				const float dist = std::sqrt(flat * flat + v.z * v.z);
				// A body is about 0.4 m from its centre to its edge.
				if (dist > a_reach + 0.4f || std::abs(v.z) > 1.8f) {
					return;
				}
				const float facing = flat > 0.05f ? (v.x * fwd.x + v.y * fwd.y) / flat : 1.0f;
				if (facing < cosCone) {
					return;
				}
				const float score = dist * (2.0f - facing);
				if (score < bestScore) {
					bestScore = score;
					best = a_actor;
				}
			});
			return best;
		}

        RE::Actor* PlateTarget(RE::Actor* player,const CombatShields::Bash::Pose& prior,
                               const CombatShields::Bash::Pose& current,bool rush)
        {
            using namespace CombatShields::Bash;
			const auto feet=player->GetPosition();
			const float yaw=player->GetAngleZ();
			RE::Actor* victim=nullptr;
			float earliest=2.f, nearest=1e9f;
			SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kHighAndMiddleHigh,[&](RE::Actor* actor) {
				if (!actor || actor==player || actor->IsDead() ||
					(!g_cfg.hitTeammates && actor->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate))) return;
				const auto p=actor->GetPosition();
				const float dist=p.GetDistance(feet);
				if (!(dist<=std::min(2.5f,g_cfg.reach) && (p.x-feet.x)*std::sin(yaw)+(p.y-feet.y)*std::cos(yaw)>0)) return;
				if (rush && (actor->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate) || !FFR::Game::IsHostile(actor,player))) return;
                const V chest=Akimbo::TargetChest(actor);
				const V base{p.x,p.y,p.z};
				// Overlapping torso samples plus a smaller head sphere. Keep the
				// target approximation independent of the moving shield geometry.
				float hit=2;
				for (float t : {.36f,.59f,.82f,1.f,1.23f}) {
					const V center=base+(chest-base)*t;
					hit=std::min(hit,contact(prior,current,center,t>1.f?.16f:.235f));
				}
				if (hit<=1 && (hit<earliest || (hit==earliest && dist<nearest))) {
					victim=actor; earliest=hit; nearest=dist;
				}
			});
            return victim;
        }

        struct Charge {
            bool pending{},moving{};
            Clock::time_point until{},ready{};
            std::string item;
            RE::NiPoint3 origin{};
        } charge;

        bool ChargeKey(RE::Actor* player,const Hands& hands,bool active,bool pressed)
        {
            const auto now=Clock::now();
            if(!active || g_field.lockout>0 || g_field.recharge>0 || g_hitPending ||
               hands.shieldKey.empty() || charge.item!=hands.shieldKey || now>=charge.until){
                if(charge.moving && player){
                    const float traveled=player->GetPosition().GetDistance(charge.origin);
                    if(!active || now<charge.until)(void)ARC::VmBridge::StopDash(player);
                    REX::INFO("[DualWield] charge finished, traveled {:.2f} m",traveled);
                }
                if(charge.pending && CombatShields::traceGuard)
                    REX::INFO("[ShieldMove] charge canceled before launch active={} braced={} expired={}",active,g_field.braced,now>=charge.until);
                charge.pending=charge.moving=false;
            }
            if(active && pressed && !hands.shieldKey.empty() && !g_hitPending &&
               now>=charge.ready && g_field.lockout<=0 && g_field.recharge<=0 && Akimbo::ShieldPose().valid()){
                charge.item=hands.shieldKey;
                charge.until=now+std::chrono::milliseconds(950);
                charge.ready=now+std::chrono::milliseconds(1800);
                charge.pending=true;
                REX::INFO("[DualWield] shield charge requested");
            } else if(pressed && CombatShields::traceGuard) {
                REX::INFO("[ShieldMove] charge rejected active={} item={} pendingHit={} cooldown={} lockout={} recharge={} plate={}",
                    active,!hands.shieldKey.empty(),g_hitPending,now<charge.ready,g_field.lockout,g_field.recharge,Akimbo::ShieldPose().valid());
            }
            if(charge.pending && g_field.braced && player){
                charge.pending=false;
                const auto pos=player->GetPosition();
                const auto yaw=player->GetAngleZ();
                const RE::NiPoint3 forward{std::sin(yaw),std::cos(yaw),0};
                const RE::NiPoint3 side{forward.y,-forward.x,0};
                float distance=3.6f;
                if(!ARC::WorldRay::Ready())(void)ARC::WorldRay::Init();
                for(float offset:{-.22f,0.f,.22f})for(float height:{.32f,1.f,1.65f}){
                    auto start=pos+side*offset;
                    start.z+=height;
                    const auto hit=ARC::WorldRay::CastFor(player,start,start+forward*4.2f);
                    if(hit.hit)distance=std::min(distance,hit.distance-.55f);
                }
                if(ARC::WorldRay::Ready() && distance>.35f){
                    charge.origin=pos;
                    charge.moving=ARC::VmBridge::DashCaster(player,pos+forward*distance,7.5f);
                    charge.until=now+std::chrono::milliseconds(180+int(distance*1000/7.5f));
                    if(charge.moving)g_field.addHeat(10.f);
                }
                REX::INFO("[DualWield] charge launched={} clearance={:.2f} m",charge.moving,distance);
            }
            return charge.pending || charge.moving;
        }

        void TickRush(RE::Actor* player,const Hands& hands,bool guarding)
        {
            using namespace CombatShields;
            static auto last=Clock::now();
            const auto now=Clock::now();
            const float dt=std::chrono::duration<float>(now-last).count();
            last=now;
            if (!guarding || !player || !hands.left || g_field.lockout>0 ||
                g_field.recharge>0 || !FFR::Game::Base()) {
                g_rush.step(dt,false,false,{}, {}, {}, {});
                return;
            }
            const auto pose=Akimbo::ShieldPose();
            const auto feet=player->GetPosition();
            const auto yaw=player->GetAngleZ();
            const bool sprint=charge.moving || ARC::Input::Held(0x2A) || ARC::Input::Held(SFSE::InputMap::kGamepadButtonOffset_LEFT_THUMB);
            const auto t=g_rush.step(dt,true,sprint,hands.shieldKey,{feet.x,feet.y,feet.z},
                                     {std::sin(yaw),std::cos(yaw),0},pose);
            if (!(t.seconds>0) || !g_field.braced) return;
            auto* victim=PlateTarget(player,t.previous,pose,true);
            if (!victim) return;
            const float base=std::max(g_cfg.minDamage,BaseDamage(hands.left)*g_cfg.damageMult)*hands.shieldMods.bash;
            const float damage=Rush::damage(base,t);
            const bool shove=g_rush.pushDelay<=0;
            // The existing damage-only action rechecks hostility and WeaponLeft line of sight.
            const bool sent=shove ?
                DispatchScript("MS_CS770A_Actions","Bash",player,victim,damage,false,std::clamp(t.speed*.55f,2.f,5.f)) :
                DispatchScript("MS_CS770A_Actions","Resonance",player,victim,damage,0.f);
            if (sent) {
                g_field.addHeat(22.f*t.seconds);
                if (shove) {
                    g_rush.pushDelay=.45f;
                    Akimbo::PlateRequest(true,true,true);
                    REX::INFO("[DualWield] shield charge contact {:08X}, {:.2f} m/s",victim->GetFormID(),t.speed);
                }
            }
        }

		// Sample the physical plate through the contact interval, never the energy FX.
		void SweepBash(RE::Actor* player, const Hands& hands, bool ready)
		{
			using namespace CombatShields::Bash;
			const auto now=Clock::now();
			if (!ready || !player || player->IsDead() || !hands.offhand || hands.left!=hands.offhand ||
				hands.shieldKey!=g_bashItem || hands.left->GetFormID()!=g_bashWeapon || now>g_hitAt+std::chrono::milliseconds(100) ||
				(*reinterpret_cast<const std::uint8_t*>(reinterpret_cast<const std::byte*>(player)+0xFC)&7)<3) {
				g_hitPending=false;
				return;
			}
			if (now+std::chrono::milliseconds(95)<g_hitAt) return;
			const Pose current=Akimbo::ShieldPose();
			const Pose prior=std::exchange(g_previousPlate,current);
			if (!current.valid()) return;
            auto* victim=PlateTarget(player,prior,current,false);
            if (!victim) return;
            const float nearest=victim->GetPosition().GetDistance(player->GetPosition());
			g_hitPending=false;
			const float power=CombatShields::guard.chargeOf(hands.shieldKey);
			const float multiplier=g_strike==Strike::rise ? 1.45f : g_strike==Strike::sweep ? .85f : 1.f;
            const float damage=std::max(g_cfg.minDamage,BaseDamage(hands.offhand)*g_cfg.damageMult)*hands.shieldMods.bash*multiplier+power;
			const int spell=hands.shieldMods.reactiveSpell;
			const float force=(g_strike==Strike::sweep ? 4.f : 2.f)+power*.05f;
			const bool reactive=spell && power>=12.f;
			const bool sent=reactive ?
				DispatchScript("MS_CS770A_Reactive","Bash",player,victim,damage,g_cfg.assaultAlarm,force,spell) :
				DispatchScript("MS_CS770A_Actions","Bash",player,victim,damage,g_cfg.assaultAlarm,force);
			if (sent) {
				CombatShields::guard.spendCharge(hands.shieldKey,power);
				REX::INFO("[DualWield] shield contact {:08X}, {:.2f} m, {:.1f} damage requested.",victim->GetFormID(),nearest,damage);
			}
		}

		void Hit(RE::Actor* a_player)
		{
			Hands hands;
			{
				std::scoped_lock lock(g_lock);
				if (!Ready(a_player, hands)) {
					return;  // weapon swapped or gone between swing and hit
				}
			}
			if (g_bashWeapon || IsShield(hands.offhand)) return;
			const float reach = g_cfg.reach * (g_cfg.weaponReach ? ReachFactor(hands.offhand) : 1.0f);
			auto*       target = PickTarget(a_player, reach);
			if (!target) {
				REX::INFO("[DualWield] swing hit nothing within {:.1f} m.", reach);
				return;
			}
			const float damage = std::max(g_cfg.minDamage, BaseDamage(hands.offhand) * g_cfg.damageMult);
			auto*       healthAV = RE::ActorValue::GetSingleton() ? RE::ActorValue::GetSingleton()->health : nullptr;
			const float health = healthAV ? target->GetActorValue(*healthAV) : 1e9f;
			const bool  kill = health <= damage;
			Dispatch("Hit", a_player, target, damage, kill, g_cfg.assaultAlarm);
			REX::INFO("[DualWield] {} hits '{}' for {:.1f} ({:.0f} hp left before){}.",
				Name(hands.offhand), target->GetDisplayFullName(), damage, health, kill ? ", killing blow" : "");
		}

		// ---- Skyrim-style left-hand equip ---------------------------------------

		void Notify(const std::string& a_text)
		{
			if (g_cfg.notify) {
				Dispatch("Notify", RE::BSFixedString{ a_text.c_str() });
			}
		}

		// A weapon the player just equipped (main thread). With the left-hand key
		// held, a one-handed melee weapon goes to the left hand and the previous
		// right-hand weapon is put back; the left-hand weapon itself empties it.
		void OnEquip(RE::TESFormID a_id)
		{
			auto* form = RE::TESForm::LookupByID(a_id);
			auto* weap = form ? form->As<RE::TESObjectWEAP>() : nullptr;
			if (!weap) {
				return;
			}
			if (a_id == g_reequip) {
				g_reequip = 0;
				g_rightHand = a_id;
				return;
			}
			if (const auto self = g_selfEquip.find(a_id); self != g_selfEquip.end()) {
				if (Clock::now() < self->second) {
					return;  // our own EquipObject call
				}
				g_selfEquip.erase(self);
			}
			if (g_cfg.enabled && IsShield(weap)) {
                // LeftHand EQUP is authoritative, including equip notifications during a raise.
                (void)SetOffhand(KeyOf(weap));
                return;
            }
            const bool left = g_cfg.enabled && ARC::Input::Held(g_cfg.leftKey) && (IsShield(weap) || HasAny(weap, g_cfg.offhandKeywords));
			if (!left) {
				g_rightHand = a_id;
				return;
			}

			std::string current;
			{
				std::scoped_lock lock(g_lock);
				current = g_offhandKey;
			}
			const auto key = KeyOf(weap);
			if (key == current) {
				(void)SetOffhand("");
				Notify(std::format("Left hand emptied ({})", Name(weap)));
			} else if (const auto why = SetOffhand(key); !why.empty()) {
				Notify(why);
				g_rightHand = a_id;
				return;
			} else {
				Notify(std::format("{} in the left hand", Name(weap)));
			}

			// Put the right hand back the way it was, when that was another weapon.
			auto* prev = g_rightHand ? RE::TESForm::LookupByID(g_rightHand) : nullptr;
			if (g_cfg.native && key != current && prev && g_rightHand != a_id) {
				// Engine left hand: the new weapon into LeftHand first, then the previous
				// right-hand weapon back into RightHand (that order keeps both).
				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* prevWeap = prev->As<RE::TESObjectWEAP>();
				const auto until = Clock::now() + std::chrono::seconds(2);
				g_selfEquip[a_id] = until;
				g_selfEquip[g_rightHand] = until;
				(void)Native::RetagInventory(player);
				(void)Native::Equip(player, weap, true);
				(void)Native::Equip(player, prevWeap, false);
				g_ensureTries = 0;
				return;
			}
			if (prev && g_rightHand != a_id) {
				g_reequip = g_rightHand;
				Dispatch("Equip", RE::PlayerCharacter::GetSingleton(), prev);
			} else {
				g_rightHand = a_id;
			}
		}

		class EquipSink final : public RE::BSTEventSink<RE::TESEquipEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent& a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
			{
				auto* actor = a_event.actor.get();
				if (!a_event.equipped || !actor || !actor->IsPlayerRef()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const auto id = a_event.baseObject;
				SFCF::MainThread::Post([id] { OnEquip(id); });
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		EquipSink g_equipSink;

		// Alt+Z: the power key switches between the left-hand weapon and the
		// selected Starborn power.
		void ToggleMode(RE::Actor* a_player)
		{
			bool        weapon;
			std::string offhand;
			{
				std::scoped_lock lock(g_lock);
				g_weaponMode = !g_weaponMode;
				weapon = g_weaponMode;
				auto* chosen = WeaponOfKey(g_offhandKey);
				offhand = chosen ? Name(chosen) : std::string{};
			}
			if (!weapon) {
				MirrorOff(a_player, "switched to the power");
				g_hitPending = false;
			}
			g_ensureTries = 0;
			g_nextEnsure = Clock::now();
			const auto key = ARC::Input::Name(g_cfg.key);
			if (weapon) {
				const auto attack = ButtonName(g_cfg.attackKey);
				Notify(offhand.empty() ? std::format("Left-hand weapon in the power slot (none chosen: hold Left Alt while you equip one)")
				                       : std::format("{} in the power slot: {} attacks", offhand, attack));
			} else {
				Notify("Starborn power in the power slot");
			}
			REX::INFO("[DualWield] power slot ({}) now holds {}.", key, weapon ? "the left-hand weapon" : "the Starborn power");
		}

		// Native left hand: keep the engine's LeftHand slot in step with the choice.
		// Weapon mode + right-hand one-handed melee + chosen weapon carried -> it is in
		// the left hand (left first, then the right one back); otherwise the left hand
		// is emptied. A pair that keeps failing is left alone after 3 tries (the
		// invisible fallback then still works).
		void Ensure(RE::Actor* a_player, const Hands& a_hands, bool a_weaponMode)
		{
			g_leftReal = a_hands.offhand && a_hands.left == a_hands.offhand;
			if (!g_cfg.native || !a_player || Clock::now() < g_nextEnsure || g_reload != Reload::kIdle) {
				return;
			}
			g_nextEnsure = Clock::now() + std::chrono::seconds(1);
			const bool want = g_cfg.enabled && a_weaponMode && a_hands.offhand && a_hands.main != a_hands.offhand && !IsShield(a_hands.main) &&
			                  !RequiresBothHands(a_hands.offhand) && HasAny(a_hands.main, g_cfg.mainKeywords);
			const auto until = Clock::now() + std::chrono::seconds(2);
			if (!want) {
                if (!RequiresBothHands(a_hands.main) && a_hands.left && a_hands.left->HasKeywordString("Arc_kw_AetherguardFist") &&
                    Native::LeftSlot(a_hands.left)) return;
				if (g_cfg.enabled && a_weaponMode && !a_hands.main && g_leftReal && IsShield(a_hands.left)) return;
                if (a_hands.left) {
                    g_selfEquip[a_hands.left->GetFormID()] = until;
					(void)Native::Unequip(a_player, a_hands.left, true);
					REX::INFO("[DualWield] left hand emptied ({}).", Name(a_hands.left));
				}
				return;
			}
			if (g_leftReal) {
				return;
			}
			const std::pair<RE::TESFormID, RE::TESFormID> pair{ a_hands.main->GetFormID(), a_hands.offhand->GetFormID() };
			if (pair != g_ensurePair) {
				g_ensurePair = pair;
				g_ensureTries = 0;
			}
			if (g_ensureTries >= 3) {
				return;
			}
			if (++g_ensureTries == 3) {
				REX::WARN("[DualWield] {} would not stay in the left hand next to {}; it stays invisible (DLL hit check).",
					Name(a_hands.offhand), Name(a_hands.main));
			}
			g_selfEquip[pair.first] = until;
			g_selfEquip[pair.second] = until;
			(void)Native::RetagInventory(a_player);
			(void)Native::Equip(a_player, a_hands.offhand, true);
			(void)Native::Equip(a_player, a_hands.main, false);
		}

		[[nodiscard]] RE::TBO_InstanceData* InstanceOf(RE::Actor* a_actor, RE::TESObjectWEAP* a_weap)
		{
			RE::TBO_InstanceData* data = nullptr;
			if (a_actor && a_weap) {
				a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
					if (a_item.object == a_weap) {
						data = a_item.instanceData.get();
						return RE::BSContainer::ForEachResult::kStop;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			return data;
		}

		// Two pistols out (left really in the left hand, no reload running): both get the
		// unbraced aim model; otherwise the originals come back.
		void UpdateAim(RE::Actor* a_player, const Hands& a_hands)
		{
			const bool dual = g_leftReal && g_reload == Reload::kIdle && FamilyOf(a_hands.main) == Family::kPistol &&
			                  FamilyOf(a_hands.left) == Family::kPistol;
			if (dual) {
				(void)Native::ApplyAimPenalty(a_hands.main, InstanceOf(a_player, a_hands.main), g_cfg.aim);
				(void)Native::ApplyAimPenalty(a_hands.left, InstanceOf(a_player, a_hands.left), g_cfg.aim);
			} else if (Native::AimPenaltyActive()) {
				Native::RestoreAimModels();
			}
		}

		[[nodiscard]] RE::TESObjectWEAP* WeapOf(RE::TESFormID a_id)
		{
			auto* form = a_id ? RE::TESForm::LookupByID(a_id) : nullptr;
			return form ? form->As<RE::TESObjectWEAP>() : nullptr;
		}

		void SelfEquip(RE::TESFormID a_id)
		{
			g_selfEquip[a_id] = Clock::now() + std::chrono::seconds(3);
		}

		void UpdateReload(RE::Actor* a_player, const Hands& a_hands)
		{
			const auto now = Clock::now();
			const bool keyHeld = ARC::Input::Held(g_cfg.reloadKey);
			const bool request = g_reloadRequest.exchange(false);
			const bool pressed = (keyHeld && !g_reloadKeyDown) || request;
			g_reloadKeyDown = keyHeld;
			const auto timeout = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(g_cfg.reloadTimeout));
			if (g_reload != Reload::kIdle) {
				(void)Native::SetGraphFloat(a_player, "ReloadSpeedMult", g_cfg.reloadSpeed);
			}
			switch (g_reload) {
			case Reload::kIdle:
				if (pressed && g_leftReal && FamilyOf(a_hands.main) == Family::kPistol && FamilyOf(a_hands.left) == Family::kPistol) {
					// R went to the game: the right pistol reloads. Free the left hand for it.
					g_reloadMain = a_hands.main->GetFormID();
					g_reloadLeft = a_hands.left->GetFormID();
					MirrorOff(a_player, "reload");
					Native::RestoreAimModels();
					SelfEquip(g_reloadLeft);
					(void)Native::Unequip(a_player, a_hands.left, true);
					g_reloadBase = Native::ReloadsDone();
					if (request) {
						(void)GraphEvent(a_player, "ReloadStart");  // no key went to the game
					}
					g_reloadUntil = now + timeout;
					g_reload = Reload::kRight;
					REX::INFO("[DualWield] dual reload: {} holstered, {} reloads.", Name(a_hands.left), Name(a_hands.main));
				}
				break;
			case Reload::kRight:
				if (Native::ReloadsDone() > g_reloadBase || now >= g_reloadUntil) {
					// Holster the right pistol; the left one goes into the right hand to reload.
					SelfEquip(g_reloadMain);
					SelfEquip(g_reloadLeft);
					(void)Native::Unequip(a_player, WeapOf(g_reloadMain), false);
					(void)Native::Equip(a_player, WeapOf(g_reloadLeft), false);
					g_reloadUntil = now + std::chrono::milliseconds(800);
					g_reload = Reload::kSwap;
				}
				break;
			case Reload::kSwap:
				if (now >= g_reloadUntil) {
					g_reloadBase = Native::ReloadsDone();
					const bool ok = GraphEvent(a_player, "ReloadStart");
					REX::INFO("[DualWield] dual reload: {} reloads in the right hand{}.", Name(WeapOf(g_reloadLeft)), ok ? "" : " (graph did not take ReloadStart)");
					g_reloadUntil = now + timeout;
					g_reload = Reload::kLeft;
				}
				break;
			case Reload::kLeft:
				if (Native::ReloadsDone() > g_reloadBase || now >= g_reloadUntil) {
					// Back the way it was: left pistol into the left hand, then the right one.
					SelfEquip(g_reloadMain);
					SelfEquip(g_reloadLeft);
					(void)Native::Equip(a_player, WeapOf(g_reloadLeft), true);
					(void)Native::Equip(a_player, WeapOf(g_reloadMain), false);
					g_reload = Reload::kIdle;
					g_ensureTries = 0;
					REX::INFO("[DualWield] dual reload done{}.", Native::ReloadsDone() > g_reloadBase ? "" : " (timed out waiting for the left reload)");
				}
				break;
			}
		}

		// ---- per frame ------------------------------------------------------

		std::atomic<int> g_guard{0};
        CombatShields::ShieldGraph g_shieldGraph;
        bool g_customShieldGraph{};
        bool g_testPerfectParry{};
        bool g_combatStates{};
        CombatShields::ShieldStates g_states;
		std::atomic<float> g_impact{0};
		Clock::time_point g_press{};
		class ShieldSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent& e, RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				const auto next = RE::BSEventNotifyControl::kContinue;
				const int guard = g_guard.load();
				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* cause = e.cause.get();
				if (!guard || !player || e.target.get() != player || !cause || cause == player || !e.usesHitData) return next;
				const auto from = cause->GetPosition();
				const auto& point = e.hitData.impactData.location;
				const auto& velocity = e.hitData.impactData.velocity;
				using CombatShields::Bash::V;
				const V contact{point.x,point.y,point.z};
				const V motion{velocity.x,velocity.y,velocity.z};
				const float speed=std::sqrt(motion.norm2());
				const V source=std::isfinite(speed) && speed>.01f ?
					contact-motion*(3.f/speed) : V{from.x,from.y,from.z+1.45f};
				const float damage = std::max(e.hitData.healthDamage,e.hitData.totalDamage);
				// Observation only. Never restore HP or write to a dispatched event.
				if (damage > 0 && std::isfinite(damage) && CombatShields::guard.reaction(source,contact)) g_impact.store(damage);
				return next;
			}
		} g_shieldSink;

		void Discharge(RE::Actor* player,const std::string& key)
		{
			if (!player || !FFR::Game::Base()) return;
			g_field.charge=CombatShields::guard.chargeOf(key);
			const float power = g_field.discharge();
			if (power <= 0) {
				Notify(g_field.lockout > 0 ? "Shield cooling" : "Shield needs 12 charge");
				return;
			}
			CombatShields::guard.spendCharge(key,power);
			CombatShields::guard.publish({});
			const auto origin = player->GetPosition();
			const float yaw = player->GetAngleZ();
			int sent = 0;
			SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kHighAndMiddleHigh, [&](RE::Actor* target) {
				if (!target || target == player || target->IsDead() || sent >= 12 ||
					target->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate)) return;
				const auto p = target->GetPosition();
				const float x = p.x-origin.x, y = p.y-origin.y, z = p.z-origin.z;
				const float distance = std::sqrt(x*x+y*y+z*z);
				const float facing = (x*std::sin(yaw)+y*std::cos(yaw))/std::max(distance,.01f);
				const float damage = g_field.mods.pulse*CombatShields::Field::pulseDamage(power,distance,facing);
				if (damage <= 0 || !FFR::Game::IsHostile(target,player)) return;
				if (DispatchScript("MS_CS770A_Actions","Resonance",player,target,damage,distance/20.f)) ++sent;
			});
			Notify(std::format("Resonance wave | {:.0f} charge",power));
		}

		bool SightPoint(RE::Actor* player,CombatShields::V chest,CombatShields::V& out)
		{
			auto* camera=RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->cameraRoot) return false;
			const auto& world=camera->cameraRoot->world;
			auto dir=world.rotate*RE::NiPoint3{0,1,0};
			if (!(dir.Unitize()>0)) return false;
			const auto eye=world.translate;
			const float depth=(chest.x-eye.x)*dir.x+(chest.y-eye.y)*dir.y+(chest.z-eye.z)*dir.z;
			// Keep shoulder-camera parallax. Skip the player along that same sightline.
			const auto from=eye+dir*((std::max)(0.f,depth)+.55f);
			const auto farPoint=from+dir*500.f;
			const auto ray=ARC::WorldRay::CastFor(player,from,farPoint);
			const auto point=ray.hit ? ray.point : farPoint;
			out={point.x,point.y,point.z};
			return std::isfinite(out.norm2());
		}

        bool ReturnHitscan(RE::Actor* player,CombatShields::Guard::RayReturn& ray)
        {
            if(!player || player->IsDead() || !player->parentCell ||
               CombatShields::Guard::Clock::now()>ray.expires || !ARC::WorldRay::Ready()) return false;
            RE::Actor* first=nullptr;
            SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kAll,[&](RE::Actor* actor) {
                if(!actor || actor==player || actor->IsDeleted() || actor->IsDisabled() ||
                   actor->parentCell!=player->parentCell) return true;
                const auto p=actor->GetPosition();
                if(ray.nearer({p.x,p.y,p.z},Akimbo::TargetChest(actor))) first=actor;
                return true;
            });
            // Allies and bystanders stop the ray even when they cannot take damage.
            if(!first || first->IsDead() || ray.nearest<=0 ||
               first->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate) ||
               !first->IsHostileToActor(player)) return false;
            const auto end=ray.start+(ray.end-ray.start)*ray.nearest;
            const auto result=ARC::WorldRay::CastFor(player,{ray.start.x,ray.start.y,ray.start.z},
                {end.x,end.y,end.z});
            if(!result.queried || result.hit) return false;
            ARC::Kinetics::ApplyPressure(first,ray.damage);
            return true;
        }

		void UpdateField(bool active, bool held, bool release,const std::string& key,bool paused,const CombatShields::Modules& mods,bool meleeGraph)
		{
			static auto last = Clock::now();
			const auto now = Clock::now();
			const float dt = std::chrono::duration<float>(now-last).count();
			last = now;
			static CombatShields::RaiseMotion motion;
            auto* player=active ? RE::PlayerCharacter::GetSingleton() : nullptr;
            const auto pose=player ? Akimbo::ShieldPose() : CombatShields::Bash::Pose{};
            const auto chest=player ? Akimbo::TargetChest(player) : CombatShields::Bash::V{};
            const bool raised=motion.update(key,active && held,pose,chest);
            const int previous = g_guard.exchange(active && pose.valid() ? (raised ? 2 : 1) : 0);
			const float damage = g_impact.exchange(0.f);
			const bool visible = g_field.age < .53f;
			g_field.mods=mods;
			g_field.advance(dt,raised,g_testPerfectParry);
			if (!paused) CombatShields::guard.recover(dt,key,mods.reserveRate);
			float remaining{};
			float impactLoad{1.f};
			bool returned=false,melee=false;
            std::optional<CombatShields::Guard::RayReturn> ray;
			const auto blocked = CombatShields::guard.consume(nullptr,&remaining,&returned,&melee,&impactLoad,&ray);
            if(ray) {
                const bool applied=active && !paused && key==ray->item && ReturnHitscan(player,*ray);
                if(CombatShields::traceGuard)
                    REX::INFO("[ShieldRedirect] hitscan=true dispatched={} damage={} reserve={}",applied,ray->damage,remaining);
            }
            Akimbo::PlateRequest(active,held,CombatShields::spent(blocked) || damage>0);
            auto* graphActor=RE::PlayerCharacter::GetSingleton();
            auto send=[&](const char* event){
                const bool sent=GraphEvent(graphActor,event);
                if(CombatShields::traceGuard)
                    REX::INFO("[ShieldGraph] event={} accepted={} raised={} active={}",event,sent,raised,active);
                return sent;
            };
            const bool stopped=g_shieldGraph.accepted && !(meleeGraph && held);
            g_shieldGraph.update(meleeGraph && held,CombatShields::spent(blocked),send,
                g_customShieldGraph && !g_combatStates,raised && previous!=2);
            if(CombatShields::traceGuard && raised && previous!=2)
                REX::INFO("[ShieldGraph] physical guard entered depth={} height={}",
                    (pose.origin-chest).dot(pose.front),pose.origin.z-chest.z);
			if (active && previous && CombatShields::spent(blocked)) {
				g_field.blockEffects(blocked,melee,impactLoad);
				g_field.charge=CombatShields::guard.chargeOf(key);
                if(CombatShields::traceGuard)
                    REX::INFO("[ShieldGuard] consumed mode={} melee={} redirect={} load={} charge={} reserve={} heat={} recharge={}",
                        int(blocked),melee,returned,impactLoad,g_field.charge,remaining,g_field.heat,g_field.recharge);
				if (returned) Notify(std::format("Redirect | {:.0f}/100 energy | {:.1f}/60 charge",remaining,g_field.charge));
				else Notify(std::format("{} | {:.1f}/60 charge", blocked == CombatShields::Mode::spentParry ?
					"Parry" : "Shield",g_field.charge));
			}
			if (active && previous && damage > 0) g_field.impact(1.f,damage);
			if (raised && release) Discharge(player,key);
            if(g_combatStates) {
                CombatShields::ShieldStates::Frame f{};
                // The CS770A selector listens directly to its own events.
                // Vanilla BlockStart can reject a drawn, physically raised plate.
                f.enabled=player && meleeGraph && pose.valid();
                if(f.enabled) {
                    const auto feet=player->GetPosition();
                    f.feet={feet.x,feet.y,feet.z};
                    f.height=chest.z-feet.z;
                    f.combat=player->IsInCombat();
                    f.held=held;
                    f.raised=raised;
                    f.charging=charge.moving;
                    f.parry=g_field.mode(true)==CombatShields::Mode::parry;
                    f.hot=g_field.lockout>0;
                    f.recovering=g_field.recharge>0;
                    if(previous && CombatShields::spent(blocked)) f.hitLoad=impactLoad;
                    const float age=std::chrono::duration<float>(now-g_lastSwing).count();
                    if(g_bashWeapon && g_bashItem==key && age<(g_strike==Strike::bash ? 31.f/60 : .55f))
                        f.strike=g_strike;
                }
                // BlockStop also resets the switch, even if our next state is unchanged.
                if(stopped && f.enabled) g_states={};
                g_states.update(f,dt,send);
            }
			if (active) {
				if (player && pose.valid()) {
					CombatShields::GuardFrame frame{pose,chest,
						g_field.defensiveMode(true),g_field.lockout<=0,g_field.braced};
					frame.item=key;
					frame.mods=mods;
					if (frame.mode==CombatShields::Mode::parry) {
						frame.parryLeft=g_field.parry;
						frame.aimed=SightPoint(player,frame.chest,frame.marker);
					}
					CombatShields::guard.publish(std::move(frame),now);
                    if(!paused) EI::Hook::PrepareShield();
				} else {
					CombatShields::guard.reset();
				}
			} else if (previous) {
				CombatShields::guard.reset();
			}
			if (!active) g_field.age = 1.f;
			if (visible || g_field.age < .53f) {
				const float waves[]{g_field.scale(0),g_field.scale(1),g_field.scale(2),g_field.membrane()};
				Akimbo::ShieldPulse(waves);
			}
		}

		constexpr std::uint32_t blockButtons[]{SFSE::InputMap::kMacro_MouseButtonOffset+1, SFSE::InputMap::kGamepadButtonOffset_LT};
        bool shieldOwnsBlock{};
        void RouteMeleeBlock(bool on)
        {
            if (on==shieldOwnsBlock) return;
            for (auto code : blockButtons)
                if (code!=g_cfg.attackKey) ARC::Input::Defer(code,on);
            shieldOwnsBlock=on;
            REX::INFO("[DualWield] melee block routed to {}",on ? "left shield" : "game");
        }

        // Opt-in visual fixture for one temporary QASmoke actor. The VM only
        // queues IDs. Resolve them on the game thread, never retain scene nodes.
        struct SecurityDemo {
            std::uint32_t id{};
            int mode{};
            Clock::time_point until{},last{},report{};
            CombatShields::Motion::Track track{};
            CombatShields::ShieldGraph graph{};
            bool tried{};
        } demo;
        bool SecurityCommand(std::monostate,std::int32_t ref,std::int32_t mode)
        {
            const auto id=static_cast<std::uint32_t>(ref);
            if((id>>24)!=0xff || mode<0 || mode>2) return false;
            SFCF::MainThread::Post([id,mode]{
                if(demo.id && demo.id!=id) return;
                demo.id=id;
                demo.mode=mode;
                demo.until=Clock::now()+std::chrono::seconds(25);
                demo.report={};
            });
            return true;
        }
        void TickSecurity(RE::PlayerCharacter* player)
        {
            auto* form=RE::TESForm::LookupByID(demo.id);
            auto* actor=form ? form->As<RE::Actor>() : nullptr;
            if(!actor || !player || actor==player || !player->parentCell ||
                player->parentCell->GetFormID()!=0x002BE3A9 || actor->parentCell!=player->parentCell ||
                actor->IsDeleted() || actor->IsDisabled() || actor->IsDead()) {demo={};return;}
            const auto now=Clock::now();
            auto send=[&](const char* event){
                const bool sent=GraphEvent(actor,event);
                REX::INFO("[ShieldSecurity] event={} accepted={}",event,sent);
                return sent;
            };
            if(!demo.mode || now>=demo.until) {
                demo.graph.update(false,false,send);
                demo={};
                return;
            }
            if(!demo.tried) {
                RE::TESObjectWEAP* shield{};
                actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& item){
                    auto* w=item.object ? item.object->As<RE::TESObjectWEAP>() : nullptr;
                    if(IsShield(w) && Native::LeftSlot(w)) shield=w;
                    return RE::BSContainer::ForEachResult::kContinue;
                });
                if(!shield)return;
                demo.tried=true;
                const bool ok=Native::Equip(actor,shield,true);
                REX::INFO("[ShieldSecurity] equip accepted={}",ok);
                demo.last=now;
                return;
            }
            const bool held=demo.mode==2;
            demo.graph.update(held,false,send);
            const float dt=std::clamp(std::chrono::duration<float>(now-demo.last).count(),0.f,.1f);
            demo.last=now;
            const auto key=CombatShields::Motion::Sight{}.place(demo.track.step(dt,held,false,false));
            const bool report=now>=demo.report;
            const bool upright=Akimbo::SecurityPose(actor,key,report);
            if(report){
                REX::INFO("[ShieldSecurity] mode={} upright={} settled={}",demo.mode,upright,
                    held ? demo.track.lift>=16.f/60 : demo.track.lift==0);
                demo.report=now+std::chrono::milliseconds(300);
            }
        }

        void Tick()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
            if(demo.id) TickSecurity(player);
			Hands hands;
			bool  ready;
			bool  weaponMode;
			{
				std::scoped_lock lock(g_lock);
				ready = Ready(player, hands) && !MenuOpen();
				weaponMode = g_weaponMode;
			}

			if (!g_rightHand && hands.main && !IsShield(hands.main)) {
				g_rightHand = hands.main->GetFormID();
			}
			Ensure(player, hands, weaponMode);
			UpdateReload(player, hands);
			UpdateAim(player, hands);
			{
				const bool pistols = FamilyOf(hands.main) == Family::kPistol && FamilyOf(hands.left) == Family::kPistol;
				auto*      ui = RE::UI::GetSingleton();
				const bool loading = !ui || ui->IsMenuOpen(RE::BSFixedString{ "LoadingMenu" }) || ui->IsMenuOpen(RE::BSFixedString{ "MainMenu" });
				const bool akimbo = pistols && g_leftReal && g_reload == Reload::kIdle && !loading;
				ARC::Arc7::occupiedLeft.store(hands.left != nullptr);
				ARC::Arc7::drawn.store(ARC::Arc7::visible.load() && !loading && WeaponDrawn(player) && g_reload == Reload::kIdle &&
				    !player->IsDead() && !MenuOpen());
				Akimbo::SetWanted(akimbo);
				Akimbo::SetHoldRight(pistols && g_mirrored);
				bool shownRight = false, shownLeft = false;
				if (akimbo) {
					Akimbo::GunsShown(shownRight, shownLeft);
				}
				const bool missing = shownRight && !shownLeft;
				const auto now = Clock::now();
				if (missing && !g_leftMissing) {
					g_leftMissingSince = now;
					g_redraws = 0;
				}
				g_leftMissing = missing;
				// The left model only attaches when the guns are drawn after both are
				// equipped (equipping while drawn leaves WeaponLeft empty, and a quick
				// holster + draw does not fix it). So: holster fully, re-equip left then
				// right, then draw. Weapon state = actor byte +0xFC & 7 (>= 3 drawn).
				const int wstate = *(reinterpret_cast<const std::uint8_t*>(player) + 0xFC) & 7;
				if (g_redrawStage == 1) {
					if (wstate == 0 || now >= g_redrawUntil) {
						SelfEquip(hands.left ? hands.left->GetFormID() : 0);
						SelfEquip(hands.main ? hands.main->GetFormID() : 0);
						(void)Native::Equip(player, hands.left, true);
						(void)Native::Equip(player, hands.main, false);
						g_redrawStage = 2;
						g_redrawUntil = now + std::chrono::milliseconds(400);
						REX::INFO("[DualWield] redraw: holstered (state {}), both pistols re-equipped.", wstate);
					}
				} else if (g_redrawStage == 2) {
					if (now >= g_redrawUntil) {
						g_redrawStage = 0;
						SetDrawn(player, true);
						REX::INFO("[DualWield] redraw: drawing again.");
					}
				} else if (missing && g_redraws < 2 && now - g_leftMissingSince > std::chrono::milliseconds(600) && now >= g_nextRedraw) {
					++g_redraws;
					g_nextRedraw = now + std::chrono::seconds(6);
					SetDrawn(player, false);
					g_redrawStage = 1;
					g_redrawUntil = now + std::chrono::seconds(3);
					REX::INFO("[DualWield] left pistol has no model while drawn: holster, re-equip, draw (state {}).", wstate);
				}
			}

			// Z is the slot key. With the left-hand weapon in the slot (or Alt held,
			// to switch it) the game does not see Z; with the power in the slot it does.
			const bool altHeld = ARC::Input::Held(g_cfg.leftKey);
			const bool holdSlotKey = g_cfg.enabled && (weaponMode || altHeld);
			if (holdSlotKey != g_deferred) {
				ARC::Input::Defer(g_cfg.key, holdSlotKey);
				g_deferred = holdSlotKey;
			}
			// The attack button belongs to the left-hand weapon only while it is ready.
			if (ready != g_attackHeld) {
				ARC::Input::Defer(g_cfg.attackKey, ready);
				g_attackHeld = ready;
				if (g_cfg.verbose) {
					REX::INFO("[DualWield] {} {}.", ARC::Input::Name(g_cfg.attackKey),
						ready ? "now swings the left-hand weapon" : std::format("back to the game ({})", g_whyNot));
				}
			}

			if (g_mirrored) {
				if (Clock::now() >= g_mirrorOffAt) {
					MirrorOff(player, "swing over");
				} else if (ARC::Input::Held(ARC::Input::kMouseLeft) || ARC::Input::Held(ARC::Input::kGamepadRT)) {
					MirrorOff(player, "right-hand attack");  // the right hand's own swing is never mirrored
				}
			}
			if (g_hitPending && g_bashWeapon) {
				SweepBash(player,hands,ready);
			} else if (g_hitPending && Clock::now() >= g_hitAt) {
				g_hitPending = false;
				Hit(player);
			}

			// Alt+Z switches the slot. Decided when Z goes down (Alt held then);
			// a press and release inside one frame is decided by Alt now.
			const bool slotHeld = ARC::Input::Held(g_cfg.key);
			bool discharge = slotHeld && !g_keyDown && !altHeld;
			bool switching = false;
			if (slotHeld && !g_keyDown) {
				g_keyDown = true;
				g_altPress = altHeld;
				if (!g_loggedUserEvent) {
					g_loggedUserEvent = true;
					const auto action = ARC::Input::UserEvent(g_cfg.key);
					REX::INFO("[DualWield] slot key {} is the game's '{}' action.", ARC::Input::Name(g_cfg.key),
						action.empty() ? "(none seen)" : action);
				}
			}
			if (!slotHeld) {
				const bool tapped = ARC::Input::ConsumeTap(g_cfg.key, 1.0e9f);
				discharge = tapped && !g_keyDown && !altHeld;
				if (g_keyDown ? g_altPress : (tapped && altHeld)) {
					switching = true;
					ToggleMode(player);
				}
				g_keyDown = g_altPress = false;
			}

			// The attack button swings on press. A press and release inside one
			// frame is caught by its completed tap.
			const bool attackHeld = ARC::Input::Held(g_cfg.attackKey);
			const bool shield = ready && IsShield(hands.offhand);
			const bool drawn = shield && g_leftReal && player && !player->IsDead() &&
				(*(reinterpret_cast<const std::uint8_t*>(player) + 0xFC) & 7) >= 3;
			const bool paused=!player || MenuOpen();
			const bool active=drawn && !switching && !paused && hands.left==hands.offhand;
            // Keep sights available with firearms. A missing plate must never swallow vanilla block.
            const bool plateReady=active && Akimbo::ShieldPose().valid();
            RouteMeleeBlock(plateReady && FamilyOf(hands.main)==Family::kMelee);
            const bool blocking=shieldOwnsBlock && (ARC::Input::Held(blockButtons[0]) || ARC::Input::Held(blockButtons[1]));
            static bool lastBlock{};
            if (lastBlock!=blocking) {
                lastBlock=blocking;
                REX::INFO("[DualWield] shield block={} left={} right={} plate={}", blocking, hands.left ? Name(hands.left) : "", hands.main ? Name(hands.main) : "", active && Akimbo::ShieldPose().valid());
            }
            using Moves=CombatShields::MoveInput;
            unsigned seen{};
            const bool shieldRoute=plateReady && !discharge && !hands.shieldKey.empty();
            auto& route=ARC::ChainMoves::route;
            const unsigned main=!paused && !switching && !discharge && !shield && hands.main && !player->IsDead() &&
                (*(reinterpret_cast<const std::uint8_t*>(player)+0xFC)&7)>=3 ? hands.main->GetFormID() : 0;
            const bool flexible=main && main==route.bound;
            static bool lastShield{};
            const unsigned pressed=ARC::Input::PollShieldMoves(shieldRoute || flexible,seen,flexible && !shieldRoute ? main : 0);
            const auto moves=route.poll(main,shieldRoute,lastShield==shieldRoute?pressed:0);
            lastShield=shieldRoute;
            if(seen && CombatShields::traceGuard)
                REX::INFO("[ShieldMove] observed={} routed={} active={} plate={} item={} discharge={}",
                    seen,moves,active,plateReady,!hands.shieldKey.empty(),discharge);
            const bool charging=ChargeKey(player,hands,active && !discharge,(moves & Moves::charge)!=0);
            Akimbo::PlateDrive(charge.moving);
            const bool sweep=(moves & Moves::sweep)!=0, rise=(moves & Moves::rise)!=0;
            if(sweep || rise) {
                const bool accepted=!charging && g_field.lockout<=0 && g_field.recharge<=0 &&
                    Swing(player,sweep ? Strike::sweep : Strike::rise);
                if(CombatShields::traceGuard)
                    REX::INFO("[ShieldMove] {} accepted={} charging={} lockout={} recharge={} pendingHit={}",
                        sweep ? "sweep" : "rise",accepted,charging,g_field.lockout,g_field.recharge,g_hitPending);
            }
            const bool guarding=(charging || blocking || (attackHeld && !altHeld)) && !g_hitPending;
            UpdateField(active,guarding,discharge,hands.shieldKey,paused,hands.shieldMods,
                shieldOwnsBlock && !discharge && !hands.shieldKey.empty());
            Akimbo::TickPlate(player);
            TickRush(player,hands,active && guarding && !discharge);
			if (shield) {
				const auto now = Clock::now();
				if (attackHeld && !g_attackDown) {
					g_press = now;
					g_attackSwung = false;
				}
				if ((charging || sweep || rise || discharge) && attackHeld || (shieldOwnsBlock &&
                    (g_cfg.attackKey==blockButtons[0] || g_cfg.attackKey==blockButtons[1]))) g_attackSwung = true;
				if (!attackHeld) {
					const bool tap = ARC::Input::ConsumeTap(g_cfg.attackKey, .18f);
					if (!switching && !g_attackSwung && (g_attackDown ? now-g_press < std::chrono::milliseconds(180) : tap))
                    {
                        const bool accepted=Swing(player);
                        if(CombatShields::traceGuard) REX::INFO("[ShieldMove] bash accepted={}",accepted);
                    }
				}
				g_attackDown = attackHeld;
				if (!attackHeld) g_attackSwung = false;
				return;
			}
			if (!ready) {
				(void)ARC::Input::ConsumeTap(g_cfg.attackKey, 0.0f);
				g_attackDown = g_attackSwung = false;
				return;
			}
			if (attackHeld && !g_attackDown) {
				g_attackDown = true;
				REX::INFO("[DualWield] {} pressed: off-hand swing.", ButtonName(g_cfg.attackKey));
				g_attackSwung = Swing(player);
			}
			if (!attackHeld) {
				// A press too short for any tick to see it held; the same tap can be reported
				// twice (two input receivers), which the swing cooldown absorbs.
				if (ARC::Input::ConsumeTap(g_cfg.attackKey, 1.0e9f) && !g_attackSwung && !g_attackDown && Swing(player)) {
					REX::INFO("[DualWield] {} tapped: off-hand swing.", ButtonName(g_cfg.attackKey));
				}
				g_attackDown = g_attackSwung = false;
			}
		}

		// ---- save sidecar -----------------------------------------------------

		void RegisterSave()
		{
			SFCF::SaveSidecar::Register("CS770A_Charge",
				[]() -> nlohmann::json { return CombatShields::guard.chargeSnapshot(); },
				[](const nlohmann::json* data) {
					CombatShields::Guard::Reserves saved;
					if (data && data->is_object())
						for (const auto& [key,value]:data->items())
							if (value.is_number()) saved.emplace(key,value.get<float>());
					CombatShields::guard.loadCharge(saved);
				});
			SFCF::SaveSidecar::Register("CS770A_Reserve",
				[]() -> nlohmann::json { return CombatShields::guard.snapshot(); },
				[](const nlohmann::json* data) {
					CombatShields::Guard::Reserves saved;
					if (data && data->is_object())
						for (const auto& [key,value]:data->items())
							if (value.is_number()) saved.emplace(key,value.get<float>());
					CombatShields::guard.restore(std::move(saved));
				});
			SFCF::SaveSidecar::Register(
				kSection,
				[]() -> nlohmann::json {
					std::scoped_lock lock(g_lock);
					if (g_offhandKey.empty() && g_weaponMode) {
						return nlohmann::json{};
					}
					return nlohmann::json{ { "offhand", g_offhandKey }, { "weaponMode", g_weaponMode } };
				},
				[](const nlohmann::json* a_data) {
					std::scoped_lock lock(g_lock);
					g_offhandKey.clear();
					g_weaponMode = true;
					if (a_data && a_data->is_object()) {
						g_offhandKey = a_data->value("offhand", std::string{});
						g_weaponMode = a_data->value("weaponMode", true);
					}
					g_hitPending = false;
					CombatShields::guard.reset();
					g_attackDown = g_attackSwung = false;
					g_bashWeapon = 0;
					g_bashItem.clear();
					g_field = {};
					g_shieldSlots = {};
                    g_rush = {};
					g_guard.store(0);
                    demo={};
                    g_shieldGraph={};
                    g_states={};
                    RouteMeleeBlock(false);
                    Akimbo::PlateRequest(false,false,false);
					g_impact.store(0);
					REX::INFO("[DualWield] load: off-hand {}.", g_offhandKey.empty() ? "none"s : g_offhandKey);
				});
		}

		// ---- natives ----------------------------------------------------------

		constexpr std::size_t kUiChunk = 1024;
		std::string           g_uiText;

		std::int32_t NativeUiRefresh(std::monostate)
		{
			auto            text = UiState();
			std::scoped_lock lock(g_lock);
			g_uiText = std::move(text);
			return static_cast<std::int32_t>((g_uiText.size() + kUiChunk - 1) / kUiChunk);
		}

		RE::BSFixedString NativeUiChunk(std::monostate, std::int32_t a_index)
		{
			std::scoped_lock lock(g_lock);
			const auto       at = static_cast<std::size_t>(a_index < 0 ? 0 : a_index) * kUiChunk;
			if (a_index < 0 || at >= g_uiText.size()) {
				return {};
			}
			// The index in front keeps the VM's case-blind string pool from
			// swapping a piece for an equal one in other case.
			return RE::BSFixedString{ std::format("{:03d}:{}", a_index, g_uiText.substr(at, kUiChunk)).c_str() };
		}

		// verbs: "set" <item key>, "clear"
		RE::BSFixedString NativeUiAction(std::monostate, RE::BSFixedString a_verb, RE::BSFixedString a_key)
		{
			// Script strings are pooled without regard to case: "clear" can arrive as "Clear".
			std::string verb = a_verb.c_str() ? a_verb.c_str() : "";
			std::ranges::transform(verb, verb.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			const std::string_view key = a_key.c_str() ? a_key.c_str() : "";
			std::string            result;
			if (verb == "set") {
				result = SetOffhand(key);
			} else if (verb == "clear") {
				result = SetOffhand("");
			} else if (verb == "runesave" || verb == "runeload" || verb == "runeclear") {
				result = ARC::WeaponRunes::Action(verb, key);
			} else {
				result = std::format("Unknown action '{}'.", verb);
			}
			std::scoped_lock lock(g_lock);
			g_result = result;
			++g_seq;
			return RE::BSFixedString{ result.c_str() };
		}

		RE::TESForm* NativeGetOffhand(std::monostate)
		{
			return Offhand();
		}

		bool NativeSetOffhand(std::monostate, RE::TESForm* a_weapon)
		{
			return SetOffhand(a_weapon ? KeyOf(a_weapon) : std::string{}).empty();
		}

		bool NativeSwingNow(std::monostate)
		{
			// Natives run on the VM thread; the swing runs on the main thread like
			// a key press. True = queued; the log says whether it swung.
			SFCF::MainThread::Post([] { (void)SwingNow(); });
			return true;
		}

		void NativeCancelSwing(std::monostate)
		{
			SFCF::MainThread::Post([] { g_hitPending = false; });
		}

		RE::BSFixedString NativeWhyNot(std::monostate)
		{
			std::scoped_lock lock(g_lock);
			return RE::BSFixedString{ g_whyNot.c_str() };
		}

		RE::BSFixedString NativeAkimboProbe(std::monostate)
		{
			const auto r = Akimbo::Report();
			REX::INFO("[DualWield] akimbo probe: {}", r);
			return RE::BSFixedString{ r.c_str() };
		}

		bool NativeAkimboTest(std::monostate, float a_seconds, std::int32_t a_mode)
		{
			return Akimbo::Test(a_seconds, a_mode);
		}

		RE::BSFixedString NativeLensCreate(std::monostate, float a_fov, bool a_target)
		{
			const auto r = Lens::Create(a_fov, a_target);
			return RE::BSFixedString{ r.c_str() };
		}

		bool NativeLensOn(std::monostate, bool a_on)
		{
			return Lens::SetOn(a_on);
		}

		RE::BSFixedString NativeLensOutput(std::monostate)
		{
			const auto r = Lens::MakeOutput();
			return RE::BSFixedString{ r.c_str() };
		}

		RE::BSFixedString NativeLensDump(std::monostate)
		{
			const auto r = Lens::Dump();
			return RE::BSFixedString{ r.c_str() };
		}

		bool NativeReloadNow(std::monostate)
		{
			g_reloadRequest.store(true);
			return true;
		}

		void NativeDump(std::monostate)
		{
			REX::INFO("[DualWield] state: {}", UiState());
		}
	}

	RE::TESObjectWEAP* Offhand()
	{
		std::scoped_lock lock(g_lock);
		return WeaponOfKey(g_offhandKey);
	}

	std::string SetOffhand(std::string_view a_key)
	{
		if (a_key.empty()) {
			std::scoped_lock lock(g_lock);
			g_offhandKey.clear();
			REX::INFO("[DualWield] off-hand cleared.");
			return {};
		}
		auto* weap = WeaponOfKey(a_key);
		if (!weap) {
			return std::format("'{}' is not a weapon.", a_key);
		}
		if (RequiresBothHands(weap)) return "The segmented whip requires both hands.";
		if (!(IsShield(weap) || HasAny(weap, g_cfg.offhandKeywords))) {
			return std::format("{} is not a one-handed melee weapon or a pistol.", Name(weap));
		}
		std::scoped_lock lock(g_lock);
		g_offhandKey = KeyOf(weap);
		REX::INFO("[DualWield] off-hand set to {} ({}).", Name(weap), g_offhandKey);
		return {};
	}

	bool SwingNow()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		Hands hands;
		{
			std::scoped_lock lock(g_lock);
			if (!Ready(player, hands)) {
				REX::INFO("[DualWield] no swing: {}", g_whyNot);
				return false;
			}
		}
		return Swing(player);
	}

	std::string UiState()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		Hands hands;
		bool  ready;
		{
			std::scoped_lock lock(g_lock);
			ready = Ready(player, hands);
		}

		nlohmann::json items = nlohmann::json::array();
		if (player) {
			player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				auto* weap = a_item.object ? a_item.object->As<RE::TESObjectWEAP>() : nullptr;
				if (!weap || !(IsShield(weap) || HasAny(weap, g_cfg.offhandKeywords))) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				std::uint32_t count = 0;
				for (const auto& stack : a_item.stacks) {
					count += stack.count;
				}
				items.push_back({ { "key", KeyOf(weap) },
					{ "name", Name(weap) },
					{ "count", count },
					{ "equipped", a_item.IsEquipped() },
					{ "damage", BaseDamage(weap) },
					{ "reach", ReachFactor(weap) } });
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}

		std::scoped_lock lock(g_lock);
		auto*            chosen = WeaponOfKey(g_offhandKey);
        auto runeRow = [](RE::TESObjectWEAP* weapon, bool duplicate) {
            const auto key = ARC::WeaponRunes::Key(weapon, duplicate);
            return nlohmann::json{{"key", key}, {"name", weapon ? Name(weapon) : std::string{}},
                {"caster", ARC::WeaponRunes::IsCaster(weapon)}, {"assigned", ARC::WeaponRunes::Has(key)}};
        };
        auto* leftWeapon = hands.left ? hands.left : chosen;
        nlohmann::json   state{
              { "runeRight", runeRow(hands.main, false) },
              { "runeLeft", runeRow(leftWeapon, leftWeapon && (leftWeapon == hands.main || ARC::WeaponRunes::Has(ARC::WeaponRunes::Key(leftWeapon, true)))) },
            { "available", true },
            { "enabled", g_cfg.enabled },
            { "ready", ready },
            { "whyNot", g_whyNot },
            { "key", ARC::Input::Name(g_cfg.key) },
            { "attackKey", ButtonName(g_cfg.attackKey) },
            { "weaponMode", g_weaponMode },
            { "leftInHand", g_leftReal },
            { "offhand", g_offhandKey },
            { "offhandName", chosen ? Name(chosen) : std::string{} },
            { "main", hands.main ? Name(hands.main) : std::string{} },
            { "items", std::move(items) },
            { "result", g_result },
            { "seq", g_seq },
		};
		return state.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
	}

	void RegisterPapyrus()
	{
		static bool registered = false;
		if (registered) {
			return;
		}
		auto* game = RE::GameVM::GetSingleton();
		auto* vm = game ? game->GetVM() : nullptr;
		if (!vm) {
			return;
		}
		registered = true;
        if(SFCF::Ini::FromPluginModule("MadScience.ini"sv).GetUInt("DualWield","bTestShieldSecurity",0))
            vm->BindNativeMethod("modbot_cs770a_security","Pose",&SecurityCommand,std::nullopt,false);
        g_customShieldGraph=SFCF::Ini::FromPluginModule("MadScience.ini"sv).GetUInt("DualWield","bCS770AGraphBranch",0)!=0;
        g_testPerfectParry=SFCF::Ini::FromPluginModule("MadScience.ini"sv).GetUInt("DualWield","bTestPerfectParry",0)!=0;
        if(g_testPerfectParry) REX::INFO("[CS770A] TEST perfect parry while guarding enabled");
        g_combatStates=g_customShieldGraph && SFCF::Ini::FromPluginModule("MadScience.ini"sv).GetUInt("DualWield","bCS770ACombatStates",0)!=0;
		vm->BindNativeMethod(kNatives, "UiRefresh", &NativeUiRefresh, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "UiChunk", &NativeUiChunk, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "UiAction", &NativeUiAction, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "GetOffhand", &NativeGetOffhand, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "SetOffhand", &NativeSetOffhand, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "SwingNow", &NativeSwingNow, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "CancelSwing", &NativeCancelSwing, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "WhyNot", &NativeWhyNot, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "Dump", &NativeDump, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "ReloadNow", &NativeReloadNow, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "AkimboProbe", &NativeAkimboProbe, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "AkimboTest", &NativeAkimboTest, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "LensCreate", &NativeLensCreate, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "LensOn", &NativeLensOn, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "LensDump", &NativeLensDump, std::nullopt, false);
		vm->BindNativeMethod(kNatives, "LensOutput", &NativeLensOutput, std::nullopt, false);
		RegisterNativeEquip(vm);
		REX::INFO("[DualWield] registered {} natives.", kNatives);
	}

	void OnDataLoaded()
	{
		if (auto* whip=SFCF::Forms::ByEditorID<RE::TESObjectWEAP>("Arc_Weap_MagitechWhip"))
			whipID=whip->GetFormID();
		LoadConfig();
		RegisterPapyrus();
		RegisterSave();
		ARC::WeaponRunes::RegisterSave();
		if (!g_cfg.enabled) {
			REX::INFO("[DualWield] disabled in DualWield.ini.");
			return;
		}
		if (SFCF::Forms::ByEditorID("MS_CombatShield")) {
			if (!ARC::WorldRay::Ready()) (void)ARC::WorldRay::Init();
			if (!EI::Hook::InstallShield()) REX::WARN("[DualWield] shield projectile redirect unavailable");
		}
		if (g_cfg.native && g_cfg.engineHits) {
			(void)Native::InstallHitHook();
			(void)Native::InstallFireHook();
			(void)Native::InstallReloadHook();
			(void)Native::CalibrateAimPool();
			// Diagnostic lens attaches to the view list and GPU output.
            // Ordinary weapon poses never need either hook.
            if(SFCF::Ini::FromPluginModule("MadScience.ini").GetBool("DualWield","bLensProbe",false))
                (void)Lens::Install();
        }
        if (g_cfg.native) {
            Akimbo::Configure(g_cfg.akimbo);
            (void)Akimbo::Install(g_cfg.engineHits);
		}
		ARC::Input::Install();  // a no-op when the Conduit already hooked it
		if (auto* source = RE::TESHitEvent::GetEventSource()) source->RegisterSink(&g_shieldSink);
		ARC::Input::Watch(g_cfg.key);
		ARC::Input::Watch(g_cfg.leftKey);
		ARC::Input::Watch(g_cfg.attackKey);
        ARC::Input::Watch(0x2A);
        ARC::Input::Watch(SFSE::InputMap::kGamepadButtonOffset_LEFT_THUMB);
        for(auto code : {chargeKey.code,sweepKey.code,riseKey.code,moveModifier})
            if(code) ARC::Input::Watch(code);
        ARC::Input::ConfigureShieldMoves(moveModifier,chargeKey.code,sweepKey.code,riseKey.code);
        if(CombatShields::traceGuard)
            REX::INFO("[ShieldMove] modifier={} charge(1)={} sweep(2)={} rise(4)={}",
                moveModifier,chargeKey.code,sweepKey.code,riseKey.code);
        ARC::Input::Watch(0x38);
        ARC::Input::Watch(0xB8);
        for (auto code : blockButtons) ARC::Input::Watch(code);
		ARC::Input::Watch(g_cfg.reloadKey);
		ARC::Input::Watch(ARC::Input::kMouseLeft);
		ARC::Input::Watch(ARC::Input::kGamepadRT);
		if (auto* source = RE::TESEquipEvent::GetEventSource()) {
			source->RegisterSink(&g_equipSink);
		} else {
			REX::WARN("[DualWield] equip event source missing: the left-hand key will not work (the F7 tab still does).");
		}
		SFCF::MainThread::PostPermanent([] { Tick(); }, "DualWield");
	}
}
