#pragma once

#include "PowerTypes.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace SWP
{
	// Global runtime configuration, loaded once from ShipWeaponPowers.ini.
	class Config
	{
	public:
		static Config& Get();

		void Load();

		[[nodiscard]] bool Enabled() const noexcept { return _enabled; }
		void               ForceDisable() noexcept { _enabled = false; }
		[[nodiscard]] bool ReplaceNormalFire() const noexcept { return _replaceNormalFire; }
		[[nodiscard]] bool RequireArcaneConduit() const noexcept { return _requireArcaneConduit; }
		[[nodiscard]] bool DrainEssence() const noexcept { return _drainEssence; }
		[[nodiscard]] float DefaultEssenceCost() const noexcept { return _defaultEssenceCost; }
		[[nodiscard]] float LowHullBonusChance() const noexcept { return _lowHullBonusChance; }
		[[nodiscard]] const ScalingConfig& Scaling() const noexcept { return _scaling; }
		[[nodiscard]] const RequirementsConfig& Requirements() const noexcept { return _requirements; }
		[[nodiscard]] const PerkIntegrationConfig& PerkIntegration() const noexcept { return _perkIntegration; }
		[[nodiscard]] const BiometalConfig&        Biometal() const noexcept { return _biometal; }
		[[nodiscard]] const OrganRuntimeConfig&    Organs() const noexcept { return _organs; }
		[[nodiscard]] const AetherConfig&          Aether() const noexcept { return _aether; }
		[[nodiscard]] const WeaponCompilerConfig&  WeaponCompiler() const noexcept { return _compiler; }
		[[nodiscard]] const TranscendenceConfig&   Transcendence() const noexcept { return _transcendence; }
		[[nodiscard]] const NovaDriftOptionConfig& NovaDriftOption() const noexcept { return _novaDrift; }
		[[nodiscard]] const EggChamberConfig&      EggChamber() const noexcept { return _eggs; }
		[[nodiscard]] const VoidSquidConfig&       VoidSquid() const noexcept { return _voidSquid; }
		[[nodiscard]] const ArmorConfig&           Armor() const noexcept { return _armor; }
		[[nodiscard]] const MutagenConfig&         Mutagen() const noexcept { return _mutagen; }
		[[nodiscard]] const ResizeConfig&          Resize() const noexcept { return _resize; }
		[[nodiscard]] const ShipCastConfig&        ShipCast() const noexcept { return _shipCast; }
		[[nodiscard]] const SwallowConfig&         Swallow() const noexcept { return _swallow; }
		[[nodiscard]] const SpineConfig&           Spine() const noexcept { return _spine; }
		[[nodiscard]] const ShieldConfig&          Shield() const noexcept { return _shield; }
		[[nodiscard]] const NovaDriftOptionConfig& NovaDrift() const noexcept { return _novaDrift; }

		[[nodiscard]] std::uint32_t GunnerBonusPerkID() const noexcept { return _gunnerBonusPerkID; }
		[[nodiscard]] const std::string& GunnerSkillEditorID() const noexcept { return _gunnerSkillEditorID; }
		[[nodiscard]] const std::string& FireHookSignature() const noexcept { return _fireHookSignature; }
		[[nodiscard]] bool UseWeaponFiredEventFallback() const noexcept { return _useWeaponFiredEventFallback; }
		[[nodiscard]] bool FireHookProbe() const noexcept { return _fireHookProbe; }
		[[nodiscard]] std::uint64_t FireHookID() const noexcept { return _fireHookID; }

		[[nodiscard]] std::optional<WeaponBinding> BindingFor(std::uint32_t a_weaponFormID) const;
		[[nodiscard]] const std::unordered_map<std::uint32_t, WeaponBinding>& Bindings() const noexcept { return _bindings; }
		[[nodiscard]] std::optional<std::pair<std::uint32_t, WeaponBinding>> FirstBinding() const;
		[[nodiscard]] std::size_t BindingCount() const noexcept { return _bindings.size(); }

	private:
		bool          _enabled{ false };
		bool          _replaceNormalFire{ false };
		bool          _requireArcaneConduit{ true };
		bool          _drainEssence{ true };
		float         _defaultEssenceCost{ 0.0f };
		float         _lowHullBonusChance{ 0.0f };
		std::uint32_t _gunnerBonusPerkID{ 0 };
		std::string   _gunnerSkillEditorID;
		std::string   _fireHookSignature;
		bool          _useWeaponFiredEventFallback{ true };
		bool          _fireHookProbe{ false };
		std::uint64_t _fireHookID{ 105260 };
		ScalingConfig _scaling;
		RequirementsConfig _requirements;
		PerkIntegrationConfig _perkIntegration;
		BiometalConfig        _biometal;
		OrganRuntimeConfig    _organs;
		AetherConfig          _aether;
		WeaponCompilerConfig  _compiler;
		TranscendenceConfig   _transcendence;
		NovaDriftOptionConfig _novaDrift;
		EggChamberConfig      _eggs;
		VoidSquidConfig       _voidSquid;
		ArmorConfig           _armor;
		MutagenConfig         _mutagen;
		ResizeConfig          _resize;
		ShipCastConfig        _shipCast;
		SwallowConfig         _swallow;
		SpineConfig           _spine;
		ShieldConfig          _shield;

		std::unordered_map<std::uint32_t, WeaponBinding> _bindings;
	};
}
