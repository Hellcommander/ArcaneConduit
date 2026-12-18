#include "FluidApi.h"

#include "DepthHook.h"
#include "Dip.h"
#include "EmitQueue.h"
#include "Magic.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"
#include "OccupancyVolume.h"
#include "ParticleSim.h"

#include "RE/A/Actor.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSScriptUtil.h"
#include "RE/G/GameVM.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

namespace FLP
{
	namespace
	{
		constexpr auto kScript = "flp_fluid";
		constexpr auto kBreak = "flp_break";

		[[nodiscard]] std::string_view SegName(const RE::BSFixedString& a_name)
		{
			return a_name.c_str() ? a_name.c_str() : "";
		}

		[[nodiscard]] std::uint32_t Mat(std::int32_t a_material) noexcept
		{
			return static_cast<std::uint32_t>(a_material < 0 ? 0 : a_material);
		}

		bool NativeIsReady(std::monostate)
		{
			return Occupancy::Ready() && Particles::Ready() && DepthHook::HasDepth();
		}

		bool NativeIsMorphReady(std::monostate)
		{
			return Morph::Ready();
		}

		std::int32_t NativeSplash(std::monostate, RE::TESObjectREFR* a_origin, std::int32_t a_material, std::int32_t a_count, float a_speed)
		{
			if (!a_origin || a_count <= 0) {
				return 0;
			}
			return static_cast<std::int32_t>(Emit::SplashFrom(a_origin, Mat(a_material), static_cast<std::uint32_t>(a_count), a_speed));
		}

		std::int32_t NativeSplashAt(std::monostate, float a_x, float a_y, float a_z, std::int32_t a_material, std::int32_t a_count, float a_speed)
		{
			if (a_count <= 0) {
				return 0;
			}
			return static_cast<std::int32_t>(Emit::SplashAt(a_x, a_y, a_z, Mat(a_material), static_cast<std::uint32_t>(a_count), a_speed));
		}

		// Flames burning a_fuel (material id): embers that take the fuel's
		// flame colour (sodium yellow, copper green, magnesium white).
		std::int32_t NativeFlameAt(std::monostate, float a_x, float a_y, float a_z, std::int32_t a_fuel, std::int32_t a_count, float a_speed)
		{
			if (a_count <= 0) {
				return 0;
			}
			Emit::FuelScope fuel(a_fuel > 0 ? static_cast<std::uint32_t>(a_fuel) : 0u);
			return static_cast<std::int32_t>(Emit::SplashAt(
				a_x, a_y, a_z, static_cast<std::uint32_t>(Emit::Material::Ember), static_cast<std::uint32_t>(a_count), a_speed));
		}

		std::int32_t NativeDetonateAt(std::monostate, float a_x, float a_y, float a_z, RE::BSFixedString a_recipe)
		{
			return Magic::DetonateAt(a_x, a_y, a_z, SegName(a_recipe));
		}

		bool NativeDip(std::monostate, RE::Actor* a_actor, RE::BSFixedString a_recipe, std::int32_t a_charges)
		{
			return Dip::Coat(a_actor, SegName(a_recipe), a_charges);
		}

		bool NativeDipAlchemy(std::monostate, RE::Actor* a_actor, RE::TESForm* a_alch, std::int32_t a_charges)
		{
			return Dip::CoatAlchemy(a_actor, a_alch, a_charges);
		}

		void NativeClearDip(std::monostate, RE::Actor* a_actor)
		{
			Dip::Clear(a_actor);
		}

		std::int32_t NativeDipCharges(std::monostate, RE::Actor* a_actor)
		{
			return Dip::Charges(a_actor);
		}

		RE::BSFixedString NativeDipRecipe(std::monostate, RE::Actor* a_actor)
		{
			const auto key = Dip::Recipe(a_actor);
			return RE::BSFixedString{ key.c_str() };
		}

		std::int32_t NativeEmit(
			std::monostate,
			RE::TESObjectREFR* a_origin,
			float              a_dx,
			float              a_dy,
			float              a_dz,
			std::int32_t       a_material,
			std::int32_t       a_count,
			float              a_speed)
		{
			if (!a_origin || a_count <= 0) {
				return 0;
			}
			const auto p = a_origin->GetPosition();
			return static_cast<std::int32_t>(Emit::EmitAt(
				p.x, p.y, p.z, a_dx, a_dy, a_dz, Mat(a_material), static_cast<std::uint32_t>(a_count), a_speed));
		}

		std::int32_t NativeStreamFromActor(
			std::monostate,
			RE::TESObjectREFR* a_who,
			std::int32_t       a_material,
			std::int32_t       a_count,
			float              a_speed)
		{
			if (!a_who || a_count <= 0) {
				return 0;
			}
			return static_cast<std::int32_t>(Emit::StreamFromActor(
				a_who, Mat(a_material), static_cast<std::uint32_t>(a_count), a_speed, false));
		}

