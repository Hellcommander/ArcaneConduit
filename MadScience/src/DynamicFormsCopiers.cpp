#include "DynamicFormsCopiers.h"

#include "DynamicFormsEngine.h"

#include "RE/B/BGSProjectile.h"
#include "RE/M/MemoryManager.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESFullName.h"
#include "RE/T/TESModel.h"

#include "REX/LOG.h"

#include <Windows.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <string_view>
#include <utility>

namespace SFCF::DynamicForms::Copiers
{
	namespace
	{
		// 1.16.244 offsets inside a BGSProjectile (see the header).
		constexpr std::size_t kFullName = 0xE8;
		constexpr std::size_t kModel = 0xF8;
		constexpr std::size_t kData = 0x130;
		constexpr std::size_t kMuzzleModel = 0x1C8;
		// Three BGSAudio::WwiseSoundHook (PRAS/PRCS/PRDS), 0x30 each: two WwiseGUIDs
		// and two form references, filled by 0x31AA10 from a temp buffer with no
		// allocation or refcount: plain data, safe to copy as bytes. VNAM u32 follows.
		constexpr std::size_t kSounds = 0x1F0;
		constexpr std::size_t kSoundsSize = 3 * 0x30;
		constexpr std::size_t kVnam = 0x280;

		// Vtable rvas (strindex-vtables.txt + RTTI complete object locators).
		constexpr std::uintptr_t kProjFullNameVt = 0x4B79B10;  // BGSProjectile, COL offset 0xE8
		constexpr std::uintptr_t kProjModelVt = 0x4B795F0;     // BGSProjectile, COL offset 0xF8
		constexpr std::uintptr_t kTESModelVt = 0x4B2C210;      // TESModel (member at +0x1C8)

		// Bytes of BGSProjectileData after its two BSFixedStrings (+0x00, +0x08):
		// form pointers (plain, not refcounted), floats, flags, type.
		constexpr std::size_t kDataPlainFrom = 0x10;
		constexpr std::size_t kDataSize = sizeof(RE::BGSProjectileData);
		static_assert(kDataSize == 0x98);

		// BGSExplosion (size 0x1F0). Part vtables from the RTTI complete object
		// locators (offset -> vtable rva); FULL/MODL are inline like PROJ.
		constexpr std::size_t   kExplSize = 0x1F0;
		constexpr std::uintptr_t kExplVt[][2] = {
			{ 0x000, 0x4B74DC0 }, { 0x010, 0x4B74DA8 }, { 0x0E8, 0x4B75250 }, { 0x0F8, 0x4B751D8 },
			{ 0x118, 0x4B752E0 }, { 0x130, 0x4B752C8 }, { 0x138, 0x4B74CF8 },
		};
		constexpr std::size_t kExplEnchant = 0x120;  // ENAM ptr (+0x120), EAMT u16 (+0x12A): 0x120..0x130
		constexpr std::size_t kExplEnchantSize = 0x10;
		constexpr std::size_t kExplImod = 0x140;     // MNAM imagespace-modifier ptr
		constexpr std::size_t kExplData = 0x148;     // DATA block to the end of the form
		constexpr std::size_t kExplDamage = 0x1B0;   // heap-owned DAMA array ptr: never shared

		// BGSHazard (size 0x1B0).
		constexpr std::size_t   kHazdSize = 0x1B0;
		constexpr std::uintptr_t kHazdVt[][2] = {
			{ 0x000, 0x4B75C10 }, { 0x010, 0x4B75BF8 }, { 0x0E8, 0x4B760A0 }, { 0x0F8, 0x4B76028 },
			{ 0x118, 0x4B76178 }, { 0x120, 0x4B76118 },
		};
		constexpr std::size_t kHazdImod = 0x128;        // MNAM imagespace-modifier ptr
		constexpr std::size_t kHazdData = 0x130;        // DNAM block (sound hook, form ptrs, floats)
		constexpr std::size_t kHazdConditions = 0x1A0;     // TESCondition, owned: 0x1A0..0x1B0
		constexpr std::size_t kHazdConditionHead = 0x1A8;  // its item list head (null = no conditions)

		bool g_installed{ false };
		int  g_projLayout{ -1 };  // -1 unchecked, 0 bad, 1 ok
		int  g_explLayout{ -1 };
		int  g_hazdLayout{ -1 };

		[[nodiscard]] std::uintptr_t Image()
		{
			return reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
		}

		template <class T>
		[[nodiscard]] T* At(RE::TESForm* a_form, std::size_t a_offset)
		{
			return reinterpret_cast<T*>(reinterpret_cast<std::byte*>(a_form) + a_offset);
		}

		[[nodiscard]] std::uintptr_t VtAt(RE::TESForm* a_form, std::size_t a_offset)
		{
			return *At<std::uintptr_t>(a_form, a_offset);
		}

