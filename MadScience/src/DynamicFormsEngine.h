#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace RE
{
	class TESForm;
	enum class FormType;
}

namespace SFCF::DynamicForms::Engine
{
	[[nodiscard]] RE::TESForm* CreateEmpty(RE::FormType type, std::uint32_t wantedID);

	// Resolves and sanity-checks the engine functions. a_why gets the reason
	// on failure. Safe to call more than once.
	[[nodiscard]] bool Probe(std::string& a_why);

	// Field copier for a form type whose class has no engine Copy (TESForm
	// vtable slot 0x49 is the empty stub): copies a_from's data into a_to.
	using Copier = std::function<void(RE::TESForm* a_to, RE::TESForm* a_from)>;

	// Registers (or with an empty fn removes) the copier for a stub type
	// (PROJ, EXPL, HAZD, KYWD ...). The type then becomes supported, if the
	// engine has a factory for it. Call before the first Clone of that type.
	void RegisterCopier(RE::FormType a_type, Copier a_copier);

	// Same, for a copier that can refuse (returns false when, e.g., its
	// layout check fails): Clone then returns null instead of a half-filled
	// form, and CopyInto returns false. Copiers registered with RegisterCopier
	// always count as successful.
	using CheckedCopier = std::function<bool(RE::TESForm* a_to, RE::TESForm* a_from)>;
	void RegisterCheckedCopier(RE::FormType a_type, CheckedCopier a_copier);

	// Whether Clone accepts a template of this type.
	[[nodiscard]] bool IsSupported(RE::FormType a_type);

	// Supported types (2026-12-15): ALCH, SPEL, MGEF, ENCH, SCRL, INGR, ARMO,
	// COBJ (engine Copy; the template's slot 0x49 is checked too), OMOD (no
	// Copy: the new form is the factory default and the caller fills it), and
	// any type with a registered Copier.
	// New form of a_base's type with a_base's data copied in. a_wantedID = 0
	// allocates a fresh created (0xFF) FormID; otherwise that exact ID is
	// used (restore on load) and the call fails if it is taken.
	[[nodiscard]] RE::TESForm* Clone(RE::TESForm* a_base, std::uint32_t a_wantedID);

	// Session-only copy of an NPC_ (engine deep Copy). No save key and no
	// change record: the copy is not meant to outlive the session, and callers
	// must not let anything they save point at it. Nullptr for other types.
	[[nodiscard]] RE::TESForm* CloneTemporary(RE::TESForm* a_base);

	// Copies a_from's data into an existing form (reuse of a parked form).
	[[nodiscard]] bool CopyInto(RE::TESForm* a_to, RE::TESForm* a_from);

	// Marks a created (0xFF) id as taken in the engine's allocator bitmap.
	void MarkUsed(std::uint32_t a_id);

	// Registers a change record (AddChange) so the save keeps the id.
	void MarkChanged(RE::TESForm* a_form);

	// Gives a created id its fixed save key, so a save that lists the id is
	// matched to it on load and not remapped to a fresh id. Idempotent.
	bool RegisterKey(std::uint32_t a_id);

	// Last created id handed out during data load. Runtime ids must be above
	// it: the save loader remaps ids at or below it regardless of the key.
	[[nodiscard]] std::uint32_t DataLoadHighID();
}
