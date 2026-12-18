#include "LobbingGrenade.h"
#include "Muzzle.h"

#include "Audio.h"
#include "BurgeoningGrowth.h"
#include "ChargedRunes.h"
#include "ClusterBomb.h"
#include "Config.h"
#include "Construct.h"
#include "DevouringChaos.h"
#include "ElectricOrb.h"
#include "EnergyLeach.h"
#include "Groundburst.h"
#include "Shadowphase.h"
#include "Forking.h"
#include "GravityMatrix.h"
#include "HostOfChains.h"
#include "ShadowVortex.h"
#include "ElectricCharge.h"
#include "NeedleShower.h"
#include "MagneticTwister.h"
#include "Shrinkwarp.h"
#include "Hydra.h"
#include "MiniTwister.h"
#include "Overheat.h"
#include "PlanetContext.h"
#include "Piercing.h"
#include "Seeking.h"
#include "Splitter.h"
#include "Spirally.h"
#include "Targeting.h"
#include "Triggers.h"
#include "Twining.h"
#include "VmBridge.h"
#include "VisualFx.h"
#include "Wildmagic.h"

#include "MorphDrive.h"

#include "RE/A/Actor.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiPoint.h"
#include "RE/N/NiTransform.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESWaterForm.h"
#include "RE/T/TESWorldSpace.h"

#include "REX/LOG.h"

