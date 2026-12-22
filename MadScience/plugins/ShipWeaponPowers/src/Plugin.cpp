#include "Config.h"
#include "ResourceDrain.h"
#include "NovaDriftOption.h"
#include "ShipEntity.h"
#include "ShipTriggers.h"
#include "Transcendence.h"
#include "VoidSquid.h"
#include "VmBridge.h"

#include "Magitech/Conduit.h"

#include "Util/Memory.h"

#include "REX/LOG.h"
#include "SFSE/Interfaces.h"

namespace SWP
{
	void RegisterPapyrus()
	{
		VmBridge::Register();
	}

	void OnDataLoaded()
	{
		auto& cfg = Config::Get();
		cfg.Load();
		ResourceDrain::InstallShipPower();

		REX::INFO("ShipWeaponPowers on game version {}", SFCF::Memory::ModuleVersionString());

		if (cfg.Organs().enabled) {
			Transcendence::Load(cfg.Transcendence());
			NovaDriftOption::Load(cfg.NovaDriftOption());
			ShipEntity::Install();
			ShipEntity::Restore();
			VmBridge::Register();
		}
		if (cfg.VoidSquid().enabled) {
			VoidSquid::Install();
			VoidSquid::Restore();
			VmBridge::Register();
		}

		if (!cfg.Enabled()) {
			if (cfg.FireHookProbe() && ShipTriggers::Install()) {
				REX::INFO("ShipWeaponPowers casting disabled; fire-hook probe installed.");
			} else {
				REX::INFO("ShipWeaponPowers disabled in config; nothing installed.");
			}
			return;
		}

		if (cfg.RequireArcaneConduit() && !Magitech::Conduit::ContentReady()) {
			REX::ERROR(
				"ShipWeaponPowers requires {} in the load order (thematic master for "
				"Conduit schools and Arcane Essence). Casting stays off. Enable the ESM "
				"or set RequireArcaneConduit=0.",
				Magitech::Conduit::kMasterFile);
			cfg.ForceDisable();
			if (cfg.FireHookProbe() && ShipTriggers::Install()) {
				REX::INFO("fire-hook probe installed without casting.");
			}
			return;
		}

		if (cfg.DrainEssence() && !Magitech::Conduit::ContentReady()) {
			REX::WARN(
				"DrainEssence=1 but {} is not ready; shots that cost Essence will fail.",
				Magitech::Conduit::kMasterFile);
		} else if (Magitech::Conduit::ContentReady()) {
			REX::INFO(
				"Arcane Conduit master present; ship weapons cast Conduit runes and drain Essence.");
		}

		if (cfg.BindingCount() == 0) {
			REX::WARN("ShipWeaponPowers enabled but [WeaponPowerMap] is empty; nothing to trigger.");
		}

		if (ShipTriggers::Install()) {
			REX::INFO("ship-weapon-fire hook installed.");
		}

		VmBridge::Register();
	}

	void HandleSFSEMessage(std::uint32_t a_type, void* /*a_data*/)
	{
		using MT = SFSE::MessagingInterface;
		switch (a_type) {
		case MT::kPreLoadGame:
			ResourceDrain::ClearParts();
			ShipEntity::Clear();
			VoidSquid::Clear();
			break;
		case MT::kPreSaveGame:
			ShipEntity::Flush();
			VoidSquid::Flush();
			break;
		case MT::kPostLoadGame:
			ShipEntity::Restore();
			VoidSquid::Restore();
			break;		default:
			break;
		}
	}
}
