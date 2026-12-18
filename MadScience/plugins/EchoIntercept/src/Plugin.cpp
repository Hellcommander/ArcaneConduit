#include "Config.h"
#include "Hook.h"
#include "Intercept.h"

#include "Util/Memory.h"

#include "REX/LOG.h"

namespace EI
{
	void OnDataLoaded()
	{
		auto& config = Config::Get();
		config.Load();

		REX::INFO("EchoIntercept on game version {}", SFCF::Memory::ModuleVersionString());

		const auto& cfg = config.Settings();
		if (!cfg.enabled) {
			REX::INFO("EchoIntercept disabled in INI; no hooks installed.");
			return;
		}

		if (!config.ResolveForms()) {
			REX::WARN("EchoIntercept content missing; no hooks installed.");
			return;
		}

		if (!Hook::Install(cfg)) {
			REX::WARN("EchoIntercept could not install its intercept tick.");
			return;
		}

		REX::INFO("EchoIntercept armed.");
	}
}
