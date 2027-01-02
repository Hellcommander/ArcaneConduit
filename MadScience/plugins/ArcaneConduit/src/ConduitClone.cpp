#include "ConduitClone.h"
#include "WeaponRunes.h"
#include "WeaponKeywordProfiles.h"
#include "../../DualWield/src/DualWield.h"
#include "Conduit.h"
#include "ConduitRecipes.h"
#include "Arc7Mods.h"
#include "Brewing.h"
#include "ConduitRefit.h"
#include "ModAssembly.h"
#include "RE/B/BGSConstructibleObject.h"
#include "RE/B/BGSMod.h"
#include "RE/B/BGSSaveLoad.h"
#include <filesystem>
#include <atomic>
#include <fstream>
#include <utility>

#include "Config.h"
#include "Essence.h"
#include "Targeting.h"
#include "SpellForms.h"

#include "SaveSidecar.h"
#include "DynamicForms.h"
#include "Arc7Fuse.h"
#include "DynamicFormsEngine.h"
#include "Util/EditorIDIndex.h"
#include "Util/EngineTables.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorEquipManager.h"
#include "RE/B/BGSEquipSlot.h"
#include "RE/B/BGSEquipType.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSObjectInstance.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSKeywordForm.h"
#include "RE/B/BSContainer.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/E/ExtraDataList.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESFullName.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"

#include <Windows.h>

#include <chrono>
#include <cstdint>
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <vector>
#include <string>

#include "Arc7Dynamic.h"

namespace ARC::ConduitClone
{
	namespace
	{
		using json = nlohmann::json;

		// 1.16.244, see docs/WEAPON_CLONE.md.
		// 47441 (0x5E13F0): copies TESForm flags/type and every BaseFormComponent
		// (name, model, keywords, ...). Armour/potion Copy call it as (dst, src, 0, 1).
		// 61802 (0xAA3320): TESObjectWEAP instance data copy (dst, src): each stat
		// sub-block's own copy, deep.
		using CopyComponents_t = void (*)(RE::TESForm*, RE::TESForm*, char, std::uint8_t);
		using CopyStats_t = void* (*)(void*, void*);

		constexpr std::size_t kWeaponData = 0x248;  // BSTSmartPointer<TESObjectWEAPInstanceData>
		constexpr std::size_t kEmbeddedMod = 0x270;
		constexpr std::size_t kEmbeddedFlag = 0x278;
		constexpr std::size_t kBlockCount = 0x90;   // in the instance data
		constexpr std::size_t kBlocks = 0x98;

		constexpr const char* kOwner = "ConduitCraft";
		constexpr const char* kTestKey = "TestClone";
		constexpr const char* kBaseEditorID = "Arc_Weap_Conduit";

		CopyComponents_t g_copyComponents{ nullptr };
		CopyStats_t      g_copyStats{ nullptr };
		bool             g_test{ false };
		bool             g_testDone{ false };
		std::chrono::steady_clock::time_point g_inWorldSince{};
		bool             g_inWorld{ false };
		bool             g_equip{ true };  // [ConduitClone] bTestEquip
		bool             g_dump{ false };  // [ConduitClone] bTestDump
		bool             g_craft{ false };  // [ConduitClone] bTestCraft
		bool             g_pin{ true };
		bool             g_testAll{ false };  // [ConduitClone] bTestAll
		std::int64_t     g_testDelay{ 10 };  // [ConduitClone] iTestDelay seconds after the player is in a cell
		std::uint32_t    g_equipID{ 0 };
		std::chrono::steady_clock::time_point g_equipAt{};

		template <class T>
		[[nodiscard]] T& At(void* a_base, std::size_t a_off)
		{
			return *reinterpret_cast<T*>(static_cast<std::byte*>(a_base) + a_off);
		}

		[[nodiscard]] std::uint32_t IdOf(const RE::TESForm* a_form)
		{
			return a_form ? static_cast<std::uint32_t>(a_form->GetFormID()) : 0;
		}

		// Created base forms are reference counted (TESFormRefCount at +0x08,
		// low 22 bits). 2026-12-15: a clone given to the player was freed (its
		// vtable slot held a pool free-list link) while still in the inventory,
		// during the next give. The owner keeps one reference on every clone
		// it made or restored, so the engine never drops it to zero.
		std::set<std::uint32_t> g_pinned;

		std::mutex g_pinLock;

		void Pin(RE::TESForm* a_form)
		{
			std::scoped_lock lock(g_pinLock);
			if (a_form && g_pinned.insert(IdOf(a_form)).second) {
				const auto before = a_form->QRefCount();
				a_form->IncRefCount();
				REX::INFO("[ConduitClone] pinned {:08X} (refcount {} -> {}).", IdOf(a_form), before, a_form->QRefCount());
			}
		}

		// DynamicForms restores (and so copies into) a form up to three times
		// per load; 2026-12-15 re-copying the components onto a live, equipped
		// clone ended the game right after the load. Copy once per form per
		// session: the owner's apply rewrites everything crafted anyway.
		std::set<std::uint32_t> g_copied;
		std::mutex              g_copyLock;

		void CopyWeapon(RE::TESForm* a_to, RE::TESForm* a_from)
		{
			if (!a_to || !a_from || a_to == a_from) {
				return;
			}
			{
				std::scoped_lock lock(g_copyLock);
				if (!g_copied.insert(IdOf(a_to)).second && At<void*>(a_to, kWeaponData)) {
					return;
				}
			}
			g_copyComponents(a_to, a_from, 0, 1);
			void* dst = At<void*>(a_to, kWeaponData);
			void* src = At<void*>(a_from, kWeaponData);
			if (dst && src) {
				g_copyStats(dst, src);
			} else {
				REX::WARN("[ConduitClone] {:08X}: stats block missing (dst {}, src {}); stats not copied.",
					IdOf(a_to), dst != nullptr, src != nullptr);
			}
			At<void*>(a_to, kEmbeddedMod) = At<void*>(a_from, kEmbeddedMod);
			At<std::uint8_t>(a_to, kEmbeddedFlag) = At<std::uint8_t>(a_from, kEmbeddedFlag);
		}

		[[nodiscard]] std::string NameOf(RE::TESForm* a_form)
		{
			auto* weap = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr;
			if (!weap) {
				return {};
			}
			const char* s = static_cast<RE::TESFullName&>(*weap).fullName.c_str();
			return s ? s : "";
		}

		void SetName(RE::TESForm* a_form, const std::string& a_name)
		{
			if (auto* weap = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr; weap && !a_name.empty()) {
				static_cast<RE::TESFullName&>(*weap).fullName = std::string_view{ a_name };
			}
		}

		void LogCompare(RE::TESObjectWEAP* a_clone, RE::TESObjectWEAP* a_base)
		{
			void* cd = At<void*>(a_clone, kWeaponData);
			void* bd = At<void*>(a_base, kWeaponData);
			const auto blocks = [](void* d) { return d ? At<std::uint32_t>(d, kBlockCount) : 0u; };
			const auto u16a0 = [](void* d) { return d ? At<std::uint16_t>(d, 0xA0) : std::uint16_t{ 0 }; };
			REX::INFO("[ConduitClone] compare {:08X} (clone) vs {:08X} (base): name '{}' / '{}', stats block {} / {} (blocks {} / {}, a0 {:#x} / {:#x}), "
					  "equip slot {} / {}, embedded mod {} / {}, kw EM {} / {}, attach parents raw {:#x} {:#x} / {:#x} {:#x}.",
				IdOf(a_clone), IdOf(a_base), NameOf(a_clone), NameOf(a_base),
				cd, bd, blocks(cd), blocks(bd), u16a0(cd), u16a0(bd),
				IdOf(static_cast<RE::BGSEquipType*>(a_clone)->equipSlot), IdOf(static_cast<RE::BGSEquipType*>(a_base)->equipSlot),
				At<void*>(a_clone, kEmbeddedMod), At<void*>(a_base, kEmbeddedMod),
				a_clone->HasKeywordString("WeaponTypeEM"), a_base->HasKeywordString("WeaponTypeEM"),
				At<std::uint64_t>(a_clone, 0x258), At<std::uint64_t>(a_clone, 0x260),
				At<std::uint64_t>(a_base, 0x258), At<std::uint64_t>(a_base, 0x260));
			// Sub-block pointers must all differ (a deep copy), and each pair must
			// be of the same class.
			if (cd && bd && blocks(cd) == blocks(bd)) {
				auto** cb = At<void**>(cd, kBlocks);
				auto** bb = At<void**>(bd, kBlocks);
				std::uint32_t shared = 0, sameClass = 0;
				for (std::uint32_t i = 0; i < blocks(cd); ++i) {
					shared += cb[i] == bb[i];
					sameClass += *reinterpret_cast<void**>(cb[i]) == *reinterpret_cast<void**>(bb[i]);
				}
				REX::INFO("[ConduitClone] stat blocks: {} total, {} shared with the base, {} of the same class.",
					blocks(cd), shared, sameClass);
			}
		}

