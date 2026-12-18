#include "FriendlyFire.h"

#include "Config.h"
#include "Hooks.h"

#include "REX/LOG.h"

namespace FFR
{
	void OnDataLoaded()
	{
		static bool done = false;
		if (done) {
			return;
		}
		done = true;

		auto& config = Config::Get();
		config.Load();
		if (!config.S().enabled) {
			REX::INFO("[FriendlyFire] disabled in FriendlyFire.ini; vanilla friendly-fire rules.");
			return;
		}
		Hooks::Install();
	}
}
