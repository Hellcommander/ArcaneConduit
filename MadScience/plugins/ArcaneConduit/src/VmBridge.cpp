#include "Possess.h"
#include "Aetherguard.h"
#include "DynamicFormsRefs.h"
#include "VmBridge.h"
#include "ChainLease.h"
#include "WeaveVisual.h"
#include "PassiveStats.h"
#include "FusionLook.h"
#include "TriggerPower.h"
#include "VolatileCorpse.h"
#include "PrimingResidue.h"
#include "SurfaceRide.h"
#include "SummonActors.h"

#include "Air.h"
#include "Anchorage.h"
#include "NativeCast.h"
#include "SpellCraft.h"
#include "SpellLimits.h"
#include "GaleForm.h"
#include "SpellForms.h"
#include "RiftDungeon.h"
#include "Sway.h"
#include "Amalgam.h"
#include "Hydromeycel.h"
#include "Myconidra.h"
#include "Bloom.h"
#include "Casters.h"

#include "Util/FormLookup.h"
#include "ChangeFormSidecar.h"
#include "Construct.h"
#include "SwapPreview.h"
#include "Conduit.h"
#include "ConduitHudSettings.h"
#include "ConduitClone.h"
#include "Config.h"
#include "Device.h"
#include "DualCast.h"
#include "ElectricOrb.h"
#include "BurgeoningGrowth.h"
#include "Frostwall.h"
#include "HostOfChains.h"
#include "LobbingGrenade.h"
#include "Essence.h"
#include "KnifeInventory.h"
#include "Field.h"
#include "Flail.h"
#include "Flight.h"
#include "Flora.h"
#include "Gravity.h"
#include "Horror.h"
#include "Imbue.h"
#include "Kinetics.h"
#include "Saw.h"
#include "Telekinesis.h"
#include "Input.h"
#include "LiveProjectile.h"
#include "MagiTechRuntime.h"
#include "Motion.h"
#include "Overheat.h"
#include "PlanetContext.h"
#include "Portal.h"
#include "Rad.h"
#include "TerrainOverlay.h"
#include "Wetness.h"
#include "Repair.h"
#include "SpellGrid.h"
#include "Spells.h"
#include "StaticMark.h"
#include "Templates.h"
#include "Brewing.h"
#include "Tether.h"
#include "Triggers.h"
#include "Wave.h"
#include "Ward.h"
#include "Boost.h"
#include "Cloak.h"
#include "SlowTime.h"
#include "Targeting.h"

#include "RE/A/Actor.h"
#include "RE/T/TESNPC.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSContainer.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BSScriptUtil.h"
#include "RE/E/ExtraDataList.h"
#include "RE/G/GameVM.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TBO_InstanceData.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <unordered_set>
#include <vector>
#include "SFSE/API.h"

namespace ARC::Thornblight { void NotifyBreak(unsigned); }
namespace ARC::VmBridge
{
	namespace
	{
		constexpr auto kScript = "arc_conduitbridge";

		// The executor lives in a separate, non-native script: a Native-flagged
		// script cannot also hold an implemented function.
		constexpr auto kCastScript = "arc_conduitcast";
		constexpr auto kCastFn = "CastSpellFromCaster";
		constexpr auto kYankFn = "YankVictim";
		constexpr auto kDashFn = "DashCaster";
		constexpr auto kStopDashFn = "StopDash";
		constexpr auto kHarvestFn = "SetFloraHarvested";
		constexpr auto kGravityFn = "SetCellGravity";

		bool g_registered{ false };
		bool g_warnedDispatch{ false };

		constexpr auto kRagdollFn = "RagdollVictim";
		constexpr auto kKnockOutFn = "KnockOutVictim";
		constexpr auto kShoveFn = "ShoveVictim";
		constexpr auto kPlayShaderFn = "PlayShader";
		constexpr auto kStopShaderFn = "StopShader";
		constexpr auto kExplosionFn = "PlaceExplosion";
		constexpr auto kHazardFn = "PlaceHazard";
		constexpr auto kTrackedHazardFn = "PlaceTrackedHazard";
		constexpr auto kPlaceConstructFn = "PlaceConstruct";
		constexpr auto kPlaceConstructAtFn = "PlaceConstructAt";
		constexpr auto kHazardAtFn = "PlaceHazardAt";
		constexpr auto kTrackedHazardAtFn = "PlaceTrackedHazardAt";
		constexpr auto kPlaceFormFn = "PlaceForm";
		constexpr auto kPlaceOverlayFn = "PlaceOverlayProp";
		constexpr auto kPlaceBarrierFn = "PlaceBarrier";
		constexpr auto kPoseBarrierFn = "PoseBarrier";
		constexpr auto kDamageConstructFn = "DamageConstruct";
		constexpr auto kDeleteConstructFn = "DeleteConstruct";
		constexpr auto kNotifyHudFn = "NotifyHud";

		[[nodiscard]] RE::BSScript::IVirtualMachine* GetVM()
		{
			const auto game = RE::GameVM::GetSingleton();
			return game ? game->GetVM() : nullptr;
		}

		// Calls a global in the executor script with the arguments packed in
		// declaration order. Every physics call the plugin makes goes through
		// Papyrus, so this keeps the boilerplate in one place.
		template <class... Args>
		[[nodiscard]] bool DispatchScript(const char* script, const char* a_function, Args... a_args)
		{
			auto* vm = GetVM();
			if (!vm) {
				return false;
			}

			const RE::BSFixedString scriptName{ script };
			const RE::BSFixedString functionName{ a_function };

			return vm->DispatchStaticCall(
				scriptName,
				functionName,
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					const auto push = [&](auto a_value) {
						RE::BSScript::Variable var;
						RE::BSScript::PackVariable(var, a_value);
						a_out.push_back(var);
					};
					(push(a_args), ...);
					return true;
				},
				nullptr,
				0);
		}

		template <class... Args>
		[[nodiscard]] bool DispatchCast(const char* fn, Args... args)
		{
			return DispatchScript(kCastScript, fn, args...);
		}

		std::int32_t SummonCommand(std::monostate, std::int32_t ticket, RE::TESObjectREFR* body, bool bind)
		{
			const bool first = bind && body && !SummonActors::live.Actor(ticket);
			const auto result = SummonActors::live.Command(ticket, body ? body->GetFormID() : 0, bind);
			// Flux tames: the summon was placed from its original record (Papyrus PlaceAtMe refuses
			// runtime-created forms); switch it to its level copy while it is still disabled. Actor vtable
			// slot 0xF7 = SetObjectReference (0x18D8950 on 1.16.244): refcounts the base and records the change.
			if (first && result != -1) {
				if (const auto base = SummonActors::live.Base(ticket)) {
					auto* actor = body->As<RE::Actor>();
					auto* copy = RE::TESForm::LookupByID<RE::TESNPC>(base);
					if (actor && copy) {
						actor->SetObjectReference(copy, false);
						REX::INFO("[Summon] ticket {} body {:08X} now on its level copy {:08X}.", ticket,
							static_cast<std::uint32_t>(body->GetFormID()), base);
					}
				}
			}
			return result;
		}

		// --- natives -----------------------------------------------------
		// Globals take std::monostate as their first parameter; that is how
		// CommonLibSF's NativeFunction distinguishes a static from a method.

		bool NativeIsActive(std::monostate)
		{
			return Config::Get().Enabled() && Essence::Resolve();
		}

		float NativeGetEssence(std::monostate)
		{
			return Essence::Get(Essence::PlayerActor());
		}

		float NativeGetMaxEssence(std::monostate)
		{
			return Essence::Max();
		}

		float NativeGetEssencePercent(std::monostate)
		{
			return Essence::Percent(Essence::PlayerActor());
		}

		float NativeTickEssence(std::monostate, float a_seconds)
		{
			if (Essence::SelfTicking()) {
				return Essence::Get(Essence::PlayerActor());
			}
			return Essence::Tick(Essence::PlayerActor(), a_seconds);
		}

		float NativeGetEssenceRechargeRate(std::monostate)
		{
			return Essence::RechargeRate();
		}

		float NativeGetOxygenFactor(std::monostate)
		{
			return Essence::OxygenFactor();
		}

		bool NativeIsEssenceExhausted(std::monostate)
		{
			return Essence::Exhausted();
		}

		bool NativeSpendEssence(std::monostate, float a_amount)
		{
			return Essence::Spend(Essence::PlayerActor(), a_amount);
		}

		void NativeDrainEssence(std::monostate, float a_amount)
		{
			Essence::Drain(Essence::PlayerActor(), a_amount);
		}

		void NativeApplyCastStrain(std::monostate)
		{
			Essence::ApplyCastStrain(Essence::PlayerActor());
		}

		void NativeRefillEssence(std::monostate)
		{
			Essence::Refill(Essence::PlayerActor());
		}

		void NativeSetPlanetClimate(
			std::monostate,
			float         a_planetGravity,
			float         a_pressure,
			float         a_temperature,
			RE::TESForm*  a_atmosphere)
		{
			PlanetContext::SetClimate(a_planetGravity, a_pressure, a_temperature, a_atmosphere);
		}

		void NativeSetPlanetFlora(std::monostate, float a_abundance, RE::TESForm* a_planet)
		{
			PlanetContext::SetFlora(a_abundance, a_planet);
		}

		float NativeGetPlanetGravity(std::monostate)
		{
			return PlanetContext::LocalGravity();
		}

		float NativeGetPlanetPressure(std::monostate)
		{
			return PlanetContext::Pressure();
		}

		float NativeGetPlanetTemperature(std::monostate)
		{
			return PlanetContext::TemperatureC();
		}

		RE::BSFixedString NativeDescribePlanet(std::monostate)
		{
			return RE::BSFixedString{ PlanetContext::Describe().c_str() };
		}

		bool NativeIsOverlayGenHooked(std::monostate)
		{
			return TerrainOverlay::Hooked();
		}

		bool NativeIsPlanetHeightHooked(std::monostate)
		{
			return TerrainOverlay::PlanetHeightHooked();
		}

		std::int32_t NativeGetPlanetHeightHits(std::monostate)
		{
			return static_cast<std::int32_t>(TerrainOverlay::PlanetHeightHits());
		}

		RE::BSFixedString NativeDescribePlanetHeight(std::monostate)
		{
			return RE::BSFixedString{ TerrainOverlay::DescribePlanetHeight().c_str() };
		}

		bool NativeSetPlanetHeightScale(std::monostate, float a_scale)
		{
			return TerrainOverlay::SetPlanetHeightScale(a_scale);
		}

		float NativeGetPlanetHeightScale(std::monostate)
		{
			return TerrainOverlay::GetPlanetHeightScale();
		}

		void NativeClearPlanetHeightScale(std::monostate)
		{
			TerrainOverlay::ClearPlanetHeightScale();
		}

		bool NativeIsContinentalHeightHooked(std::monostate)
		{
			return TerrainOverlay::ContinentalHeightHooked();
		}

		std::int32_t NativeGetContinentalHeightHits(std::monostate)
		{
			return static_cast<std::int32_t>(TerrainOverlay::ContinentalHeightHits());
		}

		RE::BSFixedString NativeDescribeContinentalHeight(std::monostate)
		{
			return RE::BSFixedString{ TerrainOverlay::DescribeContinentalHeight().c_str() };
		}

		bool NativeSetContinentalHeightScale(std::monostate, float a_scale)
		{
			return TerrainOverlay::SetContinentalHeightScale(a_scale);
		}

		float NativeGetContinentalHeightScale(std::monostate)
		{
			return TerrainOverlay::GetContinentalHeightScale();
		}

		void NativeClearContinentalHeightScale(std::monostate)
		{
			TerrainOverlay::ClearContinentalHeightScale();
		}

		bool NativeIsOceanHeightHooked(std::monostate)
		{
			return TerrainOverlay::OceanHeightHooked();
		}

		std::int32_t NativeGetOceanHeightHits(std::monostate)
		{
			return static_cast<std::int32_t>(TerrainOverlay::OceanHeightHits());
		}

		RE::BSFixedString NativeDescribeOceanHeight(std::monostate)
		{
			return RE::BSFixedString{ TerrainOverlay::DescribeOceanHeight().c_str() };
		}

		bool NativeSetOceanHeightScale(std::monostate, float a_scale)
		{
			return TerrainOverlay::SetOceanHeightScale(a_scale);
		}

		float NativeGetOceanHeightScale(std::monostate)
		{
			return TerrainOverlay::GetOceanHeightScale();
		}

		void NativeClearOceanHeightScale(std::monostate)
		{
			TerrainOverlay::ClearOceanHeightScale();
		}

		std::int32_t NativeGetOverlayGenHits(std::monostate)
		{
			return static_cast<std::int32_t>(
				TerrainOverlay::Slot3Hits() + TerrainOverlay::Slot4Hits());
		}

		RE::BSFixedString NativeDescribeOverlayGen(std::monostate)
		{
			return RE::BSFixedString{ TerrainOverlay::Describe().c_str() };
		}

		bool NativeSetOverlayFlatHeight(std::monostate, float a_z)
		{
			return TerrainOverlay::SetSculpt(0.0f, 0.0f, 0.0f, a_z);
		}

		bool NativeSetOverlaySculpt(
			std::monostate,
			float a_x,
			float a_y,
			float a_radius,
			float a_z)
		{
			return TerrainOverlay::SetSculpt(a_x, a_y, a_radius, a_z);
		}

		bool NativeSetOverlayLayer(std::monostate, std::int32_t a_header)
		{
			return TerrainOverlay::SetLayer(a_header);
		}

		void NativeClearOverlaySculpt(std::monostate)
		{
			TerrainOverlay::ClearSculpt();
		}

		bool NativeSetOverlayMotion(
			std::monostate,
			RE::BSFixedString a_kind,
			float a_amp,
			float a_freq,
			float a_speed,
			float a_padR)
		{
			return TerrainOverlay::SetMotion(a_kind.c_str(), a_amp, a_freq, a_speed, a_padR);
		}

		void NativeClearOverlayMotion(std::monostate)
		{
			TerrainOverlay::ClearMotion();
		}

		bool NativeSetOverlayLandTexture(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_ltex,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetLandTexture(a_where, a_slot, a_ltex);
		}

		RE::TESForm* NativeGetOverlayLandTexture(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetLandTexture(a_where, a_slot);
		}

		bool NativeSetOverlayGroundCover(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_gcvr,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetGroundCover(a_where, a_slot, a_gcvr);
		}

		RE::TESForm* NativeGetOverlayGroundCover(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetGroundCover(a_where, a_slot);
		}