		std::int32_t NativeStreamFromBehind(
			std::monostate,
			RE::TESObjectREFR* a_who,
			std::int32_t       a_material,
			std::int32_t       a_count,
			float              a_speed)
		{
			if (!a_who || a_count <= 0) {
				return 0;
			}
			return static_cast<std::int32_t>(Emit::StreamFromActor(
				a_who, Mat(a_material), static_cast<std::uint32_t>(a_count), a_speed, true));
		}

		std::int32_t NativeStreamToward(
			std::monostate,
			RE::TESObjectREFR* a_from,
			RE::TESObjectREFR* a_toward,
			std::int32_t       a_material,
			std::int32_t       a_count,
			float              a_speed)
		{
			if (!a_from || a_count <= 0) {
				return 0;
			}
			return static_cast<std::int32_t>(Emit::StreamToward(
				a_from, a_toward, Mat(a_material), static_cast<std::uint32_t>(a_count), a_speed));
		}

		void NativeClearAll(std::monostate)
		{
			Particles::Clear();
			Particles::ClearHydroForces();
			Particles::ClearTanks();
		}

		// Invisible tank that holds liquid in (tests, pools). Radius 0 removes it.
		void NativeSetTank(std::monostate, std::int32_t a_id, float a_x, float a_y, float a_floorZ, float a_radius, float a_height)
		{
			Particles::SetTank(static_cast<std::uint32_t>(a_id), a_x, a_y, a_floorZ, a_radius, a_height);
		}

		// Waste and other permanent particles stay until cleaned up: these
		// remove matching particles in a sphere (aiMaterial -1 = every material).
		void NativeCleanUp(std::monostate, float a_x, float a_y, float a_z, float a_radius, std::int32_t a_material)
		{
			if (a_radius <= 0.0f) {
				return;
			}
			Particles::CullSphere(a_x, a_y, a_z, a_radius, a_material < 0 ? 0xFFFFFFFFu : static_cast<std::uint32_t>(a_material));
		}

		void NativeCleanUpAround(std::monostate, RE::TESObjectREFR* a_ref, float a_radius, std::int32_t a_material)
		{
			if (!a_ref || a_radius <= 0.0f) {
				return;
			}
			const auto p = a_ref->GetPosition();
			Particles::CullSphere(p.x, p.y, p.z, a_radius, a_material < 0 ? 0xFFFFFFFFu : static_cast<std::uint32_t>(a_material));
		}

		std::int32_t NativeHydroJet(
			std::monostate,
			float        a_x,
			float        a_y,
			float        a_z,
			float        a_dx,
			float        a_dy,
			float        a_dz,
			std::int32_t a_material,
			std::int32_t a_count,
			float        a_speed)
		{
			if (a_count <= 0) {
				return 0;
			}
			const auto spawned = Emit::EmitAt(
				a_x, a_y, a_z, a_dx, a_dy, a_dz, Mat(a_material), static_cast<std::uint32_t>(a_count), a_speed);
			Particles::HydroForce f;
			f.x = a_x;
			f.y = a_y;
			f.z = a_z;
			f.radius = 180.0f;
			f.dx = a_dx;
			f.dy = a_dy;
			f.dz = a_dz;
			f.strength = a_speed > 0.0f ? a_speed : 8.0f;
			f.kind = 1;
			Particles::SetHydroForces(&f, 1);
			return static_cast<std::int32_t>(spawned);
		}

		std::int32_t NativeHydroGeyser(
			std::monostate, float a_x, float a_y, float a_z, std::int32_t a_material, std::int32_t a_count)
		{
			if (a_count <= 0) {
				return 0;
			}
			const auto n = static_cast<std::uint32_t>(a_count);
			const auto mat = Mat(a_material);
			auto spawned = Emit::EmitAt(a_x, a_y, a_z, 0.0f, 0.0f, 1.0f, mat, n, 4.2f);
			spawned += Emit::SplashAt(a_x, a_y, a_z, mat, n / 2, 2.4f);
			Particles::HydroForce f;
			f.x = a_x;
			f.y = a_y;
			f.z = a_z;
			f.radius = 180.0f;
			f.dz = 1.0f;
			f.strength = 28.0f;
			f.kind = 3;
			Particles::SetHydroForces(&f, 1);
			return static_cast<std::int32_t>(spawned);
		}

		std::int32_t NativeHydroWave(
			std::monostate,
			float        a_x,
			float        a_y,
			float        a_z,
			float        a_dx,
			float        a_dy,
			float        a_dz,
			std::int32_t a_material,
			std::int32_t a_count)
		{
			if (a_count <= 0) {
				return 0;
			}
			const auto spawned = Emit::EmitAt(
				a_x, a_y, a_z, a_dx, a_dy, a_dz, Mat(a_material), static_cast<std::uint32_t>(a_count), 3.4f);
			Particles::HydroForce f;
			f.x = a_x;
			f.y = a_y;
			f.z = a_z;
			f.radius = 420.0f;
			f.dx = a_dx;
			f.dy = a_dy;
			f.dz = a_dz;
			f.strength = 36.0f;
			f.kind = 2;
			Particles::SetHydroForces(&f, 1);
			return static_cast<std::int32_t>(spawned);
		}

