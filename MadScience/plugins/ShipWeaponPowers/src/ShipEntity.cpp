#include "WasteBlast.h"
#include "UnityEgg.h"
#include "../../ArcaneConduit/src/Templates.h"
#include "SurfaceBattery.h"
#include "ResourceDrain.h"
#include "../../CreatureMount/src/LivingDesigner.h"
#include "TailImpact.h"
#include <optional>
#include "LivingVitals.h"
#include "DynamicAV.h"
#include "../../CreatureMount/src/LivingHull.h"
#include "WorldRay.h"
#include "RE/N/NiNode.h"
#include "RE/P/PlayerCamera.h"
#include "WhaleGrazing.h"
#include "ShipEntity.h"

#include "Aether.h"
#include "Biometal.h"
#include "ChanceSystem.h"
#include "Config.h"
#include "Mutagens.h"
#include "MutationPool.h"
#include "NovaDriftOption.h"
#include "ResearchBrood.h"
#include "Transcendence.h"
#include "WeaponCompiler.h"

#include "Magitech/Schools.h"

#include "Audio.h"
#include "DimRift.h"
#include "EmitQueue.h"
#include "Havok.h"
#include "Input.h"
#include "MaterialCatalog.h"
#include "MaterialFx.h"
#include "Targeting.h"
#include "VisualFx.h"
#include "../../ArcaneConduit/src/VmBridge.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"
#include "Util/Jobs.h"
#include "Util/MainThread.h"
#include "Util/RefrSidecar.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSKeyword.h"
#include "RE/F/FormTypes.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "ShipBlueprint.h"
#include "EggStorage.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace SWP::ShipEntity
{
	namespace
	{
		namespace fs = std::filesystem;

		struct LivingShip
		{
			CMT::Designer::GraftHealth graftHealth;
			SFCF::RefrSidecar::BoundRefr          ref;
			std::array<OrganState, kOrganCount>   organs{};
			std::array<ArmorPlate, kArmorPlateCount> armor{};
			float                                 instability{ 0.0f };
			float                                 pulsePhase{ 0.0f };
			float                                 pressure{ 0.55f };
			float                                 pressureTarget{ 0.55f };
			float                                 pressureCommand{ 0.55f };
			float                                 hullPercent{ 1.0f };
			float                                 lastHullPercent{ 1.0f };
			float                                 hullIntegrity{ 1.0f };
			float                                 armorSpillFrac{ 0.0f };
			int                                   lastHitEdge{ 0 };
			std::uint32_t                         lastHostileId{ 0 };
			float                                 shieldPercent{ 1.0f };
			float                                 lastShieldPercent{ 1.0f };
			float                                 shieldMutationLeft{ 0.0f };
			bool                                  shieldFlickering{ false };
			bool                                  shieldOverloaded{ false };
			float                                 mutationLeft{ 0.0f };
			float                                 overloadStun{ 0.0f };
			float                                 hopCooldown{ 0.0f };
			bool                                  pulsedThisBeat{ false };
			Corruption                            mutationKind{ Corruption::None };
			MutagenEditKind                       lastEditKind{ MutagenEditKind::None };
			int                                   lastMutationId{ -1 };
			int                                   level{ 1 };
			int                                   rank{ 1 };
			float                                 xp{ 0.0f };
			float                                 xpTotal{ 0.0f };
			float                                 aether{ 100.0f };
			float                                 aetherMax{ 100.0f };
			std::uint32_t                         hexIndex{ 12 };
			float                                 hexCooldown{ 0.0f };
			float                                 bloomCooldown{ 0.0f };
			float                                 riftVentCooldown{ 0.0f };
			std::uint32_t                         lastSpellHash{ 0 };
			std::uint32_t                         sameStreak{ 0 };
			float                                 activeCompiles{ 0.0f };
			WeaponClass                           lastClass{ WeaponClass::BoltEmitter };
			std::string                           lastWeaponLabel;
			std::string                           familyLine;
			std::string                           familyId;
			std::string                           droneId;
			int                                   eggStock{ 0 };
			int                                   eggCapRegistry{ 0 };
			int                                   maxActive{ 8 };
			int                                   pendingEggSpend{ 0 };
			float                                 rebuildSeconds{ 2.0f };
			float                                 eggRebuild{ 0.0f };
			float                                 thrustMul{ 1.0f };
			float                                 weaponMul{ 1.0f };
			bool                                  scaleLaunch{ false };
			bool                                  camouflage{ false };
			float                                 hullScale{ 1.0f };
			float                                 tempScaleMul{ 1.0f };
			float                                 tempScaleLeft{ 0.0f };
			float                                 baseVisualScale{ 0.0f };
			float                                 visualMul{ 0.0f };
			float                                 lastAppliedScale{ 0.0f };
			float                                 lastOccupantMul{ 1.0f };
			std::unordered_map<std::uint32_t, float> occupantRestScale;
			bool                                  adaptiveSize{ false };
			std::uint64_t                         wildTissue{ 0 };
			std::string                           chamberId;
			std::uint32_t                         fireMods{ 0 };
			std::string secondary;
			float secondaryCooldown{ 0.0f };
			bool deployingSecondary{ false };
			std::string                           shieldId;
			float                                 salvoStock{ 0.0f };
			float                                 heatStacks{ 0.0f };
			MutationPool::BodyKit                 bodyKit{ MutationPool::BodyKit::None };
			ResearchBrood::State                  research{};
			bool                                  dyingStarOn{ false };
			bool                                  maelstromOn{ false };
			float                                 maelstromPower{ 0.0f };
			float                                 maelstromCooldown{ 0.0f };
			std::uint32_t                         abilityIndex{ 0 };
			std::vector<std::uint8_t>             abilityFavs; // AbilityId ordinals
			float                                 masochismLeft{ 0.0f };
			float                                 outrageLeft{ 0.0f };
			float                                 haloPulse{ 0.0f };
			int                                   chaosAxis{ 0 };
			float                                 chaosLeft{ 0.0f };
			float                                 growthKillLeft{ 0.0f };
			int                                   rampageStacks{ 0 };
			float                                 rampageLeft{ 0.0f };
			bool                                  phantomPending{ false };
			float                                 polarCooldown{ 0.0f };
			float                                 slipstreamRun{ 0.0f };
			float                                 wakePulse{ 0.0f };
			int                                   obsessionAxis{ 0 };
			float                                 discordPulse{ 0.0f };
			float                                 galvanicLeft{ 0.0f };
			std::uint32_t                         swallowId{ 0 };
			Animal::Vitals animal;
			Animal::Exploration exploration;
			float trust{0.35f};
			WasteBlast::Meter waste;
			RE::NiPoint3 wasteEye{}, wasteDirection{};
			std::unordered_set<std::uint32_t> wasteHostiles;
			bool wasteReady{ false };
			std::uint32_t wasteTarget{};
			bool wasteLost{ false };
			WhaleGrazing::Pass grazing;
			WhaleGrazing::Wake wake;
			RE::NiPoint3 wakeOrigin{};
			RE::TESObjectCELL* wakeCell{};
			bool swallowPending{ false };
			bool recoverCrew{ false };
			float                                 swallowDigestLeft{ 0.0f };
			float                                 swallowEscape{ 0.0f };
			float                                 swallowEscapeNeed{ 0.18f };
			float                                 swallowCooldown{ 0.0f };
			std::vector<std::uint32_t>            spineIds;
			int                                   spinePending{ 0 };
			int                                   rigSections{ 0 };
			struct TailTarget {
				RE::NiPoint3 position{};
				float cooldown{};
				bool touching{};
			};
			struct TailHistory {
				CMT::Living::TailFrame previous{};
				std::unordered_map<std::uint32_t,TailTarget> targets;
				float elapsed{};
				RE::TESObjectCELL* cell{};
			};
			std::optional<TailHistory> tailHistory;
			std::vector<int>                      mutations;
			std::vector<int>                      poolOffer;
			int                                   poolPicked{ -1 };

			struct PreyWatch
			{
				float hull{ -1.0f };
				bool  hadCaptain{ false };
				bool  creditedCaptain{ false };
				bool  creditedDestroy{ false };
				bool  creditedCapture{ false };
				float unseen{ 0.0f };
			};
			std::unordered_map<std::uint32_t, PreyWatch> prey;
		};

		std::mutex                                      g_mutex;
		std::unordered_map<std::uint32_t, LivingShip>   g_ships;
		std::uint32_t                                   g_hunterId{ 0 };
		std::mt19937                                    g_rng{ std::random_device{}() };
		std::uniform_real_distribution<float>           g_unit{ 0.0f, 1.0f };
		bool                                            g_tickInstalled{ false };
		bool                                            g_inputWatched{ false };

		constexpr std::uint32_t kKeyW = 0x11;
		constexpr std::uint32_t kKeyLShift = 0x2A;
		constexpr std::uint32_t kKeyRShift = 0x36;
		constexpr std::uint32_t kKeySpace = 0x39;
		constexpr std::uint32_t kKeyC = 0x2E;
		constexpr std::uint32_t kKeyV = 0x2F;
		constexpr std::uint32_t kKeyB = 0x30; // cycle ability
		constexpr std::uint32_t kKeyN = 0x31; // activate/toggle ability

		enum class AbilityId : std::uint8_t
		{
			DyingStar = 1,
			Maelstrom = 2,
			Blink = 3,
			IncubationField = 4,
			AccelerateStudy = 5,
			DroneRecall = 6,
			MutagenSynthesis = 7
		};

		void EnsureAbilityFavs(LivingShip& a_living)
		{
			const int slots = MutationPool::AbilitySlotsForLevel(a_living.level);
			const auto has = [&](AbilityId a_id) {
				const auto v = static_cast<std::uint8_t>(a_id);
				return std::find(a_living.abilityFavs.begin(), a_living.abilityFavs.end(), v) !=
					a_living.abilityFavs.end();
			};
			const auto unlock = [&](AbilityId a_id) {
				if (!has(a_id)) {
					a_living.abilityFavs.push_back(static_cast<std::uint8_t>(a_id));
				}
			};
			const auto expressed = [&](int a_id) {
				return std::find(a_living.mutations.begin(), a_living.mutations.end(), a_id) !=
					a_living.mutations.end();
			};

			// Abilities are mutation nodes â€” do not free-grant Super/Wild toggles.
			if (expressed(MutagenId::AbilityDyingStar)) {
				unlock(AbilityId::DyingStar);
			}
			if (expressed(MutagenId::AbilityMaelstrom)) {
				unlock(AbilityId::Maelstrom);
			}
			if (expressed(MutagenId::LivingBlink) || has(AbilityId::Blink)) {
				unlock(AbilityId::Blink);
			}
			if (a_living.abilityFavs.empty() && expressed(MutagenId::LivingBlink)) {
				unlock(AbilityId::Blink);
			}
			if (ResearchBrood::IsResearchHull(a_living.bodyKit, a_living.familyLine)) {
				if (expressed(MutagenId::AbilityIncubationField)) {
					unlock(AbilityId::IncubationField);
				}
				if (expressed(MutagenId::AbilityAccelerateStudy)) {
					unlock(AbilityId::AccelerateStudy);
				}
				if (expressed(MutagenId::AbilityDroneRecall)) {
					unlock(AbilityId::DroneRecall);
				}
				if (expressed(MutagenId::AbilityMutagenSynthesis)) {
					unlock(AbilityId::MutagenSynthesis);
				}
			}

			while (static_cast<int>(a_living.abilityFavs.size()) > slots) {
				a_living.abilityFavs.pop_back();
			}
			if (a_living.abilityIndex >= a_living.abilityFavs.size()) {
				a_living.abilityIndex = 0;
			}
		}

		[[nodiscard]] bool HasAbilityUnlocked(const LivingShip& a_living, int a_mutagenId) noexcept
		{
			return std::find(a_living.mutations.begin(), a_living.mutations.end(), a_mutagenId) !=
				a_living.mutations.end();
		}

		[[nodiscard]] int MutationLoadOf(const LivingShip& a_living) noexcept
		{
			int load = MutationPool::LoadOf(
				a_living.chamberId,
				a_living.fireMods,
				a_living.shieldId,
				a_living.wildTissue,
				HasAbilityUnlocked(a_living, MutagenId::AbilityDyingStar),
				HasAbilityUnlocked(a_living, MutagenId::AbilityMaelstrom));
			for (const int id : {
					 MutagenId::AbilityIncubationField,
					 MutagenId::AbilityAccelerateStudy,
					 MutagenId::AbilityDroneRecall,
					 MutagenId::AbilityMutagenSynthesis,
					 MutagenId::ResearchBroodHp,
					 MutagenId::ResearchBroodDmg,
					 MutagenId::ResearchExtraSlot,
					 MutagenId::ResearchPromoteTrait }) {
				if (HasAbilityUnlocked(a_living, id)) {
					load += MutationPool::CostOfMutagen(id);
				}
			}
			return load + (a_living.secondary.empty() ? 0 : 1);
		}

		bool KickAlongLook(RE::TESObjectREFR* a_ship, float a_speed, std::uint32_t a_mat, bool a_hop);
		[[nodiscard]] std::uint32_t CatalogId(HullMaterial a_mat);
		void OfferGrowthPoolLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living);
		void OfferWildDiscoveryLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living);

		void ActivateAbilityLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			EnsureAbilityFavs(a_living);
			if (a_living.abilityFavs.empty()) {
				return;
			}
			const auto id = static_cast<AbilityId>(a_living.abilityFavs[a_living.abilityIndex]);
			switch (id) {
			case AbilityId::DyingStar:
				a_living.dyingStarOn = !a_living.dyingStarOn;
				if (!a_living.dyingStarOn) {
					a_living.thrustMul = std::max(a_living.thrustMul, 1.0f);
				}
				REX::INFO("[Biometal] Dying Star {}", a_living.dyingStarOn ? "ON" : "OFF");
				break;
			case AbilityId::Maelstrom:
				if (a_living.maelstromOn) {
					a_living.maelstromOn = false;
					const float cd = a_living.level >= 21 ? 8.0f : a_living.level >= 19 ? 10.0f : 12.0f;
					a_living.maelstromCooldown = cd;
					a_living.thrustMul = std::max(a_living.thrustMul, 1.0f);
				} else if (a_living.maelstromCooldown <= 0.0f && a_living.shieldPercent > 0.05f) {
					a_living.maelstromOn = true;
				}
				REX::INFO("[Biometal] Maelstrom {}", a_living.maelstromOn ? "ON" : "OFF");
				break;
			case AbilityId::IncubationField:
				if (a_living.research.incubationOn) {
					a_living.research.incubationOn = false;
					a_living.research.incubationReactivate = 30.0f;
				} else if (a_living.research.incubationReactivate <= 0.0f) {
					a_living.research.incubationOn = true;
				}
				REX::INFO("[Biometal] Incubation Field {}", a_living.research.incubationOn ? "ON" : "OFF");
				break;
			case AbilityId::AccelerateStudy:
				if (a_living.research.accelerateCd <= 0.0f) {
					a_living.research.accelerateLeft = 10.0f;
					a_living.research.accelerateCd = 90.0f;
					REX::INFO("[Biometal] Accelerate Study 10s");
				}
				break;
			case AbilityId::DroneRecall:
				if (a_living.research.recallCd <= 0.0f) {
					ResearchBrood::Recall(a_living.research);
					a_living.research.recallCd = 30.0f;
					if (a_ship) {
						ARC::VisualFx::OverlayBurst(
							a_ship->GetPosition(),
							CatalogId(HullMaterial::ArcaneGel),
							0.55f);
					}
					REX::INFO("[Biometal] Drone Recall");
				}
				break;
			case AbilityId::MutagenSynthesis:
				if (a_living.research.synthesisCd <= 0.0f) {
					a_living.research.synthesisCd = 120.0f;
					a_living.instability = std::min(1.25f, a_living.instability + 0.05f);
					OfferGrowthPoolLocked(a_ship, a_living);
					REX::INFO("[Biometal] Mutagen Synthesis");
				}
				break;
			case AbilityId::Blink:
				if (a_living.hopCooldown <= 0.0f && a_ship) {
					if (KickAlongLook(a_ship, 36.0f, CatalogId(HullMaterial::RiftTar), true)) {
						a_living.hopCooldown = 1.4f;
					}
				}
				break;
			default:
				break;
			}
		}

		[[nodiscard]] std::uint32_t IdOf(RE::TESObjectREFR* a_ship)
		{
			return a_ship ? static_cast<std::uint32_t>(a_ship->GetFormID()) : 0u;
		}

		[[nodiscard]] LivingShip* FindLocked(std::uint32_t a_id);
		void SyncHullLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living, bool a_announce);
		bool KickAlongLook(RE::TESObjectREFR* a_ship, float a_speed, std::uint32_t a_mat, bool a_hop);
		[[nodiscard]] std::uint32_t CatalogId(HullMaterial a_mat);
		bool ApplyMutagenLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living, int a_mutagenId);
		void OfferGrowthPoolLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living);
		void OfferWildDiscoveryLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living);
		void SeedArmor(LivingShip& a_ship);
		void BeginMutationOnset(
			RE::TESObjectREFR* a_ship,
			LivingShip&       a_living,
			MutagenEditKind   a_kind,
			int               a_mutagenId,
			HullMaterial      a_fxMat,
			Corruption        a_mutationKind = Corruption::None);
		void RefreshPlateMaterials(LivingShip& a_ship, HullMaterial a_mat);
		void HealHull(RE::TESObjectREFR* a_ship, float a_fraction);
		void WoundHull(RE::TESObjectREFR* a_ship, float a_fraction);

		[[nodiscard]] const AetherConfig& AetherCfg()
		{
			return Config::Get().Aether();
		}

		[[nodiscard]] const OrganRuntimeConfig& OrgansCfg()
		{
			return Config::Get().Organs();
		}

		[[nodiscard]] const WeaponCompilerConfig& CompilerCfg()
		{
			return Config::Get().WeaponCompiler();
		}

		[[nodiscard]] const ArmorConfig& ArmorCfg()
		{
			return Config::Get().Armor();
		}

		[[nodiscard]] const MutagenConfig& MutagenCfg()
		{
			return Config::Get().Mutagen();
		}

		[[nodiscard]] const ResizeConfig& ResizeCfg()
		{
			return Config::Get().Resize();
		}

		[[nodiscard]] const SwallowConfig& SwallowCfg()
		{
			return Config::Get().Swallow();
		}

		[[nodiscard]] const SpineConfig& SpineCfg()
		{
			return Config::Get().Spine();
		}

		[[nodiscard]] RE::NiPoint3 ForwardOf(RE::TESObjectREFR* a_ref);

		[[nodiscard]] ArmorLayoutDef ArmorLayoutOf(const LivingShip& a_living)
		{
			const auto key = Transcendence::ArmorFamilyKey(a_living.familyLine, a_living.familyId);
			return Transcendence::ArmorLayoutFor(key);
		}

		[[nodiscard]] Transcendence::FamilyDrift DriftOf(const LivingShip& a_living)
		{
			return Transcendence::DriftTraitsOf(
				Transcendence::ArmorFamilyKey(a_living.familyLine, a_living.familyId));
		}

		[[nodiscard]] float AdaptiveScaleOf(int a_level) noexcept
		{
			const float t = std::clamp(static_cast<float>(std::max(0, a_level - 1)) / 20.0f, 0.0f, 1.0f);
			return 0.70f + 0.70f * t;
		}

		[[nodiscard]] float EffectiveScaleOf(const LivingShip& a_living)
		{
			const auto& cfg = ResizeCfg();
			if (!cfg.enabled) {
				return 1.0f;
			}
			const auto drift = DriftOf(a_living);
			const float hull = a_living.adaptiveSize ? AdaptiveScaleOf(a_living.level) : a_living.hullScale;
			const float family = 1.0f + drift.scalePerLevel * static_cast<float>(std::max(0, a_living.level - 1));
			const float temp = a_living.tempScaleLeft > 0.0f ? a_living.tempScaleMul : 1.0f;
			const float lo = std::max(cfg.minScale, drift.resizeMin);
			const float hi = std::min(cfg.maxScale, drift.resizeMax);
			return std::clamp(hull * family * temp, lo, hi);
		}

		void ApplyOccupantScale(RE::TESObjectREFR* a_ship, LivingShip& a_living, float a_mul)
		{
			const auto& cfg = ResizeCfg();
			if (!cfg.scaleOccupants || !a_ship || a_mul <= 0.05f) {
				return;
			}

			auto* pilot = a_ship->GetSpaceshipPilot();
			const float prevMul =
				a_living.lastOccupantMul > 0.05f ? a_living.lastOccupantMul : 1.0f;

			auto scaleOne = [&](RE::TESObjectREFR* a_ref) {
				if (!a_ref || a_ref == a_ship || a_ref == pilot) {
					return;
				}
				const auto id = a_ref->GetFormID();
				auto       it = a_living.occupantRestScale.find(id);
				if (it == a_living.occupantRestScale.end()) {
					const float cur = a_ref->GetScale();
					a_living.occupantRestScale.emplace(id, cur / prevMul);
					it = a_living.occupantRestScale.find(id);
				}
				a_ref->SetScale(it->second * a_mul);
			};

			if (a_living.swallowId != 0) {
				if (auto* prey = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_living.swallowId)) {
					scaleOne(prey);
				}
			}

			auto* cell = a_ship->parentCell;
			if (!cell) {
				a_living.lastOccupantMul = a_mul;
				return;
			}

			const auto  origin = a_ship->GetPosition();
			const float range = std::max(1500.0f, 900.0f * a_mul);
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(origin.x, origin.y, origin.z),
				range,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (!a_ref) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto* ref = a_ref.get();
					if (ref == a_ship || ref == pilot) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					// Spine STATs already follow visualMul via PoseBarrier.
					const auto id = ref->GetFormID();
					if (std::find(a_living.spineIds.begin(), a_living.spineIds.end(), id) !=
						a_living.spineIds.end()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (ref->GetSpaceship() == a_ship) {
						scaleOne(ref);
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});

			// Drop rest-scale entries for refs that no longer exist.
			for (auto it = a_living.occupantRestScale.begin();
				 it != a_living.occupantRestScale.end();) {
				if (!RE::TESForm::LookupByID<RE::TESObjectREFR>(it->first)) {
					it = a_living.occupantRestScale.erase(it);
				} else {
					++it;
				}
			}

			a_living.lastOccupantMul = a_mul;
		}

		void TickResize(RE::TESObjectREFR* a_ship, LivingShip& a_living, float a_dt)
		{
			const auto& cfg = ResizeCfg();
			if (!cfg.enabled || !a_ship) {
				return;
			}
			if (a_living.adaptiveSize) {
				a_living.hullScale = AdaptiveScaleOf(a_living.level);
			}
			if (a_living.tempScaleLeft > 0.0f) {
				a_living.tempScaleLeft = std::max(0.0f, a_living.tempScaleLeft - a_dt);
				if (a_living.tempScaleLeft <= 0.0f) {
					a_living.tempScaleMul = 1.0f;
				}
			}
			if (a_living.baseVisualScale <= 0.05f) {
				a_living.baseVisualScale = 1.0f;
			}
			const float target = EffectiveScaleOf(a_living);
			if (a_living.visualMul <= 0.05f) {
				a_living.visualMul = target;
			} else if (a_dt > 0.0f) {
				const float step = cfg.blendPerSecond * a_dt;
				if (std::abs(target - a_living.visualMul) <= step) {
					a_living.visualMul = target;
				} else {
					a_living.visualMul += (target > a_living.visualMul) ? step : -step;
				}
			}
			const float want = a_living.baseVisualScale * a_living.visualMul;
			if (std::abs(want - a_living.lastAppliedScale) > 0.004f) {
				a_ship->SetScale(want);
				a_living.lastAppliedScale = want;
				ApplyOccupantScale(a_ship, a_living, a_living.visualMul);
			} else if (
				cfg.scaleOccupants &&
				std::abs(a_living.visualMul - a_living.lastOccupantMul) > 0.004f) {
				ApplyOccupantScale(a_ship, a_living, a_living.visualMul);
			}
		}

		void CommitHullScale(
			RE::TESObjectREFR* a_ship,
			LivingShip&       a_living,
			float             a_scale,
			int               a_mutagenId,
			bool              a_adaptive)
		{
			a_living.adaptiveSize = a_adaptive;
			a_living.hullScale = a_adaptive ? AdaptiveScaleOf(a_living.level) : a_scale;
			BeginMutationOnset(
				a_ship,
				a_living,
				MutagenEditKind::Scale,
				a_mutagenId,
				a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material);
			TickResize(a_ship, a_living, 0.0f);
		}

		constexpr float kRadToDeg = 57.2957795f;

		[[nodiscard]] bool IsLeviathanHull(const LivingShip& a_living)
		{
			return Transcendence::ArmorFamilyKey(a_living.familyLine, a_living.familyId) == "leviathan";
		}

		[[nodiscard]] int SpineWanted(const LivingShip& a_living)
		{
			const auto& cfg = SpineCfg();
			if (!cfg.enabled || !IsLeviathanHull(a_living)) {
				return 0;
			}
			const int per = std::max(1, cfg.segPerLevel);
			const int n = 1 + (std::max(1, a_living.level) - 1) / per;
			return std::clamp(n, 0, cfg.maxSegments);
		}

		[[nodiscard]] bool IsSpineStat(RE::TESForm* a_base, std::string_view a_edid)
		{
			if (!a_base || a_base->GetFormType() != RE::FormType::kSTAT) {
				return false;
			}
			const char* id = a_base->GetFormEditorID();
			return id && a_edid == id;
		}

		[[nodiscard]] bool SpineTaken(std::uint32_t a_id)
		{
			if (a_id == 0) {
				return true;
			}
			for (const auto& [_, living] : g_ships) {
				if (std::find(living.spineIds.begin(), living.spineIds.end(), a_id) !=
					living.spineIds.end()) {
					return true;
				}
			}
			return false;
		}

		void DropSpineTail(LivingShip& a_living, std::size_t a_keep)
		{
			while (a_living.spineIds.size() > a_keep) {
				const auto id = a_living.spineIds.back();
				a_living.spineIds.pop_back();
				if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id)) {
					(void)ARC::VmBridge::DeleteConstruct(ref);
				}
			}
		}

		void DropSpineAll(LivingShip& a_living)
		{
			a_living.spinePending = 0;
			DropSpineTail(a_living, 0);
		}

		void ClaimSpineNear(
			RE::TESObjectREFR* a_ship,
			LivingShip&        a_living,
			const RE::NiPoint3& a_pos,
			float               a_range)
		{
			const auto& cfg = SpineCfg();
			auto*       cell = a_ship ? a_ship->parentCell : nullptr;
			if (!cell || a_living.spinePending <= 0 || a_range <= 0.0f) {
				return;
			}
			RE::TESObjectREFR* best = nullptr;
			float              bestDist = a_range * a_range;
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_pos.x, a_pos.y, a_pos.z),
				a_range,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (!a_ref || a_ref.get() == a_ship) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const auto id = a_ref->GetFormID();
					if (SpineTaken(id)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (!IsSpineStat(a_ref->GetBaseObject().get(), cfg.segmentEditorID)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const float dist = a_pos.GetSquaredDistance(a_ref->GetPosition());
					if (dist < bestDist) {
						bestDist = dist;
						best = a_ref.get();
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			if (!best) {
				return;
			}
			a_living.spineIds.push_back(best->GetFormID());
			a_living.spinePending = std::max(0, a_living.spinePending - 1);
		}

		void TickSpine(RE::TESObjectREFR* a_ship, LivingShip& a_living, float a_dt)
		{
			// The linked creature already carries the workshop and growing tail.
			// Keep the old STAT chain only for unlinked or legacy hulls.
			if (a_living.rigSections > 0) {
				if (a_living.spinePending > 0 && a_ship) {
					ClaimSpineNear(a_ship, a_living, a_ship->GetPosition(), SpineCfg().claimRange);
				}
				DropSpineTail(a_living, 0);
				return;
			}
			const int want = SpineWanted(a_living);
			if (want <= 0 || !a_ship) {
				DropSpineAll(a_living);
				return;
			}

			a_living.spineIds.erase(
				std::remove_if(
					a_living.spineIds.begin(),
					a_living.spineIds.end(),
					[](std::uint32_t a_id) {
						return RE::TESForm::LookupByID<RE::TESObjectREFR>(a_id) == nullptr;
					}),
				a_living.spineIds.end());

			if (static_cast<int>(a_living.spineIds.size()) > want) {
				DropSpineTail(a_living, static_cast<std::size_t>(want));
			}

			const auto& cfg = SpineCfg();
			const float vis = std::max(0.20f, a_living.visualMul > 0.05f ? a_living.visualMul : 1.0f);
			const float gap = cfg.spacing * vis;
			const float headGap = cfg.headSpacing * vis;
			const auto  headPos = a_ship->GetPosition();
			const auto  headFwd = ForwardOf(a_ship);
			const float segScale = cfg.segScale * vis;

			if (a_living.spinePending > 0) {
				RE::NiPoint3 prevPos = headPos;
				RE::NiPoint3 prevFwd = headFwd;
				for (std::uint32_t id : a_living.spineIds) {
					if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id)) {
						prevPos = ref->GetPosition();
						prevFwd = ForwardOf(ref);
					}
				}
				const float step = a_living.spineIds.empty() ? headGap : gap;
				const auto  expect = prevPos - prevFwd * step;
				const float range = std::max(cfg.claimRange, step * 2.5f);
				ClaimSpineNear(a_ship, a_living, expect, range);
				if (a_living.spinePending > 0) {
					ClaimSpineNear(a_ship, a_living, headPos, range);
				}
			}

			const int have = static_cast<int>(a_living.spineIds.size());
			if (have + a_living.spinePending < want && a_living.spinePending == 0) {
				auto* form = SFCF::Forms::ByEditorID(cfg.segmentEditorID);
				if (!form || form->GetFormType() != RE::FormType::kSTAT) {
					static bool warned = false;
					if (!warned) {
						REX::WARN("[Biometal] leviathan spine STAT {} missing", cfg.segmentEditorID);
						warned = true;
					}
				} else if (ARC::VmBridge::PlaceForm(form->GetFormID(), a_ship)) {
					a_living.spinePending += 1;
				}
			}

			RE::NiPoint3 prevPos = headPos;
			RE::NiPoint3 prevFwd = headFwd;
			const float  blend = 1.0f - std::exp(-cfg.blendPerSecond * std::max(a_dt, 0.0f));
			for (std::size_t i = 0; i < a_living.spineIds.size(); ++i) {
				auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_living.spineIds[i]);
				if (!ref) {
					continue;
				}
				const float step = (i == 0) ? headGap : gap;
				const auto  target = prevPos - prevFwd * step;
				auto        pos = ref->GetPosition();
				const float snapDist = (step * 4.0f) * (step * 4.0f);
				if (a_dt <= 0.0f || pos.GetSquaredDistance(target) > snapDist) {
					pos = target;
				} else {
					pos.x += (target.x - pos.x) * blend;
					pos.y += (target.y - pos.y) * blend;
					pos.z += (target.z - pos.z) * blend;
				}
				auto toPrev = prevPos - pos;
				if (toPrev.Unitize() <= 0.0f) {
					toPrev = prevFwd;
				}
				const float yaw = std::atan2(toPrev.x, toPrev.y) * kRadToDeg;
				(void)ARC::VmBridge::PoseBarrier(ref, pos, yaw, segScale);
				prevPos = pos;
				prevFwd = toPrev;
			}
		}

		void PulseTempScale(RE::TESObjectREFR* a_ship, LivingShip& a_living, float a_mul, float a_seconds)
		{
			a_living.tempScaleMul = std::max(0.50f, a_mul);
			a_living.tempScaleLeft = std::max(a_living.tempScaleLeft, a_seconds);
			TickResize(a_ship, a_living, 0.0f);
		}

		[[nodiscard]] bool LivingHasWild(const LivingShip& a_living, std::uint64_t a_flag) noexcept
		{
			return HasWild(a_living.wildTissue, a_flag);
		}

		[[nodiscard]] int WeaponSlotsOf(const LivingShip& a_living) noexcept
		{
			return WeaponSlotsFromXp(a_living.xpTotal);
		}

		[[nodiscard]] int UnusedWildSlots(const LivingShip& a_living) noexcept
		{
			return std::max(0, WeaponSlotsOf(a_living) - WildCount(a_living.wildTissue));
		}

		[[nodiscard]] float AtaraxiaMul(const LivingShip& a_living, float a_perUnused) noexcept
		{
			if (!LivingHasWild(a_living, WildTissue::Ataraxia)) {
				return 1.0f;
			}
			return 1.0f + a_perUnused * static_cast<float>(UnusedWildSlots(a_living));
		}

		[[nodiscard]] float GrandeurMul(const LivingShip& a_living) noexcept
		{
			if (!LivingHasWild(a_living, WildTissue::Grandeur)) {
				return 1.0f;
			}
			return 1.0f + 0.02f * static_cast<float>(std::max(0, a_living.level - 1));
		}

		[[nodiscard]] float ChaoticAxisMul(const LivingShip& a_living, int a_axis) noexcept
		{
			if (!LivingHasWild(a_living, WildTissue::ChaoticAmbition) || a_living.chaosAxis != a_axis) {
				return 1.0f;
			}
			return 1.25f;
		}

		[[nodiscard]] float ObsessionMul(const LivingShip& a_living, int a_axis) noexcept
		{
			if (!LivingHasWild(a_living, WildTissue::Obsession)) {
				return 1.0f;
			}
			return a_living.obsessionAxis == a_axis ? 1.50f : 0.85f;
		}

		void NoteKillLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			if (LivingHasWild(a_living, WildTissue::Rampage)) {
				a_living.rampageStacks = std::min(10, a_living.rampageStacks + 1);
				a_living.rampageLeft = 10.0f;
			}
			if (LivingHasWild(a_living, WildTissue::ExplosiveGrowth)) {
				a_living.growthKillLeft = 8.0f;
				PulseTempScale(a_ship, a_living, 1.12f, 8.0f);
			}
			if (ResearchBrood::IsResearchHull(a_living.bodyKit, a_living.familyLine)) {
				auto& lab = a_living.research;
				++lab.killsTowardRare;
				const float chance = std::min(0.28f, 0.05f + 0.01f * static_cast<float>(lab.invested));
				if (g_unit(g_rng) < chance || lab.killsTowardRare >= 8) {
					lab.killsTowardRare = 0;
					OfferWildDiscoveryLocked(a_ship, a_living);
				}
			}
		}

		bool ToggleWildTissue(RE::TESObjectREFR* a_ship, LivingShip& a_living, int a_mutagenId)
		{
			if (a_mutagenId == MutagenId::WildClear) {
				a_living.wildTissue = 0;
			} else if (const auto bit = WildBitOf(a_mutagenId)) {
				if (HasWild(a_living.wildTissue, bit)) {
					a_living.wildTissue &= ~bit;
				} else if (WildCount(a_living.wildTissue) >= WeaponSlotsOf(a_living)) {
					return false;
				} else {
					a_living.wildTissue |= bit;
					if (bit == WildTissue::Obsession) {
						a_living.obsessionAxis = static_cast<int>(g_unit(g_rng) * 3.999f);
					}
				}
			} else {
				return false;
			}
			BeginMutationOnset(
				a_ship,
				a_living,
				MutagenEditKind::Wild,
				a_mutagenId,
				a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material);
			return true;
		}

		bool ApplyLivingKitLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living, int a_mutagenId)
		{
			if (!NovaDriftOption::Enabled()) {
				return false;
			}
			if (a_mutagenId == MutagenId::LivingFireClear) {
				if (!Config::Get().NovaDriftOption().registerMods) {
					return false;
				}
				a_living.fireMods = 0;
				a_living.lastWeaponLabel = NovaDriftOption::DescribeKit(
					a_living.chamberId,
					a_living.fireMods,
					a_living.shieldId);
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Wild,
					a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].material);
				return true;
			}
			if (const auto chamber = NovaDriftOption::ChamberOfMutagen(a_mutagenId); !chamber.empty()) {
				if (!Config::Get().NovaDriftOption().registerWeapons) {
					return false;
				}
				a_living.chamberId = std::string{ chamber };
				a_living.lastWeaponLabel = NovaDriftOption::DescribeKit(
					a_living.chamberId,
					a_living.fireMods,
					a_living.shieldId);
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Wild,
					a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].material);
				return true;
			}
			if (const auto shield = NovaDriftOption::ShieldOfMutagen(a_mutagenId); !shield.empty()) {
				if (!Config::Get().NovaDriftOption().registerShields) {
					return false;
				}
				if (a_living.shieldId == shield) {
					a_living.shieldId.clear();
				} else {
					a_living.shieldId = std::string{ shield };
				}
				if (shield == "lwHaloShield" || a_living.shieldId == "lwHaloShield") {
					if (a_living.shieldId == "lwHaloShield") {
						a_living.wildTissue |= WildTissue::Halo;
					} else {
						a_living.wildTissue &= ~WildTissue::Halo;
					}
				}
				if (shield == "lwSiphonShieldModule") {
					if (a_living.shieldId == "lwSiphonShieldModule") {
						a_living.wildTissue |= WildTissue::Siphon;
					} else {
						a_living.wildTissue &= ~WildTissue::Siphon;
					}
				}
				a_living.lastWeaponLabel = NovaDriftOption::DescribeKit(
					a_living.chamberId,
					a_living.fireMods,
					a_living.shieldId);
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Wild,
					a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material);
				return true;
			}
			if (const auto bit = NovaDriftOption::FireBitOfMutagen(a_mutagenId)) {
				if (!Config::Get().NovaDriftOption().registerMods) {
					return false;
				}
				a_living.fireMods ^= bit;
				a_living.lastWeaponLabel = NovaDriftOption::DescribeKit(
					a_living.chamberId,
					a_living.fireMods,
					a_living.shieldId);
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Wild,
					a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].material);
				return true;
			}
			if (a_mutagenId == MutagenId::LivingBlink) {
				a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material = HullMaterial::RiftTar;
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Material,
					a_mutagenId,
					HullMaterial::RiftTar);
				EnsureAbilityFavs(a_living);
				return true;
			}
			if (a_mutagenId == MutagenId::AbilityDyingStar) {
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Wild,
					a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].material);
				EnsureAbilityFavs(a_living);
				REX::INFO("[Biometal] unlocked Dying Star ability");
				return true;
			}
			if (a_mutagenId == MutagenId::AbilityMaelstrom) {
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Wild,
					a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material);
				EnsureAbilityFavs(a_living);
				REX::INFO("[Biometal] unlocked Maelstrom ability");
				return true;
			}
			if (a_mutagenId == MutagenId::LivingStreamline) {
				a_living.thrustMul = std::min(1.35f, a_living.thrustMul * 1.12f);
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Structural,
					a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Lungs)].material);
				return true;
			}
			if (a_mutagenId == MutagenId::LivingNanotech) {
				a_living.wildTissue |= WildTissue::Hypermetabolism | WildTissue::Regeneration;
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Wild,
					a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Glands)].material);
				return true;
			}
			if (a_mutagenId == MutagenId::LivingSpontaneous) {
				a_living.wildTissue |= WildTissue::ExplosiveGrowth;
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Wild,
					a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Glands)].material);
				return true;
			}
			{
				MutationPool::BodyKit kit = MutationPool::BodyKit::None;
				switch (a_mutagenId) {
				case MutagenId::BodyKitStandard:
					kit = MutationPool::BodyKit::Standard;
					break;
				case MutagenId::BodyKitAssault:
					kit = MutationPool::BodyKit::Assault;
					break;
				case MutagenId::BodyKitArchitect:
					kit = MutationPool::BodyKit::Architect;
					break;
				case MutagenId::BodyKitEngineer:
					kit = MutationPool::BodyKit::Engineer;
					break;
				case MutagenId::BodyKitResearch:
					kit = MutationPool::BodyKit::Research;
					break;
				case MutagenId::BodyKitCourser:
					kit = MutationPool::BodyKit::Courser;
					break;
				case MutagenId::BodyKitStealth:
					kit = MutationPool::BodyKit::Stealth;
					break;
				case MutagenId::BodyKitViper:
					kit = MutationPool::BodyKit::Viper;
					break;
				case MutagenId::BodyKitFirefly:
					kit = MutationPool::BodyKit::Firefly;
					break;
				case MutagenId::BodyKitHullbreaker:
					kit = MutationPool::BodyKit::Hullbreaker;
					break;
				case MutagenId::BodyKitSpectre:
					kit = MutationPool::BodyKit::Spectre;
					break;
				case MutagenId::BodyKitSentinel:
					kit = MutationPool::BodyKit::Sentinel;
					break;
				case MutagenId::BodyKitCarrier:
					kit = MutationPool::BodyKit::Carrier;
					break;
				case MutagenId::BodyKitBattery:
					kit = MutationPool::BodyKit::Battery;
					break;
				case MutagenId::BodyKitLeviathan:
					kit = MutationPool::BodyKit::Leviathan;
					break;
				default:
					break;
				}
				if (kit != MutationPool::BodyKit::None) {
					a_living.bodyKit = kit;
					const auto bias = MutationPool::BiasOf(kit);
					a_living.thrustMul = bias.thrustMul;
					if (kit == MutationPool::BodyKit::Stealth) {
						a_living.camouflage = true;
					}
					if (kit == MutationPool::BodyKit::Viper) {
						a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].corruption =
							Corruption::Parasitic;
					}
					if (kit == MutationPool::BodyKit::Firefly) {
						a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material =
							HullMaterial::PlasmaThread;
						RefreshPlateMaterials(a_living, HullMaterial::PlasmaThread);
					}
					if (kit == MutationPool::BodyKit::Hullbreaker) {
						a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material =
							HullMaterial::LiquidIron;
						RefreshPlateMaterials(a_living, HullMaterial::LiquidIron);
					}
					if (kit == MutationPool::BodyKit::Spectre) {
						a_living.camouflage = true;
						a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material =
							HullMaterial::RiftTar;
						RefreshPlateMaterials(a_living, HullMaterial::RiftTar);
					}
					if (kit == MutationPool::BodyKit::Sentinel) {
						a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material =
							HullMaterial::ArcaneGel;
						RefreshPlateMaterials(a_living, HullMaterial::ArcaneGel);
					}
					if (kit == MutationPool::BodyKit::Carrier) {
						a_living.scaleLaunch = true;
					}
					if (kit == MutationPool::BodyKit::Battery) {
						a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material =
							HullMaterial::PlasmaThread;
						RefreshPlateMaterials(a_living, HullMaterial::PlasmaThread);
					}
					if (kit == MutationPool::BodyKit::Stealth) {
						a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material =
							HullMaterial::RiftTar;
						RefreshPlateMaterials(a_living, HullMaterial::RiftTar);
					}
					if (kit == MutationPool::BodyKit::Research) {
						a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material =
							HullMaterial::ArcaneGel;
						RefreshPlateMaterials(a_living, HullMaterial::ArcaneGel);
						a_living.scaleLaunch = true;
						// Recall (cost 3) fits level-1 capacity. Accelerate Study is pool-biased.
						if (std::find(
								a_living.mutations.begin(),
								a_living.mutations.end(),
								MutagenId::AbilityDroneRecall) == a_living.mutations.end()) {
							a_living.mutations.push_back(MutagenId::AbilityDroneRecall);
						}
					}
					// Express unique fauna silhouette without registering shop ships.
					if (const auto fam = MutationPool::FaunaFamilyOf(kit); !fam.empty()) {
						a_living.familyLine = std::string{ fam };
						SyncHullLocked(a_ship, a_living, true);
					}
					BeginMutationOnset(
						a_ship,
						a_living,
						MutagenEditKind::Lineage,
						a_mutagenId,
						a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material);
					if (kit == MutationPool::BodyKit::Research) {
						EnsureAbilityFavs(a_living);
					}
					return true;
				}
			}
			if (a_mutagenId == MutagenId::ResearchBroodHp) {
				if (!ResearchBrood::IsResearchHull(a_living.bodyKit, a_living.familyLine)) {
					return false;
				}
				a_living.research.invested += 2;
				a_living.research.persistent |= ResearchBrood::Trait::Hardened;
				BeginMutationOnset(
					a_ship, a_living, MutagenEditKind::Organ, a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Glands)].material);
				return true;
			}
			if (a_mutagenId == MutagenId::ResearchBroodDmg) {
				if (!ResearchBrood::IsResearchHull(a_living.bodyKit, a_living.familyLine)) {
					return false;
				}
				a_living.research.invested += 3;
				a_living.research.persistent |= ResearchBrood::Trait::Rapid;
				BeginMutationOnset(
					a_ship, a_living, MutagenEditKind::Organ, a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Glands)].material);
				return true;
			}
			if (a_mutagenId == MutagenId::ResearchExtraSlot) {
				if (!ResearchBrood::IsResearchHull(a_living.bodyKit, a_living.familyLine)) {
					return false;
				}
				a_living.research.invested += 4;
				a_living.research.persistent |= ResearchBrood::Trait::ExtraSlot;
				BeginMutationOnset(
					a_ship, a_living, MutagenEditKind::Organ, a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::EggChamber)].material);
				return true;
			}
			if (a_mutagenId == MutagenId::ResearchPromoteTrait) {
				if (!ResearchBrood::IsResearchHull(a_living.bodyKit, a_living.familyLine)) {
					return false;
				}
				if (!ResearchBrood::PromoteLastTraits(a_living.research)) {
					return false;
				}
				a_living.instability = std::min(1.25f, a_living.instability + 0.04f);
				BeginMutationOnset(
					a_ship, a_living, MutagenEditKind::Organ, a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Glands)].material);
				REX::INFO("[Biometal] Research promoted brood traits {:#x}", a_living.research.persistent);
				return true;
			}
			if (a_mutagenId == MutagenId::AbilityIncubationField ||
				a_mutagenId == MutagenId::AbilityAccelerateStudy ||
				a_mutagenId == MutagenId::AbilityDroneRecall ||
				a_mutagenId == MutagenId::AbilityMutagenSynthesis) {
				if (!ResearchBrood::IsResearchHull(a_living.bodyKit, a_living.familyLine)) {
					return false;
				}
				BeginMutationOnset(
					a_ship, a_living, MutagenEditKind::Lineage, a_mutagenId,
					a_living.organs[static_cast<std::size_t>(OrganId::Glands)].material);
				EnsureAbilityFavs(a_living);
				return true;
			}
			return false;
		}

		void NoteSwallowStruggle(LivingShip& a_living, float a_taken)
		{
			if (a_living.swallowId == 0 || a_taken <= 0.0f) {
				return;
			}
			a_living.swallowEscape += a_taken * 0.85f;
		}

		void ClearSwallow(LivingShip& a_living, float a_cooldown)
		{
			a_living.swallowId = 0;
			a_living.swallowPending = false;
			a_living.swallowDigestLeft = 0.0f;
			a_living.swallowEscape = 0.0f;
			a_living.swallowCooldown = std::max(a_living.swallowCooldown, a_cooldown);
		}

		[[nodiscard]] int RemapHitEdge(int a_inferred, const ArmorLayoutDef& a_layout)
		{
			if (a_inferred >= 0 && a_inferred < static_cast<int>(kArmorPlateCount) &&
				a_layout.live[static_cast<std::size_t>(a_inferred)]) {
				return a_inferred;
			}
			if (a_inferred == static_cast<int>(ArmorEdge::Front) &&
				a_layout.live[static_cast<std::size_t>(ArmorEdge::Rear)]) {
				return static_cast<int>(ArmorEdge::Rear);
			}
			if (a_inferred == static_cast<int>(ArmorEdge::Ventral) &&
				a_layout.live[static_cast<std::size_t>(ArmorEdge::Dorsal)]) {
				return static_cast<int>(ArmorEdge::Dorsal);
			}
			for (std::size_t i = 0; i < kArmorPlateCount; ++i) {
				if (a_layout.live[i] && static_cast<ArmorEdge>(i) != ArmorEdge::Veil) {
					return static_cast<int>(i);
				}
			}
			return static_cast<int>(ArmorEdge::Front);
		}

		[[nodiscard]] const ShieldConfig& ShieldCfg()
		{
			return Config::Get().Shield();
		}

		[[nodiscard]] const EggChamberConfig& EggCfg()
		{
			return Config::Get().EggChamber();
		}

		[[nodiscard]] const TranscendenceConfig& TxCfg()
		{
			return Config::Get().Transcendence();
		}

		void SyncAetherCapacity(LivingShip& a_living)
		{
			float next = Aether::MaxOf(a_living.level, a_living.rank, AetherCfg());
			if (LivingHasWild(a_living, WildTissue::Engineering)) {
				next *= 1.10f;
			}
			if (next > a_living.aetherMax) {
				a_living.aether += next - a_living.aetherMax;
			}
			a_living.aetherMax = next;
			a_living.aether = std::clamp(a_living.aether, 0.0f, a_living.aetherMax);
		}

		float SpendAetherLocked(LivingShip& a_living, float a_amount, float a_instCeil)
		{
			const auto& cfg = AetherCfg();
			if (!cfg.enabled || a_amount <= 0.0f) {
				return 0.0f;
			}
			const float spent = std::min(a_living.aether, a_amount);
			a_living.aether -= spent;
			if (spent > 0.0f) {
				a_living.instability = std::min(
					a_instCeil,
					a_living.instability + spent * cfg.instabilityPerSpent);
			}
			return spent;
		}

		[[nodiscard]] std::uint32_t CatalogId(HullMaterial a_mat);

		[[nodiscard]] const BiometalConfig& GrowthCfg()
		{
			return Config::Get().Biometal();
		}

		[[nodiscard]] Biometal::GrowthFx GrowthOf(const LivingShip& a_ship)
		{
			return Biometal::GrowthOf(a_ship.level, a_ship.rank, GrowthCfg());
		}

		void SyncGrowthLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			const auto& cfg = GrowthCfg();
			const int avLevel = Biometal::ReadLevel(a_ship, cfg);
			if (avLevel > a_living.level) {
				a_living.level = avLevel;
				a_living.rank = Biometal::RankFromLevel(a_living.level, cfg.rankAtLevels);
			} else if (a_living.level > 1) {
				(void)Biometal::WriteLevel(a_ship, a_living.level, cfg);
			} else if (a_living.level == 1 && avLevel == 1) {
				a_living.rank = Biometal::RankFromLevel(a_living.level, cfg.rankAtLevels);
			}
			SyncAetherCapacity(a_living);
		}

		void AnnounceRank(RE::TESObjectREFR* a_ship, int a_rank)
		{
			REX::INFO("[Biometal] rank-up {} ({})", Biometal::RankName(a_rank), a_rank);
			if (!a_ship) {
				return;
			}
			const auto pos = a_ship->GetPosition();
			const auto mat = CatalogId(a_rank >= 5 ? HullMaterial::PlasmaThread : HullMaterial::RiftTar);
			ARC::VisualFx::OverlayBurst(pos, mat, 0.70f + static_cast<float>(a_rank) * 0.12f);
			ARC::Audio::Play("biometal_rankup", pos, false);
		}

		void GrantXpLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living, float a_amount)
		{
			const auto& cfg = GrowthCfg();
			if (!cfg.growFromCombat || !std::isfinite(a_amount) || a_amount <= 0.0f) {
				return;
			}
			const auto progression = Biometal::ProgressionOf(cfg);
			a_amount *= DriftOf(a_living).xpMul * progression.xpMultiplier;
			a_living.xpTotal += a_amount;
			if (a_living.level >= progression.cap) {
				a_living.xp = 0.0f;
				return;
			}
			a_living.xp += a_amount;
			const int oldLevel = a_living.level;
			const int oldRank = a_living.rank;
			while (a_living.level < progression.cap) {
				const float need = Biometal::XpToNext(a_living.level, cfg);
				if (a_living.xp < need) {
					break;
				}
				a_living.xp -= need;
				++a_living.level;
				a_living.rank = Biometal::RankFromLevel(a_living.level, cfg.rankAtLevels);
				(void)Biometal::WriteLevel(a_ship, a_living.level, cfg);
				REX::INFO(
					"[Biometal] grew to level {} ({}) on {:#x}",
					a_living.level,
					Biometal::RankName(a_living.rank),
					IdOf(a_ship));
				OfferGrowthPoolLocked(a_ship, a_living);
			}
			if (a_living.level >= progression.cap) a_living.xp = 0.f;
			if (a_living.level != oldLevel) {
				ARC::VmBridge::NotifyHud(std::format("Living ship reached level {} ({})",
					a_living.level, Biometal::RankName(a_living.rank)).c_str());
			}
			if (a_living.rank > oldRank) {
				AnnounceRank(a_ship, a_living.rank);
			}
			SyncHullLocked(a_ship, a_living, true);
			SyncAetherCapacity(a_living);
		}

		[[nodiscard]] float HullPercentOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return 0.0f;
			}
			const auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return 1.0f;
			}
			const float base = a_ref->GetBaseActorValue(*av->health);
			if (base <= 0.0f) {
				return 1.0f;
			}
			return std::clamp(a_ref->GetActorValue(*av->health) / base, 0.0f, 1.0f);
		}

		[[nodiscard]] RE::TESObjectREFR* ShipOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			if (auto* ship = a_ref->GetSpaceship()) {
				return ship;
			}
			if (a_ref->GetSpaceshipPilot()) {
				return a_ref;
			}
			return nullptr;
		}

		[[nodiscard]] bool CaptainLive(RE::TESObjectREFR* a_ship)
		{
			auto* captain = a_ship ? a_ship->GetSpaceshipPilot() : nullptr;
			return captain && !captain->IsDead();
		}

		LivingShip::PreyWatch& TrackPrey(LivingShip& a_living, RE::TESObjectREFR* a_prey)
		{
			auto& watch = a_living.prey[IdOf(a_prey)];
			watch.unseen = 0.0f;
			return watch;
		}

		void ObservePrey(RE::TESObjectREFR* a_hunter, LivingShip& a_living, RE::TESObjectREFR* a_prey)
		{
			if (!a_hunter || !a_prey || a_prey == a_hunter) {
				return;
			}
			const auto id = IdOf(a_prey);
			if (id == 0) {
				return;
			}
			a_living.lastHostileId = id;
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (auto* captain = a_prey->GetSpaceshipPilot()) {
				if (captain == player) {
					return;
				}
			}

			const float hull = HullPercentOf(a_prey);
			const bool  live = CaptainLive(a_prey);
			auto&       watch = TrackPrey(a_living, a_prey);
			const auto& cfg = GrowthCfg();

			if (watch.hull < 0.0f) {
				watch.hull = hull;
				watch.hadCaptain = live;
				return;
			}

			const float drop = watch.hull - hull;
			if (drop > 0.002f) {
				GrantXpLocked(a_hunter, a_living, drop * cfg.xpHostileDamage);
			}

			if (watch.hadCaptain && !live && !watch.creditedCaptain) {
				watch.creditedCaptain = true;
				GrantXpLocked(a_hunter, a_living, cfg.xpCaptainOff);
				REX::INFO("[Biometal] captain off {:#x}", id);
			}
			if (hull <= 0.0f && !watch.creditedDestroy && id != a_living.swallowId) {
				watch.creditedDestroy = true;
				float xp = cfg.xpDestroy;
				if (watch.creditedCaptain) {
					xp *= 1.25f;
				}
				GrantXpLocked(a_hunter, a_living, xp);
				NoteKillLocked(a_hunter, a_living);
				REX::INFO("[Biometal] wrecked {:#x} (captain-off={})", id, watch.creditedCaptain);
			}

			watch.hull = hull;
			if (live) {
				watch.hadCaptain = true;
			}
		}

		void WatchPrey(RE::TESObjectREFR* a_hunter, LivingShip& a_living, RE::Actor* a_pilot, float a_dt)
		{
			if (!a_hunter || !a_pilot) {
				return;
			}
			const float range = GrowthCfg().huntRange;
			std::unordered_set<std::uint32_t> seen;

			auto consider = [&](RE::TESObjectREFR* a_ref) {
				auto* ship = ShipOf(a_ref);
				if (!ship) {
					return;
				}
				const auto id = IdOf(ship);
				if (id == 0 || id == IdOf(a_hunter)) {
					return;
				}
				seen.insert(id);
				ObservePrey(a_hunter, a_living, ship);
			};

			if (auto* combat = ARC::Targeting::CombatTarget(a_pilot)) {
				consider(combat);
			}
			for (auto* hostile : ARC::Targeting::HostilesInRange(a_pilot, range)) {
				consider(hostile);
			}
			for (auto& [id, watch] : a_living.prey) {
				if (seen.contains(id)) {
					continue;
				}
				watch.unseen += a_dt;
				if (auto* prey = SFCF::RefrSidecar::Lookup(id)) {
					if (prey != a_hunter) {
						seen.insert(id);
						ObservePrey(a_hunter, a_living, prey);
					}
					continue;
				}
				if (!watch.creditedDestroy && watch.unseen > 2.0f && id != a_living.swallowId &&
					((watch.hull >= 0.0f && watch.hull <= 0.20f) || watch.creditedCaptain)) {
					watch.creditedDestroy = true;
					const auto& cfg = GrowthCfg();
					float xp = cfg.xpDestroy;
					if (watch.creditedCaptain) {
						xp *= 1.25f;
					}
					GrantXpLocked(a_hunter, a_living, xp);
					NoteKillLocked(a_hunter, a_living);
					REX::INFO("[Biometal] prey {:#x} gone (captain-off={})", id, watch.creditedCaptain);
				}
			}
		}

		void CreditCaptureLocked(RE::TESObjectREFR* a_taken)
		{
			if (!a_taken || g_hunterId == 0 || g_hunterId == IdOf(a_taken)) {
				return;
			}
			auto* hunterLiving = FindLocked(g_hunterId);
			if (!hunterLiving) {
				return;
			}
			const auto takenId = IdOf(a_taken);
			auto it = hunterLiving->prey.find(takenId);
			if (it == hunterLiving->prey.end() || it->second.creditedCapture) {
				return;
			}
			if (!it->second.creditedCaptain && it->second.hull > 0.98f && it->second.hull >= 0.0f) {
				return;
			}
			it->second.creditedCapture = true;
			auto* hunter = hunterLiving->ref.Get();
			GrantXpLocked(hunter, *hunterLiving, GrowthCfg().xpCapture);
			REX::INFO("[Biometal] captured {:#x} for hunter {:#x}", takenId, g_hunterId);
		}

		[[nodiscard]] std::uint32_t CatalogId(HullMaterial a_mat)
		{
			if (const auto id = FLP::Catalog::Lookup(HullMaterialName(a_mat))) {
				return *id;
			}
			switch (a_mat) {
			case HullMaterial::LiquidIron:
				return static_cast<std::uint32_t>(FLP::Emit::Material::Iron);
			case HullMaterial::CryoSlush:
				return static_cast<std::uint32_t>(FLP::Emit::Material::Slush);
			case HullMaterial::RiftTar:
				return static_cast<std::uint32_t>(FLP::Emit::Material::Tar);
			case HullMaterial::PlasmaThread:
				return static_cast<std::uint32_t>(FLP::Emit::Material::Plasma);
			default:
				return static_cast<std::uint32_t>(FLP::Emit::Material::Gel);
			}
		}

		[[nodiscard]] MaterialProfile BlendShip(const LivingShip& a_ship)
		{
			// Heart and lungs dominate thrust / stealth; mantle dominates weapons.
			const auto heart = ProfileOf(a_ship.organs[static_cast<std::size_t>(OrganId::Heart)].material);
			const auto lungs = ProfileOf(a_ship.organs[static_cast<std::size_t>(OrganId::Lungs)].material);
			const auto mantle = ProfileOf(a_ship.organs[static_cast<std::size_t>(OrganId::Mantle)].material);
			const auto vascular = ProfileOf(a_ship.organs[static_cast<std::size_t>(OrganId::Vascular)].material);
			const auto glands = ProfileOf(a_ship.organs[static_cast<std::size_t>(OrganId::Glands)].material);
			MaterialProfile out{};
			out.thrust = heart.thrust * 0.55f + lungs.thrust * 0.45f;
			out.stealth = lungs.stealth * 0.70f + glands.stealth * 0.30f;
			out.arcDamage = mantle.arcDamage * 0.60f + vascular.arcDamage * 0.25f + heart.arcDamage * 0.15f;
			out.regen = glands.regen * 0.75f + heart.regen * 0.25f;
			out.conductivity = vascular.conductivity * 0.70f + heart.conductivity * 0.30f;
			out.frost = mantle.frost;
			out.voidFx = mantle.voidFx;
			out.plasma = mantle.plasma;
			out.projectileVel = lungs.projectileVel * 0.55f + mantle.projectileVel * 0.45f;
			return out;
		}

		[[nodiscard]] float PulseHzOf(const LivingShip& a_ship, const OrganRuntimeConfig& a_cfg)
		{
			const auto& heart = a_ship.organs[static_cast<std::size_t>(OrganId::Heart)];
			const auto  fx = OrganMaterialFx(OrganId::Heart, heart.material);
			const float inst = 1.0f + a_ship.instability * 0.85f;
			const float health = 0.55f + heart.health * 0.45f;
			const float growth = 0.92f + 0.08f * GrowthOf(a_ship).heart;
			return std::clamp(a_cfg.pulseHz * fx.pulseHz * inst / health * growth, 0.40f, 4.00f);
		}

		[[nodiscard]] CorruptionFx StackedMutate(const LivingShip& a_ship)
		{
			CorruptionFx stacked{};
			for (const auto& organ : a_ship.organs) {
				stacked = StackMutate(stacked, MutateOf(organ.corruption));
			}
			return stacked;
		}

		[[nodiscard]] float ThrustOf(const LivingShip& a_ship, const OrganRuntimeConfig& a_cfg)
		{
			const auto blend = BlendShip(a_ship);
			const float pulse = 0.72f + 0.28f * (0.5f + 0.5f * std::sin(a_ship.pulsePhase * 6.2831853f));
			const float lungs = a_ship.organs[static_cast<std::size_t>(OrganId::Lungs)].health;
			float thrust = pulse * a_ship.pressure * blend.thrust * lungs * GrowthOf(a_ship).lungs;
			thrust *= 1.0f + a_ship.instability * 0.35f;
			const auto mut = StackedMutate(a_ship);
			if (mut.voidPhase) {
				thrust *= 1.08f;
			}
			if (a_ship.overloadStun > 0.0f) {
				thrust *= 0.35f;
			}
			if (AetherCfg().enabled) {
				thrust *= Aether::ThrustStarveMul(
					Aether::Fill(a_ship.aether, a_ship.aetherMax),
					AetherCfg());
			}
			thrust *= std::max(0.35f, a_ship.thrustMul);
			const float size = EffectiveScaleOf(a_ship);
			thrust *= std::clamp(1.0f / size, 0.45f, 1.80f);
			if (LivingHasWild(a_ship, WildTissue::Bravado)) {
				thrust *= 1.10f;
			}
			if (LivingHasWild(a_ship, WildTissue::Agility)) {
				thrust *= 1.15f;
			}
			if (a_ship.growthKillLeft > 0.0f) {
				thrust *= 1.20f;
			}
			if (a_ship.slipstreamRun >= 1.50f) {
				thrust *= 1.25f;
			}
			thrust *= GrandeurMul(a_ship);
			thrust *= ChaoticAxisMul(a_ship, 1);
			thrust *= ObsessionMul(a_ship, 1);
			if (LivingHasWild(a_ship, WildTissue::EvolutionaryNiche) && a_ship.hullPercent < 0.40f) {
				thrust *= 1.20f;
			}
			thrust *= AtaraxiaMul(a_ship, 0.01f);
			const float maxT = a_cfg.maxThrust * std::max(1.0f, a_ship.thrustMul);
			return std::clamp(thrust, a_cfg.minThrust, maxT);
		}

		[[nodiscard]] float AmbientMulOf(RE::TESObjectREFR* a_ship, const LivingShip& a_living)
		{
			const auto& cfg = AetherCfg();
			bool nearRift = false;
			if (a_ship && ARC::DimRift::Count() > 0) {
				RE::NiPoint3 mouth{};
				if (ARC::DimRift::PrimaryPos(mouth)) {
					const auto pos = a_ship->GetPosition();
					const auto delta = pos - mouth;
					const float range = std::max(1.0f, cfg.riftRange);
					nearRift = delta.SqrLength() <= range * range;
				}
			}
			const auto mut = StackedMutate(a_living);
			const auto mantleMat = a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].material;
			const bool riftOrgan = mut.voidPhase || mantleMat == HullMaterial::RiftTar;
			return Aether::AmbientMul(nearRift, riftOrgan, cfg);
		}

		[[nodiscard]] float RegenOf(RE::TESObjectREFR* a_ship, const LivingShip& a_living)
		{
			const auto& cfg = AetherCfg();
			if (!cfg.enabled) {
				return 0.0f;
			}
			const auto growth = GrowthOf(a_living);
			const auto& heart = a_living.organs[static_cast<std::size_t>(OrganId::Heart)];
			const auto& lungs = a_living.organs[static_cast<std::size_t>(OrganId::Lungs)];
			const auto& glands = a_living.organs[static_cast<std::size_t>(OrganId::Glands)];
			return Aether::RegenPerSecond(
				PulseHzOf(a_living, OrgansCfg()),
				heart.health,
				growth.heart,
				a_living.pressure,
				lungs.health,
				glands.health,
				growth.gland,
				a_living.instability,
				Aether::Fill(a_living.aether, a_living.aetherMax),
				AmbientMulOf(a_ship, a_living),
				cfg);
		}

		[[nodiscard]] float SignatureOf(const LivingShip& a_ship)
		{
			const auto blend = BlendShip(a_ship);
			const auto lungsFx = OrganMaterialFx(
				OrganId::Lungs,
				a_ship.organs[static_cast<std::size_t>(OrganId::Lungs)].material);
			const float stealth = blend.stealth * lungsFx.stealth;
			const float loud = a_ship.pressure * (2.0f - stealth);
			float sig = std::clamp(loud, 0.15f, 2.00f);
			if (a_ship.camouflage && a_ship.pressure < 0.45f) {
				sig *= 0.72f;
			}
			return sig;
		}

		[[nodiscard]] RE::NiPoint3 ForwardOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return { 0.0f, 1.0f, 0.0f };
			}
			const float yaw = a_ref->GetAngleZ();
			const float pitch = a_ref->GetAngleX();
			const float flat = std::cos(pitch);
			RE::NiPoint3 dir{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			if (dir.Unitize() <= 0.0f) {
				return { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] bool PlayerPilots(RE::TESObjectREFR* a_ship)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || !a_ship) {
				return false;
			}
			return a_ship->GetSpaceshipPilot() == player;
		}

		[[nodiscard]] bool BoostHeld()
		{
			if (!ARC::Input::Live()) {
				return false;
			}
			return ARC::Input::Held(kKeyLShift) || ARC::Input::Held(kKeyRShift) ||
				ARC::Input::Held(ARC::Input::kGamepadRT) || ARC::Input::Held(kKeySpace);
		}

		[[nodiscard]] bool CruiseHeld()
		{
			return ARC::Input::Live() && ARC::Input::Held(kKeyW);
		}

		void WatchPilotInput()
		{
			if (g_inputWatched) {
				return;
			}
			g_inputWatched = true;
			ARC::Input::Watch(kKeyW);
			ARC::Input::Watch(kKeyLShift);
			ARC::Input::Watch(kKeyRShift);
			ARC::Input::Watch(kKeySpace);
			ARC::Input::Watch(kKeyC);
			ARC::Input::Watch(kKeyV);
			ARC::Input::Watch(kKeyB);
			ARC::Input::Watch(kKeyN);
			ARC::Input::Watch(ARC::Input::kGamepadRT);
		}

		bool KickAlongLook(RE::TESObjectREFR* a_ship, float a_speed, std::uint32_t a_mat, bool a_hop)
		{
			if (!a_ship || a_speed <= 0.0f) {
				return false;
			}
			const auto dir = ForwardOf(a_ship);
			const bool driven = ARC::Havok::Drive(a_ship, dir * a_speed);
			const auto pos = a_ship->GetPosition();
			ARC::VisualFx::OverlayBurst(pos, a_mat, a_hop ? 0.85f : 0.40f);
			if (a_hop) {
				ARC::Audio::Play("biometal_hop", pos, false);
			}
			return driven;
		}

		void SeedOrgans(LivingShip& a_ship, const OrganRuntimeConfig& a_cfg)
		{
			for (std::size_t i = 0; i < kOrganCount; ++i) {
				auto& organ = a_ship.organs[i];
				organ.material = DefaultMaterialOf(static_cast<OrganId>(i), a_cfg);
				organ.corruption = Corruption::None;
				organ.health = 1.0f;
				organ.load = 0.0f;
				organ.cooldown = 0.0f;
			}
			a_ship.pressure = a_cfg.defaultPressure;
			a_ship.pressureTarget = a_cfg.defaultPressure;
			a_ship.pressureCommand = a_cfg.defaultPressure;
			SyncAetherCapacity(a_ship);
			a_ship.aether = a_ship.aetherMax;
			SeedArmor(a_ship);
		}

		[[nodiscard]] float ArmorAbsorbMul(HullMaterial a_mat, const ArmorConfig& a_cfg) noexcept
		{
			switch (a_mat) {
			case HullMaterial::LiquidIron:
				return a_cfg.absorbIron;
			case HullMaterial::ArcaneGel:
				return a_cfg.absorbGel;
			case HullMaterial::CryoSlush:
				return a_cfg.absorbCryo;
			case HullMaterial::RiftTar:
				return a_cfg.absorbRift;
			case HullMaterial::PlasmaThread:
				return a_cfg.absorbPlasma;
			default:
				return 1.0f;
			}
		}

		[[nodiscard]] float ArmorRegenMul(HullMaterial a_mat, const ArmorConfig& a_cfg) noexcept
		{
			switch (a_mat) {
			case HullMaterial::LiquidIron:
				return a_cfg.regenIron;
			case HullMaterial::ArcaneGel:
				return a_cfg.regenGel;
			case HullMaterial::CryoSlush:
				return a_cfg.regenCryo;
			case HullMaterial::RiftTar:
				return a_cfg.regenRift;
			case HullMaterial::PlasmaThread:
				return a_cfg.regenPlasma;
			default:
				return 1.0f;
			}
		}

		[[nodiscard]] float PlateHpMaxOf(HullMaterial a_mat, int a_rank) noexcept
		{
			float hold = 1.0f;
			switch (a_mat) {
			case HullMaterial::LiquidIron:
				hold = 1.20f;
				break;
			case HullMaterial::ArcaneGel:
				hold = 0.85f;
				break;
			case HullMaterial::CryoSlush:
				hold = 0.90f;
				break;
			case HullMaterial::RiftTar:
				hold = 1.00f;
				break;
			case HullMaterial::PlasmaThread:
				hold = 0.95f;
				break;
			default:
				break;
			}
			return hold * (1.0f + 0.05f * static_cast<float>(std::max(0, a_rank - 1)));
		}

		void SeedArmor(LivingShip& a_ship)
		{
			const auto  layout = ArmorLayoutOf(a_ship);
			const auto  mesh = a_ship.organs[static_cast<std::size_t>(OrganId::Mesh)].material;
			const auto  mat = mesh == HullMaterial::Count ? HullMaterial::LiquidIron : mesh;
			for (std::size_t i = 0; i < kArmorPlateCount; ++i) {
				auto& plate = a_ship.armor[i];
				if (!layout.live[i]) {
					plate = {};
					continue;
				}
				plate.material = mat;
				plate.corruption = Corruption::None;
				plate.hp = 1.0f;
				plate.hpMax = PlateHpMaxOf(mat, a_ship.rank);
				plate.load = 0.0f;
			}
			a_ship.armorSpillFrac = 0.0f;
			a_ship.lastHitEdge = 0;
		}

		void RefreshPlateMaterials(LivingShip& a_ship, HullMaterial a_mat)
		{
			const auto layout = ArmorLayoutOf(a_ship);
			for (std::size_t i = 0; i < kArmorPlateCount; ++i) {
				if (!layout.live[i]) {
					continue;
				}
				auto& plate = a_ship.armor[i];
				plate.material = a_mat;
				plate.hpMax = PlateHpMaxOf(a_mat, a_ship.rank);
			}
		}

		void BeginMutationOnset(
			RE::TESObjectREFR* a_ship,
			LivingShip&       a_living,
			MutagenEditKind   a_kind,
			int               a_mutagenId,
			HullMaterial      a_fxMat,
			Corruption        a_mutationKind)
		{
			const auto& cfg = MutagenCfg();
			a_living.lastEditKind = a_kind;
			a_living.lastMutationId = a_mutagenId;
			if (a_mutagenId >= 0 && a_mutagenId != MutagenId::WildClear &&
				a_mutagenId != MutagenId::LivingFireClear && a_mutagenId != MutagenId::ScaleReset) {
				if (std::find(a_living.mutations.begin(), a_living.mutations.end(), a_mutagenId) ==
					a_living.mutations.end()) {
					a_living.mutations.push_back(a_mutagenId);
				}
			}
			if (a_mutationKind != Corruption::None) {
				a_living.mutationKind = a_mutationKind;
			}
			if (!cfg.enabled) {
				return;
			}
			const float ceil = 1.25f * GrowthOf(a_living).instabilityCap;
			a_living.instability = std::min(ceil, a_living.instability + cfg.injectInstability);
			a_living.mutationLeft = std::max(a_living.mutationLeft, cfg.onsetSeconds);
			if (cfg.burstFx && a_ship) {
				ARC::VisualFx::OverlayBurst(a_ship->GetPosition(), CatalogId(a_fxMat), 0.72f);
			}
		}

		[[nodiscard]] RE::TESObjectREFR* InferAttacker(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			if (a_living.lastHostileId != 0) {
				if (auto* last = SFCF::RefrSidecar::Lookup(a_living.lastHostileId)) {
					if (last != a_ship) {
						return last;
					}
				}
			}
			if (auto* pilot = a_ship ? a_ship->GetSpaceshipPilot() : nullptr) {
				if (auto* combat = ARC::Targeting::CombatTarget(pilot)) {
					if (combat != a_ship) {
						return combat;
					}
				}
			}
			RE::TESObjectREFR* best = nullptr;
			float bestD = 1.0e20f;
			const auto origin = a_ship ? a_ship->GetPosition() : RE::NiPoint3{};
			for (const auto& [id, watch] : a_living.prey) {
				(void)watch;
				auto* prey = SFCF::RefrSidecar::Lookup(id);
				if (!prey || prey == a_ship) {
					continue;
				}
				const float d = origin.GetSquaredDistance(prey->GetPosition());
				if (d < bestD) {
					bestD = d;
					best = prey;
				}
			}
			return best;
		}

		[[nodiscard]] int InferHitEdge(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			auto* attacker = InferAttacker(a_ship, a_living);
			if (!a_ship || !attacker) {
				return static_cast<int>(ArmorEdge::Front);
			}
			auto dir = attacker->GetPosition() - a_ship->GetPosition();
			if (dir.Unitize() <= 0.0f) {
				return static_cast<int>(ArmorEdge::Front);
			}
			const auto forward = ForwardOf(a_ship);
			RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
			auto right = forward.UnitCross(up);
			if (right.Length() < 0.01f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			const float f = dir.Dot(forward);
			const float r = dir.Dot(right);
			const float u = dir.Dot(up);
			const float au = std::abs(u);
			if (au > 0.45f && au >= std::abs(f) && au >= std::abs(r)) {
				return static_cast<int>(u >= 0.0f ? ArmorEdge::Dorsal : ArmorEdge::Ventral);
			}
			if (std::abs(f) >= std::abs(r)) {
				return static_cast<int>(f >= 0.0f ? ArmorEdge::Front : ArmorEdge::Rear);
			}
			return static_cast<int>(r >= 0.0f ? ArmorEdge::Starboard : ArmorEdge::Port);
		}

		[[nodiscard]] RE::NiPoint3 PlateOffset(RE::TESObjectREFR* a_ship, int a_edge)
		{
			const auto origin = a_ship ? a_ship->GetPosition() : RE::NiPoint3{};
			if (!a_ship) {
				return origin;
			}
			const auto forward = ForwardOf(a_ship);
			RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
			auto right = forward.UnitCross(up);
			if (right.Length() < 0.01f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			constexpr float kReach = 90.0f;
			switch (static_cast<ArmorEdge>(a_edge)) {
			case ArmorEdge::Rear:
				return origin - forward * kReach;
			case ArmorEdge::Port:
				return origin - right * kReach;
			case ArmorEdge::Starboard:
				return origin + right * kReach;
			case ArmorEdge::Ventral:
				return origin - up * 50.0f;
			case ArmorEdge::Dorsal:
				return origin + up * 50.0f;
			case ArmorEdge::Veil:
				return origin;
			default:
				return origin + forward * kReach;
			}
		}

		// POD plate math. HealHull / OverlayBurst stay on the caller (main thread).
		struct ArmorHitResult
		{
			float absorb{ 0.0f };
			float spill{ 0.0f };
			int   edge{ 0 };
			bool  ruptured{ false };
		};

		[[nodiscard]] ArmorHitResult ResolveArmorHit(LivingShip& a_living, RE::TESObjectREFR* a_ship, float a_taken)
		{
			ArmorHitResult hit{};
			const auto& acfg = ArmorCfg();
			if (!acfg.enabled || a_taken <= 0.0f) {
				hit.spill = a_taken;
				a_living.armorSpillFrac = a_taken > 0.0f ? 1.0f : 0.0f;
				return hit;
			}
			const auto layout = ArmorLayoutOf(a_living);
			float      remaining = a_taken;
			if (LivingHasWild(a_living, WildTissue::AdaptiveArmor)) {
				remaining *= 0.85f;
			}
			remaining *= ObsessionMul(a_living, 3) > 1.0f ? 0.85f :
				(LivingHasWild(a_living, WildTissue::Obsession) ? 1.15f : 1.0f);
			const float size = EffectiveScaleOf(a_living);

			if (layout.veilWrap && layout.live[static_cast<std::size_t>(ArmorEdge::Veil)]) {
				auto& veil = a_living.armor[static_cast<std::size_t>(ArmorEdge::Veil)];
				const float hold = std::max(0.0f, veil.hp * veil.hpMax * size);
				float       absorb =
					std::min(hold, remaining * acfg.veilAbsorbFraction * ArmorAbsorbMul(veil.material, acfg) * size);
				if (veil.corruption == Corruption::Fractured) {
					absorb *= 0.80f;
				}
				const float denom = std::max(0.05f, veil.hpMax);
				veil.hp = std::max(0.0f, veil.hp - absorb / denom);
				veil.load = std::min(1.0f, veil.load + absorb * 2.0f);
				hit.absorb += absorb;
				remaining = std::max(0.0f, remaining - absorb);
			}

			const int edge = RemapHitEdge(InferHitEdge(a_ship, a_living), layout);
			auto&     plate = a_living.armor[static_cast<std::size_t>(edge)];
			const float hold = std::max(0.0f, plate.hp * plate.hpMax * size);
			float absorb =
				std::min(hold, remaining * acfg.absorbFraction * ArmorAbsorbMul(plate.material, acfg) * size);
			if (plate.corruption == Corruption::Fractured) {
				absorb *= 0.80f;
			}
			const float before = plate.hp;
			const float denom = std::max(0.05f, plate.hpMax);
			plate.hp = std::max(0.0f, plate.hp - absorb / denom);
			plate.load = std::min(
				1.0f,
				plate.load + absorb * 2.5f + (remaining - absorb > 0.001f ? 0.12f : 0.0f));
			hit.absorb += absorb;
			hit.spill = std::max(0.0f, a_taken - hit.absorb);
			hit.edge = edge;
			hit.ruptured = before > 0.002f && plate.hp <= 0.002f;
			a_living.armorSpillFrac = a_taken > 0.0001f ? hit.spill / a_taken : 0.0f;
			a_living.lastHitEdge = edge;
			return hit;
		}

		void RegenArmorPlates(LivingShip& a_living, float a_glandHealth, float a_glandRegen, float a_growthGland)
		{
			const auto& acfg = ArmorCfg();
			if (!acfg.enabled) {
				return;
			}
			const auto layout = ArmorLayoutOf(a_living);
			for (std::size_t i = 0; i < kArmorPlateCount; ++i) {
				if (!layout.live[i]) {
					continue;
				}
				auto& plate = a_living.armor[i];
				const float mul =
					ArmorRegenMul(plate.material, acfg) * ProfileOf(plate.material).regen * a_glandRegen;
				float cap = 1.0f;
				if (plate.material == HullMaterial::CryoSlush) {
					cap = acfg.cryoHpCap;
				}
				plate.hp = std::min(cap, plate.hp + acfg.armorRegenPerPulse * a_glandHealth * mul * a_growthGland);
				plate.load = std::max(0.0f, plate.load - 0.22f);
			}
		}

		void StressOrgansOnSpill(LivingShip& a_living, float a_spill)
		{
			if (a_spill <= 0.0f) {
				return;
			}
			const float stress = std::min(0.45f, a_spill * ArmorCfg().spillOrganLoad * 4.0f);
			auto bump = [&](OrganId a_id, float a_mul) {
				auto& o = a_living.organs[static_cast<std::size_t>(a_id)];
				o.load = std::min(1.0f, o.load + stress * a_mul);
			};
			bump(OrganId::Heart, 1.00f);
			bump(OrganId::Lungs, 0.70f);
			bump(OrganId::Mantle, 0.55f);
			bump(OrganId::Vascular, 0.85f);
			bump(OrganId::Glands, 0.60f);
			bump(OrganId::Mesh, 0.50f);
		}

		[[nodiscard]] RE::ActorValueInfo* ShieldHealthInfo()
		{
			const auto& cfg = ShieldCfg();
			if (auto* av = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(cfg.healthAV)) {
				return av;
			}
			if (auto* av = SFCF::Forms::ByEditorID<RE::ActorValueInfo>("ShieldHealth")) {
				return av;
			}
			return nullptr;
		}

		[[nodiscard]] float ShieldMaxOf(RE::TESObjectREFR* a_ship, RE::ActorValueInfo* a_health)
		{
			if (!a_ship || !a_health) {
				return 0.0f;
			}
			const auto& cfg = ShieldCfg();
			if (auto* maxAv = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(cfg.maxAV)) {
				const float capped = a_ship->GetActorValue(*maxAv);
				if (capped > 0.0f) {
					return capped;
				}
			}
			const float base = a_ship->GetBaseActorValue(*a_health);
			return base > 0.0f ? base : 0.0f;
		}

		[[nodiscard]] float ShieldPercentOf(RE::TESObjectREFR* a_ship)
		{
			auto* health = ShieldHealthInfo();
			if (!health) {
				return 1.0f;
			}
			const float max = ShieldMaxOf(a_ship, health);
			if (max <= 0.0f) {
				return 1.0f;
			}
			return std::clamp(a_ship->GetActorValue(*health) / max, 0.0f, 1.0f);
		}

		void HealShield(RE::TESObjectREFR* a_ship, float a_fraction)
		{
			if (!a_ship || a_fraction <= 0.0f) {
				return;
			}
			auto* health = ShieldHealthInfo();
			if (!health) {
				return;
			}
			const float max = ShieldMaxOf(a_ship, health);
			if (max <= 0.0f) {
				return;
			}
			const float current = a_ship->GetActorValue(*health);
			const float missing = std::max(0.0f, max - current);
			const float heal = std::min(missing, max * a_fraction);
			if (heal > 0.0f) {
				a_ship->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *health, heal);
			}
		}

		void WoundShield(RE::TESObjectREFR* a_ship, float a_fraction)
		{
			if (!a_ship || a_fraction <= 0.0f) {
				return;
			}
			auto* health = ShieldHealthInfo();
			if (!health) {
				return;
			}
			const float max = ShieldMaxOf(a_ship, health);
			if (max <= 0.0f) {
				return;
			}
			a_ship->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *health, -max * a_fraction);
		}

		void PolarTryInvert(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			if (!a_ship || !LivingHasWild(a_living, WildTissue::PolarInversion) || a_living.polarCooldown > 0.0f) {
				return;
			}
			const float hull = HullPercentOf(a_ship);
			const float shield = ShieldPercentOf(a_ship);
			const float delta = shield - hull;
			if (delta > 0.002f) {
				HealHull(a_ship, delta);
				WoundShield(a_ship, delta);
			} else if (delta < -0.002f) {
				WoundHull(a_ship, -delta);
				HealShield(a_ship, -delta);
			} else {
				return;
			}
			a_living.polarCooldown = 20.0f;
			a_living.hullPercent = HullPercentOf(a_ship);
			a_living.hullIntegrity = a_living.hullPercent;
			a_living.shieldPercent = ShieldPercentOf(a_ship);
			a_living.lastHullPercent = a_living.hullPercent;
			a_living.lastShieldPercent = a_living.shieldPercent;
			ARC::VisualFx::OverlayBurst(
				a_ship->GetPosition(),
				CatalogId(HullMaterial::PlasmaThread),
				0.78f);
		}

		void QuantumTryHop(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			if (!a_ship || !LivingHasWild(a_living, WildTissue::QuantumDecoherence) ||
				a_living.hopCooldown > 0.0f) {
				return;
			}
			if (g_unit(g_rng) >= 0.12f) {
				return;
			}
			const float hop = 28.0f + 40.0f * g_unit(g_rng);
			if (KickAlongLook(a_ship, hop, CatalogId(HullMaterial::RiftTar), true)) {
				a_living.hopCooldown = 1.10f;
			}
		}

		struct ShieldFieldFx
		{
			float regenMul{ 1.0f };
			float maxMul{ 1.0f };
			float instabilitySens{ 1.0f };
			float phaseChance{ 0.0f };
			float hopMeters{ 0.0f };
			float takenMul{ 1.0f };
			float absorbHeal{ 0.0f };
			float auraScale{ 0.0f };
			int   lobes{ 1 };
			bool  cryoBrittle{ false };
			bool  parasitic{ false };
			bool  chaotic{ false };
			bool  voidPhase{ false };
			bool  plasmaIon{ false };
			bool  ironHeavy{ false };
			bool  thermalHeat{ false };
			bool  siphon{ false };
			bool  halo{ false };
			bool  explosive{ false };
			std::string_view shieldLabel{};
		};

		[[nodiscard]] float ShieldRegenMulOf(HullMaterial a_mat, const ShieldConfig& a_cfg) noexcept
		{
			switch (a_mat) {
			case HullMaterial::LiquidIron:
				return a_cfg.regenIron;
			case HullMaterial::ArcaneGel:
				return a_cfg.regenGel;
			case HullMaterial::CryoSlush:
				return a_cfg.regenCryo;
			case HullMaterial::RiftTar:
				return a_cfg.regenRift;
			case HullMaterial::PlasmaThread:
				return a_cfg.regenPlasma;
			default:
				return 1.0f;
			}
		}

		[[nodiscard]] float ShieldMaxMulOf(HullMaterial a_mat, const ShieldConfig& a_cfg) noexcept
		{
			switch (a_mat) {
			case HullMaterial::LiquidIron:
				return a_cfg.maxIron;
			case HullMaterial::ArcaneGel:
				return a_cfg.maxGel;
			case HullMaterial::CryoSlush:
				return a_cfg.maxCryo;
			case HullMaterial::RiftTar:
				return a_cfg.maxRift;
			case HullMaterial::PlasmaThread:
				return a_cfg.maxPlasma;
			default:
				return 1.0f;
			}
		}

		[[nodiscard]] ShieldFieldFx ShieldFxOf(const LivingShip& a_ship)
		{
			const auto& cfg = ShieldCfg();
			const auto& mesh = a_ship.organs[static_cast<std::size_t>(OrganId::Mesh)];
			ShieldFieldFx fx{};
			fx.regenMul = ShieldRegenMulOf(mesh.material, cfg) * ProfileOf(mesh.material).regen;
			fx.maxMul = ShieldMaxMulOf(mesh.material, cfg);
			fx.instabilitySens = 1.0f;
			fx.takenMul = 1.0f;
			fx.cryoBrittle = mesh.material == HullMaterial::CryoSlush;
			fx.ironHeavy = mesh.material == HullMaterial::LiquidIron;
			fx.plasmaIon = mesh.material == HullMaterial::PlasmaThread;
			if (fx.ironHeavy) {
				fx.takenMul *= 0.88f;
			}
			if (fx.plasmaIon) {
				fx.instabilitySens *= 1.25f;
			}
			if (mesh.material == HullMaterial::RiftTar) {
				fx.phaseChance = 0.18f;
			}

			float iron = 0.0f;
			float gel = 0.0f;
			float cryo = 0.0f;
			float rift = 0.0f;
			float plasma = 0.0f;
			const auto  layout = ArmorLayoutOf(a_ship);
			int         livePlates = 0;
			for (std::size_t i = 0; i < kArmorPlateCount; ++i) {
				if (!layout.live[i]) {
					continue;
				}
				++livePlates;
				switch (a_ship.armor[i].material) {
				case HullMaterial::LiquidIron:
					++iron;
					break;
				case HullMaterial::ArcaneGel:
					++gel;
					break;
				case HullMaterial::CryoSlush:
					++cryo;
					break;
				case HullMaterial::RiftTar:
					++rift;
					break;
				case HullMaterial::PlasmaThread:
					++plasma;
					break;
				default:
					break;
				}
			}
			const float inv = livePlates > 0 ? 1.0f / static_cast<float>(livePlates) : 1.0f;
			fx.maxMul *= 1.0f + (cfg.armorIronMaxMul - 1.0f) * iron * inv;
			fx.regenMul *= 1.0f + (cfg.armorGelRegenMul - 1.0f) * gel * inv;
			fx.regenMul *= 1.0f + (cfg.armorCryoRegenMul - 1.0f) * cryo * inv;
			fx.phaseChance *= 1.0f + (cfg.armorRiftPhaseMul - 1.0f) * rift * inv;
			fx.instabilitySens *= 1.0f + (cfg.armorPlasmaSensMul - 1.0f) * plasma * inv;

			const auto mut = MutateOf(mesh.corruption);
			fx.parasitic = mut.parasitic;
			fx.chaotic = mut.chaotic;
			fx.voidPhase = mut.voidPhase;
			fx.hopMeters = mut.hopMeters;
			fx.instabilitySens *= mut.instabilityMul;
			if (mesh.corruption == Corruption::Fractured) {
				fx.lobes = 1 + static_cast<int>(std::min(3u, mut.extraHexes));
			}
			if (mut.voidPhase) {
				fx.phaseChance = std::max(fx.phaseChance, mut.hopChance);
			}
			if (mut.chaotic) {
				fx.regenMul *= 0.70f + 0.60f * g_unit(g_rng);
				fx.takenMul *= 0.75f + 0.50f * g_unit(g_rng);
				fx.instabilitySens *= 0.80f + 0.50f * g_unit(g_rng);
			}
			const auto drift = DriftOf(a_ship);
			fx.maxMul *= drift.shieldMaxMul;
			fx.regenMul *= drift.shieldRegenMul;
			const float size = EffectiveScaleOf(a_ship);
			fx.maxMul *= size;
			fx.regenMul *= std::clamp(1.0f / std::sqrt(std::max(0.35f, size)), 0.70f, 1.35f);
			if (LivingHasWild(a_ship, WildTissue::Hypermetabolism)) {
				fx.regenMul *= 1.50f;
			}
			if (LivingHasWild(a_ship, WildTissue::Engineering)) {
				fx.maxMul *= 1.10f;
				fx.regenMul *= 1.10f;
			}
			if (LivingHasWild(a_ship, WildTissue::AdaptiveArmor)) {
				fx.maxMul *= 0.75f;
				fx.takenMul *= 0.85f;
			}
			fx.maxMul *= AtaraxiaMul(a_ship, 0.01f);
			fx.maxMul *= GrandeurMul(a_ship);
			fx.maxMul *= ChaoticAxisMul(a_ship, 2);
			fx.maxMul *= ObsessionMul(a_ship, 2);
			if (LivingHasWild(a_ship, WildTissue::SolarHeart)) {
				fx.maxMul *= 1.20f;
			}
			if (LivingHasWild(a_ship, WildTissue::TwinStrike)) {
				fx.regenMul *= 0.93f;
			}
			if (LivingHasWild(a_ship, WildTissue::EvolutionaryNiche) && a_ship.shieldPercent >= 0.50f) {
				fx.regenMul *= 1.15f;
			}
			if (NovaDriftOption::Enabled() && !a_ship.shieldId.empty()) {
				const auto pat = NovaDriftOption::ShieldOf(
					a_ship.shieldId,
					mesh.material,
					a_ship.instability);
				fx.maxMul *= pat.maxMul;
				fx.regenMul *= pat.regenMul;
				fx.takenMul *= pat.takenMul;
				fx.phaseChance = std::max(fx.phaseChance, pat.phaseChance);
				fx.instabilitySens *= pat.instabilitySens;
				fx.auraScale = std::max(fx.auraScale, pat.auraScale);
				fx.absorbHeal = std::max(fx.absorbHeal, pat.absorbHeal);
				fx.thermalHeat = fx.thermalHeat || pat.thermalHeat;
				fx.siphon = fx.siphon || pat.siphon;
				fx.halo = fx.halo || pat.halo;
				fx.explosive = fx.explosive || pat.explosive;
				fx.shieldLabel = pat.label;
			}
			return fx;
		}

		void TickShieldField(RE::TESObjectREFR* a_ship, LivingShip& a_living, float a_dt, float a_instCeil)
		{
			const auto& cfg = ShieldCfg();
			if (!cfg.enabled || !a_ship || a_dt <= 0.0f) {
				return;
			}
			if (!ShieldHealthInfo()) {
				return;
			}

			a_living.shieldPercent = ShieldPercentOf(a_ship);
			const auto fx = ShieldFxOf(a_living);
			const auto& mesh = a_living.organs[static_cast<std::size_t>(OrganId::Mesh)];
			const auto& heart = a_living.organs[static_cast<std::size_t>(OrganId::Heart)];
			const auto& lungs = a_living.organs[static_cast<std::size_t>(OrganId::Lungs)];
			const auto& glands = a_living.organs[static_cast<std::size_t>(OrganId::Glands)];
			const auto& vascular = a_living.organs[static_cast<std::size_t>(OrganId::Vascular)];

			a_living.shieldFlickering = a_living.instability >= cfg.flickerAt || fx.voidPhase;
			a_living.shieldOverloaded =
				a_living.instability >= cfg.overloadAt || vascular.load >= OrgansCfg().vascularOverload;

			if (a_living.shieldMutationLeft > 0.0f) {
				a_living.shieldMutationLeft = std::max(0.0f, a_living.shieldMutationLeft - a_dt);
			}

			if (a_living.shieldPercent < a_living.lastShieldPercent - 0.002f) {
				float taken = (a_living.lastShieldPercent - a_living.shieldPercent) * fx.takenMul;
				a_living.animal.Hit(taken * 0.55f);
				if (LivingHasWild(a_living, WildTissue::Masochism)) {
					a_living.masochismLeft = std::max(a_living.masochismLeft, 3.0f);
				}
				NoteSwallowStruggle(a_living, taken);
				if (fx.lobes > 1) {
					const float scatter = taken * (0.12f * static_cast<float>(fx.lobes - 1));
					HealShield(a_ship, scatter);
					a_living.shieldPercent = ShieldPercentOf(a_ship);
					taken = std::max(0.0f, taken - scatter);
					const auto origin = a_ship->GetPosition();
					for (int lobe = 1; lobe < fx.lobes; ++lobe) {
						RE::NiPoint3 at = origin;
						at.x += (lobe % 2 == 0 ? 48.0f : -48.0f) * static_cast<float>(lobe);
						at.z += 22.0f * static_cast<float>(lobe);
						ARC::VisualFx::OverlayBurst(at, CatalogId(mesh.material), 0.38f);
					}
				}
				if (fx.plasmaIon && taken > 0.0f) {
					HealShield(a_ship, taken * 0.12f);
					a_living.shieldPercent = ShieldPercentOf(a_ship);
					taken *= 0.88f;
				}
				if (fx.cryoBrittle && taken >= cfg.cryoShatterTaken) {
					taken *= 1.35f;
					a_living.shieldMutationLeft = std::max(a_living.shieldMutationLeft, 2.5f);
					ARC::VisualFx::OverlayBurst(
						a_ship->GetPosition(),
						CatalogId(HullMaterial::CryoSlush),
						0.70f);
				}
				if ((fx.voidPhase || fx.phaseChance > 0.0f) &&
					g_unit(g_rng) < std::clamp(fx.phaseChance, 0.0f, 0.65f)) {
					const float healed = taken * cfg.phaseHealFrac;
					HealShield(a_ship, healed);
					a_living.shieldPercent = ShieldPercentOf(a_ship);
					taken = std::max(0.0f, taken - healed);
					ARC::VisualFx::OverlayBurst(
						a_ship->GetPosition(),
						CatalogId(HullMaterial::RiftTar),
						0.45f);
				}
				if (fx.parasitic && taken > 0.0f) {
					HealHull(a_ship, taken * cfg.parasiticLeech);
				}
				if (LivingHasWild(a_living, WildTissue::Siphon) && taken > 0.0f) {
					HealShield(a_ship, taken * 0.18f);
					a_living.shieldPercent = ShieldPercentOf(a_ship);
				}
				if ((fx.siphon || a_living.shieldId.find("Siphon") != std::string::npos) && taken > 0.0f &&
					!LivingHasWild(a_living, WildTissue::Siphon)) {
					HealShield(a_ship, taken * 0.18f);
					a_living.shieldPercent = ShieldPercentOf(a_ship);
				}
				if (fx.absorbHeal > 0.0f && taken > 0.0f) {
					HealShield(a_ship, taken * fx.absorbHeal);
					a_living.shieldPercent = ShieldPercentOf(a_ship);
				}
				if (fx.thermalHeat && taken > 0.0f) {
					a_living.heatStacks = std::min(1.0f, a_living.heatStacks + taken * 1.8f);
					if (a_living.heatStacks >= 1.0f) {
						a_living.heatStacks = 0.0f;
						ARC::VisualFx::OverlayBurst(
							a_ship->GetPosition(),
							CatalogId(HullMaterial::PlasmaThread),
							0.85f);
						a_living.instability = std::min(
							a_instCeil,
							a_living.instability + 0.06f);
					}
				}
				if (a_living.maelstromOn && a_living.shieldPercent > 0.05f && taken > 0.0f) {
					a_living.maelstromPower = std::min(40.0f, a_living.maelstromPower + taken * 18.0f);
				}
				if (LivingHasWild(a_living, WildTissue::Aegis) && taken > 0.0f) {
					if (auto* atk = InferAttacker(a_ship, a_living)) {
						WoundHull(atk, taken * 0.08f);
						ARC::VisualFx::OverlayBurst(
							atk->GetPosition(),
							CatalogId(HullMaterial::PlasmaThread),
							0.48f + taken);
					} else {
						ARC::VisualFx::OverlayBurst(
							a_ship->GetPosition(),
							CatalogId(HullMaterial::PlasmaThread),
							0.40f + taken);
					}
				}
				if (taken > 0.04f) {
					PolarTryInvert(a_ship, a_living);
					QuantumTryHop(a_ship, a_living);
				}
				const auto drift = DriftOf(a_living);
				if (drift.broodHealsShield && a_living.eggStock > 0 && taken > 0.0f) {
					const float brood = static_cast<float>(std::min(8, a_living.eggStock));
					HealShield(a_ship, taken * 0.06f * brood);
					a_living.shieldPercent = ShieldPercentOf(a_ship);
				}
				if (fx.voidPhase && a_living.hopCooldown <= 0.0f &&
					g_unit(g_rng) < std::clamp(fx.phaseChance * 0.45f, 0.0f, 0.28f)) {
					const float hop = std::max(18.0f, fx.hopMeters * 0.45f);
					if (KickAlongLook(a_ship, hop, CatalogId(HullMaterial::RiftTar), true)) {
						a_living.hopCooldown = 1.6f;
						ARC::VisualFx::OverlayBurst(
							a_ship->GetPosition(),
							CatalogId(HullMaterial::RiftTar),
							0.62f);
					}
				}
				a_living.instability = std::min(
					a_instCeil,
					a_living.instability + taken * cfg.damageInstability * fx.instabilitySens);
				a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].load =
					std::min(1.0f, mesh.load + taken * 1.8f);
				if (a_living.lastShieldPercent > 0.02f && a_living.shieldPercent <= 0.02f) {
					a_living.instability = std::min(
						a_instCeil,
						a_living.instability + cfg.collapseInstability * fx.instabilitySens);
					a_living.shieldMutationLeft = std::max(a_living.shieldMutationLeft, 3.0f);
					if (LivingHasWild(a_living, WildTissue::Outrage)) {
						a_living.outrageLeft = std::max(a_living.outrageLeft, 5.0f);
					}
					if (LivingHasWild(a_living, WildTissue::GalvanicOutburst)) {
						a_living.galvanicLeft = std::max(a_living.galvanicLeft, 4.0f);
						ARC::VisualFx::OverlayBurst(
							a_ship->GetPosition(),
							CatalogId(HullMaterial::PlasmaThread),
							1.05f);
					}
					if (cfg.collapseHullWound > 0.0f) {
						WoundHull(a_ship, cfg.collapseHullWound);
						a_living.hullPercent = HullPercentOf(a_ship);
						a_living.hullIntegrity = a_living.hullPercent;
					}
					ARC::VisualFx::OverlayBurst(
						a_ship->GetPosition(),
						CatalogId(mesh.material),
						0.95f * DriftOf(a_living).collapseBlast *
							(LivingHasWild(a_living, WildTissue::DeathBlossom) ? 1.45f : 1.0f));
				}
			}
			a_living.lastShieldPercent = a_living.shieldPercent;

			if (a_living.instability >= cfg.catastrophicAt && a_living.shieldPercent > 0.05f) {
				WoundShield(a_ship, 0.20f + a_living.instability * 0.15f);
				a_living.shieldPercent = ShieldPercentOf(a_ship);
				a_living.lastShieldPercent = a_living.shieldPercent;
				a_living.instability = std::min(a_instCeil, a_living.instability + 0.08f);
				a_living.shieldMutationLeft = std::max(a_living.shieldMutationLeft, 4.0f);
				ARC::VisualFx::OverlayBurst(
					a_ship->GetPosition(),
					CatalogId(HullMaterial::PlasmaThread),
					0.80f);
			}

			const bool dry = AetherCfg().enabled &&
				Aether::Fill(a_living.aether, a_living.aetherMax) < AetherCfg().repairSkipBelow;
			if (!dry && !a_living.shieldOverloaded && mesh.health > 0.15f) {
				const float pulseEnv = 0.75f + 0.25f * (0.5f + 0.5f * std::sin(a_living.pulsePhase * 6.2831853f));
				const float lungCurve = 0.55f + lungs.health * 0.45f * (0.40f + a_living.pressure * 0.60f);
				float regen = cfg.regenPerSecond * a_dt * mesh.health * heart.health * glands.health *
					fx.regenMul * pulseEnv * lungCurve * fx.maxMul;
				if (ResearchBrood::IsResearchHull(a_living.bodyKit, a_living.familyLine) &&
					a_living.research.incubationOn) {
					regen *= 1.15f;
				}
				if (a_living.shieldFlickering) {
					regen *= 0.55f + 0.45f * g_unit(g_rng);
				}
				if (regen > 0.0f && a_living.shieldPercent < 0.999f) {
					HealShield(a_ship, regen);
					a_living.shieldPercent = ShieldPercentOf(a_ship);
					a_living.lastShieldPercent = a_living.shieldPercent;
				}
			}

			if (a_living.shieldFlickering && mesh.material == HullMaterial::RiftTar &&
				g_unit(g_rng) < 0.08f * a_dt * 60.0f) {
				ARC::VisualFx::OverlayBurst(
					a_ship->GetPosition(),
					CatalogId(HullMaterial::RiftTar),
					0.22f);
			}

			if ((LivingHasWild(a_living, WildTissue::Halo) || fx.halo) && a_living.shieldPercent > 0.05f) {
				a_living.haloPulse += a_dt;
				const auto kit = DriftOf(a_living).ndKit;
				const bool sentinel = kit == "Sentinel" || kit == "SpaceManta";
				const float period = sentinel ? 0.55f : 0.85f;
				if (a_living.haloPulse >= period) {
					a_living.haloPulse = 0.0f;
					const float scale = std::max(0.52f, fx.auraScale > 0.0f ? fx.auraScale : (sentinel ? 0.72f : 0.52f));
					ARC::VisualFx::OverlayBurst(
						a_ship->GetPosition(),
						CatalogId(mesh.material == HullMaterial::CryoSlush ? HullMaterial::CryoSlush : HullMaterial::PlasmaThread),
						scale);
					WoundShield(a_ship, sentinel ? 0.012f : 0.008f);
					a_living.shieldPercent = ShieldPercentOf(a_ship);
					a_living.lastShieldPercent = a_living.shieldPercent;
				}
			}

			if (a_living.maelstromOn && a_living.shieldPercent > 0.05f) {
				a_living.maelstromPower = std::max(0.0f, a_living.maelstromPower * (1.0f - 0.35f * a_dt));
				if (a_living.maelstromPower > 1.0f) {
					ARC::VisualFx::OverlayBurst(
						a_ship->GetPosition(),
						CatalogId(HullMaterial::ArcaneGel),
						0.28f + a_living.maelstromPower * 0.01f);
					a_living.thrustMul = std::min(a_living.thrustMul, 0.88f);
				}
			} else if (a_living.maelstromCooldown > 0.0f) {
				a_living.maelstromCooldown = std::max(0.0f, a_living.maelstromCooldown - a_dt);
			}

			if (a_living.dyingStarOn) {
				WoundHull(a_ship, 0.012f * a_dt * (1.0f + a_living.instability));
				a_living.hullPercent = HullPercentOf(a_ship);
				a_living.hullIntegrity = a_living.hullPercent;
				a_living.instability = std::min(a_instCeil, a_living.instability + 0.08f * a_dt);
				a_living.thrustMul = std::min(a_living.thrustMul, 0.70f);
				ARC::VisualFx::OverlayBurst(
					a_ship->GetPosition(),
					CatalogId(HullMaterial::PlasmaThread),
					0.35f + a_living.instability * 0.25f);
			}
		}

		[[nodiscard]] int EggCapacityOf(const LivingShip& a_ship)
		{
			const auto& egg = EggCfg();
			if (!egg.enabled) {
				return 0;
			}
			const int fromRank = std::max(1, egg.baseCap + egg.capPerRank * std::max(0, a_ship.rank - 1));
			int cap = fromRank;
			if (a_ship.eggCapRegistry > 0) {
				cap = std::min(cap, a_ship.eggCapRegistry);
			}
			return std::clamp(cap, 0, egg.hardCap);
		}

		[[nodiscard]] bool EditorIdHas(RE::TESObjectREFR* a_ship, std::string_view a_token)
		{
			if (!a_ship || a_token.empty()) {
				return false;
			}
			auto has = [a_token](const char* a_edid) {
				return a_edid && std::string_view{ a_edid }.find(a_token) != std::string_view::npos;
			};
			if (has(a_ship->GetFormEditorID())) {
				return true;
			}
			if (const auto base = a_ship->GetBaseObject()) {
				return has(base->GetFormEditorID());
			}
			return false;
		}

		[[nodiscard]] bool LooksLikeKeyword(RE::TESObjectREFR* a_ship, std::string_view a_keyword)
		{
			if (!a_ship || a_keyword.empty()) {
				return false;
			}
			if (auto* keyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(a_keyword)) {
				return a_ship->HasKeyword(keyword);
			}
			return false;
		}

		[[nodiscard]] bool LooksLikeVoidShark(RE::TESObjectREFR* a_ship)
		{
			return LooksLikeKeyword(a_ship, TxCfg().voidSharkKeyword) || EditorIdHas(a_ship, "VoidShark");
		}

		[[nodiscard]] bool LooksLikeShark(RE::TESObjectREFR* a_ship)
		{
			if (LooksLikeVoidShark(a_ship)) {
				return false;
			}
			return LooksLikeKeyword(a_ship, TxCfg().sharkKeyword) || EditorIdHas(a_ship, "SpaceShark");
		}

		void ApplyFamilyLocked(LivingShip& a_living, std::string_view a_id)
		{
			const auto& egg = EggCfg();
			const auto* hull = Transcendence::Find(a_id);
			a_living.familyId = std::string{ a_id };
			if (hull) {
				a_living.familyLine = hull->family.empty() ? a_living.familyLine : hull->family;
				a_living.droneId = hull->droneId;
				a_living.eggCapRegistry = hull->eggCapacity;
				a_living.maxActive = std::max(1, hull->maxActive);
				a_living.rebuildSeconds = hull->rebuildSeconds;
				a_living.thrustMul = hull->thrustRatio > 0.01f ? hull->thrustRatio / 2.0f : 1.0f;
				a_living.weaponMul = hull->weaponDamageMult > 0.01f ? hull->weaponDamageMult : 1.0f;
				a_living.scaleLaunch = hull->scaleLaunchers;
				a_living.camouflage = hull->camouflage;
			} else {
				a_living.droneId.clear();
				a_living.eggCapRegistry = 0;
				a_living.maxActive = 8;
				a_living.rebuildSeconds = 2.0f;
				a_living.thrustMul = 1.0f;
				a_living.weaponMul = 1.0f;
				a_living.scaleLaunch = true;
				a_living.camouflage = false;
			}
			if (egg.rebuildSeconds > 0.0f) {
				a_living.rebuildSeconds = egg.rebuildSeconds;
			}
			a_living.eggStock = std::clamp(a_living.eggStock, 0, EggCapacityOf(a_living));
		}

		void SyncHullLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living, bool a_announce)
		{
			std::string requested = a_living.familyLine;
			if (requested.empty()) {
				requested = a_living.familyId;
			}
			if (LooksLikeVoidShark(a_ship) || Transcendence::IsVoidSharkLine(requested)) {
				requested = "voidShark";
				a_living.familyLine = "voidShark";
			} else if (LooksLikeShark(a_ship) || Transcendence::IsSharkLine(requested)) {
				requested = "spaceShark";
				a_living.familyLine = "spaceShark";
			} else if (requested.empty()) {
				requested = TxCfg().defaultFamily;
				a_living.familyLine = requested;
			}
			const auto resolved = Transcendence::ResolveId(
				requested,
				a_living.level,
				GrowthCfg().rankAtLevels);
			const bool changed = resolved != a_living.familyId;
			ApplyFamilyLocked(a_living, resolved);
			if (changed) {
				SeedArmor(a_living);
				BeginMutationOnset(
					a_ship,
					a_living,
					MutagenEditKind::Lineage,
					-1,
					resolved.find("Void") != std::string::npos ? HullMaterial::RiftTar :
					resolved.find("Apex") != std::string::npos ||
							resolved.find("Oracle") != std::string::npos ?
						HullMaterial::PlasmaThread :
					resolved.find("Scout") != std::string::npos ||
							resolved.find("Wraith") != std::string::npos ?
						HullMaterial::ArcaneGel :
						HullMaterial::LiquidIron);
			}
			if (changed && a_announce && a_ship) {
				REX::INFO(
					"[Transcendence] hull {} ({} {}) on {:#x}",
					resolved,
					Biometal::RankName(a_living.rank),
					a_living.level,
					IdOf(a_ship));
				if (!MutagenCfg().enabled || !MutagenCfg().burstFx) {
					const auto mat = CatalogId(
						resolved.find("Apex") != std::string::npos ||
								resolved.find("Oracle") != std::string::npos ?
							HullMaterial::PlasmaThread :
						resolved.find("Scout") != std::string::npos ||
								resolved.find("Wraith") != std::string::npos ?
							HullMaterial::ArcaneGel :
						resolved.find("Void") != std::string::npos ? HullMaterial::RiftTar :
						HullMaterial::LiquidIron);
					ARC::VisualFx::OverlayBurst(a_ship->GetPosition(), mat, 0.80f);
				}
				ARC::Audio::Play("biometal_rankup", a_ship->GetPosition(), false);
			}
		}

		[[nodiscard]] LivingShip* FindLocked(std::uint32_t a_id)
		{
			const auto it = g_ships.find(a_id);
			return it == g_ships.end() ? nullptr : &it->second;
		}

		LivingShip* EnsureLocked(RE::TESObjectREFR* a_ship, bool a_force)
		{
			if (!a_ship) {
				return nullptr;
			}
			const auto& cfg = Config::Get();
			if (!cfg.Organs().enabled && !a_force) {
				return nullptr;
			}
			if (!a_force && !Biometal::IsBiometalHull(a_ship, cfg.Biometal())) {
				return nullptr;
			}

			const auto id = IdOf(a_ship);
			if (id == 0) {
				return nullptr;
			}

			auto it = g_ships.find(id);
			if (it == g_ships.end()) {
				LivingShip born{};
				born.ref.Bind(a_ship);
				SeedOrgans(born, cfg.Organs());
				born.level = Biometal::ReadLevel(a_ship, cfg.Biometal());
				born.rank = Biometal::RankFromLevel(born.level, cfg.Biometal().rankAtLevels);
				it = g_ships.emplace(id, std::move(born)).first;
				SyncAetherCapacity(it->second);
				it->second.aether = it->second.aetherMax;
				if (NovaDriftOption::Enabled() && it->second.chamberId.empty()) {
					it->second.chamberId = std::string{ NovaDriftOption::DefaultChamber() };
				}
				SyncHullLocked(a_ship, it->second, false);
				REX::INFO(
					"[Biometal] living hull {:#x} bound ({} {} family={})",
					id,
					Biometal::RankName(it->second.rank),
					it->second.level,
					it->second.familyId);
			} else {
				it->second.ref.Bind(a_ship);
				SyncGrowthLocked(a_ship, it->second);
				SyncHullLocked(a_ship, it->second, false);
			}
			return &it->second;
		}

		void HealHull(RE::TESObjectREFR* a_ship, float a_fraction)
		{
			if (!a_ship || a_fraction <= 0.0f) {
				return;
			}
			const auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			const float base = a_ship->GetBaseActorValue(*av->health);
			if (base <= 0.0f) {
				return;
			}
			const float current = a_ship->GetActorValue(*av->health);
			const float missing = std::max(0.0f, base - current);
			const float heal = std::min(missing, base * a_fraction);
			if (heal > 0.0f) {
				a_ship->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, heal);
			}
		}

		void WoundHull(RE::TESObjectREFR* a_ship, float a_fraction)
		{
			if (!a_ship || a_fraction <= 0.0f) {
				return;
			}
			const auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			const float base = a_ship->GetBaseActorValue(*av->health);
			if (base <= 0.0f) {
				return;
			}
			a_ship->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, -base * a_fraction);
		}

		void TickTailImpact(RE::TESObjectREFR* ship, LivingShip& live, float dt)
		{
			if (live.rigSections<2 || !PlayerPilots(ship) || !ship->parentCell) {
				live.tailHistory.reset();
				return;
			}
			if (!live.tailHistory) live.tailHistory.emplace();
			auto& history=*live.tailHistory;
			history.elapsed+=dt;
			if (history.elapsed<.05f) return;
			const float elapsed=history.elapsed;
			history.elapsed=0;
			const auto frame=CMT::Living::ShipTail(IdOf(ship));
			auto* cell=ship->parentCell;
			const auto& prior=history.previous;
			if (!frame.airborne || !frame.count || !prior.count || !prior.airborne ||
			    elapsed>.2f || history.cell!=cell ||
			    frame.centers[0].GetSquaredDistance(prior.centers[0])>10000.f) {
				history.targets.clear();
				history.cell=cell;
				history.previous=frame;
				return;
			}
			// Do not call game functions that modify the cell inside its iterator.
			std::vector<RE::NiPointer<RE::TESObjectREFR>> nearby;
			const auto center=ship->GetPosition();
			cell->ForEachReferenceInRange(RE::NiPoint3A(center.x,center.y,center.z),240.f,
				[&](const RE::NiPointer<RE::TESObjectREFR>& ref) {
					if (ref && ref.get()!=ship && ref->Is(RE::FormType::kREFR) &&
					    !ref->IsDeleted() && !ref->IsDisabled()) nearby.push_back(ref);
					return RE::BSContainer::ForEachResult::kContinue;
				});
			auto* player=RE::PlayerCharacter::GetSingleton();
			decltype(history.targets) next;
			for (const auto& ref:nearby) {
				auto* target=ref.get();
				auto* pilot=target->GetSpaceshipPilot();
				if (!player || !pilot || pilot==player || pilot->IsDead() || !pilot->IsHostileToActor(player)) continue;
				const auto id=IdOf(target);
				const auto pos=target->GetPosition();
				auto [entry,added]=next.try_emplace(id);
				if (!added) continue;
				auto& now=entry->second;
				now.position=pos;
				const auto old=history.targets.find(id);
				if (old==history.targets.end() || pos.GetSquaredDistance(old->second.position)>10000.f) continue;
				now.cooldown=std::max(0.f,old->second.cooldown-elapsed);
				// Conservative central hull sphere. Keep wings and long decorative
				// projections from turning a near miss into a hit.
				const auto span=target->GetBoundMax()-target->GetBoundMin();
				const float radius=1.54f+std::clamp(.5f*std::min({span.x,span.y,span.z}),2.f,24.f);
				float force=0;
				RE::NiPoint3 point{};
				for (int i=0;i<std::min(frame.count,prior.count);++i) {
					const auto a=prior.centers[i]-old->second.position;
					const auto b=frame.centers[i]-pos;
					if (!TailImpact::Crosses({a.x,a.y,a.z},{b.x,b.y,b.z},radius)) continue;
					now.touching=true;
					const auto hit=TailImpact::Force((b-a).Length()/elapsed);
					if (hit>force) { force=hit; point=frame.centers[i]; }
				}
				if (!TailImpact::Strike(old->second.touching,now.cooldown,force) || HullPercentOf(target)<=0) continue;
				auto* av=ShieldHealthInfo();
				const float shield=av && ShieldMaxOf(target,av)>0 ? ShieldPercentOf(target):0.f;
				const auto damage=TailImpact::Split(Battery::impact(force,ship->IsInSpace(true)),shield);
				WoundShield(target,damage.shield);
				WoundHull(target,damage.hull);
				now.cooldown=1.f;
				ARC::VisualFx::OverlayBurst(point,CatalogId(HullMaterial::PlasmaThread),.8f+force);
			}
			history.targets.swap(next);
			history.previous=frame;
		}

		bool Edible(RE::TESObjectREFR* hunter, RE::TESObjectREFR* prey)
		{
			if (!hunter || !prey || prey == hunter || !PlayerPilots(hunter)) return false;
			const float hull = HullPercentOf(prey);
			const float range = SwallowCfg().range;
			return hull > 0.0f && hull <= 0.05f &&
				hunter->GetPosition().GetSquaredDistance(prey->GetPosition()) <= range * range;
		}

		void EscapeSwallow(RE::TESObjectREFR* a_whale, LivingShip& a_living, RE::TESObjectREFR* a_prey)
		{
			const auto& cfg = SwallowCfg();
			if (a_prey) {
				const auto away = ForwardOf(a_whale);
				(void)ARC::Havok::Drive(a_prey, away * (cfg.pullImpulse * 1.6f));
				ARC::VisualFx::OverlayBurst(a_prey->GetPosition(), CatalogId(HullMaterial::PlasmaThread), 0.80f);
			}
			a_living.overloadStun = std::max(a_living.overloadStun, cfg.stunSeconds);
			ARC::VisualFx::OverlayBurst(
				a_whale ? a_whale->GetPosition() : RE::NiPoint3{},
				CatalogId(HullMaterial::ArcaneGel),
				0.95f);
			ClearSwallow(a_living, cfg.cooldown);
			REX::INFO("[Biometal] swallow escape prey={:#x}", a_prey ? IdOf(a_prey) : 0u);
		}

		void ShowWaste(const LivingShip& live, const char* hint)
		{
			const auto filled = live.waste.percent / 10;
			const auto text = std::format("Waste [{}{}] {}%  {}", std::string(filled, '|'),
				std::string(10 - filled, '.'), live.waste.percent, hint);
			(void)SWP::VmBridge::WasteHud(text.c_str());
		}

		void AddWaste(LivingShip& live, int points)
		{
			if (Transcendence::ArmorFamilyKey(live.familyLine,live.familyId)=="spaceWhale")
				live.wake.Feed(points/2);
			live.animal.Feed(0.018f * points);
			if (live.waste.Full()) return;
			live.waste.Feed(points);
			ShowWaste(live, live.waste.Full() ? "Aim now. Shift+C to fire, automatic in 10s." : "");
		}

		WasteBlast::Point ToPoint(RE::NiPoint3 v) { return {v.x, v.y, v.z}; }

		bool ReleaseWaste(RE::TESObjectREFR* ship, LivingShip& live)
		{
			using namespace WasteBlast;
			if (!ship->parentCell || !PlayerPilots(ship)) return false;
			const auto origin = ship->GetPosition();
			std::vector<RE::NiPointer<RE::TESObjectREFR>> nearby;
			ship->parentCell->ForEachReference([&](const RE::NiPointer<RE::TESObjectREFR>& ref) {
				if (ref && ref.get() != ship && ref->Is(RE::FormType::kREFR) && !ref->IsDeleted() && !ref->IsDisabled() &&
					origin.GetSquaredDistance(ref->GetPosition()) <= 3200.0f * 3200.0f) nearby.push_back(ref);
				return RE::BSContainer::ForEachResult::kContinue;
			});
			// An empty cell scan cannot establish that the firing lane is clear.
			if (nearby.empty()) return false;
			std::vector<Contact> contacts;
			std::vector<RE::TESObjectREFR*> targets;
			for (const auto& ref : nearby) {
				const bool hostile = live.wasteHostiles.contains(IdOf(ref.get()));
				if (!hostile && !ref->GetSpaceshipPilot()) continue;
				contacts.push_back({ ToPoint(ref->GetPosition()), hostile, IdOf(ref.get()) });
				if (hostile) targets.push_back(ref.get());
			}
			// A combat target missing from the cell scan may be unloading.
			for (const auto id : live.wasteHostiles) {
				auto* other = SFCF::RefrSidecar::Lookup(id);
				if (other && origin.GetSquaredDistance(other->GetPosition()) < Range*Range &&
					std::find(targets.begin(), targets.end(), other) == targets.end()) return false;
			}
			const auto solution = Aim(ToPoint(origin), ToPoint(origin + live.wasteEye), ToPoint(live.wasteDirection), contacts, live.wasteTarget);
			if (live.wasteTarget && !solution.target) {
				live.wasteLost = true;
				return false;
			}
			live.wasteTarget = solution.target;
			if (!solution.safe) return false;
			const RE::NiPoint3 impact{solution.impact.x, solution.impact.y, solution.impact.z};
			auto dir = impact - origin;
			const float distance = dir.Unitize();
			if (!(distance > 0.0f)) return false;
			// Begin outside the firing hull. Keep the charge if a solid object
			// occludes the selected ship. The ship safety scan also runs when
			// the physics world has no raycast support.
			constexpr float muzzle = 55.0f;
			const auto obstruction = ARC::WorldRay::CastFor(RE::PlayerCharacter::GetSingleton(),
				origin + dir * muzzle, impact);
			if (obstruction.hit && Obstructed(distance, muzzle + obstruction.distance)) return false;
			// The actual discharge uses only explicitly hostile ships. No radial
			// engine explosion or physics impulse can catch a bystander.
			const auto plasma = CatalogId(HullMaterial::PlasmaThread);
			const auto gel = CatalogId(HullMaterial::ArcaneGel);
			const int segments = std::clamp(static_cast<int>(distance / 32.0f), 6, 48);
			ARC::Audio::Play("biometal_pulse", origin, false);
			ARC::VisualFx::OverlayBurst(origin + dir * 20.0f, gel, 1.8f);
			for (int i = 1; i <= segments; ++i) {
				const auto point = origin + dir * (distance * static_cast<float>(i) / static_cast<float>(segments));
				ARC::VisualFx::Overlay(point, dir, i % 3 ? plasma : gel, 8, 190.0f, 0.32f);
			}
			ARC::VisualFx::OverlayBurst(impact, plasma, 3.5f);
			for (auto* target : targets) {
				const auto d2 = impact.GetSquaredDistance(target->GetPosition());
				if (!(d2 <= Splash * Splash) || HullPercentOf(target) <= 0.0f) continue;
				const float force = Battery::impact(1.0f - 0.65f * std::sqrt(d2) / Splash,ship->IsInSpace(true));
				auto* shieldAV = ShieldHealthInfo();
				const float shield = shieldAV && ShieldMaxOf(target, shieldAV) > 0.0f ? ShieldPercentOf(target) : 0.0f;
				const float absorbed = std::min(shield, force);
				WoundShield(target, absorbed);
				WoundHull(target, 0.45f * (force - absorbed));
				ARC::VisualFx::OverlayBurst(target->GetPosition(), plasma, 1.6f * force);
			}
			live.wasteTarget = 0;
			live.wasteLost = false;
			live.waste.Fire();
			ShowWaste(live, "Discharged");
			REX::INFO("[Biometal] waste blast ship={:#x} distance={:.1f}", IdOf(ship), distance);
			return true;
		}

		void TickWaste(RE::TESObjectREFR* ship, LivingShip& live, float dt, bool manual)
		{
			auto& meter = live.waste;
			if (!meter.Full()) {
				if (manual) ShowWaste(live, "");
				return;
			}
			auto* camera = RE::PlayerCamera::GetSingleton();
			// Docking and landing are checked through SpaceshipReference in
			// CheckWaste. The corresponding CommonLib relocations are unset.
			if (!PlayerPilots(ship) || !camera || !camera->cameraRoot ||
				(camera->currentState && (camera->QCameraEquals(RE::CameraState::kPhotoMode) ||
					camera->QCameraEquals(RE::CameraState::kShipFarTravel) ||
					camera->QCameraEquals(RE::CameraState::kShipAction)))) {
				meter.Interrupt(live.wasteTarget != 0 || live.wasteLost);
				live.wasteReady = false;
				live.wasteTarget = 0;
				live.wasteHostiles.clear();
				return;
			}
			if (manual) {
				// Supersede an in-flight VM reply as well as a blocked lock.
				meter.Retarget();
				live.wasteReady = false;
				live.wasteTarget = 0;
				live.wasteLost = false;
			} else if (meter.needsAim) {
				if (meter.notifyAim) {
					ShowWaste(live, "Charge held. Shift+C to select a new target.");
					meter.notifyAim = false;
				}
				return;
			}
			const int before = static_cast<int>(std::ceil(meter.remaining));
			const bool request = meter.Tick(dt, manual);
			const int left = static_cast<int>(std::ceil(meter.remaining));
			if (before != left && (left == 5 || left == 2)) ShowWaste(live, left == 5 ? "5s to discharge" : "2s to discharge");
			if (live.wasteReady) {
				live.wasteReady = false;
				if (meter.pending > 0.0f && ReleaseWaste(ship, live)) return;
				meter.Hold();
				if (live.wasteLost) {
					meter.Interrupt(true);
					meter.notifyAim = false;
					ShowWaste(live, "Target lost. Shift+C to aim again.");
				} else if (!meter.warned) {
					ShowWaste(live, live.wasteTarget ? "Tracking target. Holding fire until clear." : "Holding fire. Clear the firing lane.");
					meter.warned = true;
				}
				return;
			}
			if (live.wasteLost || (!request && !(live.wasteTarget && meter.retry <= 0 && meter.pending <= 0))) return;

			const auto& world = camera->cameraRoot->world;
			live.wasteEye = world.translate - ship->GetPosition();
			live.wasteDirection = world.rotate * RE::NiPoint3{0.0f, 1.0f, 0.0f};
			if (!(live.wasteDirection.Unitize() > 0.0f)) { meter.Hold(); return; }
			// Do not reuse the first ticket of a previous game process on load.
			static int sequence = static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() % 1000000000);
			sequence = (sequence % 1000000000) + 1;
			meter.Request(sequence);
			if (!SWP::VmBridge::CheckWaste(ship, sequence)) meter.Hold();
		}

		void CompleteDigest(RE::TESObjectREFR* a_whale, LivingShip& a_living, RE::TESObjectREFR* a_prey)
		{
			const auto& cfg = SwallowCfg();
			auto& watch = TrackPrey(a_living, a_prey);
			if (!watch.creditedDestroy) {
				watch.creditedDestroy = true;
				GrantXpLocked(a_whale, a_living, GrowthCfg().xpDestroy * (watch.creditedCaptain ? 1.25f : 1.0f));
				NoteKillLocked(a_whale, a_living);
			}
			if (a_whale) {
				HealHull(a_whale, 0.08f);
				HealShield(a_whale, 0.12f);
				ARC::VisualFx::OverlayBurst(a_whale->GetPosition(), CatalogId(HullMaterial::ArcaneGel), 0.88f);
			}
			SyncAetherCapacity(a_living);
			a_living.aether = std::min(a_living.aetherMax, a_living.aether + cfg.aetherGrant);
			AddWaste(a_living, 25);
			GrantXpLocked(a_whale, a_living, GrowthCfg().xpDestroy * 0.85f);
			if (EggCfg().enabled) {
				a_living.eggStock = std::min(EggCapacityOf(a_living), a_living.eggStock + 1);
			}
			PulseTempScale(a_whale, a_living, 1.12f, 2.0f);
			ClearSwallow(a_living, cfg.cooldown * 0.75f);
			REX::INFO("[Biometal] swallow digested prey={:#x}", a_prey ? IdOf(a_prey) : 0u);
		}

		void TickSwallow(RE::TESObjectREFR* a_whale, LivingShip& a_living, float a_dt)
		{
			const auto& cfg = SwallowCfg();
			if (a_living.swallowCooldown > 0.0f) {
				a_living.swallowCooldown = std::max(0.0f, a_living.swallowCooldown - a_dt);
			}
			if (!cfg.enabled || a_living.swallowId == 0 || !a_whale || a_dt <= 0.0f) {
				return;
			}
			if (a_living.swallowPending) {
				a_living.swallowDigestLeft -= a_dt;
				if (a_living.swallowDigestLeft <= 0.0f) ClearSwallow(a_living, cfg.cooldown);
				return;
			}
			auto* prey = SFCF::RefrSidecar::Lookup(a_living.swallowId);
			if (!Edible(a_whale, prey)) {
				ClearSwallow(a_living, cfg.cooldown);
				return;
			}
			RE::NiPoint3 toWhale = a_whale->GetPosition() - prey->GetPosition();
			if (toWhale.Unitize() > 0.0f) {
				(void)ARC::Havok::Drive(prey, toWhale * cfg.pullImpulse);
			}
			if (g_unit(g_rng) < 0.12f * a_dt * 60.0f) {
				ARC::VisualFx::OverlayBurst(a_whale->GetPosition(), CatalogId(HullMaterial::ArcaneGel), 0.42f);
			}
			a_living.swallowDigestLeft = std::max(0.0f, a_living.swallowDigestLeft - a_dt);
			if (a_living.swallowEscape >= a_living.swallowEscapeNeed) {
				EscapeSwallow(a_whale, a_living, prey);
				return;
			}
			if (a_living.swallowDigestLeft <= 0.0f) {
				a_living.swallowPending = true;
				a_living.swallowDigestLeft = 60.0f; // VM watchdog, never a success signal
				if (!SWP::VmBridge::Feed(a_whale, prey, a_living.recoverCrew)) {
					ClearSwallow(a_living, cfg.cooldown);
				}
			}
		}

		bool BeginSwallow(RE::TESObjectREFR* a_whale, LivingShip& a_living, RE::TESObjectREFR* a_target)
		{
			const auto& cfg = SwallowCfg();
			if (!cfg.enabled || !Edible(a_whale, a_target)) {
				return false;
			}
			if (a_living.grazing.left > 0.0f || a_living.swallowId != 0 || a_living.swallowCooldown > 0.0f || a_living.overloadStun > 0.0f) {
				return false;
			}
			auto* prey = a_target;
			const float instCeil = OrgansCfg().catastropheAt * GrowthOf(a_living).instabilityCap + 0.25f;
			if (AetherCfg().enabled && a_living.aether < cfg.aetherCost) {
				return false;
			}
			(void)SpendAetherLocked(a_living, cfg.aetherCost, instCeil);
			a_living.swallowId = IdOf(prey);
			a_living.swallowDigestLeft = cfg.digestSeconds;
			a_living.swallowEscape = 0.0f;
			a_living.swallowEscapeNeed = cfg.escapeNeed;
			a_living.lastHostileId = a_living.swallowId;
			ObservePrey(a_whale, a_living, prey);
			RE::NiPoint3 toPrey = prey->GetPosition() - a_whale->GetPosition();
			if (toPrey.Unitize() > 0.0f) {
				(void)ARC::Havok::Drive(a_whale, toPrey * (cfg.pullImpulse * 0.35f));
				(void)ARC::Havok::Drive(prey, toPrey * (-cfg.pullImpulse));
			}
			ARC::VisualFx::OverlayBurst(a_whale->GetPosition(), CatalogId(HullMaterial::ArcaneGel), 0.95f);
			ARC::VisualFx::OverlayBurst(prey->GetPosition(), CatalogId(HullMaterial::PlasmaThread), 0.70f);
			ARC::Audio::Play("biometal_pulse", a_whale->GetPosition(), false);
			REX::INFO("[Biometal] swallow start prey={:#x}", a_living.swallowId);
			return true;
		}

		void PulseVfx(RE::TESObjectREFR* a_ship, LivingShip& a_living, bool a_overload)
		{
			if (!a_ship) {
				return;
			}
			const auto& vascular = a_living.organs[static_cast<std::size_t>(OrganId::Vascular)];
			const auto mat = CatalogId(vascular.material);
			const auto pos = a_ship->GetPosition();
			const float scale = a_overload
				? 1.35f + a_living.instability * 0.80f
				: 0.22f + vascular.load * 0.55f + a_living.instability * 0.25f;
			ARC::VisualFx::OverlayBurst(pos, mat, scale);
			if (a_overload) {
				ARC::MaterialFx::AfterBreak(nullptr, pos, mat, 80.0f, a_living.instability);
			}
		}

		void ApplyMutation(LivingShip& a_living, const OrganRuntimeConfig& a_cfg)
		{
			if (a_living.mutationLeft > 0.0f) {
				return;
			}
			if (a_living.instability < a_cfg.mutationAt) {
				return;
			}

			static constexpr Corruption kPool[] = {
				Corruption::Fractured,
				Corruption::Parasitic,
				Corruption::Chaotic,
				Corruption::VoidTouched,
			};
			const auto pick = static_cast<std::size_t>(g_rng() % 4u);
			a_living.mutationKind = kPool[pick];
			a_living.mutationLeft = 8.0f + a_living.instability * 12.0f;

			const auto organPick = static_cast<std::size_t>(g_rng() % kOrganCount);
			auto& organ = a_living.organs[organPick];
			if (organ.corruption == Corruption::None) {
				organ.corruption = a_living.mutationKind;
			}
			organ.load = std::min(1.0f, organ.load + 0.35f);

			REX::INFO(
				"[Biometal] mutation {} on {} (I={:.2f})",
				CorruptionName(a_living.mutationKind),
				OrganName(static_cast<OrganId>(organPick)),
				a_living.instability);
		}

		void Overload(RE::TESObjectREFR* a_ship, LivingShip& a_living, const OrganRuntimeConfig& a_cfg)
		{
			if (a_living.overloadStun > 0.0f) {
				return;
			}
			a_living.overloadStun = 3.0f;
			a_living.instability = 0.35f;
			for (auto& organ : a_living.organs) {
				organ.load = 1.0f;
				organ.health = std::max(0.25f, organ.health - 0.18f);
			}
			WoundHull(a_ship, a_cfg.overloadHullDamage);
			PulseVfx(a_ship, a_living, true);
			ARC::Audio::Play("biometal_overload", a_ship->GetPosition(), false);
			GrantXpLocked(a_ship, a_living, GrowthCfg().xpOverload);
			REX::WARN("[Biometal] catastrophic overload on ship {:#x}", IdOf(a_ship));
		}

		bool VentBloomLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			const auto& cfg = AetherCfg();
			const auto& organs = OrgansCfg();
			if (!cfg.enabled || a_living.bloomCooldown > 0.0f || a_living.overloadStun > 0.0f) {
				return false;
			}
			const auto& glands = a_living.organs[static_cast<std::size_t>(OrganId::Glands)];
			const float fill = Aether::Fill(a_living.aether, a_living.aetherMax);
			if (fill < cfg.repairSkipBelow || glands.health < 0.20f) {
				return false;
			}
			const float instCeil = organs.catastropheAt * GrowthOf(a_living).instabilityCap + 0.25f;
			const float cost = cfg.bloomCost * (1.0f + a_living.instability * cfg.thrustCostInstability);
			if (a_living.aether < cost * 0.50f) {
				return false;
			}
			(void)SpendAetherLocked(a_living, cost, instCeil);
			const float dump = cfg.bloomDump * glands.health * GrowthOf(a_living).gland;
			a_living.instability = std::max(0.0f, a_living.instability - dump);
			const auto gProf = ProfileOf(glands.material);
			HealHull(a_ship, cfg.bloomHeal * glands.health * gProf.regen);
			for (auto& organ : a_living.organs) {
				organ.health = std::min(1.0f, organ.health + cfg.bloomHeal * glands.health * gProf.regen);
				organ.load = std::max(0.0f, organ.load - 0.18f);
			}
			a_living.organs[static_cast<std::size_t>(OrganId::Glands)].load =
				std::min(1.0f, glands.load + 0.28f);
			a_living.bloomCooldown = cfg.bloomCooldown;
			if (a_ship) {
				const auto pos = a_ship->GetPosition();
				ARC::VisualFx::OverlayBurst(pos, CatalogId(glands.material), 0.70f + dump);
				ARC::Audio::Play("biometal_pulse", pos, false);
			}
			REX::INFO("[Biometal] glandular bloom I={:.2f} A={:.0f}", a_living.instability, a_living.aether);
			return true;
		}

		bool VentRiftLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			const auto& cfg = AetherCfg();
			const auto& organs = OrgansCfg();
			if (!cfg.enabled || a_living.riftVentCooldown > 0.0f || a_living.overloadStun > 0.0f) {
				return false;
			}
			if (a_living.rank < 3 && !StackedMutate(a_living).voidPhase) {
				return false;
			}
			const float instCeil = organs.catastropheAt * GrowthOf(a_living).instabilityCap + 0.25f;
			const float cost = cfg.riftVentCost * (1.0f + a_living.instability * cfg.thrustCostInstability);
			if (a_living.aether < cost * 0.50f) {
				return false;
			}
			(void)SpendAetherLocked(a_living, cost, instCeil);
			a_living.instability = std::max(0.05f, a_living.instability * (1.0f - cfg.riftVentDump));
			auto& glands = a_living.organs[static_cast<std::size_t>(OrganId::Glands)];
			glands.health = std::max(0.15f, glands.health - cfg.riftVentWound);
			glands.load = std::min(1.0f, glands.load + 0.40f);
			a_living.riftVentCooldown = cfg.riftVentCooldown;
			a_living.hopCooldown = std::max(a_living.hopCooldown, 1.6f);

			const float kick = std::max(organs.thrustKick * 1.8f, 48.0f);
			const bool hopped = a_ship && KickAlongLook(a_ship, kick, CatalogId(HullMaterial::RiftTar), true);
			if (a_ship) {
				if (auto* pilot = a_ship->GetSpaceshipPilot()) {
					if (auto* spell = SFCF::Forms::ByEditorID<RE::SpellItem>("Arc_Spell_DimensionalRift")) {
						const auto pos = a_ship->GetPosition();
						(void)ARC::DimRift::Fire(pilot, spell, 1, nullptr, {}, &pos);
					}
				}
			}
			REX::INFO("[Biometal] emergency rift eject hop={} I={:.2f}", hopped, a_living.instability);
			return true;
		}

		void TickEventWilds(RE::TESObjectREFR* a_ship, LivingShip& a_living, float a_dt)
		{
			if (a_dt <= 0.0f) {
				return;
			}
			a_living.growthKillLeft = std::max(0.0f, a_living.growthKillLeft - a_dt);
			a_living.polarCooldown = std::max(0.0f, a_living.polarCooldown - a_dt);
			a_living.chaosLeft = std::max(0.0f, a_living.chaosLeft - a_dt);
			a_living.galvanicLeft = std::max(0.0f, a_living.galvanicLeft - a_dt);
			if (LivingHasWild(a_living, WildTissue::ChaoticAmbition)) {
				if (a_living.chaosLeft <= 0.0f) {
					a_living.chaosLeft = 30.0f;
					a_living.chaosAxis = static_cast<int>(g_unit(g_rng) * 2.999f);
				}
			}
			if (LivingHasWild(a_living, WildTissue::Rampage)) {
				a_living.rampageLeft = std::max(0.0f, a_living.rampageLeft - a_dt);
				if (a_living.rampageLeft <= 0.0f) {
					a_living.rampageStacks = 0;
				}
			} else {
				a_living.rampageStacks = 0;
				a_living.rampageLeft = 0.0f;
			}
			const bool moving =
				a_living.pressure > 0.58f || (PlayerPilots(a_ship) && BoostHeld());
			if (LivingHasWild(a_living, WildTissue::Slipstream) && moving &&
				a_living.overloadStun <= 0.0f) {
				a_living.slipstreamRun += a_dt;
			} else {
				a_living.slipstreamRun = std::max(0.0f, a_living.slipstreamRun - a_dt * 1.60f);
			}
			if (LivingHasWild(a_living, WildTissue::ScorchingWake) && moving && a_ship) {
				a_living.wakePulse += a_dt;
				if (a_living.wakePulse >= 0.45f) {
					a_living.wakePulse = 0.0f;
					ARC::VisualFx::OverlayBurst(
						a_ship->GetPosition(),
						CatalogId(HullMaterial::PlasmaThread),
						0.32f + a_living.pressure * 0.22f);
					if (auto* atk = InferAttacker(a_ship, a_living)) {
						WoundHull(atk, 0.006f);
					}
				}
			}
			if (LivingHasWild(a_living, WildTissue::Discord) && a_ship) {
				a_living.discordPulse += a_dt;
				const float period = 0.70f;
				if (a_living.discordPulse >= period) {
					a_living.discordPulse = 0.0f;
					const int orbs = std::clamp(2 + WildCount(a_living.wildTissue) / 2, 2, 6);
					ARC::VisualFx::OverlayBurst(
						a_ship->GetPosition(),
						CatalogId(HullMaterial::PlasmaThread),
						0.28f + 0.06f * static_cast<float>(orbs));
					if (auto* atk = InferAttacker(a_ship, a_living)) {
						WoundHull(atk, 0.004f * static_cast<float>(orbs));
						ARC::VisualFx::OverlayBurst(
							atk->GetPosition(),
							CatalogId(HullMaterial::ArcaneGel),
							0.35f);
					}
				}
			}
			if (a_living.phantomPending && a_living.hopCooldown <= 0.0f && a_ship) {
				a_living.phantomPending = false;
				if (KickAlongLook(a_ship, 42.0f, CatalogId(HullMaterial::RiftTar), true)) {
					a_living.hopCooldown = 0.85f;
				}
			}
		}

		void TickWhaleWake(RE::TESObjectREFR* ship, LivingShip& live,float dt)
		{
			if (!live.wake.charges) return;
			if (!PlayerPilots(ship) || !ship->parentCell ||
			    Transcendence::ArmorFamilyKey(live.familyLine,live.familyId)!="spaceWhale") {
				live.wakeCell=nullptr;
				live.wake.distance=0;
				return;
			}
			const auto pos=ship->GetPosition();
			const float travelled=live.wakeCell==ship->parentCell ? pos.GetDistance(live.wakeOrigin):0.f;
			live.wakeOrigin=pos;
			live.wakeCell=ship->parentCell;
			auto* av=ShieldHealthInfo();
			const bool missing=av && ShieldMaxOf(ship,av)>0 && ShieldPercentOf(ship)<.9999f;
			if (!live.wake.Swim(travelled,dt,missing)) return;
			HealShield(ship,.01f);
			RE::NiPoint3 left{},right{};
			if (CMT::Living::WhaleStroke(IdOf(ship),left,right)) {
				const auto aft=ForwardOf(ship)*-1.f;
				for (const auto& p:{left,right})
					if (p.GetSquaredDistance(pos)<120.f*120.f)
						ARC::VisualFx::Overlay(p,aft,CatalogId(HullMaterial::ArcaneGel),5,14.f,.36f);
			}
		}

		void TickShip(RE::TESObjectREFR* a_ship, LivingShip& a_living, float a_dt)
		{
			const auto& cfg = OrgansCfg();
			if (!cfg.enabled) {
				return;
			}

			const auto growth = GrowthOf(a_living);
			const float instTrip = cfg.catastropheAt * growth.instabilityCap;
			const float instCeil = instTrip + 0.25f;

			for (auto& organ : a_living.organs) {
				organ.cooldown = std::max(0.0f, organ.cooldown - a_dt);
				organ.load = std::max(0.0f, organ.load - a_dt * 0.22f * growth.vascular);
				organ.health = std::clamp(organ.health, 0.05f, 1.0f);
			}
			for (auto& plate : a_living.armor) {
				plate.load = std::max(0.0f, plate.load - a_dt * 0.18f);
				plate.hp = std::clamp(plate.hp, 0.0f, 1.0f);
			}

			if (a_living.overloadStun > 0.0f) {
				a_living.overloadStun = std::max(0.0f, a_living.overloadStun - a_dt);
			}
			if (a_living.hopCooldown > 0.0f) {
				a_living.hopCooldown = std::max(0.0f, a_living.hopCooldown - a_dt);
			}
			if (a_living.hexCooldown > 0.0f) {
				a_living.hexCooldown = std::max(0.0f, a_living.hexCooldown - a_dt);
			}
			if (a_living.bloomCooldown > 0.0f) {
				a_living.bloomCooldown = std::max(0.0f, a_living.bloomCooldown - a_dt);
			}
			if (a_living.riftVentCooldown > 0.0f) {
				a_living.riftVentCooldown = std::max(0.0f, a_living.riftVentCooldown - a_dt);
			}
			a_living.activeCompiles = std::max(0.0f, a_living.activeCompiles - a_dt * CompilerCfg().activeDecay);

			if (PlayerPilots(a_ship) && (cfg.bioMeshInput || AetherCfg().ventInput || a_living.waste.Full())) {
				WatchPilotInput();
			}
			if (cfg.bioMeshInput && PlayerPilots(a_ship)) {
				if (BoostHeld()) {
					a_living.pressureTarget = cfg.boostPressure;
				} else if (CruiseHeld()) {
					a_living.pressureTarget = cfg.cruisePressure;
				} else {
					a_living.pressureTarget = a_living.pressureCommand;
				}
			}

			if (a_living.mutationLeft > 0.0f) {
				a_living.mutationLeft = std::max(0.0f, a_living.mutationLeft - a_dt);
				if (a_living.mutationLeft <= 0.0f) {
					for (auto& organ : a_living.organs) {
						if (organ.corruption == a_living.mutationKind) {
							organ.corruption = Corruption::None;
						}
					}
					a_living.mutationKind = Corruption::None;
				}
			}

			TickResize(a_ship, a_living, a_dt);
			TickSpine(a_ship, a_living, a_dt);
			a_living.secondaryCooldown = std::max(0.0f, a_living.secondaryCooldown - a_dt);
			a_living.grazing.Tick(a_dt);
			TickWhaleWake(a_ship,a_living,a_dt);
			TickSwallow(a_ship, a_living, a_dt);
			a_living.masochismLeft = std::max(0.0f, a_living.masochismLeft - a_dt);
			a_living.outrageLeft = std::max(0.0f, a_living.outrageLeft - a_dt);
			TickEventWilds(a_ship, a_living, a_dt);

			const float meshH = a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].health;
			const float lerp = 1.0f - std::exp(-cfg.meshLerp * meshH * a_dt);
			a_living.pressure += (a_living.pressureTarget - a_living.pressure) * lerp;
			a_living.pressure = std::clamp(a_living.pressure, 0.05f, 1.0f);

			bool fireWaste = false;
			if (!AetherCfg().ventInput && a_living.waste.Full() && PlayerPilots(a_ship) && ARC::Input::Live() &&
				(ARC::Input::Held(kKeyLShift) || ARC::Input::Held(kKeyRShift))) {
				fireWaste = ARC::Input::ConsumeTap(kKeyC, 0.35f);
			}
			if (AetherCfg().ventInput && PlayerPilots(a_ship) && ARC::Input::Live()) {
				if (ARC::Input::ConsumeTap(kKeyV, 0.35f)) {
					const bool graze = (ARC::Input::Held(kKeyLShift) || ARC::Input::Held(kKeyRShift)) &&
						Transcendence::ArmorFamilyKey(a_living.familyLine, a_living.familyId) == "spaceWhale";
					if (!graze) {
						(void)VentBloomLocked(a_ship, a_living);
					} else if (SwallowCfg().enabled && !a_living.swallowId && a_living.grazing.left <= 0.0f &&
						a_living.swallowCooldown <= 0.0f && a_living.overloadStun <= 0.0f) {
						// Do not restart the token sequence when a save rebinds a ship.
						static int sequence = 0;
						sequence = (sequence % 1000000000) + 1;
						a_living.grazing.token = sequence;
						if (SWP::VmBridge::Graze(a_ship, a_living.grazing.token)) a_living.grazing.left = 15.0f;
					}
				}
				if (ARC::Input::ConsumeTap(kKeyC, 0.35f)) {
					fireWaste = ARC::Input::Held(kKeyLShift) || ARC::Input::Held(kKeyRShift);
					if (!fireWaste) (void)VentRiftLocked(a_ship, a_living);
				}
				EnsureAbilityFavs(a_living);
				const int load = MutationLoadOf(a_living);
				const int cap = MutationPool::CapacityForLevel(a_living.level);
				const float cycleDelay = load > cap ? 0.55f : 0.28f;
				const bool feed = ARC::Input::Held(kKeyLShift) || ARC::Input::Held(kKeyRShift);
				if (ARC::Input::ConsumeTap(kKeyB, cycleDelay)) {
					if (feed) {
						(void)SWP::VmBridge::Feed(a_ship, nullptr, true);
					} else if (!a_living.abilityFavs.empty()) {
						a_living.abilityIndex =
							(a_living.abilityIndex + 1u) % static_cast<std::uint32_t>(a_living.abilityFavs.size());
						REX::INFO("[Biometal] ability index {}", a_living.abilityIndex);
					}
				}
				if (ARC::Input::ConsumeTap(kKeyN, 0.35f)) {
					if (feed) (void)SWP::VmBridge::Feed(a_ship, nullptr, false);
					else ActivateAbilityLocked(a_ship, a_living);
				}
			}

			TickWaste(a_ship, a_living, a_dt, fireWaste);
			SyncAetherCapacity(a_living);
			const auto& aetherCfg = AetherCfg();
			if (aetherCfg.enabled) {
				const float fill = Aether::Fill(a_living.aether, a_living.aetherMax);
				a_living.aether = std::min(a_living.aetherMax, a_living.aether + RegenOf(a_ship, a_living) * a_dt);
				if (fill < aetherCfg.curveLowUntil) {
					a_living.instability = std::min(
						instCeil,
						a_living.instability + aetherCfg.overdriveInstability * a_dt);
				}
				if (PlayerPilots(a_ship) && a_living.overloadStun <= 0.0f) {
					const auto kind = BoostHeld() ? Aether::SpendKind::Boost :
						CruiseHeld() ? Aether::SpendKind::Cruise : Aether::SpendKind::Idle;
					(void)SpendAetherLocked(
						a_living,
						Aether::ThrustCost(kind, a_dt, a_living.instability, aetherCfg),
						instCeil);
				}
			}

			const auto& egg = EggCfg();
			if (egg.enabled && a_living.scaleLaunch) {
				const auto cap = EggCapacityOf(a_living);
				const auto& chamber = a_living.organs[static_cast<std::size_t>(OrganId::EggChamber)];
				if (a_living.eggStock < cap && chamber.health > 0.20f) {
					const float fill = Aether::Fill(a_living.aether, a_living.aetherMax);
					if (!aetherCfg.enabled || fill >= aetherCfg.repairSkipBelow) {
						a_living.eggRebuild += a_dt * chamber.health;
						if (a_living.eggRebuild >= std::max(0.35f, a_living.rebuildSeconds)) {
							a_living.eggRebuild = 0.0f;
							if (aetherCfg.enabled) {
								(void)SpendAetherLocked(a_living, egg.hatchAether, instCeil);
							}
							a_living.eggStock = std::min(cap, a_living.eggStock + 1);
							a_living.organs[static_cast<std::size_t>(OrganId::EggChamber)].load =
								std::min(1.0f, chamber.load + 0.18f);
						}
					}
				}
			}

			// Research living-lab brood (OverlayBurst constructs â€” not Havok drones).
			if (ResearchBrood::IsResearchHull(a_living.bodyKit, a_living.familyLine)) {
				auto& lab = a_living.research;
				lab.incubationReactivate = std::max(0.0f, lab.incubationReactivate - a_dt);
				lab.accelerateCd = std::max(0.0f, lab.accelerateCd - a_dt);
				lab.recallCd = std::max(0.0f, lab.recallCd - a_dt);
				lab.synthesisCd = std::max(0.0f, lab.synthesisCd - a_dt);
				if (lab.accelerateLeft > 0.0f) {
					lab.accelerateLeft = std::max(0.0f, lab.accelerateLeft - a_dt);
				}
				if (lab.incubationOn) {
					a_living.instability = std::min(instCeil, a_living.instability + 0.03f * a_dt);
				}
				ResearchBrood::TickSlots(lab, a_dt);
				const float cadence = ResearchBrood::SpawnCadence(a_living.level) *
					(lab.accelerateLeft > 0.0f ? 0.5f : 1.0f);
				lab.spawnTimer -= a_dt;
				if (lab.spawnTimer <= 0.0f) {
					lab.spawnTimer = cadence;
					if (ResearchBrood::TrySpawn(lab, a_living.level, a_living.instability, g_rng) &&
						a_ship) {
						ARC::VisualFx::OverlayBurst(
							a_ship->GetPosition(),
							CatalogId(HullMaterial::ArcaneGel),
							0.42f);
					}
				}
			}

			const float hz = PulseHzOf(a_living, cfg);
			a_living.pulsePhase += hz * a_dt;
			bool beat = false;
			if (a_living.pulsePhase >= 1.0f) {
				a_living.pulsePhase -= std::floor(a_living.pulsePhase);
				beat = true;
			}

			if (a_living.hullPercent < a_living.lastHullPercent - 0.002f) {
				const float taken = a_living.lastHullPercent - a_living.hullPercent;
				a_living.animal.Hit(taken);
				if (LivingHasWild(a_living, WildTissue::Masochism)) {
					a_living.masochismLeft = std::max(a_living.masochismLeft, 3.0f);
				}
				NoteSwallowStruggle(a_living, taken);
				if (ArmorCfg().enabled) {
					const auto hit = ResolveArmorHit(a_living, a_ship, taken);
					if (hit.absorb > 0.0f) {
						HealHull(a_ship, hit.absorb);
						a_living.hullPercent = HullPercentOf(a_ship);
					}
					a_living.hullIntegrity = a_living.hullPercent;
					const auto& plate = a_living.armor[static_cast<std::size_t>(
						std::clamp(hit.edge, 0, static_cast<int>(kArmorPlateCount) - 1))];
					float instGain = hit.spill * cfg.damageInstability * ArmorCfg().spillInstabilityMul;
					if (plate.corruption == Corruption::Fractured) {
						instGain *= MutateOf(Corruption::Fractured).instabilityMul;
					}
					if (hit.ruptured) {
						instGain += ArmorCfg().ruptureInstability;
					}
					a_living.instability = std::min(instCeil, a_living.instability + instGain);
					StressOrgansOnSpill(a_living, hit.spill);
					// Armor bearings to designer roots, with a fallback for the veil.
					constexpr int roots[]{5,4,0,1,3,2};
					CMT::Designer::RouteImpact(a_ship->GetFormID(),a_living.graftHealth,hit.spill,hit.edge>=0 && hit.edge<6 ? roots[hit.edge] : -1,false);
					if (a_ship && (hit.absorb > 0.0f || hit.ruptured)) {
						ARC::VisualFx::OverlayBurst(
							PlateOffset(a_ship, hit.edge),
							CatalogId(plate.material),
							hit.ruptured ? 0.85f : 0.40f + hit.absorb * 2.0f);
					}
					const auto drift = DriftOf(a_living);
					if (a_ship && hit.spill > 0.004f && drift.venomOnSpill > 0.0f &&
						g_unit(g_rng) < drift.venomOnSpill) {
						ARC::VisualFx::OverlayBurst(
							a_ship->GetPosition(),
							CatalogId(HullMaterial::PlasmaThread),
							0.55f + hit.spill);
						a_living.organs[static_cast<std::size_t>(OrganId::Glands)].load =
							std::min(1.0f, a_living.organs[static_cast<std::size_t>(OrganId::Glands)].load + 0.12f);
					}
				} else {
					CMT::Designer::RouteImpact(a_ship->GetFormID(),a_living.graftHealth,taken,-1,false);
					a_living.instability =
						std::min(instCeil, a_living.instability + taken * cfg.damageInstability);
				}
				GrantXpLocked(a_ship, a_living, taken * GrowthCfg().xpDamage);
				if (LivingHasWild(a_living, WildTissue::Absorption) && taken > 0.0f) {
					HealHull(a_ship, taken * 0.10f);
					a_living.hullPercent = HullPercentOf(a_ship);
					a_living.hullIntegrity = a_living.hullPercent;
				}
				if (taken > 0.04f) {
					PolarTryInvert(a_ship, a_living);
					QuantumTryHop(a_ship, a_living);
				}
				if (aetherCfg.enabled) {
					a_living.aether = std::min(
						a_living.aetherMax,
						a_living.aether + Aether::Absorb(taken, a_living.aetherMax, aetherCfg));
				}
			}
			a_living.lastHullPercent = a_living.hullPercent;
			a_living.hullIntegrity = a_living.hullPercent;

			TickShieldField(a_ship, a_living, a_dt, instCeil);

			const float thrustHeat = std::max(0.0f, a_living.pressure - 0.50f) * cfg.thrustInstability * a_dt;
			a_living.instability = std::min(instCeil, a_living.instability + thrustHeat);
			{
				const int load = MutationLoadOf(a_living);
				const int cap = MutationPool::CapacityForLevel(a_living.level);
				a_living.instability = std::min(
					instCeil,
					a_living.instability + MutationPool::OverloadInstabilityPerSec(load, cap) * a_dt);
			}
			if ((a_living.fireMods & NovaDriftOption::Fire::Salvo) != 0) {
				a_living.salvoStock = std::min(10.0f, a_living.salvoStock + a_dt * 0.50f);
			}

			if (beat) {
				const auto& glands = a_living.organs[static_cast<std::size_t>(OrganId::Glands)];
				const auto  gProf = ProfileOf(glands.material);
				const float fill = Aether::Fill(a_living.aether, a_living.aetherMax);
				const bool dry = aetherCfg.enabled && fill < aetherCfg.repairSkipBelow;
				if (!dry) {
					if (aetherCfg.enabled) {
						(void)SpendAetherLocked(
							a_living,
							Aether::ThrustCost(Aether::SpendKind::Repair, 1.0f, 0.0f, aetherCfg),
							instCeil);
					}
					const float regen = cfg.regenPerPulse * glands.health * gProf.regen * growth.gland *
						(LivingHasWild(a_living, WildTissue::Hypermetabolism) ? 1.50f : 1.0f) *
						(LivingHasWild(a_living, WildTissue::Regeneration) ? 2.00f : 1.0f);
					HealHull(a_ship, regen);
					RegenArmorPlates(a_living, glands.health, gProf.regen, growth.gland);
					for (auto& organ : a_living.organs) {
						organ.health = std::min(1.0f, organ.health + cfg.organRegenPerPulse * glands.health * gProf.regen * growth.gland);
					}
					a_living.instability = std::max(
						0.0f,
						a_living.instability - cfg.instabilityRepairPerPulse * glands.health * gProf.regen * growth.gland);
				}

				const auto& vascular = a_living.organs[static_cast<std::size_t>(OrganId::Vascular)];
				if (vascular.load >= cfg.vascularOverload) {
					a_living.instability = std::min(instCeil, a_living.instability + 0.18f);
					a_living.organs[static_cast<std::size_t>(OrganId::Heart)].load = 1.0f;
				}

				ApplyMutation(a_living, cfg);
				if (a_living.instability >= instTrip) {
					Overload(a_ship, a_living, cfg);
				} else if (vascular.load > 0.20f || a_living.instability > 0.35f) {
					PulseVfx(a_ship, a_living, false);
					if (a_living.instability > 0.25f || vascular.load > 0.35f) {
						ARC::Audio::Play("biometal_pulse", a_ship->GetPosition(), false);
					}
				}
				if (vascular.load > 0.35f || a_living.instability > 0.25f) {
					GrantXpLocked(a_ship, a_living, GrowthCfg().xpPulseLoad * std::max(vascular.load, a_living.instability));
				}

				const auto mut = StackedMutate(a_living);
				const bool boosting = cfg.bioMeshInput && PlayerPilots(a_ship) && BoostHeld();
				if (cfg.havokThrust && a_living.overloadStun <= 0.0f &&
					(boosting || mut.voidPhase) && a_living.hopCooldown <= 0.0f) {
					const float thrust = ThrustOf(a_living, cfg);
					float kick = cfg.thrustKick * thrust;
					bool hop = false;
					if (mut.voidPhase && g_unit(g_rng) < mut.hopChance) {
						kick = std::max(kick, mut.hopMeters);
						hop = true;
						a_living.hopCooldown = 1.6f;
					} else if (boosting) {
						a_living.hopCooldown = 0.35f;
					}
					const auto kind = hop
						? (mut.voidPhase ? Aether::SpendKind::RiftDive : Aether::SpendKind::Hop)
						: Aether::SpendKind::Kick;
					const float kickCost = Aether::ThrustCost(kind, 1.0f, a_living.instability, aetherCfg);
					if (aetherCfg.enabled && a_living.aether < kickCost * 0.50f) {
						a_living.hopCooldown = std::max(a_living.hopCooldown, 0.20f);
					} else {
						(void)SpendAetherLocked(a_living, kickCost, instCeil);
						const auto& mantle = a_living.organs[static_cast<std::size_t>(OrganId::Mantle)];
						std::uint32_t mat = CatalogId(hop ? HullMaterial::RiftTar : mantle.material);
						kick *= DriftOf(a_living).ramMul * EffectiveScaleOf(a_living);
						if (LivingHasWild(a_living, WildTissue::Momentum)) {
							kick *= 1.20f;
						}
						if (KickAlongLook(a_ship, kick, mat, hop)) {
							a_living.organs[static_cast<std::size_t>(OrganId::Heart)].load =
								std::min(1.0f, a_living.organs[static_cast<std::size_t>(OrganId::Heart)].load + 0.20f);
							a_living.organs[static_cast<std::size_t>(OrganId::Lungs)].load =
								std::min(1.0f, a_living.organs[static_cast<std::size_t>(OrganId::Lungs)].load + 0.15f);
							if (!hop && LivingHasWild(a_living, WildTissue::PhantomStrike)) {
								a_living.phantomPending = true;
							}
						}
					}
				} else if (
					a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].material == HullMaterial::PlasmaThread &&
					a_living.pressure > 0.40f) {
					ARC::VisualFx::OverlayBurst(
						a_ship->GetPosition(),
						CatalogId(HullMaterial::PlasmaThread),
						0.28f + a_living.pressure * 0.25f);
				}
			}

			a_living.instability = std::max(0.0f, a_living.instability - cfg.instabilityDecay * a_dt);
		}

		[[nodiscard]] fs::path SavePath()
		{
			fs::path local;
			if (char* buf = nullptr; _dupenv_s(&buf, nullptr, "LOCALAPPDATA") == 0 && buf) {
				local = fs::path(buf);
				std::free(buf);
			}
			if (!local.empty()) {
				return local / "MadScience" / "Saves" / "biometal.json";
			}
			return fs::temp_directory_path() / "MadScience" / "biometal.json";
		}

		nlohmann::json ToJson(const LivingShip& a_ship)
		{
			nlohmann::json organs = nlohmann::json::array();
			for (std::size_t i = 0; i < kOrganCount; ++i) {
				const auto& o = a_ship.organs[i];
				organs.push_back({
					{ "id", i },
					{ "material", HullMaterialName(o.material) },
					{ "corruption", CorruptionName(o.corruption) },
					{ "health", o.health },
				});
			}
			nlohmann::json armor = nlohmann::json::array();
			for (std::size_t i = 0; i < kArmorPlateCount; ++i) {
				const auto& p = a_ship.armor[i];
				armor.push_back({
					{ "id", i },
					{ "material", HullMaterialName(p.material) },
					{ "corruption", CorruptionName(p.corruption) },
					{ "hp", p.hp },
					{ "hpMax", p.hpMax },
				});
			}
			return {
				{ "instability", a_ship.instability },
				{ "pressure", a_ship.pressure },
				{ "pressureCommand", a_ship.pressureCommand },
				{ "level", a_ship.level },
				{ "rank", a_ship.rank },
				{ "xp", a_ship.xp },
				{ "trust", a_ship.trust },
				{ "hunger", a_ship.animal.hunger },
				{ "stamina", a_ship.animal.stamina },
				{ "wakeCharges", a_ship.wake.charges },
				{ "wastePercent", a_ship.waste.percent },
				{ "wasteSeconds", a_ship.waste.remaining },
				{ "wasteNeedsAim", a_ship.waste.Interrupted(a_ship.wasteTarget != 0 || a_ship.wasteLost) },
				{ "xpTotal", a_ship.xpTotal },
				{ "aether", a_ship.aether },
				{ "aetherMax", a_ship.aetherMax },
				{ "hexIndex", a_ship.hexIndex },
				{ "familyLine", a_ship.familyLine },
				{ "familyId", a_ship.familyId },
				{ "eggStock", a_ship.eggStock },
				{ "lastMutationId", a_ship.lastMutationId },
				{ "lastEditKind", MutagenEditKindName(a_ship.lastEditKind) },
				{ "mutationLeft", a_ship.mutationLeft },
				{ "hullScale", a_ship.hullScale },
				{ "tempScaleMul", a_ship.tempScaleMul },
				{ "tempScaleLeft", a_ship.tempScaleLeft },
				{ "baseVisualScale", a_ship.baseVisualScale },
				{ "adaptiveSize", a_ship.adaptiveSize },
				{ "wildTissue", a_ship.wildTissue },
				{ "obsessionAxis", a_ship.obsessionAxis },
				{ "chamberId", a_ship.chamberId },
				{ "fireMods", a_ship.fireMods },
				{ "shieldId", a_ship.shieldId },
			{ "secondary", a_ship.secondary },
			{ "secondaryCooldown", a_ship.secondaryCooldown },
				{ "salvoStock", a_ship.salvoStock },
				{ "bodyKit", MutationPool::BodyKitName(a_ship.bodyKit) },
				{ "dyingStarOn", a_ship.dyingStarOn },
				{ "maelstromOn", a_ship.maelstromOn },
				{ "abilityIndex", a_ship.abilityIndex },
				{ "abilityFavs", a_ship.abilityFavs },
				{ "mutations", a_ship.mutations },
				{ "poolOffer", a_ship.poolOffer },
				{ "poolPicked", a_ship.poolPicked },
				{ "researchPersistent", a_ship.research.persistent },
				{ "researchInvested", a_ship.research.invested },
				{ "incubationOn", a_ship.research.incubationOn },
				{ "lastSpawnTraits", a_ship.research.lastSpawnTraits },
				{ "killsTowardRare", a_ship.research.killsTowardRare },
				{ "spineIds", a_ship.spineIds },
				{ "organs", std::move(organs) },
				{ "grafts", a_ship.graftHealth.save() },
				{ "armor", std::move(armor) },
			};
		}

		void FromJson(LivingShip& a_ship, const nlohmann::json& a_json)
		{
			a_ship.graftHealth.load(a_json.contains("grafts") ? a_json.at("grafts") : nlohmann::json{});
			a_ship.instability = a_json.value("instability", a_ship.instability);
			a_ship.pressure = a_json.value("pressure", a_ship.pressure);
			a_ship.pressureTarget = a_ship.pressure;
			a_ship.pressureCommand = a_json.value("pressureCommand", a_ship.pressure);
			a_ship.level = std::max(1, a_json.value("level", a_ship.level));
			a_ship.xp = std::max(0.0f, a_json.value("xp", a_ship.xp));
			a_ship.trust = std::clamp(a_json.value("trust", .35f), 0.f, 1.f);
			a_ship.animal.hunger = std::clamp(a_json.value("hunger", .2f), 0.f, 1.f);
			a_ship.animal.stamina = std::clamp(a_json.value("stamina", 1.f), 0.f, 1.f);
			a_ship.wake.Restore(a_json.value("wakeCharges",0));
			a_ship.wakeCell=nullptr;
			a_ship.waste.Restore(a_json.value("wastePercent", 0), a_json.value("wasteSeconds", 10.0f),
				a_json.value("wasteNeedsAim", false));
			a_ship.wasteReady = false;
			a_ship.wasteTarget = 0;
			a_ship.wasteLost = false;
			a_ship.wasteHostiles.clear();
			a_ship.xpTotal = std::max(0.0f, a_json.value("xpTotal", a_ship.xpTotal));
			a_ship.rank = Biometal::RankFromLevel(a_ship.level, GrowthCfg().rankAtLevels);
			if (a_json.contains("rank")) {
				a_ship.rank = std::clamp(a_json.value("rank", a_ship.rank), 1, 5);
			}
			SyncAetherCapacity(a_ship);
			a_ship.aether = std::clamp(a_json.value("aether", a_ship.aetherMax), 0.0f, a_ship.aetherMax);
			a_ship.hexIndex = std::min(24u, a_json.value("hexIndex", a_ship.hexIndex));
			a_ship.familyLine = a_json.value("familyLine", a_ship.familyLine);
			a_ship.familyId = a_json.value("familyId", a_ship.familyId);
			a_ship.eggStock = std::max(0, a_json.value("eggStock", a_ship.eggStock));
			a_ship.lastMutationId = a_json.value("lastMutationId", a_ship.lastMutationId);
			a_ship.lastEditKind = ParseMutagenEditKind(a_json.value("lastEditKind", "none"));
			a_ship.mutationLeft = std::max(0.0f, a_json.value("mutationLeft", a_ship.mutationLeft));
			a_ship.hullScale = std::clamp(a_json.value("hullScale", a_ship.hullScale), 0.40f, 4.0f);
			a_ship.tempScaleMul = std::clamp(a_json.value("tempScaleMul", a_ship.tempScaleMul), 0.50f, 2.50f);
			a_ship.tempScaleLeft = std::max(0.0f, a_json.value("tempScaleLeft", a_ship.tempScaleLeft));
			a_ship.baseVisualScale = std::max(0.0f, a_json.value("baseVisualScale", a_ship.baseVisualScale));
			a_ship.adaptiveSize = a_json.value("adaptiveSize", a_ship.adaptiveSize);
			a_ship.wildTissue = a_json.value("wildTissue", a_ship.wildTissue);
			a_ship.obsessionAxis = std::clamp(a_json.value("obsessionAxis", a_ship.obsessionAxis), 0, 3);
			a_ship.chamberId = a_json.value("chamberId", a_ship.chamberId);
			a_ship.fireMods = a_json.value("fireMods", a_ship.fireMods);
			a_ship.shieldId = a_json.value("shieldId", a_ship.shieldId);
		a_ship.secondary = a_json.value("secondary", std::string{});
		a_ship.secondaryCooldown = std::max(0.0f, a_json.value("secondaryCooldown", 0.0f));
		a_ship.deployingSecondary = false;
			a_ship.salvoStock = a_json.value("salvoStock", a_ship.salvoStock);
			a_ship.bodyKit = MutationPool::ParseBodyKit(a_json.value("bodyKit", "none"));
			a_ship.research.persistent = a_json.value("researchPersistent", a_ship.research.persistent);
			a_ship.research.invested = a_json.value("researchInvested", a_ship.research.invested);
			a_ship.research.incubationOn = a_json.value("incubationOn", a_ship.research.incubationOn);
			a_ship.research.lastSpawnTraits = a_json.value("lastSpawnTraits", a_ship.research.lastSpawnTraits);
			a_ship.research.killsTowardRare = a_json.value("killsTowardRare", a_ship.research.killsTowardRare);
			a_ship.dyingStarOn = a_json.value("dyingStarOn", a_ship.dyingStarOn);
			a_ship.maelstromOn = a_json.value("maelstromOn", a_ship.maelstromOn);
			a_ship.abilityIndex = a_json.value("abilityIndex", a_ship.abilityIndex);
			if (a_json.contains("abilityFavs") && a_json["abilityFavs"].is_array()) {
				a_ship.abilityFavs.clear();
				for (const auto& v : a_json["abilityFavs"]) {
					a_ship.abilityFavs.push_back(v.get<std::uint8_t>());
				}
			}
			a_ship.poolPicked = a_json.value("poolPicked", a_ship.poolPicked);
			if (a_json.contains("mutations") && a_json["mutations"].is_array()) {
				a_ship.mutations.clear();
				for (const auto& v : a_json["mutations"]) {
					a_ship.mutations.push_back(v.get<int>());
				}
			}
			if (a_json.contains("poolOffer") && a_json["poolOffer"].is_array()) {
				a_ship.poolOffer.clear();
				for (const auto& v : a_json["poolOffer"]) {
					a_ship.poolOffer.push_back(v.get<int>());
				}
			}
			if (a_json.contains("spineIds") && a_json["spineIds"].is_array()) {
				a_ship.spineIds.clear();
				for (const auto& v : a_json["spineIds"]) {
					a_ship.spineIds.push_back(v.get<std::uint32_t>());
				}
			}
			if (a_json.contains("organs") && a_json["organs"].is_array()) {
				for (const auto& row : a_json["organs"]) {
					const auto idx = row.value("id", 99u);
					if (idx >= kOrganCount) {
						continue;
					}
					auto& o = a_ship.organs[idx];
					o.material = ParseHullMaterial(row.value("material", "gel"));
					o.corruption = ParseCorruption(row.value("corruption", "None"));
					o.health = std::clamp(row.value("health", 1.0f), 0.05f, 1.0f);
				}
			}
			if (a_json.contains("armor") && a_json["armor"].is_array()) {
				for (const auto& row : a_json["armor"]) {
					const auto idx = row.value("id", 99u);
					if (idx >= kArmorPlateCount) {
						continue;
					}
					auto& p = a_ship.armor[idx];
					p.material = ParseHullMaterial(row.value("material", "liquidiron"));
					p.corruption = ParseCorruption(row.value("corruption", "None"));
					p.hpMax = std::clamp(row.value("hpMax", PlateHpMaxOf(p.material, a_ship.rank)), 0.20f, 2.50f);
					p.hp = std::clamp(row.value("hp", 1.0f), 0.0f, 1.0f);
					p.load = 0.0f;
				}
			} else {
				SeedArmor(a_ship);
			}
		}

		bool ApplyMutagenLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living, int a_mutagenId)
		{
			auto* living = &a_living;
			using namespace MutagenId;
			switch (a_mutagenId) {
			case MeshIron:
				living->organs[static_cast<std::size_t>(OrganId::Mesh)].material = HullMaterial::LiquidIron;
				RefreshPlateMaterials(*living, HullMaterial::LiquidIron);
				BeginMutationOnset(a_ship, *living, MutagenEditKind::Material, a_mutagenId, HullMaterial::LiquidIron);
				return true;
			case MeshGel:
				living->organs[static_cast<std::size_t>(OrganId::Mesh)].material = HullMaterial::ArcaneGel;
				RefreshPlateMaterials(*living, HullMaterial::ArcaneGel);
				BeginMutationOnset(a_ship, *living, MutagenEditKind::Material, a_mutagenId, HullMaterial::ArcaneGel);
				return true;
			case MeshCryo:
				living->organs[static_cast<std::size_t>(OrganId::Mesh)].material = HullMaterial::CryoSlush;
				RefreshPlateMaterials(*living, HullMaterial::CryoSlush);
				BeginMutationOnset(a_ship, *living, MutagenEditKind::Material, a_mutagenId, HullMaterial::CryoSlush);
				return true;
			case MeshRift:
				living->organs[static_cast<std::size_t>(OrganId::Mesh)].material = HullMaterial::RiftTar;
				RefreshPlateMaterials(*living, HullMaterial::RiftTar);
				BeginMutationOnset(a_ship, *living, MutagenEditKind::Material, a_mutagenId, HullMaterial::RiftTar);
				return true;
			case MeshPlasma:
				living->organs[static_cast<std::size_t>(OrganId::Mesh)].material = HullMaterial::PlasmaThread;
				RefreshPlateMaterials(*living, HullMaterial::PlasmaThread);
				BeginMutationOnset(a_ship, *living, MutagenEditKind::Material, a_mutagenId, HullMaterial::PlasmaThread);
				return true;
			case MantleFractured:
				living->organs[static_cast<std::size_t>(OrganId::Mantle)].corruption = Corruption::Fractured;
				BeginMutationOnset(
					a_ship,
					*living,
					MutagenEditKind::Corruption,
					a_mutagenId,
					living->organs[static_cast<std::size_t>(OrganId::Mantle)].material,
					Corruption::Fractured);
				return true;
			case MeshParasitic:
				living->organs[static_cast<std::size_t>(OrganId::Mesh)].corruption = Corruption::Parasitic;
				BeginMutationOnset(
					a_ship,
					*living,
					MutagenEditKind::Corruption,
					a_mutagenId,
					living->organs[static_cast<std::size_t>(OrganId::Mesh)].material,
					Corruption::Parasitic);
				return true;
			case MantleChaotic:
				living->organs[static_cast<std::size_t>(OrganId::Mantle)].corruption = Corruption::Chaotic;
				BeginMutationOnset(
					a_ship,
					*living,
					MutagenEditKind::Corruption,
					a_mutagenId,
					living->organs[static_cast<std::size_t>(OrganId::Mantle)].material,
					Corruption::Chaotic);
				return true;
			case LungsVoidTouched:
				living->organs[static_cast<std::size_t>(OrganId::Lungs)].corruption = Corruption::VoidTouched;
				BeginMutationOnset(
					a_ship,
					*living,
					MutagenEditKind::Corruption,
					a_mutagenId,
					living->organs[static_cast<std::size_t>(OrganId::Lungs)].material,
					Corruption::VoidTouched);
				return true;
			case LineageVoidShark:
				living->familyLine = "voidShark";
				living->familyId.clear();
				SyncHullLocked(a_ship, *living, true);
				living->lastMutationId = a_mutagenId;
				living->lastEditKind = MutagenEditKind::Lineage;
				return !living->familyId.empty();
			case LineageSpaceShark:
				living->familyLine = "spaceShark";
				living->familyId.clear();
				SyncHullLocked(a_ship, *living, true);
				living->lastMutationId = a_mutagenId;
				living->lastEditKind = MutagenEditKind::Lineage;
				return !living->familyId.empty();
			case StructuralReseed:
				SeedArmor(*living);
				BeginMutationOnset(
					a_ship,
					*living,
					MutagenEditKind::Structural,
					a_mutagenId,
					living->organs[static_cast<std::size_t>(OrganId::Mesh)].material);
				return true;
			case ScaleStreamlined:
				CommitHullScale(a_ship, *living, 0.85f, a_mutagenId, false);
				return true;
			case ScaleLeviathan:
				CommitHullScale(a_ship, *living, 1.30f, a_mutagenId, false);
				return true;
			case ScaleAgileHunter:
				CommitHullScale(a_ship, *living, 0.75f, a_mutagenId, false);
				return true;
			case ScaleTitan:
				CommitHullScale(a_ship, *living, 1.50f, a_mutagenId, false);
				return true;
			case ScaleAdaptive:
				CommitHullScale(a_ship, *living, AdaptiveScaleOf(living->level), a_mutagenId, true);
				return true;
			case ScaleGrowthSurge:
				PulseTempScale(a_ship, *living, ResizeCfg().growthSurgeMul, ResizeCfg().growthSurgeSeconds);
				BeginMutationOnset(
					a_ship,
					*living,
					MutagenEditKind::Scale,
					a_mutagenId,
					living->organs[static_cast<std::size_t>(OrganId::Mesh)].material);
				return true;
			case ScaleReset:
				living->tempScaleMul = 1.0f;
				living->tempScaleLeft = 0.0f;
				CommitHullScale(a_ship, *living, 1.0f, a_mutagenId, false);
				return true;
			case WildBravado:
			case WildDefiance:
			case WildEnergized:
			case WildHypermetabolism:
			case WildMasochism:
			case WildOutrage:
			case WildDeathBlossom:
			case WildDoubleTap:
			case WildHalo:
			case WildSiphon:
			case WildAtaraxia:
			case TierAgility:
			case TierEngineering:
			case TierAdaptiveArmor:
			case TierAbsorption:
			case TierAdrenal:
			case TierAegis:
			case TierRegeneration:
			case TierMomentum:
			case TierBerserker:
			case WildChaoticAmbition:
			case WildExplosiveGrowth:
			case WildRampage:
			case WildPhantomStrike:
			case WildScorchingWake:
			case WildQuantumDecoherence:
			case WildPolarInversion:
			case WildGrandeur:
			case WildSlipstream:
			case WildHeavyCaliber:
			case WildFarSight:
			case WildTwinStrike:
			case WildRevelation:
			case WildObsession:
			case WildDiscord:
			case WildSolarHeart:
			case WildEvolutionaryNiche:
			case WildGalvanicOutburst:
			case WildAllySpecialist:
			case WildDroneSpecialist:
			case WildMineSpecialist:
			case WildTurretSpecialist:
			case WildRicochet:
			case WildClear:
				return ToggleWildTissue(a_ship, *living, a_mutagenId);
			case LivingHaloGland:
			case LivingBastionGland:
			case LivingCapacityGland:
			case LivingAbsorbGland:
			case LivingRechargeGland:
			case LivingCharged:
			case LivingSplinter:
			case LivingPayload:
			case LivingRupture:
			case LivingBlink:
			case LivingPropulsive:
			case LivingStreamline:
			case LivingNanotech:
			case LivingSpontaneous:
			case AbilityDyingStar:
			case AbilityMaelstrom:
			case BodyKitStandard:
			case BodyKitAssault:
			case BodyKitArchitect:
			case BodyKitEngineer:
			case BodyKitResearch:
			case BodyKitCourser:
			case BodyKitStealth:
			case BodyKitViper:
			case BodyKitFirefly:
			case BodyKitHullbreaker:
			case BodyKitSpectre:
			case BodyKitSentinel:
			case BodyKitCarrier:
			case BodyKitBattery:
			case BodyKitLeviathan:
			case ResearchBroodHp:
			case ResearchBroodDmg:
			case ResearchExtraSlot:
			case ResearchPromoteTrait:
			case AbilityIncubationField:
			case AbilityAccelerateStudy:
			case AbilityDroneRecall:
			case AbilityMutagenSynthesis:
				return ApplyLivingKitLocked(a_ship, *living, a_mutagenId);
			default:
				return ApplyLivingKitLocked(a_ship, *living, a_mutagenId);
			}
		}

		void OfferGrowthPoolLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			const auto key = Transcendence::ArmorFamilyKey(a_living.familyLine, a_living.familyId);
			const auto drift = Transcendence::DriftTraitsOf(key);
			const auto mesh = a_living.organs[static_cast<std::size_t>(OrganId::Mesh)].material;
			const auto corr = a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].corruption;
			a_living.poolOffer = MutationPool::RollCandidates(
				a_living.level,
				drift.ndKit,
				mesh,
				corr,
				a_living.bodyKit,
				a_living.mutations,
				g_rng);
			auto weighted = a_living.poolOffer;
			if (a_living.research.accelerateLeft > 0.0f &&
				ResearchBrood::IsResearchHull(a_living.bodyKit, a_living.familyLine)) {
				for (const int id : a_living.poolOffer) {
					if (ResearchBrood::IsLabMutagen(id)) {
						weighted.push_back(id);
					}
				}
			}
			a_living.poolPicked = MutationPool::PickWeighted(
				weighted,
				drift.ndKit,
				mesh,
				corr,
				a_living.bodyKit,
				g_rng);
			if (a_living.poolPicked < 0) {
				return;
			}
			if (ApplyMutagenLocked(a_ship, a_living, a_living.poolPicked)) {
				REX::INFO(
					"[Biometal] pool pick {} from {} candidates at lv {}",
					a_living.poolPicked,
					a_living.poolOffer.size(),
					a_living.level);
			}
		}

		void OfferWildDiscoveryLocked(RE::TESObjectREFR* a_ship, LivingShip& a_living)
		{
			static constexpr int kWildCatalog[] = {
				MutagenId::WildBravado,
				MutagenId::WildDefiance,
				MutagenId::WildEnergized,
				MutagenId::WildHypermetabolism,
				MutagenId::WildHalo,
				MutagenId::WildSiphon,
				MutagenId::WildChaoticAmbition,
				MutagenId::WildExplosiveGrowth,
				MutagenId::WildRampage,
				MutagenId::WildPhantomStrike,
				MutagenId::WildScorchingWake,
				MutagenId::WildSlipstream,
			};
			std::vector<int> pool;
			pool.reserve(std::size(kWildCatalog));
			for (const int id : kWildCatalog) {
				if (std::find(a_living.mutations.begin(), a_living.mutations.end(), id) ==
					a_living.mutations.end()) {
					pool.push_back(id);
				}
			}
			if (pool.empty()) {
				OfferGrowthPoolLocked(a_ship, a_living);
				return;
			}
			const int pick = pool[static_cast<std::size_t>(g_rng() % static_cast<unsigned>(pool.size()))];
			a_living.poolOffer = { pick };
			a_living.poolPicked = pick;
			if (ApplyMutagenLocked(a_ship, a_living, pick)) {
				REX::INFO("[Biometal] Research rare discovery {}", pick);
			} else {
				OfferGrowthPoolLocked(a_ship, a_living);
			}
		}
	}

	void Install()
	{
		if (g_tickInstalled) {
			return;
		}
		g_tickInstalled = true;
		WatchPilotInput();

		SFCF::RefrSidecar::RegisterInvalidate([]() {
			std::scoped_lock lock(g_mutex);
			for (auto& [id, ship] : g_ships) {
				(void)id;
				ship.ref.Reset();
			}
		});
		SFCF::RefrSidecar::RegisterRebind([]() {
			std::scoped_lock lock(g_mutex);
			for (auto& [id, ship] : g_ships) {
				ship.ref.Bind(id);
			}
		});

		if (!SFCF::MainThread::Available()) {
			REX::WARN("[Biometal] no SFSE task interface; organ tick will not run.");
			return;
		}

		SFCF::MainThread::PostPermanent([]() {
			using clock = std::chrono::steady_clock;
			static auto last = clock::now();
			const auto  now = clock::now();
			const float elapsed = std::chrono::duration<float>(now - last).count();
			last = now;
			if (elapsed <= 0.0f || elapsed > 0.25f) {
				return;
			}
			Update(std::clamp(elapsed, 1.0f / 240.0f, 1.0f / 20.0f));
		}, "TASK ShipWeaponPowers organs");
		REX::INFO("[Biometal] organ runtime tick installed.");
	}

	namespace
	{
		float panelTimer{};
		std::uint32_t panelOwner{};

		void ClosePanel()
		{
			if (panelOwner && SWP::VmBridge::PilotHud(nullptr, "")) panelOwner = 0;
			panelTimer = 0;
		}

		void DisplayAnimal(RE::TESObjectREFR* ship, LivingShip& live)
		{
			auto* target = SWP::VmBridge::PilotFocus(ship);
			const auto focus = live.swallowId ? live.swallowId : (target ? IdOf(target) : 0u);
			const float pulse = PulseHzOf(live, OrgansCfg());
			const auto layout = ArmorLayoutOf(live);
			const auto health = [&](ArmorEdge side) {
				const auto i = static_cast<std::size_t>(side);
				return layout.live[i] ? std::clamp(live.armor[i].hp, 0.f, 1.f) : 1.f;
			};
			const auto body = CMT::Living::Stimulate(IdOf(ship), focus, live.animal.stamina,
				live.animal.flinch, pulse, health(ArmorEdge::Port), health(ArmorEdge::Starboard), live.grazing.feeding);
			const auto pct = [](float f) { return static_cast<int>(std::round(100.f * std::clamp(f,0.f,1.f))); };
			nlohmann::json plates = nlohmann::json::array();
			for (std::size_t i=0; i<live.armor.size(); ++i) {
				if (layout.live[i]) plates.push_back({std::string(ArmorEdgeName(static_cast<ArmorEdge>(i))), pct(live.armor[i].hp)});
			}
			// Retained OSF state must refresh even when all rounded gauges are steady.
			static unsigned sample{};
			const auto progression = Biometal::ProgressionOf(GrowthCfg());
			const nlohmann::json payload = {
				{"sample", ++sample},
				{"xp",live.xp}, {"xpGoal",live.level >= progression.cap ? 0.f : Biometal::XpToNext(live.level,GrowthCfg())},
				{"levelCap",progression.cap}, {"unity",progression.cycles},
				{"family", live.familyId.empty() ? live.familyLine : live.familyId}, {"level", live.level},
				{"mood",live.animal.Mood(live.hullPercent,live.instability,live.swallowId!=0 || live.grazing.feeding>0,focus!=0)},
				{"hunger",pct(live.animal.hunger)}, {"stamina",pct(live.animal.stamina)},
                {"essence",pct(SFCF::DynamicAV::Get(ship,SFCF::DynamicAV::Find(Animal::essenceName))/Animal::essenceMax)},
                {"weaponPower",pct(SFCF::DynamicAV::Get(ship,SFCF::DynamicAV::Find("Arc_DAV_ShipPower"))/Battery::capacity)},
				{"bpm",static_cast<int>(std::round(pulse*60.f))}, {"plates",plates},
				{"tailSections",body.tailSections}, {"tailMetres",body.tailMetres}, {"tailContact",body.tailContact},
				{"joints",body.joints}, {"kitten",body.kitten}, {"tracking",body.tracking},
				{"bank",static_cast<int>(body.bank*100.f)}, {"speed",pct(body.speed)},
				{"wake",live.wake.charges}, {"hit",live.animal.flinch>0.1f}, {"waste",live.waste.percent},
				{"held",live.waste.needsAim || live.waste.warned}, {"seconds",static_cast<int>(std::ceil(live.waste.remaining))}
			};
			if (SWP::VmBridge::PilotHud(ship,payload.dump().c_str())) panelOwner=IdOf(ship);
		}
	}

	namespace {
		std::mutex eggGate;
		// Bind only after the owning growth controller presents its saved identity.
		// Form IDs alone can be reused by different saves and universes.
		struct EggOwner { fs::path folder; int cycle; std::string token; };
		std::unordered_map<std::uint32_t,EggOwner> eggOwners;
		std::unordered_map<std::uint32_t,Storage::Lockers> eggLockers;
		std::string reserved;
		std::chrono::steady_clock::time_point lease;
		int unityCount(){
			auto* player=RE::PlayerCharacter::GetSingleton();
			auto* av=RE::TESForm::LookupByID<RE::ActorValueInfo>(0x00219529);
			return player && av ? Egg::cycle(player->GetActorValue(*av)) : -1;
		}
	}

	void InstallEggHulls(){
		static std::once_flag once;
		std::call_once(once,Hull::install);
	}
	RE::TESForm* OriginalHull(RE::TESForm* form){
		if(form && form->IsCreated()){
			auto payload=SFCF::DynamicForms::Data(form);
			if(payload.is_object() && payload.contains("layout") && payload.contains("eggPreset"))
				return Hull::preset(payload.value("eggPreset",0));
		}
		return form;
	}
	RE::TESForm* HatchBase(std::string_view token){
		std::scoped_lock guard(eggGate);
		try{
			if(token.empty() || reserved!=token || std::chrono::steady_clock::now()>=lease) return nullptr;
			const auto folder=ARC::Templates::CharacterFolder();
			if(folder.empty()) return nullptr;
			const auto book=Egg::read(folder/"living_eggs.json");
			const auto now=unityCount();
			const auto i=Egg::select(book,now);
			if(i>=0 && book[i].at("token").get<std::string>()==token && Egg::ready(book[i],now))
				return Hull::prepare(book[i],now);
		}catch(const std::exception& e){REX::WARN("[UnityEgg] hull: {}",e.what());}
		return nullptr;
	}

	void RegisterLockers(RE::TESObjectREFR* ship,const std::vector<RE::TESObjectREFR*>& refs){
		if(!ship) return;
		std::scoped_lock guard(eggGate);
		eggLockers[IdOf(ship)]=Storage::locate(refs);
	}

	std::vector<int> StorageStep(RE::TESObjectREFR* ship,std::string_view token,
		RE::TESObjectREFR* destination,bool empty,bool fallback){
		std::scoped_lock guard(eggGate);
		try{
			if(!ship || !destination || token.empty() ||
				(token==reserved && std::chrono::steady_clock::now()<lease)) return {};
			const auto folder=ARC::Templates::CharacterFolder();
			const int now=unityCount();
			const auto id=IdOf(ship);
			auto owner=eggOwners.find(id);
			if(folder.empty() || now<0 || owner==eggOwners.end() || owner->second.folder!=folder ||
				owner->second.cycle!=now || owner->second.token!=token) return {};
			std::string key="hold";
			if(destination!=ship){
				key=Storage::locker(destination);
				const auto& lockers=eggLockers[id];
				if(key.empty() || !lockers.contains(key) || lockers.at(key)!=IdOf(destination)) return {};
			}
			const auto file=folder/"living_eggs.json";
			auto book=Egg::read(file);
			if(!Egg::roster(book)) return {};
			for(auto& item:book){
				if(item.at("token").get<std::string>()!=token || item.at("source")!=now || item.at("hatched")!=false) continue;
				{
					std::scoped_lock lock(g_mutex);
					auto current=g_ships.find(id);
					if(current!=g_ships.end() && !Egg::refresh(item,now,owner->second.token,ToJson(current->second))) return {};
				}
				Storage::Rows live;
				if(!Storage::read(destination,live,empty)) return {};
				auto& stores=item["storage"];
				auto before=stores;
				std::vector<int> result{0};
				if(fallback){
					if(destination!=ship || !eggLockers.contains(id) || !stores.contains("hold") ||
						stores.at("hold").at("cycle")!=now) return {};
					for(auto& [name,store]:stores.items()){
						if(name=="hold" || store.at("cycle")>=now) continue;
						if(store.value("redirect",-1)!=now){
							if(eggLockers.at(id).contains(name) || store.value("restoring",-1)==now) continue;
							store["redirect"]=now;
						}
						result=Storage::encode(Storage::next(store,now,live,true));
						if(result.empty()) return {};
						if(result.size()>1) break;
					}
					Storage::snapshot(item,now,"hold",live);
				}else if(!Storage::snapshot(item,now,key,live)){
					if(stores.at(key).value("redirect",-1)==now) return {0};
					const auto request=Storage::next(stores.at(key),now,live);
					result=Storage::encode(request);
					if(result.empty()) return {};
				}
				if(stores!=before && !Egg::write(file,book)) return {};
				return result;
			}
		}catch(const std::exception& e){REX::WARN("[UnityEgg] storage: {}",e.what());}
		return {};
	}

	// One character-specific clutch. Entry order selects the travelling form.
	std::vector<std::string> UnityEgg(int action, RE::TESObjectREFR* ship, int preset,
		const std::vector<std::string>& fields, RE::TESForm* leveled)
	{
		std::scoped_lock guard(eggGate);
		try {
			if(action==11 && eggOwners.empty()) return {};
			const auto folder=ARC::Templates::CharacterFolder();
			const int now=unityCount();
			if(folder.empty() || now<0) return {};
			const auto file=folder/"living_eggs.json";
			auto book=fs::exists(file) ? Egg::read(file) : Egg::Json::array();
			if(!Egg::roster(book)) return {};
			const auto clock=std::chrono::steady_clock::now();
			if(clock>=lease) reserved.clear();
			auto hull=[&]() -> RE::TESForm* {
				auto* base=ship ? ship->GetBaseObject().get() : nullptr;
				return leveled && leveled->IsCreated() && OriginalHull(leveled)==leveled ? leveled :
					base && base->IsCreated() ? base : leveled ? leveled : base;
			};
			if(action==11){
				const auto before=book;
				for(const auto& [id,owner]:eggOwners){
					if(owner.folder!=folder || owner.cycle!=now || owner.token==reserved) continue;
					for(auto& item:book){
						if(item.at("token")!=owner.token || item.at("source")!=now || item.at("hatched")!=false) continue;
						{
							std::scoped_lock lock(g_mutex);
							auto live=g_ships.find(id);
							if(live!=g_ships.end() && !Egg::refresh(item,now,owner.token,ToJson(live->second))) break;
						}
						auto* vessel=RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
						if(vessel && !vessel->IsDeleted()) Storage::capture(item,now,vessel,eggLockers[id]);
						break;
					}
				}
				if(book!=before && !Egg::write(file,book)) REX::WARN("[UnityEgg] automatic trait save failed");
				return {};
			}
			// 8 reconnect a saved controller, 9 commit a design, 10 retire a hull.
			if((action>=8 && action<=10) || action==12){
				if(!ship || fields.size()< (action==9 ? 10u : 1u)) return {};
				const auto& token=fields[action==9 ? 4 : 0];
				const auto id=IdOf(ship);
				if(!id || token.empty()) return {};
				if(action==10){
					auto it=eggOwners.find(id);
					if(it!=eggOwners.end() && it->second.token==token){
						eggOwners.erase(it);
						eggLockers.erase(id);
					}
					return {};
				}
				if(token==reserved) return {};
				for(auto& item:book){
					if(item.at("token")!=token) continue;
					// Migrate a successfully hatched entry from the original egg format.
					if(action==8 && item.at("hatched")==true){
						if(!Egg::rebind(item,now,token) || !Egg::write(file,book)) return {};
					}
					if(item.at("source")!=now || item.at("hatched")==true) return {};
					eggOwners[id]={folder,now,token};
					if(action!=8 || !item.contains("shipbuilder")){
						CMT::Designer::Plan plan;
						if(action==9 && !plan.decode(fields[0])) return {};
						auto traits=item.at("traits");
						{
							std::scoped_lock lock(g_mutex);
							auto live=g_ships.find(id);
							if(live!=g_ships.end()) traits=ToJson(live->second);
						}
						auto* form=hull();
						auto layout=Hull::capture(form);
						if(layout.is_null() || !Egg::refresh(item,now,token,std::move(traits),action==9 ? &fields : nullptr)) return {};
						item["shipbuilder"]=layout;
						if(!Egg::write(file,book)) return {};
						if(OriginalHull(form)!=form)
							SFCF::DynamicForms::SetData(form,{{"eggPreset",item.at("preset")},{"layout",layout}});
					}
					return {token};
				}
				return {};
			}
			if(action==1){
				if(!reserved.empty() || !ship || fields.size()<10 || preset<0x140 || preset>0x15d) return {};
				CMT::Designer::Plan plan;
				if(!plan.decode(fields[0])) return {};
				std::string token=fields[4];
				if(token.empty()) token=std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
				Egg::Json traits;
				{
					std::scoped_lock lock(g_mutex);
					auto* live=EnsureLocked(ship,true);
					if(!live) return {};
					traits=ToJson(*live);
				}
				auto entry=Egg::make(now,preset,token,std::move(traits),fields);
				entry["shipbuilder"]=Hull::capture(hull());
				if(entry["shipbuilder"].is_null()) return {};
				for(auto it=book.begin();it!=book.end();){
					if(it->at("source").get<int>()>now) return {};
					if(it->at("token")==token){
						entry["rest"]=it->value("rest",false);
						if(it->contains("storage")) entry["storage"]=it->at("storage");
					}
					if(it->at("token")==token || it->at("hatched").get<bool>()) it=book.erase(it);
					else ++it;
				}
				Storage::capture(entry,now,ship,eggLockers[IdOf(ship)]);
				book.push_back(std::move(entry));
				if(!Egg::write(file,book)) return {};
				eggOwners[IdOf(ship)]={folder,now,token};
				return {token};
			}
			int i=Egg::select(book,now);
			if(i<0) return {};
			if(action==2 || action==6 || action==7){
				if(!reserved.empty()) return {};
				if(action==2 || action==7){
					if(action==7){
						if(fields.empty()) return {};
						auto match=std::find_if(book.begin(),book.end(),[&](const auto& candidate){
							return candidate.at("token")==fields[0] && candidate.at("hatched")==false && candidate.at("source")<=now;
						});
						if(match==book.end()) return {};
						i=static_cast<int>(match-book.begin());
					}else i=Egg::select(book,now,i);
					std::rotate(book.begin(),book.begin()+i,book.end());
					i=0;
				}else book[i]["rest"]=!book[i].value("rest",false);
				if(!Egg::write(file,book)) return {};
			}
			auto& entry=book[i];
			const auto token=entry.at("token").get<std::string>();
			if(action==5){
				if(!fields.empty() && fields[0]==reserved) reserved.clear();
				return {};
			}
			if(action==4){
				if(entry.contains("shipbuilder") && (!Hull::valid(entry.at("shipbuilder")) ||
					Hull::capture(hull())!=entry.at("shipbuilder"))) return {};
				if(!Egg::ready(entry,now) || !ship || fields.empty() || fields[0]!=token || token!=reserved || entry.at("preset")!=preset) return {};
				LivingShip born{};
				born.ref.Bind(ship);
				SeedOrgans(born,OrgansCfg());
				FromJson(born,entry.at("traits"));
				if(!born.familyId.empty()) ApplyFamilyLocked(born,born.familyId);
				{
					std::scoped_lock lock(g_mutex);
					g_ships[IdOf(ship)]=std::move(born);
					auto& live=g_ships.at(IdOf(ship));
					(void)Biometal::WriteLevel(ship,live.level,GrowthCfg());
					SyncAetherCapacity(live);
					SyncHullLocked(ship,live,false);
				}
				Flush(false); // already holding eggGate
				if(!Egg::rebind(entry,now,token) || !Egg::write(file,book)) return {};
				eggOwners[IdOf(ship)]={folder,now,token};
				reserved.clear();
				return {token};
			}
			auto out=entry.at("design").get<Egg::Strings>();
			CMT::Designer::Plan plan;
			if(out.size()<10 || !plan.decode(out[0])) return {};
			if(action==3){
				if(!Egg::ready(entry,now) || !reserved.empty() || fields.empty() || fields[0]!=token) return {};
				// Check the full trait payload before Papyrus can create a fleet entry.
				LivingShip check{};
				SeedOrgans(check,OrgansCfg());
				FromJson(check,entry.at("traits"));
				reserved=token;
				lease=clock+std::chrono::seconds(120);
			}
			out[4]=token;
			out.insert(out.begin(),{std::to_string(entry.at("preset").get<int>()),
				std::to_string(entry.at("traits").at("level").get<int>()),entry.value("rest",false)?"1":"0"});
			return out;
		}catch(const std::exception& e){
			REX::WARN("[UnityEgg] {}",e.what());
			return {};
		}
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		const auto& cfg = Config::Get();
		if (!cfg.Organs().enabled) {
			ClosePanel();
			return;
		}

		RE::TESObjectREFR* animalShip = nullptr;
		static float deliveryTimer=0;
		if((deliveryTimer+=a_seconds)>=12.f){
			deliveryTimer=0;
			UnityEgg(11,nullptr,0,{});
			if(!UnityEgg(0,nullptr,0,{}).empty()) SWP::VmBridge::DeliverEggs();
		}
		if (auto* player = RE::PlayerCharacter::GetSingleton()) {
			if (auto* ship = player->GetSpaceship()) {
				if (Biometal::IsBiometalHull(ship, cfg.Biometal())) {
					animalShip = ship;
					(void)Bind(ship, false);
				}
			}
		}

		std::scoped_lock lock(g_mutex);
		if (auto* player = RE::PlayerCharacter::GetSingleton()) {
			if (auto* current = player->GetSpaceship()) {
				CreditCaptureLocked(current);
			}
		}
		bool piloting = false;
		panelTimer -= a_seconds;
		for (auto& [id, living] : g_ships) {
			(void)id;
			auto* ship = living.ref.Get();
			if (!ship) {
				continue;
			}
			const auto* av = RE::ActorValue::GetSingleton();
			if (av && av->health) {
				const float base = ship->GetBaseActorValue(*av->health);
				if (base > 0.0f) {
					living.hullPercent = std::clamp(ship->GetActorValue(*av->health) / base, 0.0f, 1.0f);
				}
			}
			const auto bodyId = CMT::Living::SurfacePilotBody(id);
			auto* body = bodyId ? RE::TESForm::LookupByID<RE::Actor>(bodyId) : nullptr;
			const bool surfacePilot = body && !body->IsDead() && !body->IsDisabled() && !body->IsDeleted();
			if (surfacePilot) {
				const auto pos = body->GetPosition();
				const float xp = living.exploration.sample(bodyId, pos.x, pos.y, a_seconds);
				if (xp > 0.f) GrantXpLocked(ship, living, xp);
			} else {
				living.exploration = {};
			}
			living.rigSections = CMT::Living::SetSpineLevel(id, SpineCfg().enabled ? living.level : 1);
			TickShip(ship, living, a_seconds);
            if(living.animal.conversionDue(a_seconds)){
                namespace dav=SFCF::DynamicAV;
                const auto essence=dav::Find(Animal::essenceName);
                const auto power=dav::Find("Arc_DAV_ShipPower");
                if(essence && power){
                    const auto c=Animal::convert(dav::Get(ship,essence),dav::Get(ship,power),living.animal.stamina);
                    if(c.essence>0 && dav::Damage(ship,power,c.power)){
                        if(dav::Restore(ship,essence,c.essence)) living.animal.stamina-=c.effort;
                        else dav::Restore(ship,power,c.power);
                    }
                }
            }
			TickTailImpact(ship, living, a_seconds);
			const bool cockpit = PlayerPilots(ship);
			const bool seated = cockpit && ship == animalShip;
			living.animal.Tick(a_seconds, seated && (BoostHeld() || living.swallowId != 0));
			if (surfacePilot || seated) {
				piloting = true;
				if (panelTimer <= 0 || panelOwner != id) {
					panelTimer = 0.25f;
					DisplayAnimal(ship, living);
				}
			}
			if (cockpit) {
				if (auto* player = RE::PlayerCharacter::GetSingleton()) {
					WatchPrey(ship, living, player, a_seconds);
				}
				g_hunterId = IdOf(ship);
			}
		}
		if (!piloting) ClosePanel();
	}

	void Clear()
	{
		{ std::scoped_lock guard(eggGate); reserved.clear(); eggOwners.clear(); eggLockers.clear(); }
		ClosePanel();
		std::scoped_lock lock(g_mutex);
		for (auto& [_, living] : g_ships) {
			living.spinePending = 0;
			while (!living.spineIds.empty()) {
				const auto id = living.spineIds.back();
				living.spineIds.pop_back();
				if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id)) {
					(void)ARC::VmBridge::DeleteConstruct(ref);
				}
			}
		}
		g_ships.clear();
	}

	void Flush(bool syncEggs)
	{
		if(syncEggs) UnityEgg(11,nullptr,0,{});
		nlohmann::json root;
		root["ships"] = nlohmann::json::object();
		{
			std::scoped_lock lock(g_mutex);
			for (const auto& [id, living] : g_ships) {
				root["ships"][SFCF::RefrSidecar::ToHex(id)] = ToJson(living);
			}
		}
		const auto path = SavePath();
		SFCF::Jobs::WriteText(path.string(), root.dump(2));
	}

	void Restore()
	{
		const auto path = SavePath();
		std::ifstream in(path);
		if (!in) {
			return;
		}
		nlohmann::json root;
		try {
			in >> root;
		} catch (...) {
			REX::WARN("[Biometal] failed to parse {}", path.string());
			return;
		}
		if (!root.contains("ships") || !root["ships"].is_object()) {
			return;
		}

		std::scoped_lock lock(g_mutex);
		for (auto it = root["ships"].begin(); it != root["ships"].end(); ++it) {
			const auto id = SFCF::RefrSidecar::Parse(it.key());
			if (id == 0) {
				continue;
			}
			LivingShip living{};
			living.ref.Bind(id);
			SeedOrgans(living, OrgansCfg());
			FromJson(living, it.value());
			{
				auto req = living.familyLine.empty() ? living.familyId : living.familyLine;
				if (!req.empty()) {
					ApplyFamilyLocked(
						living,
						Transcendence::ResolveId(req, living.level, GrowthCfg().rankAtLevels));
				}
			}
			g_ships[id] = std::move(living);
		}
		REX::INFO("[Biometal] restored {} living hull(s).", g_ships.size());
	}

	bool Bind(RE::TESObjectREFR* a_ship, bool a_force)
	{
		std::scoped_lock lock(g_mutex);
		return EnsureLocked(a_ship, a_force) != nullptr;
	}

	ShotCompile CompileShot(
		RE::TESObjectREFR*   a_ship,
		const WeaponBinding& a_binding,
		const PowerParams& /*a_params*/)
	{
		ShotCompile shot{};
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			if (!a_binding.material.empty()) {
				if (const auto id = FLP::Catalog::Lookup(a_binding.material)) {
					shot.material = *id;
				}
			}
			return shot;
		}

		const auto& cfg = OrgansCfg();
		auto& mantle = living->organs[static_cast<std::size_t>(OrganId::Mantle)];
		auto& vascular = living->organs[static_cast<std::size_t>(OrganId::Vascular)];
		auto& heart = living->organs[static_cast<std::size_t>(OrganId::Heart)];
		auto& lungs = living->organs[static_cast<std::size_t>(OrganId::Lungs)];
		auto& mesh = living->organs[static_cast<std::size_t>(OrganId::Mesh)];
		auto& glands = living->organs[static_cast<std::size_t>(OrganId::Glands)];

		const auto blend = BlendShip(*living);
		const auto growth = GrowthOf(*living);
		const float pulseEnv = 0.82f + 0.18f * (0.5f + 0.5f * std::sin(living->pulsePhase * 6.2831853f));
		const float inst = living->instability;

		shot.damageMul = blend.arcDamage * pulseEnv * (0.90f + inst * 0.55f) * mantle.health * growth.heart;
		shot.radiusMul = (0.90f + mesh.health * 0.20f) * (1.0f + inst * 0.15f);
		shot.durationMul = 0.90f + mesh.health * 0.20f;
		const auto vascFx = OrganMaterialFx(OrganId::Vascular, vascular.material);
		shot.cooldownMul = std::max(
			0.35f,
			(1.0f - vascular.health * 0.18f * blend.conductivity * vascFx.conductivity) / growth.vascular / growth.mantle);
		shot.projectileVelMul = blend.projectileVel * (0.70f + living->pressure * 0.60f) * lungs.health * growth.lungs;
		shot.instabilityGain = cfg.castInstability * (1.0f + vascular.load * 0.50f);
		shot.material = CatalogId(mantle.material);
		if (!a_binding.material.empty()) {
			if (const auto id = FLP::Catalog::Lookup(a_binding.material)) {
				shot.material = *id;
			}
		}

		const auto mut = StackedMutate(*living);
		shot.extraHexes += mut.extraHexes;
		shot.instabilityGain *= mut.instabilityMul;
		shot.damageMul *= mut.damageMul;
		shot.cooldownMul *= mut.cooldownMul;
		shot.projectileVelMul *= mut.velMul;
		shot.parasitic = mut.parasitic;
		shot.voidPhase = mut.voidPhase;
		if (mut.parasitic) {
			shot.overlayMat = CatalogId(glands.material);
		}
		if (mut.chaotic) {
			shot.surge = g_unit(g_rng) < (0.25f + inst * 0.45f);
			shot.extraHexes += shot.surge ? 1u + static_cast<std::uint32_t>(g_rng() % 2u) : 0u;
			shot.overlayMat = CatalogId(static_cast<HullMaterial>(g_rng() % static_cast<unsigned>(HullMaterial::Count)));
			shot.radiusMul *= 0.85f + g_unit(g_rng) * 0.50f;
		}
		if (mut.voidPhase) {
			shot.overlayMat = CatalogId(HullMaterial::RiftTar);
		}
		const auto mantleFx = OrganMaterialFx(OrganId::Mantle, mantle.material);
		if (g_unit(g_rng) < mantleFx.extraHexChance * growth.mantle) {
			shot.extraHexes += 1;
		}
		if (growth.multiMod && mantle.health > 0.50f) {
			shot.extraHexes += 1;
			if (shot.overlayMat == 0) {
				shot.overlayMat = CatalogId(vascular.material);
			}
		}
		if (growth.riftWeapons &&
			(mantle.material == HullMaterial::RiftTar || mut.voidPhase)) {
			shot.voidPhase = true;
			shot.overlayMat = CatalogId(HullMaterial::RiftTar);
		}
		if (growth.chaosWeave && !mut.chaotic && g_unit(g_rng) < 0.18f) {
			shot.extraHexes += 1;
			shot.surge = true;
		}
		{
			const auto drift = DriftOf(*living);
			if (living->camouflage && living->pressure < 0.45f) {
				shot.damageMul *= drift.cloakDmgMul * MutationPool::BiasOf(living->bodyKit).cloakBias;
			}
			if (drift.energizedAt > 0.0f && living->shieldPercent >= drift.energizedAt) {
				shot.damageMul *= drift.energizedDmg;
			}
			if (drift.extraHexChance > 0.0f && g_unit(g_rng) < drift.extraHexChance) {
				shot.extraHexes += 1;
			}
			const auto bodyBias = MutationPool::BiasOf(living->bodyKit);
			shot.projectileVelMul *= bodyBias.thrustMul > 0.0f ? (0.92f + 0.08f * bodyBias.thrustMul) : 1.0f;
			if (bodyBias.extraHexChance > 0.0f && g_unit(g_rng) < bodyBias.extraHexChance) {
				shot.extraHexes += 1;
			}
			const float size = EffectiveScaleOf(*living);
			shot.radiusMul *= size;
			shot.damageMul *= 0.92f + 0.08f * size;
			if (LivingHasWild(*living, WildTissue::Bravado)) {
				shot.damageMul *= 1.15f;
			}
			if (LivingHasWild(*living, WildTissue::Defiance) && living->hullPercent < 0.30f) {
				shot.damageMul *= 1.40f;
			}
			if (LivingHasWild(*living, WildTissue::Adrenal) && living->hullPercent < 0.30f) {
				shot.damageMul *= 1.25f;
			}
			if (LivingHasWild(*living, WildTissue::Berserker) && living->shieldPercent < 0.05f) {
				shot.damageMul *= 1.30f;
			}
			if (LivingHasWild(*living, WildTissue::Energized) && living->shieldPercent >= 0.50f) {
				shot.damageMul *= 1.20f;
			}
			if (LivingHasWild(*living, WildTissue::Masochism) && living->masochismLeft > 0.0f) {
				shot.damageMul *= 1.25f;
			}
			if (LivingHasWild(*living, WildTissue::Outrage) && living->outrageLeft > 0.0f) {
				shot.damageMul *= 1.50f;
			}
			if (living->growthKillLeft > 0.0f) {
				shot.damageMul *= 1.20f;
			}
			if (living->rampageStacks > 0) {
				shot.damageMul *= 1.0f + 0.05f * static_cast<float>(living->rampageStacks);
			}
			shot.damageMul *= GrandeurMul(*living);
			shot.damageMul *= ChaoticAxisMul(*living, 0);
			shot.damageMul *= ObsessionMul(*living, 0);
			if (LivingHasWild(*living, WildTissue::HeavyCaliber)) {
				shot.radiusMul *= 1.30f;
				shot.damageMul *= 1.20f;
			}
			if (LivingHasWild(*living, WildTissue::FarSight)) {
				shot.radiusMul *= 1.30f;
			}
			if (LivingHasWild(*living, WildTissue::TwinStrike)) {
				shot.extraHexes += 1;
			}
			if (LivingHasWild(*living, WildTissue::Ricochet)) {
				// Rebound habit: seek after impact; -15% projectile density.
				shot.seeking = true;
				shot.radiusMul *= 1.05f;
				if (shot.extraHexes > 0 && g_unit(g_rng) < 0.15f) {
					shot.extraHexes -= 1;
				}
			}
			if (LivingHasWild(*living, WildTissue::Revelation) && living->lastHostileId != 0) {
				shot.damageMul *= 1.35f;
			}
			if (LivingHasWild(*living, WildTissue::SolarHeart)) {
				shot.damageMul *= 1.40f;
			}
			if (LivingHasWild(*living, WildTissue::EvolutionaryNiche) && living->shieldPercent >= 0.50f) {
				shot.damageMul *= 1.18f;
			}
			if (living->galvanicLeft > 0.0f) {
				shot.damageMul *= 1.25f;
			}
			if (LivingHasWild(*living, WildTissue::DoubleTap) && g_unit(g_rng) < 0.12f) {
				shot.extraHexes += 1;
			}
			shot.damageMul *= AtaraxiaMul(*living, 0.05f);
			const int slots = WeaponSlotsOf(*living);
			if (slots >= 3 && g_unit(g_rng) < 0.06f * static_cast<float>(slots - 2)) {
				shot.extraHexes += 1;
			}
		}
		if (growth.shipScale) {
			shot.radiusMul *= 1.22f;
			shot.damageMul *= 1.10f;
		}
		if (mantle.material == HullMaterial::PlasmaThread ||
			heart.material == HullMaterial::PlasmaThread) {
			shot.plasmaTrail = true;
		}

		WeaponCompiler::Input compileIn{};
		compileIn.editorID = a_binding.powerEditorID;
		compileIn.school = a_binding.school;
		compileIn.powerFormID = a_binding.powerFormID;
		compileIn.hexIndex = living->hexIndex;
		compileIn.rank = living->rank;
		compileIn.lastSpellHash = living->lastSpellHash;
		compileIn.sameStreak = living->sameStreak;
		compileIn.activeCompiles = living->activeCompiles;
		compileIn.grid = WeaponCompiler::ReadLiveGrid();
		const auto blueprint = WeaponCompiler::Compile(compileIn, CompilerCfg());
		WeaponCompiler::Apply(shot, blueprint);
		if (NovaDriftOption::Enabled() && living->chamberId.empty()) {
			living->chamberId = std::string{ NovaDriftOption::DefaultChamber() };
		}
		{
			NovaDriftOption::MantleContext ctx{};
			ctx.mantle = mantle.material;
			ctx.heart = heart.material;
			ctx.corruption = mantle.corruption;
			ctx.pulseHz = PulseHzOf(*living, cfg);
			ctx.instability = inst;
			ctx.pressure = living->pressure;
			ctx.rank = living->rank;
			ctx.salvoStock = living->salvoStock;
			NovaDriftOption::Apply(shot, living->chamberId, living->fireMods, ctx);
			if ((living->fireMods & NovaDriftOption::Fire::Salvo) != 0) {
				living->salvoStock = 0.0f;
			}
		}
		living->lastClass = shot.weaponClass;
		living->lastWeaponLabel = NovaDriftOption::Enabled() ?
			NovaDriftOption::DescribeKit(living->chamberId, living->fireMods, living->shieldId) :
			blueprint.label;
		const auto spellHash = WeaponCompiler::HashSpell(a_binding.powerEditorID);
		if (spellHash != 0 && spellHash == living->lastSpellHash) {
			living->sameStreak = std::min(8u, living->sameStreak + 1u);
		} else {
			living->sameStreak = 0;
			living->lastSpellHash = spellHash;
		}

		const float misfireChance = std::clamp(
			inst * 0.22f * (2.0f - mantle.health) + (living->overloadStun > 0.0f ? 0.40f : 0.0f),
			0.0f,
			0.65f);
		shot.misfire = g_unit(g_rng) < misfireChance;
		if (shot.misfire && shot.surge) {
			shot.misfire = false;
			shot.damageMul *= 0.55f + g_unit(g_rng);
			shot.extraHexes += 1;
		}
		if (blueprint.forbidden) {
			shot.misfire = true;
		}

		shot.extraHexes = std::min(shot.extraHexes, growth.extraHexCap);
		shot.damageMul *= std::max(0.35f, living->weaponMul);

		living->pendingEggSpend = 0;
		const auto& egg = EggCfg();
		if (egg.enabled && living->scaleLaunch &&
			living->organs[static_cast<std::size_t>(OrganId::EggChamber)].health > 0.20f) {
			int want = 0;
			switch (shot.weaponClass) {
			case WeaponClass::BarrageSpawner:
				want = egg.barrageSpend;
				break;
			case WeaponClass::OrbLauncher:
			case WeaponClass::ChaosEmitter:
				want = egg.orbSpend;
				break;
			default:
				break;
			}
			want = std::min({ want, living->eggStock, living->maxActive });
			if (want > 0) {
				shot.extraHexes += static_cast<std::uint32_t>(want);
				living->pendingEggSpend = want;
				if (shot.overlayMat == 0) {
					shot.overlayMat = CatalogId(HullMaterial::PlasmaThread);
				}
			}
		}
		if (ResearchBrood::IsResearchHull(living->bodyKit, living->familyLine) &&
			ResearchBrood::LiveCount(living->research) > 0) {
			const auto brood = ResearchBrood::SpendHex(living->research);
			if (brood.damageMul > 0.0f) {
				shot.extraHexes += brood.extraHexes;
				shot.damageMul *= 1.0f + 0.12f * brood.damageMul;
				if (brood.emp) {
					shot.cooldownMul *= 0.88f;
					shot.damageMul *= 1.08f;
				}
				if (shot.overlayMat == 0) {
					shot.overlayMat = CatalogId(brood.material);
				}
				if (brood.traits & ResearchBrood::Trait::Parasitic) {
					shot.parasitic = true;
				}
				if (brood.traits & ResearchBrood::Trait::VoidHop) {
					shot.voidPhase = true;
				}
				if (brood.healHost > 0.0f) {
					HealHull(a_ship, brood.healHost);
					HealShield(a_ship, brood.healHost * 0.75f);
				}
			}
		}

		shot.damageMul = std::clamp(shot.damageMul, 0.35f, 3.80f);
		shot.radiusMul = std::clamp(shot.radiusMul, 0.50f, 2.80f);
		shot.cooldownMul = std::clamp(shot.cooldownMul, 0.30f, 1.60f);

		SyncAetherCapacity(*living);
		const auto& aetherCfg = AetherCfg();
		if (aetherCfg.enabled) {
			shot.aetherCost = Aether::SpellCost(shot.extraHexes, false, aetherCfg) * std::max(0.15f, shot.aetherMul);
			if (living->aether < shot.aetherCost * aetherCfg.starveShotFrac) {
				shot.misfire = true;
			} else if (living->aether < shot.aetherCost) {
				const float ratio = living->aether / std::max(0.01f, shot.aetherCost);
				shot.damageMul *= std::clamp(ratio, 0.40f, 1.0f);
				shot.cooldownMul = std::min(1.80f, shot.cooldownMul * (1.0f + (1.0f - ratio) * 0.50f));
			}
			shot.aetherCost = Aether::SpellCost(shot.extraHexes, shot.misfire, aetherCfg) * std::max(0.15f, shot.aetherMul);
		}
		return shot;
	}

	void CommitShot(RE::TESObjectREFR* a_ship, const ShotCompile& a_shot)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return;
		}
		living->instability = std::min(1.25f * GrowthOf(*living).instabilityCap, living->instability + a_shot.instabilityGain);
		const float instCeil = 1.25f * GrowthOf(*living).instabilityCap;
		(void)SpendAetherLocked(*living, a_shot.aetherCost, instCeil);
		if (living->pendingEggSpend > 0) {
			living->eggStock = std::max(0, living->eggStock - living->pendingEggSpend);
			living->organs[static_cast<std::size_t>(OrganId::EggChamber)].load =
				std::min(1.0f, living->organs[static_cast<std::size_t>(OrganId::EggChamber)].load + 0.20f);
			living->pendingEggSpend = 0;
			if (a_ship) {
				ARC::VisualFx::OverlayBurst(
					a_ship->GetPosition(),
					a_shot.overlayMat ? a_shot.overlayMat : CatalogId(HullMaterial::PlasmaThread),
					0.48f);
			}
		}
		living->activeCompiles += 1.0f;
		living->organs[static_cast<std::size_t>(OrganId::Mantle)].load =
			std::min(1.0f, living->organs[static_cast<std::size_t>(OrganId::Mantle)].load + 0.22f);
		living->organs[static_cast<std::size_t>(OrganId::Vascular)].load =
			std::min(1.0f, living->organs[static_cast<std::size_t>(OrganId::Vascular)].load + 0.18f + a_shot.extraHexes * 0.08f);
		float heartDraw = 0.12f;
		float lungDraw = 0.0f;
		switch (a_shot.weaponClass) {
		case WeaponClass::ConcussiveLance:
			heartDraw = 0.28f;
			break;
		case WeaponClass::FieldProjector:
			lungDraw = 0.24f;
			living->pressure = std::max(0.08f, living->pressure - 0.05f);
			break;
		case WeaponClass::RiftProjector:
			heartDraw = 0.22f;
			lungDraw = 0.16f;
			break;
		case WeaponClass::OrbLauncher:
			heartDraw = 0.16f;
			break;
		case WeaponClass::TetherGun:
			heartDraw = 0.18f;
			break;
		case WeaponClass::ChaosEmitter:
			heartDraw = 0.20f;
			lungDraw = 0.10f;
			break;
		default:
			break;
		}
		living->organs[static_cast<std::size_t>(OrganId::Heart)].load =
			std::min(1.0f, living->organs[static_cast<std::size_t>(OrganId::Heart)].load + heartDraw);
		if (lungDraw > 0.0f) {
			living->organs[static_cast<std::size_t>(OrganId::Lungs)].load =
				std::min(1.0f, living->organs[static_cast<std::size_t>(OrganId::Lungs)].load + lungDraw);
		}
		if (a_shot.misfire) {
			living->organs[static_cast<std::size_t>(OrganId::Mantle)].health =
				std::max(0.15f, living->organs[static_cast<std::size_t>(OrganId::Mantle)].health - 0.04f);
		}
		const float xp = GrowthCfg().xpCast * (a_shot.misfire ? 0.45f : 1.0f) *
			(1.0f + static_cast<float>(a_shot.extraHexes) * 0.20f);
		GrantXpLocked(a_ship, *living, xp);

		if (a_ship && (a_shot.voidPhase || a_shot.plasmaTrail || a_shot.surge)) {
			const auto pos = a_ship->GetPosition();
			ARC::VisualFx::OverlayBurst(pos, a_shot.overlayMat ? a_shot.overlayMat : a_shot.material, 0.55f);
		}
	}

	void NotifyHull(RE::TESObjectREFR* a_ship, float a_hullPercent)
	{
		std::scoped_lock lock(g_mutex);
		if (auto* living = EnsureLocked(a_ship, false)) {
			living->hullPercent = std::clamp(a_hullPercent, 0.0f, 1.0f);
		}
	}

	void LeechToHull(RE::TESObjectREFR* a_ship, float a_amount)
	{
		if (!a_ship || a_amount <= 0.0f) {
			return;
		}
		const auto* av = RE::ActorValue::GetSingleton();
		if (!av || !av->health) {
			return;
		}
		const float base = a_ship->GetBaseActorValue(*av->health);
		if (base <= 0.0f) {
			return;
		}
		HealHull(a_ship, std::clamp(a_amount / base, 0.0f, 0.25f));
	}

	void SetLungPressure(RE::TESObjectREFR* a_ship, float a_pressure)
	{
		std::scoped_lock lock(g_mutex);
		if (auto* living = EnsureLocked(a_ship, true)) {
			living->pressureCommand = std::clamp(a_pressure, 0.05f, 1.0f);
			living->pressureTarget = living->pressureCommand;
		}
	}

	void SetOrganMaterial(RE::TESObjectREFR* a_ship, OrganId a_id, HullMaterial a_mat)
	{
		if (static_cast<std::size_t>(a_id) >= kOrganCount) {
			return;
		}
		std::scoped_lock lock(g_mutex);
		if (auto* living = EnsureLocked(a_ship, true)) {
			living->organs[static_cast<std::size_t>(a_id)].material = a_mat;
			if (a_id == OrganId::Mesh) {
				RefreshPlateMaterials(*living, a_mat);
			}
			BeginMutationOnset(
				a_ship,
				*living,
				a_id == OrganId::Mesh ? MutagenEditKind::Material : MutagenEditKind::Organ,
				-1,
				a_mat);
		}
	}

	void SetOrganCorruption(RE::TESObjectREFR* a_ship, OrganId a_id, Corruption a_kind)
	{
		if (static_cast<std::size_t>(a_id) >= kOrganCount) {
			return;
		}
		std::scoped_lock lock(g_mutex);
		if (auto* living = EnsureLocked(a_ship, true)) {
			living->organs[static_cast<std::size_t>(a_id)].corruption = a_kind;
			BeginMutationOnset(
				a_ship,
				*living,
				MutagenEditKind::Corruption,
				-1,
				living->organs[static_cast<std::size_t>(a_id)].material,
				a_kind);
		}
	}

	Snapshot Get(RE::TESObjectREFR* a_ship)
	{
		Snapshot snap{};
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return snap;
		}
		snap.instability = living->instability;
		snap.pulse = living->pulsePhase;
		snap.pulseHz = PulseHzOf(*living, OrgansCfg());
		snap.pressure = living->pressure;
		snap.thrust = ThrustOf(*living, OrgansCfg());
		snap.signature = SignatureOf(*living);
		snap.hullPercent = living->hullPercent;
		snap.hullIntegrity = living->hullIntegrity;
		snap.armorSpillFrac = living->armorSpillFrac;
		snap.armor = living->armor;
		snap.shieldPercent = living->shieldPercent;
		snap.shieldFlickering = living->shieldFlickering;
		snap.shieldOverloaded = living->shieldOverloaded;
		snap.shieldMutating = living->shieldMutationLeft > 0.0f;
		snap.overloaded = living->overloadStun > 0.0f;
		snap.mutating = living->mutationLeft > 0.0f;
		snap.level = living->level;
		snap.rank = living->rank;
		snap.xp = living->xp;
		snap.xpNeed = living->level >= Biometal::ProgressionOf(GrowthCfg()).cap ?
			0.f : Biometal::XpToNext(living->level, GrowthCfg());
		snap.xpTotal = living->xpTotal;
		snap.aether = living->aether;
		snap.aetherMax = living->aetherMax;
		snap.aetherRegen = RegenOf(a_ship, *living);
		snap.hexIndex = living->hexIndex;
		snap.hexCooldown = living->hexCooldown;
		snap.weaponClass = living->lastClass;
		snap.organs = living->organs;
		snap.familyId = living->familyId;
		snap.familyLine = living->familyLine;
		snap.eggStock = living->eggStock;
		snap.eggCapacity = EggCapacityOf(*living);
		snap.hullScale = EffectiveScaleOf(*living);
		snap.adaptiveSize = living->adaptiveSize;
		snap.wildTissue = living->wildTissue;
		snap.chamberId = living->chamberId;
		snap.fireMods = living->fireMods;
		snap.shieldId = living->shieldId;
		snap.secondary = living->secondary;
		snap.secondaryCooldown = living->secondaryCooldown;
		snap.mutationLoad = MutationLoadOf(*living);
		snap.bodyKit = living->bodyKit;
		snap.dyingStarOn = living->dyingStarOn;
		snap.maelstromOn = living->maelstromOn;
		snap.swallowing = living->swallowId != 0;
		snap.swallowLeft = living->swallowDigestLeft;
		snap.spineCount = living->rigSections > 0 ? living->rigSections : static_cast<int>(living->spineIds.size());
		snap.mutations = living->mutations;
		snap.poolOffer = living->poolOffer;
		snap.poolPicked = living->poolPicked;
		return snap;
	}

	float Instability(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).instability;
	}

	float Thrust(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).thrust;
	}

	float Pulse(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).pulse;
	}

	float LungPressure(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).pressure;
	}

	std::string DescribeOrgan(RE::TESObjectREFR* a_ship, OrganId a_id)
	{
		if (static_cast<std::size_t>(a_id) >= kOrganCount) {
			return "Unknown";
		}
		const auto snap = Get(a_ship);
		const auto& o = snap.organs[static_cast<std::size_t>(a_id)];
		return std::format(
			"{} {} {} hp={:.0f}% load={:.0f}%",
			OrganName(a_id),
			HullMaterialLabel(o.material),
			CorruptionName(o.corruption),
			o.health * 100.0f,
			o.load * 100.0f);
	}

	int OrganCorruption(RE::TESObjectREFR* a_ship, OrganId a_id)
	{
		if (static_cast<std::size_t>(a_id) >= kOrganCount) {
			return 0;
		}
		return static_cast<int>(Get(a_ship).organs[static_cast<std::size_t>(a_id)].corruption);
	}

	std::string DescribeShip(RE::TESObjectREFR* a_ship)
	{
		const auto snap = Get(a_ship);
		const bool ventWarn = snap.instability >= OrgansCfg().mutationAt * 0.85f;
		const auto layout = Transcendence::ArmorLayoutFor(
			Transcendence::ArmorFamilyKey(snap.familyLine, snap.familyId));
		float armorMean = 0.0f;
		int   livePlates = 0;
		for (std::size_t i = 0; i < kArmorPlateCount; ++i) {
			if (!layout.live[i]) {
				continue;
			}
			armorMean += snap.armor[i].hp;
			++livePlates;
		}
		armorMean = livePlates > 0 ? (armorMean / static_cast<float>(livePlates)) * 100.0f : 0.0f;
		const auto drift = Transcendence::DriftTraitsOf(
			Transcendence::ArmorFamilyKey(snap.familyLine, snap.familyId));
		const auto wild = WildTagString(snap.wildTissue);
		const auto kit = NovaDriftOption::Enabled() ?
			NovaDriftOption::DescribeKit(snap.chamberId, snap.fireMods, snap.shieldId) :
			std::string{};
		const int capacity = MutationPool::CapacityForLevel(snap.level);
		const int load = snap.mutationLoad;
		std::string offer;
		if (!snap.poolOffer.empty()) {
			offer = " offer=";
			for (std::size_t i = 0; i < snap.poolOffer.size(); ++i) {
				if (i != 0) {
					offer += '/';
				}
				offer += std::to_string(snap.poolOffer[i]);
			}
			if (snap.poolPicked >= 0) {
				offer += std::format(" pick={}", snap.poolPicked);
			}
		}
		std::string brood;
		{
			std::scoped_lock lock(g_mutex);
			if (const auto* living = FindLocked(IdOf(a_ship)); living &&
				ResearchBrood::IsResearchHull(living->bodyKit, living->familyLine)) {
				brood = " " + ResearchBrood::Describe(living->research, living->level);
			}
		}
		return std::format(
			"{} {} {} nd={}{} body={} load={}/{} scale={:.2f}{}{}{} slots={}/{}  A={:.0f}/{:.0f} ({:+.1f}/s {})  hull={:.0f}% armor={:.0f}% shield={:.0f}% I={:.0f}% thrust={:.2f} P={:.0f}% sig={:.2f} pulse={:.2f}Hz eggs={}/{} xp={:.0f}/{:.0f}{}{}{}{}{}{}{}",
			snap.familyId.empty() ? "hull" : snap.familyId,
			Biometal::RankName(snap.rank),
			snap.level,
			drift.ndKit,
			kit.empty() ? "" : std::format(" kit={}", kit),
			MutationPool::BodyKitName(snap.bodyKit),
			load,
			capacity,
			snap.hullScale,
			snap.adaptiveSize ? "*" : "",
			wild.empty() ? "" : std::format(" wild={}", wild),
			snap.spineCount > 0 ? std::format(" tail={}", snap.spineCount) : "",
			WildCount(snap.wildTissue),
			WeaponSlotsFromXp(snap.xpTotal),
			snap.aether,
			snap.aetherMax,
			snap.aetherRegen,
			Aether::BandName(Aether::Fill(snap.aether, snap.aetherMax), AetherCfg()),
			snap.hullIntegrity * 100.0f,
			armorMean,
			snap.shieldPercent * 100.0f,
			snap.instability * 100.0f,
			snap.thrust,
			snap.pressure * 100.0f,
			snap.signature,
			snap.pulseHz,
			snap.eggStock,
			snap.eggCapacity,
			snap.xp,
			snap.xpNeed,
			offer,
			brood,
			snap.mutating ? " MUT" : "",
			snap.overloaded ? " OVERLOAD" : "",
			snap.swallowing ? " SWALLOW" : "",
			snap.dyingStarOn ? " DYING" : "",
			ventWarn ? " VENT" : "");
	}

	float OrganHealth(RE::TESObjectREFR* a_ship, OrganId a_id)
	{
		if (static_cast<std::size_t>(a_id) >= kOrganCount) {
			return 0.0f;
		}
		return Get(a_ship).organs[static_cast<std::size_t>(a_id)].health;
	}

	float OrganLoad(RE::TESObjectREFR* a_ship, OrganId a_id)
	{
		if (static_cast<std::size_t>(a_id) >= kOrganCount) {
			return 0.0f;
		}
		return Get(a_ship).organs[static_cast<std::size_t>(a_id)].load;
	}

	float Signature(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).signature;
	}

	bool IsOverloaded(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).overloaded;
	}

	bool IsMutating(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).mutating;
	}

	int Level(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).level;
	}

	int Rank(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).rank;
	}

	float Xp(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).xp;
	}

	float XpNeed(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).xpNeed;
	}

	// Action 0 reads, 1 spends effort, 2 digests an offered nutrient, 3 digests prey.
	int Grafts(RE::TESObjectREFR* ship,CMT::Designer::Plan& plan,CMT::Designer::Care mode,
	           CMT::Designer::GraftHealth* snapshot,float surfaceLoss,bool repair)
	{
		using namespace CMT::Designer;
		std::scoped_lock lock(g_mutex);
		auto* live=EnsureLocked(ship,true);
		if(!live) return -1;
		plan.environment=ReadStructure(ship->GetFormID(),mode==Care::Pulse);
		auto state=live->graftHealth;
		state.align(plan);
		int result=0;
		if(mode==Care::Pulse){
			RouteImpact(ship->GetFormID(),state,surfaceLoss,-1,true);
			state.apply(plan);
			state.pulse(plan,repair,[&](const Bill& bill){return SpendRepair(ship,bill);});
			result=std::exchange(state.changed,false)?1:((state.dirty || plan.environment.changed)?2:0);
            state.dirty=false;
		}
		state.apply(plan);
		if(snapshot) *snapshot=state;
		if(mode!=Care::Preview) live->graftHealth=std::move(state);
		return result;
	}

	std::vector<float> BondState(RE::TESObjectREFR* ship, int action)
	{
		std::scoped_lock lock(g_mutex);
		auto* live = EnsureLocked(ship, true);
		if (!live) return {};
		auto& v = live->animal;
		// Designer telemetry. Keep the ordinary eight-value bond response stable.
		if (action == 6) {
			const auto& cfg = OrgansCfg();
			const auto& fuel = AetherCfg();
			const auto& levels = GrowthCfg();
			const auto growth = GrowthOf(*live);
			const auto& glands = live->organs[static_cast<std::size_t>(OrganId::Glands)];
			const bool dry = fuel.enabled && Aether::Fill(live->aether, live->aetherMax) < fuel.repairSkipBelow;
			const float repair = cfg.organRegenPerPulse * glands.health * ProfileOf(glands.material).regen * growth.gland;
			const auto cap = Biometal::ProgressionOf(levels).cap;
			int next = 0;
			for (int threshold : levels.rankAtLevels) {
				if (threshold > live->level && threshold <= cap && (!next || threshold < next))
					next = threshold;
			}
			std::vector<float> result{
				float(live->level), float(live->rank), float(next), live->xp,
				live->level >= cap ? 0.f : Biometal::XpToNext(live->level, levels),
				live->instability, cfg.mutationAt, cfg.catastropheAt * growth.instabilityCap,
				std::max(0.f, live->pressure - .50f) * cfg.thrustInstability,
				dry ? 0.f : repair, dry ? 1.f : 0.f, cfg.enabled ? 1.f : 0.f
			};
			for (const auto& organ : live->organs) result.push_back(organ.health);
			return result;
		}
		if (action == 1 || action == 4 || action == 5) {
			const float cost = .12f - .04f * live->trust;
			if (v.stamina < cost || live->hullPercent < .15f || v.flinch > .6f) return {};
			// Surface bite. Check both reserves before consuming either one.
			if (action == 4) {
				if (ship->IsInSpace(true) || !CMT::Designer::SpendAction(ship,CMT::Designer::Action::Bite,Battery::cost(0.f,true),true)) return {};
				v.stamina -= cost;
				return { Battery::surfaceBite(live->trust,CMT::Designer::Bonus(ship,3)) };
			}
			if (action == 5) {
				const float boost=20.f-3.f*CMT::Designer::Bonus(ship,4);
				if (!CMT::Designer::SpendAction(ship,CMT::Designer::Action::Boost,boost,true)) return {};
			}
			v.stamina -= cost;
		} else if (action == 2 || action == 3) {
			const float meal = action == 2 ? .25f : .15f;
			live->trust = std::min(1.f, live->trust + .16f * std::min(meal, v.hunger));
			v.Feed(meal);
			GrantXpLocked(ship, *live, action == 2 ? 1.f : 3.f);
		}
		return {v.hunger, v.stamina, live->hullPercent, live->trust,
		        float(live->level), live->xp, live->instability, v.flinch};
	}

    void BioImpact(RE::TESObjectREFR* target,float damage,float shieldFactor)
    {
        if(!target || !(damage>0.f) || !(shieldFactor>0.f)) return;
        auto* player=RE::PlayerCharacter::GetSingleton();
        auto* pilot=target->GetSpaceshipPilot();
        if(!player || !pilot || pilot==player || pilot->IsDead() || !pilot->IsHostileToActor(player)) return;
        if(auto* health=ShieldHealthInfo()){
            float maximum=ShieldMaxOf(target,health);
            if(maximum>0){
                float spent=std::min(maximum*ShieldPercentOf(target),damage*shieldFactor);
                WoundShield(target,spent/maximum);
                damage-=spent/shieldFactor;
            }
        }
        const auto* av=RE::ActorValue::GetSingleton();
        if(damage>0 && av && av->health) target->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*av->health,-damage);
    }

	bool GrantGrowth(RE::TESObjectREFR* a_ship, float a_xp)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living) {
			return false;
		}
		const int before = living->level;
		GrantXpLocked(a_ship, *living, a_xp);
		return living->level != before || a_xp > 0.0f;
	}

	float GetAether(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).aether;
	}

	float GetAetherMax(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).aetherMax;
	}

	float GetAetherRegen(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).aetherRegen;
	}

	float GetAetherFill(RE::TESObjectREFR* a_ship)
	{
		const auto snap = Get(a_ship);
		return Aether::Fill(snap.aether, snap.aetherMax);
	}

	bool GrantAether(RE::TESObjectREFR* a_ship, float a_amount)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living) {
			return false;
		}
		SyncAetherCapacity(*living);
		living->aether = std::clamp(living->aether + a_amount, 0.0f, living->aetherMax);
		return true;
	}

	bool WarpDrain(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return false;
		}
		const auto& aetherCfg = AetherCfg();
		if (!aetherCfg.enabled) {
			return true;
		}
		const float cost = std::max(aetherCfg.hopCost, aetherCfg.kickCost);
		const float spent = SpendAetherLocked(*living, cost, 0.92f);
		living->instability = std::min(1.0f, living->instability + aetherCfg.thrustCostInstability * 0.08f);
		return spent > 0.0f;
	}

	std::string GetHullFamily(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).familyId;
	}

	bool SetHullFamily(RE::TESObjectREFR* a_ship, std::string_view a_id)
	{
		if (a_id.empty()) {
			return false;
		}
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living) {
			return false;
		}
		living->familyLine = std::string{ a_id };
		living->familyId.clear();
		SyncHullLocked(a_ship, *living, true);
		return !living->familyId.empty();
	}

	int GetEggStock(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).eggStock;
	}

	int GetEggCapacity(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).eggCapacity;
	}

	float GetHullIntegrity(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).hullIntegrity;
	}

	int GetArmorPlateCount(RE::TESObjectREFR* a_ship)
	{
		if (!ArmorCfg().enabled) {
			return 0;
		}
		const auto snap = Get(a_ship);
		return LiveArmorPlateCount(Transcendence::ArmorLayoutFor(
			Transcendence::ArmorFamilyKey(snap.familyLine, snap.familyId)));
	}

	float GetArmorPlateHealth(RE::TESObjectREFR* a_ship, int a_plate)
	{
		if (a_plate < 0 || a_plate >= static_cast<int>(kArmorPlateCount)) {
			return 0.0f;
		}
		return Get(a_ship).armor[static_cast<std::size_t>(a_plate)].hp;
	}

	std::string GetArmorPlateMaterial(RE::TESObjectREFR* a_ship, int a_plate)
	{
		if (a_plate < 0 || a_plate >= static_cast<int>(kArmorPlateCount)) {
			return {};
		}
		return std::string{ HullMaterialName(Get(a_ship).armor[static_cast<std::size_t>(a_plate)].material) };
	}

	std::string DescribeArmor(RE::TESObjectREFR* a_ship)
	{
		const auto snap = Get(a_ship);
		const auto layout = Transcendence::ArmorLayoutFor(
			Transcendence::ArmorFamilyKey(snap.familyLine, snap.familyId));
		std::string out = std::format(
			"hull={:.0f}% spill={:.0f}%",
			snap.hullIntegrity * 100.0f,
			snap.armorSpillFrac * 100.0f);
		for (std::size_t i = 0; i < kArmorPlateCount; ++i) {
			if (!layout.live[i]) {
				continue;
			}
			const auto& p = snap.armor[i];
			out += std::format(
				" {}={:.0f}% {}",
				ArmorEdgeName(static_cast<ArmorEdge>(i)),
				p.hp * 100.0f,
				HullMaterialName(p.material));
		}
		return out;
	}

	float GetShield(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).shieldPercent;
	}

	bool IsShieldFlickering(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).shieldFlickering;
	}

	bool IsShieldOverloaded(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).shieldOverloaded;
	}

	std::string DescribeShield(RE::TESObjectREFR* a_ship)
	{
		const auto snap = Get(a_ship);
		const auto& mesh = snap.organs[static_cast<std::size_t>(OrganId::Mesh)];
		const char* lobe = mesh.corruption == Corruption::Fractured ? " LOBES" : "";
		const char* leech = mesh.corruption == Corruption::Parasitic ? " LEECH" : "";
		const char* chaos = mesh.corruption == Corruption::Chaotic ? " CHAOS" : "";
		const char* phase = mesh.corruption == Corruption::VoidTouched ||
				mesh.material == HullMaterial::RiftTar ?
			" PHASE" :
			"";
		return std::format(
			"shield={:.0f}% {} {}{}{}{}{}{}{}{}{}{}{}{}{}{}{}",
			snap.shieldPercent * 100.0f,
			HullMaterialLabel(mesh.material),
			CorruptionName(mesh.corruption),
			lobe,
			leech,
			chaos,
			phase,
			snap.shieldId.empty() ? "" : (" " + snap.shieldId),
			HasWild(snap.wildTissue, WildTissue::Halo) ? " HALO" : "",
			HasWild(snap.wildTissue, WildTissue::Siphon) ? " SIPH" : "",
			HasWild(snap.wildTissue, WildTissue::Hypermetabolism) ? " META" : "",
			HasWild(snap.wildTissue, WildTissue::Aegis) ? " AEGIS" : "",
			HasWild(snap.wildTissue, WildTissue::AdaptiveArmor) ? " ADPT" : "",
			HasWild(snap.wildTissue, WildTissue::Engineering) ? " ENG" : "",
			snap.shieldFlickering ? " FLICKER" : "",
			snap.shieldOverloaded ? " OVERLOAD" : "",
			snap.shieldMutating ? " MUT" : "");
	}

	std::string DescribeMutation(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return "no living hull";
		}
		const char* stage = living->mutationLeft <= 0.0f ? "stable" :
			living->mutationLeft >= MutagenCfg().onsetSeconds * 0.7f ? "inject" :
																	  "integrate";
		const auto wild = WildTagString(living->wildTissue);
		return std::format(
			"mutagen id={} kind={} stage={} left={:.1f}s inst={:.0f}% scale={:.2f}{}{} slots={}/{}",
			living->lastMutationId,
			MutagenEditKindName(living->lastEditKind),
			stage,
			living->mutationLeft,
			living->instability * 100.0f,
			EffectiveScaleOf(*living),
			living->adaptiveSize ? " adaptive" : "",
			wild.empty() ? "" : std::format(" wild={}", wild),
			WildCount(living->wildTissue),
			WeaponSlotsOf(*living));
	}

	bool ApplyMutagen(RE::TESObjectREFR* a_ship, int a_mutagenId)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living) {
			return false;
		}
		return ApplyMutagenLocked(a_ship, *living, a_mutagenId);
	}

	std::string DescribePool(RE::TESObjectREFR* a_ship)
	{
		const auto snap = Get(a_ship);
		if (snap.poolOffer.empty()) {
			return std::format(
				"pool empty load={}/{} mutations={}",
				snap.mutationLoad,
				MutationPool::CapacityForLevel(snap.level),
				snap.mutations.size());
		}
		std::string offer;
		for (std::size_t i = 0; i < snap.poolOffer.size(); ++i) {
			if (i != 0) {
				offer += '/';
			}
			offer += std::format("{}:{}", i, snap.poolOffer[i]);
		}
		return std::format(
			"offer={} pick={} load={}/{} n={}",
			offer,
			snap.poolPicked,
			snap.mutationLoad,
			MutationPool::CapacityForLevel(snap.level),
			snap.mutations.size());
	}

	bool PickPoolOffer(RE::TESObjectREFR* a_ship, int a_index)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living || a_index < 0 ||
			static_cast<std::size_t>(a_index) >= living->poolOffer.size()) {
			return false;
		}
		const int id = living->poolOffer[static_cast<std::size_t>(a_index)];
		living->poolPicked = id;
		return ApplyMutagenLocked(a_ship, *living, id);
	}

	int GetMutationLoad(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return 0;
		}
		return MutationLoadOf(*living);
	}

	int GetMutationCapacity(RE::TESObjectREFR* a_ship)
	{
		return MutationPool::CapacityForLevel(Level(a_ship));
	}

	int GetWeaponSlots(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return 0;
		}
		return WeaponSlotsOf(*living);
	}

	float GetWeaponXp(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return 0.0f;
		}
		return living->xpTotal;
	}

	float GetHullScale(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return 1.0f;
		}
		return EffectiveScaleOf(*living);
	}

	bool SetHullScale(RE::TESObjectREFR* a_ship, float a_scale)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living) {
			return false;
		}
		const float scale = a_scale <= 0.05f ? 1.0f : a_scale;
		living->tempScaleMul = 1.0f;
		living->tempScaleLeft = 0.0f;
		CommitHullScale(a_ship, *living, scale, MutagenId::ScaleReset, false);
		living->lastMutationId = -1;
		return true;
	}

	bool PulseHullScale(RE::TESObjectREFR* a_ship, float a_mul, float a_seconds)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living) {
			return false;
		}
		const auto& cfg = ResizeCfg();
		const float mul = a_mul <= 0.05f ? cfg.growthSurgeMul : a_mul;
		const float seconds = a_seconds <= 0.0f ? cfg.growthSurgeSeconds : a_seconds;
		PulseTempScale(a_ship, *living, mul, seconds);
		BeginMutationOnset(
			a_ship,
			*living,
			MutagenEditKind::Scale,
			MutagenId::ScaleGrowthSurge,
			living->organs[static_cast<std::size_t>(OrganId::Mesh)].material);
		return true;
	}

	bool SwallowPrey(RE::TESObjectREFR* ship, RE::TESObjectREFR* target)
	{
		return ship && PlayerPilots(ship) && SWP::VmBridge::Feed(ship, target, false, true);
	}

	void WasteContacts(RE::TESObjectREFR* ship, int ticket, const std::vector<RE::TESObjectREFR*>& hostiles)
	{
		if (!ship) return;
		std::scoped_lock lock(g_mutex);
		auto* live = FindLocked(IdOf(ship));
		if (!live || !live->waste.Matches(ticket) || live->wasteReady) return;
		live->wasteHostiles.clear();
		for (auto* target : hostiles) {
			if (target && target != ship) live->wasteHostiles.insert(IdOf(target));
		}
		live->wasteReady = true;
	}

	// Negative units checks the current request. Completion consumes its token
	// even on an empty pass. A stale VM callback cannot pay twice.
	bool Grazing(RE::TESObjectREFR* ship, int token, int units)
	{
		std::scoped_lock lock(g_mutex);
		auto* live = EnsureLocked(ship, false);
		if (!live || !live->grazing.Active(token)) return false;
		const bool valid = PlayerPilots(ship) && !live->swallowId && SwallowCfg().enabled &&
			Transcendence::ArmorFamilyKey(live->familyLine, live->familyId) == "spaceWhale";
		if (!live->grazing.Check(token, valid, units)) return false;
		if (units == -1) return true;
		const float amount = static_cast<float>(WhaleGrazing::Pass::RewardUnits(units));
		live->swallowCooldown = std::max(live->swallowCooldown, 3.0f);
		AddWaste(*live, 2 * WhaleGrazing::Pass::RewardUnits(units));
		GrantXpLocked(ship, *live, GrowthCfg().xpCast * amount * 0.25f);
		SyncAetherCapacity(*live);
		if (AetherCfg().enabled) live->aether = std::min(live->aetherMax, live->aether + amount);
		ARC::VisualFx::OverlayBurst(ship->GetPosition(), CatalogId(HullMaterial::ArcaneGel), 0.88f);
		ARC::Audio::Play("biometal_pulse", ship->GetPosition(), false);
		REX::INFO("[Biometal] whale {:#x} collected {} mineral units", IdOf(ship), units);
		return true;
	}

	bool FeedStage(RE::TESObjectREFR* ship, RE::TESObjectREFR* target, int stage, bool recover)
	{
		if (!ship || !target) return false;
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(ship, false);
		if (!living) return false;
		if (stage == 0) {
			if (!BeginSwallow(ship, *living, target)) return false;
			living->recoverCrew = recover;
			return true;
		}
		if (!living->swallowPending || living->swallowId != IdOf(target)) return false;
		if (stage == 1) return Edible(ship, target);
		if (stage == 2) CompleteDigest(ship, *living, target);
		else ClearSwallow(*living, SwallowCfg().cooldown);
		return true;
	}

	bool HasSwallow(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).swallowing;
	}

	float GetSwallowLeft(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).swallowLeft;
	}

	std::string DescribeSwallow(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return "no living hull";
		}
		if (living->swallowId == 0) {
			return std::format(
				"maw idle cd={:.1f}s",
				living->swallowCooldown);
		}
		const float need = std::max(0.001f, living->swallowEscapeNeed);
		return std::format(
			"digest={:.1f}s escape={:.0f}% prey={:#x}",
			living->swallowDigestLeft,
			100.0f * living->swallowEscape / need,
			living->swallowId);
	}

	// Papyrus setters specify the desired state. The interactive picker below
	// toggles existing selections, so repeated script calls must not use it.
	bool EditKit(RE::TESObjectREFR* ship, KitEdit edit, std::string_view id)
	{
		using namespace NovaDriftOption;
		if (!Enabled()) return false;
		std::scoped_lock lock(g_mutex);
		auto* live = EnsureLocked(ship, false);
		if (!live) return false;
		const int limit = std::max(MutationLoadOf(*live), MutationPool::CapacityForLevel(live->level));
		const auto kind = Classify(id);
		auto replace = [&](std::string& slot, std::string value) {
			if (slot == value) return true;
			slot.swap(value);
			if (MutationLoadOf(*live) <= limit) return true;
			slot.swap(value);
			return false;
		};
		if (edit == KitEdit::Secondary) {
			if (live->deployingSecondary || !Config::Get().NovaDriftOption().registerMods) return false;
			if (id.empty() || id == "None" || id == "none") return replace(live->secondary, {});
			for (const auto name : { "Companion", "Hardpoint", "Mines", "Brood" }) {
				if (id == name || id == std::string("lw") + name) return replace(live->secondary, name);
			}
			return false;
		}
		if (edit == KitEdit::Chamber) {
			if (kind != Kind::Chamber || !replace(live->chamberId, ResolveAsset(id))) return false;
		} else if (edit == KitEdit::Shield) {
			if (!id.empty() && kind != Kind::Shield) return false;
			if (!replace(live->shieldId, ResolveAsset(id))) return false;
		} else {
			const bool add = edit == KitEdit::Install;
			if (kind == Kind::FireMod) {
				const auto bit = FireBitOf(id);
				if (!bit) return false;
				const auto old = live->fireMods;
				live->fireMods = add ? old | bit : old & ~bit;
				if (MutationLoadOf(*live) > limit) {
					live->fireMods = old;
					return false;
				}
			} else if (kind == Kind::WildMod) {
				const auto mutagen = MutagenOf(id);
				const auto bit = WildBitOf(mutagen);
				if (!bit) return false;
				if (HasWild(live->wildTissue, bit) == add) return true;
				if (add) {
					live->wildTissue |= bit;
					const bool fits = MutationLoadOf(*live) <= limit;
					live->wildTissue &= ~bit;
					if (!fits) return false;
				}
				return ToggleWildTissue(ship, *live, mutagen);
			} else return false;
		}
		live->lastWeaponLabel = DescribeKit(live->chamberId, live->fireMods, live->shieldId);
		return true;
	}

	std::string DescribeDrift(RE::TESObjectREFR* ship)
	{
		const auto snap = Get(ship);
		return std::format("{} wild={} secondary={} cd={:.1f}s load={}/{}",
			NovaDriftOption::DescribeKit(snap.chamberId, snap.fireMods, snap.shieldId),
			WildTagString(snap.wildTissue), snap.secondary.empty() ? "None" : snap.secondary,
			snap.secondaryCooldown, snap.mutationLoad, MutationPool::CapacityForLevel(snap.level));
	}

	// Dispatch devices outside the ship mutex. Prevent recursive fire while
	// a deployment is in progress. Only a successful launch spends aether.
	static constexpr float kSecondaryCost = 6.0f;
	std::string ReserveSecondary(RE::TESObjectREFR* ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* live = EnsureLocked(ship, false);
		if (!live || live->secondary.empty() || live->deployingSecondary ||
			live->secondaryCooldown > 0.0f || live->overloadStun > 0.0f ||
			!NovaDriftOption::Enabled() || !Config::Get().NovaDriftOption().registerMods ||
			(AetherCfg().enabled && live->aether < kSecondaryCost)) return {};
		live->deployingSecondary = true;
		return live->secondary;
	}

	void FinishSecondary(RE::TESObjectREFR* ship, bool deployed)
	{
		std::scoped_lock lock(g_mutex);
		const auto it = g_ships.find(IdOf(ship));
		if (it == g_ships.end() || !it->second.deployingSecondary) return;
		auto& live = it->second;
		live.deployingSecondary = false;
		if (deployed) {
			live.secondaryCooldown = live.secondary == "Mines" ? 6.0f : 12.0f;
			(void)SpendAetherLocked(live, kSecondaryCost, 1.25f * GrowthOf(live).instabilityCap);
		}
	}

	bool EquipLivingOption(RE::TESObjectREFR* a_ship, std::string_view a_id)
	{
		if (!NovaDriftOption::Enabled() || a_id.empty()) {
			return false;
		}
		const auto kind = NovaDriftOption::Classify(a_id);
		if (kind == NovaDriftOption::Kind::Ship) {
			REX::WARN("[NovaDriftOption] ships stay in Transcendence â€” refused {}", a_id);
			return false;
		}

		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living) {
			return false;
		}

		if (kind == NovaDriftOption::Kind::Chamber) {
			if (!Config::Get().NovaDriftOption().registerWeapons) {
				return false;
			}
			living->chamberId = NovaDriftOption::ResolveAsset(a_id);
			if (living->chamberId.empty()) {
				living->chamberId = std::string{ NovaDriftOption::DefaultChamber() };
			}
			living->lastWeaponLabel = NovaDriftOption::DescribeKit(
				living->chamberId,
				living->fireMods,
				living->shieldId);
			BeginMutationOnset(
				a_ship,
				*living,
				MutagenEditKind::Wild,
				-1,
				living->organs[static_cast<std::size_t>(OrganId::Mantle)].material);
			return true;
		}

		if (kind == NovaDriftOption::Kind::FireMod) {
			if (!Config::Get().NovaDriftOption().registerMods) {
				return false;
			}
			const auto bit = NovaDriftOption::FireBitOf(a_id);
			if (bit == 0) {
				return false;
			}
			living->fireMods ^= bit;
			living->lastWeaponLabel = NovaDriftOption::DescribeKit(
				living->chamberId,
				living->fireMods,
				living->shieldId);
			BeginMutationOnset(
				a_ship,
				*living,
				MutagenEditKind::Wild,
				-1,
				living->organs[static_cast<std::size_t>(OrganId::Mantle)].material);
			return true;
		}

		if (kind == NovaDriftOption::Kind::Shield) {
			if (!Config::Get().NovaDriftOption().registerShields) {
				return false;
			}
			const auto asset = NovaDriftOption::ResolveAsset(a_id);
			if (living->shieldId == asset) {
				living->shieldId.clear();
			} else {
				living->shieldId = asset;
			}
			if (living->shieldId.find("Halo") != std::string::npos) {
				living->wildTissue |= WildTissue::Halo;
			}
			if (living->shieldId.find("Siphon") != std::string::npos) {
				living->wildTissue |= WildTissue::Siphon;
			}
			living->lastWeaponLabel = NovaDriftOption::DescribeKit(
				living->chamberId,
				living->fireMods,
				living->shieldId);
			BeginMutationOnset(
				a_ship,
				*living,
				MutagenEditKind::Wild,
				NovaDriftOption::MutagenOf(a_id),
				living->organs[static_cast<std::size_t>(OrganId::Mesh)].material);
			return true;
		}

		if (kind == NovaDriftOption::Kind::WildMod) {
			if (!Config::Get().NovaDriftOption().registerMods) {
				return false;
			}
			const auto mutagen = NovaDriftOption::MutagenOf(a_id);
			if (mutagen < 0) {
				return false;
			}
			return ToggleWildTissue(a_ship, *living, mutagen);
		}

		return false;
	}

	std::int32_t GetWeaponClass(RE::TESObjectREFR* a_ship)
	{
		return static_cast<std::int32_t>(Get(a_ship).weaponClass);
	}

	std::string DescribeWeapon(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return {};
		}
		if (!living->lastWeaponLabel.empty()) {
			return living->lastWeaponLabel;
		}
		return std::string{ WeaponCompiler::ClassName(living->lastClass) };
	}

	std::int32_t GetHexIndex(RE::TESObjectREFR* a_ship)
	{
		return static_cast<std::int32_t>(Get(a_ship).hexIndex);
	}

	float GetHexOffsetX(RE::TESObjectREFR* a_ship)
	{
		const auto hex = WeaponCompiler::ResolveHex(Get(a_ship).hexIndex, CompilerCfg());
		return hex.x;
	}

	float GetHexOffsetY(RE::TESObjectREFR* a_ship)
	{
		const auto hex = WeaponCompiler::ResolveHex(Get(a_ship).hexIndex, CompilerCfg());
		return hex.y;
	}

	float GetHexCooldown(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).hexCooldown;
	}

	bool SetHexIndex(RE::TESObjectREFR* a_ship, std::int32_t a_index)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living) {
			return false;
		}
		if (living->hexCooldown > 0.0f) {
			return false;
		}
		living->hexIndex = static_cast<std::uint32_t>(std::clamp(a_index, 0, 24));
		living->hexCooldown = CompilerCfg().hexCooldown;
		return true;
	}

	bool VentBloom(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living) {
			return false;
		}
		return VentBloomLocked(a_ship, *living);
	}

	bool VentRift(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living) {
			return false;
		}
		return VentRiftLocked(a_ship, *living);
	}

	bool ShouldVent(RE::TESObjectREFR* a_ship)
	{
		return Get(a_ship).instability >= OrgansCfg().mutationAt * 0.85f;
	}

	float GetVentCooldown(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		if (!living) {
			return 0.0f;
		}
		return std::max(living->bloomCooldown, living->riftVentCooldown);
	}

	std::string PreviewWeapon(RE::TESObjectREFR* a_ship, std::string_view a_editorID)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, false);
		WeaponCompiler::Input in{};
		in.editorID = a_editorID;
		in.school = Magitech::SchoolOfEditorID(a_editorID);
		in.rank = living ? living->rank : 1;
		in.hexIndex = living ? living->hexIndex : 12u;
		in.activeCompiles = living ? living->activeCompiles : 0.0f;
		in.grid = WeaponCompiler::ReadLiveGrid();
		return WeaponCompiler::Compile(in, CompilerCfg()).label;
	}

	bool PulseKick(RE::TESObjectREFR* a_ship)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ship, true);
		if (!living || !a_ship) {
			return false;
		}
		const auto& cfg = OrgansCfg();
		const float instCeil = cfg.catastropheAt * GrowthOf(*living).instabilityCap + 0.25f;
		const float kickCost = Aether::ThrustCost(Aether::SpendKind::Kick, 1.0f, living->instability, AetherCfg());
		if (AetherCfg().enabled && living->aether < kickCost * 0.50f) {
			return false;
		}
		(void)SpendAetherLocked(*living, kickCost, instCeil);
		const float kick = cfg.thrustKick * ThrustOf(*living, cfg);
		const auto mat = CatalogId(living->organs[static_cast<std::size_t>(OrganId::Heart)].material);
		return KickAlongLook(a_ship, kick, mat, false);
	}

	void NoteHostile(RE::TESObjectREFR* a_ourShip, RE::TESObjectREFR* a_target)
	{
		std::scoped_lock lock(g_mutex);
		auto* living = EnsureLocked(a_ourShip, false);
		auto* prey = ShipOf(a_target);
		if (!living || !prey) {
			return;
		}
		ObservePrey(a_ourShip, *living, prey);
	}
}
