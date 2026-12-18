#pragma once

#include <cstdint>

// Bootstrap entry points for the gameplay modules compiled into this DLL.
// Each module still has its own INI, Papyrus scripts, and ESM; they just
// share one SFSEPlugin_Load so the game only maps a single plugin.

namespace ARC
{
	void RegisterPapyrus();
	void OnDataLoaded();
	void HandleSFSEMessage(std::uint32_t a_type, void* a_data);
}

namespace EI
{
	void OnDataLoaded();
}

namespace SWP
{
	void RegisterPapyrus();
	void OnDataLoaded();
	void HandleSFSEMessage(std::uint32_t a_type, void* a_data);
}

// GPU liquid primitive: occupancy volume, emit/splash natives, depth hook.
namespace FLP
{
	void RegisterPapyrus();
	void OnDataLoaded();
	void HandleSFSEMessage(std::uint32_t a_type, void* a_data);
}

// Melee finishing blows become SetUnconscious instead of a kill.
namespace MKO
{
	void OnDataLoaded();
}

namespace RE
{
	class Actor;
}

// Opt-in creature riding. Mesh tags (FLP:mount= / Mount_Seat) plus keywords,
// leftover kIsAMount, FormLists, and EditorIDs. See CreatureMount.ini.
namespace CMT
{
	void RegisterPapyrus();
	void OnDataLoaded();
	void HandleSFSEMessage(std::uint32_t a_type, void* a_data);

	[[nodiscard]] bool IsMounted();
	[[nodiscard]] RE::Actor* CurrentMount();
	void Dismount();
}

namespace ARC::Myconidra
{
	// True while the player is tongue-latched / in the maw. CreatureMount
	// refuses to seat a latched player; latch refuses a rider on that
	// Predatrix (serpent-shaped, thorns and tendrils; eel was only the remade
	// base mesh for silhouette).
	[[nodiscard]] bool PlayerIsLatched();
}
