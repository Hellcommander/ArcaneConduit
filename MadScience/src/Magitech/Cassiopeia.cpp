#include "Magitech/Cassiopeia.h"

#include "REX/W32/KERNEL32.h"

namespace Magitech::Cassiopeia
{
	bool ExtenderLoaded()
	{
		return REX::W32::GetModuleHandleA(kExtenderDll) != nullptr;
	}

	bool ContentReady()
	{
		return ExtenderLoaded();
	}
}