		bool NativeSetOverlayAltLandTexture(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_ltex,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetAltLandTexture(a_where, a_slot, a_ltex);
		}

		RE::TESForm* NativeGetOverlayAltLandTexture(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetAltLandTexture(a_where, a_slot);
		}

		bool NativeSetOverlayAltGroundCover(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_gcvr,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetAltGroundCover(a_where, a_slot, a_gcvr);
		}

		RE::TESForm* NativeGetOverlayAltGroundCover(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetAltGroundCover(a_where, a_slot);
		}

		bool NativeSetOverlayBiomePattern(
			std::monostate,
			std::int32_t a_slot,
			float         a_scale,
			float         a_contrast,
			float         a_coverage,
			float         a_altMin,
			float         a_altMax,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetBiomePattern(
				a_where, a_slot, a_scale, a_contrast, a_coverage, a_altMin, a_altMax);
		}

		float NativeGetOverlayBiomeScale(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetBiomeScale(a_where, a_slot);
		}

		float NativeGetOverlayBiomeCoverage(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetBiomeCoverage(a_where, a_slot);
		}

		bool NativeSetOverlayBiomeNoise(
			std::monostate,
			std::int32_t      a_slot,
			RE::BSFixedString a_path,
			RE::TESForm*      a_where)
		{
			return TerrainOverlay::SetBiomeNoise(a_where, a_slot, a_path.c_str());
		}

		RE::BSFixedString NativeGetOverlayBiomeNoise(
			std::monostate,
			std::int32_t a_slot,
			RE::TESForm* a_where)
		{
			return RE::BSFixedString{ TerrainOverlay::GetBiomeNoise(a_where, a_slot).c_str() };
		}

		bool NativeSetOverlayPatternStyle(
			std::monostate,
			RE::TESForm* a_style,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetPatternStyle(a_where, a_style);
		}

		RE::TESForm* NativeGetOverlayPatternStyle(std::monostate, RE::TESForm* a_where)
		{
			return TerrainOverlay::GetPatternStyle(a_where);
		}

		bool NativeSetOverlayMaterialSwap(
			std::monostate,
			std::int32_t a_index,
			RE::TESForm* a_lmsw,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetMaterialSwap(a_where, a_index, a_lmsw);
		}

		RE::TESForm* NativeGetOverlayMaterialSwap(
			std::monostate,
			std::int32_t a_index,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetMaterialSwap(a_where, a_index);
		}

		std::int32_t NativeGetOverlayMaterialSwapCount(std::monostate, RE::TESForm* a_where)
		{
			return TerrainOverlay::MaterialSwapCount(a_where);
		}

		void NativeClearOverlayMaterialSwaps(std::monostate, RE::TESForm* a_where)
		{
			TerrainOverlay::ClearMaterialSwaps(a_where);
		}

		bool NativeSetOverlayResourceGen(
			std::monostate,
			std::int32_t a_index,
			RE::TESForm* a_rsgd,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetResourceGen(a_where, a_index, a_rsgd);
		}

		RE::TESForm* NativeGetOverlayResourceGen(
			std::monostate,
			std::int32_t a_index,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetResourceGen(a_where, a_index);
		}

		std::int32_t NativeGetOverlayResourceGenCount(std::monostate, RE::TESForm* a_where)
		{
			return TerrainOverlay::ResourceGenCount(a_where);
		}

		void NativeClearOverlayResourceGens(std::monostate, RE::TESForm* a_where)
		{
			TerrainOverlay::ClearResourceGens(a_where);
		}

		bool NativeSetOverlayObjectSwap(
			std::monostate,
			std::int32_t a_index,
			RE::TESForm* a_oswp,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetObjectSwap(a_where, a_index, a_oswp);
		}

		RE::TESForm* NativeGetOverlayObjectSwap(
			std::monostate,
			std::int32_t a_index,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetObjectSwap(a_where, a_index);
		}

		std::int32_t NativeGetOverlayObjectSwapCount(std::monostate, RE::TESForm* a_where)
		{
			return TerrainOverlay::ObjectSwapCount(a_where);
		}

		void NativeClearOverlayObjectSwaps(std::monostate, RE::TESForm* a_where)
		{
			TerrainOverlay::ClearObjectSwaps(a_where);
		}

		bool NativeSetOverlayScatter(
			std::monostate,
			std::int32_t a_mask,
			std::int32_t a_index,
			RE::TESForm* a_pkin,
			float         a_density,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetScatter(a_where, a_mask, a_index, a_pkin, a_density);
		}

		RE::TESForm* NativeGetOverlayScatter(
			std::monostate,
			std::int32_t a_mask,
			std::int32_t a_index,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetScatter(a_where, a_mask, a_index);
		}

		float NativeGetOverlayScatterDensity(
			std::monostate,
			std::int32_t a_mask,
			std::int32_t a_index,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetScatterDensity(a_where, a_mask, a_index);
		}

		std::int32_t NativeGetOverlayScatterCount(
			std::monostate,
			std::int32_t a_mask,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::ScatterCount(a_where, a_mask);
		}

		void NativeClearOverlayScatter(
			std::monostate,
			std::int32_t a_mask,
			RE::TESForm* a_where)
		{
			TerrainOverlay::ClearScatter(a_where, a_mask);
		}

		bool NativeSetOverlayMarker(
			std::monostate,
			std::int32_t a_index,
			RE::TESForm* a_kywd,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::SetMarker(a_where, a_index, a_kywd);
		}

		RE::TESForm* NativeGetOverlayMarker(
			std::monostate,
			std::int32_t a_index,
			RE::TESForm* a_where)
		{
			return TerrainOverlay::GetMarker(a_where, a_index);
		}

		std::int32_t NativeGetOverlayMarkerCount(std::monostate, RE::TESForm* a_where)
		{
			return TerrainOverlay::MarkerCount(a_where);
		}

		void NativeClearOverlayMarkers(std::monostate, RE::TESForm* a_where)
		{
			TerrainOverlay::ClearMarkers(a_where);
		}

		bool NativeSetOverlayWater(std::monostate, RE::TESForm* a_watr, RE::TESForm* a_where)
		{
			return TerrainOverlay::SetWater(a_where, a_watr);
		}

		RE::TESForm* NativeGetOverlayWater(std::monostate, RE::TESForm* a_where)
		{
			return TerrainOverlay::GetWater(a_where);
		}

		RE::BSFixedString NativeDescribeOverlayBiome(std::monostate, RE::TESForm* a_where)
		{
			return RE::BSFixedString{ TerrainOverlay::DescribeBiome(a_where).c_str() };
		}

		bool NativePlaceOverlayProp(
			std::monostate,
			RE::TESForm* a_base,
			float        a_x,
			float        a_y,
			float        a_z,
			float        a_yaw)
		{
			return TerrainOverlay::PlaceProp(a_base, a_x, a_y, a_z, a_yaw);
		}

		std::int32_t NativeGetOverlayPropCount(std::monostate)
		{
			return static_cast<std::int32_t>(TerrainOverlay::PropCount());
		}

		void NativeClearOverlayProps(std::monostate)
		{
			TerrainOverlay::ClearProps();
		}

		float NativeGetEnvDamage(std::monostate)
		{
			return Rad::EnvDamage(Essence::PlayerActor());
		}

		float NativeGetEnvSoak(std::monostate)
		{
			return Rad::EnvSoak(Essence::PlayerActor());
		}

		float NativeGetEnvCapacity(std::monostate)
		{
			return Rad::EnvCapacity(Essence::PlayerActor());
		}

		bool NativeLastRadiationIngested(std::monostate)
		{
			return Rad::LastIngested();
		}

		RE::BSFixedString NativeDescribeRadiation(std::monostate)
		{
			return RE::BSFixedString{ Rad::Describe().c_str() };
		}

		// arc_conduitbridge.psc declares these with Actor akWho. A
		// TESObjectREFR* parameter did not match, so the VM never bound them and
		// Papyrus always got 0 / "" back (seen 2026-12-06: coat 1.0, read 0).
		float NativeGetWetness(std::monostate, RE::Actor* a_who)
		{
			auto* actor = a_who ? a_who : Essence::PlayerActor();
			return Wetness::Of(actor);
		}

		std::int32_t NativeGetWetMaterial(std::monostate, RE::Actor* a_who)
		{
			auto* actor = a_who ? a_who : Essence::PlayerActor();
			return static_cast<std::int32_t>(Wetness::MaterialOf(actor));
		}

		float NativeGetRainWetness(std::monostate)
		{
			return Wetness::RainRate();
		}

		RE::BSFixedString NativeDescribeWetness(std::monostate, RE::Actor* a_who)
		{
			auto* actor = a_who ? a_who : Essence::PlayerActor();
			return RE::BSFixedString{ Wetness::Describe(actor).c_str() };
		}

		// --- spell grid ---------------------------------------------------
		// Runes are placed on a grid and the spell flows from the root form
		// outward; triggers branch it. These natives are the UI's whole API, so
		// an MCM page now and an ImGui overlay later can drive the same state.

		std::int32_t NativeGetGridWidth(std::monostate)
		{
			return static_cast<std::int32_t>(Grid::Width());
		}

		std::int32_t NativeGetGridHeight(std::monostate)
		{
			return static_cast<std::int32_t>(Grid::Height());
		}

		// a_type maps to Grid::RuneType: 0 empty, 1 form, 2 element, 3 modifier,
		// 4 trigger. Papyrus has no enums, so the contract is documented in
		// arc_conduitbridge.psc.
		// The grid the Spell Grid screen shows and edits. -1 follows the live
		// loadout. The screen's Swap flips the board to the second grid without
		// changing which grid the Conduit casts (user, 2026-12-05: "show the
		// other grid"), so editing is no longer tied to the live bank. Set
		// through SetActiveLoadout(100 + bank); 100 + anything out of range
		// goes back to following the live one. Casting never reads this.
		constexpr std::int32_t kEditBankBase = 100;
		std::int32_t           g_editBank{ -1 };

		[[nodiscard]] std::size_t EditBank()
		{
			return g_editBank >= 0 && static_cast<std::size_t>(g_editBank) < Grid::kBankCount
					   ? static_cast<std::size_t>(g_editBank)
					   : Grid::ActiveBank();
		}

		bool NativeSetRelay(
			std::monostate,
			std::int32_t a_x1,
			std::int32_t a_y1,
			std::int32_t a_x2,
			std::int32_t a_y2,
			std::int32_t a_type,
			std::int32_t a_index)
		{
			if (a_type < 0 || a_type > static_cast<std::int32_t>(Grid::RuneType::kSeal) ||
			    a_type == static_cast<std::int32_t>(Grid::RuneType::kForm)) {
				return false;
			}
			const auto bank = EditBank();
			REX::INFO("[VmBridge] SetRelay ({},{})-({},{}) type {} rune {} on grid {}", a_x1, a_y1, a_x2, a_y2, a_type, a_index, bank);
			return Grid::SetRelayBank(bank, a_x1, a_y1, a_x2, a_y2, static_cast<Grid::RuneType>(a_type), a_index);
		}

		void NativeClearRelays(std::monostate)
		{
			const auto bank = EditBank();
			std::int32_t x1, y1, x2, y2;
			for (std::size_t slot = 0; slot < Grid::RelaySlots(); ++slot) {
				if (Grid::RelayEnds(slot, x1, y1, x2, y2)) {
					(void)Grid::SetRelayBank(bank, x1, y1, x2, y2, Grid::RuneType::kEmpty, -1);
				}
			}
		}

		std::string craftRows;
        // Papyrus accepts 128 strings. Scale the ASCII chunks with the catalog.
        std::size_t craftChunkSize = 1024;

        RE::BSFixedString NativePossessFavorites(std::monostate,int token,int slot,int choice)
        {
            return RE::BSFixedString{FluxRuntime::EditPossessBar(token,slot,choice).c_str()};
        }

        bool NativePossessPilot(std::monostate, std::int32_t host, bool ready)
        {
            const auto id=static_cast<std::uint32_t>(host);
            if (id && id==Possess::actor.load()) {
                if (ready) Possess::pilot=id;
                else Possess::rejected=id;
            }
            return Possess::firstPerson.load();
        }

        std::int32_t NativePossessAction(std::monostate, std::int32_t host, bool target)
        {
            const auto id=static_cast<std::uint32_t>(host);
            if (!id || id!=Possess::actor.load() || id!=Possess::pilot.load()) return 0;
            return static_cast<std::int32_t>(target ? Possess::target.load() : Possess::power.exchange(0));
        }

        std::int32_t NativeDruidForm(std::monostate)
        {
            return GaleForm::thorn.load() ? 1 : GaleForm::shifted.load() ? 2 : static_cast<std::int32_t>(Possess::actor.load());
        }

        SpellLimits::Progress craftProgress;
        RE::BSFixedString NativeCraftProgress(std::monostate, std::int32_t level, std::int32_t unity)
        {
            craftProgress = {level,unity};
            Passive::Sync(craftProgress);
            // Keep the original four columns for older Grid installations.
            auto row=std::format("{},{},{},{},{},{}",level,unity,craftProgress.Magnitude(),craftProgress.Power(),
                Passive::Cap(craftProgress.Bonus()),Passive::Cap(craftProgress.Bonus(),100));
            if (auto* actor=RE::TESForm::LookupByID<RE::Actor>(0x14)) {
                for (int i=0;i<Passive::Count;++i)
                    row+=std::format(",{}={}",Passive::rules[i].id,Passive::Effective(actor,Passive::ranks[i]));
                row+=std::format(",Venom={}",Passive::Effective(actor,SFCF::DynamicAV::Find("ArcVenomRank"),5,100));
            }
            return RE::BSFixedString{row.c_str()};
        }

        std::int32_t NativeCraftRefresh(std::monostate)
        {
            craftRows = SpellCraft::Catalog(KnifeCarrier::Carried(Essence::PlayerActor()), Brewing::CarriedBombs(Essence::PlayerActor()));
            craftChunkSize = 1024;
            while (craftChunkSize < 32768 && craftRows.size() > 128 * craftChunkSize)
                craftChunkSize *= 2;
            return static_cast<std::int32_t>((craftRows.size() + craftChunkSize - 1) / craftChunkSize);
        }

        RE::BSFixedString NativeCraftChunk(std::monostate, std::int32_t index)
        {
            const auto pos = static_cast<std::size_t>(index) * craftChunkSize;
            if (index < 0 || pos >= craftRows.size()) return {};
            return RE::BSFixedString{ std::format("{:03d}:{}", index, craftRows.substr(pos, craftChunkSize)).c_str() };
        }

