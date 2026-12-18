#pragma once

#include <string_view>

namespace Magitech::UnifyingForce
{
	inline constexpr auto kMasterFile = "UnifyingForce.esm";
	inline constexpr auto kExtenderDll = "TheUnifyingForcePapyrusExtender.dll";

	// Nexus 16053 v2.1 (1.16.244+). Optional overlay — MadScience streams
	// from FLP_* without this. When loaded, their SPELs map onto GPU liquid;
	// MoveToCross / SetSlowTime / saber throw stay in their extender.
	[[nodiscard]] bool MasterLoaded();
	[[nodiscard]] bool ExtenderLoaded();
	[[nodiscard]] bool ContentReady();

	// Optional first-person look patch for extender v2.1: GetLookPoint keeps
	// camera pitch instead of actor yaw. Off leaves their DLL vanilla.
	[[nodiscard]] bool InstallFirstPersonLookFix();
}
