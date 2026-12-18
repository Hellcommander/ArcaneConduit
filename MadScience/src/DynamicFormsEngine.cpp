#include "DynamicFormsEngine.h"

#include "DynamicFormsCopiers.h"

#include "RE/A/AlchemyItem.h"
#include "RE/M/MagicItem.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESFullName.h"
#include "RE/T/TESWeightForm.h"

#include "REL/ID.h"
#include "REX/LOG.h"

#include <cstddef>
#include <format>
#include <array>
#include <functional>
#include <unordered_map>
#include <utility>

// Engine side of SFCF::DynamicForms, Starfield 1.16.244.
// Mapped 2026-12-09 from the Ghidra project (tools/re/out/dynforms-*.txt):
//   46389  CreateFormByType(u8 type, u32 id) -> factories[type]->Create(id).
//          id 0: the TESForm ctor takes a fresh 0xFF id (allocator 38385) and
//          inserts the form into the FormID map, unless TESDataHandler+0x1805
//          (loading) is set, in which case the id stays 0.
//          id != 0: Create calls SetFormID(id, 1, 0, 1, 1) (47447).
//   38388  MarkCreatedIDUsed(unused, u32 id): sets the id's 2-bit state in the
//          created-id bitmap (*0x5E60E98) so the allocator skips it.
//   936240 factory table IFormFactory*[0xDC] indexed by FormType.
//   TESForm vtable slot 0x49 = Copy(src). For MagicItem (44527) it is a deep
//   copy: base components (name, model, keywords, ...), the ALCH data block,
//   and a fresh allocation per EffectItem. Copies never share effect memory
//   with the base.
//   BGSMod::Attachment::Mod (OMOD) does not override Copy: its slot 0x49 is
//   the shared empty stub (35606, "ret 0"; read by the Mod Assembly session
//   2026-12-10). A cloned OMOD is therefore the factory default (no
//   properties, no attach point, no target name) and its owner fills it.
// Save identity (tools/re/out/dynforms-load-*.txt, mapped 2026-12-10):
//   Every created id in a save is listed in the FormIDMap block with a
//   12-byte key (written 0x180BBC0, read 0x180C360). On load, a saved id
//   whose key this session does not know gets a fresh id and a remap, and
//   every created RefID read afterwards (inventories included) follows it.
//   Runtime ids get a random key at their first save, so after a relaunch
//   the key is unknown and items of our forms resolve to an empty id.
//   126719 RegisterKey(void** db, u32 id, u32 key[3]); db root is
//   *(126578() + 0x8B0). We register a fixed key per id at creation and
//   again before a load, so the saved key always matches and no remap is
//   made. Allocator range: *(883340) + 0x13FE28 (lo) / + 0x13FE2C (hi, the
//   last id made during data load); ids at or below hi are remapped anyway.
// TESNPC (mapped 2026-12-14, tools/re/out/elin-npc-copy*.txt, elin-acbs-copy.txt):
//   slot 0x49 = 0xCD6940 (68110), a deep copy of every component (actor base
//   data, race, skin, keywords, spells, perks, AI, inventory, face). It returns
//   at once unless the source's form type byte (+0x2E) is NPC_ (0x32).
//   TESActorBaseData sits at +0xE8; its ACBS block at +0xF0: flags u32, xp
//   offset, level (+0xF6), calc min, calc max, disposition, template flags.
//   The engine's own duplicate (0xCDADA0) instead makes a template-driven copy
//   that takes its stats from the source, so it cannot carry its own level.
//   NPC copies here are session-only (CloneTemporary): no save key, no change
//   record. Untested: what a save made while such a copy is placed loads as.
// The engine does NOT save these forms' data (TESForm::SaveGame writes flags
// only; BGSCreatedObjectManager only holds entries from its own load path),
// so DynamicForms persists and rebuilds them.

namespace SFCF::DynamicForms::Engine
{
	namespace
	{
		using CreateByType_t = RE::TESForm* (*)(std::uint8_t, std::uint32_t);
		using MarkUsed_t = void (*)(void*, std::uint32_t);
		using Copy_t = void (*)(RE::TESForm*, RE::TESForm*);
		using KeyRoot_t = std::uintptr_t (*)();
		using RegisterKey_t = void (*)(void**, std::uint32_t, const std::uint32_t*);

