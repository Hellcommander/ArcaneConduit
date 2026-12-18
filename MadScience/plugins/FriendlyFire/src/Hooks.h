#pragma once

namespace FFR::Hooks
{
	// Byte-checks every site, then writes the hooks. Call once, after Config::Load.
	void Install();
}