		[[nodiscard]] RE::TBO_InstanceData* Carried(RE::Actor* a_actor, RE::TESBoundObject* a_obj, bool& a_found)
		{
			a_found = false;
			RE::TBO_InstanceData* data = nullptr;
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (a_item.object == a_obj) {
					a_found = true;
					data = a_item.instanceData.get();
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return data;
		}

		// MSVC RTTI class name of a polymorphic object (vtable[-1] = complete
		// object locator, +0xC = type descriptor RVA, name at +0x10).
		[[nodiscard]] std::string ClassOf(const void* a_obj)
		{
			const auto image = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
			auto* const* vtbl = *static_cast<void* const* const*>(a_obj);
			const auto* col = static_cast<const std::uint8_t*>(vtbl[-1]);
			const auto  td = *reinterpret_cast<const std::uint32_t*>(col + 0xC);
			return reinterpret_cast<const char*>(image + td + 0x10);
		}

		// [ConduitClone] bTestDump: every stat sub-block of a_weap as class name,
		// vtable RVA and 0x100 raw bytes (block sizes unknown; heap reads past a
		// small block are harmless here). Offline: match against the record's
		// WDMG/WFIR/... values to map the fields.
		void DumpBlocks(RE::TESObjectWEAP* a_weap)
		{
			void* d = At<void*>(a_weap, kWeaponData);
			if (!d) {
				return;
			}
			const auto image = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
			const auto hex = [](const void* a_p, std::size_t a_n) {
				std::string s;
				s.reserve(a_n * 2);
				const auto* b = static_cast<const std::uint8_t*>(a_p);
				for (std::size_t i = 0; i < a_n; ++i) {
					s += std::format("{:02x}", b[i]);
				}
				return s;
			};
			REX::INFO("[ConduitClone] DUMP {:08X} data {} {}", IdOf(a_weap), ClassOf(d), hex(d, 0xB0));
			const auto n = At<std::uint32_t>(d, kBlockCount);
			auto**     blocks = At<void**>(d, kBlocks);
			for (std::uint32_t i = 0; i < n; ++i) {
				void* b = blocks[i];
				const auto vt = *static_cast<std::uintptr_t*>(b) - image;
				REX::INFO("[ConduitClone] DUMP {:08X} block {} {} vt {:#x} {}", IdOf(a_weap), i, ClassOf(b), vt, hex(b, 0x100));
			}
		}

		// Crafted stats: payload "stats" {name: value}. Offsets measured
		// 2026-12-15 (docs/WEAPON_CLONE.md, stat block map). Blocks are found by
		// RTTI class, not by list index.
		struct StatField
		{
			const char* name;
			const char* block;  // RTTI name
			std::size_t off;
			bool        isInt;
		};
		constexpr StatField kStats[]{
			{ "damage", ".?AVDamage@BGSWeaponData@@", 0x10, false },
			{ "range_min", ".?AVDamage@BGSWeaponData@@", 0x14, false },
			{ "range_max", ".?AVDamage@BGSWeaponData@@", 0x18, false },
			{ "crit_damage_mult", ".?AVDamage@BGSWeaponData@@", 0x38, false },
			{ "shots_per_second", ".?AVFiring@BGSWeaponData@@", 0x34, false },
			{ "attack_delay", ".?AVFiring@BGSWeaponData@@", 0x28, false },
			{ "reload_seconds", ".?AVReload@BGSWeaponData@@", 0x10, false },
			{ "weight", ".?AVGeneral@BGSWeaponData@@", 0x3C, false },
			{ "value", ".?AVGeneral@BGSWeaponData@@", 0x40, true },
			{ "ammo_capacity", ".?AVAmmunition@BGSWeaponData@@", 0x30, true },
		};

		[[nodiscard]] void* BlockOf(void* a_data, const char* a_class)
		{
			if (!a_data) {
				return nullptr;
			}
			const auto n = At<std::uint32_t>(a_data, kBlockCount);
			auto**     blocks = At<void**>(a_data, kBlocks);
			for (std::uint32_t i = 0; i < n; ++i) {
				if (blocks[i] && ClassOf(blocks[i]) == a_class) {
					return blocks[i];
				}
			}
			return nullptr;
		}

		// Writes a_stats into a weapon's (or an instance's) stats block. Plain
		// stores, no engine allocation: safe in the early restore too.
		std::size_t WriteStats(void* a_data, const json& a_stats)
		{
			std::size_t n = 0;
			if (!a_stats.is_object()) {
				return n;
			}
			for (const auto& f : kStats) {
				const auto it = a_stats.find(f.name);
				if (it == a_stats.end() || !it->is_number()) {
					continue;
				}
				if (void* b = BlockOf(a_data, f.block)) {
					if (f.isInt) {
						At<std::uint32_t>(b, f.off) = it->get<std::uint32_t>();
					} else {
						At<float>(b, f.off) = it->get<float>();
					}
					// 2026-12-15: an inventory instance recomputes shots/s as
					// 1 / attack_delay (+0x28), so a fire rate goes there too.
					if (std::string_view{ f.name } == "shots_per_second" && it->get<float>() > 0.0f &&
						a_stats.find("attack_delay") == a_stats.end()) {
						At<float>(b, 0x28) = 1.0f / it->get<float>();
					}
					++n;
				}
			}
			return n;
		}

		[[nodiscard]] std::string ReadStats(void* a_data)
		{
			std::string s;
			for (const auto& f : kStats) {
				void* b = BlockOf(a_data, f.block);
				if (!b) {
					s += std::format("{}{} ?", s.empty() ? "" : ", ", f.name);
				} else if (f.isInt) {
					s += std::format("{}{} {}", s.empty() ? "" : ", ", f.name, At<std::uint32_t>(b, f.off));
				} else {
					s += std::format("{}{} {:.2f}", s.empty() ? "" : ", ", f.name, At<float>(b, f.off));
				}
			}
			return s;
		}

		// ---- authored weapon animation and role -------------------
		[[nodiscard]] std::string_view EdidOf(const RE::TESForm* a_form)
		{
			return a_form ? SFCF::EditorIDIndex::EditorIDOf(IdOf(a_form)) : std::string_view{};
		}

		[[nodiscard]] std::vector<RE::BGSKeyword*> AnimKeywords(RE::TESObjectWEAP* a_weap)
		{
			std::vector<RE::BGSKeyword*> out;
			static_cast<RE::BGSKeywordForm*>(a_weap)->ForEachKeyword([&](RE::BGSKeyword* a_kw) {
				if (a_kw && EdidOf(a_kw).starts_with("Anim")) {
					out.push_back(a_kw);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return out;
		}

		[[nodiscard]] std::string GripOf(RE::TESObjectWEAP* a_weap)
		{
			for (auto* kw : AnimKeywords(a_weap)) {
				if (const auto e = EdidOf(kw); e.starts_with("AnimGrip")) {
					return std::string{ e };
				}
			}
			return "none";
		}

		using WeaponRole = WeaponKeywordProfiles::Role;
		constexpr auto kKeywordOwner = "ArcaneConduit.WeaponKeywords";
		constexpr auto& kCraftRoles = WeaponKeywordProfiles::craftRoles;
		static_assert(kCraftRoles.size() == static_cast<std::size_t>(WeaponForm::Sling) + 1);

		std::atomic_bool g_checkWeaponKeywords{true};

		bool InitializeKeyword(RE::TESForm* form, const json& data)
		{
			// No engine EditorID registration. The form is already indexed by
			// DynamicForms and can be used directly as a keyword pointer.
			return form && form->As<RE::BGSKeyword>() &&
				WeaponKeywordProfiles::KeywordRole(data) != WeaponRole::Count;
		}

		[[nodiscard]] RE::BGSKeyword* ResolveRoleKeyword(WeaponRole role)
		{
			if (role == WeaponRole::Count) return nullptr;
			const auto& profile = WeaponKeywordProfiles::Of(role);
			for (const char* id : { profile.gameKeyword, profile.existingModKeyword }) {
				if (*id) {
					if (auto* keyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(id)) return keyword;
				}
			}
			auto* form = SFCF::DynamicForms::Find(kKeywordOwner, profile.identity);
			if (!form) {
				const json data{ { "role", std::string(profile.identity) } };
				form = SFCF::DynamicForms::CreateNew(kKeywordOwner, RE::FormType::kKYWD, data, profile.identity);
				if (!InitializeKeyword(form, data)) {
					REX::WARN("[ConduitClone] dynamic KYWD unavailable for {}.", profile.identity);
					return nullptr;
				}
				REX::INFO("[ConduitClone] dynamic KYWD {} {:08X} owner/key only.", profile.identity, IdOf(form));
			}
			return form->As<RE::BGSKeyword>();
		}

		// Keep authored animation keywords on the other forms. The SMG uses the
		// stock compact grip and no longer selects the Conduit's heavy archetype.
		[[nodiscard]] bool ApplyFormKeywords(RE::TESObjectWEAP* weapon, RE::TESObjectWEAP* base, WeaponRole role)
        {
            if (role == WeaponRole::Count || !weapon || !base) return false;
			auto* identity = ResolveRoleKeyword(role);
			if (role != WeaponRole::SMG) return true;
			if (!identity) return false;
			auto& keywords = static_cast<RE::BGSKeywordForm*>(weapon)->keywords;
			if (keywords.data() == static_cast<RE::BGSKeywordForm*>(base)->keywords.data()) return false;
			const std::array replacements{
				std::pair{ "AnimArcConduit", identity },
				std::pair{ "AnimGripHeavy", SFCF::Forms::ByEditorID<RE::BGSKeyword>("AnimGripCompact") },
				std::pair{ "WeaponTypeHeavyGun", SFCF::Forms::ByEditorID<RE::BGSKeyword>("WeaponTypeRifle") },
				std::pair{ "WeaponTypeDisplay_Heavy", SFCF::Forms::ByEditorID<RE::BGSKeyword>("WeaponTypeDisplay_Rifle") },
			};
			std::array<RE::BGSKeyword**, replacements.size()> slots{};
			for (std::size_t i = 0; i < replacements.size(); ++i) {
				const auto& [original, target] = replacements[i];
				if (!target) return false;
				for (auto& keyword : keywords) {
					if (keyword == target || EdidOf(keyword) == original) {
						slots[i] = &keyword;
						break;
					}
				}
				if (!slots[i]) {
					REX::WARN("[ConduitClone] {:08X} missing keyword slot {}.", IdOf(weapon), original);
					return false;
				}
			}
			for (std::size_t i = 0; i < replacements.size(); ++i) *slots[i] = replacements[i].second;
			REX::INFO("[ConduitClone] {:08X} role {} keyword {:08X} grip {}.", IdOf(weapon),
				WeaponKeywordProfiles::Of(role).identity, IdOf(identity), GripOf(weapon));
			return true;
		}

		[[nodiscard]] const StatField* FieldOf(std::string_view a_name)
		{
			for (const auto& f : kStats) {
				if (a_name == f.name) {
					return &f;
				}
			}
			return nullptr;
		}

		[[nodiscard]] double ReadField(void* a_data, const StatField& a_f)
		{
			void* b = BlockOf(a_data, a_f.block);
			if (!b) {
				return 0.0;
			}
			return a_f.isInt ? static_cast<double>(At<std::uint32_t>(b, a_f.off)) : static_cast<double>(At<float>(b, a_f.off));
		}

		// The test's crafted values: clearly different from the Conduit's
		// (damage 32, 1.43 shots/s, reload 3.67 s, value 12870).
		[[nodiscard]] json TestStats()
		{
			return json{ { "damage", 64.0 }, { "shots_per_second", 2.86 }, { "reload_seconds", 1.5 }, { "value", 20000 } };
		}

		void GiveImpl(RE::Actor* a_actor, RE::TESBoundObject* a_obj)
		{
			a_actor->AddObjectToContainer(a_obj, RE::BSTSmartPointer<RE::ExtraDataList>{}, 1, nullptr, RE::ITEM_TRANSFER_REASON::kNone);
		}

		void CarriedImpl(RE::Actor* a_actor, RE::TESBoundObject* a_obj, bool* a_found, RE::TBO_InstanceData** a_data)
		{
			*a_data = Carried(a_actor, a_obj, *a_found);
		}

		std::uintptr_t g_faultAddr{ 0 };
		std::uintptr_t g_faultData{ 0 };

		std::uintptr_t g_faultStack[16]{};
		std::uint32_t  g_faultStackN{ 0 };
		std::uintptr_t g_faultRegs[4]{};  // rcx rdx rax rbx at the fault

		int Capture(EXCEPTION_POINTERS* a_ep)
		{
			g_faultAddr = reinterpret_cast<std::uintptr_t>(a_ep->ExceptionRecord->ExceptionAddress);
			g_faultData = a_ep->ExceptionRecord->NumberParameters > 1 ? a_ep->ExceptionRecord->ExceptionInformation[1] : 0;
			const auto* ctx = a_ep->ContextRecord;
			g_faultRegs[0] = ctx->Rcx;
			g_faultRegs[1] = ctx->Rdx;
			g_faultRegs[2] = ctx->Rax;
			g_faultRegs[3] = ctx->Rbx;
			// Return addresses into the exe among the top 512 stack qwords.
			const auto image = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
			const auto* rsp = reinterpret_cast<const std::uintptr_t*>(ctx->Rsp);
			g_faultStackN = 0;
			for (int i = 0; i < 512 && g_faultStackN < 16; ++i) {
				const auto v = rsp[i];
				if (v > image + 0x1000 && v < image + 0x3A40000) {
					g_faultStack[g_faultStackN++] = v - image;
				}
			}
			return EXCEPTION_EXECUTE_HANDLER;
		}

		std::uint32_t GuardedGive(RE::Actor* a_actor, RE::TESBoundObject* a_obj)
		{
			__try {
				GiveImpl(a_actor, a_obj);
				return 0;
			} __except (Capture(GetExceptionInformation())) {
				return GetExceptionCode();
			}
		}

		std::uint32_t GuardedCarried(RE::Actor* a_actor, RE::TESBoundObject* a_obj, bool* a_found, RE::TBO_InstanceData** a_data)
		{
			__try {
				CarriedImpl(a_actor, a_obj, a_found, a_data);
				return 0;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return GetExceptionCode();
			}
		}

		void RunTest()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* base = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(kBaseEditorID);
			if (!player || !base) {
				REX::WARN("[ConduitClone] TEST: {} missing.", player ? kBaseEditorID : "player");
				return;
			}
			auto* form = SFCF::DynamicForms::Find(kOwner, kTestKey);
			const bool restored = form != nullptr;
			if (!form) {
				const std::string name = std::format("{} (clone)", NameOf(base));
				json payload{ { "name", name } };
				if (g_craft) {
					payload["stats"] = TestStats();
				}
				form = SFCF::DynamicForms::Create(kOwner, base, payload, kTestKey);
				if (!form) {
					REX::WARN("[ConduitClone] TEST: Create refused (DynamicForms available {}, WEAP supported {}).",
						SFCF::DynamicForms::Available(), SFCF::DynamicForms::Engine::IsSupported(RE::FormType::kWEAP));
					return;
				}
				SetName(form, name);
				if (g_craft) {
					// Before the give: inventory instances copy the base block then.
					const auto n = WriteStats(At<void*>(form, kWeaponData), payload["stats"]);
					REX::INFO("[ConduitClone] TEST: crafted stats written ({} field(s)).", n);
				}
			}
			auto* clone = form->As<RE::TESObjectWEAP>();
			if (!clone) {
				REX::WARN("[ConduitClone] TEST: {:08X} is not a weapon.", IdOf(form));
				return;
			}
			if (g_pin) {
				Pin(clone);
			}
			REX::INFO("[ConduitClone] TEST: clone {:08X} of {:08X} {}.", IdOf(clone), IdOf(base),
				restored ? "restored from the save" : "created");
			LogCompare(clone, base);
			if (g_dump) {
				DumpBlocks(base);
			}
			REX::INFO("[ConduitClone] TEST: base stats: {}.", ReadStats(At<void*>(base, kWeaponData)));
			REX::INFO("[ConduitClone] TEST: clone stats: {}.", ReadStats(At<void*>(clone, kWeaponData)));

			bool found = false;
			auto* data = Carried(player, clone, found);
			REX::INFO("[ConduitClone] TEST: player carries the clone before give: {}.", found ? "yes" : "no");
			if (!found) {
				player->AddObjectToContainer(clone, RE::BSTSmartPointer<RE::ExtraDataList>{}, 1, nullptr,
					RE::ITEM_TRANSFER_REASON::kNone);
				data = Carried(player, clone, found);
				REX::INFO("[ConduitClone] TEST: given; carried now: {}, instance data {}, refcount {}.", found ? "yes" : "no",
					static_cast<void*>(data), clone->QRefCount());
			}
			if (data) {
				REX::INFO("[ConduitClone] TEST: inventory instance ({}) stats: {}.", ClassOf(data), ReadStats(data));
			} else {
				REX::INFO("[ConduitClone] TEST: inventory entry has no instance data (uses the clone's own).");
			}
			if (found && g_equip) {
				g_equipID = IdOf(clone);
				g_equipAt = std::chrono::steady_clock::now() + std::chrono::seconds(20);  // after the bot's save
			}

		}

		// The first run (2026-12-15 05:51) ended the game silently inside an
		// immediate EquipObject, with no crash log: guarded, delayed and
		// switchable (bTestEquip) so the rest of the test still runs.
		using EquipObject_t = bool (*)(RE::ActorEquipManager*, RE::Actor*, const RE::BGSObjectInstance*,
			const RE::BGSEquipSlot*, bool, bool, bool, bool, bool);

		std::uint32_t GuardedEquip(EquipObject_t a_fn, RE::ActorEquipManager* a_mgr, RE::Actor* a_actor,
			const RE::BGSObjectInstance* a_obj, const RE::BGSEquipSlot* a_slot, bool* a_ok)
		{
			__try {
				*a_ok = a_fn(a_mgr, a_actor, a_obj, a_slot, false, true, false, true, false);
				return 0;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return GetExceptionCode();
			}
		}

		void EquipNow()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* clone = RE::TESForm::LookupByID(g_equipID);
			auto* weap = clone ? clone->As<RE::TESObjectWEAP>() : nullptr;
			auto* mgr = RE::ActorEquipManager::GetSingleton();
			if (!player || !weap || !mgr) {
				REX::WARN("[ConduitClone] TEST: equip skipped (player {}, weapon {}, manager {}).", player != nullptr, weap != nullptr, mgr != nullptr);
				return;
			}
			bool found = false;
			auto* data = Carried(player, weap, found);
			auto* slot = static_cast<RE::BGSEquipType*>(weap)->equipSlot;
			RE::BGSObjectInstance instance{ weap, data };
			REX::INFO("[ConduitClone] TEST: equipping {:08X} (carried {}, instance data {}, slot {:08X}).",
				g_equipID, found, static_cast<void*>(data), IdOf(slot));
			bool ok = false;
			const auto fn = reinterpret_cast<EquipObject_t>(REL::ID(101949).address());
			if (const auto code = GuardedEquip(fn, mgr, player, &instance, slot, &ok); code != 0) {
				REX::WARN("[ConduitClone] TEST: equip threw exception {:#010x}.", code);
				return;
			}
			REX::INFO("[ConduitClone] TEST: equip {:08X} in slot {:08X}: {}.", g_equipID, IdOf(slot), ok ? "accepted" : "refused");
		}

		// [ConduitClone] bTestAll: one crafted copy of every craftable base.
		void RunAllTest()
		{
			const auto bases = CraftableBases();
			std::size_t ok = 0;
			for (const auto& edid : bases) {
				CraftSpec spec;
				spec.base = edid;
				spec.key = "All_" + edid;
				spec.name = std::string{ NameOf(SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(edid)) } + " (crafted)";
				auto* w = Craft(spec);
				auto* base = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(edid);
				if (!w || !base) {
					REX::WARN("[ConduitClone] ALL: {} -> not crafted.", edid);
					continue;
				}
				void* cd = At<void*>(w, kWeaponData);
				void* bd = At<void*>(base, kWeaponData);
				const auto n = cd ? At<std::uint32_t>(cd, kBlockCount) : 0u;
				std::uint32_t shared = 0;
				if (cd && bd && n == At<std::uint32_t>(bd, kBlockCount)) {
					for (std::uint32_t i = 0; i < n; ++i) {
						shared += At<void**>(cd, kBlocks)[i] == At<void**>(bd, kBlocks)[i];
					}
				}
				const bool good = cd && n > 0 && shared == 0 && NameOf(w) == spec.name;
				ok += good;
				REX::INFO("[ConduitClone] ALL: {} -> {:08X} '{}' grip {} type {} blocks {} shared {} refs {}: {}.", edid, IdOf(w), NameOf(w), GripOf(w),
					BlockOf(cd, ".?AVGeneral@BGSWeaponData@@") ? At<std::uint32_t>(BlockOf(cd, ".?AVGeneral@BGSWeaponData@@"), 0x38) : 99u, n, shared,
					w->QRefCount(), good ? "ok" : "BAD");
			}
			REX::INFO("[ConduitClone] ALL: {}/{} crafted ok.", ok, bases.size());
		}

		// SFSE runs permanent tasks on several threads (memory: 5-9 calls per
		// frame, up to 16 threads). 2026-12-15 the test ran twice at once and
		// two threads gave the same clone together: one thread at a time.
		std::mutex g_tickLock;

		void Tick()
		{
			std::unique_lock lock(g_tickLock, std::try_to_lock);
			if (!lock.owns_lock()) {
				return;
			}
			if (g_equipID != 0 && std::chrono::steady_clock::now() >= g_equipAt) {
				EquipNow();
				g_equipID = 0;
				return;
			}
			if (!g_test || g_testDone) {
				return;
			}
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || !player->parentCell) {
				g_inWorld = false;
				return;
			}
			const auto now = std::chrono::steady_clock::now();
			if (!g_inWorld) {
				g_inWorld = true;
				g_inWorldSince = now;
				return;
			}
			if (now - g_inWorldSince < std::chrono::seconds(g_testDelay)) {
				return;
			}
			g_testDone = true;
			if (g_testAll) {
				RunAllTest();
			}
			RunTest();
		}
	}