		constexpr std::size_t   kKeyDbOffset = 0x8B0;
		constexpr std::size_t   kAllocHi = 0x13FE2C;
		constexpr std::uint32_t kKeyTag = 0x53464346;   // 'SFCF'
		constexpr std::uint32_t kKeyTag2 = 0x44594E46;  // 'DYNF'

		constexpr std::size_t kCopySlot = 0x49;
		constexpr std::size_t kLoadingFlag = 0x1805;  // TESDataHandler byte
		constexpr std::size_t kFactoryCount = 0xDC;

		CreateByType_t g_create{ nullptr };
		MarkUsed_t     g_markUsed{ nullptr };
		void**         g_factories{ nullptr };
		KeyRoot_t      g_keyRoot{ nullptr };
		RegisterKey_t  g_registerKey{ nullptr };
		void**         g_allocator{ nullptr };
		bool           g_probed{ false };
		bool           g_ok{ false };
		std::string    g_why;

		bool g_omod{ false };  // OMOD factory present
		bool g_npc{ false };   // NPC_ factory present (session-only copies)

		// TESForm vtable slot 0x49 of every class without its own Copy
		// (1.16.244: 0x2B56D0, ID 35606). A form whose slot differs has a
		// real Copy; 53 of 235 TESForm classes do.
		constexpr std::uint64_t kCopyStubID = 35606;
		std::uintptr_t          g_copyStub{ 0 };

		// Types with an engine Copy that DynamicForms may persist, besides
		// ALCH/SPEL (2026-12-15 type expansion, scan of the 1.16.244 exe):
		// MagicItems (ENCH, SCRL, INGR), EffectSetting, armour, recipes.
		// Each needs its factory; the template's own Copy slot is checked at
		// Clone time as well.
		constexpr std::array kCopyTypes{ RE::FormType::kALCH, RE::FormType::kSPEL, RE::FormType::kMGEF,
			RE::FormType::kENCH, RE::FormType::kSCRL, RE::FormType::kINGR, RE::FormType::kARMO, RE::FormType::kCOBJ };
		std::array<bool, kFactoryCount> g_factory{};

		// Field copiers for stub types (PROJ, EXPL, HAZD, KYWD ...), registered
		// by the owner that knows the layout. The engine's Copy is a no-op there.
		std::unordered_map<std::uint8_t, CheckedCopier> g_copiers;

		[[nodiscard]] bool FactoryFor(RE::FormType a_type)
		{
			const auto t = std::to_underlying(a_type);
			return t < kFactoryCount && g_factory[t];
		}

		// True when the form's class has a real Copy in slot 0x49. Without the
		// stub address the known list decides.
		[[nodiscard]] bool HasEngineCopy(const RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}
			if (g_copyStub) {
				auto** vtbl = *reinterpret_cast<void** const*>(a_form);
				return reinterpret_cast<std::uintptr_t>(vtbl[kCopySlot]) != g_copyStub;
			}
			const auto t = a_form->GetFormType();
			return t == RE::FormType::kALCH || t == RE::FormType::kSPEL || t == RE::FormType::kNPC_;
		}

		// Only types whose Copy was read in the decompile are allowed.
		// ALCH: virtual Copy fills the form. OMOD: Copy is an empty stub, so
		// nothing is copied and the owner's ApplyFn writes every field.
		[[nodiscard]] bool Supported(RE::FormType a_type)
		{
			// SPEL (2026-12-15, Arcane Conduit runtime spells, owner "ArcSpells"):
			// SpellItem's primary vtable 0x4B21010 has the same MagicItem deep
			// Copy in slot 0x49 (0x4FB890, ID 44527) as ALCH.
			if (a_type == RE::FormType::kOMOD) {
				return g_omod;
			}
			if (g_copiers.contains(std::to_underlying(a_type))) {
				return FactoryFor(a_type);
			}
			for (const auto t : kCopyTypes) {
				if (t == a_type) {
					return FactoryFor(a_type);
				}
			}
			return false;
		}

