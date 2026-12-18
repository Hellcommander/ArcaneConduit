#pragma once

#include <string_view>

namespace Magitech
{
	// True when a plugin file is in the compiled load order (esm/esp/esl).
	[[nodiscard]] bool PluginLoaded(std::string_view a_fileName);
}
