#pragma once

namespace EI
{
	struct InterceptConfig;

	namespace Hook
	{
		// Installs the intercept tick by swapping MissileProjectile's
		// UpdateImpl vtable entry. The vtable address comes from the Address
		// Library, so there is no byte pattern to go stale and no hand-written
		// offset to be wrong.
		bool Install(const InterceptConfig& a_cfg);

		bool InstallGrafts();
        void Uninstall();
	}
}
