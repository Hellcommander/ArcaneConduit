#include "ChainSpan.h"
#include "HostOfChains.h"
#include "FieldImpact.h"
#include "SpellCraft.h"
#include "SpellForms.h"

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
#include "Targeting.h"
#include "Triggers.h"
#include "Twining.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"
#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiPoint.h"
#include "RE/N/NiTransform.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESFullName.h"
#include "RE/T/TESObjectREFR.h"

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

namespace ARC::HostOfChains
{
	namespace
	{
		constexpr float kTwoPi = 6.28318530718f;
		constexpr std::uint32_t kShellN = 6;
		constexpr std::uint32_t kChainN = 8;
		// Ensnare: coil the primary immediately, then lash after ~0.5s.
		// Hop 2 (pulled by a branch) does not propagate.
		constexpr float         kSpreadDelay = 0.45f;
		constexpr std::uint8_t  kMaxPropagateHop = 1;
		constexpr float         kChest = 1.15f;  // metres

		enum class Pattern : std::uint8_t
		{
			kWeave,
			kRend,
			kConduit,
			kNova
		};

		struct Link
		{
			RE::TESFormID  id{ 0 };
			RE::TESFormID  from{ 0 };
			std::uint8_t   hop{ 0 };
			float          rest{ 0.0f };
			float          rest0{ 0.0f };
			float          energy{ 0.0f };
			float          hitCd{ 0.0f };
			bool           corpse{ false };
            ChainDynamics::Span cable{};
		};

		struct Web
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			RE::TESFormID              host{ 0 };
			std::vector<RE::TESFormID> payloads;
			Pattern                    pattern{ Pattern::kWeave };
			bool                       spread{ false };
			RE::NiPoint3               pos;
			float                      radiusCap{ 6.0f };  // metres
			float                      radius{ 0.69f };  // metres
			float                      maxLinks{ 4.0f };
			float                      tension{ 400.0f };
			float                      energyPerLink{ 8.0f };
			float                      propRate{ 0.80f };
			float                      collapseAt{ 48.0f };
			float                      crush{ 12.0f };
			float                      pulse{ 10.0f };
			float                      chainCharge{ 0.0f };
			float                      potential{ 0.0f };
			float                      life0{ 4.0f };
			float                      life{ 4.0f };
			float                      age{ 0.0f };
			std::uint32_t              loopSound{ 0 };
			RE::TESFormID              meshRef{ 0 };
			bool                       meshDiscovered{ false };
			std::uint32_t              shellsBroken{ 0 };
			std::uint32_t              chainsBroken{ 0 };
			bool                       hullCracked{ false };
			bool                       magmaTagged{ false };
			bool                       electricTagged{ false };
			bool                       gravityTagged{ false };
			bool                       chaosTagged{ false };
			bool                       clusterTagged{ false };
			bool                       collapsed{ false };
			Construct::Charge          charge{};
			std::vector<Link>          links;
			float                      paintAcc{ 0.0f };
			float                      propAcc{ 0.0f };
			float                      pulseAcc{ 0.0f };
			float                      feedAcc{ 0.0f };
		};

		std::vector<Web> g_webs;
		RE::NiPoint3     g_lastImpact{};
		bool             g_haveImpact{ false };