		// The layout check on a real, loaded projectile. Once per session.
		[[nodiscard]] bool ProjLayoutOk(RE::TESForm* a_sample)
		{
			if (g_projLayout >= 0) {
				return g_projLayout == 1;
			}
			const auto image = Image();
			const auto name = VtAt(a_sample, kFullName) - image;
			const auto model = VtAt(a_sample, kModel) - image;
			const auto muzzle = VtAt(a_sample, kMuzzleModel) - image;
			const auto* data = At<RE::BGSProjectileData>(a_sample, kData);
			const auto  type = static_cast<std::uint32_t>(std::to_underlying(data->type.get()));
			const bool  vtOk = name == kProjFullNameVt && model == kProjModelVt && muzzle == kTESModelVt;
			// Starfield's loaded missile records can use type zero (including vanilla ship missiles).
			const bool  typeOk = type == 0 || ((type & (type - 1)) == 0 && type <= 0x40);
			const bool  dataOk = std::isfinite(data->speed) && data->speed >= 0.0f && std::isfinite(data->range) &&
			                     data->range >= 0.0f && typeOk;
			g_projLayout = (vtOk && dataOk) ? 1 : 0;
			if (g_projLayout == 1) {
				REX::INFO("[DynamicForms] PROJ layout verified on {:08X}: speed {} range {} type {:#x}.",
					static_cast<std::uint32_t>(a_sample->GetFormID()), data->speed, data->range, type);
			} else {
				REX::WARN("[DynamicForms] PROJ layout check failed on {:08X} (vtables {:#x}/{:#x}/{:#x}, expected {:#x}/{:#x}/{:#x}; speed {} range {} type {:#x}); projectile copies are off.",
					static_cast<std::uint32_t>(a_sample->GetFormID()), name, model, muzzle, kProjFullNameVt, kProjModelVt,
					kTESModelVt, data->speed, data->range, type);
			}
			return g_projLayout == 1;
		}

		void CopyModel(RE::TESModel* a_to, const RE::TESModel* a_from)
		{
			a_to->model = a_from->model;  // BSFixedString assignment (refcounted)
		}

		[[nodiscard]] bool CopyProjectile(RE::TESForm* a_to, RE::TESForm* a_from)
		{
			if (!ProjLayoutOk(a_from)) {
				return false;
			}
			// The new form is a factory default of the same class: its part
			// vtables must already be the right ones too.
			const auto image = Image();
			if (VtAt(a_to, kFullName) - image != kProjFullNameVt || VtAt(a_to, kModel) - image != kProjModelVt) {
				REX::WARN("[DynamicForms] PROJ copy target {:08X} is not laid out like a BGSProjectile; not copied.",
					static_cast<std::uint32_t>(a_to->GetFormID()));
				return false;
			}

			auto* toName = At<RE::TESFullName>(a_to, kFullName);
			auto* fromName = At<RE::TESFullName>(a_from, kFullName);
			toName->fullName = std::string_view{ fromName->fullName };

			CopyModel(At<RE::TESModel>(a_to, kModel), At<RE::TESModel>(a_from, kModel));
			CopyModel(At<RE::TESModel>(a_to, kMuzzleModel), At<RE::TESModel>(a_from, kMuzzleModel));

			auto* to = At<RE::BGSProjectileData>(a_to, kData);
			auto* from = At<RE::BGSProjectileData>(a_from, kData);
			to->unk00 = from->unk00;
			to->unk08 = from->unk08;
			std::memcpy(reinterpret_cast<std::byte*>(to) + kDataPlainFrom,
				reinterpret_cast<const std::byte*>(from) + kDataPlainFrom, kDataSize - kDataPlainFrom);
			std::memcpy(At<std::byte>(a_to, kSounds), At<std::byte>(a_from, kSounds), kSoundsSize);
			*At<std::uint32_t>(a_to, kVnam) = *At<std::uint32_t>(a_from, kVnam);
			return true;
		}

		// Every part vtable of a_form at its RTTI offset; on failure the first
		// mismatch is written to a_why.
		template <std::size_t N>
		[[nodiscard]] bool VtablesMatch(RE::TESForm* a_form, const std::uintptr_t (&a_table)[N][2], std::string& a_why)
		{
			const auto image = Image();
			for (const auto& [offset, rva] : a_table) {
				const auto got = VtAt(a_form, offset) - image;
				if (got != rva) {
					a_why = std::format("vtable at +{:#x} is {:#x}, expected {:#x}", offset, got, rva);
					return false;
				}
			}
			return true;
		}