	std::vector<std::string> CraftableBases()
	{
		std::vector<std::string> out;
		(void)SFCF::EngineTables::ForEachForm([&](RE::TESForm& a_form) {
			if (a_form.GetFormType() == RE::FormType::kWEAP && (IdOf(&a_form) >> 24) != 0xFF) {
				if (const auto e = EdidOf(&a_form); e.starts_with("Arc_Weap_")) {
					out.emplace_back(e);
				}
			}
		});
		std::ranges::sort(out);
		return out;
	}

	std::uint32_t RankOf(const RE::TESObjectWEAP* a_weapon)
	{
		if (!a_weapon || (IdOf(a_weapon) >> 24) != 0xFF) {
			return 0;
		}
		const auto payload = SFCF::DynamicForms::Data(a_weapon);
		const auto rank = payload.find("conduitCraftRank");
		if (rank == payload.end() || !rank->is_number_unsigned()) {
			return 0;
		}
		return static_cast<std::uint32_t>(std::min<std::uint64_t>(
			rank->get<std::uint64_t>(), (std::numeric_limits<std::uint32_t>::max)()));
	}

	WeaponForm EquippedForm(RE::Actor* a_actor)
	{
		return HandForm(a_actor, WeaponRunes::IsLeft());
	}

	static std::atomic<std::uint64_t> handFuses[2]{};

    static unsigned InstalledFuse(const std::vector<RE::TESForm*>& mods) {
        for(auto* mod:mods) if(auto ms=Arc7::PartMs(EdidOf(mod)))return ms;
        return 0;
    }

    void RefreshFuses(RE::Actor* actor) {
        std::uint64_t hands[2]{};
        if(actor) actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& item){
            auto* gun=item.object && item.IsEquipped()?item.object->As<RE::TESObjectWEAP>():nullptr;
            if(gun && gun->HasKeywordString("ma_ARC7")){
                bool left=DW::Native::HandOf(item.flags.underlying())==1;
                for(const auto& stack:item.stacks){
                    std::vector<RE::TESForm*> mods;
                    if(stack.count && SFCF::ModAssembly::ReadAttachments(stack.extra.get(),mods)){
                        if(auto ms=InstalledFuse(mods)){
                            hands[left]=(std::uint64_t(IdOf(gun))<<32)|ms;
                            break;
                        }
                    }
                }
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        for(unsigned i=0;i<2;++i)handFuses[i].store(hands[i]);
    }

    unsigned ShotFuse(RE::TESForm* gun,bool left){
        const auto fitted=handFuses[left].load();
        if(fitted && (!gun || (fitted>>32)==IdOf(gun)))return unsigned(fitted);
        return Brewing::FuseMs(gun);
    }

    WeaponForm HandForm(RE::Actor* a_actor, bool left)
	{
		auto form = WeaponForm::Standard;
		if (!a_actor) return form;
		a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
			if ((DW::Native::HandOf(item.flags.underlying()) == 1) != left)
				return RE::BSContainer::ForEachResult::kContinue;
			auto* weapon = item.object && item.IsEquipped() ? item.object->As<RE::TESObjectWEAP>() : nullptr;
			if(weapon && weapon->HasKeywordString("ma_ARC7")){
                form=WeaponForm::Sling;
                return RE::BSContainer::ForEachResult::kStop;
            }
            if (!weapon) return RE::BSContainer::ForEachResult::kContinue;
            // The registered recipe survives instance keyword changes and refits.
            // Never classify an unrelated dynamic weapon from its ID prefix.
            const auto data = SFCF::DynamicForms::Data(weapon);
            if (!data.contains("conduitWeaponForm") || !data.contains("base") ||
                WeaponKeywordProfiles::RestoreBase(data).empty())
                return RE::BSContainer::ForEachResult::kContinue;
            const auto role = WeaponKeywordProfiles::ForPayload(data, {});
            const auto it = std::find(kCraftRoles.begin(), kCraftRoles.end(), role);
            if (it == kCraftRoles.end()) return RE::BSContainer::ForEachResult::kContinue;
            form = static_cast<WeaponForm>(it - kCraftRoles.begin());
            return RE::BSContainer::ForEachResult::kStop;
		});
		return form;
	}

