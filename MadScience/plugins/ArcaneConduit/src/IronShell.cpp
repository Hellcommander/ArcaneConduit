#include "XenoMaster.h"
#include "IronShell.h"

#include "Util/FormLookup.h"

#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSListForm.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"

#include "REX/LOG.h"

#include <cstdint>
#include <string>

namespace ARC::IronShell
{
	namespace
	{
		bool        g_injected{ false };
		std::string g_xmList{ "Arc_FLST_XM_IronShell" };
		std::string g_speciesEditorID{ "KW_IronShellSpecies" };
		std::string g_npcEditorID{ "Arc_NPC_IronShellGrazer" };

		void InjectXenoMaster()
		{
			XenoMaster::Inject("IronShell", g_xmList, g_speciesEditorID, g_npcEditorID, g_injected);
		}
	}

	void Load()
	{
		// No INI knobs yet — endemic grazer is record + XM only.
	}

	void Init()
	{
		InjectXenoMaster();
	}
}