		template <std::size_t N>
		[[nodiscard]] bool LayoutOk(int& a_state, const char* a_tag, RE::TESForm* a_sample, const std::uintptr_t (&a_table)[N][2])
		{
			if (a_state >= 0) {
				return a_state == 1;
			}
			std::string why;
			a_state = VtablesMatch(a_sample, a_table, why) ? 1 : 0;
			if (a_state == 1) {
				REX::INFO("[DynamicForms] {} layout verified on {:08X} ({} part vtables).", a_tag,
					static_cast<std::uint32_t>(a_sample->GetFormID()), N);
			} else {
				REX::WARN("[DynamicForms] {} layout check failed on {:08X} ({}); {} copies are off.", a_tag,
					static_cast<std::uint32_t>(a_sample->GetFormID()), why, a_tag);
			}
			return a_state == 1;
		}

		template <std::size_t N>
		[[nodiscard]] bool TargetOk(const char* a_tag, RE::TESForm* a_to, const std::uintptr_t (&a_table)[N][2])
		{
			std::string why;
			if (VtablesMatch(a_to, a_table, why)) {
				return true;
			}
			REX::WARN("[DynamicForms] {} copy target {:08X} is not laid out like its template ({}); not copied.", a_tag,
				static_cast<std::uint32_t>(a_to->GetFormID()), why);
			return false;
		}

		void CopyNameAndModel(RE::TESForm* a_to, RE::TESForm* a_from)
		{
			At<RE::TESFullName>(a_to, kFullName)->fullName = std::string_view{ At<RE::TESFullName>(a_from, kFullName)->fullName };
			CopyModel(At<RE::TESModel>(a_to, kModel), At<RE::TESModel>(a_from, kModel));
		}

		void CopyBytes(RE::TESForm* a_to, RE::TESForm* a_from, std::size_t a_from_off, std::size_t a_to_off)
		{
			std::memcpy(At<std::byte>(a_to, a_from_off), At<std::byte>(a_from, a_from_off), a_to_off - a_from_off);
		}

		// FNV-1a over [from, to) of a form, for "same/different" test lines.
		[[nodiscard]] std::uint64_t Hash(RE::TESForm* a_form, std::size_t a_from, std::size_t a_to, std::uint64_t a_h = 1469598103934665603ull)
		{
			const auto* p = At<const std::uint8_t>(a_form, a_from);
			for (std::size_t i = 0; i < a_to - a_from; ++i) {
				a_h = (a_h ^ p[i]) * 1099511628211ull;
			}
			return a_h;
		}

		[[nodiscard]] std::uint32_t IdOf(RE::TESForm* a_form, std::size_t a_offset)
		{
			const auto* f = *At<RE::TESForm*>(a_form, a_offset);
			return f ? static_cast<std::uint32_t>(f->GetFormID()) : 0u;
		}

		// The DAMA list of an explosion (+0x1B0): a 0x10-byte header from the
		// engine heap and 0x18-byte entries (resolved damage-type pointers and
		// a value; nothing inside an entry is owned). Loader 0x452E20, resolver
		// 0x453050; the explosion's destructor frees both blocks through the
		// MemoryManager, so the copy allocates them there too (RE::malloc).
		struct DamageList
		{
			std::uint32_t count;
			std::uint32_t capacity;
			std::byte*    entries;
		};
		static_assert(sizeof(DamageList) == 0x10);
		constexpr std::size_t kDamageEntry = 0x18;

		void CopyDamageTypes(RE::TESForm* a_to, RE::TESForm* a_from)
		{
			const auto* src = *At<DamageList*>(a_from, kExplDamage);
			auto*&      dst = *At<DamageList*>(a_to, kExplDamage);
			if (!src || src->count == 0 || !src->entries) {
				return;  // none: the copy keeps its own (normally null) list
			}
			const auto bytes = static_cast<std::size_t>(src->count) * kDamageEntry;
			if (dst) {
				// A form copied into again: reuse its block when it is big enough.
				if (dst->capacity < src->count || !dst->entries) {
					REX::WARN("[DynamicForms] EXPL {:08X}: damage-type list too small for {} entries; not copied.",
						static_cast<std::uint32_t>(a_to->GetFormID()), src->count);
					return;
				}
				std::memcpy(dst->entries, src->entries, bytes);
				dst->count = src->count;
				return;
			}
			auto* header = static_cast<DamageList*>(RE::malloc(sizeof(DamageList)));
			auto* entries = static_cast<std::byte*>(RE::malloc(bytes));
			if (!header || !entries) {
				if (header) {
					RE::free(header);
				}
				if (entries) {
					RE::free(entries);
				}
				REX::WARN("[DynamicForms] EXPL {:08X}: no memory for {} damage types; the copy has none.",
					static_cast<std::uint32_t>(a_to->GetFormID()), src->count);
				return;
			}
			std::memcpy(entries, src->entries, bytes);
			header->count = src->count;
			header->capacity = src->count;
			header->entries = entries;
			dst = header;
		}

