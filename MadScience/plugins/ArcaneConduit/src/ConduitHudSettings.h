#pragma once

#include "Util/Ini.h"

namespace ARC
{
	struct ConduitHudSettings
	{
		bool modifierPreview;
		bool templateDetails;
		bool controlsHint;

		// Read once per game session. Polling input must not touch disk.
		[[nodiscard]] static const ConduitHudSettings& Get()
		{
			static const auto settings = [] {
				const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
				return ConduitHudSettings{
					ini.GetBool("ConduitHUD", "bModifierPreview", true),
					ini.GetBool("ConduitHUD", "bTemplateDetails", true),
					ini.GetBool("ConduitHUD", "bControlsHint", true)
				};
			}();
			return settings;
		}
	};
}