        RE::BSFixedString NativeCraftCurrent(std::monostate)
        {
            const auto cell = Grid::GetCellBank(EditBank(), Grid::RecipeColumn(EditBank()), 0);
            if (!cell.recipe.empty()) return RE::BSFixedString{ cell.recipe.c_str() };
            if (cell.type != Grid::RuneType::kForm || cell.index < 0 ||
                static_cast<std::size_t>(cell.index) >= Config::Get().Forms().size()) return {};
            const auto& form = Config::Get().Forms()[cell.index];
            return RE::BSFixedString{ SpellDB::FormRune(form.spellEditorID).c_str() };
        }

        RE::BSFixedString NativeCraftApply(std::monostate, RE::BSFixedString rune, RE::BSFixedString recipe)
        {
            if (!craftProgress.Allows(recipe.c_str()))
                return RE::BSFixedString{ "Check recipe format and current level / Unity limits." };
            if (!SpellForms::CraftAvailable()) return RE::BSFixedString{ "SpellDB or runtime forms unavailable." };
            const auto& forms = Config::Get().Forms();
            if (std::string_view{ rune.c_str() } == "craft:new") {
                if (!SpellCraft::IsScratchRecipe(recipe.c_str())) return RE::BSFixedString{ "Invalid scratch recipe." };
                const auto parsed = SpellCraft::Decode(recipe.c_str(), 0);
                if (!parsed || !Grid::SetRecipe(EditBank(), 0, parsed->encoded))
                    return RE::BSFixedString{ "Invalid recipe, missing component or grid limit exceeded." };
                return RE::BSFixedString{ "Crafted and equipped. Save a template to keep a separate copy." };
            }
            for (std::size_t i = 0; i < forms.size(); ++i) {
                if (SpellDB::FormRune(forms[i].spellEditorID) != rune.c_str()) continue;
                if (SpellCraft::IsScratchRecipe(recipe.c_str())) return RE::BSFixedString{ "Scratch recipes must use the new-spell route." };
                const auto parsed = SpellCraft::Decode(recipe.c_str(), i);
                if (!parsed) return RE::BSFixedString{ "Invalid recipe or missing effect." };
                if (!Grid::SetRecipe(EditBank(), i, parsed->encoded))
                    return RE::BSFixedString{ "Check the grid node limit and unique rune restrictions." };
                return RE::BSFixedString{ "Crafted and equipped. Save a template to keep a separate copy." };
            }
            return RE::BSFixedString{ "The selected preset is missing." };
        }

        RE::BSFixedString NativeGetRelays(std::monostate)
		{
			return RE::BSFixedString{ Grid::DescribeRelaysBank(EditBank()).c_str() };
		}

		bool NativeSetCell(std::monostate, std::int32_t a_x, std::int32_t a_y, std::int32_t a_type, std::int32_t a_index)
		{
			if (a_type < 0 || a_type > static_cast<std::int32_t>(Grid::RuneType::kTrigger)) {
				return false;
			}
			const auto bank = EditBank();
			REX::INFO("[VmBridge] SetCell ({},{}) type {} rune {} on grid {} (live {})", a_x, a_y, a_type, a_index, bank, Grid::ActiveBank());
			if (bank != Grid::ActiveBank()) {
				return Grid::SetCellBank(bank, a_x, a_y, static_cast<Grid::RuneType>(a_type), a_index);
			}
			return Grid::SetCell(a_x, a_y, static_cast<Grid::RuneType>(a_type), a_index);
		}

		std::int32_t NativeGetCellType(std::monostate, std::int32_t a_x, std::int32_t a_y)
		{
			return static_cast<std::int32_t>(Grid::GetCellBank(EditBank(), a_x, a_y).type);
		}

		std::int32_t NativeGetCellRune(std::monostate, std::int32_t a_x, std::int32_t a_y)
		{
			return Grid::GetCellBank(EditBank(), a_x, a_y).index;
		}

		void NativeClearGrid(std::monostate)
		{
			const auto bank = EditBank();
			if (bank != Grid::ActiveBank()) {
				Grid::ClearBank(bank);  // the live grid and its queued branches are untouched
				return;
			}
			Grid::Clear();
			// A queued branch refers to a grid that no longer exists, so drop it.
			Spells::ClearPending();
		}

		std::int32_t NativeGetRuneCount(std::monostate, std::int32_t a_type)
		{
			if (a_type < 0 || a_type > static_cast<std::int32_t>(Grid::RuneType::kTrigger)) {
				return 0;
			}
			return static_cast<std::int32_t>(Grid::RuneCount(static_cast<Grid::RuneType>(a_type)));
		}