		[[nodiscard]] bool CopyExplosion(RE::TESForm* a_to, RE::TESForm* a_from)
		{
			if (!LayoutOk(g_explLayout, "EXPL", a_from, kExplVt) || !TargetOk("EXPL", a_to, kExplVt)) {
				return false;
			}
			CopyNameAndModel(a_to, a_from);
			CopyBytes(a_to, a_from, kExplEnchant, kExplEnchant + kExplEnchantSize);
			*At<RE::TESForm*>(a_to, kExplImod) = *At<RE::TESForm*>(a_from, kExplImod);
			// DATA except the owned damage-type array: the copy keeps its own
			// (empty) one rather than sharing the template's heap block.
			CopyBytes(a_to, a_from, kExplData, kExplDamage);
			CopyBytes(a_to, a_from, kExplDamage + 8, kExplSize);
			CopyDamageTypes(a_to, a_from);
			return true;
		}

		[[nodiscard]] bool CopyHazard(RE::TESForm* a_to, RE::TESForm* a_from)
		{
			if (!LayoutOk(g_hazdLayout, "HAZD", a_from, kHazdVt) || !TargetOk("HAZD", a_to, kHazdVt)) {
				return false;
			}
			// TESCondition keeps its owned item list at +8 (clear = 0xE46B80
			// walks it and frees 0x40-byte nodes). A template with a list has
			// conditions, which we do not share: refuse rather than drop them.
			if (*At<void*>(a_from, kHazdConditionHead)) {
				REX::WARN("[DynamicForms] HAZD {:08X} has conditions; hazards with conditions are not copied.",
					static_cast<std::uint32_t>(a_from->GetFormID()));
				return false;
			}
			CopyNameAndModel(a_to, a_from);
			*At<RE::TESForm*>(a_to, kHazdImod) = *At<RE::TESForm*>(a_from, kHazdImod);
			CopyBytes(a_to, a_from, kHazdData, kHazdConditions);
			return true;
		}

		[[nodiscard]] const char* ModelOf(RE::TESForm* a_form)
		{
			const auto* m = At<RE::TESModel>(a_form, kModel);
			return m->model.c_str() ? m->model.c_str() : "";
		}
	}

	std::string Describe(RE::TESForm* a_form)
	{
		if (!a_form) {
			return {};
		}
		switch (a_form->GetFormType()) {
		case RE::FormType::kPROJ:
			return DescribeProjectile(a_form);
		case RE::FormType::kEXPL:
			if (!LayoutOk(g_explLayout, "EXPL", a_form, kExplVt)) {
				return {};
			}
			{
				const auto* dl = *At<DamageList*>(a_form, kExplDamage);
				const auto  n = (dl && dl->entries) ? dl->count : 0u;
				return std::format("model '{}' enchant {:08X} imod {:08X} data {:016X} damage types {} [{:016X}]", ModelOf(a_form),
					IdOf(a_form, kExplEnchant), IdOf(a_form, kExplImod),
					Hash(a_form, kExplDamage + 8, kExplSize, Hash(a_form, kExplData, kExplDamage)), n,
					n ? Hash(reinterpret_cast<RE::TESForm*>(dl->entries), 0, n * kDamageEntry) : 0ull);
			}
		case RE::FormType::kHAZD:
			if (!LayoutOk(g_hazdLayout, "HAZD", a_form, kHazdVt)) {
				return {};
			}
			return std::format("model '{}' imod {:08X} data {:016X}", ModelOf(a_form), IdOf(a_form, kHazdImod),
				Hash(a_form, kHazdData, kHazdConditions));
		default:
			return {};
		}
	}

	std::string DescribeProjectile(RE::TESForm* a_form)
	{
		if (!a_form || a_form->GetFormType() != RE::FormType::kPROJ || !ProjLayoutOk(a_form)) {
			return {};
		}
		const auto* d = At<RE::BGSProjectileData>(a_form, kData);
		const auto* m = At<RE::TESModel>(a_form, kModel);
		return std::format("speed {} range {} gravity {} life {} radius {} type {:#x} model '{}'", d->speed, d->range,
			d->gravity, d->lifetime, d->collisionRadius, static_cast<std::uint32_t>(std::to_underlying(d->type.get())),
			m->model.c_str() ? m->model.c_str() : "");
	}

	void Install()
	{
		if (g_installed) {
			return;
		}
		g_installed = true;
		Engine::RegisterCheckedCopier(RE::FormType::kPROJ, &CopyProjectile);
		Engine::RegisterCheckedCopier(RE::FormType::kEXPL, &CopyExplosion);
		Engine::RegisterCheckedCopier(RE::FormType::kHAZD, &CopyHazard);
	}
}
