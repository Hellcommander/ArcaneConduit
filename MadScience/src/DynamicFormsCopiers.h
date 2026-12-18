#pragma once

// Field copiers for form types whose class has only the empty Copy stub in
// TESForm vtable slot 0x49 (2026-12-15). Each copier is registered with
// Engine::RegisterCopier, which makes the type supported by DynamicForms.
//
// PROJ (BGSProjectile), from the 1.16.244 decompile of its Load (vtable slot
// 0x11, 0xA2DB30) and DNAM parser (0xA2EBC0):
//   +0x0E8 TESFullName          +0x0F8 TESModel (MODL)
//   +0x130 BGSProjectileData    (layout = CommonLibSF's struct, 0x98 bytes;
//                                the struct sits 8 bytes later than its header says)
//   +0x1C8 TESModel muzzle flash (NAM1)
//   +0x1F0 / +0x220 / +0x250 WwiseSoundHooks (plain data: GUIDs + form refs, byte-copied), +0x280 VNAM
// The layout is checked on the first template: the vtable pointers at +0xE8
// and +0xF8 must be BGSProjectile's TESFullName / TESModel part vtables and the
// one at +0x1C8 the plain TESModel vtable. Any mismatch disables the copier.
//
// EXPL (BGSExplosion, 0x1F0) and HAZD (BGSHazard, 0x1B0), from their Load
// (0xA07000 / 0xA0A3F0) and data parsers; layouts in the spell DB design §27.
// Both are checked against every part vtable at its RTTI offset.
//   EXPL: +0xE8 FullName, +0xF8 TESModel, +0x120 ENAM ptr + EAMT, +0x140 MNAM,
//         +0x148..+0x1F0 data (form ptrs, sound hook, floats) except +0x1B0,
//         the heap-owned damage-type list, which the copy gets its own copy of.
//   HAZD: +0xE8 FullName, +0xF8 TESModel, +0x128 MNAM, +0x130..+0x1A0 data,
//         +0x1A0 TESCondition (owned): a template with conditions is refused.
// Form pointers in the data blocks are plain (resolved by InitItem, not
// refcounted), so a template that has been loaded copies them as bytes.
#include <string>

namespace RE
{
	class TESForm;
}

namespace SFCF::DynamicForms::Copiers
{
	// "speed S range R gravity G life L radius C type T model M" of a PROJ,
	// read through the verified offsets; empty for other types or when the
	// layout check has not passed. For logs and tests.
	[[nodiscard]] std::string DescribeProjectile(RE::TESForm* a_form);

	// The same for any type with a copier here (PROJ, EXPL, HAZD): a summary
	// that is equal for a form and its copy. Empty for other types.
	[[nodiscard]] std::string Describe(RE::TESForm* a_form);

	// Registers every copier whose engine checks pass. Called once the engine
	// probe has succeeded. Idempotent.
	void Install();
}