		void NativeHydroVortex(
			std::monostate,
			float a_x,
			float a_y,
			float a_z,
			float a_radius,
			float a_pull,
			float a_spin,
			float a_lift)
		{
			Particles::HydroForce f;
			f.x = a_x;
			f.y = a_y;
			f.z = a_z;
			f.radius = a_radius;
			f.dx = a_spin;
			f.dz = a_lift;
			f.strength = a_pull;
			f.kind = 5;
			Particles::SetHydroForces(&f, 1);
		}

		void NativeHydroFreeze(std::monostate, float a_x, float a_y, float a_z, float a_radius)
		{
			const auto water = static_cast<std::uint32_t>(Emit::Material::Water);
			const auto ice = Catalog::PhaseSibling(water, "ice");
			Particles::ConvertSphere(a_x, a_y, a_z, a_radius, water, ice ? ice : 8u, 96);
		}

		void NativeHydroBoil(std::monostate, float a_x, float a_y, float a_z, float a_radius)
		{
			const auto water = static_cast<std::uint32_t>(Emit::Material::Water);
			const auto mist = Catalog::PhaseSibling(water, "mist");
			Particles::ConvertSphere(a_x, a_y, a_z, a_radius, water, mist ? mist : 18u, 120);
		}

		std::int32_t NativeHydroFog(std::monostate, float a_x, float a_y, float a_z, std::int32_t a_count)
		{
			if (a_count <= 0) {
				return 0;
			}
			return static_cast<std::int32_t>(Emit::SplashAt(
				a_x, a_y, a_z, static_cast<std::uint32_t>(Emit::Material::Mist),
				static_cast<std::uint32_t>(a_count), 1.1f));
		}

		void NativeHydroClearForces(std::monostate)
		{
			Particles::ClearHydroForces();
		}

		std::int32_t NativeGetQueuedCount(std::monostate)
		{
			return static_cast<std::int32_t>(Emit::QueuedParticles() + Particles::LiveCount());
		}

		std::int32_t NativeGetBudgetRemaining(std::monostate)
		{
			return static_cast<std::int32_t>(Emit::BudgetRemaining());
		}

		std::int32_t NativeMaterialID(std::monostate, RE::BSFixedString a_name)
		{
			if (const auto id = Catalog::Lookup(SegName(a_name))) {
				return static_cast<std::int32_t>(*id);
			}
			return -1;
		}

		RE::BSFixedString NativeMaterialName(std::monostate, std::int32_t a_id)
		{
			if (a_id < 0 || static_cast<std::uint32_t>(a_id) >= Catalog::kMaxSlots) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ Catalog::Get(static_cast<std::uint32_t>(a_id)).name.c_str() };
		}

		std::int32_t NativeBuiltinMaterialCount(std::monostate)
		{
			return static_cast<std::int32_t>(Emit::Material::Count);
		}

		std::int32_t NativeMaxMaterialId(std::monostate)
		{
			return static_cast<std::int32_t>(Catalog::kMaxSlots - 1);
		}

		float NativeMaterialDensity(std::monostate, std::int32_t a_id)
		{
			return Catalog::Density(Mat(a_id));
		}

		float NativeMaterialViscosity(std::monostate, std::int32_t a_id)
		{
			return Catalog::Viscosity(Mat(a_id));
		}

		float NativeMaterialTension(std::monostate, std::int32_t a_id)
		{
			return Catalog::SurfaceTension(Mat(a_id));
		}

		float NativeMaterialConductivity(std::monostate, std::int32_t a_id)
		{
			return Catalog::Conductivity(Mat(a_id));
		}

		float NativeMaterialMagnetic(std::monostate, std::int32_t a_id)
		{
			return Catalog::MagneticAffinity(Mat(a_id));
		}

		RE::BSFixedString NativeMaterialPhase(std::monostate, std::int32_t a_id)
		{
			const auto name = Catalog::PhaseName(Mat(a_id));
			return RE::BSFixedString{ name.data() };
		}

		RE::BSFixedString NativeMaterialDamage(std::monostate, std::int32_t a_id)
		{
			const auto name = Catalog::DamageName(Mat(a_id));
			return RE::BSFixedString{ name.c_str() };
		}

		std::int32_t NativeMaterialSplitMin(std::monostate, std::int32_t a_id)
		{
			return static_cast<std::int32_t>(Catalog::SplitMin(Mat(a_id)));
		}

		std::int32_t NativeMaterialSplitMax(std::monostate, std::int32_t a_id)
		{
			return static_cast<std::int32_t>(Catalog::SplitMax(Mat(a_id)));
		}

		std::int32_t NativeCompose(std::monostate, std::int32_t a_a, std::int32_t a_b)
		{
			if (a_a < 0 || a_b < 0) {
				return -1;
			}
			if (const auto id = Catalog::MixOf(static_cast<std::uint32_t>(a_a), static_cast<std::uint32_t>(a_b))) {
				return static_cast<std::int32_t>(*id);
			}
			return -1;
		}

