#include "MiniTwister.h"
#include "FieldContact.h"
#include "FieldImpact.h"
#include "MaterialCatalog.h"
#include "SpellForms.h"

#include "Audio.h"
#include "ChargedRunes.h"
#include "Config.h"
#include "Construct.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Host.h"
#include "Kinetics.h"
#include "LobbingGrenade.h"
#include "Liquid.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "Spells.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "Wildmagic.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "ParticleSim.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSBiome.h"
#include "RE/B/BGSHazard.h"
#include "RE/B/BSContainer.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiPoint.h"
#include "RE/N/NiTransform.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESFullName.h"
#include "RE/T/TESObjectACTI.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESWaterForm.h"
#include "RE/T/TESWorldSpace.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::MiniTwister
{
	namespace
	{
		constexpr float kTwoPi = 6.28318530718f;

		enum class Pattern : std::uint8_t
		{
			kVerticalCyclone,
			kHorizontalSpin,
			kSpiralLift,
			kCollapseBurst
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Vortex
		{
			SpellForms::FieldContact contact;
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Pattern                    pattern{ Pattern::kVerticalCyclone };
			RE::NiPoint3               pos;
			RE::NiPoint3               axis{ 0.0f, 0.0f, 1.0f };
			float                      radius{ 2.2f };  // metres
			float                      spinRate{ 9.0f };
			float                      lift{ 14.0f };
			float                      pull{ 16.0f };
			float                      shearDps{ 18.0f };
			float                      life{ 1.4f };
			float                      age{ 0.0f };
			float                      scatter{ 1.2f };
			float                      potential{ 0.0f };
			std::uint32_t              loopSound{ 0 };
			bool                       gravityTagged{ false };
			bool                       chaosTagged{ false };
			bool                       spirallyTrail{ false };
			bool                       clusterTagged{ false };
			bool                       runeTagged{ false };
			bool                       wildTagged{ false };
			bool                       collapsed{ false };
			bool                       trail{ false };  // Spirally helix drop (TrailAlong)
			Construct::Charge          charge{};
			std::uint32_t              ingestedMat{ 0 };
			float                      ingestedMass{ 0.0f };
			float                      illusionPulse{ 0.0f };
			float                      paintAcc{ 0.0f };
			std::vector<RE::TESFormID> siphoned;
			std::vector<Immune>        immune;
		};

		std::vector<Vortex> g_vortices;
		RE::NiPoint3        g_lastImpact{};
		bool                g_haveImpact{ false };

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			const auto lower = [](unsigned char a_c) {
				return static_cast<char>(std::tolower(a_c));
			};
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool ok = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					if (lower(static_cast<unsigned char>(a_hay[i + j])) !=
					    lower(static_cast<unsigned char>(a_needle[j]))) {
						ok = false;
						break;
					}
				}
				if (ok) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().MiniTwisterEnabled();
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
		}

		void StopLoop(Vortex& a_v)
		{
			if (a_v.loopSound) {
				Audio::Release(a_v.loopSound);
				a_v.loopSound = 0;
			}
		}

		[[nodiscard]] bool IsImmune(const Vortex& a_v, RE::TESFormID a_id)
		{
			for (const auto& entry : a_v.immune) {
				if (entry.id == a_id && entry.remaining > 0.0f) {
					return true;
				}
			}
			return false;
		}

		void MakeImmune(Vortex& a_v, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_v.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_v.immune.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] Pattern PatternOf(std::string_view a_hint, bool a_overpressure)
		{
			if (a_overpressure ||
			    ContainsI(a_hint, "Collapse") ||
			    ContainsI(a_hint, "Overpressure") ||
			    ContainsI(a_hint, "Overcharge") ||
			    ContainsI(a_hint, "OnBreak") ||
			    // The broken-kind trigger runes are named OnSnap and Snap Nova.
			    ContainsI(a_hint, "Snap")) {
				return Pattern::kCollapseBurst;
			}
			if (ContainsI(a_hint, "Horizontal") || ContainsI(a_hint, "Sweep") ||
			    ContainsI(a_hint, "OnProximity")) {
				return Pattern::kHorizontalSpin;
			}
			if (ContainsI(a_hint, "Spiral") || ContainsI(a_hint, "Helix")) {
				return Pattern::kSpiralLift;
			}
			return Pattern::kVerticalCyclone;
		}

		void ApplyPatternMul(Vortex& a_v)
		{
			switch (a_v.pattern) {
			case Pattern::kHorizontalSpin:
				a_v.radius *= 1.15f;
				a_v.spinRate *= 1.10f;
				a_v.lift *= 0.35f;
				a_v.pull *= 0.85f;
				a_v.shearDps *= 1.20f;
				a_v.life *= 0.90f;
				break;
			case Pattern::kSpiralLift:
				a_v.radius *= 0.90f;
				a_v.spinRate *= 1.25f;
				a_v.lift *= 1.40f;
				a_v.pull *= 0.75f;
				a_v.shearDps *= 0.90f;
				a_v.life *= 1.10f;
				break;
			case Pattern::kCollapseBurst:
				a_v.radius *= 0.80f;
				a_v.spinRate *= 1.35f;
				a_v.lift *= 0.60f;
				a_v.pull *= 1.40f;
				a_v.shearDps *= 1.10f;
				a_v.life *= 0.70f;
				a_v.scatter *= 1.55f;
				break;
			case Pattern::kVerticalCyclone:
			default:
				a_v.lift *= 1.15f;
				break;
			}
		}

		void ApplyOverpressure(Vortex& a_v, float a_fill)
		{
			if (a_fill > 1.0f) {
				a_v.spinRate *= 1.45f;
				a_v.lift *= 1.35f;
				a_v.shearDps *= 1.55f;
				a_v.life *= 0.75f;
				a_v.scatter *= 1.40f;
				a_v.pattern = Pattern::kCollapseBurst;
				return;
			}
			if (a_fill > 0.85f) {
				a_v.spinRate *= 1.15f;
				a_v.lift *= 1.10f;
				a_v.shearDps *= 1.20f;
				a_v.life *= 1.05f;
			}
		}

		void ApplySynergy(Vortex& a_v)
		{
			if (a_v.gravityTagged || (!a_v.contact.projectile && (GravityMatrix::Active() || GravityMatrix::Armed()))) {
				switch (GravityMatrix::LiveMode()) {
				case GravityMatrix::Mode::Attract:
					a_v.pull *= 1.45f;
					a_v.spinRate *= 1.15f;
					break;
				case GravityMatrix::Mode::Repel:
					a_v.pull *= 0.40f;
					a_v.radius *= 1.22f;
					a_v.spinRate *= 1.20f;
					a_v.lift *= 0.85f;
					break;
				case GravityMatrix::Mode::Nullify:
					a_v.lift *= 0.30f;
					a_v.pull *= 0.70f;
					break;
				case GravityMatrix::Mode::Spin:
					a_v.spinRate *= 1.40f;
					a_v.shearDps *= 1.15f;
					break;
				case GravityMatrix::Mode::Shear:
					a_v.shearDps *= 1.25f;
					a_v.spinRate *= 1.20f;
					break;
				}
			}
			if (a_v.chaosTagged || (!a_v.contact.projectile && (DevouringChaos::Active() || DevouringChaos::Armed()))) {
				a_v.shearDps *= 1.25f;
				a_v.scatter *= 1.20f;
			}
			if (a_v.spirallyTrail) {
				a_v.spinRate *= 1.20f;
				a_v.lift *= 1.10f;
			}
			if (a_v.clusterTagged) {
				a_v.scatter *= 1.30f;
				a_v.radius *= 1.12f;
			}
			if (a_v.runeTagged || (!a_v.contact.projectile && (ChargedRunes::Active()))) {
				a_v.spinRate *= 1.08f;
			}
			if (a_v.wildTagged || a_v.charge.wild || (!a_v.contact.projectile && (Wildmagic::Active()))) {
				a_v.scatter *= 1.15f;
				a_v.shearDps *= 1.12f;
			}
		}

		[[nodiscard]] RE::NiPoint3 AimFlat(RE::Actor* a_caster)
		{
			if (!a_caster) {
				return { 0.0f, 1.0f, 0.0f };
			}
			const float yaw = a_caster->GetAngleZ();
			RE::NiPoint3 dir{ std::sin(yaw), std::cos(yaw), 0.0f };
			if (dir.Unitize() <= 0.0f) {
				return { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] std::uint32_t WindMat()
		{
			if (const auto id = FLP::Catalog::Lookup("air")) {
				return *id;
			}
			if (const auto id = FLP::Catalog::Lookup("vortex_mist")) {
				return *id;
			}
			return static_cast<std::uint32_t>(FLP::Emit::Material::Mist);
		}

		[[nodiscard]] std::uint32_t ElementMat(const Vortex& a_v)
		{
			if (a_v.ingestedMass > 0.20f && a_v.ingestedMat) {
				return a_v.ingestedMat;
			}
			if (a_v.charge.material) {
				return a_v.charge.material;
			}
			return WindMat();
		}

		[[nodiscard]] float Hash11(float a_n)
		{
			const float x = std::sin(a_n * 127.1f) * 43758.5453f;
			return x - std::floor(x);
		}

		[[nodiscard]] float SignedNoise(float a_t, float a_seed)
		{
			return Hash11(a_t + a_seed) * 2.0f - 1.0f;
		}

		[[nodiscard]] RE::NiPoint3 CylinderAxis(const Vortex& a_v)
		{
			auto axis = a_v.axis;
			if (axis.Unitize() <= 0.0f) {
				return { 0.0f, 0.0f, 1.0f };
			}
			return axis;
		}

		[[nodiscard]] std::uint32_t LookupMat(const char* a_name, std::uint32_t a_fallback)
		{
			if (a_name && a_name[0]) {
				if (const auto id = FLP::Catalog::Lookup(a_name)) {
					return *id;
				}
			}
			return a_fallback;
		}

		[[nodiscard]] std::uint32_t MatFromLabel(std::string_view a_name)
		{
			const auto mist = LookupMat("mist", static_cast<std::uint32_t>(FLP::Emit::Material::Mist));
			if (a_name.empty()) {
				return mist;
			}
			if (ContainsI(a_name, "lava") || ContainsI(a_name, "magma")) {
				return LookupMat("lava", static_cast<std::uint32_t>(FLP::Emit::Material::Lava));
			}
			if (ContainsI(a_name, "oil") || ContainsI(a_name, "fuel") || ContainsI(a_name, "coolant")) {
				return LookupMat("oil", static_cast<std::uint32_t>(FLP::Emit::Material::Oil));
			}
			if (ContainsI(a_name, "acid") || ContainsI(a_name, "corros") || ContainsI(a_name, "chem") ||
			    ContainsI(a_name, "poison") || ContainsI(a_name, "toxic")) {
				return LookupMat("acid", static_cast<std::uint32_t>(FLP::Emit::Material::Acid));
			}
			if (ContainsI(a_name, "fire") || ContainsI(a_name, "flame") || ContainsI(a_name, "incendi") ||
			    ContainsI(a_name, "burn") || ContainsI(a_name, "ember")) {
				return LookupMat("ember", static_cast<std::uint32_t>(FLP::Emit::Material::Ember));
			}
			if (ContainsI(a_name, "plasma") || ContainsI(a_name, "ion")) {
				return LookupMat("plasma", static_cast<std::uint32_t>(FLP::Emit::Material::Plasma));
			}
			if (ContainsI(a_name, "cryo") || ContainsI(a_name, "frost") || ContainsI(a_name, "ice") ||
			    ContainsI(a_name, "freeze") || ContainsI(a_name, "cold")) {
				return LookupMat("slush", static_cast<std::uint32_t>(FLP::Emit::Material::Slush));
			}
			if (ContainsI(a_name, "ocean") || ContainsI(a_name, "sea") || ContainsI(a_name, "brine") ||
			    ContainsI(a_name, "saltwater") || ContainsI(a_name, "seawater")) {
				return LookupMat("seawater", FLP::Catalog::WorldId::Seawater);
			}
			if (ContainsI(a_name, "water") || ContainsI(a_name, "flood") || ContainsI(a_name, "leak") ||
			    ContainsI(a_name, "puddle") || ContainsI(a_name, "rain") || ContainsI(a_name, "steam") ||
			    ContainsI(a_name, "lake") || ContainsI(a_name, "pond") || ContainsI(a_name, "river")) {
				return LookupMat("water", static_cast<std::uint32_t>(FLP::Emit::Material::Water));
			}
			if (ContainsI(a_name, "blood")) {
				return LookupMat("blood", static_cast<std::uint32_t>(FLP::Emit::Material::Blood));
			}
			if (ContainsI(a_name, "rad") || ContainsI(a_name, "neutron")) {
				return LookupMat("plasma", static_cast<std::uint32_t>(FLP::Emit::Material::Plasma));
			}
			if (ContainsI(a_name, "spore") || ContainsI(a_name, "gas") || ContainsI(a_name, "cloud") ||
			    ContainsI(a_name, "smoke") || ContainsI(a_name, "mist") || ContainsI(a_name, "vapor") ||
			    ContainsI(a_name, "atmo")) {
				return mist;
			}
			return mist;
		}

		void MixIngested(Vortex& a_v, std::uint32_t a_mat, float a_mass)
		{
			if (!a_mat || a_mass <= 0.0f) {
				return;
			}
			if (a_v.ingestedMass <= 0.01f) {
				a_v.ingestedMat = a_mat;
				a_v.ingestedMass = a_mass;
				return;
			}
			const float before = a_v.ingestedMass;
			a_v.ingestedMass = std::min(12.0f, a_v.ingestedMass + a_mass);
			if (a_mass >= before * 0.40f) {
				a_v.ingestedMat = a_mat;
			}
		}

		void MoveHazardRef(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_pos)
		{
			if (!a_ref) {
				return;
			}
			a_ref->data.location = a_pos;
			const auto  lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			auto*       root = data ? data->data3D.get() : nullptr;
			if (!root) {
				return;
			}
			if (auto* parent = root->parent) {
				RE::NiTransform world = root->world;
				world.translate = a_pos;
				root->local = parent->world.Inverse() * world;
			} else {
				root->local.translate = a_pos;
			}
			root->world.translate = a_pos;
			a_ref->Set3DUpdateFlag(1u);
		}

		void DrinkFluids(Vortex& a_v, float a_dt)
		{
			const float loft = a_v.lift * 0.18f * std::max(a_dt, 0.016f);
			Liquid::Stir(a_v.pos, a_v.radius, RE::NiPoint3{ 0.0f, 0.0f, loft }, a_v.spinRate * 4.0f);
			SurfaceFlow::Stir(a_v.pos, a_v.radius, RE::NiPoint3{ 0.0f, 0.0f, loft }, a_v.spinRate * 4.0f);
			Host::Stir(a_v.pos, a_v.radius, RE::NiPoint3{ 0.0f, 0.0f, loft }, a_v.spinRate * 4.0f);

			const float drinkR = std::max(0.4f, a_v.radius * 0.22f);
			for (int i = 0; i < 4; ++i) {
				std::uint32_t mat = 0;
				float         mass = 0.0f;
				if (Liquid::AbsorbAt(a_v.pos, drinkR, mat, mass) ||
				    SurfaceFlow::AbsorbAt(a_v.pos, drinkR, mat, mass) ||
				    Host::AbsorbAt(a_v.pos, drinkR, mat, mass)) {
					MixIngested(a_v, mat, std::max(0.15f, mass));
				}
			}

			if (const auto sample = FLP::Particles::At(a_v.pos.x, a_v.pos.y, a_v.pos.z);
			    sample.count > 0 && sample.material >= 0) {
				const auto mat = static_cast<std::uint32_t>(sample.material);
				if (FLP::Catalog::IsGas(mat) || FLP::Catalog::IsLiquid(mat) ||
				    FLP::Catalog::IsPhaseFluid(mat)) {
					MixIngested(a_v, mat, 0.08f * std::min(sample.count, 48u));
				}
			}
		}

		[[nodiscard]] std::uint32_t MatFromWater(RE::TESWaterForm* a_water)
		{
			const auto waterMat = LookupMat("water", static_cast<std::uint32_t>(FLP::Emit::Material::Water));
			if (!a_water) {
				return waterMat;
			}
			const char* edid = a_water->GetFormEditorID();
			const char* name = static_cast<RE::TESFullName*>(a_water)->GetFullName();
			const char* label = (edid && edid[0]) ? edid : (name ? name : "");
			if (label[0] &&
			    (ContainsI(label, "ocean") || ContainsI(label, "sea") || ContainsI(label, "brine") ||
			     ContainsI(label, "salt") || ContainsI(label, "acid") || ContainsI(label, "toxic") ||
			     ContainsI(label, "oil") || ContainsI(label, "lava") || ContainsI(label, "chem"))) {
				return MatFromLabel(label);
			}
			return waterMat;
		}

		[[nodiscard]] bool ReadLoadedWater(
			RE::TESObjectREFR* a_ref,
			RE::TESWaterForm*& a_form,
			float&             a_height)
		{
			if (!a_ref) {
				return false;
			}
			const auto  lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			if (!data || !data->currentWaterType) {
				return false;
			}
			a_form = data->currentWaterType;
			a_height = data->relevantWaterHeight;
			return true;
		}

		// Starfield oceans / lakes are shader planes (TESWaterForm), not FLP.
		// When the column sits on that illusion, spawn catalog water/seawater
		// at the plane height so the GPU vortex has real liquid to drink.
		void SiphonIllusionWater(Vortex& a_v, RE::Actor* a_caster, float a_dt)
		{
			RE::TESWaterForm* water = nullptr;
			float             height = a_v.pos.z;
			bool              hit = false;

			if (a_caster) {
				if (ReadLoadedWater(a_caster, water, height)) {
					hit = true;
				}
				if (a_caster->IsInWater()) {
					hit = true;
					if (!water) {
						height = a_caster->GetPosition().z;
					}
				}
				if (auto* cell = a_caster->parentCell) {
					if (auto* world = cell->GetWorldSpace()) {
						if (!water) {
							water = world->worldWater ? world->worldWater : world->lodWater;
						}
						if (!water && world->biome) {
							water = world->biome->water;
						}
						if (water && !cell->IsInterior()) {
							const float plane = world->defaultWaterHeight;
							if (std::abs(a_v.pos.z - plane) <= a_v.radius * 0.45f) {
								height = plane;
								hit = true;
							}
						}
					}
					if (!hit) {
						cell->ForEachReferenceInRange(
							RE::NiPoint3A(a_v.pos.x, a_v.pos.y, a_v.pos.z),
							a_v.radius,
							[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
								if (!a_ref) {
									return RE::BSContainer::ForEachResult::kContinue;
								}
								auto* base = a_ref->GetBaseObject().get();
								auto* acti = base ? base->As<RE::TESObjectACTI>() : nullptr;
								if (!acti || !acti->waterForm) {
									return RE::BSContainer::ForEachResult::kContinue;
								}
								water = acti->waterForm;
								height = a_ref->GetPosition().z;
								hit = true;
								return RE::BSContainer::ForEachResult::kStop;
							});
					}
				}
			}

			if (!hit && a_caster) {
				for (auto* body : Targeting::ActorsNearPoint(a_caster, a_v.pos, a_v.radius, nullptr)) {
					if (!body) {
						continue;
					}
					if (ReadLoadedWater(body, water, height) || body->IsInWater()) {
						hit = true;
						if (body->IsInWater() && std::abs(height - a_v.pos.z) > a_v.radius) {
							height = body->GetPosition().z;
						}
						break;
					}
				}
			}

			if (!hit || std::abs(a_v.pos.z - height) > a_v.radius * 1.35f) {
				return;
			}

			const auto mat = MatFromWater(water);
			MixIngested(a_v, mat, std::min(0.85f, 2.8f * std::max(a_dt, 0.016f)));

			a_v.illusionPulse -= a_dt;
			if (a_v.illusionPulse > 0.0f) {
				return;
			}
			a_v.illusionPulse = 0.12f;
			if (FLP::Emit::BudgetRemaining() < 64u) {
				return;
			}

			const RE::NiPoint3 surface{ a_v.pos.x, a_v.pos.y, height };
			auto               toCore = a_v.pos - surface;
			if (toCore.Unitize() <= 0.0f) {
				toCore = { 0.0f, 0.0f, 1.0f };
			}
			const float speed = std::max(1.4f, FLP::Catalog::Speed(mat) * 0.90f);
			(void)FLP::Emit::SplashAt(surface.x, surface.y, surface.z, mat, 16u, speed * 0.65f);
			(void)FLP::Emit::EmitAt(
				surface.x, surface.y, surface.z,
				toCore.x, toCore.y, toCore.z,
				mat, 18u, speed);
			if (const auto spray = FLP::Catalog::BecomeGas(mat)) {
				(void)FLP::Emit::SplashAt(
					surface.x, surface.y, surface.z + 0.26f,
					spray, 10u, speed * 1.15f);
			}
			constexpr int kRing = 6;
			for (int i = 0; i < kRing; ++i) {
				const float ang = (static_cast<float>(i) / kRing) * kTwoPi + a_v.age * a_v.spinRate;
				const float rr = a_v.radius * 0.62f;
				const RE::NiPoint3 rim{
					a_v.pos.x + std::cos(ang) * rr,
					a_v.pos.y + std::sin(ang) * rr,
					height
				};
				auto dir = a_v.pos - rim;
				if (dir.Unitize() <= 0.0f) {
					dir = toCore;
				}
				(void)FLP::Emit::EmitAt(
					rim.x, rim.y, rim.z,
					dir.x, dir.y, dir.z,
					mat, 8u, speed);
			}
			SurfaceFlow::Seed(a_caster, surface, mat, 1.35f);
		}

		void SiphonHazards(Vortex& a_v, RE::Actor* a_caster, float a_dt)
		{
			if (!a_caster) {
				return;
			}
			auto* cell = a_caster->parentCell;
			if (!cell) {
				return;
			}
			const float reach = a_v.radius * 1.45f;
			const float pullU = a_v.pull * 0.55f;
			std::uint32_t pulled = 0;
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_v.pos.x, a_v.pos.y, a_v.pos.z),
				reach,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (pulled >= 8u || !a_ref) {
						return pulled >= 8u ?
							RE::BSContainer::ForEachResult::kStop :
							RE::BSContainer::ForEachResult::kContinue;
					}
					auto* base = a_ref->GetBaseObject().get();
					if (!base || !base->Is<RE::BGSHazard>()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const char* edid = base->GetFormEditorID();
					if (edid && (std::string_view{ edid }.starts_with("Arc_") ||
					             ContainsI(edid, "Marker"))) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto* hazard = base->As<RE::BGSHazard>();
					const char* name = hazard ?
						static_cast<RE::TESFullName*>(hazard)->GetFullName() :
						nullptr;
					const auto mat = MatFromLabel(edid && edid[0] ? edid : (name ? name : ""));
					auto pos = a_ref->GetPosition();
					auto to = a_v.pos - pos;
					const float dist = to.Length();
					if (dist > 0.06f && to.Unitize() > 0.0f) {
						const float step = std::min(dist, pullU * std::max(a_dt, 0.016f));
						pos = pos + to * step;
						MoveHazardRef(a_ref.get(), pos);
					} else {
						pos = a_v.pos;
						MoveHazardRef(a_ref.get(), pos);
					}
					auto dir = a_v.pos - pos;
					if (dir.Unitize() <= 0.0f) {
						dir = { 0.0f, 0.0f, 1.0f };
					}
					(void)FLP::Emit::EmitAt(
						pos.x,
						pos.y,
						pos.z,
						dir.x,
						dir.y,
						dir.z,
						mat,
						FLP::Catalog::IsGas(mat) ? 14u : 10u,
						std::max(1.2f, FLP::Catalog::Speed(mat) * 0.85f));
					MixIngested(a_v, mat, FLP::Catalog::IsGas(mat) ? 0.28f : 0.22f);
					const auto id = a_ref->GetFormID();
					if (std::find(a_v.siphoned.begin(), a_v.siphoned.end(), id) == a_v.siphoned.end()) {
						a_v.siphoned.push_back(id);
					}
					++pulled;
					return RE::BSContainer::ForEachResult::kContinue;
				});
		}

		void DriveGpuVortex(const Vortex& a_v)
		{
			const float pullU = a_v.pull * 0.40f;
			const float liftU = a_v.lift * 0.35f;
			const float spinU = a_v.spinRate * 0.4f;  // m/s^2 on FLP particles
			FLP::Particles::SetVortex(
				a_v.pos.x,
				a_v.pos.y,
				a_v.pos.z,
				a_v.radius * 1.15f,
				pullU,
				spinU,
				liftU);
		}

		void ScatterSiphoned(Vortex& a_v)
		{
			const float kick = a_v.scatter * 0.45f;
			for (const auto id : a_v.siphoned) {
				auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
				if (!ref) {
					continue;
				}
				auto away = ref->GetPosition() - a_v.pos;
				if (away.Unitize() <= 0.0f) {
					away = { 0.0f, 0.0f, 1.0f };
				}
				MoveHazardRef(ref, ref->GetPosition() + away * kick + RE::NiPoint3{ 0.0f, 0.0f, kick * 0.25f });
			}
			a_v.siphoned.clear();
		}

		void Paint(Vortex& a_v, float a_dt)
		{
			a_v.paintAcc += a_dt;
			if (a_v.paintAcc < 0.14f) {
				return;
			}
			a_v.paintAcc = 0.0f;
			const auto  mat = WindMat();
			const auto  axis = CylinderAxis(a_v);
			const float phase = a_v.age * a_v.spinRate * kTwoPi;
			RE::NiPoint3 radial{ std::cos(phase), std::sin(phase), 0.0f };
			radial -= axis * radial.Dot(axis);
			if (radial.Unitize() <= 0.0f) {
				radial = axis.UnitCross({ 1.0f, 0.0f, 0.0f });
				if (radial.Length() <= 0.001f) {
					radial = { 1.0f, 0.0f, 0.0f };
				}
			}
			auto tangent = axis.UnitCross(radial);
			if (tangent.Length() <= 0.001f) {
				tangent = { 0.0f, 1.0f, 0.0f };
			}
			const auto pos = a_v.pos + radial * (a_v.radius * 0.22f) + axis * 0.11f;
			(void)FLP::Emit::EmitAt(
				pos.x,
				pos.y,
				pos.z,
				tangent.x,
				tangent.y,
				tangent.z,
				mat,
				1u,
				6.5f,
				0.18f);
		}

		void CollapseVortex(Vortex& a_v, RE::Actor* a_caster)
		{
			if (a_v.collapsed) {
				return;
			}
			a_v.collapsed = true;
			StopLoop(a_v);
			const auto& cfg = Config::Get();
			const auto  mat = ElementMat(a_v);
			const float blastR = a_v.radius * (a_v.pattern == Pattern::kCollapseBurst ? 1.45f : 1.10f);
			const float impulse = a_v.scatter * (0.75f + a_v.spinRate * 0.04f);

			VisualFx::OverlayBurst(a_v.pos, WindMat(), 0.42f + a_v.scatter * 0.08f);
			MaterialFx::EmitDebris(a_v.pos, mat, 0.55f + a_v.scatter * 0.20f);
			if (a_v.ingestedMass > 0.10f && a_v.ingestedMat) {
				const auto n = static_cast<std::uint32_t>(
					std::clamp(18.0f + a_v.ingestedMass * 14.0f, 12.0f, 64.0f));
				(void)FLP::Emit::SplashAt(
					a_v.pos.x,
					a_v.pos.y,
					a_v.pos.z,
					a_v.ingestedMat,
					n,
					std::max(1.6f, FLP::Catalog::Speed(a_v.ingestedMat) * (0.90f + a_v.scatter * 0.25f)));
			}
			ScatterSiphoned(a_v);
			Audio::Play("field_burst", a_v.pos, false);

			if (!a_caster) {
				a_v.life = 0.0f;
				Remember(a_v.pos);
				return;
			}

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_v.pos,
				blastR,
				cfg.MiniTwisterHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (!victim->IsHostileToActor(a_caster) && !cfg.MiniTwisterHurtsFriendly()) {
					continue;
				}
				auto away = victim->GetPosition() - a_v.pos;
				if (away.Unitize() <= 0.0f) {
					away = { 0.0f, 0.0f, 1.0f };
				}
				if (a_v.pattern == Pattern::kCollapseBurst) {
					// Implode then eject — short inward kick then outward.
					(void)Motion::Push(victim, away * (-impulse * 0.35f));
				}
				(void)Motion::Push(
					victim,
					away * (impulse) +
						RE::NiPoint3{ 0.0f, 0.0f, a_v.lift * 0.25f });
				const float hit = std::min(
					cfg.MiniTwisterMaxDamage(),
					a_v.shearDps * 0.35f * a_v.scatter);
				if (hit > 0.35f) {
					Kinetics::ApplyDamage(victim, hit);
					MaterialFx::Wound(victim, hit * 0.55f, mat);
				}
				if (a_caster) {
					Kinetics::Track(victim, a_caster);
				}
			}

			if (a_v.chaosTagged || (!a_v.contact.projectile && (DevouringChaos::Active() || DevouringChaos::Armed()))) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_v.pos,
					a_v.charge.arcane,
					a_v.potential,
					DevouringChaos::Condition::Break,
					mat,
					false);
			}

			if (!a_v.contact.projectile) {
				Remember(a_v.pos);
				Triggers::ReportImpact();
				Triggers::RememberHit(a_v.pos);
			}
			a_v.life = 0.0f;
			a_v.potential = 0.0f;
		}

		// Cylinder wind: TotalForce = Spin(1/r) + Lift + Pull + Turbulence.
		// Forces every frame. Shear damage stays on fHitCooldown.
		void TickField(Vortex& a_v, RE::Actor* a_caster, float a_dt)
		{
			if (!a_caster || a_dt <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  mat = ElementMat(a_v);
			const auto  wind = WindMat();
			const auto  axis = CylinderAxis(a_v);
			const float pullU = a_v.pull;
			const float liftU = a_v.lift;
			const float spinU = a_v.spinRate * kTwoPi * a_v.radius * 0.12f;
			const float hitCd = cfg.MiniTwisterHitCooldown();
			float       turb = cfg.MiniTwisterTurbulence();
			if (a_v.wildTagged || a_v.charge.wild || (!a_v.contact.projectile && (Wildmagic::Active()))) {
				turb = std::min(0.20f, turb * 1.85f + 0.04f);
			}
			const float core = std::max(0.17f, a_v.radius * 0.12f);
			const float columnH = a_v.radius * 1.75f;

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_v.pos,
				a_v.radius,
				cfg.MiniTwisterHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}

				const auto  delta = victim->GetPosition() - a_v.pos;
				const float along = delta.Dot(axis);
				if (std::abs(along) > columnH) {
					continue;
				}
				auto radialOut = delta - axis * along;
				float r = radialOut.Length();
				if (r > a_v.radius) {
					continue;
				}
				if (r < 0.015f) {
					radialOut = axis.UnitCross({ 1.0f, 0.0f, 0.0f });
					if (radialOut.Length() <= 0.001f) {
						radialOut = { 1.0f, 0.0f, 0.0f };
					}
					r = 0.015f;
				} else {
					radialOut /= r;
				}
				const auto inward = radialOut * -1.0f;
				auto tangent = axis.UnitCross(inward);
				if (tangent.Length() <= 0.001f) {
					tangent = { 0.0f, 1.0f, 0.0f };
				}

				const float lin = std::clamp(1.0f - (r / a_v.radius), 0.12f, 1.0f);
				const float inv = std::clamp(a_v.radius / std::max(r, core), 0.50f, 3.0f);

				RE::NiPoint3 force =
					inward * (pullU * lin) +
					axis * (liftU * lin) +
					tangent * (spinU * inv);
				if (turb > 0.001f) {
					const float mag = std::max(force.Length(), 0.015f) * turb;
					const float t = a_v.age + static_cast<float>(victim->GetFormID());
					force.x += SignedNoise(t, 0.13f) * mag;
					force.y += SignedNoise(t, 0.71f) * mag;
					force.z += SignedNoise(t, 1.37f) * mag * 0.45f;
				}
				(void)Motion::Push(victim, force * a_dt);

				const bool hostile = victim->IsHostileToActor(a_caster);
				if (!hostile && !cfg.MiniTwisterHurtsFriendly()) {
					continue;
				}
				if (IsImmune(a_v, victim->GetFormID())) {
					continue;
				}

				const float shear = a_v.shearDps * hitCd * lin;
				const float concentrate = 1.0f + a_v.ingestedMass * 0.22f * cfg.MiniTwisterIngestDpsMul();
				if (shear > 0.05f) {
					const float capped = std::min(shear * concentrate, cfg.MiniTwisterMaxDamage());
					a_v.contact.Apply(a_caster, victim);
					Kinetics::ApplyDamage(victim, capped);
					MaterialFx::Wound(victim, capped * 0.65f, mat);
					if (a_v.charge.energyLeach || (!a_v.contact.projectile && (EnergyLeach::Live()))) {
						(void)EnergyLeach::OnHit(
							a_caster, victim, victim->GetPosition(), 0.0f, &a_v.charge);
					}
					if (a_v.charge.material && a_v.charge.material != wind) {
						MaterialFx::Soak(
							victim,
							a_v.charge.material,
							capped * 0.22f * lin,
							MaterialFx::WantsDetach(a_v.charge.material));
					}
					if (a_v.ingestedMass > 0.12f && a_v.ingestedMat) {
						const float soak = std::min(
							48.0f,
							(8.0f + FLP::Catalog::MergeDamage(a_v.ingestedMat) * 40.0f) *
								a_v.ingestedMass * lin * cfg.MiniTwisterIngestDpsMul());
						MaterialFx::Soak(victim, a_v.ingestedMat, soak, MaterialFx::WantsDetach(a_v.ingestedMat));
						Kinetics::ApplyDamage(victim, soak * 0.45f);
					}
					if (a_caster) {
						Kinetics::Track(victim, a_caster);
					}
				}
				MakeImmune(a_v, victim->GetFormID(), hitCd);
			}
		}

		void TagPayloads(Vortex& a_v, const std::vector<RE::SpellItem*>* a_payloads)
		{
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (!payload) {
					continue;
				}
				a_v.payloads.push_back(payload->GetFormID());
				if (payload->HasKeywordString(Targeting::kGravityMatrixKeyword)) {
					a_v.gravityTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kDevouringChaosKeyword)) {
					a_v.chaosTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kSpirallyKeyword)) {
					a_v.spirallyTrail = true;
				}
				if (payload->HasKeywordString(Targeting::kClusterBombKeyword)) {
					a_v.clusterTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kChargedRunesKeyword)) {
					a_v.runeTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kWildmagicKeyword)) {
					a_v.wildTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kEnergyLeachKeyword)) {
					a_v.charge.energyLeach = true;
				}
				if (payload->HasKeywordString(Targeting::kGroundburstKeyword)) {
					a_v.charge.groundburst = true;
				}
			}
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint,
		const RE::NiPoint3*                a_origin)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		if (!Enabled()) {
			return false;
		}
		const auto traits = SpellForms::TraitsFor(a_spell);
		const bool impact = traits.tuning.projectileImpact && traits.tuning.variant == "MiniTwister";
		if (impact && !a_origin) return false;
		const float cost = impact ? traits.impactCost : Construct::LastCost();
		if (!impact && !Spells::TriggerBranch()) {
			REX::WARN(
				"[MiniTwister] '{}' is a spell trigger: it only fires from a hanging branch, not a root tap.",
				a_spell->GetFullName());
			return false;
		}

		const auto& cfg = Config::Get();
		const auto  emitters = std::max<std::uint32_t>(1, a_projectiles);
		const float fatten = std::sqrt(static_cast<float>(emitters)) *
			(impact ? 1.f : LobbingGrenade::EnvPayloadMul());

		// uMaxLive counts main columns only; helix trail drops have their own cap.
		while (static_cast<std::size_t>(std::ranges::count_if(g_vortices, [](const Vortex& v) { return !v.trail; })) >=
		       cfg.MiniTwisterMaxLive()) {
			const auto main = std::ranges::find_if(g_vortices, [](const Vortex& v) { return !v.trail; });
			if (main == g_vortices.end()) {
				break;
			}
			auto* oldest = main->caster ? RE::TESForm::LookupByID<RE::Actor>(main->caster) : nullptr;
			CollapseVortex(*main, oldest);
			g_vortices.erase(main);
		}

		auto origin = a_caster->GetPosition();
		origin.z += 0.57f;  // metres
		if (a_origin) {
			origin = *a_origin;
			origin.z += 0.34f;
		} else {
			RE::NiPoint3 hit;
			if (Triggers::LastHit(hit)) {
				origin = hit;
				origin.z += 0.34f;
			}
		}

		const float share = cost;
		const float fill = share > 0.0f ?
			std::clamp(share / std::max(1.0f, cfg.MiniTwisterChargeRef()), 0.0f, 1.5f) :
			0.5f;
		const bool overpressure = fill > 1.0f || ContainsI(a_hint, "Overpressure");

		Vortex v;
		v.caster = a_caster->GetFormID();
		v.spell = impact ? 0u : a_spell->GetFormID();
		v.pattern = PatternOf(a_hint, overpressure);
		v.pos = origin;
		v.contact.Bind(a_spell);
		v.radius = cfg.MiniTwisterRadius() * fatten * v.contact.radius;
		v.spinRate = cfg.MiniTwisterSpinRate();
		v.lift = cfg.MiniTwisterLift();
		v.pull = cfg.MiniTwisterPull();
		v.shearDps = cfg.MiniTwisterShearDps() * fatten;
		v.life = v.contact.Bound() ? cfg.MiniTwisterTime() * v.contact.duration : cfg.FormLifeSeconds(a_spell);
		if (!v.contact.Bound() && v.life < 0.50f) {
			v.life = cfg.MiniTwisterTime();
		}
		v.scatter = cfg.MiniTwisterScatterImpulse();
		v.charge = impact ? FieldDelivery::Charge(cost, 4.0f * fatten,
			FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u)) : Construct::Make(cost, 4.0f * fatten);
		v.potential = share * 0.35f;
		v.gravityTagged = v.charge.gravityMatrix;
		v.chaosTagged = v.charge.devouringChaos;
		v.spirallyTrail = v.charge.spirally;
		v.clusterTagged = v.charge.clusterBomb;
		v.wildTagged = v.charge.wild;
		TagPayloads(v, a_payloads);
		ApplyPatternMul(v);
		ApplyOverpressure(v, fill);
		ApplySynergy(v);
		if (v.pattern == Pattern::kHorizontalSpin) {
			v.axis = AimFlat(a_caster);
		}
		v.radius = std::clamp(v.radius, 1.0f, 8.0f * fatten);  // metres
		v.life = std::clamp(v.life, 0.50f, 12.0f);
		v.contact.Prepare(v.life, cfg.MiniTwisterHitCooldown());

		if (!impact) Construct::Spawn(a_caster, v.life);
		Remember(origin);
		g_vortices.push_back(std::move(v));
		auto& live = g_vortices.back();
		live.loopSound = Audio::Play("field_loop", live.pos, true);
		Audio::Play("field_open", live.pos, false);
		Paint(live, 0.14f);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[MiniTwister] trigger '{}' pattern {} r={:.1f}m life={:.2f} x{}",
				a_spell->GetFullName(),
				static_cast<int>(g_vortices.back().pattern),
				g_vortices.back().radius,
				g_vortices.back().life,
				emitters);
		}
		return true;
	}

	void TrailAlong(
		RE::Actor*                        a_caster,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		float                             a_stepped,
		float&                            a_acc,
		float                             a_potential)
	{
		const auto& cfg = Config::Get();
		if (!a_caster || a_stepped <= 0.0f || cfg.MiniTwisterTrailMax() == 0) {
			return;
		}
		RE::SpellItem* twister = nullptr;
		for (const auto id : a_payloads) {
			auto* s = id ? RE::TESForm::LookupByID<RE::SpellItem>(id) : nullptr;
			if (s && Targeting::IsMiniTwisterSpell(s)) {
				twister = s;
				break;
			}
		}
		if (!twister) {
			return;
		}
		a_acc += a_stepped;
		const float spacing = cfg.MiniTwisterTrailSpacing();
		if (a_acc < spacing) {
			return;
		}
		a_acc = std::fmod(a_acc, spacing);

		// Oldest trail drop goes first; main columns are never touched.
		while (static_cast<std::size_t>(std::ranges::count_if(g_vortices, [](const Vortex& v) { return v.trail; })) >=
		       cfg.MiniTwisterTrailMax()) {
			const auto oldest = std::ranges::find_if(g_vortices, [](const Vortex& v) { return v.trail; });
			if (oldest == g_vortices.end()) {
				break;
			}
			auto* owner = oldest->caster ? RE::TESForm::LookupByID<RE::Actor>(oldest->caster) : nullptr;
			CollapseVortex(*oldest, owner);
			g_vortices.erase(oldest);
		}

		Vortex v;
		v.caster = a_caster->GetFormID();
		v.spell = twister->GetFormID();
		v.trail = true;  // no payloads: a trail column cannot drop further trails
		v.pattern = Pattern::kVerticalCyclone;
		v.pos = a_pos;
		v.radius = std::clamp(cfg.MiniTwisterRadius() * cfg.MiniTwisterTrailRadiusMul(), 0.5f, 4.0f);
		v.spinRate = cfg.MiniTwisterSpinRate();
		v.lift = cfg.MiniTwisterLift() * 0.6f;
		v.pull = cfg.MiniTwisterPull() * 0.6f;
		v.shearDps = cfg.MiniTwisterShearDps() * cfg.MiniTwisterTrailRadiusMul();
		v.life = std::clamp(cfg.MiniTwisterTime() * cfg.MiniTwisterTrailLifeMul(), 0.25f, 6.0f);
		v.scatter = cfg.MiniTwisterScatterImpulse() * 0.5f;
		v.potential = std::max(0.0f, a_potential) * 0.05f;
		v.spirallyTrail = true;
		g_vortices.push_back(std::move(v));
		Paint(g_vortices.back(), 0.10f);
	}

	bool LastImpact(RE::NiPoint3& a_out)
	{
		if (!g_haveImpact) {
			return false;
		}
		a_out = g_lastImpact;
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_vortices.empty() || a_seconds <= 0.0f) {
			return;
		}
		for (auto& v : g_vortices) {
			if (v.life <= 0.0f || v.collapsed) {
				continue;
			}
			auto* caster = v.caster ? RE::TESForm::LookupByID<RE::Actor>(v.caster) : nullptr;
			v.age += a_seconds;
			v.life -= a_seconds;
			for (auto& entry : v.immune) {
				entry.remaining -= a_seconds;
			}
			v.immune.erase(
				std::remove_if(
					v.immune.begin(),
					v.immune.end(),
					[](const Immune& a_e) { return a_e.remaining <= 0.0f; }),
				v.immune.end());

			if (v.loopSound) {
				Audio::Move(v.loopSound, v.pos);
			}
			Paint(v, a_seconds);
			if (Config::Get().MiniTwisterIngestFluids()) {
				DrinkFluids(v, a_seconds);
				SiphonIllusionWater(v, caster, a_seconds);
				SiphonHazards(v, caster, a_seconds);
			}
			DriveGpuVortex(v);
			TickField(v, caster, a_seconds);
			if (ChargedRunes::Count() > 0) {
				ChargedRunes::FeedStorm(v.pos, v.radius, a_seconds);
			}
			if (v.life <= 0.0f) {
				CollapseVortex(v, caster);
			}
		}
		g_vortices.erase(
			std::remove_if(
				g_vortices.begin(),
				g_vortices.end(),
				[](const Vortex& a_v) { return a_v.life <= 0.0f || a_v.collapsed; }),
			g_vortices.end());
		if (g_vortices.empty()) {
			FLP::Particles::ClearVortex();
		}
	}

	std::size_t Count()
	{
		return g_vortices.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& v : g_vortices) {
			total += v.potential + v.charge.potential;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		if (a_fraction <= 0.0f) {
			return 0.0f;
		}
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& v : g_vortices) {
			taken += Construct::TakePotential(v.charge, frac);
			taken += v.potential * frac;
			v.potential *= (1.0f - frac);
		}
		return taken;
	}

	void Collapse()
	{
		for (auto& v : g_vortices) {
			auto* caster = v.caster ? RE::TESForm::LookupByID<RE::Actor>(v.caster) : nullptr;
			CollapseVortex(v, caster);
		}
		g_vortices.clear();
		FLP::Particles::ClearVortex();
	}

	void Clear()
	{
		for (auto& v : g_vortices) {
			StopLoop(v);
		}
		g_vortices.clear();
		g_haveImpact = false;
		FLP::Particles::ClearVortex();
	}
}
