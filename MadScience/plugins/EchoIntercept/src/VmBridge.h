#pragma once

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace EI::VmBridge
{
	// True when the Papyrus bridge script is loaded and callable.
	[[nodiscard]] bool Available();

	// Casts the orb spell from a_source at a_target, blamed on a_blame.
	//
	// This goes through Papyrus rather than a native projectile-launch call
	// because Spell.RemoteCast is a documented, version-stable entry point,
	// whereas the engine's Projectile::Launch has no published address.
	//
	// The call is queued on the Papyrus VM, so the orb appears a frame or two
	// later. Nothing here depends on getting the new projectile back: orbs are
	// recognised on their own update tick by their base projectile form.
	bool ConjureOrb(RE::SpellItem* a_orbSpell, RE::TESObjectREFR* a_source, RE::Actor* a_blame, RE::TESObjectREFR* a_target);
}
