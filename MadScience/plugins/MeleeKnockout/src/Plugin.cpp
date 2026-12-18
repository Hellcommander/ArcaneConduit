#include "Config.h"
#include "Knockout.h"

#include "Util/Memory.h"

#include "REX/LOG.h"

namespace MKO
{
	void OnDataLoaded()
	{
		auto& config = Config::Get();
		config.Load();

		REX::INFO("MeleeKnockout on game version {}", SFCF::Memory::ModuleVersionString());

		if (!config.GetSettings().enabled) {
			REX::INFO("MeleeKnockout disabled in INI; melee stays lethal.");
			return;
		}

		Install();
	}
}
