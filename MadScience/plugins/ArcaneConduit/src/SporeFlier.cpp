#include "XenoMaster.h"
#include "SporeFlier.h"

#include "Util/FormLookup.h"

#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSListForm.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"

#include "REX/LOG.h"

#include <cstdint>
#include <string>

namespace ARC::SporeFlier
{
	namespace
	{
		bool        g_injected{ false };
		std::string g_xmList{ "Arc_FLST_XM_SporeFlier" };
		std::string g_speciesEditorID{ "KW_SporeFlierSpecies" };
		std::string g_npcEditorID{ "Arc_NPC_SporeFlier" };

		void InjectXenoMaster()
		{
			XenoMaster::Inject("SporeFlier", g_xmList, g_speciesEditorID, g_npcEditorID, g_injected);
		}
	}

	void Load()
	{
	}

	void Init()
	{
		InjectXenoMaster();
	}
}
