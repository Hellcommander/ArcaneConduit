#pragma once

#include <string_view>

namespace Magitech::Cassiopeia
{
	inline constexpr auto kExtenderDll = "CassiopeiaPapyrusExtender.dll";
	inline constexpr auto kScript = "CassiopeiaPapyrusExtender";

	// Nexus 10896 v9.8 (2026-08-29). Optional Papyrus toolkit — GetCrosshairRef,
	// GetMagicEffects, IsInFirstPerson, FirstThirdPersonSwitch, PauseAnimations.
	// MadScience does not rebind those natives. Native FLP_* streams work
	// without this; custom Papyrus may Import the script when the mod is loaded.
	[[nodiscard]] bool ExtenderLoaded();
	[[nodiscard]] bool ContentReady();
}
