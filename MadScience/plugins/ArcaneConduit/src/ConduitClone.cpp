#include "ConduitClone.h"
#include "WeaponRunes.h"
#include "../../DualWield/src/DualWield.h"
#include "Conduit.h"
#include "ConduitRecipes.h"
#include "Arc7Mods.h"
#include "ConduitRefit.h"
#include "ModAssembly.h"
#include "RE/B/BGSConstructibleObject.h"
#include "RE/B/BGSMod.h"
#include "RE/B/BGSSaveLoad.h"
#include <filesystem>
#include <atomic>
#include <fstream>

#include "Config.h"
#include "Essence.h"
#include "Targeting.h"
#include "SpellForms.h"

#include "SaveSidecar.h"
#include "DynamicForms.h"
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
#include <cmath>
#include <format>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <vector>
#include <string>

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
		std::string      g_testType;        // [ConduitClone] sTestType
		std::uint32_t    g_retypeParts{ 7 };
		bool             g_pin{ true };
		bool             g_testAll{ false };  // [ConduitClone] bTestAll
		std::int64_t     g_testDelay{ 10 };  // [ConduitClone] iTestDelay seconds after the player is in a cell  // [ConduitClone] bPin (test switch; off only to reproduce the free)  // [ConduitClone] iTestRetype: 1 keywords, 2 slot, 4 type number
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

		// ---- weapon type (animation set) + auto balance -------------------
		// The animation set comes from the weapon's Anim* keywords (grip +
		// archetype, e.g. AnimGripHeavy + AnimArcConduit; memory
		// starfield-weapon-anim-binding). Retyping a clone copies a donor
		// weapon's Anim* keywords, weapon type number (General +0x38) and
		// equip slot. Balance: the clone keeps its standing within its old
		// grip class, moved to the new class (stat x median(new) / median(old)
		// over every loaded plugin weapon of that grip).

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

		// grip -> sorted samples of plugin weapons. Left out: created forms,
		// our own (Arc_*), NPC/crew/companion copies, research UI stand-ins and
		// anything without damage or fire rate (melee, grenades). DPS =
		// damage x shots/s.
		struct Family
		{
			std::vector<double> dps, value;
		};
		std::map<std::string, Family> g_census;
		bool g_censusDone{ false };

		[[nodiscard]] bool CensusSkip(std::string_view a_edid)
		{
			for (const auto* p : { "Arc_", "NOCLUTTER", "Crew_", "Companion_", "TEST", "Test", "cr", "DEBUG" }) {
				if (a_edid.starts_with(p)) {
					return true;
				}
			}
			return a_edid.empty();
		}

		void Census()
		{
			if (g_censusDone) {
				return;
			}
			g_censusDone = true;
			std::vector<RE::TESObjectWEAP*> weapons;
			const bool walked = SFCF::EngineTables::ForEachForm([&](RE::TESForm& a_form) {
				if (a_form.GetFormType() == RE::FormType::kWEAP && (IdOf(&a_form) >> 24) != 0xFF) {
					weapons.push_back(static_cast<RE::TESObjectWEAP*>(&a_form));
				}
			});
			if (!walked) {
				REX::WARN("[ConduitClone] census: form table not readable; no auto balance.");
				return;
			}
			const auto* fd = FieldOf("damage");
			const auto* fs = FieldOf("shots_per_second");
			const auto* fv = FieldOf("value");
			std::size_t used = 0;
			for (auto* w : weapons) {
				void* d = At<void*>(w, kWeaponData);
				if (!d || CensusSkip(EdidOf(w))) {
					continue;
				}
				const double dmg = ReadField(d, *fd), sps = ReadField(d, *fs), val = ReadField(d, *fv);
				if (dmg <= 0.0 || sps <= 0.0 || dmg > 1.0e5 || sps > 100.0) {
					continue;
				}
				auto& fam = g_census[GripOf(w)];
				fam.dps.push_back(dmg * sps);
				if (val > 0.0) {
					fam.value.push_back(val);
				}
				++used;
			}
			std::string line;
			for (auto& [grip, fam] : g_census) {
				std::ranges::sort(fam.dps);
				std::ranges::sort(fam.value);
				line += std::format("; {} {}: dps median {:.1f} ({:.1f}..{:.1f})", grip, fam.dps.size(), fam.dps[fam.dps.size() / 2],
					fam.dps.front(), fam.dps.back());
			}
			REX::INFO("[ConduitClone] census: {} weapon(s) walked, {} used{}.", weapons.size(), used, line);
		}

		// Fraction of a_sorted below a_v (0..1), mid-rank for ties.
		[[nodiscard]] double Percentile(const std::vector<double>& a_sorted, double a_v)
		{
			if (a_sorted.size() < 3) {
				return 0.5;
			}
			const auto lo = std::ranges::lower_bound(a_sorted, a_v) - a_sorted.begin();
			const auto hi = std::ranges::upper_bound(a_sorted, a_v) - a_sorted.begin();
			return std::clamp((static_cast<double>(lo + hi) / 2.0) / static_cast<double>(a_sorted.size()), 0.0, 1.0);
		}

		[[nodiscard]] double AtPercentile(const std::vector<double>& a_sorted, double a_p)
		{
			if (a_sorted.empty()) {
				return 0.0;
			}
			const auto i = (std::min)(a_sorted.size() - 1, static_cast<std::size_t>(a_p * static_cast<double>(a_sorted.size())));
			return a_sorted[i];
		}

		// Retype a_clone after a_donor; returns the balanced stats (json) for
		// the payload, or null json on failure. Keyword edits allocate: main
		// thread, not in the early restore.
		json Retype(RE::TESObjectWEAP* a_clone, RE::TESObjectWEAP* a_donor, RE::TESObjectWEAP* a_base, bool a_balance)
		{
			auto* kwClone = static_cast<RE::BGSKeywordForm*>(a_clone);
			auto* kwBase = static_cast<RE::BGSKeywordForm*>(a_base);
			if (kwClone->keywords.data() == kwBase->keywords.data()) {
				REX::WARN("[ConduitClone] retype: {:08X} shares its keyword array with {:08X}; not retyped.", IdOf(a_clone), IdOf(a_base));
				return {};
			}
			const auto gripFrom = GripOf(a_clone);
			std::string removed, added;
			if (g_retypeParts & 1) {
				// In place, no array resize (2026-12-15: Remove+AddKeyword gave an
				// access violation in the next AddObjectToContainer; CommonLibSF's
				// BSTArray allocator is CRT malloc, not the engine heap). The
				// clone's Anim* slots take the donor's Anim* keywords in order;
				// spare clone slots get the donor's grip again (harmless
				// duplicate), spare donor keywords are dropped and logged.
				auto donorAnims = AnimKeywords(a_donor);
				std::size_t next = 0;
				auto& arr = kwClone->keywords;
				for (std::uint32_t i = 0; i < arr.size(); ++i) {
					auto* kw = arr[i];
					if (!kw || !EdidOf(kw).starts_with("Anim") || donorAnims.empty()) {
						continue;
					}
					auto* repl = next < donorAnims.size() ? donorAnims[next++] : donorAnims.front();
					removed += std::format(" {}", EdidOf(kw));
					added += std::format(" {}", EdidOf(repl));
					arr[i] = repl;
				}
				for (; next < donorAnims.size(); ++next) {
					added += std::format(" (dropped {})", EdidOf(donorAnims[next]));
				}
			}
			void* cd = At<void*>(a_clone, kWeaponData);
			void* dd = At<void*>(a_donor, kWeaponData);
			if (void* cg = (g_retypeParts & 4) ? BlockOf(cd, ".?AVGeneral@BGSWeaponData@@") : nullptr; cg) {
				if (void* dg = BlockOf(dd, ".?AVGeneral@BGSWeaponData@@")) {
					At<std::uint32_t>(cg, 0x38) = At<std::uint32_t>(dg, 0x38);
				}
			}
			auto* slotFrom = static_cast<RE::BGSEquipType*>(a_clone)->equipSlot;
			auto* slotTo = static_cast<RE::BGSEquipType*>(a_donor)->equipSlot;
			if (g_retypeParts & 2) {
				static_cast<RE::BGSEquipType*>(a_clone)->equipSlot = slotTo;
			}
			REX::INFO("[ConduitClone] retype parts {:#x}: equip slot {:08X} -> {:08X}{}; keywords {} -> {}.", g_retypeParts, IdOf(slotFrom),
				IdOf(slotTo), (g_retypeParts & 2) ? "" : " (not applied)", kwBase->GetNumKeywords(), kwClone->GetNumKeywords());
			const auto gripTo = GripOf(a_clone);
			REX::INFO("[ConduitClone] retype {:08X} after {} ({:08X}): grip {} -> {}; removed{}; added{}.",
				IdOf(a_clone), EdidOf(a_donor), IdOf(a_donor), gripFrom, gripTo, removed, added);

			json stats = json::object();
			if (!a_balance) {
				return stats;
			}
			// Balance (redesign 2026-12-15): keep the clone's DPS percentile
			// within its old grip family, land on the same percentile in the new
			// family; the fire-rate shape (shots/s, reload, weight) comes from
			// the donor, damage = target DPS / donor shots/s; value by percentile.
			// The DPS factor is clamped to 0.25..4.
			Census();
			const auto from = g_census.find(gripFrom);
			const auto to = g_census.find(gripTo);
			if (from == g_census.end() || to == g_census.end() || to->second.dps.empty()) {
				REX::WARN("[ConduitClone] balance: no census for {} or {}; stats unchanged.", gripFrom, gripTo);
				return stats;
			}
			const double dmg = ReadField(cd, *FieldOf("damage"));
			const double sps = ReadField(cd, *FieldOf("shots_per_second"));
			const double dps = dmg * sps;
			const double p = Percentile(from->second.dps, dps);
			const double rawTarget = AtPercentile(to->second.dps, p);
			const double target = std::clamp(rawTarget, dps * 0.25, dps * 4.0);
			const double dSps = ReadField(dd, *FieldOf("shots_per_second"));
			const double newSps = dSps > 0.0 ? dSps : sps;
			const double newDmg = target / newSps;
			const double val = ReadField(cd, *FieldOf("value"));
			const double newVal = to->second.value.empty() ? val : AtPercentile(to->second.value, Percentile(from->second.value, val));
			stats["damage"] = newDmg;
			stats["shots_per_second"] = newSps;
			stats["reload_seconds"] = ReadField(dd, *FieldOf("reload_seconds"));
			stats["weight"] = ReadField(dd, *FieldOf("weight"));
			stats["value"] = static_cast<std::uint32_t>(std::lround(newVal));
			REX::INFO("[ConduitClone] balance {:08X} {} -> {}: damage {:.2f}->{:.2f}, shots/s {:.2f}->{:.2f}, dps {:.1f} (p{:.0f} of {}) -> {:.1f} (p{:.0f} of {}{}), value {:.0f}->{:.0f}.",
				IdOf(a_clone), gripFrom, gripTo, dmg, newDmg, sps, newSps, dps, p * 100.0, from->second.dps.size(), target, p * 100.0,
				to->second.dps.size(), target != rawTarget ? ", clamped" : "", val, newVal);
			return stats;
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

		// [ConduitClone] sTestType=<donor weapon EditorID>: a second clone,
		// key "TestTyped", retyped after the donor (its Anim* keywords, type,
		// equip slot) and auto balanced; given and (instead of the first)
		// equipped.
		void RunTypedTest(RE::PlayerCharacter* a_player, RE::TESObjectWEAP* a_base)
		{
			auto* donor = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(g_testType);
			if (!donor) {
				REX::WARN("[ConduitClone] TEST typed: donor '{}' not found.", g_testType);
				return;
			}
			auto* form = SFCF::DynamicForms::Find(kOwner, "TestTyped");
			const bool restored = form != nullptr;
			if (!form) {
				json payload{ { "name", std::format("{} ({} type)", NameOf(a_base), NameOf(donor)) }, { "type", g_testType } };
				form = SFCF::DynamicForms::Create(kOwner, a_base, payload, "TestTyped");
				auto* clone = form ? form->As<RE::TESObjectWEAP>() : nullptr;
				if (!clone) {
					REX::WARN("[ConduitClone] TEST typed: Create refused.");
					return;
				}
				SetName(clone, payload["name"].get<std::string>());
				REX::INFO("[ConduitClone] TEST typed: step retype");
				const auto stats = Retype(clone, donor, a_base, true);
				const auto n = WriteStats(At<void*>(clone, kWeaponData), stats);
				payload["stats"] = stats;
				SFCF::DynamicForms::SetData(clone, payload);
				REX::INFO("[ConduitClone] TEST typed: {} balanced field(s) written.", n);
			}
			auto* clone = form->As<RE::TESObjectWEAP>();
			if (g_pin) {
				Pin(clone);
			}
			REX::INFO("[ConduitClone] TEST typed: {:08X} '{}' {}; grip {}; stats: {}.", IdOf(clone), NameOf(clone),
				restored ? "restored from the save" : "created", GripOf(clone), ReadStats(At<void*>(clone, kWeaponData)));
			REX::INFO("[ConduitClone] TEST typed: donor {} grip {}; stats: {}.", g_testType, GripOf(donor),
				ReadStats(At<void*>(donor, kWeaponData)));
			bool found = false;
			RE::TBO_InstanceData* data = nullptr;
			REX::INFO("[ConduitClone] TEST typed: step inventory scan");
			if (const auto code = GuardedCarried(a_player, clone, &found, &data); code != 0) {
				REX::WARN("[ConduitClone] TEST typed: inventory scan threw {:#010x}.", code);
				return;
			}
			if (!found) {
				{
					const auto image = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
					auto* first = SFCF::DynamicForms::Find(kOwner, kTestKey);
					const auto vt = [&](const void* a_p) { return a_p ? *static_cast<const std::uintptr_t*>(a_p) - image : 0; };
					REX::INFO("[ConduitClone] TEST typed: step give; typed {} vt rva {:#x} refs {}, first {} vt rva {:#x} refs {}, base vt rva {:#x}",
						static_cast<void*>(clone), vt(clone), clone->QRefCount(), static_cast<void*>(first), vt(first),
						first ? first->QRefCount() : 0, vt(a_base));
				}
				if (const auto code = GuardedGive(a_player, clone); code != 0) {
					const auto image = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
					std::string st;
					for (std::uint32_t i = 0; i < g_faultStackN; ++i) {
						st += std::format(" {:#x}", g_faultStack[i]);
					}
					REX::WARN("[ConduitClone] TEST typed: give threw {:#010x} at {:#x}, address {:#x}; rcx {:#x} rdx {:#x} rax {:#x} rbx {:#x}; exe return rvas:{}.",
						code, g_faultAddr, g_faultData, g_faultRegs[0], g_faultRegs[1], g_faultRegs[2], g_faultRegs[3], st);
					(void)image;
					return;
				}
				REX::INFO("[ConduitClone] TEST typed: step rescan");
				(void)GuardedCarried(a_player, clone, &found, &data);
			}
			REX::INFO("[ConduitClone] TEST typed: carried {}; inventory instance stats: {}.", found ? "yes" : "no",
				data ? ReadStats(data) : std::string("(none)"));
			if (found && g_equip) {
				g_equipID = IdOf(clone);
				g_equipAt = std::chrono::steady_clock::now() + std::chrono::seconds(20);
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
			if (!g_testType.empty()) {
				RunTypedTest(player, base);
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

	WeaponForm HandForm(RE::Actor* a_actor, bool left)
	{
		auto form = WeaponForm::Standard;
		if (!a_actor) return form;
		a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
			if ((DW::Native::HandOf(item.flags.underlying()) == 1) != left)
				return RE::BSContainer::ForEachResult::kContinue;
			auto* weapon = item.object && item.IsEquipped() ? item.object->As<RE::TESObjectWEAP>() : nullptr;
			if (!weapon || (IdOf(weapon) >> 24) != 0xFF ||
				!WeaponRunes::IsCaster(weapon)) {
				return RE::BSContainer::ForEachResult::kContinue;
			}
			const auto data = SFCF::DynamicForms::Data(weapon);
			const auto value = data.find("conduitWeaponForm");
			if (value == data.end() || !value->is_number_unsigned() ||
				value->get<std::uint64_t>() > static_cast<std::uint64_t>(WeaponForm::Sling)) {
				return RE::BSContainer::ForEachResult::kContinue;
			}
			form = static_cast<WeaponForm>(value->get<std::uint32_t>());
			return RE::BSContainer::ForEachResult::kStop;
		});
		return form;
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

		// Keep the Conduit receiver and its spell parts. APPR uses the engine
		// heap vector, unlike KWDA. Never touch a shared template buffer.
		bool PistolMods(RE::TESObjectWEAP* weapon, RE::TESObjectWEAP* base, RE::TESObjectWEAP* donor, bool enable)
		{
			if (!weapon || !base || !donor || weapon == base || weapon == donor) return false;
			auto& points = weapon->attachParents;
			auto& original = base->attachParents;
			auto& pistol = donor->attachParents;
			if ((points.data() && (points.data() == original.data() || points.data() == pistol.data())) ||
			    original.empty() || pistol.empty()) return false;
			auto& tags = static_cast<RE::BGSKeywordForm*>(weapon)->keywords;
			auto& stock = static_cast<RE::BGSKeywordForm*>(base)->keywords;
			auto& eon = static_cast<RE::BGSKeywordForm*>(donor)->keywords;
			if (tags.data() == stock.data() || tags.data() == eon.data() ||
			    !Arc7::Classify(tags, enable ? eon : stock, EdidOf, enable)) return false;
			for (auto* kw : original) (void)points.AddKeyword(kw);
			for (auto* kw : pistol) {
				if (!EdidOf(kw).starts_with("ap_gun_") || original.HasKeyword(kw)) continue;
				if (enable) (void)points.AddKeyword(kw);
				else (void)points.RemoveKeyword(kw);
			}
			return true;
		}

		// WEAP components are copied once per engine object. Reset only
		// the fields a build can override, including the derived firing delay.
		bool ResetCustom(RE::TESObjectWEAP* weapon, RE::TESObjectWEAP* base, bool early, bool sling)
		{
			if (!weapon || !base || weapon == base || (IdOf(base) >> 24) == 0xFF) return false;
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
				if (!sling && weapon->HasKeywordString("ma_Eon") && !base->HasKeywordString("ma_Eon") &&
				    !PistolMods(weapon, base, SFCF::Forms::ByEditorID<RE::TESObjectWEAP>("Eon"), false)) return false;
				SetName(weapon, NameOf(base));
				if (GripOf(weapon) != GripOf(base)) (void)Retype(weapon, base, base, false);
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
				if (w && (w == base || (IdOf(w) >> 24) == 0xFF)) candidates.insert(w);
				return RE::BSContainer::ForEachResult::kContinue;
			});
			const auto owned = SFCF::DynamicForms::Owned(kOwner);
			for (auto* w : candidates) {
				json data;
				if (w != base) {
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

		bool Price(RE::TESForm* mod, Refit::Bill& result)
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
			if (!SFCF::EngineTables::ForEachForm([&](RE::TESForm& form) {
				if (form.GetFormType() != RE::FormType::kCOBJ) return;
				auto* row = static_cast<RE::BGSConstructibleObject*>(&form);
				if (row->createdObject == mod) recipes.push_back(row);
			})) return false;
			for (auto* recipe : recipes) {
				if (!recipe->components || recipe->components->size() > 256 || recipe->unk90 != 1) return false;
				Refit::Bill candidate;
				for (const auto& part : *recipe->components) {
					if (!part.first || !SFCF::Forms::AsBound(part.first) || part.second ||
						!Refit::Add(candidate, IdOf(part.first), part.third.i)) return false;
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
			if ((IdOf(mod) >> 24) == 0xFF) return {};
			const std::string edid{ EdidOf(mod) };
			if (edid.empty() || SFCF::Forms::ByEditorID(edid) != mod) return {};
			return "omod:" + edid;
		}

		std::string WeaponKey(RE::TESObjectWEAP* weapon)
		{
			if (!weapon) return {};
			if ((IdOf(weapon) >> 24) == 0xFF) return std::format("dynamic:{:08X}", IdOf(weapon));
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

		bool QuoteMods(Transfer& t)
		{
			for (auto* mod : t.original) t.inherited.insert(IdOf(mod));
			if (t.recipe.size() != 7) return true;
			std::vector<Refit::ID> requested;
			for (const auto& value : t.recipe[6]) {
				const auto& key = value.get_ref<const std::string&>();
				const auto existing = std::ranges::find_if(t.original, [&](auto* part) { return ModKey(part) == key; });
				auto* mod = existing != t.original.end() ? *existing :
					key.starts_with("assembly:") ? SFCF::ModAssembly::Bind(key.substr(9)) :
					SFCF::Forms::ByEditorID(key.substr(5));
				if (!mod || ModKey(mod) != key) return false;
				requested.push_back(IdOf(mod));
				if (!t.inherited.contains(IdOf(mod))) t.additions.push_back(mod);
			}
			return Refit::Purchases(t.inherited, requested, [](auto id, auto& bill) {
				auto* mod = RE::TESForm::LookupByID(id);
				return mod && Price(mod, bill);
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

	std::string SavedRecipes()
	{
		auto* player = Essence::PlayerActor();
		const auto rank = Conduit::CharacterRank(player);
		auto sources = json::array();
		for (const auto& s : Sources(player)) sources.push_back({ s.token, s.label });
		std::scoped_lock lock(g_recipeLock);
		SyncRecipes();
		return json{ { "recipes", g_recipes }, { "rank", rank },
			{ "budgets", Budgets() }, { "sources", std::move(sources) } }.dump();
	}

	std::string BuildCustom(std::string_view a_recipe)
	{
		std::unique_lock lock(g_buildLock, std::try_to_lock);
		if (!lock.owns_lock() || g_transfer || g_changingInventory) return "A build is already in progress.";
		InventoryChange changing;
		if (a_recipe.size() > 1024) return "Invalid gun recipe.";
		auto request = json::parse(a_recipe, nullptr, false);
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
		if (!capture.empty()) {
			bool saved = false;
			for (const auto& s : Sources(player)) {
				if (s.token != capture) continue;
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
		const std::string baseID = form == WeaponForm::Forearm ? "Arc_Weap_MagitechStaff" : config.ConduitWeapon();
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
			auto* pistol = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>("Eon");
			if (!pistol || !pistol->HasKeywordString("AnimGripPistol") || (g_retypeParts & 7) != 7)
				return "The ARC-7 pistol animation donor is unavailable.";
			spec.typeDonor = "Eon";
			spec.balance = false;
		} else if (form == WeaponForm::SMG) {
			if (!SFCF::Forms::ByEditorID<RE::TESObjectWEAP>("Grendel")) return "The SMG animation donor is unavailable.";
			spec.typeDonor = "Grendel";
			spec.balance = false;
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
		transfer.recipe = recipe;
		if ((source && !Inspect(player, source, &transfer.original).Eligible()) || !QuoteMods(transfer))
			return "Cannot resolve every saved mod or its exact recipe. Nothing spent.";
		if (form == WeaponForm::Sling) {
			const auto old = source && SFCF::DynamicForms::IsDynamic(source) ?
				SFCF::DynamicForms::Data(source) : json::object();
			const bool reuse = old.contains("conduitWeaponForm") &&
				old["conduitWeaponForm"] == static_cast<unsigned>(WeaponForm::Sling);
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
		auto* base = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(a_spec.base);
		if (!base) {
			REX::WARN("[ConduitClone] craft: base '{}' is not a loaded weapon.", a_spec.base);
			return nullptr;
		}
		if (!a_spec.key.empty()) {
			if (auto* existing = SFCF::DynamicForms::Find(kOwner, a_spec.key)) {
				auto* w = existing->As<RE::TESObjectWEAP>();
				if (w) {
					Pin(w);
				}
				return w;
			}
		}
		json payload{ { "base", a_spec.base } };
		if (a_spec.conduitRank != 0) {
			payload["conduitCraftRank"] = a_spec.conduitRank;
		}
		if (std::isfinite(a_spec.conduitCapacity) && a_spec.conduitCapacity > 0.0f) {
			payload["conduitCustomCapacity"] = a_spec.conduitCapacity;
			payload["conduitWeaponForm"] = static_cast<std::uint32_t>(a_spec.weaponForm);
		}
		if (!a_spec.name.empty()) {
			payload["name"] = a_spec.name;
		}
		RE::TESObjectWEAP* donor = nullptr;
		if (!a_spec.typeDonor.empty()) {
			donor = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(a_spec.typeDonor);
			if (!donor) {
				REX::WARN("[ConduitClone] craft: type donor '{}' is not a loaded weapon; type kept.", a_spec.typeDonor);
			} else {
				payload["type"] = a_spec.typeDonor;
			}
		}
		auto* form = SFCF::DynamicForms::Create(kOwner, base, payload, a_spec.key);
		auto* clone = form ? form->As<RE::TESObjectWEAP>() : nullptr;
		if (!clone) {
			REX::WARN("[ConduitClone] craft: Create refused for '{}' (DynamicForms available {}, WEAP supported {}).", a_spec.base,
				SFCF::DynamicForms::Available(), SFCF::DynamicForms::Engine::IsSupported(RE::FormType::kWEAP));
			return nullptr;
		}
		Pin(clone);
		if (a_spec.conduitCapacity > 0 && !ResetCustom(clone, base, false, a_spec.weaponForm == WeaponForm::Sling)) {
			(void)SFCF::DynamicForms::Dispose(clone);
			return nullptr;
		}
		if (!a_spec.name.empty()) {
			SetName(clone, a_spec.name);
		}
		json stats = json::object();
		if (donor) {
			if (AnimKeywords(clone).empty() && !AnimKeywords(donor).empty()) {
				REX::WARN("[ConduitClone] craft: {} has no Anim* keyword slots; the type's animation keywords are not applied (no safe array grow yet).",
					a_spec.base);
			}
			stats = Retype(clone, donor, base, a_spec.balance);
			if (!stats.is_object()) {
				stats = json::object();
			}
		}
		if (a_spec.weaponForm == WeaponForm::Sling && !PistolMods(clone, base, donor, true)) {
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
		REX::INFO("[ConduitClone] craft: {:08X} '{}' from {}{}{}.", IdOf(clone), NameOf(clone), a_spec.base,
			donor ? std::format(", type of {}", a_spec.typeDonor) : std::string{}, stats.empty() ? "" : std::format(", {} stat(s)", stats.size()));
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
		if (!SFCF::DynamicForms::Available()) {
			REX::WARN("[ConduitClone] DynamicForms unavailable: weapon copies off.");
			return;
		}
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
			std::scoped_lock lock(g_recipeLock);
			SyncRecipes(data, true);
		});
		SFCF::MainThread::PostPermanent([] {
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
			if (a_data.contains("conduitCustomCapacity") || a_data.contains("conduitReverted")) {
				auto* base = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(a_data.value("base", std::string{ kBaseEditorID }));
				const bool early = SFCF::DynamicForms::InEarlyRestore();
				if (!ResetCustom(a_form->As<RE::TESObjectWEAP>(), base, early,
				        a_data.value("conduitWeaponForm", 0u) == static_cast<unsigned>(WeaponForm::Sling))) {
					// Do not drop an inventory binding during a partial restore.
					REX::WARN("[ConduitClone] base unavailable for {:08X}, retaining binding.", IdOf(a_form));
					return true;
				}
			}
			if (!SFCF::DynamicForms::InEarlyRestore()) {
				SetName(a_form, a_data.value("name", std::string{}));
				// Keyword edits allocate: late apply only. Stats come from the
				// payload (balanced when crafted), not re-balanced here.
				if (const auto type = a_data.value("type", std::string{}); !type.empty()) {
					auto* donor = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(type);
					auto* base = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(a_data.value("base", std::string{ kBaseEditorID }));
					if (donor && base && GripOf(a_form->As<RE::TESObjectWEAP>()) != GripOf(donor)) {
						(void)Retype(a_form->As<RE::TESObjectWEAP>(), donor, base, false);
					}
					if (type == "Eon" && a_data.value("conduitWeaponForm", 0u) == static_cast<unsigned>(WeaponForm::Sling) &&
					    !PistolMods(a_form->As<RE::TESObjectWEAP>(), base, donor, true))
						REX::WARN("[ConduitClone] ARC-7 {:08X} pistol slots unavailable on restore.", IdOf(a_form));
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
		g_testType = ini.GetString("ConduitClone", "sTestType", "");
		g_retypeParts = static_cast<std::uint32_t>(ini.GetInt("ConduitClone", "iTestRetype", 7));
		g_pin = ini.GetBool("ConduitClone", "bPin", true);
		g_testAll = ini.GetBool("ConduitClone", "bTestAll", false);
		g_testDelay = std::clamp<std::int64_t>(ini.GetInt("ConduitClone", "iTestDelay", 10), 1, 600);
		if (g_test) {
			REX::INFO("[ConduitClone] TEST mode: clones {} 10 s after the player is in a cell.", kBaseEditorID);
			SFCF::MainThread::PostPermanent([]() { Tick(); }, "ConduitClone");
		}
	}
}