		struct PendingHang
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> extras;
			std::uint32_t              projectiles{ 1 };
			std::string                hint;
			float                      life{ 8.0f };
		};

		std::vector<PendingHang> g_hangs;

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
			return Config::Get().HostOfChainsEnabled();
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
		}

		void StopLoop(Web& a_web)
		{
			if (a_web.loopSound) {
				Audio::Release(a_web.loopSound);
				a_web.loopSound = 0;
			}
		}

		[[nodiscard]] RE::TESObjectREFR* MeshOf(const Web& a_web)
		{
			if (!a_web.meshRef) {
				return nullptr;
			}
			return RE::TESForm::LookupByID<RE::TESObjectREFR>(a_web.meshRef);
		}

		[[nodiscard]] RE::NiPoint3 ChestOf(RE::Actor* a_body)
		{
			if (!a_body) {
				return {};
			}
			auto p = a_body->GetPosition();
			p.z += kChest;
			return p;
		}

		[[nodiscard]] RE::NiPoint3 SourcePos(const Web& a_web, RE::TESFormID a_from)
		{
			if (a_from) {
				if (auto* body = RE::TESForm::LookupByID<RE::Actor>(a_from)) {
					return ChestOf(body);
				}
			}
			if (a_web.host) {
				if (auto* host = RE::TESForm::LookupByID<RE::Actor>(a_web.host)) {
					return ChestOf(host);
				}
			}
			return a_web.pos;
		}

		[[nodiscard]] RE::TESObjectREFR* StreamSrc(const Web& a_web, RE::TESFormID a_from)
		{
			if (a_from) {
				if (auto* body = RE::TESForm::LookupByID<RE::Actor>(a_from)) {
					return body;
				}
			}
			return MeshOf(a_web);
		}

		[[nodiscard]] RE::NiPoint3 Facing(RE::Actor* a_caster)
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

		[[nodiscard]] RE::NiPoint3 WhipOrigin(
			RE::Actor*          a_caster,
			const RE::NiPoint3* a_given,
			float               a_reach)
		{
			if (a_given) {
				auto p = *a_given;
				p.z += 0.11f;  // metres
				return p;
			}
			const float reach = std::max(a_reach, 2.0f);  // metres
			if (auto* prey = Targeting::CombatTarget(a_caster)) {
				if (prey->GetPosition().GetDistance(a_caster->GetPosition()) <= reach) {
					return ChestOf(prey);
				}
			}
			if (auto* prey = Targeting::NearestHostile(a_caster, reach)) {
				return ChestOf(prey);
			}
			RE::NiPoint3 hit;
			if (Triggers::LastHit(hit) &&
			    hit.GetDistance(a_caster->GetPosition()) <= reach) {
				hit.z += 0.11f;
				return hit;
			}
			auto p = a_caster->GetPosition();
			p.z += kChest;
			return p + (Facing(a_caster) * std::min(reach, 6.0f));
		}

		void RideHost(Web& a_web)
		{
			if (!a_web.host) {
				return;
			}
			auto* host = RE::TESForm::LookupByID<RE::Actor>(a_web.host);
			if (!host) {
				a_web.host = 0;
				return;
			}
			a_web.pos = ChestOf(host);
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

		void DiscardMesh(Web& a_web)
		{
			if (auto* ref = MeshOf(a_web)) {
				(void)VmBridge::DeleteConstruct(ref);
			}
			a_web.meshRef = 0;
			a_web.meshDiscovered = false;
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			return SpellForms::ProfileHazard(a_spell);
		}

		[[nodiscard]] std::uint32_t IronMat()
		{
			if (const auto id = FLP::Catalog::Lookup("iron")) {
				return *id;
			}
			if (const auto id = FLP::Catalog::Lookup("alloy")) {
				return *id;
			}
			return Construct::LastMaterial() ? Construct::LastMaterial() : 1u;
		}

		[[nodiscard]] std::uint32_t EmberMat()
		{
			if (const auto id = FLP::Catalog::Lookup("ember")) {
				return *id;
			}
			return IronMat();
		}

		[[nodiscard]] std::uint32_t PlasmaMat()
		{
			if (const auto id = FLP::Catalog::Lookup("plasma")) {
				return *id;
			}
			return IronMat();
		}

		[[nodiscard]] std::uint32_t VeinMat(const Web& a_web)
		{
			if (a_web.magmaTagged) {
				return EmberMat();
			}
			if (a_web.electricTagged) {
				return PlasmaMat();
			}
			if (a_web.chaosTagged) {
				if (const auto id = FLP::Catalog::Lookup("tar")) {
					return *id;
				}
			}
			if (a_web.gravityTagged) {
				if (const auto id = FLP::Catalog::Lookup("magnetite")) {
					return *id;
				}
			}
			return a_web.charge.material ? a_web.charge.material : IronMat();
		}

		void EnsureMeshSegments(Web& a_web, RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return;
			}
			if (!a_web.meshDiscovered || !FLP::Morph::HasSegments(a_ref)) {
				(void)FLP::Morph::Discover(a_ref);
				a_web.meshDiscovered = FLP::Morph::HasSegments(a_ref);
			}
		}

		void PeelNamed(
			Web&               a_web,
			RE::TESObjectREFR* a_ref,
			std::string_view   a_name,
			float              a_impulse)
		{
			if (!a_ref || a_name.empty()) {
				return;
			}
			(void)a_web;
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

		void VentIron(Web& a_web, float a_share)
		{
			if (a_share <= 0.0f) {
				return;
			}
			const auto mat = VeinMat(a_web);
			const auto n = static_cast<std::uint32_t>(std::clamp(a_share * 28.0f, 4.0f, 36.0f));
			(void)FLP::Emit::SplashAt(a_web.pos.x, a_web.pos.y, a_web.pos.z, mat, n, 1.15f);
		}

		void SyncMesh(Web& a_web)
		{
			auto* ref = MeshOf(a_web);
			if (!ref) {
				if (a_web.meshRef) {
					a_web.meshRef = 0;
					a_web.meshDiscovered = false;
				}
				return;
			}
			MoveMeshRef(ref, a_web.pos);
			EnsureMeshSegments(a_web, ref);
			const float fill = std::clamp(
				a_web.chainCharge / std::max(a_web.collapseAt, 1.0f),
				0.0f,
				1.0f);
			FLP::Morph::MorphTo(ref, fill * 0.50f, 0.12f);
		}

		void ReleasePlatesFromCharge(Web& a_web)
		{
			auto* ref = MeshOf(a_web);
			if (!ref) {
				return;
			}
			EnsureMeshSegments(a_web, ref);
			if (!a_web.meshDiscovered) {
				return;
			}

			const float fill = std::clamp(
				a_web.chainCharge / std::max(a_web.collapseAt, 1.0f),
				0.0f,
				1.0f);
			const auto wantShells = static_cast<std::uint32_t>(
				std::floor(fill * static_cast<float>(kShellN) + 1e-4f));
			while (a_web.shellsBroken < wantShells && a_web.shellsBroken < kShellN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Shell_%02u", a_web.shellsBroken);
				PeelNamed(a_web, ref, name, 1.5f + fill);
				++a_web.shellsBroken;
				VentIron(a_web, 0.18f);
			}

			if (!a_web.hullCracked && fill >= 0.55f) {
				(void)FLP::Morph::Damage(ref, "Core", 48.0f);
				a_web.hullCracked = true;
			}
		}

		void SnapChainStub(Web& a_web)
		{
			auto* ref = MeshOf(a_web);
			if (!ref || a_web.chainsBroken >= kChainN) {
				return;
			}
			EnsureMeshSegments(a_web, ref);
			char name[24]{};
			std::snprintf(name, sizeof(name), "Chain_%02u", a_web.chainsBroken);
			PeelNamed(a_web, ref, name, 1.8f);
			++a_web.chainsBroken;
		}

		void ReleaseAllPlates(Web& a_web)
		{
			auto* ref = MeshOf(a_web);
			if (!ref) {
				return;
			}
			EnsureMeshSegments(a_web, ref);
			while (a_web.shellsBroken < kShellN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Shell_%02u", a_web.shellsBroken);
				PeelNamed(a_web, ref, name, 2.1f);
				++a_web.shellsBroken;
			}
			while (a_web.chainsBroken < kChainN) {
				char name[24]{};
				std::snprintf(name, sizeof(name), "Chain_%02u", a_web.chainsBroken);
				PeelNamed(a_web, ref, name, 1.7f);
				++a_web.chainsBroken;
			}
			(void)FLP::Morph::Damage(ref, "Core", 999.0f);
			(void)FLP::Morph::DetachSegment(ref, "Core", 0.0f, 0.0f, 0.8f);
			a_web.hullCracked = true;
			VentIron(a_web, 1.0f);
		}

		[[nodiscard]] Pattern PatternOf(std::string_view a_hint, bool a_overcharge)
		{
			if (a_overcharge ||
			    ContainsI(a_hint, "Overcharge") ||
			    ContainsI(a_hint, "Collapse") ||
			    ContainsI(a_hint, "OnBreak") ||
			    // The broken-kind trigger runes are named OnSnap and Snap Nova.
			    ContainsI(a_hint, "Snap") ||
			    ContainsI(a_hint, "Break") ||
			    ContainsI(a_hint, "Nova")) {
				return Pattern::kNova;
			}
			if (ContainsI(a_hint, "Kill") || ContainsI(a_hint, "Corpse") ||
			    ContainsI(a_hint, "Rend") || ContainsI(a_hint, "Absorb")) {
				return Pattern::kRend;
			}
			if (ContainsI(a_hint, "Timer") || ContainsI(a_hint, "Delay") ||
			    ContainsI(a_hint, "Conduit") || ContainsI(a_hint, "Pulse")) {
				return Pattern::kConduit;
			}
			return Pattern::kWeave;
		}

		void ApplyPatternMul(Web& a_web)
		{
			switch (a_web.pattern) {
			case Pattern::kRend:
				a_web.radiusCap *= 1.15f;
				a_web.maxLinks *= 0.85f;
				a_web.crush *= 1.35f;
				a_web.pulse *= 0.80f;
				a_web.propRate *= 1.20f;
				a_web.life *= 0.90f;
				break;
			case Pattern::kConduit:
				a_web.radiusCap *= 0.90f;
				a_web.energyPerLink *= 1.40f;
				a_web.pulse *= 1.45f;
				a_web.crush *= 0.75f;
				a_web.propRate *= 0.70f;
				a_web.life *= 1.15f;
				break;
			case Pattern::kNova:
				a_web.radiusCap *= 0.80f;
				a_web.crush *= 0.70f;
				a_web.pulse *= 1.20f;
				a_web.collapseAt *= 0.55f;
				a_web.life *= 0.75f;
				break;
			case Pattern::kWeave:
			default:
				a_web.maxLinks *= 1.15f;
				a_web.crush *= 1.10f;
				a_web.tension *= 1.10f;
				break;
			}
		}

		void ApplyOvercharge(Web& a_web, float a_fill)
		{
			if (a_fill > 1.0f) {
				a_web.pattern = Pattern::kNova;
				a_web.chainCharge *= 1.45f;
				a_web.collapseAt *= 0.70f;
				a_web.life *= 0.80f;
				return;
			}
			if (a_fill >= 0.85f) {
				a_web.chainCharge *= 1.20f;
				a_web.maxLinks *= 1.15f;
				a_web.life *= 1.10f;
				return;
			}
			if (a_fill < 0.50f) {
				a_web.chainCharge *= 0.80f;
				a_web.maxLinks *= 0.85f;
				a_web.life *= 0.90f;
			}
		}

		void ApplySynergy(Web& a_web)
		{
			if (a_web.gravityTagged || GravityMatrix::Count() > 0) {
				if (GravityMatrix::Encloses(a_web.pos) || a_web.gravityTagged) {
					const auto mode = GravityMatrix::LiveMode();
					if (mode == GravityMatrix::Mode::Attract) {
						a_web.radiusCap *= 0.80f;
						a_web.maxLinks *= 1.25f;
						a_web.tension *= 1.20f;
					} else if (mode == GravityMatrix::Mode::Repel) {
						a_web.radiusCap *= 1.20f;
						a_web.propRate *= 1.15f;
					} else if (mode == GravityMatrix::Mode::Spin) {
						a_web.crush *= 1.20f;
					}
				}
			}
			if (Twining::Count() > 0) {
				a_web.propRate *= 1.10f;
			}
		}

		void TagPayloads(Web& a_web, const std::vector<RE::SpellItem*>* a_payloads)
		{
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (!payload) {
					continue;
				}
				a_web.payloads.push_back(payload->GetFormID());
				if (payload->HasKeywordString(Targeting::kMagmaOrbKeyword)) {
					a_web.magmaTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kElectricOrbKeyword)) {
					a_web.electricTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kGravityMatrixKeyword)) {
					a_web.gravityTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kDevouringChaosKeyword)) {
					a_web.chaosTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kClusterBombKeyword)) {
					a_web.clusterTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kEnergyLeachKeyword)) {
					a_web.charge.energyLeach = true;
				}
				if (payload->HasKeywordString(Targeting::kGroundburstKeyword)) {
					a_web.charge.groundburst = true;
				}
			}
		}

		[[nodiscard]] bool HasLink(const Web& a_web, RE::TESFormID a_id)
		{
			for (const auto& link : a_web.links) {
				if (link.id == a_id) {
					return true;
				}
			}
			return false;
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
			auto        dir = a_dest - a_victim->GetPosition();
			const float dist = dir.Unitize();
			if (dist <= 0.06f) {  // metres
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

		void PaintSpan(
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_to,
			std::uint32_t       a_mat,
			float               a_braid,
			float               a_ang,
			int                 a_beads,
            const ChainDynamics::Span* cable = nullptr)
		{
			auto        span = a_to - a_from;
			const float len = span.Unitize();
			if (len <= 0.11f) {  // metres
				return;
			}
			const int n = std::clamp(a_beads, 6, 18);
			const RE::NiPoint3 side{ -span.y, span.x, 0.0f };
			const auto count = static_cast<std::uint32_t>(a_braid > 0.0f ? 5u : 4u);
			for (int i = 1; i < n; ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(n);
				auto        p = a_from + (span * (len * t));
				if (cable && cable->line.distance > .001f)
                    p = cable->line.sample(t * cable->line.distance);
                else
                    p.z -= std::sin(t * 3.14159265f) * 0.2f;
				if (a_braid > 0.0f) {
					p = p + (side * (std::sin(a_ang + t * kTwoPi) * 0.23f * a_braid));
				}
				(void)FLP::Emit::EmitAt(p.x, p.y, p.z, span.x, span.y, span.z * 0.35f, a_mat, count, 1.15f);
			}
		}

		void LashVisual(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, std::uint32_t a_mat)
		{
			auto dir = a_to - a_from;
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 0.0f, 1.0f };
			}
			VisualFx::Overlay(a_from, dir, a_mat, 14u, 1.80f, 0.14f);
			VisualFx::Overlay(a_to, dir * -1.0f, a_mat, 12u, 1.55f, 0.12f);
			PaintSpan(a_from, a_to, a_mat, 0.0f, 0.0f, 14);
			(void)FLP::Emit::SplashAt(a_from.x, a_from.y, a_from.z, a_mat, 10u, 1.6f);
		}

		void Paint(Web& a_web, float a_dt)
		{
			a_web.paintAcc += a_dt;
			if (a_web.paintAcc < 0.08f) {
				return;
			}
			a_web.paintAcc = 0.0f;
			const auto mat = VeinMat(a_web);
			VisualFx::Overlay(a_web.pos, { 0.0f, 0.0f, 1.0f }, mat, 10u, 0.95f, 0.12f);

			const float braid = Twining::Count() > 0 ? 0.55f : 0.0f;
			const float ang = a_web.age * 5.0f;
			for (const auto& link : a_web.links) {
				auto* body = RE::TESForm::LookupByID<RE::Actor>(link.id);
				if (!body) {
					continue;
				}
				const auto to = ChestOf(body);
				if (link.hop == 0) {
					VisualFx::Overlay(to, { 0.0f, 0.0f, 1.0f }, mat, 8u, 0.70f, 0.10f);
				}
				const auto from = SourcePos(a_web, link.from);
				auto        span = to - from;
				const float len = span.Unitize();
				if (len <= 0.11f) {  // metres
					continue;
				}
				const int beads = static_cast<int>(std::clamp(len / 0.4f, 8.0f, 16.0f));
				PaintSpan(from, to, mat, braid, ang, beads, &link.cable);
                if (link.cable.line.wrapped) continue;
				if (auto* src = StreamSrc(a_web, link.from)) {
					(void)FLP::Emit::StreamToward(src, body, mat, 10u, 1.35f);
				}
			}
		}

		void TickLinks(Web& a_web, RE::Actor* a_caster, float a_dt)
		{
			if (!a_caster || a_dt <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			const float hitCd = cfg.HostOfChainsHitCooldown();
			const float restMul = a_web.pattern == Pattern::kWeave ?
				0.42f :
				(a_web.pattern == Pattern::kConduit ? 0.70f : 0.88f);
			const bool spin = a_web.gravityTagged &&
				GravityMatrix::LiveMode() == GravityMatrix::Mode::Spin;

			RE::NiPoint3 centroid = a_web.pos;
			std::uint32_t liveN = 0;

			for (auto it = a_web.links.begin(); it != a_web.links.end();) {
				auto* victim = RE::TESForm::LookupByID<RE::Actor>(it->id);
				if (!victim) {
					if (it->id == a_web.host) {
						a_web.host = 0;
					}
					it = a_web.links.erase(it);
					continue;
				}
				it->corpse = victim->IsDead();
				const auto  src = SourcePos(a_web, it->from);
				const auto  at = ChestOf(victim);
				const float dist = at.GetDistance(src);
				it->rest = std::max(0.34f, it->rest + ((it->rest0 * restMul) - it->rest) * std::min(1.0f, a_dt * 1.8f));
				// The host is the first physical connection, even with one enemy.
                // Branch-only pull and overextension rules remain separate.
                const bool overextended = it->hop > 0 &&
                    (dist > it->rest * 2.80f || dist > a_web.radiusCap * 1.35f);
                if (overextended || victim->parentCell != a_caster->parentCell ||
                    !LiveProjectile::AdvanceSpan(it->cable,a_caster,src,at,a_dt,
                        it->hop ? it->rest : it->rest0,VeinMat(a_web))) {
                    if(it->id==a_web.host) a_web.host=0;
                    VisualFx::Overlay(at, src - at, VeinMat(a_web), 10u, 1.40f, 0.10f);
					Audio::Play("hostofchains_snap", at, false);
					SnapChainStub(a_web);
					it = a_web.links.erase(it);
					continue;
				}
				const float stretch = std::max(0.0f, dist - it->rest);
				if (it->hop > 0 && stretch * a_web.tension > a_web.tension * it->rest0 * 1.15f && stretch > 1.15f) {
					VisualFx::Overlay(at, src - at, VeinMat(a_web), 10u, 1.40f, 0.10f);
					Audio::Play("hostofchains_snap", at, false);
					SnapChainStub(a_web);
					it = a_web.links.erase(it);
					continue;
				}

				if (!it->corpse) {
					if (!victim->IsHostileToActor(a_caster) && !cfg.HostOfChainsHurtsFriendly()) {
						++it;
						continue;
					}
					(void)Motion::Limp(victim);
					if (it->hop > 0) {
						PullToward(a_caster, victim, src, a_web.tension * 0.22f*(1.f+.1f*it->cable.load));
					}
					if (spin && it->hop > 0) {
						auto radial = at - src;
						radial.z = 0.0f;
						if (radial.Unitize() > 0.0f) {
							const RE::NiPoint3 tangent{ -radial.y, radial.x, 0.0f };
							(void)Motion::Push(victim, tangent * 9.0f);  // m/s
						}
					}
					it->hitCd -= a_dt;
					if (it->hitCd <= 0.0f && (it->hop == 0 || stretch > 0.17f)) {
						const float crush = std::min(
							a_web.crush * (1.0f + stretch / std::max(it->rest, 0.34f) * 0.35f),
							cfg.HostOfChainsMaxDamage());
						Kinetics::ApplyDamage(victim, PlanetContext::Damage(crush));
						it->hitCd = hitCd;
						if (a_web.charge.energyLeach || EnergyLeach::Live()) {
							(void)EnergyLeach::OnHit(
								a_caster, victim, at, 0.0f, &a_web.charge);
						}
						if (a_web.magmaTagged) {
							MaterialFx::Soak(victim, EmberMat(), 6.0f, false);
						}
					}
					centroid = centroid + at;
					++liveN;
				}
				++it;
			}

			if (!a_web.host && liveN > 0 && a_web.pattern != Pattern::kConduit) {
				centroid = centroid * (1.0f / static_cast<float>(liveN + 1));
				a_web.pos = a_web.pos + ((centroid - a_web.pos) * std::min(1.0f, a_dt * 1.4f));
			}
		}

		[[nodiscard]] bool CanBind(const Web& a_web, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return false;
			}
			if (HasLink(a_web, a_victim->GetFormID())) {
				return false;
			}
			const auto& cfg = Config::Get();
			if (a_victim->GetFormID() == a_caster->GetFormID() && !cfg.HostOfChainsHurtsCaster()) {
				return false;
			}
			if (a_victim->IsDead()) {
				return true;
			}
			return a_victim->IsHostileToActor(a_caster) || cfg.HostOfChainsHurtsFriendly();
		}

		bool BindLink(
			Web&         a_web,
			RE::Actor*   a_caster,
			RE::Actor*   a_victim,
			RE::TESFormID a_from,
			std::uint8_t a_hop)
		{
			if (!CanBind(a_web, a_caster, a_victim)) {
				return false;
			}
			const auto cap = static_cast<std::size_t>(std::clamp(a_web.maxLinks, 1.0f, 8.0f));
			if (a_web.links.size() >= cap) {
				return false;
			}
			const auto fromPos = SourcePos(a_web, a_from);
			Link       link;
			link.id = a_victim->GetFormID();
			link.from = a_from;
			link.hop = a_hop;
			link.rest0 = std::max(0.57f, ChestOf(a_victim).GetDistance(fromPos));
			link.rest = link.rest0;
			link.energy = std::min(a_web.energyPerLink, a_web.chainCharge);
			a_web.chainCharge = std::max(0.0f, a_web.chainCharge - link.energy);
			link.corpse = a_victim->IsDead();
			a_web.links.push_back(link);

			if (Config::Get().TetherShaders()) {
				if (auto* shader = SFCF::Forms::ByEditorID(Config::Get().HookedShader())) {
					(void)VmBridge::PlayShader(shader->GetFormID(), a_victim, a_web.life);
				}
			}
			(void)Motion::Limp(a_victim);
			const auto mat = VeinMat(a_web);
			if (a_hop == 0) {
				VisualFx::Overlay(ChestOf(a_victim), { 0.0f, 0.0f, 1.0f }, mat, 12u, 1.10f, 0.16f);
			} else {
				LashVisual(fromPos, ChestOf(a_victim), mat);
				Audio::Play("hostofchains_pulse", ChestOf(a_victim), false);
				if (auto* src = StreamSrc(a_web, a_from)) {
					(void)FLP::Emit::StreamToward(src, a_victim, mat, 16u, 1.8f);
				}
			}
			return true;
		}

		void LatchHost(Web& a_web, RE::Actor* a_caster)
		{
			if (!a_caster || a_web.host) {
				return;
			}
			const auto& cfg = Config::Get();
			RE::Actor*  pick = nullptr;

			if (a_web.pattern == Pattern::kRend) {
				const auto corpses = Targeting::CorpsesNearPoint(a_caster, a_web.pos, a_web.radiusCap);
				if (!corpses.empty() && corpses.front()) {
					pick = corpses.front();
				}
			}
			if (!pick) {
				if (auto* combat = Targeting::CombatTarget(a_caster)) {
					if (combat->GetPosition().GetDistance(a_web.pos) <= 2.0f && CanBind(a_web, a_caster, combat)) {
						pick = combat;
					}
				}
			}
			if (!pick) {
				const auto nearby = Targeting::ActorsNearPoint(
					a_caster,
					a_web.pos,
					a_web.radiusCap,
					cfg.HostOfChainsHurtsCaster() ? nullptr : a_caster);
				for (auto* victim : nearby) {
					if (CanBind(a_web, a_caster, victim)) {
						pick = victim;
						break;
					}
				}
			}
			if (!pick) {
				return;
			}
			a_web.host = pick->GetFormID();
			a_web.pos = ChestOf(pick);
			(void)BindLink(a_web, a_caster, pick, a_caster->GetFormID(), 0);
		}

		void LashFrom(Web& a_web, RE::Actor* a_caster, RE::TESFormID a_source, std::uint8_t a_sourceHop)
		{
			if (!a_caster || a_sourceHop > kMaxPropagateHop) {
				return;
			}
			const auto cap = static_cast<std::size_t>(std::clamp(a_web.maxLinks, 1.0f, 8.0f));
			if (a_web.links.size() >= cap) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  origin = SourcePos(a_web, a_source);
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				origin,
				a_web.radiusCap,
				cfg.HostOfChainsHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : nearby) {
				if (!victim || a_web.links.size() >= cap) {
					break;
				}
				if (a_source && victim->GetFormID() == a_source) {
					continue;
				}
				(void)BindLink(a_web, a_caster, victim, a_source, static_cast<std::uint8_t>(a_sourceHop + 1));
			}
		}

		void FindAndLink(Web& a_web, RE::Actor* a_caster)
		{
			if (!a_caster) {
				return;
			}
			LatchHost(a_web, a_caster);
			if (a_web.age < kSpreadDelay) {
				return;
			}
			LashFrom(a_web, a_caster, a_web.host, 0);
			std::vector<RE::TESFormID> branches;
			branches.reserve(a_web.links.size());
			for (const auto& link : a_web.links) {
				if (link.hop == 1 && !link.corpse) {
					branches.push_back(link.id);
				}
			}
			for (const auto id : branches) {
				LashFrom(a_web, a_caster, id, 1);
			}
		}

		void Feed(Web& a_web, RE::Actor* a_caster, float a_dt)
		{
			a_web.feedAcc += a_dt;
			if (a_web.feedAcc < 0.22f || !a_caster) {
				return;
			}
			a_web.feedAcc = 0.0f;
			float feed = 0.0f;
			const auto corpses = Targeting::CorpsesNearPoint(a_caster, a_web.pos, a_web.radiusCap);
			feed += static_cast<float>(corpses.size()) * 0.22f;
			for (const auto& link : a_web.links) {
				if (link.corpse) {
					feed += 0.16f;
				}
			}
			if (a_web.chaosTagged || DevouringChaos::Active()) {
				feed += 0.20f;
				if (a_web.chaosTagged) {
					a_web.chainCharge *= 0.92f;
				}
			}
			if (feed <= 0.0f) {
				return;
			}
			a_web.chainCharge += feed * a_web.energyPerLink * 0.35f;
			a_web.life += feed * 0.08f;
			a_web.life0 = std::max(a_web.life0, a_web.life);
			if (a_web.links.size() < static_cast<std::size_t>(a_web.maxLinks)) {
				a_web.propAcc += 0.45f;
			}
		}

		void Pulse(Web& a_web, RE::Actor* a_caster, float a_dt)
		{
			a_web.pulseAcc += a_dt;
			const float gate = a_web.pattern == Pattern::kConduit ? 0.28f : 0.48f;
			if (a_web.pulseAcc < gate || !a_caster) {
				return;
			}
			a_web.pulseAcc = 0.0f;
			Audio::Play("hostofchains_pulse", a_web.pos, false);
			const auto& cfg = Config::Get();
			const float nodeMul = 1.0f + 0.12f * static_cast<float>(a_web.links.size());
			const auto  mat = VeinMat(a_web);
			std::uint32_t hops = 0;
			RE::Actor*    prev = nullptr;
			for (auto& link : a_web.links) {
				auto* victim = RE::TESForm::LookupByID<RE::Actor>(link.id);
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (!victim->IsHostileToActor(a_caster) && !cfg.HostOfChainsHurtsFriendly()) {
					continue;
				}
				if(!link.cable.ready()) continue;
                const float dmg = std::min(
					a_web.pulse * nodeMul * (0.55f + link.energy / std::max(a_web.energyPerLink, 1.0f) * 0.45f),
					cfg.HostOfChainsMaxDamage());
				Kinetics::ApplyDamage(victim, PlanetContext::Damage(dmg));
				const auto src = SourcePos(a_web, link.from);
				VisualFx::Overlay(victim->GetPosition(), src - victim->GetPosition(), mat, 8u, 0.90f, 0.10f);
				if (auto* from = StreamSrc(a_web, link.from); from && !link.cable.line.wrapped) {
					(void)FLP::Emit::StreamToward(from, victim, mat, 8u, 1.4f);
				}
				if (a_web.electricTagged && prev) {
					Kinetics::ApplyDamage(victim, std::min(5.0f, a_web.pulse * 0.22f));
					MaterialFx::Soak(victim, PlasmaMat(), 5.0f, false);
					VisualFx::Overlay(
						victim->GetPosition(),
						prev->GetPosition() - victim->GetPosition(),
						PlasmaMat(),
						8u,
						0.6f,
						0.08f);
					if (++hops >= 3) {
						break;
					}
				}
				prev = victim;
			}
		}

		void Propagate(Web& a_web, RE::Actor* a_caster, float a_dt)
		{
			LatchHost(a_web, a_caster);
			if (a_web.age < kSpreadDelay) {
				return;
			}
			if (!a_web.spread) {
				a_web.spread = true;
				a_web.propAcc = 1.0f;
			} else {
				a_web.propAcc += a_dt * a_web.propRate;
			}
			if (a_web.propAcc < 1.0f) {
				return;
			}
			a_web.propAcc = 0.0f;
			FindAndLink(a_web, a_caster);
		}

		void OnCollapse(Web& a_web, RE::Actor* a_caster)
		{
			if (a_web.collapsed) {
				return;
			}
			a_web.collapsed = true;
			StopLoop(a_web);
			ReleaseAllPlates(a_web);
			DiscardMesh(a_web);
			const auto  mat = VeinMat(a_web);
			const auto& cfg = Config::Get();
			const float n = std::max(1.0f, static_cast<float>(a_web.links.size()));
			const float rend = a_web.pattern == Pattern::kRend ? 1.40f : 1.0f;
			const float share = (a_web.chainCharge + a_web.potential) / n * rend;

			VisualFx::OverlayBurst(a_web.pos, mat, std::clamp(a_web.radius / 4.0f, 0.50f, 1.8f));
			Audio::Play("hostofchains_snap", a_web.pos, false);
			(void)FLP::Emit::SplashAt(a_web.pos.x, a_web.pos.y, a_web.pos.z, mat, 16u, 2.0f);

			if (a_caster) {
				for (auto& link : a_web.links) {
					auto* victim = RE::TESForm::LookupByID<RE::Actor>(link.id);
					if (!victim) {
						continue;
					}
					const auto at = victim->GetPosition();
					VisualFx::Overlay(at, a_web.pos - at, mat, 12u, 1.50f, 0.14f);
					if (!victim->IsDead()) {
						if (!victim->IsHostileToActor(a_caster) && !cfg.HostOfChainsHurtsFriendly()) {
							continue;
						}
						const float dmg = std::min(share + link.energy, cfg.HostOfChainsMaxDamage());
						Kinetics::ApplyDamage(victim, PlanetContext::Damage(dmg));
						auto away = at - a_web.pos;
						if (away.Unitize() <= 0.0f) {
							away = { 0.0f, 0.0f, 1.0f };
						}
						(void)Motion::Push(victim, away * (a_web.pattern == Pattern::kRend ? 14.0f : 8.0f));  // m/s
						Kinetics::Track(victim, a_caster);
					} else if (a_web.clusterTagged || a_web.charge.clusterBomb) {
						VisualFx::OverlayBurst(at, mat, 0.70f);
					}
				}
				if (a_web.chaosTagged || DevouringChaos::Active() || DevouringChaos::Armed()) {
					(void)DevouringChaos::OpenField(
						a_caster,
						a_web.pos,
						a_web.charge.arcane,
						a_web.potential + a_web.chainCharge,
						DevouringChaos::Condition::Break,
						mat,
						false);
				}
			}

			Remember(a_web.pos);
			Triggers::ReportImpact();
			Triggers::RememberHit(a_web.pos);
			a_web.life = 0.0f;
			a_web.potential = 0.0f;
			a_web.chainCharge = 0.0f;
			a_web.links.clear();
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint,
		const RE::NiPoint3*                a_origin,
		const FieldDelivery::Impact* impact)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		if (!Enabled()) {
			return false;
		}

		const auto& cfg = Config::Get();
		const auto  emitters = std::max<std::uint32_t>(1, a_projectiles);
		const float fatten = std::sqrt(static_cast<float>(emitters)) *
			(impact ? 1.f : LobbingGrenade::EnvPayloadMul());

		while (g_webs.size() >= cfg.HostOfChainsMaxLive()) {
			auto* oldest = g_webs.front().caster ?
				RE::TESForm::LookupByID<RE::Actor>(g_webs.front().caster) :
				nullptr;
			OnCollapse(g_webs.front(), oldest);
			g_webs.erase(g_webs.begin());
		}

		const float reach = cfg.HostOfChainsRadius() * 2.0f * fatten;
		const auto  origin = WhipOrigin(a_caster, a_origin, reach);

		const float share = impact ? impact->traits.impactCost : Construct::LastCost();
		const float fill = share > 0.0f ?
			std::clamp(share / std::max(1.0f, cfg.HostOfChainsChargeRef()), 0.0f, 1.5f) :
			0.5f;
		const bool overcharge = fill > 1.0f || ContainsI(a_hint, "Overcharge");

		Web web;
		web.caster = a_caster->GetFormID();
		web.spell = a_spell->GetFormID();
		web.pattern = PatternOf(a_hint, overcharge);
		web.pos = origin;
		web.radiusCap = cfg.HostOfChainsRadius() * fatten * SpellForms::TuningFor(a_spell, 'Z').extent;
		web.radius = std::max(2.0f, web.radiusCap * 0.55f);  // metres
		web.maxLinks = static_cast<float>(cfg.HostOfChainsMaxLinks()) * fatten;
		web.tension = cfg.HostOfChainsTension();
		web.energyPerLink = cfg.HostOfChainsEnergyPerLink() * fatten;
		web.propRate = cfg.HostOfChainsPropRate();
		web.collapseAt = cfg.HostOfChainsCollapse();
		web.crush = cfg.HostOfChainsCrush() * fatten;
		web.pulse = cfg.HostOfChainsPulse() * fatten;
		web.life = cfg.HostOfChainsTime() * SpellForms::TuningFor(a_spell, 'Z').secondary;
		web.charge = impact ? FieldDelivery::Charge(share, 8.0f, impact->material) : Construct::Make(share, 8.0f * fatten);
		web.potential = share * 0.35f;
		web.chainCharge = web.potential * 0.80f;
		web.gravityTagged = web.charge.gravityMatrix;
		web.chaosTagged = web.charge.devouringChaos;
		web.clusterTagged = web.charge.clusterBomb;
		TagPayloads(web, a_payloads);
		ApplyPatternMul(web);
		ApplyOvercharge(web, fill);
		ApplySynergy(web);
		web.life0 = web.life;
		web.radiusCap = std::clamp(web.radiusCap, 2.0f, 12.0f * fatten);  // metres
		web.maxLinks = std::clamp(web.maxLinks, 1.0f, 8.0f);
		web.life = std::clamp(web.life, 1.2f, 8.0f);
		web.life0 = web.life;

		if (!impact) Construct::Spawn(a_caster, web.life);
		Remember(origin);
		g_webs.push_back(std::move(web));
		auto& live = g_webs.back();
		live.loopSound = Audio::Play("hostofchains_loop", live.pos, true);
		Audio::Play("hostofchains_open", live.pos, false);
		if (const auto hazard = impact ? 0u : HazardFor(a_spell)) {
			(void)VmBridge::PlaceTrackedHazardAt(hazard, a_caster, live.pos);
		}
		LatchHost(live, a_caster);
		Paint(live, 0.14f);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[HostOfChains] '{}' pattern {} r={:.2f}m links={:.0f} life={:.2f} x{}",
				a_spell->GetFullName(),
				static_cast<int>(live.pattern),
				live.radiusCap,
				live.maxLinks,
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
		for (auto it = g_webs.rbegin(); it != g_webs.rend(); ++it) {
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
					"[HostOfChains] bound chain-anchor mesh {:08X}.",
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

	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint)
	{
		if (!a_caster || !a_payloads || !Enabled()) {
			return;
		}
		for (auto* spell : *a_payloads) {
			if (!spell || !Targeting::IsHostOfChainsSpell(spell)) {
				continue;
			}
			PendingHang hang;
			hang.caster = a_caster->GetFormID();
			hang.spell = spell->GetFormID();
			hang.projectiles = std::max<std::uint32_t>(1, a_projectiles);
			hang.hint = a_hint.empty() ? std::string{ "OnImpact" } : std::string{ a_hint };
			for (auto* extra : *a_payloads) {
				if (extra && extra != spell) {
					hang.extras.push_back(extra->GetFormID());
				}
			}
			g_hangs.push_back(std::move(hang));
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[HostOfChains] hung '{}' on the live delivery (trigger Fire at impact).",
					spell->GetFullName());
			}
		}
	}

	void TryProc(const RE::NiPoint3& a_pos, std::string_view a_hint)
	{
		if (g_hangs.empty()) {
			return;
		}
		auto pending = std::move(g_hangs);
		g_hangs.clear();
		for (auto& hang : pending) {
			auto* caster = hang.caster ? RE::TESForm::LookupByID<RE::Actor>(hang.caster) : nullptr;
			auto* spell = hang.spell ? RE::TESForm::LookupByID<RE::SpellItem>(hang.spell) : nullptr;
			if (!caster || !spell) {
				continue;
			}
			std::vector<RE::SpellItem*> extras;
			extras.reserve(hang.extras.size());
			for (const auto id : hang.extras) {
				if (auto* extra = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					extras.push_back(extra);
				}
			}
			std::string hint = hang.hint;
			if (!a_hint.empty()) {
				if (!hint.empty()) {
					hint.push_back(' ');
				}
				hint.append(a_hint);
			}
			(void)Fire(
				caster,
				spell,
				hang.projectiles,
				extras.empty() ? nullptr : &extras,
				hint,
				&a_pos);
		}
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		for (auto& hang : g_hangs) {
			hang.life -= a_seconds;
		}
		std::erase_if(g_hangs, [](const PendingHang& a_h) { return a_h.life <= 0.0f; });
		if (g_webs.empty()) {
			return;
		}
		for (auto& web : g_webs) {
			if (web.life <= 0.0f || web.collapsed) {
				continue;
			}
			auto* caster = web.caster ? RE::TESForm::LookupByID<RE::Actor>(web.caster) : nullptr;
			web.age += a_seconds;
			web.life -= a_seconds;
			RideHost(web);
			web.radius = std::min(web.radius + web.propRate * a_seconds, web.radiusCap);
			if (web.loopSound) {
				Audio::Move(web.loopSound, web.pos);
			}
			SyncMesh(web);
			ReleasePlatesFromCharge(web);
			Paint(web, a_seconds);
			Feed(web, caster, a_seconds);
			Propagate(web, caster, a_seconds);
			TickLinks(web, caster, a_seconds);
			Pulse(web, caster, a_seconds);

			if (web.chainCharge >= web.collapseAt || web.life <= 0.0f) {
				OnCollapse(web, caster);
			}
		}
		g_webs.erase(
			std::remove_if(
				g_webs.begin(),
				g_webs.end(),
				[](const Web& a_w) { return a_w.life <= 0.0f || a_w.collapsed; }),
			g_webs.end());
	}

	std::size_t Count()
	{
		return g_webs.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& web : g_webs) {
			total += web.potential + web.chainCharge + web.charge.potential;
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
		for (auto& web : g_webs) {
			taken += Construct::TakePotential(web.charge, frac);
			taken += web.potential * frac;
			taken += web.chainCharge * frac;
			web.potential *= (1.0f - frac);
			web.chainCharge *= (1.0f - frac);
		}
		return taken;
	}

	void Collapse()
	{
		for (auto& web : g_webs) {
			auto* caster = web.caster ? RE::TESForm::LookupByID<RE::Actor>(web.caster) : nullptr;
			OnCollapse(web, caster);
		}
		g_webs.clear();
	}

	void Clear()
	{
		for (auto& web : g_webs) {
			StopLoop(web);
			DiscardMesh(web);
		}
		g_webs.clear();
		g_hangs.clear();
		g_haveImpact = false;
	}
}