#include "Util/FormLookup.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::LobbingGrenade
{
	namespace
	{
		constexpr float kPi = 3.14159265f;
		constexpr float kDeg = kPi / 180.0f;

		int  g_depth{ 0 };
		int  g_tagDepth{ 0 };
		int  g_detonateDepth{ 0 };
		bool g_inited{ false };
		bool g_armed{ false };
		float g_envMul{ 1.0f };

		std::mt19937 g_rng{ std::random_device{}() };

		std::unordered_map<RE::TESFormID, Fuse> g_live;

		struct Shell
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			std::string                hint;
			std::uint32_t              projectiles{ 1 };
			RE::NiPoint3               pos{};
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			float                      speed{ 16.0f };  // m/s
			float                      spawnZ{ 0.0f };
			float                      remaining{ 6.0f };
			Fuse                       fuse{};
			std::uint32_t              mat{ 14 };
			RE::TESFormID              meshRef{ 0 };
			std::uint32_t              linksTotal{ 6 };
			std::uint32_t              linksBroken{ 0 };
			std::uint32_t              minHold{ 2 };
			float                      hitCd{ 0.0f };
			bool                       meshDiscovered{ false };
			bool                       groundStruck{ false };
		};

		std::vector<Shell> g_shells;

		[[nodiscard]] RE::TESObjectREFR* MeshOf(const Shell& a_shell)
		{
			if (!a_shell.meshRef) {
				return nullptr;
			}
			return RE::TESForm::LookupByID<RE::TESObjectREFR>(a_shell.meshRef);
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

		void DiscardMesh(Shell& a_shell)
		{
			if (auto* ref = MeshOf(a_shell)) {
				(void)VmBridge::DeleteConstruct(ref);
			}
			a_shell.meshRef = 0;
			a_shell.meshDiscovered = false;
		}

		void EnsureMeshSegments(Shell& a_shell, RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return;
			}
			if (!a_shell.meshDiscovered || !FLP::Morph::HasSegments(a_ref)) {
				(void)FLP::Morph::Discover(a_ref);
				a_shell.meshDiscovered = FLP::Morph::HasSegments(a_ref);
			}
		}

		void CompressMesh(Shell& a_shell)
		{
			auto* ref = MeshOf(a_shell);
			if (!ref) {
				return;
			}
			EnsureMeshSegments(a_shell, ref);
			const float total = std::max(1.0f, static_cast<float>(a_shell.linksTotal));
			const float remaining = std::max(
				0.0f,
				static_cast<float>(a_shell.linksTotal) - static_cast<float>(a_shell.linksBroken));
			// High remaining = packed core. Peeling links raises fill / reveals
			// Internal_Spell. Not Electric ChargeUnits, not Host ChainCharge.
			const float fill = std::clamp(1.0f - (remaining / total), 0.0f, 1.0f);
			FLP::Morph::MorphTo(ref, 0.10f + fill * 0.55f, 0.12f);
		}

		void SyncMesh(Shell& a_shell)
		{
			auto* ref = MeshOf(a_shell);
			if (!ref) {
				if (a_shell.meshRef) {
					a_shell.meshRef = 0;
					a_shell.meshDiscovered = false;
				}
				return;
			}
			MoveMeshRef(ref, a_shell.pos);
			CompressMesh(a_shell);
		}

		void PeelNamed(Shell& a_shell, RE::TESObjectREFR* a_ref, std::string_view a_name)
		{
			if (!a_ref || a_name.empty()) {
				return;
			}
			auto outward = a_shell.dir;
			if (outward.Unitize() <= 0.0f) {
				outward = { 0.0f, 0.0f, 1.0f };
			}
			std::uniform_real_distribution<float> u(-0.55f, 0.55f);
			RE::NiPoint3                          jitter{ u(g_rng), u(g_rng), u(g_rng) * 0.35f };
			if (jitter.Unitize() > 0.0f) {
				outward = outward + jitter * 0.65f;
				(void)outward.Unitize();
			}
			(void)FLP::Morph::DetachSegment(
				a_ref,
				a_name,
				outward.x * 1.6f,
				outward.y * 1.6f,
				outward.z * 1.6f + 0.25f);
		}

		[[nodiscard]] bool Holds(const Shell& a_shell)
		{
			const auto remaining = a_shell.linksTotal > a_shell.linksBroken ?
				a_shell.linksTotal - a_shell.linksBroken :
				0u;
			return remaining >= a_shell.minHold;
		}

		[[nodiscard]] bool StrikeLink(Shell& a_shell)
		{
			if (a_shell.hitCd > 0.0f) {
				return false;
			}
			a_shell.hitCd = std::clamp(
				Config::Get().LobbingGrenadeLinkHitCooldown(), 0.08f, 0.60f);

			auto* ref = MeshOf(a_shell);
			EnsureMeshSegments(a_shell, ref);
			char linkName[16]{};
			char shellName[16]{};
			std::snprintf(
				linkName,
				sizeof(linkName),
				"Link_%02u",
				a_shell.linksBroken);
			std::snprintf(
				shellName,
				sizeof(shellName),
				"Shell_%02u",
				a_shell.linksBroken);
			if (ref && a_shell.meshDiscovered) {
				if (FLP::Morph::IsAttached(ref, linkName)) {
					PeelNamed(a_shell, ref, linkName);
				} else if (FLP::Morph::IsAttached(ref, shellName)) {
					PeelNamed(a_shell, ref, shellName);
				} else {
					PeelNamed(a_shell, ref, linkName);
					PeelNamed(a_shell, ref, shellName);
				}
			}
			if (a_shell.linksBroken < a_shell.linksTotal) {
				++a_shell.linksBroken;
			}
			CompressMesh(a_shell);
			VisualFx::OverlayBurst(a_shell.pos, a_shell.mat, 0.22f);
			return !Holds(a_shell);
		}

		void BounceShell(Shell& a_shell)
		{
			if (a_shell.fuse.bouncesLeft == 0) {
				return;
			}
			--a_shell.fuse.bouncesLeft;
			a_shell.dir.z = std::abs(a_shell.dir.z);
			if (a_shell.dir.Unitize() <= 0.0f) {
				a_shell.dir = { 0.0f, 0.0f, 1.0f };
			}
			a_shell.speed *= std::clamp(
				Config::Get().LobbingGrenadeRestitution(), 0.25f, 0.90f);
		}

		[[nodiscard]] RE::TESFormID ContainerHazard()
		{
			static RE::TESFormID cached = 0;
			static bool          tried = false;
			if (!tried) {
				tried = true;
				if (auto* hazard = SFCF::Forms::ByEditorID("Arc_Hazd_LobbingGrenade")) {
					cached = hazard->GetFormID();
				} else {
					REX::WARN("[LobbingGrenade] Arc_Hazd_LobbingGrenade is not in the load order.");
				}
			}
			return cached;
		}

		struct DetonateScope
		{
			DetonateScope() { ++g_detonateDepth; }
			~DetonateScope()
			{
				if (g_detonateDepth > 0) {
					--g_detonateDepth;
				}
			}
		};

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().LobbingGrenadeEnabled();
		}

		[[nodiscard]] std::string Lower(std::string_view a_raw)
		{
			std::string s;
			s.reserve(a_raw.size());
			for (const char c : a_raw) {
				s.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			return s;
		}

		[[nodiscard]] std::uint32_t ParseModes(std::string_view a_raw)
		{
			const auto s = Lower(a_raw);
			std::uint32_t flags = 0;
			if (s.find("impact") != std::string::npos) {
				flags |= static_cast<std::uint32_t>(Mode::Impact);
			}
			if (s.find("timer") != std::string::npos || s.find("fuse") != std::string::npos) {
				flags |= static_cast<std::uint32_t>(Mode::Timer);
			}
			if (s.find("proximity") != std::string::npos || s.find("prox") != std::string::npos) {
				flags |= static_cast<std::uint32_t>(Mode::Proximity);
			}
			if (s.find("airburst") != std::string::npos || s.find("apex") != std::string::npos) {
				flags |= static_cast<std::uint32_t>(Mode::Airburst);
			}
			if (flags == 0) {
				flags = static_cast<std::uint32_t>(Mode::Impact) |
					static_cast<std::uint32_t>(Mode::Timer);
			}
			return flags;
		}

		[[nodiscard]] RE::NiPoint3 Cross(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b)
		{
			return RE::NiPoint3{
				(a_a.y * a_b.z) - (a_a.z * a_b.y),
				(a_a.z * a_b.x) - (a_a.x * a_b.z),
				(a_a.x * a_b.y) - (a_a.y * a_b.x)
			};
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (!a_caster) {
				return { 0.0f, 1.0f, 0.0f };
			}
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += 0.57f;  // metres
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}

		[[nodiscard]] bool HostileNear(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			float               a_radius)
		{
			if (!a_caster || a_radius <= 0.0f) {
				return false;
			}
			const auto nearby = Targeting::ActorsNearPoint(a_caster, a_pos, a_radius, a_caster);
			for (auto* actor : nearby) {
				if (!actor || actor == a_caster || actor->IsDead()) {
					continue;
				}
				if (actor->IsPlayerRef()) {
					continue;
				}
				if (actor->IsHostileToActor(a_caster)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] float ThrowSpeed()
		{
			return std::clamp(Config::Get().LobbingGrenadeThrowForce(), 6.0f, 40.0f);  // m/s
		}

		[[nodiscard]] float GravityAccel(RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			float       gMul = std::clamp(cfg.LobbingGrenadeGravityFactor(), 0.25f, 2.50f);
			if (PlanetContext::Enabled() && a_caster) {
				const float g = PlanetContext::LocalGravityOf(a_caster);
				const float ref = std::max(cfg.PlanetGravityRef(), 0.01f);
				gMul *= g / ref;
			}
			return cfg.MotionGravity() * gMul;
		}

		void ArmFuse(Fuse& a_fuse)
		{
			const auto& cfg = Config::Get();
			a_fuse.armed = true;
			a_fuse.age = 0.0f;
			a_fuse.fuseLeft = std::clamp(cfg.LobbingGrenadeFuseTime(), 0.3f, 4.0f);
			a_fuse.peakZ = -1.0e9f;
			a_fuse.falling = false;
			a_fuse.bouncesLeft = cfg.LobbingGrenadeBounce() ?
				std::max(1u, cfg.LobbingGrenadeBounces()) :
				0u;
			a_fuse.modes = ParseModes(cfg.LobbingGrenadeDetonationMode());
		}

		void LiftHeading(RE::NiPoint3& a_dir)
		{
			auto dir = a_dir;
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
			}
			RE::NiPoint3 flat{ dir.x, dir.y, 0.0f };
			if (flat.Unitize() <= 0.0f) {
				flat = { 0.0f, 1.0f, 0.0f };
			}
			const float angle = std::clamp(Config::Get().LobbingGrenadeLaunchAngle(), 20.0f, 75.0f) * kDeg;
			dir = (flat * std::cos(angle)) + (RE::NiPoint3{ 0.0f, 0.0f, 1.0f } * std::sin(angle));
			if (dir.Unitize() <= 0.0f) {
				dir = { flat.x, flat.y, 0.70f };
				(void)dir.Unitize();
			}
			a_dir = dir;
		}

		void Wobble(RE::NiPoint3& a_dir, float a_dt)
		{
			const float heat = Overheat::Fraction();
			const float inst = std::max(heat, ExtraInstability());
			if (inst < 0.08f) {
				return;
			}
			auto axis = Cross(a_dir, { 0.0f, 0.0f, 1.0f });
			if (axis.Unitize() <= 0.0f) {
				axis = { 1.0f, 0.0f, 0.0f };
			}
			std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
			const float amp = inst * 0.55f * a_dt;
			a_dir = a_dir + (axis * (dist(g_rng) * amp));
			auto bitangent = Cross(axis, a_dir);
			if (bitangent.Unitize() > 0.0f) {
				a_dir = a_dir + (bitangent * (dist(g_rng) * amp));
			}
			if (a_dir.Unitize() <= 0.0f) {
				a_dir = { 0.0f, 1.0f, 0.0f };
			}
		}

		[[nodiscard]] bool RuptureRoll()
		{
			const float heat = Overheat::Fraction();
			const float thresh = std::clamp(
				Config::Get().LobbingGrenadeRuptureInstability(), 0.55f, 0.98f);
			if (heat < thresh) {
				return false;
			}
			std::uniform_real_distribution<float> dist(0.0f, 1.0f);
			return dist(g_rng) < ((heat - thresh) * 0.35f);
		}

		[[nodiscard]] bool NearWater(RE::Actor* a_caster, const RE::NiPoint3& a_pos)
		{
			if (!a_caster) {
				return false;
			}
			constexpr float slop = 1.3f;  // metres
			{
				const auto  lock = a_caster->loadedData.LockRead();
				const auto* data = *lock;
				if (data && data->currentWaterType) {
					if (std::abs(a_pos.z - data->relevantWaterHeight) <= slop) {
						return true;
					}
				}
			}
			if (a_caster->IsInWater() &&
			    a_caster->GetPosition().GetDistance(a_pos) < 5.7f) {
				return true;
			}
			if (auto* cell = a_caster->parentCell) {
				if (auto* world = cell->GetWorldSpace()) {
					if (!cell->IsInterior() &&
					    std::abs(a_pos.z - world->defaultWaterHeight) <= slop) {
						return true;
					}
				}
			}
			return false;
		}

		[[nodiscard]] float ComputeEnv(
			RE::Actor*                               a_caster,
			const RE::NiPoint3&                      a_pos,
			RE::SpellItem*                           a_spell,
			const std::vector<RE::SpellItem*>&       a_payloads,
			std::uint32_t                            a_mat)
		{
			const auto& cfg = Config::Get();
			float       mul = 1.0f;
			if (NearWater(a_caster, a_pos)) {
				mul *= cfg.LobbingGrenadeWaterDamp();
			}
			const bool electric = Targeting::IsElectricOrbSpell(a_spell);
			if (electric && a_mat == 9u) {
				mul *= cfg.LobbingGrenadeMetalAmp();
			}
			bool chaos = Targeting::IsChaosBallSpell(a_spell) ||
				DevouringChaos::SpellHasDevouringChaos(a_spell);
			for (auto* payload : a_payloads) {
				if (DevouringChaos::SpellHasDevouringChaos(payload) ||
				    Targeting::IsChaosBallSpell(payload)) {
					chaos = true;
				}
			}
			if (chaos && a_caster) {
				const auto corpses = Targeting::CorpsesNearPoint(a_caster, a_pos, 6.0f);  // metres
				const auto n = std::min<std::size_t>(corpses.size(), 4);
				mul *= 1.0f + (cfg.LobbingGrenadeCorpseAmp() * static_cast<float>(n));
			}
			return std::clamp(mul, 0.40f, 1.80f);
		}

		struct EnvScope
		{
			explicit EnvScope(float a_mul)
			{
				g_envMul = std::clamp(a_mul, 0.40f, 1.80f);
			}
			~EnvScope() { g_envMul = 1.0f; }
		};

		void Paint(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir, std::uint32_t a_mat)
		{
			VisualFx::Trail(a_pos, a_dir, a_mat);
			VisualFx::Overlay(a_pos, a_dir, a_mat, 3u, 0.55f, 0.08f);
		}

		[[nodiscard]] bool FirePayload(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			std::uint32_t                      a_projectiles,
			const std::vector<RE::SpellItem*>* a_payloads,
			std::string_view                   a_hint,
			const RE::NiPoint3&                a_origin)
		{
			if (!a_caster || !a_spell) {
				return false;
			}
			if (Targeting::IsElectricOrbSpell(a_spell)) {
				return ElectricOrb::Fire(
					a_caster, a_spell, a_projectiles, a_payloads, a_hint, &a_origin);
			}
			if (Targeting::IsMiniTwisterSpell(a_spell)) {
				return MiniTwister::Fire(
					a_caster, a_spell, a_projectiles, a_payloads, a_hint, &a_origin);
			}
			if (Targeting::IsBurgeoningGrowthSpell(a_spell)) {
				return BurgeoningGrowth::Fire(
					a_caster, a_spell, a_projectiles, a_payloads, a_hint, &a_origin);
			}
			if (Targeting::IsHostOfChainsSpell(a_spell)) {
				return HostOfChains::Fire(
					a_caster, a_spell, a_projectiles, a_payloads, a_hint, &a_origin);
			}
			if (Targeting::IsShadowVortexSpell(a_spell)) {
				return ShadowVortex::Fire(
					a_caster, a_spell, a_projectiles, a_payloads, a_hint, &a_origin);
			}
			if (Targeting::IsElectricChargeSpell(a_spell)) {
				return ElectricCharge::Fire(
					a_caster, a_spell, a_projectiles, a_payloads, a_hint, &a_origin);
			}
			if (Targeting::IsNeedleShowerSpell(a_spell)) {
				return NeedleShower::Fire(
					a_caster, a_spell, a_projectiles, a_payloads, a_hint, &a_origin);
			}
			if (Targeting::IsMagneticTwisterSpell(a_spell)) {
				return MagneticTwister::Fire(
					a_caster, a_spell, a_projectiles, a_payloads, a_hint, &a_origin);
			}
			if (Targeting::IsShrinkwarpSpell(a_spell)) {
				return Shrinkwarp::Fire(
					a_caster, a_spell, a_projectiles, a_payloads, a_hint, &a_origin);
			}
			return false;
		}

		void DetonateShell(Shell& a_shell)
		{
			auto* caster = a_shell.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_shell.caster) :
				nullptr;
			auto* spell = a_shell.spell ?
				RE::TESForm::LookupByID<RE::SpellItem>(a_shell.spell) :
				nullptr;
			std::vector<RE::SpellItem*> payloads;
			payloads.reserve(a_shell.payloads.size());
			for (const auto id : a_shell.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					if (!SpellHasGrenade(payload)) {
						payloads.push_back(payload);
					}
				}
			}
			std::vector<RE::SpellItem*> scoped;
			if (spell) {
				scoped.push_back(spell);
			}
			scoped.insert(scoped.end(), payloads.begin(), payloads.end());

			DiscardMesh(a_shell);
			Burst(a_shell.pos);
			Triggers::RememberHit(a_shell.pos);
			Triggers::ReportImpact();
			(void)EnergyLeach::HarvestAt(caster, a_shell.pos, 0.0f, 0.0f, nullptr);

			DetonateScope detonate;
			EnvScope env(ComputeEnv(caster, a_shell.pos, spell, payloads, a_shell.mat));
			ChargedRunes::CastScope     runes(scoped);
			Wildmagic::CastScope        wild(scoped);
			Hydra::CastScope            hydra(scoped);
			ClusterBomb::CastScope      cluster(scoped);
			Piercing::CastScope         piercing(scoped);
			Forking::CastScope          forking(scoped);
			Splitter::CastScope         splitter(scoped);
			DevouringChaos::CastScope   chaos(scoped);
			GravityMatrix::CastScope    gravity(scoped);
			EnergyLeach::CastScope      leach(scoped);
			Groundburst::CastScope      groundburst(scoped);
			Shadowphase::CastScope      shadowphase(scoped);
			Seeking::CastScope          seeking(scoped);
			Spirally::CastScope         spirally(scoped);
			Twining::CastScope          twining(scoped);
			(void)FirePayload(
				caster,
				spell,
				a_shell.projectiles,
				&payloads,
				a_shell.hint,
				a_shell.pos);
			a_shell.remaining = 0.0f;
		}
	}

	void Init()
	{
		g_inited = true;
		(void)g_inited;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}

		if (!g_live.empty()) {
			std::vector<RE::TESFormID> dead;
			dead.reserve(g_live.size());
			for (auto& [id, fuse] : g_live) {
				auto* proj = RE::TESForm::LookupByID<RE::Projectile>(id);
				if (!proj) {
					dead.push_back(id);
					continue;
				}
				auto  dir = proj->velocity;
				float speed = dir.Unitize();
				if (speed <= 0.0f) {
					dir = proj->movementDirection;
					speed = dir.Unitize();
					if (speed <= 0.0f) {
						dir = { 0.0f, 1.0f, 0.0f };
						speed = 5.7f;  // m/s
					}
				}
				if (Tick(nullptr, proj->GetPosition(), dir, speed, a_seconds, fuse)) {
					Burst(proj->GetPosition());
					Triggers::RememberHit(proj->GetPosition());
					proj->range = 0.1f;
					proj->speedMult = 0.0f;
					proj->velocity = {};
					dead.push_back(id);
					continue;
				}
				proj->velocity = dir * speed;
				proj->movementDirection = dir;
				Paint(proj->GetPosition(), dir, Construct::LastMaterial());
			}
			for (const auto id : dead) {
				g_live.erase(id);
			}
		}

		if (g_shells.empty()) {
			return;
		}

		const float drop = FloorDrop();

		for (auto it = g_shells.begin(); it != g_shells.end();) {
			auto& shell = *it;
			auto* caster = shell.caster ?
				RE::TESForm::LookupByID<RE::Actor>(shell.caster) :
				nullptr;
			if (!caster) {
				DiscardMesh(shell);
				it = g_shells.erase(it);
				continue;
			}

			shell.remaining -= a_seconds;
			if (shell.hitCd > 0.0f) {
				shell.hitCd -= a_seconds;
			}
			if (Tick(caster, shell.pos, shell.dir, shell.speed, a_seconds, shell.fuse) ||
			    shell.remaining <= 0.0f) {
				DetonateShell(shell);
				it = g_shells.erase(it);
				continue;
			}

			shell.pos = shell.pos + (shell.dir * (shell.speed * a_seconds));
			Paint(shell.pos, shell.dir, shell.mat);
			SyncMesh(shell);

			if (shell.pos.z <= shell.spawnZ - drop) {
				const bool bounced = shell.fuse.bouncesLeft > 0;
				if (bounced) {
					BounceShell(shell);
				}
				if (!shell.groundStruck || bounced) {
					shell.groundStruck = true;
					if (StrikeLink(shell)) {
						DetonateShell(shell);
						it = g_shells.erase(it);
						continue;
					}
				}
				shell.pos.z = shell.spawnZ - drop + 0.057f;
			}

			const auto nearby = Targeting::ActorsNearPoint(
				caster, shell.pos, 0.69f, caster);  // metres
			bool released = false;
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (StrikeLink(shell)) {
					released = true;
					break;
				}
			}
			if (released) {
				DetonateShell(shell);
				it = g_shells.erase(it);
				continue;
			}
			++it;
		}
	}

	bool SpellHasGrenade(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kLobbingGrenadeKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasGrenade(spell)) {
					_tag = true;
					break;
				}
			}
		}
		++g_depth;
		if (_tag) {
			++g_tagDepth;
			g_armed = true;
		} else if (g_tagDepth == 0) {
			g_armed = false;
		}
	}

	CastScope::~CastScope()
	{
		if (_tag && g_tagDepth > 0) {
			--g_tagDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_tagDepth > 0;
	}

	bool Armed()
	{
		return Enabled() && g_armed;
	}

	bool Detonating()
	{
		return g_detonateDepth > 0;
	}

	float ExtraInstability()
	{
		return Active() ? std::max(0.0f, Config::Get().LobbingGrenadeInstabilityGain()) : 0.0f;
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasGrenade(spell)) {
				return std::max(0.0f, Config::Get().LobbingGrenadeInstabilityGain());
			}
		}
		return 0.0f;
	}

	bool HasMode(Mode a_mode)
	{
		return (ParseModes(Config::Get().LobbingGrenadeDetonationMode()) &
			static_cast<std::uint32_t>(a_mode)) != 0;
	}

	bool ShouldContainer(RE::SpellItem* a_primary)
	{
		if (!Active() || Detonating() || !a_primary) {
			return false;
		}
		return Targeting::IsTriggerSpell(a_primary) ||
			Targeting::IsHostOfChainsSpell(a_primary) ||
			Targeting::IsShadowVortexSpell(a_primary) ||
			Targeting::IsElectricChargeSpell(a_primary) ||
			Targeting::IsNeedleShowerSpell(a_primary) ||
			Targeting::IsMagneticTwisterSpell(a_primary) ||
			Targeting::IsShrinkwarpSpell(a_primary);
	}

	bool Launch(RE::NiPoint3& a_dir, float& a_speed, Fuse& a_fuse, bool a_container)
	{
		if (!Active() && !a_fuse.armed) {
			return false;
		}
		LiftHeading(a_dir);
		if (a_container) {
			a_speed = ThrowSpeed();
		} else {
			const float throwV = ThrowSpeed();
			a_speed = std::max(1.15f, (a_speed * 0.62f) + (throwV * 0.38f));  // m/s
		}
		const float str = std::clamp(Config::Get().LobbingGrenadePayloadStrength(), 0.60f, 1.20f);
		a_speed *= str;
		ArmFuse(a_fuse);
		return true;
	}

	bool Tick(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		RE::NiPoint3&       a_dir,
		float&              a_speed,
		float               a_dt,
		Fuse&               a_fuse)
	{
		if (!a_fuse.armed || a_dt <= 0.0f) {
			return false;
		}

		a_fuse.age += a_dt;
		a_fuse.fuseLeft -= a_dt;
		if (a_pos.z >= a_fuse.peakZ) {
			a_fuse.peakZ = a_pos.z;
			a_fuse.falling = false;
		} else if (a_fuse.age > 0.08f) {
			a_fuse.falling = true;
		}

		auto vel = a_dir * std::max(a_speed, 0.015f);
		vel.z -= GravityAccel(a_caster) * a_dt;
		a_speed = vel.Length();
		if (a_speed > 0.01f) {
			a_dir = vel * (1.0f / a_speed);
		} else {
			a_dir = { 0.0f, 0.0f, -1.0f };
			a_speed = 0.015f;
		}
		Wobble(a_dir, a_dt);

		if (RuptureRoll()) {
			return true;
		}
		if ((a_fuse.modes & static_cast<std::uint32_t>(Mode::Timer)) && a_fuse.fuseLeft <= 0.0f) {
			return true;
		}
		if ((a_fuse.modes & static_cast<std::uint32_t>(Mode::Airburst)) &&
		    a_fuse.falling &&
		    a_fuse.age > 0.12f) {
			return true;
		}
		if (a_fuse.modes & static_cast<std::uint32_t>(Mode::Proximity)) {
			const float range = std::clamp(
				Config::Get().LobbingGrenadeProximityRange(), 1.15f, 17.0f);  // metres
			if (HostileNear(a_caster, a_pos, range)) {
				return true;
			}
		}
		return false;
	}

	bool OnHit(RE::NiPoint3& a_dir, float& a_speed, Fuse& a_fuse)
	{
		if (!a_fuse.armed) {
			return true;
		}
		if (a_fuse.bouncesLeft > 0) {
			--a_fuse.bouncesLeft;
			a_dir.z = std::abs(a_dir.z);
			if (a_dir.Unitize() <= 0.0f) {
				a_dir = { 0.0f, 0.0f, 1.0f };
			}
			a_speed *= std::clamp(Config::Get().LobbingGrenadeRestitution(), 0.25f, 0.90f);
			return false;
		}
		return (a_fuse.modes & static_cast<std::uint32_t>(Mode::Impact)) != 0 ||
			a_fuse.fuseLeft <= 0.0f ||
			(a_fuse.modes & static_cast<std::uint32_t>(Mode::Timer)) != 0;
	}

	bool OwnsGravity(const Fuse& a_fuse)
	{
		return a_fuse.armed;
	}

	float FloorDrop()
	{
		return std::max(1.7f, Config::Get().MagmaGroundDrop());  // metres
	}

	float EnvPayloadMul()
	{
		return g_envMul;
	}

	void Attach(RE::TESFormID a_id)
	{
		if (!a_id || !Active()) {
			return;
		}
		if (g_live.find(a_id) != g_live.end()) {
			return;
		}
		Fuse fuse;
		ArmFuse(fuse);
		g_live[a_id] = fuse;
	}

	bool SteerLaunch(RE::TESFormID a_id, RE::NiPoint3& a_dir, float& a_speed)
	{
		if (!a_id) {
			return false;
		}
		Attach(a_id);
		auto it = g_live.find(a_id);
		if (it == g_live.end()) {
			return false;
		}
		return Launch(a_dir, a_speed, it->second, false);
	}

	bool Has(RE::TESFormID a_id)
	{
		return a_id && g_live.find(a_id) != g_live.end();
	}

	bool TickProjectile(
		RE::TESFormID       a_id,
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		RE::NiPoint3&       a_dir,
		float&              a_speed,
		float               a_dt)
	{
		auto it = g_live.find(a_id);
		if (it == g_live.end()) {
			return false;
		}
		return Tick(a_caster, a_pos, a_dir, a_speed, a_dt, it->second);
	}

	bool OnProjectileImpact(RE::TESFormID a_id, RE::NiPoint3& a_dir, float& a_speed)
	{
		auto it = g_live.find(a_id);
		if (it == g_live.end()) {
			return true;
		}
		const bool boom = OnHit(a_dir, a_speed, it->second);
		if (boom) {
			g_live.erase(it);
		}
		return boom;
	}

	void Forget(RE::TESFormID a_id)
	{
		g_live.erase(a_id);
	}

	bool Throw(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint)
	{
		if (!a_caster || !a_spell || !Enabled()) {
			return false;
		}

		const auto& cfg = Config::Get();
		const auto  count = std::max<std::uint32_t>(1, a_projectiles);
		while (g_shells.size() + count > cfg.LobbingGrenadeMaxLive() && !g_shells.empty()) {
			DetonateShell(g_shells.front());
			g_shells.erase(g_shells.begin());
		}

		auto origin = a_caster->GetPosition();
		origin.z += 1.3f;  // metres
		origin = Muzzle::From(a_caster, origin);
		auto heading = AimFrom(a_caster, origin);
		float speed = ThrowSpeed();
		Fuse  fuse;
		(void)Launch(heading, speed, fuse, true);

		Shell base;
		base.caster = a_caster->GetFormID();
		base.spell = a_spell->GetFormID();
		base.hint = std::string{ a_hint };
		base.projectiles = count;
		base.pos = origin;
		base.dir = heading;
		base.speed = speed;
		base.spawnZ = origin.z;
		base.remaining = std::max(2.0f, cfg.LobbingGrenadeFuseTime() + 4.0f);
		base.fuse = fuse;
		base.mat = Construct::LastMaterial();
		{
			const float fatten = std::sqrt(static_cast<float>(count));
			auto        links = static_cast<std::uint32_t>(
				std::lround(static_cast<float>(cfg.LobbingGrenadeLinks()) * fatten));
			links = std::clamp(links, 3u, 12u);
			base.linksTotal = links;
			auto hold = cfg.LobbingGrenadeMinLinksHold();
			if (hold < 1) {
				hold = 1;
			}
			if (hold >= links) {
				hold = links - 1;
			}
			base.minHold = hold;
		}
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell && !SpellHasGrenade(payload)) {
					base.payloads.push_back(payload->GetFormID());
				}
			}
		}

		for (std::uint32_t i = 0; i < count; ++i) {
			Shell shell = base;
			if (count > 1) {
				const float yaw = (6.2831853f * static_cast<float>(i)) / static_cast<float>(count);
				RE::NiPoint3 right{ -heading.y, heading.x, 0.0f };
				if (right.Unitize() > 0.0f) {
					auto spread = heading + (right * (0.12f * std::cos(yaw)));
					if (spread.Unitize() > 0.0f) {
						shell.dir = spread;
					}
				}
			}
			g_shells.push_back(std::move(shell));
		}

		if (const auto hazard = ContainerHazard()) {
			for (std::uint32_t i = 0; i < count; ++i) {
				(void)VmBridge::PlaceTrackedHazardAt(hazard, a_caster, base.pos);
			}
		}

		Announce(origin, heading);
		Audio::Play("field_burst", origin, false);
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[LobbingGrenade] throw '{}' x{} fuse={:.2f} links={}/hold={}",
				a_spell->GetFullName(),
				count,
				fuse.fuseLeft,
				base.linksTotal,
				base.minHold);
		}
		return true;
	}

	void Announce(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir)
	{
		VisualFx::Overlay(a_pos, a_dir, Construct::LastMaterial(), 8u, 1.10f, 0.16f);
		VisualFx::OverlayBurst(a_pos, Construct::LastMaterial(), 0.38f);
	}

	void Burst(const RE::NiPoint3& a_pos)
	{
		VisualFx::OverlayBurst(a_pos, Construct::LastMaterial(), 0.95f);
		Audio::Play("field_burst", a_pos, false);
	}

	void BindMesh(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		for (auto it = g_shells.rbegin(); it != g_shells.rend(); ++it) {
			if (it->meshRef != 0) {
				continue;
			}
			it->meshRef = a_ref->GetFormID();
			it->meshDiscovered = false;
			MoveMeshRef(a_ref, it->pos);
			EnsureMeshSegments(*it, a_ref);
			FLP::Morph::MorphTo(a_ref, 0.10f, 0.08f);
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[LobbingGrenade] bound container mesh {:08X}.",
					it->meshRef);
			}
			return;
		}
	}

	void Clear()
	{
		for (auto& shell : g_shells) {
			DiscardMesh(shell);
		}
		g_live.clear();
		g_shells.clear();
		g_armed = false;
		g_tagDepth = 0;
		g_depth = 0;
		g_detonateDepth = 0;
		g_envMul = 1.0f;
	}
}
