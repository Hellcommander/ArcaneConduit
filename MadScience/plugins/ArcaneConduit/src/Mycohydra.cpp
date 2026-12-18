#include "Mycohydra.h"

#include "XenoMaster.h"

#include <string>

namespace ARC::Mycohydra
{
	// Its combat decisions (the harass cast on the player) are planned on the event bus by
	// XenoBrain (XenoBrain.cpp, AI.Xeno.Plan.Result); this module only registers the species
	// with Xeno Master.
	namespace
	{
		bool        g_injected{ false };
		std::string g_xmList{ "Arc_FLST_XM_Mycohydra" };
		std::string g_speciesEditorID{ "KW_MycohydraSpecies" };
		std::string g_npcEditorID{ "Arc_NPC_MycohydraStrider" };
	}

	void Load()
	{
	}

	void Init()
	{
		XenoMaster::Inject("Mycohydra", g_xmList, g_speciesEditorID, g_npcEditorID, g_injected);
	}
}