	RE::BGSKeyword* KeywordFor(RE::TESObjectWEAP* weapon)
	{
		if (!weapon) return nullptr;
		auto role = WeaponKeywordProfiles::ForItem(EdidOf(weapon));
		if ((IdOf(weapon) >> 24) == 0xFF) {
			const auto data = SFCF::DynamicForms::Data(weapon);
			role = WeaponKeywordProfiles::ForPayload(data, EdidOf(weapon));
		}
		return ResolveRoleKeyword(role);
	}

	float CapacityOf(const RE::TESObjectWEAP* a_weapon)
	{
		if (!a_weapon || (IdOf(a_weapon) >> 24) != 0xFF) {
			return 0.0f;
		}
		const auto payload = SFCF::DynamicForms::Data(a_weapon);
		const auto value = payload.find("conduitCustomCapacity");
		if (value == payload.end() || !value->is_number()) {
			return 0.0f;
		}
		const float capacity = value->get<float>();
		return std::isfinite(capacity) && capacity > 0.0f ? capacity : 0.0f;
	}

	namespace
	{
		std::mutex g_recipeLock;
		json g_recipes = json::array();

		std::uint64_t g_recipePlayer{};
		bool g_writable = true;

		// WEAP components are copied once per engine object. Reset only
		// the fields a build can override, including the derived firing delay.
		bool ResetCustom(RE::TESObjectWEAP* weapon, RE::TESObjectWEAP* base, bool early, std::string_view baseID, WeaponRole role)
		{
			if (!weapon || !base || weapon == base || (IdOf(base) >> 24) == 0xFF ||
                !WeaponKeywordProfiles::Compatible(baseID, role)) return false;
			auto* src = At<void*>(base, kWeaponData);
			auto* dst = At<void*>(weapon, kWeaponData);
			if (!src || !dst || src == dst) return false;
			for (const char* key : { "damage", "shots_per_second", "attack_delay", "reload_seconds" }) {
				const auto& field = *FieldOf(key);
				auto* from = BlockOf(src, field.block);
				auto* to = BlockOf(dst, field.block);
				if (from && to && from != to) At<float>(to, field.off) = At<float>(from, field.off);
			}
			if (!early) {
                // Component copying is once per object. Undo the previous
                // profile in place before applying the current save's role.
                auto& tags = static_cast<RE::BGSKeywordForm*>(weapon)->keywords;
                auto& original = static_cast<RE::BGSKeywordForm*>(base)->keywords;
                if (tags.size() != original.size()) {
                    REX::WARN("[ConduitClone] preserving nonstandard keyword array on {:08X}.", IdOf(weapon));
                } else if (!tags.empty() && tags.data() != original.data())
                    std::copy(original.begin(), original.end(), tags.begin());
                SetName(weapon, NameOf(base));
			}
			return true;
		}

		std::filesystem::path RecipeFile(std::uint64_t id)
		{
			if (!id) return {};
			char* local = nullptr;
			if (_dupenv_s(&local, nullptr, "LOCALAPPDATA") != 0 || !local) return {};
			auto path = std::filesystem::path(local) / "ArcaneConduit" / "Saves" /
				std::format("{:016X}", id) / "conduit_recipes.json";
			std::free(local);
			return path;
		}

		void SyncRecipes(const json* snapshot = nullptr, bool loading = false)
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			const auto id = mgr ? mgr->currentPlayerID : 0ull;
			if (!loading && id == g_recipePlayer) return;
			json list = json::array();
			const auto file = RecipeFile(id);
			g_writable = Recipes::Read(file, list);
			if (!loading && !g_recipePlayer && id) snapshot = &g_recipes;
			if (snapshot && snapshot->is_array()) {
				for (const auto& r : *snapshot) Recipes::Add(list, r, false);
				if (g_writable && !list.empty() && id) g_writable = Recipes::Write(file, list);
			}
			g_recipePlayer = id;
			g_recipes = std::move(list);
		}

		bool StoreRecipe(const json& recipe)
		{
			std::scoped_lock lock(g_recipeLock);
			SyncRecipes();
			Recipes::Add(g_recipes, recipe, true);
			return g_writable && Recipes::Write(RecipeFile(g_recipePlayer), g_recipes);
		}

		// Only single, unequipped copies can safely be exchanged by base ID.
		// Refuse weapons carrying metadata a freshly built copy would lose.
		bool ProtectedStack(const RE::ExtraDataList* extra)
		{
			if (!extra) return false;
			using E = RE::ExtraDataType;
			for (auto type : { E::kFavorite, E::kAliasInstanceArray, E::kFromAlias,
				E::kEnchantment, E::kTextDisplayData, E::kOwnership, E::kModRank, E::kOriginalReference,
				E::kModelSwap, E::kDesiredLegendaryRank, E::kLinkedChildrenAliasInstanceArray }) {
				if (extra->HasType(type)) return true;
			}
			return false;
		}