		RE::BSFixedString NativeGetRuneName(std::monostate, std::int32_t a_type, std::int32_t a_index)
		{
			if (a_type < 0 || a_type > static_cast<std::int32_t>(Grid::RuneType::kTrigger)) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ Grid::RuneName(static_cast<Grid::RuneType>(a_type), a_index).c_str() };
		}

		std::int32_t NativeGetRuneRank(std::monostate, std::int32_t a_type, std::int32_t a_index)
		{
			if (a_type < 0 || a_type > static_cast<std::int32_t>(Grid::RuneType::kTrigger)) {
				return 0;
			}
			return static_cast<std::int32_t>(
				Grid::RuneRankOf(static_cast<Grid::RuneType>(a_type), a_index));
		}

		std::int32_t NativeGetRuneCopyLimit(std::monostate, std::int32_t a_type, std::int32_t a_index)
		{
			if (a_type < 0 || a_type > static_cast<std::int32_t>(Grid::RuneType::kTrigger)) {
				return 0;
			}
			return static_cast<std::int32_t>(
				Grid::RuneCopyLimit(static_cast<Grid::RuneType>(a_type), a_index));
		}

		void NativeRerollLinks(std::monostate)
		{
			Grid::RerollLinks();
		}

		void NativeShuffleWeights(std::monostate)
		{
			Grid::ShuffleWeights();
		}

		void NativeRebuildTopology(std::monostate)
		{
			Grid::RebuildTopology();
		}

		void NativeChaosReroll(std::monostate)
		{
			Grid::ChaosReroll();
		}

		void NativeStableReroll(std::monostate)
		{
			Grid::StableReroll();
		}

		void NativeClearLinkage(std::monostate)
		{
			Grid::ClearLinkage();
		}

		bool NativeSetLinkMode(std::monostate, std::int32_t a_mode)
		{
			if (a_mode < 0 || a_mode > static_cast<std::int32_t>(Grid::LinkageMode::kChaos)) {
				return false;
			}
			return Grid::SetLinkMode(static_cast<Grid::LinkageMode>(a_mode));
		}

		std::int32_t NativeGetLinkMode(std::monostate)
		{
			return static_cast<std::int32_t>(Grid::GetLinkMode());
		}

		std::int32_t NativeGetLinkSeed(std::monostate)
		{
			return static_cast<std::int32_t>(Grid::GetLinkSeed());
		}

		float NativeGetCastCost(std::monostate)
		{
			return Spells::CurrentCost();
		}

		RE::BSFixedString NativeGetLoadoutDescription(std::monostate)
		{
			const auto bank = EditBank();
			if (bank != Grid::ActiveBank()) {
				return RE::BSFixedString{ Grid::DescribeBank(bank).c_str() };  // the grid on screen
			}
			return RE::BSFixedString{ Spells::Describe().c_str() };
		}

		void NativeUpdateSpells(std::monostate, float a_seconds)
		{
			// Ignored when the plugin has its own frame tick. Double-ticking
			// would fire delay and distance branches twice as often.
			if (Spells::SelfTicking()) {
				return;
			}
			Spells::Update(a_seconds);
		}

		// aiKind matches the TriggerKind enum, documented in arc_conduitbridge.psc.
		// One native covers every event-driven trigger so adding a kind does not
		// mean adding a native and re-checking parity.
		void NativeNotifyTrigger(std::monostate, std::int32_t a_kind)
		{
			if (a_kind <= 0 || a_kind >= static_cast<std::int32_t>(TriggerKind::kTotal)) {
				return;
			}
			// The plugin raises impact/kill/damaged itself on the frame tick.
			// Papyrus calling in as well would double every trigger-mod cast.
			if (Spells::SelfTicking()) {
				return;
			}
			Spells::Notify(static_cast<TriggerKind>(a_kind));
		}

        bool ChainAlive(std::monostate, std::int32_t ticket, RE::TESObjectREFR* ref)
        {
            if(!ref) return ChainDynamics::registry.alive(ticket,0,0);
            auto* base=ref->GetBaseObject().get();
            return base && ref->GetFormID() && ChainDynamics::registry.alive(ticket,ref->GetFormID(),base->GetFormID());
        }

		void NativeBindConstruct(std::monostate, RE::TESObjectREFR* a_ref)
		{
			SFCF::ChangeFormSidecar::RegisterCreated(a_ref);
			Construct::Bind(a_ref);
		}

		void NativeBindElectricOrbMesh(std::monostate, RE::TESObjectREFR* a_ref)
		{
			ElectricOrb::BindMesh(a_ref);
			BurgeoningGrowth::BindMesh(a_ref);
			HostOfChains::BindMesh(a_ref);
			LobbingGrenade::BindMesh(a_ref);
			Device::BindMesh(a_ref);
		}

		void NativeBindFrostwallCollider(std::monostate, RE::TESObjectREFR* a_ref)
		{
			SFCF::ChangeFormSidecar::RegisterCreated(a_ref);
			Frostwall::BindMesh(a_ref);
		}

		void NativeBindOverlayProp(std::monostate, RE::TESObjectREFR* a_ref)
		{
			SFCF::ChangeFormSidecar::RegisterCreated(a_ref);
			TerrainOverlay::BindProp(a_ref);
		}

		void NativeNotifyConstructBroken(std::monostate, RE::TESObjectREFR* a_ref)
		{
			if(a_ref && a_ref->GetBaseObject().get()==SFCF::Forms::ByEditorID("Arc_ACTI_DrivingSpine")){
                Thornblight::NotifyBreak(a_ref->GetFormID());
                return;
            }
            Construct::OnBroken(a_ref);
		}

		std::int32_t NativeGetPendingBranchCount(std::monostate)
		{
			return static_cast<std::int32_t>(Spells::PendingCount());
		}

		bool NativeCanCast(std::monostate)
		{
			return Spells::CanCast();
		}

		bool NativeCastSpell(std::monostate)
		{
			// The SFSE tick owns the trigger pull while it is running. Casting
			// again from OnPlayerFireWeapon would fire every shot twice.
			if (Spells::SelfTicking()) {
				return Spells::CanCast();
			}
			return Spells::Cast();
		}

		bool NativeIsGridValid(std::monostate)
		{
			return Grid::Compile().valid;
		}

		// --- tether -------------------------------------------------------
		// Anchorchain leaves its hooks attached, and aiming reels them in. The
		// plugin detects aiming from the player camera, so these exist for the
		// cases it cannot see: an alternate keybind, an MCM toggle, and the
		// fallback tick for when SFSE hands us no task interface.

		std::int32_t NativeGetTetherCount(std::monostate)
		{
			return static_cast<std::int32_t>(Tether::Count());
		}

		std::int32_t NativeGetTetherChains(std::monostate)
		{
			return static_cast<std::int32_t>(Tether::Chains());
		}

		bool NativeIsReeling(std::monostate)
		{
			return Tether::Reeling();
		}

		void NativeSetReelHeld(std::monostate, bool a_held)
		{
			Tether::SetReelHeld(a_held);
		}

		void NativeReleaseTether(std::monostate)
		{
			Tether::Release();
		}

		void NativeUpdateTether(std::monostate, float a_seconds)
		{
			// Ignored when the plugin has its own frame tick. Halving the
			// interval would double every speed the impact tracker measures, so
			// the decision is made here rather than trusting the caller.
			if (Tether::SelfTicking()) {
				return;
			}
			Triggers::BeginFrame();
			DualCast::Update(a_seconds);
			LiveProjectile::SyncLoadout();
			if (!Essence::SelfTicking()) {
				Essence::Tick(Essence::PlayerActor(), a_seconds);
			}
			Tether::Update(a_seconds);
			Bloom::Update(a_seconds);
			Field::Update(a_seconds);
			Repair::Update(a_seconds);
			Portal::Update(a_seconds);
			Device::Update(a_seconds);
			Flail::Update(a_seconds);
			Flight::Update(a_seconds);
			Saw::Update(a_seconds);
			Wave::Update(a_seconds);
			Horror::Update(a_seconds);
			Telekinesis::Update(a_seconds);
			Construct::Update(a_seconds);
			Motion::Update(a_seconds);
			Kinetics::Update(a_seconds);
			Overheat::Update(a_seconds);
			Triggers::Update(a_seconds);
			Imbue::Update(a_seconds);
			Ward::Update(a_seconds);
			Cloak::Update(a_seconds);
			Boost::Update(a_seconds);
			Gravity::Update(a_seconds);
			Air::Update(a_seconds);
			Sway::Update(a_seconds);
			Amalgam::Update(a_seconds);
			Flora::Update(a_seconds);
			SlowTime::Update(a_seconds);
			Spells::Update(a_seconds);
		}

		std::int32_t NativeGetFlyingBodyCount(std::monostate)
		{
			return static_cast<std::int32_t>(Kinetics::Count());
		}

		std::int32_t NativeGetBloomCount(std::monostate)
		{
			return static_cast<std::int32_t>(Bloom::Count());
		}

		std::int32_t NativeGetFieldCount(std::monostate)
		{
			return static_cast<std::int32_t>(Field::Count());
		}

		std::int32_t NativeGetFlailCount(std::monostate)
		{
			return static_cast<std::int32_t>(Flail::Count());
		}

		std::int32_t NativeGetFlightCount(std::monostate)
		{
			return static_cast<std::int32_t>(Flight::Count());
		}

		std::int32_t NativeGetWaveCount(std::monostate)
		{
			return static_cast<std::int32_t>(Wave::Count());
		}

		std::int32_t NativeGetHorrorCount(std::monostate)
		{
			return static_cast<std::int32_t>(Horror::Count());
		}

		std::int32_t NativeGetPortalCount(std::monostate)
		{
			return static_cast<std::int32_t>(Portal::Count());
		}

		std::int32_t NativeGetTelekinesisCount(std::monostate)
		{
			return static_cast<std::int32_t>(Telekinesis::Count());
		}

		// Bodies the plugin is carrying itself rather than handing to Havok
		// through a script. Zero with pushes clearly landing means [Motion]
		// bNative is off, or every push so far has been at the player.
		std::int32_t NativeGetCarriedCount(std::monostate)
		{
			return static_cast<std::int32_t>(Motion::Count());
		}

		// --- capacity, rank, loadouts and heat ----------------------------
		// Read-only apart from the loadout switch. The plugin owns the bindings
		// and the thermal model; these exist so a HUD can draw them and so a
		// quest or bench script can drive the loadout without a keypress.

		std::int32_t NativeGetConduitRank(std::monostate)
		{
			return static_cast<std::int32_t>(Conduit::Rank());
		}

		RE::BSFixedString NativePoleaxeMoves(std::monostate, RE::BSFixedString code)
		{
			const auto value=Aetherguard::PoleaxeMoves(code.c_str()?code.c_str():"");
			return RE::BSFixedString{value.c_str()};
		}

		RE::BSFixedString NativeBuildCustomConduit(std::monostate, RE::BSFixedString a_recipe, std::int32_t completed)
		{
			return RE::BSFixedString{ ConduitClone::BuildCustom(a_recipe.c_str(),completed) };
		}

		RE::TESForm* NativeRefitPart(std::monostate, RE::BSFixedString ticket, std::int32_t index)
		{
			return ConduitClone::RefitPart(ticket.c_str(), index);
		}

		bool NativeRefitRejection(std::monostate, RE::BSFixedString ticket, std::int32_t index)
		{
			return ConduitClone::RejectedPart(ticket.c_str(), index);
		}

		RE::BSFixedString NativeFinishRefit(std::monostate, RE::BSFixedString ticket, bool accepted)
		{
			return RE::BSFixedString{ ConduitClone::FinishRefit(ticket.c_str(), accepted) };
		}

		std::int32_t NativeResearchCount(std::monostate) { return ConduitClone::ResearchCount(); }
        RE::TESForm* NativeResearchProject(std::monostate, std::int32_t i) { return ConduitClone::ResearchProject(i); }
        RE::BSFixedString NativeGetConduitGunRecipes(std::monostate, std::int32_t completed)
		{
			return RE::BSFixedString{ ConduitClone::SavedRecipes(completed) };
		}

		float NativeGetCapacity(std::monostate)
		{
			return Conduit::Capacity();
		}

		float NativeGetFusionCapacity(std::monostate)
		{
			return Conduit::FusionCapacity();
		}

		float NativeGetCapacityUsed(std::monostate)
		{
			return Grid::Compile().capacity;
		}

		bool NativeIsFusionUnlocked(std::monostate)
		{
			return Conduit::FusionUnlocked();
		}

		std::int32_t NativeGetActiveLoadout(std::monostate)
		{
			return static_cast<std::int32_t>(Grid::ActiveBank());
		}

		void NativeSetActiveLoadout(std::monostate, std::int32_t a_bank)
		{
			if (a_bank >= kEditBankBase) {
				// The screen is choosing which grid to show; nothing about casting changes.
				const auto shown = a_bank - kEditBankBase;
				g_editBank = static_cast<std::size_t>(shown) < Grid::kBankCount ? shown : -1;
				return;
			}
			if (a_bank >= 0) {
				g_editBank = -1;  // a real switch: the screen follows the live grid again
				(void)DualCast::Select(static_cast<std::size_t>(a_bank));
			}
		}

		std::int32_t NativeGetStoredLoadout(std::monostate)
		{
			return static_cast<std::int32_t>(DualCast::Stored());
		}

		void NativeSetStoredLoadout(std::monostate, std::int32_t a_bank)
		{
			if (a_bank >= 0) {
				DualCast::SetStored(static_cast<std::size_t>(a_bank));
			}
		}

		std::int32_t NativeGetFavoriteCount(std::monostate)
		{
			return static_cast<std::int32_t>(DualCast::FavoriteCount());
		}

		std::int32_t NativeGetFavoriteLive(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return -1;
			}
			return DualCast::FavoriteLive(static_cast<std::size_t>(a_slot));
		}

		std::int32_t NativeGetFavoriteStored(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return -1;
			}
			return DualCast::FavoriteStored(static_cast<std::size_t>(a_slot));
		}

		bool NativeSetFavoriteMap(std::monostate, std::int32_t a_slot, std::int32_t a_live, std::int32_t a_stored)
		{
			if (a_slot < 0) {
				return false;
			}
			return DualCast::SetFavorite(
				static_cast<std::size_t>(a_slot),
				a_live,
				a_stored);
		}

		bool NativeClearFavoriteMap(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return false;
			}
			return DualCast::ClearFavorite(static_cast<std::size_t>(a_slot));
		}

		RE::BSFixedString NativeDescribeFavorite(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ DualCast::DescribeFavorite(static_cast<std::size_t>(a_slot)).c_str() };
		}

		bool NativeApplyFavorite(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return false;
			}
			(void)DualCast::ApplyFavorite(static_cast<std::size_t>(a_slot));
			return true;
		}

		std::int32_t NativeCycleLoadout(std::monostate)
		{
			return static_cast<std::int32_t>(DualCast::Switch());
		}

		std::int32_t NativeGetLoadoutCount(std::monostate)
		{
			return static_cast<std::int32_t>(Grid::kBankCount);
		}

		RE::BSFixedString NativeDescribeLoadout(std::monostate, std::int32_t a_bank)
		{
			if (a_bank < 0) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ Grid::DescribeBank(static_cast<std::size_t>(a_bank)).c_str() };
		}

		RE::BSFixedString NativeDescribeFusion(std::monostate)
		{
			return RE::BSFixedString{ DualCast::DescribeMutation().c_str() };
		}

		RE::BSFixedString NativeDescribeBindings(std::monostate)
		{
			return RE::BSFixedString{ DualCast::DescribeBindings().c_str() };
		}

		bool NativeIsFusionHeld(std::monostate)
		{
			return DualCast::FusionRequested();
		}

		// Whether the input hook is actually receiving events. Distinguishes a
		// dead binding from a key nobody pressed, which are otherwise identical
		// from a script's point of view -- and is the first thing to check if
		// dual casting appears to do nothing.
		bool NativeIsInputLive(std::monostate)
		{
			return Input::Installed() && Input::Live();
		}

		float NativeGetHeat(std::monostate)
		{
			return Overheat::Heat();
		}

		float NativeGetHeatPercent(std::monostate)
		{
			return Overheat::Fraction();
		}

		bool NativeIsOverheated(std::monostate)
		{
			return Overheat::ShutDown();
		}

		bool NativeIsSearing(std::monostate)
		{
			return Overheat::Searing();
		}

		void NativeVentHeat(std::monostate)
		{
			Overheat::Clear();
		}

		std::int32_t NativeMagitechSocketCount(std::monostate)
		{
			return static_cast<std::int32_t>(MagiTechRuntime::SocketCount());
		}

		RE::BSFixedString NativeMagitechSocketReagent(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ MagiTechRuntime::SocketReagent(static_cast<std::size_t>(a_slot)).c_str() };
		}

		RE::BSFixedString NativeDescribeMagitechSockets(std::monostate)
		{
			return RE::BSFixedString{ MagiTechRuntime::DescribeSockets().c_str() };
		}

		bool NativeMagitechLoadNextSocket(std::monostate)
		{
			return MagiTechRuntime::LoadNextSocket();
		}

		void NativeMagitechClearSockets(std::monostate)
		{
			MagiTechRuntime::ClearSockets();
		}

		bool NativeMagitechSphereMode(std::monostate)
		{
			return MagiTechRuntime::SphereMode();
		}

		bool NativeMagitechToggleSphere(std::monostate)
		{
			return MagiTechRuntime::ToggleSphere();
		}

		void NativeMagitechSetSphere(std::monostate, bool a_on)
		{
			MagiTechRuntime::SetSphere(a_on);
		}

		RE::BSFixedString NativeMagitechFuseMode(std::monostate)
		{
			return RE::BSFixedString{ MagiTechRuntime::FuseMode().c_str() };
		}

		RE::BSFixedString NativeMagitechCycleFuse(std::monostate)
		{
			return RE::BSFixedString{ MagiTechRuntime::CycleFuse().c_str() };
		}

		void NativeMagitechSetFuse(std::monostate, RE::BSFixedString a_mode)
		{
			MagiTechRuntime::SetFuse(a_mode.c_str() ? a_mode.c_str() : "");
		}

		bool NativeMagitechHoldsCaster(std::monostate)
		{
			return MagiTechRuntime::HoldsCaster();
		}

		std::int32_t NativeMagitechStoneCount(std::monostate)
		{
			return static_cast<std::int32_t>(MagiTechRuntime::StoneCount());
		}

		RE::BSFixedString NativeMagitechStone(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ MagiTechRuntime::StoneEdid(static_cast<std::size_t>(a_slot)).c_str() };
		}

		RE::BSFixedString NativeDescribeMagitechStones(std::monostate)
		{
			return RE::BSFixedString{ MagiTechRuntime::DescribeStones().c_str() };
		}

		bool NativeMagitechLoadNextStone(std::monostate)
		{
			return MagiTechRuntime::LoadNextStone();
		}

		void NativeMagitechClearStones(std::monostate)
		{
			MagiTechRuntime::ClearStones();
		}

		bool NativeMagitechCycleStone(std::monostate, std::int32_t a_slot)
		{
			return MagiTechRuntime::CycleStone(a_slot);
		}

		void NativeMagitechClearStone(std::monostate, std::int32_t a_slot)
		{
			MagiTechRuntime::ClearStone(a_slot);
		}

		bool NativeMagitechSetStone(std::monostate, std::int32_t a_slot, RE::BSFixedString a_edid)
		{
			return MagiTechRuntime::SetStone(a_slot, a_edid.c_str() ? a_edid.c_str() : "");
		}

		std::int32_t NativeGetMagitechStoneCandidateCount(std::monostate)
		{
			return static_cast<std::int32_t>(MagiTechRuntime::StoneCandidateCount());
		}

		RE::BSFixedString NativeGetMagitechStoneCandidate(std::monostate, std::int32_t a_index)
		{
			if (a_index < 0) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ MagiTechRuntime::StoneCandidate(static_cast<std::size_t>(a_index)).c_str() };
		}

		bool NativeMagitechHoldsLauncher(std::monostate)
		{
			return MagiTechRuntime::LauncherEquipped();
		}

		RE::BSFixedString NativeDescribeMagitechMix(std::monostate)
		{
			return RE::BSFixedString{ MagiTechRuntime::DescribeMix().c_str() };
		}

		bool NativeMagitechCycleSocket(std::monostate, std::int32_t a_slot)
		{
			return MagiTechRuntime::CycleSocket(a_slot);
		}

		void NativeMagitechClearSocket(std::monostate, std::int32_t a_slot)
		{
			MagiTechRuntime::ClearSocket(a_slot);
		}

		bool NativeMagitechSetSocketReagent(std::monostate, std::int32_t a_slot, RE::BSFixedString a_reagent)
		{
			return MagiTechRuntime::SetSocketReagent(a_slot, a_reagent.c_str() ? a_reagent.c_str() : "");
		}

		std::int32_t NativeGetMagitechCandidateCount(std::monostate)
		{
			return static_cast<std::int32_t>(MagiTechRuntime::CandidateCount());
		}

		RE::BSFixedString NativeGetMagitechCandidateReagent(std::monostate, std::int32_t a_index)
		{
			if (a_index < 0) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ MagiTechRuntime::CandidateReagent(static_cast<std::size_t>(a_index)).c_str() };
		}

		RE::BSFixedString NativeGetMagitechCandidateName(std::monostate, std::int32_t a_index)
		{
			if (a_index < 0) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ MagiTechRuntime::CandidateName(static_cast<std::size_t>(a_index)).c_str() };
		}

		std::string g_lastTemplateError;
		std::string g_lastTemplateWarnings;
		// BuildTemplateRows requests the count once before reading every row.
		// Capture one consistent release warning per list refresh.
		std::string g_templateSwapWarning;

		[[nodiscard]] std::vector<Templates::Entry> FilterTemplates(std::int32_t a_filter)
		{
			switch (a_filter) {
			case 1:
				return Templates::List(true, false);
			case 2:
				return Templates::List(false, true);
			case 3:
				return Templates::ListSuggested();
			default:
				return Templates::List(false, false);
			}
		}

		void StoreTemplateResult(const Templates::ApplyResult& a_result)
		{
			g_lastTemplateError = a_result.error;
			g_lastTemplateWarnings.clear();
			for (std::size_t i = 0; i < a_result.warnings.size(); ++i) {
				if (i > 0) {
					g_lastTemplateWarnings += "; ";
				}
				g_lastTemplateWarnings += a_result.warnings[i];
			}
		}

		std::int32_t NativeGetTemplateCount(std::monostate, std::int32_t a_filter)
		{
			g_templateSwapWarning = ConduitHudSettings::Get().templateDetails ?
				Construct::SwapWarning(Spells::PendingCount() != 0) : std::string{};
			return static_cast<std::int32_t>(FilterTemplates(a_filter).size());
		}

		RE::BSFixedString NativeGetTemplateId(std::monostate, std::int32_t a_index, std::int32_t a_filter)
		{
			const auto list = FilterTemplates(a_filter);
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ list[static_cast<std::size_t>(a_index)].id.c_str() };
		}

		RE::BSFixedString NativeGetTemplateName(std::monostate, std::int32_t a_index, std::int32_t a_filter)
		{
			const auto list = FilterTemplates(a_filter);
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ list[static_cast<std::size_t>(a_index)].name.c_str() };
		}

		RE::BSFixedString NativeGetTemplateDescription(std::monostate, std::int32_t a_index, std::int32_t a_filter)
		{
			const auto list = FilterTemplates(a_filter);
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ list[static_cast<std::size_t>(a_index)].description.c_str() };
		}

		RE::BSFixedString NativeGetTemplateAuthor(std::monostate, std::int32_t a_index, std::int32_t a_filter)
		{
			const auto list = FilterTemplates(a_filter);
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ list[static_cast<std::size_t>(a_index)].author.c_str() };
		}

		RE::BSFixedString NativeGetTemplateSource(std::monostate, std::int32_t a_index, std::int32_t a_filter)
		{
			const auto list = FilterTemplates(a_filter);
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ list[static_cast<std::size_t>(a_index)].source.c_str() };
		}

		RE::BSFixedString NativeGetTemplateCaps(std::monostate, std::int32_t a_index, std::int32_t a_filter)
		{
			const auto list = FilterTemplates(a_filter);
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) {
				return RE::BSFixedString{ "" };
			}
			const auto& caps = list[static_cast<std::size_t>(a_index)].capsLine;
			if (g_templateSwapWarning.empty()) return RE::BSFixedString{ caps.c_str() };
			return RE::BSFixedString{ (g_templateSwapWarning + " " + caps).c_str() };
		}

		bool NativeGetTemplateFusion(std::monostate, std::int32_t a_index, std::int32_t a_filter)
		{
			const auto list = FilterTemplates(a_filter);
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) {
				return false;
			}
			return list[static_cast<std::size_t>(a_index)].fusion;
		}

		RE::BSFixedString NativeGetTemplateFusionLine(std::monostate, std::int32_t a_index, std::int32_t a_filter)
		{
			const auto list = FilterTemplates(a_filter);
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ list[static_cast<std::size_t>(a_index)].fusionLine.c_str() };
		}

		RE::BSFixedString NativeGetTemplateAutoLoadLine(std::monostate, std::int32_t a_index, std::int32_t a_filter)
		{
			const auto list = FilterTemplates(a_filter);
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ list[static_cast<std::size_t>(a_index)].autoLoadLine.c_str() };
		}

		bool NativeApplyTemplate(std::monostate, RE::BSFixedString a_id, bool a_personal)
		{
			const auto result = Templates::Apply(a_id.c_str(), a_personal);
			StoreTemplateResult(result);
			return result.ok;
		}

		bool NativeApplySuggested(std::monostate, RE::BSFixedString a_id)
		{
			const auto result = Templates::ApplySuggested(a_id.c_str());
			StoreTemplateResult(result);
			return result.ok;
		}

		bool NativeKeepSuggested(std::monostate, RE::BSFixedString a_id)
		{
			const auto result = Templates::KeepSuggested(a_id.c_str());
			StoreTemplateResult(result);
			return result.ok;
		}

		bool NativeSaveTemplate(
			std::monostate,
			RE::BSFixedString a_name,
			RE::BSFixedString a_description,
			bool              a_fusion)
		{
			const auto result = Templates::SavePersonal(a_name.c_str(), a_description.c_str(), {}, a_fusion);
			StoreTemplateResult(result);
			return result.ok;
		}

		bool NativeDeleteTemplate(std::monostate, RE::BSFixedString a_name)
		{
			const bool ok = Templates::DeletePersonal(a_name.c_str());
			g_lastTemplateError = ok ? "" : "template not found";
			g_lastTemplateWarnings.clear();
			return ok;
		}

		bool NativeRenameTemplate(std::monostate, RE::BSFixedString a_old, RE::BSFixedString a_new)
		{
			const bool ok = Templates::RenamePersonal(a_old.c_str(), a_new.c_str());
			g_lastTemplateError = ok ? "" : "rename failed";
			g_lastTemplateWarnings.clear();
			return ok;
		}

		void NativeReloadTemplates(std::monostate)
		{
			Templates::Init();
		}

		bool NativeExportTemplate(std::monostate, RE::BSFixedString a_id)
		{
			const auto result = Templates::ExportPersonal(a_id.c_str());
			StoreTemplateResult(result);
			return result.ok;
		}

		bool NativeImportDroppedTemplates(std::monostate)
		{
			const auto result = Templates::ImportDropped();
			StoreTemplateResult(result);
			return result.ok;
		}

		RE::BSFixedString NativeGetTemplateFolder(std::monostate, std::int32_t a_kind)
		{
			return RE::BSFixedString{ Templates::FolderPath(a_kind).c_str() };
		}

		// ---- Arcane Brewing (Brewing.h). The F7 Spell Grid's Brewing mode
		// reads rows one at a time, like the template list.
		bool NativeIsBrewingAvailable(std::monostate)
		{
			return Brewing::Available();
		}

		std::int32_t NativeGetBrewReagentCount(std::monostate)
		{
			return Brewing::ReagentCount();
		}

		RE::BSFixedString NativeGetBrewReagentRow(std::monostate, std::int32_t a_index)
		{
			return RE::BSFixedString{ Brewing::ReagentRow(a_index).c_str() };
		}

		void NativeSetBrewPick(std::monostate, std::int32_t a_slot, std::int32_t a_reagent)
		{
			Brewing::SetPick(a_slot, a_reagent);
		}

		void NativeClearBrewPicks(std::monostate)
		{
			Brewing::ClearPicks();
		}

		RE::BSFixedString NativeGetBrewPicks(std::monostate)
		{
			return RE::BSFixedString{ Brewing::Picks().c_str() };
		}

		RE::BSFixedString NativeGetBrewPreview(std::monostate)
		{
			return RE::BSFixedString{ Brewing::Preview().c_str() };
		}

		std::int32_t NativeBrewNow(std::monostate, std::int32_t a_count)
		{
			return Brewing::Brew(a_count);
		}

		RE::BSFixedString NativeGetBrewStatus(std::monostate)
		{
			return RE::BSFixedString{ Brewing::Status().c_str() };
		}

		void NativeSetBrewPurify(std::monostate, bool a_on)
		{
			Brewing::SetPurify(a_on);
		}

		bool NativeRegisterBrewSubstance(std::monostate, RE::BSFixedString a_id, RE::BSFixedString a_name,
			RE::BSFixedString a_withdrawal, float a_severity)
		{
			return Brewing::RegisterSubstance(a_id.c_str(), a_name.c_str(), a_withdrawal.c_str(), a_severity);
		}

		bool NativeRegisterBrewTrait(std::monostate, RE::BSFixedString a_id, RE::BSFixedString a_name, bool a_poison,
			RE::BSFixedString a_effect, float a_mag, float a_dur, bool a_overTime)
		{
			return Brewing::RegisterTrait(a_id.c_str(), a_name.c_str(), a_poison, a_effect.c_str(), a_mag, a_dur, a_overTime);
		}

		bool NativeRegisterBrewReagent(std::monostate, RE::BSFixedString a_edid, RE::BSFixedString a_rarity,
			RE::BSFixedString a_traits, RE::BSFixedString a_addiction)
		{
			return Brewing::RegisterReagent(a_edid.c_str(), a_rarity.c_str(), a_traits.c_str(), a_addiction.c_str());
		}

		bool NativeOpenTemplateFolder(std::monostate, std::int32_t a_kind)
		{
			return Templates::OpenFolder(a_kind);
		}

		RE::BSFixedString NativeGetLastSharePath(std::monostate)
		{
			return RE::BSFixedString{ Templates::LastSharePath().c_str() };
		}

		bool NativeRestoreSession(std::monostate)
		{
			return Templates::RestoreSession();
		}

		RE::BSFixedString NativeGetLastTemplateError(std::monostate)
		{
			return RE::BSFixedString{ g_lastTemplateError.c_str() };
		}

		RE::BSFixedString NativeGetLastTemplateWarnings(std::monostate)
		{
			return RE::BSFixedString{ g_lastTemplateWarnings.c_str() };
		}

		std::int32_t NativeGetTemplateHotkeyCount(std::monostate)
		{
			return static_cast<std::int32_t>(Templates::HotkeyCount());
		}

		RE::BSFixedString NativeGetTemplateHotkeyLabel(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ Templates::HotkeyLabel(static_cast<std::size_t>(a_slot)).c_str() };
		}

		RE::BSFixedString NativeGetTemplateHotkeyId(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ Templates::HotkeyId(static_cast<std::size_t>(a_slot)).c_str() };
		}

		RE::BSFixedString NativeGetTemplateHotkeyName(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ Templates::HotkeyName(static_cast<std::size_t>(a_slot)).c_str() };
		}

		bool NativeGetTemplateHotkeyPersonal(std::monostate, std::int32_t a_slot)
		{
			return a_slot >= 0 && Templates::HotkeyPersonal(static_cast<std::size_t>(a_slot));
		}

		bool NativeSetTemplateHotkey(std::monostate, std::int32_t a_slot, RE::BSFixedString a_id, bool a_personal)
		{
			if (a_slot < 0) {
				g_lastTemplateError = "invalid hotkey slot";
				g_lastTemplateWarnings.clear();
				return false;
			}
			const bool ok = Templates::SetHotkey(static_cast<std::size_t>(a_slot), a_id.c_str(), a_personal);
			g_lastTemplateError = ok ? "" : "could not bind template hotkey";
			g_lastTemplateWarnings.clear();
			return ok;
		}

		bool NativeClearTemplateHotkey(std::monostate, std::int32_t a_slot)
		{
			if (a_slot < 0) {
				return false;
			}
			return Templates::ClearHotkey(static_cast<std::size_t>(a_slot));
		}

		bool NativeTryAnchorageWarp(std::monostate)
		{
			return Anchorage::TryRiftWarp();
		}

		RE::TESObjectREFR* NativeGetAnchorageMarker(std::monostate)
		{
			return Anchorage::WarpMarker();
		}

		bool NativeCanClaimAnchorage(std::monostate, std::int32_t a_mode)
		{
			return Anchorage::CanClaim(a_mode);
		}

		bool NativeClaimAnchorage(std::monostate, std::int32_t a_mode)
		{
			return Anchorage::ClaimHatchling(a_mode);
		}

		std::int32_t NativeGetAnchoragePhase(std::monostate)
		{
			return static_cast<std::int32_t>(Anchorage::CurrentPhase());
		}

		bool NativePlayerInAnchorage(std::monostate)
		{
			return Anchorage::PlayerInSystem();
		}

		RE::BGSKeyword* NativeGetBiometalKeyword(std::monostate)
		{
			return Anchorage::HullKeyword();
		}

		std::int32_t NativeGetAnchoragePhaseSeconds(std::monostate)
		{
			return static_cast<std::int32_t>(Anchorage::SecondsUntilNextPhase());
		}

		std::int32_t NativeGetAnchorageSeedsLeft(std::monostate)
		{
			return Anchorage::SeedsLeftThisBloom();
		}

		float NativeGetAnchorageSeedQuality(std::monostate)
		{
			return Anchorage::SeedQuality();
		}

		float NativeGetAnchorageBonding(std::monostate)
		{
			return Anchorage::Bonding();
		}

		std::int32_t NativeGetAnchorageAuctionCost(std::monostate)
		{
			return Anchorage::AuctionCost();
		}

		std::int32_t NativeGetAnchorageCredits(std::monostate)
		{
			return Anchorage::PlayerCredits();
		}

		bool NativeCanChoirSing(std::monostate)
		{
			return Anchorage::CanChoirSing();
		}

		bool NativeTryChoirSing(std::monostate)
		{
			return Anchorage::TryChoirSing();
		}

		RE::BSFixedString NativeGetAnchorageHudLine(std::monostate)
		{
			return RE::BSFixedString{ Anchorage::DescribeHud().c_str() };
		}

		RE::TESForm* NativeGetAnchorageSourceItem(std::monostate)
		{
			return Anchorage::PickSourceItem();
		}

		bool NativeCanBoardRift(std::monostate)
		{
			return RiftDungeon::CanBoard();
		}

		bool NativeTryBoardRift(std::monostate)
		{
			return RiftDungeon::TryBoard();
		}

		bool NativeCanAdvanceRift(std::monostate)
		{
			return RiftDungeon::CanAdvance();
		}

		bool NativeTryAdvanceRift(std::monostate)
		{
			return RiftDungeon::TryAdvance();
		}

		bool NativeRegenerateRiftFloor(std::monostate)
		{
			return RiftDungeon::RegenerateFloor();
		}

		bool NativeReturnRiftToStart(std::monostate)
		{
			return RiftDungeon::ReturnToStart();
		}

		bool NativeExitRiftToSpine(std::monostate)
		{
			return RiftDungeon::ExitToSpine();
		}

		bool NativeCanClaimRiftBloom(std::monostate)
		{
			return RiftDungeon::CanClaimBloom();
		}

		bool NativeClaimRiftBloom(std::monostate)
		{
			return RiftDungeon::ClaimBloom();
		}

		bool NativeRiftRunActive(std::monostate)
		{
			return RiftDungeon::RunActive();
		}

		bool NativePlayerInRift(std::monostate)
		{
			return RiftDungeon::PlayerInRift();
		}

		bool NativeIsRiftBloomFloor(std::monostate)
		{
			return RiftDungeon::IsBloomFloor();
		}

		std::int32_t NativeGetRiftFloor(std::monostate)
		{
			return RiftDungeon::FloorIndex();
		}

		std::int32_t NativeGetRiftEncounter(std::monostate)
		{
			return static_cast<std::int32_t>(RiftDungeon::CurrentEncounter());
		}

		std::int32_t NativeGetRiftFeature(std::monostate)
		{
			return static_cast<std::int32_t>(RiftDungeon::CurrentFeature());
		}

		float NativeGetRiftFloorGravity(std::monostate)
		{
			return RiftDungeon::FloorGravity();
		}

		float NativeGetRiftCorruption(std::monostate)
		{
			return RiftDungeon::Corruption();
		}

		float NativeGetRiftMapStability(std::monostate)
		{
			return RiftDungeon::MapStability();
		}

		RE::BSFixedString NativeGetRiftTheme(std::monostate)
		{
			return RiftDungeon::ThemeName();
		}

		RE::BSFixedString NativeGetRiftHudLine(std::monostate)
		{
			return RiftDungeon::DescribeHud();
		}

		RE::TESObjectREFR* NativeGetRiftSpine(std::monostate)
		{
			return RiftDungeon::SpineMarker();
		}

		RE::TESObjectREFR* NativeGetRiftAnchor(std::monostate)
		{
			return RiftDungeon::AnchorMarker();
		}

		RE::TESObjectREFR* NativeGetRiftFloorSpawn(std::monostate)
		{
			return RiftDungeon::FloorSpawnMarker();
		}

		RE::TESForm* NativeGetRiftRewardItem(std::monostate)
		{
			return RiftDungeon::PickRewardItem();
		}

		std::int32_t NativeGetRiftRewardCount(std::monostate)
		{
			return RiftDungeon::RewardCount();
		}

		bool NativeIsRiftBossFloor(std::monostate)
		{
			return RiftDungeon::IsBossFloor();
		}

		float NativeGetRiftDifficulty(std::monostate)
		{
			return RiftDungeon::Difficulty();
		}

		std::int32_t NativeGetRiftSeed(std::monostate)
		{
			return static_cast<std::int32_t>(RiftDungeon::RunSeed());
		}

		RE::TESObjectREFR* NativeGetVeilMireMarker(std::monostate)
		{
			// Option A: descent / cave-return land on the Veil Nursery
			// overlay pad (COC), not Arc_CELL_VeilMire.
			if (auto* coc = SFCF::Forms::ByEditorID<RE::TESObjectREFR>(
					"Arc_REFR_VeilNurseryCOC")) {
				return coc;
			}
			if (auto* ship = SFCF::Forms::ByEditorID<RE::TESObjectREFR>(
					"Arc_REFR_VeilNurseryShipMarker")) {
				return ship;
			}
			return Myconidra::MireMarker();
		}

		RE::TESObjectREFR* NativeGetVeilMireCaveMarker(std::monostate)
		{
			// Pad ÃƒÂ¢Ã¢â‚¬Â Ã¢â‚¬â„¢ the Veil Mire cave: Myconidra::MireMarker() prefers the
			// Rift companion's cave (RiftBind.json), else sMireMarker.
			return Myconidra::MireMarker();
		}

		void NativeRegisterMyconidra(std::monostate, RE::TESObjectREFR* a_ref)
		{
			Myconidra::RegisterActor(a_ref ? a_ref->As<RE::Actor>() : nullptr);
		}

		void NativeRegisterHydromeycel(std::monostate, RE::TESObjectREFR* a_ref)
		{
			Hydromeycel::RegisterActor(a_ref ? a_ref->As<RE::Actor>() : nullptr);
		}

		void NativeNotifyHydromeycelDeath(std::monostate, RE::TESObjectREFR* a_ref)
		{
			Hydromeycel::OnDeath(a_ref ? a_ref->As<RE::Actor>() : nullptr);
		}

		std::int32_t NativeGetHydromeycelState(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Hydromeycel::State(a_ref ? a_ref->As<RE::Actor>() : nullptr);
		}

		void NativeNotifyMyconidraDeath(std::monostate, RE::TESObjectREFR* a_ref)
		{
			Myconidra::OnDeath(a_ref ? a_ref->As<RE::Actor>() : nullptr);
		}

		void NativeNotifyMyconidraFeed(std::monostate, RE::TESObjectREFR* a_ref)
		{
			Myconidra::OnFeed(a_ref ? a_ref->As<RE::Actor>() : nullptr);
		}

		std::int32_t NativeGetMyconidraHunger(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Myconidra::HungerState(a_ref ? a_ref->As<RE::Actor>() : nullptr);
		}

		bool NativeMyconidraEggReady(std::monostate, RE::TESObjectREFR* a_egg)
		{
			return Myconidra::EggReady(a_egg);
		}

		void NativeNotifyMyconidraEggHatch(std::monostate, RE::TESObjectREFR* a_egg)
		{
			Myconidra::OnEggHatch(a_egg);
		}

		void NativeNotifyMyconidraEggDestroyed(std::monostate, RE::TESObjectREFR* a_egg)
		{
			Myconidra::OnEggDestroyed(a_egg);
		}

		RE::TESForm* NativeGetMyconidraJuvenile(std::monostate)
		{
			return SFCF::Forms::ByEditorID("Arc_NPC_MyconidraJuvenile");
		}

		RE::TESForm* NativeGetSporeCluster(std::monostate)
		{
			return SFCF::Forms::ByEditorID("Arc_Misc_SporeCluster");
		}

		RE::BSFixedString NativeEncodeCurrentKit(std::monostate)
		{
			return RE::BSFixedString{ Casters::EncodeCurrent().c_str() };
		}

		bool NativeGiveCasterKit(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_kit)
		{
			auto* actor = a_ref ? a_ref->As<RE::Actor>() : nullptr;
			return Casters::Give(actor, a_kit.c_str() ? a_kit.c_str() : "");
		}

		bool NativeGiveCurrentKit(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Casters::GiveCurrent(a_ref ? a_ref->As<RE::Actor>() : nullptr);
		}

		RE::BSFixedString NativeGetCasterKit(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return RE::BSFixedString{ Casters::Kit(a_ref ? a_ref->As<RE::Actor>() : nullptr).c_str() };
		}

		bool NativeClearCasterKit(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Casters::ClearKit(a_ref ? a_ref->As<RE::Actor>() : nullptr);
		}

		bool NativeIsCaster(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Casters::IsCaster(a_ref ? a_ref->As<RE::Actor>() : nullptr);
		}

		bool NativeCastForNpc(std::monostate, RE::TESObjectREFR* a_ref)
		{
			auto* actor = a_ref ? a_ref->As<RE::Actor>() : nullptr;
			return actor && Spells::Cast(actor);
		}

		RE::TESForm* NativeGetThornSac(std::monostate)
		{
			return SFCF::Forms::ByEditorID("Arc_Misc_ThornSac");
		}

		RE::TESForm* NativeGetRyujinContract(std::monostate)
		{
			return SFCF::Forms::ByEditorID("Arc_Book_RyujinThornContract");
		}

		RE::TESForm* NativeGetRyujinPayout(std::monostate)
		{
			return SFCF::Forms::ByEditorID("Arc_Misc_RyujinPayout");
		}

		std::int32_t NativeGetRyujinThornStage(std::monostate)
		{
			return Myconidra::RyujinStage();
		}

		void NativeSetRyujinThornStage(std::monostate, std::int32_t a_stage)
		{
			Myconidra::SetRyujinStage(a_stage);
		}

		bool NativeOfferRyujinThornContract(std::monostate)
		{
			return Myconidra::OfferRyujinContract();
		}
	}

	bool CastSpell(RE::Actor* a_caster, RE::SpellItem* a_spell, RE::TESObjectREFR* a_target)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		// arc_conduitcast falls back to the caster when the target is None, and some
		// callers passed the caster on purpose: either way a fire bolt or a hazard
		// landed on the player. Only a self spell may target its caster.
		if ((!a_target || a_target == a_caster) && !Targeting::IsSelfSpell(a_spell)) {
			static std::unordered_set<RE::TESFormID> warned;
			if (warned.insert(a_spell->GetFormID()).second) {
				REX::WARN("[VmBridge] refused {:08X} on its own caster {:08X} (no target, not a self spell).",
					a_spell->GetFormID(), a_caster->GetFormID());
			}
			return false;
		}
		if (!a_target) {
			a_target = a_caster;
		}

		// A fused cast's element shows on whatever it lands on (static record,
		// before the runtime swap below).
		FusionLook::OnApply(a_caster, a_spell, a_target);
		// A trigger branch delivers its share of the parent's energy, not the
		// payload's full authored magnitude (TriggerPower), plus its school effect.
		const float formScale = ConduitClone::EquippedForm(a_caster) == ConduitClone::WeaponForm::SMG ? 0.65f : 1.0f;
		const float triggerScale = TriggerPower::ScaleFor(a_spell) * formScale;
		TriggerPower::OnApply(a_caster, a_spell, a_target);
		VolatileCorpse::OnApply(a_caster, a_spell, a_target);
		PrimingResidue::OnApply(a_caster, a_spell, a_target);
		SurfaceRide::OnApply(a_caster, a_spell, a_target);

		// Pooled runtime copy of a catalog rune ([SpellDB] bRuntimeSpells; the
		// checks above ran on the static record, which carries the same data).
		a_spell = SpellForms::ForCast(a_spell, a_caster, triggerScale);
		SpellForms::NoteCast(a_spell);

		// Native path first: the engine's Actor::DoCombatSpellApply, the very
		// function arc_conduitcast's DoCombatSpellApply native jumps to, without
		// the VM round trip ([SpellDB] bNativeCast). Papyrus below is the fallback.
		if (NativeCast::Apply(a_caster, a_spell, a_target)) {
			return true;
		}

		auto* vm = GetVM();
		if (!vm) {
			if (!g_warnedDispatch) {
				REX::WARN("[VmBridge] Papyrus VM unavailable; nothing can be cast.");
				g_warnedDispatch = true;
			}
			return false;
		}

		const RE::BSFixedString scriptName{ kCastScript };
		const RE::BSFixedString functionName{ kCastFn };

		const bool dispatched = vm->DispatchStaticCall(
			scriptName,
			functionName,
			[&](RE::BSScrapArray<RE::BSScript::Variable>& a_args) {
				a_args.clear();

				RE::BSScript::Variable casterVar;
				RE::BSScript::Variable spellVar;
				RE::BSScript::Variable targetVar;
				RE::BSScript::PackVariable(casterVar, a_caster);
				RE::BSScript::PackVariable(spellVar, a_spell);
				RE::BSScript::PackVariable(targetVar, a_target);

				a_args.push_back(casterVar);
				a_args.push_back(spellVar);
				a_args.push_back(targetVar);
				return true;
			},
			nullptr,
			0);

		if (dispatched) {
			StaticMark::NoteSpell(a_spell, a_target);
		}

		if (!dispatched && !g_warnedDispatch) {
			REX::WARN(
				"[VmBridge] '{}.{}' did not dispatch - is {}.pex installed in Data\\Scripts?",
				kCastScript,
				kCastFn,
				kCastScript);
			g_warnedDispatch = true;
		}

		return dispatched;
	}

	bool DisarmWhip(RE::Actor* wielder, RE::Actor* target, RE::TESForm* weapon, bool left)
	{
		return wielder && target && weapon && DispatchScript("arc_whipdisarm", "ReleaseGrip",
		    wielder, target, weapon, static_cast<std::int32_t>(left));
	}

	bool YankVictim(RE::Actor* a_victim, RE::TESObjectREFR* a_toward, float a_force)
	{
		if (!a_victim || !a_toward || a_force <= 0.0f) {
			return false;
		}
		return DispatchCast(kYankFn, a_victim, a_toward, a_force);
	}

	bool DashCaster(RE::Actor* a_caster, const RE::NiPoint3& a_dest, float a_speed)
	{
		if (!a_caster || a_speed <= 0.0f) {
			return false;
		}
		return DispatchCast(kDashFn, a_caster, a_dest.x, a_dest.y, a_dest.z, a_speed);
	}

	bool StopDash(RE::Actor* a_caster)
	{
		if (!a_caster) {
			return false;
		}
		return DispatchCast(kStopDashFn, a_caster);
	}

	bool SetFloraHarvested(RE::TESObjectREFR* a_flora, bool a_harvested)
	{
		if (!a_flora) {
			return false;
		}
		return DispatchCast(kHarvestFn, a_flora, a_harvested);
	}

	bool SetCellGravity(RE::TESObjectCELL* a_cell, float a_scale)
	{
		if (!a_cell) {
			return false;
		}
		return DispatchCast(kGravityFn, static_cast<RE::TESForm*>(a_cell), a_scale);
	}

	bool RagdollVictim(RE::Actor* a_victim)
	{
		if (!a_victim) {
			return false;
		}
		return DispatchCast(kRagdollFn, a_victim);
	}

	bool KnockOutVictim(RE::Actor* a_victim)
	{
		if (!a_victim) {
			return false;
		}
		return DispatchCast(kKnockOutFn, a_victim);
	}

	bool ShoveVictim(RE::TESObjectREFR* a_from, RE::Actor* a_actor, float a_force)
	{
		if (!a_from || !a_actor || a_force <= 0.0f) {
			return false;
		}
		return DispatchCast(kShoveFn, a_from, a_actor, a_force);
	}

	// Effect shaders are passed by FormID rather than as a typed form. Packing
	// a TESForm* into an EffectShader parameter would need the VM to accept our
	// pointer as that exact script type, whereas an Int and a cast on the
	// Papyrus side is checked by the VM itself and cannot be got wrong here.
	bool PlayShader(std::uint32_t a_shader, RE::TESObjectREFR* a_target, float a_duration)
	{
		if (!a_shader || !a_target) {
			return false;
		}
		return DispatchCast(
			kPlayShaderFn,
			static_cast<std::int32_t>(a_shader),
			a_target,
			a_duration);
	}

	bool StopShader(std::uint32_t a_shader, RE::TESObjectREFR* a_target)
	{
		if (!a_shader || !a_target) {
			return false;
		}
		return DispatchCast(kStopShaderFn, static_cast<std::int32_t>(a_shader), a_target);
	}

	bool PlaceExplosion(std::uint32_t a_explosion, RE::TESObjectREFR* a_at)
	{
		if (!a_explosion || !a_at) {
			return false;
		}
		return DispatchCast(kExplosionFn, static_cast<std::int32_t>(a_explosion), a_at);
	}

	namespace
	{
		// Delivery modules anchor their spell's hazard on the caster and (sometimes) move it
		// afterwards: the fire / frost / disease area went off on the player. A hazard is
		// never placed on the player; anchor it on the target or the delivery's spot.
		[[nodiscard]] bool RefuseOnPlayer(std::uint32_t a_hazard, RE::TESObjectREFR* a_at)
		{
			if (a_at != RE::PlayerCharacter::GetSingleton()) {
				return false;
			}
			static std::unordered_set<std::uint32_t> told;
			if (told.insert(a_hazard).second) {
				REX::INFO("[VmBridge] refused hazard {:08X} on the player.", a_hazard);
			}
			return true;
		}
	}

	bool PlaceHazard(std::uint32_t a_hazard, RE::TESObjectREFR* a_at)
	{
		if (!a_hazard || !a_at || RefuseOnPlayer(a_hazard, a_at)) {
			return false;
		}
		return DispatchCast(kHazardFn, static_cast<std::int32_t>(a_hazard), a_at);
	}

	bool PlaceTrackedHazard(std::uint32_t a_hazard, RE::TESObjectREFR* a_at)
	{
		if (!a_hazard || !a_at || RefuseOnPlayer(a_hazard, a_at)) {
			return false;
		}
		return DispatchCast(kTrackedHazardFn, static_cast<std::int32_t>(a_hazard), a_at);
	}

	bool SpawnSummon(RE::Actor* owner, std::uint32_t base, std::int32_t ticket,
		const RE::NiPoint3& pos, float scale, float life)
	{
		return DispatchScript("arc_summonactor", "Spawn", owner, static_cast<std::int32_t>(base),
			ticket, pos.x, pos.y, pos.z, scale, life);
	}

	bool PlaceForm(std::uint32_t a_form, RE::TESObjectREFR* a_at)
	{
		if (!a_form || !a_at) {
			return false;
		}
		return DispatchCast(kPlaceFormFn, static_cast<std::int32_t>(a_form), a_at);
	}

	bool PlaceOverlayProp(
		std::uint32_t      a_form,
		RE::TESObjectREFR* a_at,
		float              a_x,
		float              a_y,
		float              a_z,
		float              a_yaw)
	{
		if (!a_form || !a_at) {
			return false;
		}
		return DispatchCast(
			kPlaceOverlayFn,
			static_cast<std::int32_t>(a_form),
			a_at,
			a_x,
			a_y,
			a_z,
			a_yaw);
	}

	bool PlaceBarrier(std::uint32_t a_form, RE::TESObjectREFR* a_at)
	{
		if (!a_form || !a_at) {
			return false;
		}
		return DispatchCast(kPlaceBarrierFn, static_cast<std::int32_t>(a_form), a_at);
	}

	bool PoseBarrier(
		RE::TESObjectREFR*  a_ref,
		const RE::NiPoint3& a_pos,
		float               a_yawDegrees,
		float               a_scale)
	{
		if (!a_ref) {
			return false;
		}
		return DispatchCast(
			kPoseBarrierFn, a_ref, a_pos.x, a_pos.y, a_pos.z, a_yawDegrees, a_scale);
	}

	bool PlaceConstruct(std::uint32_t a_form, RE::TESObjectREFR* a_at)
	{
		if (!a_form || !a_at) {
			return false;
		}
		return DispatchCast(kPlaceConstructFn, static_cast<std::int32_t>(a_form), a_at);
	}

    namespace ChainPool {
        namespace Refs = SFCF::DynamicForms::Refs;
        constexpr char owner[]="ArcaneConduit.ChainBodies";
        struct Entry {unsigned ticket,id,base;};
        std::vector<Entry> live;
        unsigned reports{};
        bool owns(RE::TESObjectREFR* r,Entry e) {
            auto* base=r?r->GetBaseObject().get():nullptr;
            return base && base->GetFormID()==e.base && Refs::Data(r)==e.ticket;
        }
    }

    void RetireChainLinks() {
        using namespace ChainPool;
        std::erase_if(live,[](Entry e) {
            auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(e.id);
            if(!owns(ref,e)) return true;
            if(ChainDynamics::registry.alive(e.ticket,e.id,e.base)) return false;
            const auto* single=SFCF::Forms::ByEditorID("Arc_ACTI_ChainLink");
            return Refs::Remove(ref,!single || single->GetFormID()!=e.base);
        });
    }

    bool PlaceChainLink(unsigned ticket,unsigned form,RE::TESObjectREFR* at,const RE::NiPoint3& pos)
    {
        using namespace ChainPool;
        if (!at || !at->GetFormID() || !form || !ticket || !ChainDynamics::registry.alive(ticket,0,0)) return false;
        auto* base=RE::TESForm::LookupByID(form);
        if(!base || base->GetFormType()!=RE::FormType::kACTI) return false;
        // The staged reference service places disabled, positions in world
        // coordinates and enables before callback. No Game.GetForm on FF/FE IDs.
        static const bool registered=[] {Refs::RegisterTransientOwner(ChainPool::owner);return true;}();
        (void)registered;
        Refs::Spot spot;
        spot.at=at;spot.usePosition=true;
        spot.x=pos.x;spot.y=pos.y;spot.z=pos.z;
        const unsigned cell=at->parentCell?at->parentCell->GetFormID():0;
        if(!cell) return false;
        bool queued=Refs::Place(ChainPool::owner,base,spot,ticket,[ticket,form,cell](RE::TESObjectREFR* ref) {
            Entry e{ticket,ref?ref->GetFormID():0u,form};
            const bool owned=owns(ref,e);
            const bool accepted=owned && ref->parentCell && ref->parentCell->GetFormID()==cell &&
                ChainDynamics::registry.alive(ticket,e.id,form);
            if(accepted) {
                live.push_back(e);
                if(!DispatchScript("arc_chainlink","Wake",static_cast<std::int32_t>(ticket),ref) && reports<64)
                    REX::WARN("[ChainPlace] ticket={} wake dispatch failed",ticket);
            }
            else if(owned) (void)Refs::Remove(ref);
            if(reports++<64) REX::INFO("[ChainPlace] ticket={} base={:08X} ref={:08X} accepted={}",ticket,form,e.id,accepted);
        });
        if(queued) return true;
        if(reports++<64) REX::INFO("[ChainPlace] ticket={} using script fallback",ticket);
        return DispatchScript("arc_chainlink","PlaceById",static_cast<std::int32_t>(ticket),
            static_cast<std::int32_t>(form),static_cast<std::int32_t>(at->GetFormID()),pos.x,pos.y,pos.z);
    }

    bool PlaceConstructAt(std::uint32_t a_form, RE::TESObjectREFR* a_at, const RE::NiPoint3& a_pos)
	{
		if (!a_form || !a_at) {
			return false;
		}
		return DispatchCast(kPlaceConstructAtFn, static_cast<std::int32_t>(a_form), a_at, a_pos.x, a_pos.y, a_pos.z);
	}

	namespace
	{
		// A hazard at a point is still refused when the point is on the player (an orb's
		// launch point, a field with no target at the caster's feet): same rule as RefuseOnPlayer.
		[[nodiscard]] bool RefuseNearPlayer(std::uint32_t a_hazard, const RE::NiPoint3& a_pos)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || player->GetPosition().GetDistance(a_pos) > 2.0f) {
				return false;
			}
			static std::unordered_set<std::uint32_t> told;
			if (told.insert(a_hazard).second) {
				REX::INFO("[VmBridge] refused hazard {:08X} within 2 m of the player.", a_hazard);
			}
			return true;
		}
	}

	bool PlaceHazardAt(std::uint32_t a_hazard, RE::TESObjectREFR* a_at, const RE::NiPoint3& a_pos)
	{
		// The HAZD is moved to a_pos before it is enabled, so the anchor may be the player.
		if (!a_hazard || !a_at || RefuseNearPlayer(a_hazard, a_pos)) {
			return false;
		}
		return DispatchCast(kHazardAtFn, static_cast<std::int32_t>(a_hazard), a_at, a_pos.x, a_pos.y, a_pos.z);
	}

	bool PlaceTrackedHazardAt(std::uint32_t a_hazard, RE::TESObjectREFR* a_at, const RE::NiPoint3& a_pos)
	{
		if (!a_hazard || !a_at || RefuseNearPlayer(a_hazard, a_pos)) {
			return false;
		}
		return DispatchCast(kTrackedHazardAtFn, static_cast<std::int32_t>(a_hazard), a_at, a_pos.x, a_pos.y, a_pos.z);
	}

	bool DamageConstruct(RE::TESObjectREFR* a_ref, float a_damage)
	{
		if (!a_ref || a_damage <= 0.0f) {
			return false;
		}
		return DispatchCast(kDamageConstructFn, a_ref, a_damage);
	}

	bool DeleteConstruct(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return false;
		}
		if (SFCF::ChangeFormSidecar::Release(a_ref)) {
			return true;
		}
		SFCF::ChangeFormSidecar::Forget(a_ref);
		return DispatchCast(kDeleteConstructFn, a_ref);
	}

	bool DropAllItems(RE::TESObjectREFR* a_from)
	{
		if (!a_from) {
			return false;
		}

		struct Pending
		{
			RE::TESBoundObject*                       object{ nullptr };
			RE::BSTSmartPointer<RE::TBO_InstanceData> instanceData;
			RE::BSTSmartPointer<RE::ExtraDataList>    extra;
			std::int32_t                              count{ 0 };
		};
		std::vector<Pending> pending;
		a_from->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
			if (!a_item.object) {
				return RE::BSContainer::ForEachResult::kContinue;
			}
			if (a_item.stacks.empty()) {
				pending.push_back({ a_item.object, a_item.instanceData, {}, 1 });
				return RE::BSContainer::ForEachResult::kContinue;
			}
			for (const auto& stack : a_item.stacks) {
				if (stack.count <= 0) {
					continue;
				}
				pending.push_back({
					a_item.object,
					a_item.instanceData,
					stack.extra,
					static_cast<std::int32_t>(stack.count)
				});
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});

		auto origin = a_from->GetPosition();
		origin.z += 8.0f;
		RE::NiPoint3 rot{};
		std::uint32_t dropped = 0;
		for (auto& job : pending) {
			if (dropped >= 512) {
				break;
			}
			std::uint32_t         handle = 0;
			RE::RemoveItemRequest req;
			req.object = job.object;
			req.instanceData = job.instanceData;
			req.extra = job.extra.get();
			req.count = std::max(1, job.count);
			req.reason = RE::ITEM_TRANSFER_REASON::kDropping;
			req.dropLocation = &origin;
			req.dropRotation = &rot;
			a_from->RemoveItem(handle, req);
			++dropped;
		}

		if (Config::Get().Verbose()) {
			REX::DEBUG("[Amalgam] spilled {} inventory stack(s) at the corpse.", dropped);
		}
		return dropped > 0 || pending.empty();
	}

	bool NotifyHud(const char* a_text)
	{
		if (!a_text || !*a_text) {
			return false;
		}
		return DispatchCast(kNotifyHudFn, RE::BSFixedString{ a_text });
	}

	bool SpawnWeave(WeaveVisual::Ticket id, WeaveVisual::Kind kind, RE::TESObjectREFR* anchor)
	{
		return DispatchScript("arc_weavefx","Spawn",id,static_cast<std::int32_t>(kind),anchor);
	}
	static bool BindWeave(std::monostate, std::int32_t id, RE::TESObjectREFR* ref)
	{
		return WeaveVisual::Attach(id,ref);
	}
	static float ReadWeave(std::monostate, std::int32_t id, std::int32_t axis)
	{
		return WeaveVisual::Read(id,axis);
	}

	void Register()
	{
		if (g_registered) {
			return;
		}

		auto* vm = GetVM();
		if (!vm) {
			REX::WARN("[VmBridge] cannot register natives - VM not ready.");
			return;
		}

		vm->BindNativeMethod("arc_weavefx", "Attach", &BindWeave, std::nullopt, false);
		vm->BindNativeMethod("arc_weavefx", "ReadPose", &ReadWeave, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsPluginActive", &NativeIsActive, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetEssence", &NativeGetEssence, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMaxEssence", &NativeGetMaxEssence, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetEssencePercent", &NativeGetEssencePercent, std::nullopt, false);
		vm->BindNativeMethod(kScript, "TickEssence", &NativeTickEssence, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SpendEssence", &NativeSpendEssence, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DrainEssence", &NativeDrainEssence, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ApplyCastStrain", &NativeApplyCastStrain, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RefillEssence", &NativeRefillEssence, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetEssenceRechargeRate", &NativeGetEssenceRechargeRate, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetOxygenFactor", &NativeGetOxygenFactor, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsEssenceExhausted", &NativeIsEssenceExhausted, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetPlanetClimate", &NativeSetPlanetClimate, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetPlanetFlora", &NativeSetPlanetFlora, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetPlanetGravity", &NativeGetPlanetGravity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetPlanetPressure", &NativeGetPlanetPressure, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetPlanetTemperature", &NativeGetPlanetTemperature, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribePlanet", &NativeDescribePlanet, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsOverlayGenHooked", &NativeIsOverlayGenHooked, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsPlanetHeightHooked", &NativeIsPlanetHeightHooked, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetPlanetHeightHits", &NativeGetPlanetHeightHits, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribePlanetHeight", &NativeDescribePlanetHeight, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetPlanetHeightScale", &NativeSetPlanetHeightScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetPlanetHeightScale", &NativeGetPlanetHeightScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearPlanetHeightScale", &NativeClearPlanetHeightScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsContinentalHeightHooked", &NativeIsContinentalHeightHooked, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetContinentalHeightHits", &NativeGetContinentalHeightHits, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeContinentalHeight", &NativeDescribeContinentalHeight, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetContinentalHeightScale", &NativeSetContinentalHeightScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetContinentalHeightScale", &NativeGetContinentalHeightScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearContinentalHeightScale", &NativeClearContinentalHeightScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsOceanHeightHooked", &NativeIsOceanHeightHooked, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetOceanHeightHits", &NativeGetOceanHeightHits, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeOceanHeight", &NativeDescribeOceanHeight, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetOceanHeightScale", &NativeSetOceanHeightScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetOceanHeightScale", &NativeGetOceanHeightScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearOceanHeightScale", &NativeClearOceanHeightScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetOverlayGenHits", &NativeGetOverlayGenHits, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeOverlayGen", &NativeDescribeOverlayGen, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetOverlayFlatHeight", &NativeSetOverlayFlatHeight, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetOverlaySculpt", &NativeSetOverlaySculpt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetOverlayLayer", &NativeSetOverlayLayer, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearOverlaySculpt", &NativeClearOverlaySculpt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetOverlayMotion", &NativeSetOverlayMotion, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearOverlayMotion", &NativeClearOverlayMotion, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetEnvDamage", &NativeGetEnvDamage, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetEnvSoak", &NativeGetEnvSoak, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetEnvCapacity", &NativeGetEnvCapacity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "LastRadiationIngested", &NativeLastRadiationIngested, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeRadiation", &NativeDescribeRadiation, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetWetness", &NativeGetWetness, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetWetMaterial", &NativeGetWetMaterial, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRainWetness", &NativeGetRainWetness, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeWetness", &NativeDescribeWetness, std::nullopt, false);

		vm->BindNativeMethod(kScript, "GetGridWidth", &NativeGetGridWidth, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetGridHeight", &NativeGetGridHeight, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PossessFavorites", &NativePossessFavorites, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PossessPilot", &NativePossessPilot, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PossessAction", &NativePossessAction, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DruidForm", &NativeDruidForm, std::nullopt, false);
        vm->BindNativeMethod(kScript, "CraftProgress", &NativeCraftProgress, std::nullopt, false);
        vm->BindNativeMethod(kScript, "CraftRefresh", &NativeCraftRefresh, std::nullopt, false);
        vm->BindNativeMethod(kScript, "CraftChunk", &NativeCraftChunk, std::nullopt, false);
        vm->BindNativeMethod(kScript, "CraftApply", &NativeCraftApply, std::nullopt, false);
        vm->BindNativeMethod(kScript, "CraftCurrent", &NativeCraftCurrent, std::nullopt, false);
        vm->BindNativeMethod(kScript, "SetCell", &NativeSetCell, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetRelay", &NativeSetRelay, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRelays", &NativeGetRelays, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearRelays", &NativeClearRelays, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetCellType", &NativeGetCellType, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetCellRune", &NativeGetCellRune, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearGrid", &NativeClearGrid, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRuneCount", &NativeGetRuneCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRuneName", &NativeGetRuneName, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRuneRank", &NativeGetRuneRank, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRuneCopyLimit", &NativeGetRuneCopyLimit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RerollLinks", &NativeRerollLinks, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ShuffleWeights", &NativeShuffleWeights, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RebuildTopology", &NativeRebuildTopology, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ChaosReroll", &NativeChaosReroll, std::nullopt, false);
		vm->BindNativeMethod(kScript, "StableReroll", &NativeStableReroll, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearLinkage", &NativeClearLinkage, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetLinkMode", &NativeSetLinkMode, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetLinkMode", &NativeGetLinkMode, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetLinkSeed", &NativeGetLinkSeed, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetCastCost", &NativeGetCastCost, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetLoadoutDescription", &NativeGetLoadoutDescription, std::nullopt, false);
		vm->BindNativeMethod(kScript, "UpdateSpells", &NativeUpdateSpells, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NotifyTrigger", &NativeNotifyTrigger, std::nullopt, false);
		vm->BindNativeMethod("arc_chainlink", "Alive", &ChainAlive, std::nullopt, false);
        vm->BindNativeMethod("arc_summonactor", "Command", &SummonCommand, std::nullopt, false);
		vm->BindNativeMethod(kScript, "BindConstruct", &NativeBindConstruct, std::nullopt, false);
		vm->BindNativeMethod(kScript, "BindElectricOrbMesh", &NativeBindElectricOrbMesh, std::nullopt, false);
		vm->BindNativeMethod(kScript, "BindFrostwallCollider", &NativeBindFrostwallCollider, std::nullopt, false);
		vm->BindNativeMethod(kScript, "BindOverlayProp", &NativeBindOverlayProp, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NotifyConstructBroken", &NativeNotifyConstructBroken, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetPendingBranchCount", &NativeGetPendingBranchCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CanCast", &NativeCanCast, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CastSpell", &NativeCastSpell, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsGridValid", &NativeIsGridValid, std::nullopt, false);

		vm->BindNativeMethod(kScript, "GetTetherCount", &NativeGetTetherCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTetherChains", &NativeGetTetherChains, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsReeling", &NativeIsReeling, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetReelHeld", &NativeSetReelHeld, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ReleaseTether", &NativeReleaseTether, std::nullopt, false);
		vm->BindNativeMethod(kScript, "UpdateTether", &NativeUpdateTether, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetFlyingBodyCount", &NativeGetFlyingBodyCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBloomCount", &NativeGetBloomCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetFieldCount", &NativeGetFieldCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetFlailCount", &NativeGetFlailCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetFlightCount", &NativeGetFlightCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetWaveCount", &NativeGetWaveCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHorrorCount", &NativeGetHorrorCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetPortalCount", &NativeGetPortalCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTelekinesisCount", &NativeGetTelekinesisCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetCarriedCount", &NativeGetCarriedCount, std::nullopt, false);

		vm->BindNativeMethod("arc_gyre", "Moves", &NativePoleaxeMoves, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetConduitRank", &NativeGetConduitRank, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Arc7ProjectCount", &NativeResearchCount, std::nullopt, false);
        vm->BindNativeMethod(kScript, "Arc7Project", &NativeResearchProject, std::nullopt, false);
        vm->BindNativeMethod(kScript, "Arc7Recipes", &NativeGetConduitGunRecipes, std::nullopt, false);
		vm->BindNativeMethod(kScript, "BeginConduitBuild", &NativeBuildCustomConduit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ConduitRefitPart", &NativeRefitPart, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RecordRefitRejection", &NativeRefitRejection, std::nullopt, false);
		vm->BindNativeMethod(kScript, "FinishConduitRefit", &NativeFinishRefit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetCapacity", &NativeGetCapacity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetFusionCapacity", &NativeGetFusionCapacity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetCapacityUsed", &NativeGetCapacityUsed, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsFusionUnlocked", &NativeIsFusionUnlocked, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetActiveLoadout", &NativeGetActiveLoadout, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetActiveLoadout", &NativeSetActiveLoadout, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetStoredLoadout", &NativeGetStoredLoadout, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetStoredLoadout", &NativeSetStoredLoadout, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetFavoriteCount", &NativeGetFavoriteCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetFavoriteLive", &NativeGetFavoriteLive, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetFavoriteStored", &NativeGetFavoriteStored, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetFavoriteMap", &NativeSetFavoriteMap, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearFavoriteMap", &NativeClearFavoriteMap, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeFavorite", &NativeDescribeFavorite, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ApplyFavorite", &NativeApplyFavorite, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CycleLoadout", &NativeCycleLoadout, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetLoadoutCount", &NativeGetLoadoutCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeLoadout", &NativeDescribeLoadout, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeFusion", &NativeDescribeFusion, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeBindings", &NativeDescribeBindings, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsFusionHeld", &NativeIsFusionHeld, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsInputLive", &NativeIsInputLive, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHeat", &NativeGetHeat, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHeatPercent", &NativeGetHeatPercent, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsOverheated", &NativeIsOverheated, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsSearing", &NativeIsSearing, std::nullopt, false);
		vm->BindNativeMethod(kScript, "VentHeat", &NativeVentHeat, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMagitechSocketCount", &NativeMagitechSocketCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMagitechSocketReagent", &NativeMagitechSocketReagent, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeMagitechSockets", &NativeDescribeMagitechSockets, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechLoadNextSocket", &NativeMagitechLoadNextSocket, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechClearSockets", &NativeMagitechClearSockets, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechSphereMode", &NativeMagitechSphereMode, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechToggleSphere", &NativeMagitechToggleSphere, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechSetSphere", &NativeMagitechSetSphere, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechFuseMode", &NativeMagitechFuseMode, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechCycleFuse", &NativeMagitechCycleFuse, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechSetFuse", &NativeMagitechSetFuse, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechHoldsCaster", &NativeMagitechHoldsCaster, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMagitechStoneCount", &NativeMagitechStoneCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMagitechStone", &NativeMagitechStone, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeMagitechStones", &NativeDescribeMagitechStones, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechLoadNextStone", &NativeMagitechLoadNextStone, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechClearStones", &NativeMagitechClearStones, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechCycleStone", &NativeMagitechCycleStone, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechClearStone", &NativeMagitechClearStone, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechSetStone", &NativeMagitechSetStone, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMagitechStoneCandidateCount", &NativeGetMagitechStoneCandidateCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMagitechStoneCandidate", &NativeGetMagitechStoneCandidate, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechHoldsLauncher", &NativeMagitechHoldsLauncher, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeMagitechMix", &NativeDescribeMagitechMix, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechCycleSocket", &NativeMagitechCycleSocket, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechClearSocket", &NativeMagitechClearSocket, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MagitechSetSocketReagent", &NativeMagitechSetSocketReagent, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMagitechCandidateCount", &NativeGetMagitechCandidateCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMagitechCandidateReagent", &NativeGetMagitechCandidateReagent, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMagitechCandidateName", &NativeGetMagitechCandidateName, std::nullopt, false);

		vm->BindNativeMethod(kScript, "GetTemplateCount", &NativeGetTemplateCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateId", &NativeGetTemplateId, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateName", &NativeGetTemplateName, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateDescription", &NativeGetTemplateDescription, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateAuthor", &NativeGetTemplateAuthor, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateSource", &NativeGetTemplateSource, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateCaps", &NativeGetTemplateCaps, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateFusion", &NativeGetTemplateFusion, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateFusionLine", &NativeGetTemplateFusionLine, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateAutoLoadLine", &NativeGetTemplateAutoLoadLine, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ApplyTemplate", &NativeApplyTemplate, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ApplySuggested", &NativeApplySuggested, std::nullopt, false);
		vm->BindNativeMethod(kScript, "KeepSuggested", &NativeKeepSuggested, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SaveTemplate", &NativeSaveTemplate, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DeleteTemplate", &NativeDeleteTemplate, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RenameTemplate", &NativeRenameTemplate, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ReloadTemplates", &NativeReloadTemplates, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ExportTemplate", &NativeExportTemplate, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ImportDroppedTemplates", &NativeImportDroppedTemplates, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateFolder", &NativeGetTemplateFolder, std::nullopt, false);
		vm->BindNativeMethod(kScript, "OpenTemplateFolder", &NativeOpenTemplateFolder, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsBrewingAvailable", &NativeIsBrewingAvailable, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBrewReagentCount", &NativeGetBrewReagentCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBrewReagentRow", &NativeGetBrewReagentRow, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetBrewPick", &NativeSetBrewPick, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearBrewPicks", &NativeClearBrewPicks, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBrewPicks", &NativeGetBrewPicks, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBrewPreview", &NativeGetBrewPreview, std::nullopt, false);
		vm->BindNativeMethod(kScript, "BrewNow", &NativeBrewNow, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBrewStatus", &NativeGetBrewStatus, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetBrewPurify", &NativeSetBrewPurify, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RegisterBrewSubstance", &NativeRegisterBrewSubstance, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RegisterBrewTrait", &NativeRegisterBrewTrait, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RegisterBrewReagent", &NativeRegisterBrewReagent, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetLastSharePath", &NativeGetLastSharePath, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RestoreSession", &NativeRestoreSession, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetLastTemplateError", &NativeGetLastTemplateError, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetLastTemplateWarnings", &NativeGetLastTemplateWarnings, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateHotkeyCount", &NativeGetTemplateHotkeyCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateHotkeyLabel", &NativeGetTemplateHotkeyLabel, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateHotkeyId", &NativeGetTemplateHotkeyId, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateHotkeyName", &NativeGetTemplateHotkeyName, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetTemplateHotkeyPersonal", &NativeGetTemplateHotkeyPersonal, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetTemplateHotkey", &NativeSetTemplateHotkey, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearTemplateHotkey", &NativeClearTemplateHotkey, std::nullopt, false);

		vm->BindNativeMethod(kScript, "TryAnchorageWarp", &NativeTryAnchorageWarp, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAnchorageMarker", &NativeGetAnchorageMarker, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CanClaimAnchorage", &NativeCanClaimAnchorage, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClaimAnchorage", &NativeClaimAnchorage, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAnchoragePhase", &NativeGetAnchoragePhase, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PlayerInAnchorage", &NativePlayerInAnchorage, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBiometalKeyword", &NativeGetBiometalKeyword, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAnchoragePhaseSeconds", &NativeGetAnchoragePhaseSeconds, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAnchorageSeedsLeft", &NativeGetAnchorageSeedsLeft, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAnchorageSeedQuality", &NativeGetAnchorageSeedQuality, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAnchorageBonding", &NativeGetAnchorageBonding, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAnchorageAuctionCost", &NativeGetAnchorageAuctionCost, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAnchorageCredits", &NativeGetAnchorageCredits, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CanChoirSing", &NativeCanChoirSing, std::nullopt, false);
		vm->BindNativeMethod(kScript, "TryChoirSing", &NativeTryChoirSing, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAnchorageHudLine", &NativeGetAnchorageHudLine, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAnchorageSourceItem", &NativeGetAnchorageSourceItem, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CanBoardRift", &NativeCanBoardRift, std::nullopt, false);
		vm->BindNativeMethod(kScript, "TryBoardRift", &NativeTryBoardRift, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CanAdvanceRift", &NativeCanAdvanceRift, std::nullopt, false);
		vm->BindNativeMethod(kScript, "TryAdvanceRift", &NativeTryAdvanceRift, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RegenerateRiftFloor", &NativeRegenerateRiftFloor, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ReturnRiftToStart", &NativeReturnRiftToStart, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ExitRiftToSpine", &NativeExitRiftToSpine, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CanClaimRiftBloom", &NativeCanClaimRiftBloom, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClaimRiftBloom", &NativeClaimRiftBloom, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RiftRunActive", &NativeRiftRunActive, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PlayerInRift", &NativePlayerInRift, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsRiftBloomFloor", &NativeIsRiftBloomFloor, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftFloor", &NativeGetRiftFloor, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftEncounter", &NativeGetRiftEncounter, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftFeature", &NativeGetRiftFeature, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftFloorGravity", &NativeGetRiftFloorGravity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftCorruption", &NativeGetRiftCorruption, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftMapStability", &NativeGetRiftMapStability, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftTheme", &NativeGetRiftTheme, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftHudLine", &NativeGetRiftHudLine, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftSpine", &NativeGetRiftSpine, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftAnchor", &NativeGetRiftAnchor, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftFloorSpawn", &NativeGetRiftFloorSpawn, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftRewardItem", &NativeGetRiftRewardItem, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftRewardCount", &NativeGetRiftRewardCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsRiftBossFloor", &NativeIsRiftBossFloor, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftDifficulty", &NativeGetRiftDifficulty, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRiftSeed", &NativeGetRiftSeed, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetVeilMireMarker", &NativeGetVeilMireMarker, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetVeilMireCaveMarker", &NativeGetVeilMireCaveMarker, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RegisterMyconidra", &NativeRegisterMyconidra, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RegisterHydromeycel", &NativeRegisterHydromeycel, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NotifyHydromeycelDeath", &NativeNotifyHydromeycelDeath, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHydromeycelState", &NativeGetHydromeycelState, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NotifyMyconidraDeath", &NativeNotifyMyconidraDeath, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NotifyMyconidraFeed", &NativeNotifyMyconidraFeed, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMyconidraHunger", &NativeGetMyconidraHunger, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MyconidraEggReady", &NativeMyconidraEggReady, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NotifyMyconidraEggHatch", &NativeNotifyMyconidraEggHatch, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NotifyMyconidraEggDestroyed", &NativeNotifyMyconidraEggDestroyed, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetThornSac", &NativeGetThornSac, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRyujinContract", &NativeGetRyujinContract, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRyujinPayout", &NativeGetRyujinPayout, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRyujinThornStage", &NativeGetRyujinThornStage, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetRyujinThornStage", &NativeSetRyujinThornStage, std::nullopt, false);
		vm->BindNativeMethod(kScript, "OfferRyujinThornContract", &NativeOfferRyujinThornContract, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMyconidraJuvenile", &NativeGetMyconidraJuvenile, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetSporeCluster", &NativeGetSporeCluster, std::nullopt, false);
		vm->BindNativeMethod(kScript, "EncodeCurrentKit", &NativeEncodeCurrentKit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GiveCasterKit", &NativeGiveCasterKit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GiveCurrentKit", &NativeGiveCurrentKit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetCasterKit", &NativeGetCasterKit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearCasterKit", &NativeClearCasterKit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsCaster", &NativeIsCaster, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CastForNpc", &NativeCastForNpc, std::nullopt, false);

		g_registered = true;
		REX::INFO("[VmBridge] registered {} natives.", kScript);
	}
}

bool ARC::WeaveVisual::Spawn(Ticket id, Kind kind, RE::TESObjectREFR* anchor)
{
	return ARC::VmBridge::SpawnWeave(id,kind,anchor);
}