		template <class Base, class Derived>
		[[nodiscard]] std::ptrdiff_t BaseOffset()
		{
			// Any non-null address works; nothing is dereferenced.
			alignas(Derived) static std::byte probe[sizeof(Derived)];
			auto* d = reinterpret_cast<Derived*>(probe);
			return reinterpret_cast<std::byte*>(static_cast<Base*>(d)) - probe;
		}

		// RTTI of 1.16.244 (complete object locators of AlchemyItem's
		// vtables): TESFullName +0xE8, TESWeightForm +0x180. The effect array
		// is at +0x128 (MagicItem::Copy). CommonLibSF's offset comments are
		// stale; the compiled layout must still match these.
		[[nodiscard]] bool LayoutMatches(std::string& a_why)
		{
			const auto name = BaseOffset<RE::TESFullName, RE::AlchemyItem>();
			const auto weight = BaseOffset<RE::TESWeightForm, RE::AlchemyItem>();
			const auto effects = static_cast<std::ptrdiff_t>(offsetof(RE::MagicItem, listOfEffects));
			if (name != 0xE8 || weight != 0x180 || effects != 0x128) {
				a_why = std::format("AlchemyItem layout differs from 1.16.244 RTTI (fullName {:#x}/0xE8, weight {:#x}/0x180, effects {:#x}/0x128)",
					name, weight, effects);
				return false;
			}
			// SpellItem (RTTI of 1.16.244): TESFullName +0xE8, effects +0x128 (MagicItem).
			const auto spellName = BaseOffset<RE::TESFullName, RE::SpellItem>();
			if (spellName != 0xE8) {
				a_why = std::format("SpellItem layout differs from 1.16.244 RTTI (fullName {:#x}/0xE8)", spellName);
				return false;
			}
			return true;
		}

		[[nodiscard]] bool Loading()
		{
			auto* dh = RE::TESDataHandler::GetSingleton();
			return !dh || reinterpret_cast<const std::uint8_t*>(dh)[kLoadingFlag] != 0;
		}

		// False only when a registered copier refused (layout check failed).
		[[nodiscard]] bool CopyVirtual(RE::TESForm* a_to, RE::TESForm* a_from)
		{
			if (const auto it = g_copiers.find(std::to_underlying(a_to->GetFormType())); it != g_copiers.end()) {
				return it->second(a_to, a_from);
			}
			if (!HasEngineCopy(a_to)) {
				return true;  // OMOD and other stub types: the owner writes every field
			}
			auto** vtbl = *reinterpret_cast<void***>(a_to);
			reinterpret_cast<Copy_t>(vtbl[kCopySlot])(a_to, a_from);
			return true;
		}