		Recipes::SourceState Inspect(RE::Actor* actor, RE::TESObjectWEAP* weapon,
			std::vector<RE::TESForm*>* attachments = nullptr)
		{
			Recipes::SourceState result;
			actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& item) {
				if (item.object == weapon) {
					using F = RE::BGSInventoryItem::Flag;
					const bool locked = item.IsEquipped() || item.flags.any(F::kTemporary) ||
						item.flags.any(F::kInvShouldEquip) || item.flags.any(F::kEquipStateLocked);
					for (const auto& stack : item.stacks) {
						const auto unreadable = attachments && stack.count &&
							!SFCF::ModAssembly::ReadAttachments(stack.extra.get(), *attachments);
						result.Stack(stack.count, locked || unreadable || ProtectedStack(stack.extra.get()));
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return result;
		}

		struct Source
		{
			RE::TESObjectWEAP* weapon{};
			std::string token;
			std::string label;
		};

        bool AuthoredChamber(RE::TESObjectWEAP* w)
        {
            return w && (IdOf(w)>>24)!=0xFF && w->HasKeywordString("ma_ARC7") &&
                w->HasKeywordString("AnimGripPistol") &&
                WeaponKeywordProfiles::ForItem(EdidOf(w))==WeaponRole::Sling;
        }

		std::vector<Source> Sources(RE::Actor* player)
		{
			std::vector<Source> result;
			if (!player) return result;
			auto* base = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(Config::Get().ConduitWeapon());
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			const auto character = mgr ? mgr->currentPlayerID : 0ull;
			std::set<RE::TESObjectWEAP*> candidates;
			player->ForEachInventoryItem([&](const RE::BGSInventoryItem& item) {
				auto* w = item.object ? item.object->As<RE::TESObjectWEAP>() : nullptr;
				if (w && (w == base || (IdOf(w) >> 24) == 0xFF || AuthoredChamber(w))) candidates.insert(w);
				return RE::BSContainer::ForEachResult::kContinue;
			});
			const auto owned = SFCF::DynamicForms::Owned(kOwner);
			for (auto* w : candidates) {
				json data;
				if (w != base && !AuthoredChamber(w)) {
					if (std::ranges::find(owned, w) == owned.end()) continue;
					data = SFCF::DynamicForms::Data(w);
					if (data.contains("pendingRefit")) continue;
					if (!data.contains("conduitCustomCapacity") && !data.contains("conduitReverted")) continue;
					data.erase("conduitAwayDay");
				}
				std::vector<RE::TESForm*> mods;
				if (!Inspect(player, w, &mods).Eligible()) continue;
				auto identity = data.dump();
				for (auto* m : mods) identity += std::format(":{:08X}", IdOf(m));
				const auto id = IdOf(w);
				result.push_back({ w, std::format("{:X}-{:08X}-{:X}", character, id,
					std::hash<std::string>{}(identity)), std::format("{} [{:08X}] ({} mods)", NameOf(w), id, mods.size()) });
			}
			return result;
		}

		bool RemoveOne(RE::Actor* player, RE::TESObjectWEAP* weapon)
		{
			if (!Inspect(player, weapon).Eligible()) return false;
			std::uint32_t handle{};
			RE::RemoveItemRequest req{};
			req.object = weapon;
			req.count = 1;
			req.reason = RE::ITEM_TRANSFER_REASON::kScriptRemoveItem;
			player->RemoveItem(handle, req);
			return Inspect(player, weapon).copies == 0;
		}

		using Omod = RE::BGSMod::Attachment::Mod;
		struct Transfer {
			std::string ticket;
			RE::TESObjectWEAP* source{};
			RE::TESObjectWEAP* target{};
			std::uint32_t cost{};
			json recipe;
			std::vector<RE::TESForm*> original;
			Refit::Plan plan;
			std::vector<Refit::ID> order;
			Refit::Bill materials;  // refunds for unsupported physical source mods only
			Refit::Bill due;
			std::vector<RE::TESForm*> additions;
			std::set<Refit::ID> inherited;
		};
		std::recursive_mutex g_buildLock;
		// Inventory callbacks may synchronously enter the same recursive lock.
		bool g_changingInventory{};
		struct InventoryChange {
			InventoryChange() { g_changingInventory = true; }
			~InventoryChange() { g_changingInventory = false; }
		};
		std::optional<Transfer> g_transfer;
		std::uint64_t g_serial{};

		std::uint64_t MaterialCount(RE::Actor* actor, RE::TESBoundObject* item)
		{
			std::uint64_t total{};
			actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& entry) {
				if (entry.object == item) {
					for (const auto& stack : entry.stacks) total += stack.count;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return total;
		}

		bool Price(RE::TESForm* mod, Refit::Bill& result, bool buying=false)
		{
			const auto assembly = SFCF::ModAssembly::AssemblyOfMod(mod);
			if (!assembly.empty()) {
				for (const auto& row : SFCF::ModAssembly::CostOf(assembly, true)) {
					if (!row.item || !SFCF::Forms::AsBound(row.item) ||
						!Refit::Add(result, IdOf(row.item), row.count)) return false;
				}
				return !result.empty();
			}
			std::vector<RE::BGSConstructibleObject*> recipes;
			if (auto* part = Arc7Parts::Stored(mod)) {
                auto* recipe = Arc7Parts::Cost(*part);
                if (!recipe) return false;
                recipes.push_back(recipe);
            } else if (!SFCF::EngineTables::ForEachForm([&](RE::TESForm& form) {
                if (form.GetFormType() != RE::FormType::kCOBJ) return;
				auto* row = static_cast<RE::BGSConstructibleObject*>(&form);
				if (row->createdObject == mod) recipes.push_back(row);
			})) return false;
			for (auto* recipe : recipes) {
				if (!recipe->components || recipe->components->size() > 256 || recipe->unk90 != 1) return false;
				Refit::Bill candidate;
				for (const auto& part : *recipe->components) {
					auto* item = Arc7Parts::Stored(mod) ? Arc7Parts::Ingredient(part.first) : part.first;
                    if (!item || !SFCF::Forms::AsBound(item) || part.second ||
                        !Refit::Add(candidate, IdOf(buying ? part.first : item), part.third.i)) return false;
				}
				if (candidate.empty() || (!result.empty() && result != candidate)) return false;
				result = std::move(candidate);
			}
			return !result.empty();
		}

		std::string ModKey(RE::TESForm* mod)
		{
			if (!mod || !mod->Is(RE::FormType::kOMOD)) return {};
			if (auto id = SFCF::ModAssembly::AssemblyOfMod(mod); !id.empty()) return "assembly:" + id;
			if (auto* part = Arc7Parts::Stored(mod)) return part->Key();
            if ((IdOf(mod) >> 24) == 0xFF) return {};
			const std::string edid{ EdidOf(mod) };
			if (edid.empty() || SFCF::Forms::ByEditorID(edid) != mod) return {};
			return "omod:" + edid;
		}

		std::string WeaponKey(RE::TESObjectWEAP* weapon)
		{
			if (!weapon) return {};
			if ((IdOf(weapon) >> 24) == 0xFF) return std::format("dynamic:{:08X}", IdOf(weapon));
			if (AuthoredChamber(weapon)) return std::format("base:{}",EdidOf(weapon));
			return std::format("base:{}", Config::Get().ConduitWeapon());
		}

		json PersistentSource(RE::TESObjectWEAP* weapon, const std::vector<RE::TESForm*>& mods)
		{
			if (!weapon) return "";
			auto state = (IdOf(weapon) >> 24) == 0xFF ? SFCF::DynamicForms::Data(weapon) : json::object();
			std::vector<std::string> keys;
			for (auto* mod : mods) keys.push_back(ModKey(mod));
			return Recipes::SourceIdentity(WeaponKey(weapon), std::move(state), std::move(keys));
		}

		bool SnapshotMods(json& recipe, const std::vector<RE::TESForm*>& mods)
		{
			if (recipe.size() == 7) recipe.erase(6);
			if (mods.empty()) return true;
			if (recipe.size() == 5) recipe.push_back(0u);
			json keys = json::array();
			for (auto* mod : mods) {
				auto key = ModKey(mod);
				if (key.empty()) return false;
				keys.push_back(key);
			}
			recipe.push_back(std::move(keys));
			return Recipes::ValidRecipe(recipe);
		}

		bool QuoteMods(Transfer& t, std::uint32_t completed)
		{
			for (auto* mod : t.original) t.inherited.insert(IdOf(mod));
			if (t.recipe.size() != 7) return true;
			std::vector<Refit::ID> requested;
            const auto patterns = Arc7Parts::Available(Essence::PlayerActor(), completed, &t.recipe[6]);
			for (const auto& value : t.recipe[6]) {
				const auto& key = value.get_ref<const std::string&>();
				const auto existing = std::ranges::find_if(t.original, [&](auto* part) { return ModKey(part) == key; });
				if (key.starts_with("arc7:") && t.recipe[5] != static_cast<unsigned>(WeaponForm::Sling)) return false;
                auto* mod = existing != t.original.end() ? *existing :
                    key.starts_with("arc7:") ? (patterns.contains(key) ? Arc7Parts::Bind(*patterns.at(key)) : nullptr) :
					key.starts_with("assembly:") ? SFCF::ModAssembly::Bind(key.substr(9)) :
					SFCF::Forms::ByEditorID(key.substr(5));
				if (!mod || ModKey(mod) != key) return false;
				requested.push_back(IdOf(mod));
				if (!t.inherited.contains(IdOf(mod))) t.additions.push_back(mod);
			}
			return Refit::Purchases(t.inherited, requested, [](auto id, auto& bill) {
				auto* mod = RE::TESForm::LookupByID(id);
				return mod && Price(mod, bill, true);
			}, t.due);
		}

		bool CreditItem(RE::Actor* player, RE::TESBoundObject* item, std::uint32_t amount)
		{
			if (!item) return false;
			const auto before = MaterialCount(player, item);
			const bool ok = Refit::Credit(amount, [&] { return MaterialCount(player, item); },
				[&](std::uint32_t n) {
					player->AddObjectToContainer(item, RE::BSTSmartPointer<RE::ExtraDataList>{},
						static_cast<std::int32_t>(n), nullptr, RE::ITEM_TRANSFER_REASON::kNone);
				});
			if (!ok) REX::WARN("[ConduitClone] Unverified credit {:08X} x{}, before {}, after {}.",
				IdOf(item), amount, before, MaterialCount(player, item));
			return ok;
		}

		bool ReturnInputs(RE::Actor* player, const Refit::Bill& spent)
		{
			bool restored = true;
			for (const auto& [id, count] : spent)
				restored &= CreditItem(player, SFCF::Forms::BoundByID(id), count);
			return restored;
		}

		std::atomic_bool g_checkReceipts{};
		bool g_retryOnBuild{};
		std::uint64_t PlayerID()
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			return mgr ? mgr->currentPlayerID : 0ull;
		}

		void ClearReceipt(RE::TESObjectWEAP* weapon)
		{
			auto data = SFCF::DynamicForms::Data(weapon);
			if (data.is_object() && data.erase("pendingRefit"))
				SFCF::DynamicForms::SetData(weapon, std::move(data));
		}

		// The Papyrus attachment loop spans frames. Its old ticket becomes
		// invalid on load. Cancel only a verified provisional copy, leaving
		// the original and its mods in place. Never re-price a paid order.
		bool RecoverOne(RE::Actor* player, RE::TESForm* form, json& data)
		{
			auto* weapon = form->As<RE::TESObjectWEAP>();
			const auto& r = data.at("pendingRefit");
			if (!weapon || !data.contains("conduitCustomCapacity") ||
				!Recipes::ValidReceipt(r, PlayerID()) || !Inspect(player, weapon).Eligible()) return false;
			if (r["source"] != "") {
				const auto sources = Sources(player);
				if (!std::ranges::any_of(sources, [&](const auto& s) {
					if (s.weapon == weapon) return false;
					if (r["v"] == 1) return s.token == r["source"];
					if (WeaponKey(s.weapon) != r["source"]["weapon"]) return false;
					std::vector<RE::TESForm*> mods;
					return Inspect(player, s.weapon, &mods).Eligible() &&
						PersistentSource(s.weapon, mods) == r["source"];
				})) return false;
			}
			auto* ammo = SFCF::Forms::ByEditorID<RE::TESBoundObject>(r["ammo"].get<std::string>());
			if (!ammo || ammo != SFCF::Forms::ByEditorID(Config::Get().EssenceAmmo())) return false;
			Refit::Bill paid;
			for (const auto& [key, count] : r["paid"].items()) {
				auto* item = SFCF::Forms::ByEditorID<RE::TESBoundObject>(key);
				if (!item || EdidOf(item) != key || item->Is(RE::FormType::kWEAP) ||
					item->Is(RE::FormType::kARMO) || !Refit::Add(paid, IdOf(item), count.get<unsigned>())) return false;
			}
			if (!Recipes::CancelPending(data, PlayerID(),
				[&] { return RemoveOne(player, weapon); },
				[&](const json& clean) { SFCF::DynamicForms::SetData(weapon, clean); },
				[&](const json& record) {
					const bool cells = CreditItem(player, ammo, record["cells"].get<unsigned>());
					const bool materials = ReturnInputs(player, paid);
					REX::INFO("[ConduitClone] Interrupted build {:08X} cancelled. Cells verified {}, inputs verified {}.",
						IdOf(weapon), cells, materials);
				})) return false;
			return true;
		}

		bool RecoverTransfers(RE::Actor* player)
		{
			if (!player || !PlayerID()) return false;
			bool complete = true;
			for (auto* form : SFCF::DynamicForms::Owned(kOwner)) {
				auto data = SFCF::DynamicForms::Data(form);
				if (data.contains("pendingRefit") && !RecoverOne(player, form, data)) complete = false;
			}
			return complete;
		}

		bool Reserved(RE::TESObjectWEAP* source)
		{
			const auto key = WeaponKey(source);
			for (auto* form : SFCF::DynamicForms::Owned(kOwner)) {
				const auto data = SFCF::DynamicForms::Data(form);
				if (data.contains("pendingRefit") && Recipes::Reserves(data["pendingRefit"], key)) return true;
			}
			return false;
		}

		bool TakeInputs(RE::Actor* player, const Refit::Bill& due, Refit::Bill& spent)
		{
			for (const auto& [id, count] : due) {
				auto* item = SFCF::Forms::BoundByID(id);
				if (!item) return false;
				const auto before = MaterialCount(player, item);
				if (before < count) return false;
				RE::RemoveItemRequest req{};
				req.object = item;
				req.count = static_cast<std::int32_t>(count);
				req.reason = RE::ITEM_TRANSFER_REASON::kScriptRemoveItem;
				std::uint32_t handle{};
				player->RemoveItem(handle, req);
				const auto after = MaterialCount(player, item);
				if (after < before) spent[id] = static_cast<std::uint32_t>(std::min<std::uint64_t>(count, before - after));
				if (after != before - count) return false;
			}
			return true;
		}

		bool Prepare(Transfer& transfer)
		{
			std::set<Refit::ID> points;
			for (auto* keyword : transfer.target->attachParents) if (keyword) points.insert(IdOf(keyword));
			std::vector<Refit::Part> parts;
			auto mods = transfer.original;
            if(InstalledFuse(transfer.additions))
                std::erase_if(mods,[](auto* m){return Arc7::PartMs(EdidOf(m))!=0;});
			mods.insert(mods.end(), transfer.additions.begin(), transfer.additions.end());
			if (mods.size() > 64) return false;
			for (auto* mod : mods) {
				auto* omod = mod->As<Omod>();
				if (!omod || !omod->attachPoint) return false;
				Refit::Part part{ IdOf(mod), IdOf(omod->attachPoint), {} };
				for (auto* child : omod->attachParents) if (child) part.provides.push_back(IdOf(child));
				parts.push_back(std::move(part));
			}
			if (!Refit::Arrange(points, parts, transfer.plan)) return false;
			transfer.order = transfer.plan.keep;
			for (auto id : transfer.plan.refund) {
				if (!transfer.inherited.contains(id)) return false;
				auto* mod = RE::TESForm::LookupByID(id);
				Refit::Bill bill;
				if (!mod || !Price(mod, bill)) return false;
				for (const auto& [item, count] : bill)
					if (!Refit::Add(transfer.materials, item, count)) return false;
			}
			return true;
		}

		std::vector<int> Budgets()
		{
			std::vector<int> result;
			for (float capacity : Config::Get().RankCapacities()) result.push_back(Recipes::Budget(capacity));
			return result;
		}

	}

    static bool SlingSource(RE::TESObjectWEAP* w) {
        if (!w) return false;
        if (AuthoredChamber(w)) return true;
        return SFCF::DynamicForms::IsDynamic(w) &&
            WeaponKeywordProfiles::ForPayload(SFCF::DynamicForms::Data(w), {}) == WeaponRole::Sling;
    }

    static bool SlingSockets(RE::TESObjectWEAP* gun, RE::TESObjectWEAP* base)
    {
        if (!gun || !base || gun == base ||
            (IdOf(base)>>24)==0xFF ||
            !gun->HasKeywordString("ma_ARC7") || !gun->HasKeywordString("AnimGripPistol") ||
            !base->HasKeywordString("ma_ARC7") ||
            !base->HasKeywordString("AnimGripPistol")) return false;
        return Arc7::BindSockets(gun->attachParents, base->attachParents,
            SFCF::Forms::ByEditorID<RE::BGSKeyword>("ap_ARC7_Fuse"),
            SFCF::Forms::ByEditorID<RE::BGSKeyword>("PU_ap_gun_projectile"));
    }

	int ResearchCount() { return static_cast<int>(Arc7Parts::projects.size()); }
    RE::TESForm* ResearchProject(int i) {
        if(i<0 || i>=ResearchCount()) return nullptr;
        auto* f=RE::TESForm::LookupByID(Arc7Parts::projects[i]);
        return f && f->Is(RE::FormType::kRSPJ) ? f : nullptr;
    }

    std::string SavedRecipes(std::uint32_t completed)
	{
		auto* player = Essence::PlayerActor();
		const auto rank = Conduit::CharacterRank(player);
		auto sources = json::array();
		for (const auto& s : Sources(player)) {
            std::vector<RE::TESForm*> mods;
            const bool sling=SlingSource(s.weapon);
            if(sling) Inspect(player,s.weapon,&mods);
            const unsigned mounted=InstalledFuse(mods);
            sources.push_back({ s.token,s.label,sling,mounted?mounted:Brewing::FuseMs(s.weapon) });
        }
		std::scoped_lock lock(g_recipeLock);
		SyncRecipes();
		return json{ { "recipes", g_recipes }, { "rank", rank },
			{ "patterns", Arc7Parts::Options(player,completed) }, { "rounds", Brewing::SlingRounds(player) }, { "budgets", Budgets() }, { "sources", std::move(sources) } }.dump();
	}

	std::string BuildCustom(std::string_view a_recipe, std::uint32_t completed)
	{
		std::unique_lock lock(g_buildLock, std::try_to_lock);
		if (!lock.owns_lock() || g_transfer || g_changingInventory) return "A build is already in progress.";
		InventoryChange changing;
		if (a_recipe.size() > 1024) return "Invalid gun recipe.";
		auto request = json::parse(a_recipe, nullptr, false);
        json patterns = json::array();
        if (request.is_object() && request.contains("patterns")) {
            patterns = request.at("patterns");
            request.erase("patterns");
            if (!patterns.is_array() || patterns.size()>16) return "Invalid ARC-7 parts.";
            for (const auto& key:patterns)
                if (!key.is_string() || !key.get_ref<const std::string&>().starts_with("arc7:")) return "Invalid part.";
        }
        unsigned fuseMs=0;
        if(request.is_object() && request.contains("fuseMs")){
            auto& value=request["fuseMs"];
            if(!value.is_number_unsigned() || value>5000u || !Arc7::ValidFuse(value.get<unsigned>()))
                return "Choose a fuse from 0.1 to 5 seconds in 0.1 second steps.";
            fuseMs=value.get<unsigned>();
            request.erase("fuseMs");
        }
        std::string chamber;
        if (request.is_object() && request.contains("packRound")) {
            if (request.size()!=2 || !request["packRound"].is_string() || !request.contains("count") ||
                !request["count"].is_number_unsigned() || request["count"]>99) return "Invalid quantity.";
            return Brewing::PackRound(Essence::PlayerActor(),request["packRound"].get<std::string>(),request["count"].get<int>());
        }
        if (request.is_object() && request.contains("chamber")) {
            if (!request["chamber"].is_string()) return "Invalid ammunition.";
            chamber=request["chamber"].get<std::string>();
            request.erase("chamber");
        }
		std::string design, capture;
		if (request.is_object() && request.contains("design")) {
			if (!request["design"].is_string()) return "Invalid design.";
			design = request["design"].get<std::string>();
			request.erase("design");
		}
		if (request.is_object() && request.contains("save") && request.contains("source")) {
			if (!request["source"].is_string()) return "Invalid source.";
			capture = request["source"].get<std::string>();
			request.erase("source");
		}
		const bool saveOnly = request.is_object() && request.size() == 1 && request.contains("save");
		const bool refit = Recipes::RefitRequest(request);
		auto recipe = saveOnly ? request.at("save") : refit ? request.at("recipe") :
			request.is_object() && request.size() == 1 && request.contains("recipe") ? request.at("recipe") : request;
		// UI supplies editable stats and a design name, never a mod bill or IDs.
		if (recipe.size() > 6 || !Recipes::ValidRecipe(recipe)) return "Invalid gun recipe.";
		if (capture.empty()) {
			std::scoped_lock recipeLock(g_recipeLock);
			SyncRecipes();
			const auto& name = design.empty() ? recipe[0].get_ref<const std::string&>() : design;
			const auto found = std::ranges::find_if(g_recipes, [&](const json& r) { return r[0] == name; });
			if (!design.empty() && found == g_recipes.end()) return "Saved design unavailable. Refresh the designer.";
			if (found != g_recipes.end() && found->size() == 7) {
				if (recipe.size() == 5) recipe.push_back(0u);
				recipe.push_back((*found)[6]);
			}
		}
		const int damage = recipe[1].get<int>();
		const int fireRate = recipe[2].get<int>();
		const int reload = recipe[3].get<int>();
		const int capacity = recipe[4].get<int>();
		const auto form = recipe.size() >= 6 ? static_cast<WeaponForm>(recipe[5].get<unsigned>()) : WeaponForm::Standard;
		if (damage + fireRate + reload + capacity == 0 && form == WeaponForm::Standard) return "Choose a weapon form or improvement.";
		auto* player = Essence::PlayerActor();
		if (!player) return "Player unavailable.";
        if(fuseMs && (form!=WeaponForm::Sling || saveOnly))return "Fuse fits an ARC-7 only.";
        if (!patterns.empty()) {
            if (form != WeaponForm::Sling || saveOnly) return "Choose ARC-7 to fit parts.";
            if (recipe.size()==6) recipe.push_back(json::array());
            for (const auto& key:patterns) recipe[6].push_back(key);
            if (!Recipes::ValidRecipe(recipe)) return "Duplicate or invalid part in design.";
        }
        if (!capture.empty()) {
			bool saved = false;
			for (const auto& s : Sources(player)) {
				if (s.token != capture || SlingSource(s.weapon)!=(form==WeaponForm::Sling)) continue;
				std::vector<RE::TESForm*> mods;
				saved = Inspect(player, s.weapon, &mods).Eligible() && SnapshotMods(recipe, mods);
			}
			if (!saved) return "Cannot read all source mods. Design unchanged.";
		}
		if (saveOnly) return StoreRecipe(recipe) ? "Design saved. No cells spent." :
			"Design kept in memory. Save your game to persist it in the save sidecar.";
		const auto cost = static_cast<std::uint32_t>(Recipes::Cost(recipe));
		const auto rank = Conduit::CharacterRank(player);
		const auto budgets = Budgets();
		if (!Recipes::Unlocked(recipe, rank, budgets)) {
			return std::format("Design locked at character rank {}. Save it for later or reduce its cost.", rank);
		}
		if (g_checkReceipts || g_retryOnBuild) {
			g_checkReceipts = false;
			g_retryOnBuild = !RecoverTransfers(player);
		}
		RE::TESObjectWEAP* source = nullptr;
		if (refit) {
			for (const auto& s : Sources(player)) {
				if (s.token == request.at("refit")) source = s.weapon;
			}
			if (!source) return "The selected Conduit is no longer eligible. Refresh the designer.";
			if (g_retryOnBuild && Reserved(source))
				return "Unfinished refit. Check required mods and carry the affected weapons unequipped and unfavorited.";
		}
		const auto& config = Config::Get();
        if (source && SlingSource(source)!=(form==WeaponForm::Sling)) return "ARC-7 and Conduit refits require matching weapons.";
        if (form==WeaponForm::Sling && !Brewing::ChamberAvailable(chamber)) return "Choose an available ARC-7 bomb.";
		const auto frame = WeaponKeywordProfiles::FrameBase(static_cast<std::size_t>(form));
        const std::string baseID = form==WeaponForm::Sling ? "ARC7_Weapon_"+chamber :
            frame.empty() ? config.ConduitWeapon() : std::string(frame);
		auto* base = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(baseID);
		auto* ammo = SFCF::Forms::ByEditorID<RE::TESBoundObject>(config.EssenceAmmo());
		if (!player) return "Conduit crafting needs a loaded player.";
		if (!base) return std::format("Missing Conduit weapon {}.", baseID);
		if (!ammo) return std::format("Missing fuse cells {}.", config.EssenceAmmo());
		if (!WeaponRunes::IsCaster(base)) return "The weapon has no Conduit caster association.";
		const auto before = Essence::CellCount(player);
		if (before < cost) return std::format("Requires {} fuse cells. You have {}.", cost, before);

		CraftSpec spec;
		spec.base = baseID;
		spec.weaponForm = form;
		if (form == WeaponForm::Sling) {
			if (!base->HasKeywordString("ma_ARC7") || !base->HasKeywordString("AnimGripPistol"))
                return "ARC-7 pistol template unavailable.";
		}
		spec.name = recipe[0].get<std::string>();
		spec.conduitCapacity = config.CapacityForRank(1) + capacity;
		spec.stats = json::object();
		auto* baseStats = At<void*>(base, kWeaponData);
		const auto addStat = [&](const char* key, int percent, double formScale = 1.0) {
			if (!percent && formScale == 1.0) return true;
			const auto value = ReadField(baseStats, *FieldOf(key));
			if (!std::isfinite(value) || !(value > 0.0)) return false;
			spec.stats[key] = value * (1.0 + percent / 100.0) * formScale;
			return true;
		};
		const bool smg = form == WeaponForm::SMG;
		if (!addStat("damage", damage, smg ? 0.55 : 1.0) ||
			!addStat("shots_per_second", fireRate, smg ? 1.55 : 1.0) ||
			!addStat("reload_seconds", -reload)) return "This gun does not support those adjustments.";

		Transfer transfer;
		transfer.source = source;
		transfer.cost = cost;
		if(source && !Inspect(player,source,&transfer.original).Eligible())return "Source changed. Nothing spent.";
        unsigned savedFuse=0;
        if(recipe.size()==7){
            auto& keys=recipe[6].get_ref<json::array_t&>();
            for(const auto& key:keys){
                const auto& id=key.get_ref<const std::string&>();
                if(!id.starts_with("omod:mod_ARC7_Fuse_"))continue;
                if(form!=WeaponForm::Sling || savedFuse || !(savedFuse=Arc7::PartMs(std::string_view(id).substr(5))))
                    return "Invalid capsule fuse in design.";
            }
            if(fuseMs && savedFuse)std::erase(keys,json(std::format("omod:mod_ARC7_Fuse_{}",savedFuse)));
        }
        if(fuseMs){
            if(recipe.size()==6)recipe.push_back(json::array());
            recipe[6].push_back(std::format("omod:mod_ARC7_Fuse_{}",fuseMs));
        }
        transfer.recipe = recipe;
        if (!Recipes::ValidRecipe(recipe) || !QuoteMods(transfer,completed))
			return "Check required research, perks, blueprints and installed mods. Nothing spent.";
		if (const auto missing = Refit::AllocateResources(transfer.due, Arc7Parts::materials, [&](auto id) -> std::uint64_t {
            auto* item=SFCF::Forms::BoundByID(id);
            if (!item || !item->Is(RE::FormType::kMISC)) return 0;
            auto key=EdidOf(item);
            if (key.empty() || SFCF::Forms::ByEditorID(key)!=item) return 0;
            return MaterialCount(player,item);
        })) {
            auto* canonical=Arc7Parts::Ingredient(RE::TESForm::LookupByID(missing));
            return std::format("Need {} units of {} or equivalent resources. Nothing spent.",transfer.due.at(missing),EdidOf(canonical));
        }
        if (form == WeaponForm::Sling) {
			const auto old = source && SFCF::DynamicForms::IsDynamic(source) ?
				SFCF::DynamicForms::Data(source) : json::object();
			const bool reuse = AuthoredChamber(source) || WeaponKeywordProfiles::ForPayload(old, {}) == WeaponRole::Sling;
			if (!reuse) {
				// Charge the mined MISC item (000788D6). Its CVPA points
				// to the IRES component, which is not an inventory stack.
				auto* ore = SFCF::Forms::ByEditorID<RE::TESBoundObject>("InorgUniqueCaelumite");
				if (!ore) return "Cannot resolve Caelumite for the ARC-7 forks. Nothing spent.";
				auto& count = transfer.due[IdOf(ore)];
				if (count > 999998) return "ARC-7 ingredient count too large.";
				count += 2;
			}
		}
		json receipt{ {"v",2}, {"owner",PlayerID()}, {"recipe",recipe}, {"cells",cost},
			{"source", PersistentSource(source, transfer.original)},
			{"ammo",std::string(Config::Get().EssenceAmmo())}, {"paid",json::object()} };
		const bool asynchronous = !transfer.original.empty() || !transfer.additions.empty();
		for (const auto& [id, count] : transfer.due) {
			auto* item = SFCF::Forms::BoundByID(id);
			if (!item || item == source || item->Is(RE::FormType::kWEAP) || item->Is(RE::FormType::kARMO))
				return "Mod requires an item that cannot safely be consumed. Nothing spent.";
			const std::string key{ EdidOf(item) };
			if (key.empty() || SFCF::Forms::ByEditorID(key) != item || (id >> 24) == 0xFF)
				return "Cannot persist this mod ingredient safely. Nothing spent.";
			receipt["paid"][key] = count;
			const auto need = count + (item == ammo ? cost : 0u);
			const auto have = MaterialCount(player, item);
			if (have < need) return std::format("This build requires {} x {}. You have {}. Nothing spent.",
				need, EdidOf(item), have);
		}
		if (asynchronous && !Recipes::ValidReceipt(receipt, PlayerID()))
			return "Cannot save a recovery record for this build. Nothing spent.";
		auto* weapon = Craft(spec);
		if (!weapon) return "Could not create the dynamic gun.";
		if (weapon == source || Inspect(player, weapon).copies != 0) {
			REX::WARN("[ConduitClone] allocated weapon already in inventory. No cells spent.");
			return "Could not reserve a separate weapon ID.";
		}
		if(form==WeaponForm::Sling){
            // An empty socket on a newly modified gun returns to the standard delay.
            const unsigned fitted=(fuseMs || savedFuse || InstalledFuse(transfer.original)) ?
                Arc7::defaultFuse : Brewing::FuseMs(source);
            auto settings=SFCF::DynamicForms::Data(weapon);
            settings["arc7FuseMs"]=fitted;
            SFCF::DynamicForms::SetData(weapon,std::move(settings));
            if(Brewing::FuseMs(weapon)!=fitted){
                (void)SFCF::DynamicForms::Dispose(weapon);
                return "Could not fit the ARC-7 fuse. Nothing spent.";
            }
        }
        transfer.target = weapon;
		if (source || !transfer.additions.empty()) {
			if (!Prepare(transfer)) {
				(void)SFCF::DynamicForms::Dispose(weapon);
				return "Cannot verify every mod or its materials. Original kept. No cells spent.";
			}
		}
		const auto refund = [&](std::uint32_t amount) { return CreditItem(player, ammo, amount); };
		const bool spent = Essence::SpendCells(player, cost);
		const auto after = Essence::CellCount(player);
		if (!spent || after != before - cost) {
			const bool restored = after >= before || refund(std::min<std::uint32_t>(cost, before - after));
			(void)SFCF::DynamicForms::Dispose(weapon);
			return restored ? "Could not charge the fuse cells." : "Charge failed. Check fuse cell count.";
		}
		Refit::Bill debited;
		if (!TakeInputs(player, transfer.due, debited)) {
			const auto restored = ReturnInputs(player, debited);
			const bool cells = refund(cost);
			(void)SFCF::DynamicForms::Dispose(weapon);
			return restored && cells ? "Mod materials unavailable. Build cancelled." : "Build cancelled. Check materials and cells.";
		}
		if (asynchronous) {
			auto data = SFCF::DynamicForms::Data(weapon);
			data["pendingRefit"] = receipt;
			SFCF::DynamicForms::SetData(weapon, std::move(data));
			if (!SFCF::DynamicForms::Data(weapon).contains("pendingRefit")) {
				const bool restored = ReturnInputs(player, debited);
				const bool cells = refund(cost);
				(void)SFCF::DynamicForms::Dispose(weapon);
				return restored && cells ? "Recovery record unavailable. Build refunded." : "Check materials and fuse cells.";
			}
		}
		const auto giveError = GuardedGive(player, weapon);
		bool carried = false;
		RE::TBO_InstanceData* instance = nullptr;
		const auto inspectError = GuardedCarried(player, weapon, &carried, &instance);
		if (inspectError != 0) {
			// Inventory could contain the gun. Preserve the form until census can confirm.
			REX::WARN("[ConduitClone] Custom gun inventory check failed: {:08X}, give status {:#x}.", IdOf(weapon), giveError);
			if (asynchronous) g_checkReceipts = true;
			return "Could not verify delivery. Check your inventory before crafting again.";
		}
		if (!carried) {
			const bool restored = ReturnInputs(player, debited);
			const bool cells = refund(cost);
			(void)SFCF::DynamicForms::Dispose(weapon);
			return restored && cells ? "Delivery failed. Materials and fuse cells refunded." :
				"Delivery failed. Check material and fuse cell counts.";
		}
		if (source || !transfer.additions.empty()) {
			if (asynchronous) {
				transfer.ticket = std::format("Refit-{:08X}-{}-{}", IdOf(weapon), std::chrono::steady_clock::now().time_since_epoch().count(), ++g_serial);
				g_transfer = std::move(transfer);
				return g_transfer->ticket;
			}
			// Verify both items after delivery. Never dispose the old ID here:
			// another holder may still reference it until the next save scan.
			if (Inspect(player, weapon).copies != 1 || !RemoveOne(player, source)) {
				if (RemoveOne(player, weapon)) {
					const bool restored = ReturnInputs(player, debited);
					return refund(cost) && restored ? "Refit cancelled. Original retained and materials refunded." :
						"Refit cancelled. Check fuse cell count.";
				}
				REX::WARN("[ConduitClone] Could not verify refit rollback for {:08X}.", IdOf(weapon));
				return "Refit incomplete. Check both weapons before trying again.";
			}
		}
        WeaponRunes::RefitSling(source,weapon);
		if (!StoreRecipe(recipe)) REX::WARN("[ConduitClone] recipe retained in save sidecar only.");
		return std::format("{} {}. Equip it from your inventory.", source ? "Refitted" : "Crafted", spec.name);
	}

	RE::TESForm* RefitPart(std::string_view ticket, int index)
	{
		std::scoped_lock lock(g_buildLock);
		if (!g_transfer || g_transfer->ticket != ticket) return nullptr;
		const auto& t = *g_transfer;
		if (index == -1) return t.target;
		if (index < 0 || static_cast<std::size_t>(index) >= t.order.size()) return nullptr;
		return RE::TESForm::LookupByID(t.order[index]);
	}

	bool RejectedPart(std::string_view ticket, int index)
	{
		std::scoped_lock lock(g_buildLock);
		if (!g_transfer || g_transfer->ticket != ticket || index < 0 ||
			static_cast<std::size_t>(index) >= g_transfer->order.size()) return false;
		auto& t = *g_transfer;
		auto* player = Essence::PlayerActor();
		auto* mod = RE::TESForm::LookupByID(t.order[index]);
		if (!player || !mod) return false;
		std::vector<RE::TESForm*> installed;
		if (!Inspect(player, t.target, &installed).Eligible()) return false;
		// The engine can return false when a default attachment already exists.
		if (std::ranges::find(installed, mod) != installed.end()) return true;
		Refit::Bill cost;
		return t.inherited.contains(IdOf(mod)) && Price(mod, cost) && Refit::Rejected(t.plan, IdOf(mod), t.materials, cost);
	}

	std::string FinishRefit(std::string_view ticket, bool accepted)
	{
		std::scoped_lock lock(g_buildLock);
		if (!g_transfer || g_transfer->ticket != ticket) return "Refit is no longer active.";
		if (g_changingInventory) return "A build is already in progress.";
		InventoryChange changing;
		g_checkReceipts = true;
		auto t = std::move(*g_transfer);
		g_transfer.reset();
		auto* player = Essence::PlayerActor();
		if (!player) return "Player unavailable. Check inventory before retrying.";
		std::vector<RE::TESForm*> sourceMods, targetMods;
		const auto src = t.source ? Inspect(player, t.source, &sourceMods) : Recipes::SourceState{};
		const auto dst = Inspect(player, t.target, &targetMods);
		std::vector<Refit::ID> installed;
		for (auto* mod : targetMods) installed.push_back(IdOf(mod));
		const auto rollback = [&]() -> std::string {
			auto* ammo = SFCF::Forms::ByEditorID<RE::TESBoundObject>(Config::Get().EssenceAmmo());
			if (ammo && dst.Eligible() && RemoveOne(player, t.target)) {
				ClearReceipt(t.target);
				g_checkReceipts = false;
				const bool cells = CreditItem(player, ammo, t.cost);
				if (!ReturnInputs(player, t.due) || !cells) return "Cancelled. Check material and fuse cell counts.";
				return "Mod transfer cancelled. Materials and fuse cells returned.";
			}
			return "Could not verify refit. Check your inventory before retrying.";
		};
		if (!accepted || (t.source && !src.Eligible()) || !dst.Eligible() || t.original != sourceMods ||
			!Refit::Verified(t.plan, installed)) return rollback();
		std::vector<RE::TESForm*> savedMods;
		for (auto id : t.plan.keep) savedMods.push_back(RE::TESForm::LookupByID(id));
		if (!SnapshotMods(t.recipe, savedMods)) return rollback();
		// Validate every refund before exchanging the weapon. Once removal
		// succeeds we must keep the replacement even if a credit is delayed.
		std::map<Refit::ID, RE::TESBoundObject*> items;
		for (const auto& [id, count] : t.materials) {
			auto* item = SFCF::Forms::BoundByID(id);
			if (!t.source || !item || item == t.source || item == t.target ||
				item->Is(RE::FormType::kWEAP) || item->Is(RE::FormType::kARMO) ||
				MaterialCount(player, item) > INT32_MAX - count) return rollback();
			items.emplace(id, item);
		}
		const auto settlement = Refit::Settle(t.materials,
			[&] { return !t.source || RemoveOne(player, t.source); },
			[&](auto id, auto count) { return CreditItem(player, items.at(id), count); });
		if (settlement == Refit::Settlement::cancelled) return rollback();
        WeaponRunes::RefitSling(t.source,t.target);
		ClearReceipt(t.target);
		g_checkReceipts = false;
		for (auto* mod : t.original) {
			const auto assembly = SFCF::ModAssembly::AssemblyOfMod(mod);
			if (!assembly.empty()) {
				SFCF::ModAssembly::NoteRemoved(assembly, player, t.source);
				if (std::ranges::find(installed, IdOf(mod)) != installed.end())
					SFCF::ModAssembly::NoteApplied(assembly, player, t.target);
			}
		}
		for (auto* mod : t.additions) {
			if (auto assembly = SFCF::ModAssembly::AssemblyOfMod(mod); !assembly.empty())
				SFCF::ModAssembly::NoteApplied(assembly, player, t.target);
		}
		if (!StoreRecipe(t.recipe)) REX::WARN("[ConduitClone] recipe retained in save sidecar only.");
		if (settlement == Refit::Settlement::unverified)
			return "Refit completed. Some material refunds could not be verified. Check inventory and the MadScience log.";
		return std::format("{} {}. Built {} mods, transferred {}, refunded {}.",
			t.source ? "Refitted" : "Crafted", NameOf(t.target), t.additions.size(),
			t.plan.keep.size() - t.additions.size(), t.plan.refund.size());
	}

	RE::TESObjectWEAP* Craft(const CraftSpec& a_spec)
	{
		const auto role = WeaponKeywordProfiles::ForCraft(a_spec.base, static_cast<std::size_t>(a_spec.weaponForm));
        if (role == WeaponRole::Count) {
            REX::WARN("[ConduitClone] unsupported authored base or form for '{}'.", a_spec.base);
            return nullptr;
        }
        auto* base = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(a_spec.base);
        if (role==WeaponRole::Sling && (!base || !base->HasKeywordString("ma_ARC7") ||
            !base->HasKeywordString("AnimGripPistol"))) return nullptr;
		if (!base) {
			REX::WARN("[ConduitClone] craft: base '{}' is not a loaded weapon.", a_spec.base);
			return nullptr;
		}
		if (!a_spec.key.empty()) {
			if (auto* existing = SFCF::DynamicForms::Find(kOwner, a_spec.key)) {
				auto* w = existing->As<RE::TESObjectWEAP>();
				if (w) {
                    const auto saved = SFCF::DynamicForms::Data(w);
                    if (WeaponKeywordProfiles::RestoreBase(saved) != a_spec.base ||
                        WeaponKeywordProfiles::ForPayload(saved,{}) != role) return nullptr;
					Pin(w);
				}
				return w;
			}
		}
		json payload{ { "base", a_spec.base }, { "weaponRole", std::string(WeaponKeywordProfiles::Of(role).identity) } };
        if (a_spec.weaponForm != WeaponForm::Standard || a_spec.conduitCapacity > 0.0f)
            payload["conduitWeaponForm"] = static_cast<std::uint32_t>(a_spec.weaponForm);
		if (a_spec.conduitRank != 0) {
			payload["conduitCraftRank"] = a_spec.conduitRank;
		}
		if (std::isfinite(a_spec.conduitCapacity) && a_spec.conduitCapacity > 0.0f) {
			payload["conduitCustomCapacity"] = a_spec.conduitCapacity;
		}
		if (!a_spec.name.empty()) {
			payload["name"] = a_spec.name;
		}
		auto* form = SFCF::DynamicForms::Create(kOwner, base, payload, a_spec.key);
		auto* clone = form ? form->As<RE::TESObjectWEAP>() : nullptr;
		if (!clone) {
			REX::WARN("[ConduitClone] craft: Create refused for '{}' (DynamicForms available {}, WEAP supported {}).", a_spec.base,
				SFCF::DynamicForms::Available(), SFCF::DynamicForms::Engine::IsSupported(RE::FormType::kWEAP));
			return nullptr;
		}
		Pin(clone);
		if (a_spec.conduitCapacity > 0 && !ResetCustom(clone, base, false, a_spec.base, role)) {
			(void)SFCF::DynamicForms::Dispose(clone);
			return nullptr;
		}
		if (!a_spec.name.empty()) {
			SetName(clone, a_spec.name);
		}
		if (!ApplyFormKeywords(clone, base, role)) {
			(void)SFCF::DynamicForms::Dispose(clone);
			return nullptr;
		}
		json stats = json::object();
		if (role == WeaponRole::Sling && !SlingSockets(clone, base)) {
			REX::WARN("[ConduitClone] ARC-7 pistol slots unavailable, cancelling craft.");
			(void)SFCF::DynamicForms::Dispose(clone);
			return nullptr;
		}
		if (a_spec.stats.is_object()) {
			for (const auto& [k, v] : a_spec.stats.items()) {
				stats[k] = v;
			}
		}
		if (!stats.empty()) {
			const auto written = WriteStats(At<void*>(clone, kWeaponData), stats);
			if (a_spec.conduitCapacity > 0 && written != stats.size()) {
				(void)SFCF::DynamicForms::Dispose(clone);
				return nullptr;
			}
			payload["stats"] = stats;
		}
		SFCF::DynamicForms::SetData(clone, payload);
		REX::INFO("[ConduitClone] craft: {:08X} '{}' from {} role {}{}.", IdOf(clone), NameOf(clone), a_spec.base,
			WeaponKeywordProfiles::Of(role).identity, stats.empty() ? "" : std::format(", {} stat(s)", stats.size()));
		return clone;
	}

	void Install()
	{
		static bool installed = false;
		if (installed) {
			return;
		}
		installed = true;

		g_copyComponents = reinterpret_cast<CopyComponents_t>(REL::ID(47441).address());
		g_copyStats = reinterpret_cast<CopyStats_t>(REL::ID(61802).address());
		if (!g_copyComponents || !g_copyStats) {
			REX::WARN("[ConduitClone] address library ids 47441/61802 missing: weapon copies off.");
			return;
		}
		SFCF::DynamicForms::Install();  // idempotent
		SFCF::DynamicForms::RegisterOwner(kKeywordOwner, InitializeKeyword);
		REX::INFO("[ConduitClone] weapon keyword owner registered, owner/key only.");
		SFCF::DynamicForms::RegisterLifetime(kKeywordOwner, [](RE::TESForm*, std::string_view) { return true; });
		if (!SFCF::DynamicForms::Available()) {
			REX::WARN("[ConduitClone] DynamicForms unavailable: weapon copies off.");
			return;
		}
		Arc7Parts::Install();
        SFCF::DynamicForms::Engine::RegisterCopier(RE::FormType::kWEAP, &CopyWeapon);
		SpellForms::SetPowerRule([](RE::Actor* caster) -> std::optional<bool> {
			return EquippedForm(caster) == WeaponForm::Forearm ? std::optional<bool>{ true } : std::nullopt;
		});
		SFCF::SaveSidecar::Register("ConduitGunRecipes", [] {
			std::scoped_lock lock(g_recipeLock);
			return g_recipes;
		}, [](const json* data) {
			std::scoped_lock build(g_buildLock);
			g_transfer.reset();
			g_retryOnBuild = false;
			g_checkReceipts = true;
			g_checkWeaponKeywords.store(true);
			std::scoped_lock lock(g_recipeLock);
			SyncRecipes(data, true);
		});
		SFCF::MainThread::PostPermanent([] {
			// This permanent task is already gated on world readiness. A new
			// test world can have a player actor but no save character ID.
			static std::mutex checkLock;
			std::unique_lock checking(checkLock, std::try_to_lock);
			static unsigned attempt = 0;
			static auto retryAt = std::chrono::steady_clock::time_point{};
			if (checking && g_checkWeaponKeywords.load() && !SFCF::DynamicForms::InEarlyRestore() &&
				Essence::PlayerActor() && std::chrono::steady_clock::now() >= retryAt &&
				g_checkWeaponKeywords.exchange(false)) {
				const auto& items = WeaponKeywordProfiles::items;
				std::size_t resolved = 0;
				REX::INFO("[ConduitClone] checking {} authored roles, pass {}.", items.size(), ++attempt);
				for (const auto& item : items) {
					auto* weapon = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(item.editorID);
					// The forward lookup identifies the authored role even when
					// a third-party EditorID cache has no reverse lookup.
					auto* keyword = weapon ? ResolveRoleKeyword(item.role) : nullptr;
					if (keyword) {
						++resolved;
						REX::INFO("[ConduitClone] authored {} -> {} KYWD {:08X}.", item.editorID,
							WeaponKeywordProfiles::Of(item.role).identity, IdOf(keyword));
					} else {
						REX::WARN("[ConduitClone] unresolved {}: {}.", item.editorID, weapon ? "KYWD" : "WEAP");
					}
				}
				REX::INFO("[ConduitClone] resolved class keywords for {} of {} authored weapon and device records.", resolved, items.size());
				if (resolved < items.size() && attempt < 3) {
					retryAt = std::chrono::steady_clock::now() + std::chrono::seconds(2);
					g_checkWeaponKeywords.store(true);
				} else {
					attempt = 0;
					retryAt = {};
				}
			}
			if (checking) checking.unlock();
			if (!g_checkReceipts) return;
			std::unique_lock lock(g_buildLock, std::try_to_lock);
			if (!lock || !g_checkReceipts || g_changingInventory || g_transfer) return;
			auto* player = Essence::PlayerActor();
			if (!player || !PlayerID()) return;
			InventoryChange changing;
			g_checkReceipts = false;
			g_retryOnBuild = !RecoverTransfers(player);
			if (g_retryOnBuild) REX::WARN("[ConduitClone] Pending recovery could not be verified. Will retry on build.");
		}, "ConduitRefitRecovery");
		SFCF::DynamicForms::RegisterOwner(kOwner, [](RE::TESForm* a_form, const json& a_data) {
			if (!a_form || !a_form->As<RE::TESObjectWEAP>()) {
				return false;
			}
			// Pin in the early restore too (an atomic add, no allocation):
			// 2026-12-15 a clone rebuilt before the load and left at refcount
			// 0 was freed before the late apply, and its inventory entry was lost.
			if (g_pin) {
				Pin(a_form);
			}
            const auto baseID = WeaponKeywordProfiles::RestoreBase(a_data);
            if (baseID.empty()) {
                REX::WARN("[ConduitClone] {:08X} has no matching authored base. Retaining inventory for refit.",IdOf(a_form));
                return true;
            }
            auto* base = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(baseID);
            if (!base) return true;
			if (a_data.contains("conduitCustomCapacity") || a_data.contains("conduitReverted")) {
				const bool early = SFCF::DynamicForms::InEarlyRestore();
				if (!ResetCustom(a_form->As<RE::TESObjectWEAP>(), base, early, baseID, WeaponKeywordProfiles::ForPayload(a_data,baseID))) {
					// Do not drop an inventory binding during a partial restore.
					REX::WARN("[ConduitClone] base unavailable for {:08X}, retaining binding.", IdOf(a_form));
					return true;
				}
			}
			if (!SFCF::DynamicForms::InEarlyRestore()) {
				SetName(a_form, a_data.value("name", std::string{}));
                auto* weapon = a_form->As<RE::TESObjectWEAP>();
                const auto role = WeaponKeywordProfiles::ForPayload(a_data, baseID);
                // Legacy typed saves keep their explicit stats, name and binding.
                // Never reinterpret the old "type" string as another weapon.
                if (role == WeaponRole::Sling) {
                    if (!SlingSockets(weapon, base))
                        REX::WARN("[ConduitClone] {:08X} lacks an authored ARC-7 chamber. Retaining binding for refit.", IdOf(weapon));
                } else if (role == WeaponRole::SMG) {
                    if (!ApplyFormKeywords(weapon, base, role))
                        REX::WARN("[ConduitClone] compact grip unavailable for {:08X}.", IdOf(weapon));
                } else if (role != WeaponRole::Count) {
                    (void)ResolveRoleKeyword(role);
                }
			}
			// Plain stores: also in the early restore, before the save's
			// inventories are read.
			if (const auto it = a_data.find("stats"); it != a_data.end()) {
				(void)WriteStats(At<void*>(a_form, kWeaponData), *it);
			}
			return true;
		});
		REX::INFO("[ConduitClone] weapon copier registered; WEAP supported: {}.",
			SFCF::DynamicForms::Engine::IsSupported(RE::FormType::kWEAP));

		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		g_test = ini.GetBool("ConduitClone", "bTest", false);
		g_equip = ini.GetBool("ConduitClone", "bTestEquip", true);
		g_dump = ini.GetBool("ConduitClone", "bTestDump", false);
		g_craft = ini.GetBool("ConduitClone", "bTestCraft", false);
		g_pin = ini.GetBool("ConduitClone", "bPin", true);
		g_testAll = ini.GetBool("ConduitClone", "bTestAll", false);
		g_testDelay = std::clamp<std::int64_t>(ini.GetInt("ConduitClone", "iTestDelay", 10), 1, 600);
		if (g_test) {
			REX::INFO("[ConduitClone] TEST mode: clones {} 10 s after the player is in a cell.", kBaseEditorID);
			SFCF::MainThread::PostPermanent([]() { Tick(); }, "ConduitClone");
		}
	}
}
