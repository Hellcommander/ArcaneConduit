#include "BurgeoningGrowth.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Kinetics.h"
#include "LobbingGrenade.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "PlanetContext.h"
#include "Spells.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"
#include "VisualFx.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"
#include "ParticleSim.h"

#include "RE/A/Actor.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiPoint.h"
#include "RE/N/NiTransform.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESFullName.h"
#include "RE/T/TESObjectREFR.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::BurgeoningGrowth
{
	namespace
	{
		constexpr float kTwoPi = 6.28318530718f;
		constexpr float kBloomAt = 0.65f;
		constexpr std::uint32_t kShellN = 6;
		constexpr std::uint32_t kVineN = 6;
		constexpr std::uint32_t kPodN = 3;

		enum class Pattern : std::uint8_t
		{
			kRadialBloom,
			kSpiralGrowth,
			kRootWeb,
			kPodCluster
		};

		struct Hold
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Patch
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Pattern                    pattern{ Pattern::kRadialBloom };
			RE::NiPoint3               pos;
			float                      radiusCap{ 4.0f }; // metres
			float                      radius{ 0.34f };   // metres
			float                      rate{ 3.5f };      // m/s
			float                      bind{ 80.0f };
			float                      bloomDmg{ 16.0f };
			float                      life0{ 3.0f };
			float                      life{ 3.0f };
			float                      age{ 0.0f };
			float                      biomass{ 0.0f };
			float                      nutrient{ 0.0f };
			float                      potential{ 0.0f };
			float                      envMul{ 1.0f };
			std::uint32_t              loopSound{ 0 };
			RE::TESFormID              meshRef{ 0 };
			bool                       meshDiscovered{ false };
			std::uint32_t              shellsBroken{ 0 };
			std::uint32_t              vinesBroken{ 0 };
			std::uint32_t              podsBroken{ 0 };
			bool                       hullCracked{ false };
			float                      sapFill{ 1.0f };
			std::uint32_t              bloomsDone{ 0 };
			bool                       magmaTagged{ false };
			bool                       electricTagged{ false };
			bool                       gravityTagged{ false };
			bool                       chaosTagged{ false };
			bool                       decayed{ false };
			Construct::Charge          charge{};
			std::vector<Hold>          bound;
			float                      paintAcc{ 0.0f };
			float                      nutrientAcc{ 0.0f };
		};

		std::vector<Patch> g_patches;
		RE::NiPoint3       g_lastImpact{};
		bool               g_haveImpact{ false };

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
			return Config::Get().BurgeoningGrowthEnabled();
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
		}

		void StopLoop(Patch& a_p)
		{
			if (a_p.loopSound) {
				Audio::Release(a_p.loopSound);
				a_p.loopSound = 0;
			}
		}

		[[nodiscard]] RE::TESObjectREFR* MeshOf(const Patch& a_p)
		{
			if (!a_p.meshRef) {
				return nullptr;
			}
			return RE::TESForm::LookupByID<RE::TESObjectREFR>(a_p.meshRef);
		}

		[[nodiscard]] RE::NiAVObject* MeshRoot3D(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			const auto  lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}

		void MoveMeshRef(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_pos)
		{
			if (!a_ref) {
				return;
			}
			a_ref->data.location = a_pos;
			auto* root = MeshRoot3D(a_ref);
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

		void DiscardMesh(Patch& a_p)
		{
			if (auto* ref = MeshOf(a_p)) {
				(void)VmBridge::DeleteConstruct(ref);
			}
			a_p.meshRef = 0;
			a_p.meshDiscovered = false;
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			static std::unordered_map<RE::TESFormID, RE::TESFormID> cache;
			if (!a_spell) {
				return 0;
			}
			const auto key = a_spell->GetFormID();
			if (const auto it = cache.find(key); it != cache.end()) {
				return it->second;
			}
			RE::TESFormID resolved = 0;
			for (const auto& form : Config::Get().Forms()) {
				if (form.hazardEditorID.empty()) {
					continue;
				}
				auto* candidate = SFCF::Forms::ByEditorID(form.spellEditorID);
				if (!candidate || candidate->GetFormID() != key) {
					continue;
				}
				if (auto* hazard = SFCF::Forms::ByEditorID(form.hazardEditorID)) {
					resolved = hazard->GetFormID();
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
		}

		[[nodiscard]] bool IsHeld(const Patch& a_p, RE::TESFormID a_id)
		{
			for (const auto& entry : a_p.bound) {
				if (entry.id == a_id && entry.remaining > 0.0f) {
					return true;
				}
			}
			return false;
		}

		void HoldFor(Patch& a_p, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_p.bound) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_p.bound.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] std::uint32_t GelMat()
		{
			if (const auto id = FLP::Catalog::Lookup("gel")) {
				return *id;
			}
			return Construct::LastMaterial() ? Construct::LastMaterial() : 14u;
		}

		[[nodiscard]] std::uint32_t EmberMat()
		{
			if (const auto id = FLP::Catalog::Lookup("ember")) {
				return *id;
			}
			return GelMat();
		}

		[[nodiscard]] std::uint32_t PlasmaMat()
		{
			if (const auto id = FLP::Catalog::Lookup("plasma")) {
				return *id;
			}
			return GelMat();
		}

		[[nodiscard]] std::uint32_t VeinMat(const Patch& a_p)
		{
			if (a_p.magmaTagged) {
				return EmberMat();
			}
			if (a_p.electricTagged) {
				return PlasmaMat();
			}
			if (a_p.chaosTagged) {
				if (const auto id = FLP::Catalog::Lookup("tar")) {
					return *id;
				}
			}
			return a_p.charge.material ? a_p.charge.material : GelMat();
		}

		void EnsureMeshSegments(Patch& a_p, RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return;
			}
			if (!a_p.meshDiscovered || !FLP::Morph::HasSegments(a_ref)) {
				(void)FLP::Morph::Discover(a_ref);
				a_p.meshDiscovered = FLP::Morph::HasSegments(a_ref);
			}
		}

		void PeelNamed(
			Patch&             a_p,
			RE::TESObjectREFR* a_ref,
			std::string_view   a_name,
			float              a_impulse)
		{
			if (!a_ref || a_name.empty()) {
				return;
			}
			(void)a_p;
			RE::NiPoint3 outward{ 0.0f, 0.0f, 1.0f };
			std::mt19937                          rng{ std::random_device{}() };
			std::uniform_real_distribution<float> u(-0.55f, 0.55f);
			RE::NiPoint3                          jitter{ u(rng), u(rng), u(rng) * 0.35f };
			if (jitter.Unitize() > 0.0f) {
				outward = outward + jitter * 0.65f;
				(void)outward.Unitize();
			}
			const float impulse = std::max(0.35f, a_impulse);
			(void)FLP::Morph::DetachSegment(
				a_ref,
				a_name,
				outward.x * impulse,
				outward.y * impulse,
				outward.z * impulse + 0.25f);
		}

		void VentSap(Patch& a_p, float a_share, bool a_final)
		{
			if (a_share <= 0.0f || a_p.sapFill <= 0.0f) {
				return;
			}
			const float take = std::min(a_p.sapFill, std::max(0.0f, a_share));
			a_p.sapFill = std::max(0.0f, a_p.sapFill - take);
			const auto  mat = VeinMat(a_p);
			const float pressure = 0.50f + take * (a_final ? 1.40f : 0.90f);
			const auto  n = static_cast<std::uint32_t>(std::clamp(
				take * (a_final ? 90.0f : 22.0f),
				a_final ? 16.0f : 4.0f,
				a_final ? 160.0f : 36.0f));
			const float speed = std::max(FLP::Catalog::Speed(mat), 0.85f) * pressure;
			(void)FLP::Emit::SplashAt(a_p.pos.x, a_p.pos.y, a_p.pos.z, mat, n, speed);
			if (a_final) {
				(void)FLP::Emit::EmitAt(
					a_p.pos.x,
					a_p.pos.y,
					a_p.pos.z,
					0.0f,
					0.0f,
					0.55f,
					mat,
					n / 2,
					speed * 0.75f);
			}
		}

		void SyncMesh(Patch& a_p)
		{
			auto* ref = MeshOf(a_p);
			if (!ref) {
				if (a_p.meshRef) {
					a_p.meshRef = 0;
					a_p.meshDiscovered = false;
				}
				return;
			}
			MoveMeshRef(ref, a_p.pos);
			EnsureMeshSegments(a_p, ref);
			const float fill = std::clamp(a_p.radius / std::max(a_p.radiusCap, 1.0f), 0.0f, 1.0f);
			FLP::Morph::MorphTo(ref, fill * 0.45f + a_p.sapFill * 0.20f, 0.14f);
		}

		// Peel Shell_* as the patch expands, then Vine_* after half the husk.
		// Matches FLP MULTI_MESH tags (break=detach, leak=gel).
		void ReleasePlatesFromGrowth(Patch& a_p)
		{
			auto* ref = MeshOf(a_p);
			if (!ref) {
				return;
			}
			EnsureMeshSegments(a_p, ref);
			if (!a_p.meshDiscovered) {
				return;
			}

			const float growth = std::clamp(a_p.radius / std::max(a_p.radiusCap, 1.0f), 0.0f, 1.0f);
			const auto  wantShells = static_cast<std::uint32_t>(
				std::floor(growth * static_cast<float>(kShellN) + 1e-4f));
			const float plateShare = 1.0f / static_cast<float>(kShellN);

			while (a_p.shellsBroken < wantShells && a_p.shellsBroken < kShellN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Shell_%02u", a_p.shellsBroken);
				PeelNamed(a_p, ref, name, 1.4f + growth);
				++a_p.shellsBroken;
				VentSap(a_p, plateShare * 0.35f, false);
			}

			if (a_p.shellsBroken * 2 < kShellN) {
				return;
			}
			const float vineSpan = static_cast<float>(kShellN);
			const float vineProgress = std::clamp(
				(static_cast<float>(a_p.shellsBroken) - vineSpan * 0.5f) / (vineSpan * 0.5f),
				0.0f,
				1.0f);
			const auto wantVines = static_cast<std::uint32_t>(
				std::floor(vineProgress * static_cast<float>(kVineN) + 1e-4f));
			while (a_p.vinesBroken < wantVines && a_p.vinesBroken < kVineN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Vine_%02u", a_p.vinesBroken);
				PeelNamed(a_p, ref, name, 1.1f);
				++a_p.vinesBroken;
				VentSap(a_p, plateShare * 0.18f, false);
			}
		}

		void ReleasePods(Patch& a_p)
		{
			auto* ref = MeshOf(a_p);
			if (!ref) {
				return;
			}
			EnsureMeshSegments(a_p, ref);
			while (a_p.podsBroken < kPodN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Pod_%02u", a_p.podsBroken);
				PeelNamed(a_p, ref, name, 1.8f);
				++a_p.podsBroken;
			}
			if (!a_p.hullCracked) {
				(void)FLP::Morph::Damage(ref, "Core", 48.0f);
				a_p.hullCracked = true;
			}
			VentSap(a_p, 0.35f, false);
		}

		void ReleaseAllPlates(Patch& a_p)
		{
			auto* ref = MeshOf(a_p);
			if (!ref) {
				return;
			}
			EnsureMeshSegments(a_p, ref);
			while (a_p.shellsBroken < kShellN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Shell_%02u", a_p.shellsBroken);
				PeelNamed(a_p, ref, name, 2.0f);
				++a_p.shellsBroken;
			}
			while (a_p.vinesBroken < kVineN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Vine_%02u", a_p.vinesBroken);
				PeelNamed(a_p, ref, name, 1.6f);
				++a_p.vinesBroken;
			}
			while (a_p.podsBroken < kPodN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Pod_%02u", a_p.podsBroken);
				PeelNamed(a_p, ref, name, 2.0f);
				++a_p.podsBroken;
			}
			(void)FLP::Morph::Damage(ref, "Core", 999.0f);
			(void)FLP::Morph::DetachSegment(ref, "Core", 0.0f, 0.0f, 0.8f);
			a_p.hullCracked = true;
			VentSap(a_p, a_p.sapFill, true);
		}

		[[nodiscard]] Pattern PatternOf(std::string_view a_hint, bool a_overgrowth)
		{
			if (a_overgrowth ||
			    ContainsI(a_hint, "Overgrowth") ||
			    ContainsI(a_hint, "Overcharge") ||
			    ContainsI(a_hint, "OnBreak") ||
			    // The broken-kind trigger runes are named OnSnap and Snap Nova.
			    ContainsI(a_hint, "Snap") ||
			    ContainsI(a_hint, "Break")) {
				return Pattern::kPodCluster;
			}
			if (ContainsI(a_hint, "Kill") || ContainsI(a_hint, "Corpse") ||
			    ContainsI(a_hint, "Root")) {
				return Pattern::kRootWeb;
			}
			if (ContainsI(a_hint, "Timer") || ContainsI(a_hint, "Delay") ||
			    ContainsI(a_hint, "Spiral")) {
				return Pattern::kSpiralGrowth;
			}
			return Pattern::kRadialBloom;
		}

		void ApplyPatternMul(Patch& a_p)
		{
			switch (a_p.pattern) {
			case Pattern::kSpiralGrowth:
				a_p.radiusCap *= 0.90f;
				a_p.rate *= 1.20f;
				a_p.bind *= 1.25f;
				a_p.bloomDmg *= 0.85f;
				a_p.life *= 1.10f;
				break;
			case Pattern::kRootWeb:
				a_p.radiusCap *= 1.20f;
				a_p.rate *= 0.75f;
				a_p.bind *= 1.40f;
				a_p.bloomDmg *= 0.70f;
				a_p.life *= 1.15f;
				break;
			case Pattern::kPodCluster:
				a_p.radiusCap *= 0.80f;
				a_p.rate *= 1.10f;
				a_p.bind *= 0.70f;
				a_p.bloomDmg *= 1.45f;
				a_p.life *= 0.85f;
				break;
			case Pattern::kRadialBloom:
			default:
				a_p.bloomDmg *= 1.15f;
				break;
			}
		}

		void ApplyOvergrowth(Patch& a_p, float a_fill)
		{
			if (a_fill > 1.0f) {
				a_p.pattern = Pattern::kPodCluster;
				a_p.rate *= 1.55f;
				a_p.radiusCap *= 1.40f;
				a_p.bloomDmg *= 1.50f;
				a_p.life *= 0.80f;
				return;
			}
			if (a_fill >= 0.85f) {
				a_p.rate *= 1.20f;
				a_p.radiusCap *= 1.15f;
				a_p.bloomDmg *= 1.20f;
				a_p.life *= 1.10f;
				return;
			}
			if (a_fill < 0.50f) {
				a_p.rate *= 0.85f;
				a_p.radiusCap *= 0.90f;
				a_p.bloomDmg *= 0.80f;
				a_p.life *= 0.90f;
			}
		}

		void ApplySynergy(Patch& a_p)
		{
			if (a_p.gravityTagged || GravityMatrix::Count() > 0) {
				if (GravityMatrix::Encloses(a_p.pos) || a_p.gravityTagged) {
					const auto mode = GravityMatrix::LiveMode();
					if (mode == GravityMatrix::Mode::Attract) {
						a_p.radiusCap *= 0.85f;
						a_p.bind *= 1.25f;
					} else if (mode == GravityMatrix::Mode::Repel) {
						a_p.rate *= 1.25f;
						a_p.radiusCap *= 1.15f;
						a_p.bind *= 0.80f;
					}
				}
			}
		}

		[[nodiscard]] float EnvMul(const RE::NiPoint3& a_pos)
		{
			float mul = std::clamp(PlanetContext::FloraScale(), 0.55f, 1.45f);
			if (PlanetContext::FloraScale() < 0.70f) {
				mul *= 0.55f;
			}
			if (const auto sample = FLP::Particles::At(a_pos.x, a_pos.y, a_pos.z);
			    sample.count > 0 && sample.material >= 0) {
				const auto mat = static_cast<std::uint32_t>(sample.material);
				if (FLP::Catalog::IsLiquid(mat)) {
					mul *= 1.20f;
				}
			}
			return std::clamp(mul, 0.40f, 1.80f);
		}

		void TagPayloads(Patch& a_p, const std::vector<RE::SpellItem*>* a_payloads)
		{
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (!payload) {
					continue;
				}
				a_p.payloads.push_back(payload->GetFormID());
				if (payload->HasKeywordString(Targeting::kMagmaOrbKeyword)) {
					a_p.magmaTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kElectricOrbKeyword)) {
					a_p.electricTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kGravityMatrixKeyword)) {
					a_p.gravityTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kDevouringChaosKeyword)) {
					a_p.chaosTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kEnergyLeachKeyword)) {
					a_p.charge.energyLeach = true;
				}
				if (payload->HasKeywordString(Targeting::kGroundburstKeyword)) {
					a_p.charge.groundburst = true;
				}
			}
		}

		void PullToward(
			RE::Actor*          a_caster,
			RE::Actor*          a_victim,
			const RE::NiPoint3& a_dest,
			float               a_stiffness)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			auto dir = a_dest - a_victim->GetPosition();
			const float dist = dir.Unitize();
			if (dist <= 0.06f) { // metres
				return;
			}
			const auto yank = Kinetics::Solve(
				Kinetics::MassOf(a_victim),
				dist,
				a_stiffness,
				Config::Get().ChainMaxSpeed(),
				1u);
			if (yank.impulse <= 0.0f) {
				return;
			}
			(void)Motion::Limp(a_victim);
			if (!Motion::Push(a_victim, dir * yank.speed)) {
				(void)Motion::Yank(a_victim, a_caster, yank.impulse);
			}
			Triggers::SampleTension(yank.speed);
			Construct::StoreEnergy(yank.energy);
			Construct::Wound(yank.energy * Config::Get().ConstructTensionStress());
			Kinetics::Track(a_victim, a_caster);
		}

		void Paint(Patch& a_p, float a_dt)
		{
			a_p.paintAcc += a_dt;
			if (a_p.paintAcc < 0.10f) {
				return;
			}
			a_p.paintAcc = 0.0f;
			const auto mat = VeinMat(a_p);
			const float r = std::max(0.17f, a_p.radius); // metres
			const float ang = a_p.age * (a_p.pattern == Pattern::kSpiralGrowth ? 4.2f : 1.6f);
			const std::uint32_t n = a_p.pattern == Pattern::kPodCluster ? 6u : 4u;
			for (std::uint32_t i = 0; i < n; ++i) {
				const float t = ang + (kTwoPi * static_cast<float>(i) / static_cast<float>(n));
				const float lift = a_p.pattern == Pattern::kRootWeb ? 0.09f : (0.26f + std::sin(t) * 0.14f); // metres
				const float cx = std::cos(t);
				const float sy = std::sin(t);
				RE::NiPoint3 p{
					a_p.pos.x + cx * r,
					a_p.pos.y + sy * r,
					a_p.pos.z + lift
				};
				(void)FLP::Emit::EmitAt(p.x, p.y, p.z, cx, sy, 0.15f, mat, 8u, 1.4f);
			}
			VisualFx::Overlay(a_p.pos, { 0.0f, 0.0f, 1.0f }, mat, 14u, r, 0.16f);
		}

		void BloomBurst(Patch& a_p, RE::Actor* a_caster, float a_share)
		{
			const auto& cfg = Config::Get();
			const auto  mat = VeinMat(a_p);
			const float r = std::max(a_p.radius, 0.57f); // metres
			ReleasePods(a_p);
			VisualFx::OverlayBurst(a_p.pos, mat, std::clamp(r / 4.0f, 0.45f, 1.6f));
			Audio::Play("burgeoning_bloom", a_p.pos, false);
			(void)FLP::Emit::SplashAt(a_p.pos.x, a_p.pos.y, a_p.pos.z, mat, 18u, 2.2f);

			if (!a_caster) {
				return;
			}
			float dmg = a_p.bloomDmg * a_share * (1.0f + a_p.nutrient * 0.15f);
			dmg = std::min(dmg, cfg.BurgeoningGrowthMaxDamage());
			dmg = PlanetContext::Damage(dmg);
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_p.pos,
				r,
				cfg.BurgeoningGrowthHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (!victim->IsHostileToActor(a_caster) && !cfg.BurgeoningGrowthHurtsFriendly()) {
					continue;
				}
				Kinetics::ApplyDamage(victim, dmg);
				MaterialFx::Wound(victim, dmg * 0.55f, mat);
				if (a_p.charge.energyLeach || EnergyLeach::Live()) {
					(void)EnergyLeach::OnHit(
						a_caster, victim, victim->GetPosition(), 0.0f, &a_p.charge);
				}
				MaterialFx::Soak(victim, mat, dmg * 0.35f, MaterialFx::WantsDetach(mat));
				Kinetics::Track(victim, a_caster);
			}
		}

		void OnBloom(Patch& a_p, RE::Actor* a_caster)
		{
			const float share = a_p.pattern == Pattern::kPodCluster ? 0.40f : 1.0f;
			BloomBurst(a_p, a_caster, share);
			++a_p.bloomsDone;
		}

		void OnDecay(Patch& a_p, RE::Actor* a_caster)
		{
			if (a_p.decayed) {
				return;
			}
			a_p.decayed = true;
			StopLoop(a_p);
			ReleaseAllPlates(a_p);
			DiscardMesh(a_p);
			const auto mat = VeinMat(a_p);
			(void)FLP::Emit::SplashAt(a_p.pos.x, a_p.pos.y, a_p.pos.z, mat, 12u, 1.6f);
			Audio::Play("burgeoning_burst", a_p.pos, false);

			if (a_caster) {
				const auto nearby = Targeting::ActorsNearPoint(
					a_caster,
					a_p.pos,
					a_p.radius,
					nullptr);
				for (auto* victim : nearby) {
					if (!victim || victim->IsDead()) {
						continue;
					}
					auto away = victim->GetPosition() - a_p.pos;
					if (away.Unitize() <= 0.0f) {
						away = { 0.0f, 0.0f, 1.0f };
					}
					(void)Motion::Push(victim, away * 8.0f); // m/s
				}
				if (a_p.chaosTagged || DevouringChaos::Active() || DevouringChaos::Armed()) {
					(void)DevouringChaos::OpenField(
						a_caster,
						a_p.pos,
						a_p.charge.arcane,
						a_p.potential,
						DevouringChaos::Condition::Break,
						mat,
						false);
				}
			}

			Remember(a_p.pos);
			Triggers::ReportImpact();
			Triggers::RememberHit(a_p.pos);
			a_p.life = 0.0f;
			a_p.potential = 0.0f;
		}

		void SiphonNutrient(Patch& a_p, RE::Actor* a_caster, float a_dt)
		{
			a_p.nutrientAcc += a_dt;
			if (a_p.nutrientAcc < 0.20f || !a_caster) {
				return;
			}
			a_p.nutrientAcc = 0.0f;
			const auto& cfg = Config::Get();
			float feed = 0.0f;
			const auto corpses = Targeting::CorpsesNearPoint(a_caster, a_p.pos, a_p.radius);
			feed += static_cast<float>(corpses.size()) * 0.18f;
			if (a_p.chaosTagged || DevouringChaos::Active()) {
				feed += 0.22f;
			}
			if (feed <= 0.0f) {
				return;
			}
			feed *= cfg.BurgeoningGrowthNutrient();
			a_p.nutrient += feed;
			a_p.biomass += feed * 12.0f;
			a_p.radiusCap = std::min(a_p.radiusCap * (1.0f + feed * 0.08f), 10.0f);
			a_p.life += feed * 0.12f;
			a_p.life0 = std::max(a_p.life0, a_p.life);
		}

		void TickBind(Patch& a_p, RE::Actor* a_caster, float a_dt)
		{
			if (!a_caster || a_dt <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			const float hitCd = cfg.BurgeoningGrowthHitCooldown();
			for (auto& entry : a_p.bound) {
				entry.remaining -= a_dt;
			}
			a_p.bound.erase(
				std::remove_if(
					a_p.bound.begin(),
					a_p.bound.end(),
					[](const Hold& a_h) { return a_h.remaining <= 0.0f; }),
				a_p.bound.end());

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_p.pos,
				a_p.radius,
				cfg.BurgeoningGrowthHurtsCaster() ? nullptr : a_caster);

			const float ang = a_p.age * 3.4f;
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (!victim->IsHostileToActor(a_caster) && !cfg.BurgeoningGrowthHurtsFriendly()) {
					continue;
				}
				if (IsHeld(a_p, victim->GetFormID())) {
					continue;
				}

				RE::NiPoint3 dest = a_p.pos;
				if (a_p.pattern == Pattern::kSpiralGrowth) {
					dest.x += std::cos(ang) * (a_p.radius * 0.35f);
					dest.y += std::sin(ang) * (a_p.radius * 0.35f);
					dest.z += 0.4f; // metres
				} else if (a_p.pattern == Pattern::kRootWeb) {
					dest.z = victim->GetPosition().z;
				} else if (a_p.gravityTagged && GravityMatrix::LiveMode() == GravityMatrix::Mode::Attract) {
					dest.z += 1.3f; // metres
				}
				PullToward(a_caster, victim, dest, a_p.bind);
				HoldFor(a_p, victim->GetFormID(), hitCd);

				if (a_p.magmaTagged) {
					MaterialFx::Soak(victim, EmberMat(), 4.5f * a_dt * 8.0f, false);
					Kinetics::ApplyDamage(victim, std::min(3.5f, cfg.BurgeoningGrowthMaxDamage() * 0.08f));
				}
			}

			if (a_p.electricTagged && nearby.size() >= 2) {
				std::uint32_t hops = 0;
				RE::Actor*    prev = nullptr;
				for (auto* victim : nearby) {
					if (!victim || victim->IsDead()) {
						continue;
					}
					if (!victim->IsHostileToActor(a_caster) && !cfg.BurgeoningGrowthHurtsFriendly()) {
						continue;
					}
					if (prev) {
						Kinetics::ApplyDamage(victim, std::min(5.0f, a_p.bloomDmg * 0.18f));
						MaterialFx::Soak(victim, PlasmaMat(), 6.0f, false);
						VisualFx::Overlay(victim->GetPosition(), prev->GetPosition() - victim->GetPosition(), PlasmaMat(), 8u, 0.6f, 0.08f);
						if (++hops >= 3) {
							break;
						}
					}
					prev = victim;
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
		if (!Spells::TriggerBranch()) {
			REX::WARN(
				"[BurgeoningGrowth] '{}' is a spell trigger: it only fires from a hanging branch, not a root tap.",
				a_spell->GetFullName());
			return false;
		}

		const auto& cfg = Config::Get();
		const auto  emitters = std::max<std::uint32_t>(1, a_projectiles);
		const float fatten = std::sqrt(static_cast<float>(emitters)) *
			LobbingGrenade::EnvPayloadMul();

		while (g_patches.size() >= cfg.BurgeoningGrowthMaxLive()) {
			auto* oldest = g_patches.front().caster ?
				RE::TESForm::LookupByID<RE::Actor>(g_patches.front().caster) :
				nullptr;
			OnDecay(g_patches.front(), oldest);
			g_patches.erase(g_patches.begin());
		}

		auto origin = a_caster->GetPosition();
		origin.z += 0.17f; // metres
		if (a_origin) {
			origin = *a_origin;
			origin.z += 0.11f; // metres
		} else {
			RE::NiPoint3 hit;
			if (Triggers::LastHit(hit)) {
				origin = hit;
				origin.z += 0.11f; // metres
			}
		}

		const float share = Construct::LastCost();
		const float fill = share > 0.0f ?
			std::clamp(share / std::max(1.0f, cfg.BurgeoningGrowthChargeRef()), 0.0f, 1.5f) :
			0.5f;
		const bool overgrowth = fill > 1.0f || ContainsI(a_hint, "Overgrowth");

		Patch p;
		p.caster = a_caster->GetFormID();
		p.spell = a_spell->GetFormID();
		p.pattern = PatternOf(a_hint, overgrowth);
		p.pos = origin;
		p.radiusCap = cfg.BurgeoningGrowthRadius() * fatten;
		p.radius = std::max(0.26f, p.radiusCap * 0.12f); // metres
		p.rate = cfg.BurgeoningGrowthRate();
		p.bind = cfg.BurgeoningGrowthBind();
		p.bloomDmg = cfg.BurgeoningGrowthBloomDamage() * fatten;
		p.life = cfg.BurgeoningGrowthTime();
		p.charge = Construct::Make(share, 6.0f * fatten);
		p.potential = share * 0.40f;
		p.biomass = p.potential * cfg.BurgeoningGrowthNutrient();
		p.magmaTagged = false;
		p.electricTagged = false;
		p.gravityTagged = p.charge.gravityMatrix;
		p.chaosTagged = p.charge.devouringChaos;
		TagPayloads(p, a_payloads);
		ApplyPatternMul(p);
		ApplyOvergrowth(p, fill);
		ApplySynergy(p);
		p.envMul = EnvMul(origin);
		p.rate *= p.envMul;
		p.life0 = p.life;
		p.radiusCap = std::clamp(p.radiusCap, 2.0f, 10.0f * fatten); // metres
		p.life = std::clamp(p.life, 1.0f, 6.0f);
		p.life0 = p.life;

		Construct::Spawn(a_caster, p.life);
		Remember(origin);
		g_patches.push_back(std::move(p));
		auto& live = g_patches.back();
		live.loopSound = Audio::Play("burgeoning_loop", live.pos, true);
		Audio::Play("burgeoning_open", live.pos, false);
		if (const auto hazard = HazardFor(a_spell)) {
			(void)VmBridge::PlaceTrackedHazardAt(hazard, a_caster, live.pos);
		}
		Paint(live, 0.14f);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[BurgeoningGrowth] trigger '{}' pattern {} r={:.2f}m life={:.2f} x{}",
				a_spell->GetFullName(),
				static_cast<int>(live.pattern),
				live.radiusCap,
				live.life,
				emitters);
		}
		return true;
	}

	void BindMesh(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		for (auto it = g_patches.rbegin(); it != g_patches.rend(); ++it) {
			if (it->meshRef != 0) {
				continue;
			}
			it->meshRef = a_ref->GetFormID();
			it->meshDiscovered = false;
			MoveMeshRef(a_ref, it->pos);
			EnsureMeshSegments(*it, a_ref);
			FLP::Morph::MorphTo(a_ref, 0.12f, 0.08f);
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[BurgeoningGrowth] bound growth mesh {:08X}.",
					it->meshRef);
			}
			return;
		}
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
		if (g_patches.empty() || a_seconds <= 0.0f) {
			return;
		}
		for (auto& p : g_patches) {
			if (p.life <= 0.0f || p.decayed) {
				continue;
			}
			auto* caster = p.caster ? RE::TESForm::LookupByID<RE::Actor>(p.caster) : nullptr;
			p.age += a_seconds;
			p.life -= a_seconds;
			p.radius = std::min(p.radius + p.rate * a_seconds, p.radiusCap);
			if (p.loopSound) {
				Audio::Move(p.loopSound, p.pos);
			}
			SyncMesh(p);
			ReleasePlatesFromGrowth(p);
			Paint(p, a_seconds);
			SiphonNutrient(p, caster, a_seconds);
			TickBind(p, caster, a_seconds);

			const float bloomGate = p.life0 * kBloomAt;
			if (p.pattern == Pattern::kPodCluster) {
				const float marks[3] = { p.life0 * 0.45f, p.life0 * 0.65f, p.life0 * 0.85f };
				if (p.bloomsDone < 3 && p.age >= marks[p.bloomsDone]) {
					OnBloom(p, caster);
				}
			} else if (p.bloomsDone == 0 && p.age >= bloomGate) {
				OnBloom(p, caster);
			}

			if (p.life <= 0.0f) {
				OnDecay(p, caster);
			}
		}
		g_patches.erase(
			std::remove_if(
				g_patches.begin(),
				g_patches.end(),
				[](const Patch& a_p) { return a_p.life <= 0.0f || a_p.decayed; }),
			g_patches.end());
	}

	std::size_t Count()
	{
		return g_patches.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& p : g_patches) {
			total += p.potential + p.charge.potential;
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
		for (auto& p : g_patches) {
			taken += Construct::TakePotential(p.charge, frac);
			taken += p.potential * frac;
			p.potential *= (1.0f - frac);
		}
		return taken;
	}

	void Collapse()
	{
		for (auto& p : g_patches) {
			auto* caster = p.caster ? RE::TESForm::LookupByID<RE::Actor>(p.caster) : nullptr;
			if (p.bloomsDone == 0) {
				OnBloom(p, caster);
			}
			OnDecay(p, caster);
		}
		g_patches.clear();
	}

	void Clear()
	{
		for (auto& p : g_patches) {
			StopLoop(p);
			DiscardMesh(p);
		}
		g_patches.clear();
		g_haveImpact = false;
	}
}