		[[nodiscard]] std::uint32_t IdOf(const RE::TESForm* a_form)
		{
			return static_cast<std::uint32_t>(a_form->GetFormID());
		}
	}

	bool Probe(std::string& a_why)
	{
		if (g_probed) {
			a_why = g_why;
			return g_ok;
		}
		g_probed = true;
		if (!LayoutMatches(g_why)) {
			a_why = g_why;
			return false;
		}
		g_create = reinterpret_cast<CreateByType_t>(REL::ID(46389).address());
		g_markUsed = reinterpret_cast<MarkUsed_t>(REL::ID(38388).address());
		g_factories = reinterpret_cast<void**>(REL::ID(936240).address());
		g_keyRoot = reinterpret_cast<KeyRoot_t>(REL::ID(126578).address());
		g_registerKey = reinterpret_cast<RegisterKey_t>(REL::ID(126719).address());
		g_allocator = reinterpret_cast<void**>(REL::ID(883340).address());
		const auto alch = std::to_underlying(RE::FormType::kALCH);
		if (!g_create || !g_markUsed || !g_factories) {
			g_why = "address library ids 46389/38388/936240 missing";
		} else if (alch >= kFactoryCount || !g_factories[alch]) {
			g_why = std::format("no ALCH factory in table (type {:#x})", alch);
		} else {
			g_ok = true;
			const auto omod = std::to_underlying(RE::FormType::kOMOD);
			g_omod = omod < kFactoryCount && g_factories[omod] != nullptr;
			const auto npc = std::to_underlying(RE::FormType::kNPC_);
			g_npc = npc < kFactoryCount && g_factories[npc] != nullptr;
			for (std::size_t t = 0; t < kFactoryCount; ++t) {
				g_factory[t] = g_factories[t] != nullptr;
			}
			if (const auto stub = REL::ID(kCopyStubID).address()) {
				g_copyStub = stub;
			} else {
				REX::WARN("[DynamicForms] engine: Copy stub id {} missing; only ALCH/SPEL/NPC_ count as copyable.", kCopyStubID);
			}
			std::string types;
			for (const auto t : kCopyTypes) {
				if (FactoryFor(t)) {
					types += std::format("{}{:#x}", types.empty() ? "" : " ", std::to_underlying(t));
				}
			}
			REX::INFO("[DynamicForms] engine: persistent types with engine Copy: {}; Copy stub {:#x}.", types, g_copyStub);
			Copiers::Install();  // PROJ (layout-checked on its first template)
			if (!g_omod) {
				REX::WARN("[DynamicForms] engine: no OMOD factory (type {:#x}); object mods stay unsupported.", omod);
			}
			REX::INFO("[DynamicForms] engine: create {:X}, mark {:X}, ALCH factory {:X}, layout ok.",
				reinterpret_cast<std::uintptr_t>(g_create), reinterpret_cast<std::uintptr_t>(g_markUsed),
				reinterpret_cast<std::uintptr_t>(g_factories[alch]));
		}
		a_why = g_why;
		return g_ok;
	}

	void RegisterCopier(RE::FormType a_type, Copier a_copier)
	{
		if (!a_copier) {
			RegisterCheckedCopier(a_type, {});
			return;
		}
		RegisterCheckedCopier(a_type, [fn = std::move(a_copier)](RE::TESForm* a_to, RE::TESForm* a_from) {
			fn(a_to, a_from);
			return true;
		});
	}

	void RegisterCheckedCopier(RE::FormType a_type, CheckedCopier a_copier)
	{
		const auto t = std::to_underlying(a_type);
		if (a_copier) {
			g_copiers[t] = std::move(a_copier);
		} else {
			g_copiers.erase(t);
		}
		REX::INFO("[DynamicForms] engine: copier for type {:#x} {}.", t, g_copiers.contains(t) ? "registered" : "removed");
	}

	bool IsSupported(RE::FormType a_type)
	{
		return g_ok && Supported(a_type);
	}

	RE::TESForm* CreateEmpty(RE::FormType a_type, std::uint32_t a_wantedID)
	{
		if (!g_ok || !FactoryFor(a_type)) return nullptr;
		if (a_wantedID != 0) {
			if ((a_wantedID >> 24) != 0xFF || (a_wantedID & 0x00FFFFFFu) < 0x800) {
				REX::WARN("[DynamicForms] {:08X} is not a created id.", a_wantedID);
				return nullptr;
			}
			if (RE::TESForm::LookupByID(a_wantedID)) {
				REX::WARN("[DynamicForms] {:08X} is already taken.", a_wantedID);
				return nullptr;
			}
			// Claim it before Create so nothing else is handed this id.
			g_markUsed(nullptr, a_wantedID);
		} else if (Loading()) {
			// The ctor leaves the id at 0 while the data handler is loading.
			REX::WARN("[DynamicForms] create refused while loading.");
			return nullptr;
		}

		const auto type = static_cast<std::uint8_t>(std::to_underlying(a_type));
		auto*      form = g_create(type, a_wantedID);
		if (!form) {
			return nullptr;
		}
		const auto id = IdOf(form);
		if ((id >> 24) != 0xFF || (a_wantedID != 0 && id != a_wantedID)) {
			// Never registered (or registered elsewhere): unusable. Leaked on
			// purpose; freeing a half-registered form is worse.
			REX::WARN("[DynamicForms] created form got id {:08X} (wanted {:08X}); not used.", id, a_wantedID);
			return nullptr;
		}
		(void)RegisterKey(id);
		return form;
	}

	RE::TESForm* Clone(RE::TESForm* a_base, std::uint32_t a_wantedID)
	{
		if (!g_ok || !a_base || !Supported(a_base->GetFormType())) {
			return nullptr;
		}
		if (const auto type = a_base->GetFormType(); type != RE::FormType::kOMOD &&
		    !g_copiers.contains(std::to_underlying(type)) && !HasEngineCopy(a_base)) {
			REX::WARN("[DynamicForms] {:08X}: its class has no engine Copy (type {:#x}); not cloned.",
				static_cast<std::uint32_t>(a_base->GetFormID()), std::to_underlying(type));
			return nullptr;
		}
		auto* form = CreateEmpty(a_base->GetFormType(), a_wantedID);
		if (!form) return nullptr;
		const auto id = IdOf(form);
		if (!CopyVirtual(form, a_base)) {
			// Leaked like the id-mismatch case above: a half-filled created form
			// must not be handed out, and there is no safe free for it.
			REX::WARN("[DynamicForms] copier refused {:08X} -> {:08X}; not used.", IdOf(a_base), id);
			return nullptr;
		}
		if (IdOf(form) != id) {
			REX::WARN("[DynamicForms] Copy changed {:08X} to {:08X}; not used.", id, IdOf(form));
			return nullptr;
		}
		return form;
	}

	RE::TESForm* CloneTemporary(RE::TESForm* a_base)
	{
		if (!g_ok || !g_npc || !a_base || a_base->GetFormType() != RE::FormType::kNPC_) {
			return nullptr;
		}
		if (Loading()) {
			REX::WARN("[DynamicForms] temporary create refused while loading.");
			return nullptr;
		}
		const auto type = static_cast<std::uint8_t>(std::to_underlying(RE::FormType::kNPC_));
		auto*      form = g_create(type, 0);
		if (!form) {
			return nullptr;
		}
		const auto id = IdOf(form);
		if ((id >> 24) != 0xFF) {
			REX::WARN("[DynamicForms] temporary NPC got id {:08X}; not used.", id);
			return nullptr;
		}
		(void)CopyVirtual(form, a_base);
		if (IdOf(form) != id) {
			REX::WARN("[DynamicForms] NPC Copy changed {:08X} to {:08X}; not used.", id, IdOf(form));
			return nullptr;
		}
		return form;
	}

	bool CopyInto(RE::TESForm* a_to, RE::TESForm* a_from)
	{
		if (!g_ok || !a_to || !a_from || a_to == a_from || a_to->GetFormType() != a_from->GetFormType() ||
			!Supported(a_to->GetFormType())) {
			return false;
		}
		const auto id = IdOf(a_to);
		const bool copied = CopyVirtual(a_to, a_from);
		return copied && IdOf(a_to) == id;
	}

	// TESForm vtable slot 0x17 = AddChange (0x5DF840 / 47415, forwards to
	// 0x5DF680(form, flags, 0, 0)). A change record for a created id makes
	// the save loader create a blank form of that type with that id before
	// inventories resolve (0x181B8E0), so copies in inventories survive a
	// cold load; Restore then rewrites its data.
	void MarkChanged(RE::TESForm* a_form)
	{
		if (!g_ok || !a_form) {
			return;
		}
		using AddChange_t = bool (*)(RE::TESForm*, std::uint32_t);
		auto** vtbl = *reinterpret_cast<void***>(a_form);
		reinterpret_cast<AddChange_t>(vtbl[0x17])(a_form, 1u);
	}

	void MarkUsed(std::uint32_t a_id)
	{
		if (g_ok && (a_id >> 24) == 0xFF) {
			g_markUsed(nullptr, a_id);
		}
	}

	bool RegisterKey(std::uint32_t a_id)
	{
		if (!g_ok || !g_keyRoot || !g_registerKey || (a_id >> 24) != 0xFF) {
			return false;
		}
		const auto root = g_keyRoot();
		if (!root) {
			return false;
		}
		void* db = *reinterpret_cast<void**>(root + kKeyDbOffset);
		if (!db) {
			return false;
		}
		// 12 bytes are read; 16 are passed so an 8+4 read stays in bounds.
		const std::uint32_t key[4]{ kKeyTag, a_id, kKeyTag2, 0 };
		g_registerKey(&db, a_id, key);
		return true;
	}

	std::uint32_t DataLoadHighID()
	{
		if (!g_allocator || !*g_allocator) {
			return 0;
		}
		return *reinterpret_cast<const std::uint32_t*>(static_cast<const std::byte*>(*g_allocator) + kAllocHi);
	}
}
