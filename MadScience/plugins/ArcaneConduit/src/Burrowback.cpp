#include "Burrowback.h"

#include "XenoMaster.h"

#include <string>

namespace ARC::Burrowback
{
	namespace
	{
		bool        g_injected{ false };
		std::string g_xmList{ "Arc_FLST_XM_Burrowback" };
		std::string g_speciesEditorID{ "KW_BurrowbackSpecies" };
		std::string g_npcEditorID{ "Arc_NPC_BurrowbackIronfeeder" };
	}

	void Load()
	{
		// Record + XM only — armor / FEED pressure live on race keywords + AI.
	}

	void Init()
	{
		XenoMaster::Inject("Burrowback", g_xmList, g_speciesEditorID, g_npcEditorID, g_injected);
	}
}