		std::int32_t NativeMaterialPhaseSibling(std::monostate, std::int32_t a_id, RE::BSFixedString a_phase)
		{
			if (a_id < 0) {
				return -1;
			}
			const auto sib = Catalog::PhaseSibling(static_cast<std::uint32_t>(a_id), SegName(a_phase));
			return sib != 0 ? static_cast<std::int32_t>(sib) : -1;
		}

		std::int32_t NativeMaterialBecomeSolid(std::monostate, std::int32_t a_id)
		{
			if (a_id < 0) {
				return -1;
			}
			const auto sib = Catalog::BecomeSolid(static_cast<std::uint32_t>(a_id));
			return sib != 0 ? static_cast<std::int32_t>(sib) : -1;
		}

		std::int32_t NativeMaterialBecomeLiquid(std::monostate, std::int32_t a_id)
		{
			if (a_id < 0) {
				return -1;
			}
			const auto sib = Catalog::BecomeLiquid(static_cast<std::uint32_t>(a_id));
			return sib != 0 ? static_cast<std::int32_t>(sib) : -1;
		}

		std::int32_t NativeMaterialBecomeGas(std::monostate, std::int32_t a_id)
		{
			if (a_id < 0) {
				return -1;
			}
			const auto sib = Catalog::BecomeGas(static_cast<std::uint32_t>(a_id));
			return sib != 0 ? static_cast<std::int32_t>(sib) : -1;
		}

		std::int32_t NativeMaterialParentCount(std::monostate, std::int32_t a_id)
		{
			if (a_id < 0) {
				return 0;
			}
			return static_cast<std::int32_t>(Catalog::ParentCount(static_cast<std::uint32_t>(a_id)));
		}

		std::int32_t NativeMaterialParent(std::monostate, std::int32_t a_id, std::int32_t a_index)
		{
			if (a_id < 0 || a_index < 0) {
				return -1;
			}
			const auto n = Catalog::ParentCount(static_cast<std::uint32_t>(a_id));
			if (static_cast<std::uint32_t>(a_index) >= n) {
				return -1;
			}
			return static_cast<std::int32_t>(
				Catalog::ParentAt(static_cast<std::uint32_t>(a_id), static_cast<std::uint32_t>(a_index)));
		}

		float NativeMaterialParentWeight(std::monostate, std::int32_t a_id, std::int32_t a_index)
		{
			if (a_id < 0 || a_index < 0) {
				return 0.0f;
			}
			return Catalog::ParentWeight(static_cast<std::uint32_t>(a_id), static_cast<std::uint32_t>(a_index));
		}

		void NativeSetFill(std::monostate, RE::TESObjectREFR* a_ref, float a_fill)
		{
			Morph::SetFill(a_ref, a_fill);
		}

		void NativeMorphTo(std::monostate, RE::TESObjectREFR* a_ref, float a_fill, float a_seconds)
		{
			Morph::MorphTo(a_ref, a_fill, a_seconds);
		}

		void NativeGrow(std::monostate, RE::TESObjectREFR* a_ref, float a_seconds)
		{
			Morph::MorphTo(a_ref, 1.0f, a_seconds);
		}

		void NativeShrink(std::monostate, RE::TESObjectREFR* a_ref, float a_seconds)
		{
			Morph::MorphTo(a_ref, 0.0f, a_seconds);
		}

		float NativeAddFill(std::monostate, RE::TESObjectREFR* a_ref, float a_delta)
		{
			return Morph::AddFill(a_ref, a_delta);
		}

		float NativeGetFill(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Morph::GetFill(a_ref);
		}

		void NativeSetSwellLimit(std::monostate, RE::TESObjectREFR* a_ref, float a_swell)
		{
			Morph::SetSwellLimit(a_ref, a_swell);
		}

		void NativeSetShrinkLimit(std::monostate, RE::TESObjectREFR* a_ref, float a_shrink)
		{
			Morph::SetShrinkLimit(a_ref, a_shrink);
		}

		float NativeReact(std::monostate, RE::TESObjectREFR* a_ref, std::int32_t a_matA, std::int32_t a_matB)
		{
			return Morph::React(a_ref, Mat(a_matA), Mat(a_matB));
		}

		std::int32_t NativeReactRadius(
			std::monostate,
			float        a_x,
			float        a_y,
			float        a_z,
			float        a_radius,
			std::int32_t a_matA,
			std::int32_t a_matB,
			float        a_morphSeconds)
		{
			return Morph::ReactRadius(
				a_x, a_y, a_z, a_radius, Mat(a_matA), Mat(a_matB), a_morphSeconds);
		}

		std::int32_t NativeReactIncoming(
			std::monostate,
			float        a_x,
			float        a_y,
			float        a_z,
			float        a_radius,
			std::int32_t a_incoming,
			float        a_morphSeconds)
		{
			return Morph::ReactIncoming(
				a_x, a_y, a_z, a_radius, Mat(a_incoming), a_morphSeconds);
		}

