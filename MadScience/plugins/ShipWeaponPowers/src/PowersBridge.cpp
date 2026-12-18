#include "PowersBridge.h"

#include "Config.h"
#include "Mutagens.h"
#include "SpellScaling.h"
#include "ShipEntity.h"
#include "VmBridge.h"

#include "Device.h"
#include "DualCast.h"
#include "MaterialFx.h"
#include "Targeting.h"
#include "VisualFx.h"
#include "Vortex.h"

#include "Magitech/Schools.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace SWP::PowersBridge
{
	namespace
	{
		[[nodiscard]] std::uint32_t ResolveMaterial(const WeaponBinding& a_binding)
		{
			if (!a_binding.material.empty()) {
				if (const auto id = FLP::Catalog::Lookup(a_binding.material)) {
					return *id;
				}
			}
			auto school = a_binding.school;
			if (school == School::Unknown && !a_binding.powerEditorID.empty()) {
				school = Magitech::SchoolOfEditorID(a_binding.powerEditorID);
			}
			const auto name = Magitech::DefaultMaterialName(school);
			if (const auto id = FLP::Catalog::Lookup(name)) {
				return *id;
			}
			return static_cast<std::uint32_t>(FLP::Emit::Material::Gel);
		}

		void SplashHit(const FireEvent& a_event, const WeaponBinding& a_binding, const PowerParams& a_params)
		{
			if (!a_event.target) {
				return;
			}
			const auto mat = a_params.material != 0 ? a_params.material : ResolveMaterial(a_binding);
			auto pos = a_event.target->GetPosition();
			pos.x += a_params.hexOffsetX;
			pos.y += a_params.hexOffsetY;
			const float energy = std::max(a_params.damage, 20.0f) * std::max(0.50f, a_params.projectileVelMul);
			const float radius = std::max(a_params.radius, 40.0f);
			ARC::MaterialFx::EmitDebris(pos, mat, std::clamp(energy / 120.0f, 0.35f, 1.8f));
			ARC::MaterialFx::HitWorld(pos, mat, radius, energy);
			ARC::MaterialFx::AfterBreak(
				a_event.pilot,
				pos,
				a_params.overlayMat != 0 ? a_params.overlayMat : mat,
				energy,
				a_params.voidPhase ? std::max(a_params.instability, 0.55f) : 0.15f);
			if (a_params.voidPhase) {
				ARC::VisualFx::OverlayBurst(pos, mat, 0.70f + a_params.instability * 0.40f);
			}
		}

		[[nodiscard]] RE::NiPoint3 FacingOf(RE::Actor* a_caster)
		{
			if (!a_caster) {
				return { 0.0f, 1.0f, 0.0f };
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			RE::NiPoint3 dir{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			if (dir.Unitize() <= 0.0f) {
				return { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] std::uint64_t WildBitsOf(const FireEvent& a_event)
		{
			if (!a_event.shipRef) {
				return 0;
			}
			return ShipEntity::Get(a_event.shipRef).wildTissue;
		}

		bool SpawnGyre(const FireEvent& a_event, RE::SpellItem* a_spell, const PowerParams& a_params)
		{
			auto p = ARC::Vortex::Defaults();
			if (a_params.radius > 1.0f) {
				p.outerRadius = a_params.radius;
			}
			p.innerRadius = (std::max)(24.0f, p.outerRadius * 0.30f);
			if (a_params.duration > 0.0f) {
				p.lifetime = a_params.duration;
			}
			p.damage = a_params.damage;
			p.material = a_params.overlayMat ? a_params.overlayMat : a_params.material;
			p.extraHexes = a_params.extraHexes;
			const float hex = static_cast<float>(a_params.extraHexes);
			p.lifetime = (std::max)(0.40f, p.lifetime / (1.0f + 0.15f * hex));
			p.boltInterval = (std::max)(0.18f, 0.55f / (1.0f + 0.35f * hex));
			p.travelSpeed *= (std::max)(0.25f, a_params.projectileVelMul);
			if (a_params.voidPhase) {
				p.flags |= static_cast<std::uint32_t>(ARC::Vortex::Flag::VoidTouched);
			}
			if (a_params.parasitic) {
				p.flags |= static_cast<std::uint32_t>(ARC::Vortex::Flag::Parasitic);
			}
			if (a_params.surge) {
				p.flags |= static_cast<std::uint32_t>(ARC::Vortex::Flag::Chaotic);
			}
			if (a_params.extraHexes >= 2) {
				p.flags |= static_cast<std::uint32_t>(ARC::Vortex::Flag::Fractured);
			}

			RE::NiPoint3 dest = a_event.pilot->GetPosition();
			if (a_event.target) {
				dest = a_event.target->GetPosition();
				dest.x += a_params.hexOffsetX * 80.0f;
				dest.y += a_params.hexOffsetY * 80.0f;
			} else if (auto* prey = ARC::Targeting::CombatTarget(a_event.pilot)) {
				dest = prey->GetPosition();
			} else {
				dest = dest + FacingOf(a_event.pilot) * 180.0f;
			}
			auto origin = a_event.pilot->GetPosition();
			auto dir = dest - origin;
			RE::NiPoint3 pos = dest;
			if (dir.Unitize() > 0.0f) {
				p.velocity = dir * p.travelSpeed;
				pos = origin + dir * 140.0f;
				pos.z += 40.0f;
			}
			return ARC::Vortex::Spawn(a_event.pilot, a_spell, pos, p);
		}

		bool SpawnHexMines(const FireEvent& a_event, RE::SpellItem* a_spell, const PowerParams& a_params)
		{
			ARC::Device::MineParams p;
			p.radius = (std::max)(48.0f, a_params.radius);
			p.armDelay = 0.70f;
			p.lifetime = (std::max)(4.0f, a_params.duration > 0.0f ? a_params.duration : 12.0f);
			p.energy = (std::max)(20.0f, a_params.damage);
			p.damage = p.energy;
			p.throwSpeed = 420.0f * (std::max)(0.25f, a_params.projectileVelMul);
			p.triggerMul = a_params.mineImpactOnly ? 0.85f : 1.15f;
			p.extraHexes = a_params.extraHexes;
			p.material = a_params.overlayMat ? a_params.overlayMat : a_params.material;
			if (HasWild(WildBitsOf(a_event), WildTissue::MineSpecialist)) {
				p.damage *= 1.35f;
				p.energy = p.damage;
				p.radius *= 1.30f;
				p.lifetime *= 1.25f;
			}
			if (a_params.voidPhase) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::MineFlag::VoidTouched);
			}
			if (a_params.parasitic) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::MineFlag::Parasitic);
			}
			if (a_params.surge) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::MineFlag::Chaotic);
			}
			if (a_params.mineImpactOnly) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::MineFlag::ImpactOnly);
			}
			if (a_params.mineSticky) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::MineFlag::Magnetic);
			}
			if (a_params.extraHexes >= 4) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::MineFlag::Fractured);
			}

			RE::NiPoint3 dest = a_event.pilot->GetPosition();
			if (a_event.target) {
				dest = a_event.target->GetPosition();
				dest.x += a_params.hexOffsetX * 80.0f;
				dest.y += a_params.hexOffsetY * 80.0f;
			} else if (auto* prey = ARC::Targeting::CombatTarget(a_event.pilot)) {
				dest = prey->GetPosition();
			} else {
				dest = dest + FacingOf(a_event.pilot) * 280.0f;
			}
			auto origin = a_event.pilot->GetPosition();
			auto dir = dest - origin;
			if (dir.Unitize() <= 0.0f) {
				dir = FacingOf(a_event.pilot);
			}
			static std::uint32_t s_fan = 0;
			const float ang = (0.42f * static_cast<float>(s_fan++ % 6)) - 0.84f;
			RE::NiPoint3 right{ -dir.y, dir.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			dir = dir + (right * std::sin(ang) * 0.22f);
			if (dir.Unitize() > 0.0f) {
				p.velocity = dir * p.throwSpeed;
				p.velocity.z += 70.0f;
			}
			auto pos = origin + (dir * 90.0f);
			pos.z += 24.0f;
			return ARC::Device::SpawnMine(a_event.pilot, a_spell, pos, p);
		}

		bool SpawnCompanion(const FireEvent& a_event, RE::SpellItem* a_spell, const PowerParams& a_params)
		{
			// Base numbers come from ArcaneConduit.ini [Device] fAlly* (same
			// values as the old literals by default); the weapon's own
			// stats scale them.
			const auto&             dev = ARC::Config::Get();
			ARC::Device::AllyParams p;
			p.radius = (std::max)(dev.DeviceAllyRadius() * (320.0f / 520.0f), a_params.radius * 6.0f);
			p.armDelay = dev.DeviceAllyArm();
			p.lifetime = (std::max)(14.0f, a_params.duration > 0.0f ? a_params.duration * 3.20f : dev.DeviceAllyDuration());
			p.energy = (std::max)(16.0f, a_params.damage * 0.55f);
			p.damage = p.energy;
			p.speed = dev.DeviceAllySpeed() * (std::max)(0.35f, a_params.projectileVelMul);
			p.tickInterval = dev.DeviceAllyTick();
			p.hold = dev.DeviceAllyHold();
			p.volley = a_params.allyInterceptor ? 2u : 1u;
			p.material = a_params.overlayMat ? a_params.overlayMat : a_params.material;
			if (HasWild(WildBitsOf(a_event), WildTissue::AllySpecialist)) {
				p.damage *= 1.25f;
				p.energy = p.damage;
				p.speed *= 1.20f;
				p.lifetime *= 1.15f;
			}
			if (a_params.allyGuardian) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::AllyFlag::Guardian);
			}
			if (a_params.allyInterceptor) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::AllyFlag::Interceptor);
			}
			if (a_params.voidPhase) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::AllyFlag::VoidTouched);
			}
			if (a_params.parasitic) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::AllyFlag::Parasitic);
			}
			if (a_params.surge) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::AllyFlag::Chaotic);
			}

			auto origin = a_event.pilot->GetPosition();
			auto forward = FacingOf(a_event.pilot);
			RE::NiPoint3 right{ -forward.y, forward.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			static std::uint32_t s_fan = 0;
			const float side = ((s_fan++ % 2) == 0) ? 1.0f : -1.0f;
			p.offset = { p.hold, 110.0f * side, 0.0f };
			p.offset.x += a_params.hexOffsetY * 40.0f;
			p.offset.y += a_params.hexOffsetX * 50.0f;
			auto pos = origin + (forward * 70.0f) + (right * (90.0f * side));
			pos.z += 40.0f;
			return ARC::Device::SpawnAlly(a_event.pilot, a_spell, pos, p);
		}

		bool SpawnHardpoint(const FireEvent& a_event, RE::SpellItem* a_spell, const PowerParams& a_params)
		{
			const auto before = ARC::Device::CountTurret(a_event.pilot);
			if (ARC::DualCast::FusionRequested() && before > 0) {
				return ARC::Device::RecallTurret(a_event.pilot);
			}

			ARC::Device::TurretParams p;
			p.radius = (std::max)(280.0f, a_params.radius * 8.0f);
			p.armDelay = 8.0f;
			p.lifetime = 0.0f;
			p.energy = (std::max)(40.0f, a_params.damage * 0.42f);
			p.damage = p.energy;
			p.tickInterval = 1.10f;
			p.volley = a_params.turretMissile ? 6u : 4u;
			p.material = a_params.overlayMat ? a_params.overlayMat : a_params.material;
			if (HasWild(WildBitsOf(a_event), WildTissue::TurretSpecialist)) {
				p.damage *= 1.30f;
				p.energy = p.damage;
				p.tickInterval = (std::max)(0.55f, p.tickInterval * 0.80f);
				p.radius *= 1.20f;
			}
			if (a_params.turretPoint) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::TurretFlag::PointDefense);
			}
			if (a_params.turretMissile) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::TurretFlag::WarMachine);
			}
			if (a_params.turretIntercept) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::TurretFlag::Intercept);
			}
			if (a_params.voidPhase) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::TurretFlag::VoidTouched);
			}
			if (a_params.parasitic) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::TurretFlag::Parasitic);
			}
			if (a_params.surge) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::TurretFlag::Chaotic);
			}

			RE::NiPoint3 dest = a_event.pilot->GetPosition();
			if (a_event.target) {
				dest = a_event.target->GetPosition();
			} else if (auto* prey = ARC::Targeting::CombatTarget(a_event.pilot)) {
				dest = prey->GetPosition();
			} else {
				dest = dest + FacingOf(a_event.pilot) * 220.0f;
			}
			auto origin = a_event.pilot->GetPosition();
			auto dir = dest - origin;
			if (dir.Unitize() <= 0.0f) {
				dir = FacingOf(a_event.pilot);
			}
			static std::uint32_t s_fan = 0;
			const float ang = (0.55f * static_cast<float>(s_fan++ % 5)) - 1.10f;
			RE::NiPoint3 right{ -dir.y, dir.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			auto pos = origin + (dir * 160.0f) + (right * (std::sin(ang) * 90.0f));
			pos.x += a_params.hexOffsetX * 70.0f;
			pos.y += a_params.hexOffsetY * 70.0f;
			pos.z += 36.0f;
			const bool ok = ARC::Device::SpawnTurret(a_event.pilot, a_spell, pos, p);
			if (!ok && ARC::Device::CountTurret(a_event.pilot) > 0) {
				return true;
			}
			return ok;
		}

		bool SpawnBrood(const FireEvent& a_event, RE::SpellItem* a_spell, const PowerParams& a_params)
		{
			const auto before = ARC::Device::CountBrood(a_event.pilot);
			if (ARC::DualCast::FusionRequested() && before > 0) {
				return ARC::Device::RecallBrood(a_event.pilot);
			}

			// Base numbers from ArcaneConduit.ini [Device] fBrood* (defaults
			// equal the old literals).
			const auto&              dev = ARC::Config::Get();
			ARC::Device::BroodParams p;
			p.radius = (std::max)(dev.DeviceBroodRadius() * (160.0f / 480.0f), a_params.radius * 6.0f);
			p.armDelay = dev.DeviceBroodArm();
			p.lifetime = dev.DeviceBroodDuration();
			p.energy = (std::max)(dev.DeviceBroodEnergy(), a_params.damage * 0.28f);
			p.damage = p.energy;
			p.speed = dev.DeviceBroodSpeed() * (std::max)(0.35f, a_params.projectileVelMul);
			p.tickInterval = dev.DeviceBroodTick();
			p.orbit = dev.DeviceBroodOrbit();
			p.volley = 1;
			p.material = a_params.overlayMat ? a_params.overlayMat : a_params.material;
			if (HasWild(WildBitsOf(a_event), WildTissue::DroneSpecialist)) {
				p.damage *= 1.30f;
				p.energy = p.damage;
				p.speed *= 1.25f;
				p.orbit *= 1.20f;
			}
			if (a_params.broodAssault) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::BroodFlag::Assault);
			}
			if (a_params.broodGuard) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::BroodFlag::Guard);
			}
			if (a_params.broodPredator) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::BroodFlag::Predator);
			}
			if (a_params.broodPulse) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::BroodFlag::Pulse);
			}
			if (a_params.voidPhase) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::BroodFlag::VoidTouched);
			}
			if (a_params.parasitic) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::BroodFlag::Parasitic);
			}
			if (a_params.surge) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::BroodFlag::Chaotic);
			}

			auto origin = a_event.pilot->GetPosition();
			auto forward = FacingOf(a_event.pilot);
			RE::NiPoint3 right{ -forward.y, forward.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			static std::uint32_t s_fan = 0;
			const float phase = (6.2831853f * static_cast<float>(s_fan++ % 8)) / 8.0f;
			p.phase = phase;
			p.orbit += a_params.hexOffsetY * 18.0f;
			auto pos = origin + (right * (std::cos(phase) * 90.0f)) +
				(forward * (std::sin(phase) * 55.0f));
			pos.x += a_params.hexOffsetX * 40.0f;
			pos.y += a_params.hexOffsetY * 40.0f;
			pos.z += 40.0f;
			const bool ok = ARC::Device::SpawnBrood(a_event.pilot, a_spell, pos, p);
			if (ok && a_params.broodRocket && before == 0 && a_event.shipRef) {
				ShipEntity::WarpDrain(a_event.shipRef);
			}
			if (!ok && ARC::Device::CountBrood(a_event.pilot) > 0) {
				return true;
			}
			return ok;
		}

		bool SpawnDemolition(const FireEvent& a_event, RE::SpellItem* a_spell, const PowerParams& a_params)
		{
			const auto before = ARC::Device::CountSphere(a_event.pilot);
			if (ARC::DualCast::FusionRequested() && before > 0) {
				return ARC::Device::RecallSphere(a_event.pilot);
			}

			ARC::Device::SphereParams p;
			p.radius = (std::max)(160.0f, a_params.radius * 4.0f);
			p.armDelay = 10.0f;
			p.energy = (std::max)(80.0f, a_params.damage * 0.85f);
			p.damage = p.energy;
			p.maxCharges = (std::max)(1u, a_params.sphereCharges);
			p.extraHexes = 0;
			p.material = a_params.overlayMat ? a_params.overlayMat : a_params.material;
			if (a_params.voidPhase) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::MineFlag::VoidTouched);
			}
			if (a_params.parasitic) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::MineFlag::Parasitic);
			}
			if (a_params.surge) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::MineFlag::Chaotic);
			}
			if (a_params.extraHexes >= 4 || a_params.sphereCharges >= 6) {
				p.flags |= static_cast<std::uint32_t>(ARC::Device::MineFlag::Fractured);
			}

			auto origin = a_event.pilot->GetPosition();
			auto forward = FacingOf(a_event.pilot);
			auto pos = origin + (forward * 140.0f);
			pos.x += a_params.hexOffsetX * 50.0f;
			pos.y += a_params.hexOffsetY * 50.0f;
			pos.z += 36.0f;
			const bool ok = ARC::Device::SpawnSphere(a_event.pilot, a_spell, pos, p);
			if (!ok && ARC::Device::CountSphere(a_event.pilot) > 0) {
				return true;
			}
			return ok;
		}
	}

	bool CastWeaponPower(const FireEvent& a_event, const WeaponBinding& a_binding, const PowerParams& a_params)
	{
		if (!a_event.pilot) {
			REX::WARN("[PowersBridge] no pilot resolved; skipping cast.");
			return false;
		}

		const auto powerFormID = a_binding.powerFormID;
		auto* power = powerFormID != 0 ? SFCF::Forms::ByFormID(powerFormID) : nullptr;
		if (!power) {
			REX::WARN("[PowersBridge] power {:#x} not found (wrong id or ArcaneConduit.esm not loaded).", powerFormID);
			return false;
		}

		auto* spell = power->As<RE::SpellItem>();
		if (!spell) {
			REX::WARN("[PowersBridge] form {:#x} is not a spell/power.", powerFormID);
			return false;
		}

		REX::INFO(
			"[PowersBridge] casting {:#x} | dmg={:.1f} radius={:.1f} dur={:.1f}",
			powerFormID, a_params.damage, a_params.radius, a_params.duration);

		PowerParams params = a_params;
		const bool anyDeploy =
			params.gravityField || params.deploySphere || params.deployMine ||
			params.deployAlly || params.deployTurret || params.deployBrood;
		if (!anyDeploy) {
			const char* eid = spell->GetFormEditorID();
			const std::string_view id = eid ? eid : "";
			const auto has = [&](std::string_view a_needle) {
				if (id.empty() || a_needle.empty()) {
					return false;
				}
				return id.find(a_needle) != std::string_view::npos;
			};
			if (spell->HasKeywordString(ARC::Targeting::kGyreKeyword) || has("Gyre")) {
				params.gravityField = true;
			} else if (has("Beacon") || has("Demolition") || has("Sphere")) {
				params.deploySphere = true;
			} else if (spell->HasKeywordString(ARC::Targeting::kMineKeyword) || has("Mine")) {
				params.deployMine = true;
			} else if (has("Ally") || has("Companion")) {
				params.deployAlly = true;
			} else if (spell->HasKeywordString(ARC::Targeting::kTurretKeyword) || has("Turret") || has("Hardpoint")) {
				params.deployTurret = true;
			} else if (spell->HasKeywordString(ARC::Targeting::kDroneKeyword) || has("Brood") || has("Drone")) {
				params.deployBrood = true;
			}
		}
		if (params.deployBrood) {
			if (!params.broodAssault && !params.broodGuard && !params.broodPredator && !params.broodPulse) {
				params.broodAssault = true;
			}
			if (params.extraHexes >= 2) {
				params.broodRocket = true;
			}
		}
		if (params.sphereCharges < 1) {
			params.sphereCharges = 1u + params.extraHexes;
		}

		if (params.gravityField) {
			const bool ok = SpawnGyre(a_event, spell, params);
			if (ok) {
				SplashHit(a_event, a_binding, params);
			}
			return ok;
		}

		if (params.deploySphere) {
			const bool ok = SpawnDemolition(a_event, spell, params);
			if (ok) {
				SplashHit(a_event, a_binding, params);
			}
			return ok;
		}

		if (params.deployMine) {
			const bool ok = SpawnHexMines(a_event, spell, params);
			if (ok) {
				SplashHit(a_event, a_binding, params);
			}
			return ok;
		}

		if (params.deployAlly) {
			const bool ok = SpawnCompanion(a_event, spell, params);
			if (ok) {
				SplashHit(a_event, a_binding, params);
			}
			return ok;
		}

		if (params.deployTurret) {
			const bool ok = SpawnHardpoint(a_event, spell, params);
			if (ok) {
				SplashHit(a_event, a_binding, params);
			}
			return ok;
		}

		if (params.deployBrood) {
			const bool ok = SpawnBrood(a_event, spell, params);
			if (ok) {
				SplashHit(a_event, a_binding, params);
			}
			return ok;
		}

		const auto& scalingCfg = Config::Get().Scaling();
		SpellScaling::ScopedMagnitudes magnitudes(spell, params, scalingCfg);

		const bool ok = VmBridge::CastShipPower(a_event.pilot, spell, a_event.target);
		if (ok) {
			SplashHit(a_event, a_binding, params);
		}
		return ok;
	}
}
