#pragma once

#include <cstdint>

namespace ARC::Persistence
{
	// TESLoadGameEvent + SaveLoadEvent sinks. SFSE has the save/load
	// message enum but no SerializationInterface, so layouts ride in
	// %LOCALAPPDATA%/ArcaneConduit/Saves/{playerID}/ rather than a cosave.
	void Install();

	void HandleSFSEMessage(std::uint32_t a_type, void* a_data);
}