		std::int32_t NativeMeshMaterial(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return static_cast<std::int32_t>(Morph::MeshMaterial(a_ref));
		}

		void NativeClearMorph(std::monostate, RE::TESObjectREFR* a_ref)
		{
			Morph::Clear(a_ref);
		}

		std::int32_t NativeDetach(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Morph::Detach(a_ref);
		}

		void NativeRemoveDetached(std::monostate, RE::TESObjectREFR* a_ref)
		{
			Morph::RemoveDetached(a_ref);
		}

		std::int32_t NativeDetachedCount(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Morph::DetachedCount(a_ref);
		}

		std::int32_t NativeMaterialAt(std::monostate, float a_x, float a_y, float a_z)
		{
			return Particles::At(a_x, a_y, a_z).material;
		}

		std::int32_t NativeCountAt(std::monostate, float a_x, float a_y, float a_z)
		{
			return static_cast<std::int32_t>(Particles::At(a_x, a_y, a_z).count);
		}

		bool NativeHasMaterialAt(std::monostate, float a_x, float a_y, float a_z, std::int32_t a_material)
		{
			return Particles::HasMaterial(a_x, a_y, a_z, Mat(a_material));
		}

		std::int32_t NativeMaterialAtRef(std::monostate, RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return -1;
			}
			const auto p = a_ref->GetPosition();
			return Particles::At(p.x, p.y, p.z).material;
		}

		std::int32_t NativeCountAtRef(std::monostate, RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return 0;
			}
			const auto p = a_ref->GetPosition();
			return static_cast<std::int32_t>(Particles::At(p.x, p.y, p.z).count);
		}

		bool NativeHasMaterialAtRef(std::monostate, RE::TESObjectREFR* a_ref, std::int32_t a_material)
		{
			if (!a_ref) {
				return false;
			}
			const auto p = a_ref->GetPosition();
			return Particles::HasMaterial(p.x, p.y, p.z, Mat(a_material));
		}

		bool NativeBreakReady(std::monostate)
		{
			return Morph::Ready();
		}

		std::int32_t NativeSegmentCount(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Morph::SegmentCount(a_ref);
		}

		RE::BSFixedString NativeSegmentName(std::monostate, RE::TESObjectREFR* a_ref, std::int32_t a_index)
		{
			return Morph::SegmentName(a_ref, a_index);
		}

		float NativeGetHP(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::GetHP(a_ref, SegName(a_segment));
		}

		void NativeSetHP(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment, float a_hp)
		{
			Morph::SetHP(a_ref, SegName(a_segment), a_hp);
		}

		float NativeDamage(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment, float a_damage)
		{
			return Morph::Damage(a_ref, SegName(a_segment), a_damage);
		}

		std::int32_t NativeDamageAt(
			std::monostate,
			RE::TESObjectREFR* a_ref,
			float              a_x,
			float              a_y,
			float              a_z,
			float              a_radius,
			float              a_damage)
		{
			return Morph::DamageAt(a_ref, a_x, a_y, a_z, a_radius, a_damage);
		}

		std::int32_t NativeDamageAtAs(
			std::monostate,
			RE::TESObjectREFR* a_ref,
			float              a_x,
			float              a_y,
			float              a_z,
			float              a_radius,
			float              a_damage,
			std::int32_t       a_material)
		{
			return Morph::DamageAtAs(a_ref, a_x, a_y, a_z, a_radius, a_damage, Mat(a_material));
		}

		std::int32_t NativeDamageRadius(
			std::monostate,
			float        a_x,
			float        a_y,
			float        a_z,
			float        a_radius,
			float        a_damage)
		{
			return Morph::DamageRadius(a_x, a_y, a_z, a_radius, a_damage);
		}

		std::int32_t NativeDamageRadiusAs(
			std::monostate,
			float        a_x,
			float        a_y,
			float        a_z,
			float        a_radius,
			float        a_damage,
			std::int32_t a_material)
		{
			return Morph::DamageRadiusAs(a_x, a_y, a_z, a_radius, a_damage, Mat(a_material));
		}

		std::int32_t NativeDamageAll(std::monostate, RE::TESObjectREFR* a_ref, float a_damage)
		{
			return Morph::DamageAll(a_ref, a_damage);
		}

		std::int32_t NativeDetachSegment(
			std::monostate,
			RE::TESObjectREFR* a_ref,
			RE::BSFixedString  a_segment,
			float              a_ix,
			float              a_iy,
			float              a_iz)
		{
			return Morph::DetachSegment(a_ref, SegName(a_segment), a_ix, a_iy, a_iz);
		}

		void NativeHideSegment(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			Morph::HideSegment(a_ref, SegName(a_segment));
		}

		void NativeShowSegment(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			Morph::ShowSegment(a_ref, SegName(a_segment));
		}

		void NativeSwapSegment(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_from, RE::BSFixedString a_to)
		{
			Morph::SwapSegment(a_ref, SegName(a_from), SegName(a_to));
		}

		bool NativeIsAttached(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::IsAttached(a_ref, SegName(a_segment));
		}

		bool NativeIsVisible(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::IsVisible(a_ref, SegName(a_segment));
		}

		void NativeBreakRef(std::monostate, RE::TESObjectREFR* a_ref)
		{
			Morph::BreakRef(a_ref);
		}

		void NativeRestoreRef(std::monostate, RE::TESObjectREFR* a_ref)
		{
			Morph::RestoreRef(a_ref);
		}

		std::int32_t NativeDiscover(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Morph::Discover(a_ref);
		}

		bool NativeHasSegments(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Morph::HasSegments(a_ref);
		}

		std::int32_t NativeSegmentMaterial(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentMaterial(a_ref, SegName(a_segment));
		}

		RE::BSFixedString NativeSegmentGroup(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentGroup(a_ref, SegName(a_segment));
		}

		float NativeGetMaxHP(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::GetMaxHP(a_ref, SegName(a_segment));
		}

		std::int32_t NativeBrokenCount(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::BrokenCount(a_ref, SegName(a_segment));
		}

		std::int32_t NativeCrippledCount(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_limb)
		{
			return Morph::CrippledCount(a_ref, SegName(a_limb));
		}

		RE::BSFixedString NativeGetLastBroken(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Morph::GetLastBroken(a_ref);
		}

		std::int32_t NativeCripple(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_limb)
		{
			return Morph::Cripple(a_ref, SegName(a_limb));
		}

		void NativeRestoreSegment(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			Morph::RestoreSegment(a_ref, SegName(a_segment));
		}

		void NativeRestoreLimb(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_limb)
		{
			Morph::RestoreLimb(a_ref, SegName(a_limb));
		}

		bool NativeIsCrippled(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_limb)
		{
			return Morph::IsCrippled(a_ref, SegName(a_limb));
		}

		bool NativeIsBroken(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::IsBroken(a_ref, SegName(a_segment));
		}

		bool NativeIsCracked(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::IsCracked(a_ref, SegName(a_segment));
		}

		std::int32_t NativeSegmentLeak(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentLeak(a_ref, SegName(a_segment));
		}

		RE::BSFixedString NativeSegmentHazard(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentHazard(a_ref, SegName(a_segment));
		}

		RE::BSFixedString NativeSegmentAnim(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentAnim(a_ref, SegName(a_segment));
		}

		RE::BSFixedString NativeSegmentReveal(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentReveal(a_ref, SegName(a_segment));
		}

		RE::BSFixedString NativeSegmentSwap(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentSwap(a_ref, SegName(a_segment));
		}

		float NativeSegmentRadius(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentRadius(a_ref, SegName(a_segment));
		}

		std::int32_t NativeApplySegmentJson(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_json)
		{
			return Morph::ApplySegmentJson(a_ref, SegName(a_json));
		}

		std::int32_t NativeClearSegmentJson(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Morph::ClearSegmentJson(a_ref);
		}

		RE::BSFixedString NativeDumpSegmentJson(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Morph::DumpSegmentJson(a_ref);
		}

		float NativeDamageAs(
			std::monostate,
			RE::TESObjectREFR* a_ref,
			RE::BSFixedString  a_segment,
			float              a_damage,
			std::int32_t       a_material)
		{
			return Morph::DamageAs(a_ref, SegName(a_segment), a_damage, Mat(a_material));
		}

		RE::BSFixedString NativeFindNearest(
			std::monostate,
			RE::TESObjectREFR* a_ref,
			float              a_x,
			float              a_y,
			float              a_z)
		{
			return Morph::FindNearest(a_ref, a_x, a_y, a_z);
		}

		float NativeSegmentX(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentX(a_ref, SegName(a_segment));
		}

		float NativeSegmentY(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentY(a_ref, SegName(a_segment));
		}

		float NativeSegmentZ(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentZ(a_ref, SegName(a_segment));
		}

		std::int32_t NativeGroupCount(std::monostate, RE::TESObjectREFR* a_ref)
		{
			return Morph::GroupCount(a_ref);
		}

		RE::BSFixedString NativeGroupName(std::monostate, RE::TESObjectREFR* a_ref, std::int32_t a_index)
		{
			return Morph::GroupName(a_ref, a_index);
		}

		RE::BSFixedString NativeSegmentChain(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_segment)
		{
			return Morph::SegmentChain(a_ref, SegName(a_segment));
		}

		std::int32_t NativePollEvent(std::monostate)
		{
			return Morph::PollEvent();
		}

		std::int32_t NativePendingEventCount(std::monostate)
		{
			return Morph::PendingEventCount();
		}

		RE::TESObjectREFR* NativeEventRef(std::monostate)
		{
			return Morph::EventRef();
		}

		RE::BSFixedString NativeEventSegment(std::monostate)
		{
			return Morph::EventSegment();
		}

		RE::BSFixedString NativeEventGroup(std::monostate)
		{
			return Morph::EventGroup();
		}

		RE::BSFixedString NativeEventHazard(std::monostate)
		{
			return Morph::EventHazard();
		}

		RE::BSFixedString NativeEventAnim(std::monostate)
		{
			return Morph::EventAnim();
		}

		std::int32_t NativeEventLeak(std::monostate)
		{
			return Morph::EventLeak();
		}

		float NativeEventX(std::monostate)
		{
			return Morph::EventX();
		}

		float NativeEventY(std::monostate)
		{
			return Morph::EventY();
		}

		float NativeEventZ(std::monostate)
		{
			return Morph::EventZ();
		}
	}

	void RegisterPapyrus()
	{
		// Called at API init (VM usually missing) and again at kPostDataLoad.
		static bool registered = false;
		if (registered) {
			return;
		}
		auto* game = RE::GameVM::GetSingleton();
		auto* vm = game ? game->GetVM() : nullptr;
		if (!vm) {
			REX::INFO("[Fluid] VM not ready yet; natives register at data load.");
			return;
		}
		registered = true;

		vm->BindNativeMethod(kScript, "IsReady", &NativeIsReady, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsMorphReady", &NativeIsMorphReady, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Splash", &NativeSplash, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SplashAt", &NativeSplashAt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "FlameAt", &NativeFlameAt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DetonateAt", &NativeDetonateAt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Dip", &NativeDip, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DipAlchemy", &NativeDipAlchemy, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearDip", &NativeClearDip, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DipCharges", &NativeDipCharges, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DipRecipe", &NativeDipRecipe, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Emit", &NativeEmit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "StreamFromActor", &NativeStreamFromActor, std::nullopt, false);
		vm->BindNativeMethod(kScript, "StreamFromBehind", &NativeStreamFromBehind, std::nullopt, false);
		vm->BindNativeMethod(kScript, "StreamToward", &NativeStreamToward, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearAll", &NativeClearAll, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetTank", &NativeSetTank, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CleanUp", &NativeCleanUp, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CleanUpAround", &NativeCleanUpAround, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HydroJet", &NativeHydroJet, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HydroGeyser", &NativeHydroGeyser, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HydroWave", &NativeHydroWave, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HydroVortex", &NativeHydroVortex, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HydroFreeze", &NativeHydroFreeze, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HydroBoil", &NativeHydroBoil, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HydroFog", &NativeHydroFog, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HydroClearForces", &NativeHydroClearForces, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetQueuedCount", &NativeGetQueuedCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBudgetRemaining", &NativeGetBudgetRemaining, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialID", &NativeMaterialID, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialName", &NativeMaterialName, std::nullopt, false);
		vm->BindNativeMethod(kScript, "BuiltinMaterialCount", &NativeBuiltinMaterialCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaxMaterialId", &NativeMaxMaterialId, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialDensity", &NativeMaterialDensity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialViscosity", &NativeMaterialViscosity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialTension", &NativeMaterialTension, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialConductivity", &NativeMaterialConductivity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialMagnetic", &NativeMaterialMagnetic, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialPhase", &NativeMaterialPhase, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialDamage", &NativeMaterialDamage, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialSplitMin", &NativeMaterialSplitMin, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialSplitMax", &NativeMaterialSplitMax, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Compose", &NativeCompose, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialPhaseSibling", &NativeMaterialPhaseSibling, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialBecomeSolid", &NativeMaterialBecomeSolid, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialBecomeLiquid", &NativeMaterialBecomeLiquid, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialBecomeGas", &NativeMaterialBecomeGas, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialParentCount", &NativeMaterialParentCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialParent", &NativeMaterialParent, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialParentWeight", &NativeMaterialParentWeight, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetFill", &NativeSetFill, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MorphTo", &NativeMorphTo, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Grow", &NativeGrow, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Shrink", &NativeShrink, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AddFill", &NativeAddFill, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetFill", &NativeGetFill, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetSwellLimit", &NativeSetSwellLimit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetShrinkLimit", &NativeSetShrinkLimit, std::nullopt, false);
		vm->BindNativeMethod(kScript, "React", &NativeReact, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ReactRadius", &NativeReactRadius, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ReactIncoming", &NativeReactIncoming, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MeshMaterial", &NativeMeshMaterial, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearMorph", &NativeClearMorph, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Detach", &NativeDetach, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RemoveDetached", &NativeRemoveDetached, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DetachedCount", &NativeDetachedCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialAt", &NativeMaterialAt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CountAt", &NativeCountAt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HasMaterialAt", &NativeHasMaterialAt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MaterialAtRef", &NativeMaterialAtRef, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CountAtRef", &NativeCountAtRef, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HasMaterialAtRef", &NativeHasMaterialAtRef, std::nullopt, false);

		vm->BindNativeMethod(kBreak, "IsReady", &NativeBreakReady, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentCount", &NativeSegmentCount, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentName", &NativeSegmentName, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "GetHP", &NativeGetHP, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SetHP", &NativeSetHP, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "Damage", &NativeDamage, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "DamageAt", &NativeDamageAt, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "DamageAtAs", &NativeDamageAtAs, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "DamageRadius", &NativeDamageRadius, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "DamageRadiusAs", &NativeDamageRadiusAs, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "DamageAll", &NativeDamageAll, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "DetachSegment", &NativeDetachSegment, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "HideSegment", &NativeHideSegment, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "ShowSegment", &NativeShowSegment, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SwapSegment", &NativeSwapSegment, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "IsAttached", &NativeIsAttached, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "IsVisible", &NativeIsVisible, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "BreakRef", &NativeBreakRef, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "RestoreRef", &NativeRestoreRef, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "Discover", &NativeDiscover, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "HasSegments", &NativeHasSegments, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentMaterial", &NativeSegmentMaterial, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentGroup", &NativeSegmentGroup, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "GetMaxHP", &NativeGetMaxHP, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "BrokenCount", &NativeBrokenCount, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "CrippledCount", &NativeCrippledCount, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "GetLastBroken", &NativeGetLastBroken, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "Cripple", &NativeCripple, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "RestoreSegment", &NativeRestoreSegment, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "RestoreLimb", &NativeRestoreLimb, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "IsCrippled", &NativeIsCrippled, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "IsBroken", &NativeIsBroken, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "IsCracked", &NativeIsCracked, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentLeak", &NativeSegmentLeak, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentHazard", &NativeSegmentHazard, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentAnim", &NativeSegmentAnim, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentReveal", &NativeSegmentReveal, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentSwap", &NativeSegmentSwap, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentRadius", &NativeSegmentRadius, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "ApplySegmentJson", &NativeApplySegmentJson, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "ClearSegmentJson", &NativeClearSegmentJson, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "DumpSegmentJson", &NativeDumpSegmentJson, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "DamageAs", &NativeDamageAs, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "FindNearest", &NativeFindNearest, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentX", &NativeSegmentX, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentY", &NativeSegmentY, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentZ", &NativeSegmentZ, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "GroupCount", &NativeGroupCount, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "GroupName", &NativeGroupName, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "SegmentChain", &NativeSegmentChain, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "PollEvent", &NativePollEvent, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "PendingEventCount", &NativePendingEventCount, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "EventRef", &NativeEventRef, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "EventSegment", &NativeEventSegment, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "EventGroup", &NativeEventGroup, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "EventHazard", &NativeEventHazard, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "EventAnim", &NativeEventAnim, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "EventLeak", &NativeEventLeak, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "EventX", &NativeEventX, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "EventY", &NativeEventY, std::nullopt, false);
		vm->BindNativeMethod(kBreak, "EventZ", &NativeEventZ, std::nullopt, false);

		REX::INFO("[Fluid] registered flp_fluid and flp_break (segments, events, hits, overlay).");
	}
}

// C exports for other SFSE plugins (SFMAG absorbent garments). Look them up
// with GetProcAddress(GetModuleHandle("MadScience.dll"), ...).
//   FLP_SetAbsorber(id 0..3, x, y, z, radius m, mats[n] (n <= 5), n, maxMore)
//     refresh about every frame; held 0.5 s. maxMore = particles it may still take.
//   FLP_ClearAbsorber(id)
//   FLP_GetAbsorbed(id, out[6]) -> 1 when a readback exists. out = cumulative
//     [total, mat0..mat4]; diff successive reads (a GPU reset can drop them).
extern "C" __declspec(dllexport) void FLP_SetAbsorber(
	std::uint32_t a_id, float a_x, float a_y, float a_z, float a_radius,
	const std::uint32_t* a_mats, std::uint32_t a_count, std::uint32_t a_maxMore)
{
	FLP::Particles::SetAbsorber(a_id, a_x, a_y, a_z, a_radius, a_mats, a_count, a_maxMore);
}

extern "C" __declspec(dllexport) void FLP_ClearAbsorber(std::uint32_t a_id)
{
	FLP::Particles::ClearAbsorber(a_id);
}

extern "C" __declspec(dllexport) std::int32_t FLP_GetAbsorbed(std::uint32_t a_id, std::uint32_t* a_out)
{
	return FLP::Particles::AbsorbedTotals(a_id, a_out) ? 1 : 0;
}

// Materials the ref's worn mesh takes up (FLP absorb= node tags). Returns the
// count written to a_out (up to a_max); 0 = untagged / not loaded.
extern "C" __declspec(dllexport) std::uint32_t FLP_GetAbsorbList(std::uint32_t a_formID, std::uint32_t* a_out, std::uint32_t a_max)
{
	auto* form = RE::TESForm::LookupByID(a_formID);
	auto* ref = form ? form->As<RE::TESObjectREFR>() : nullptr;
	return FLP::Morph::AbsorbList(ref, a_out, a_max);
}

// Material id for a name or alias ("urine", "water", "absorbent_gel"), or -1.
extern "C" __declspec(dllexport) std::int32_t FLP_MaterialID(const char* a_name)
{
	if (!a_name || !*a_name) {
		return -1;
	}
	if (const auto id = FLP::Catalog::Lookup(a_name)) {
		return static_cast<std::int32_t>(*id);
	}
	return -1;
}
