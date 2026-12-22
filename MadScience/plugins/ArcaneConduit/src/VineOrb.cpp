#include "VineOrb.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "PendingEssence.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Piercing.h"
#include "Forking.h"
#include "Splitter.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Groundburst.h"
#include "Seeking.h"
#include "LobbingGrenade.h"
#include "Spirally.h"
#include "Travel.h"
#include "Twining.h"
#include "Input.h"
#include "MouthInput.h"
#include "Muzzle.h"
#include "ConduitVisuals.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace ARC::VineOrb
{
	namespace
	{
		enum class Phase : std::uint8_t
		{
			kCharging,
			kThrown
		};

		struct Vine
		{
			float         length{ 0.0f };
			RE::TESFormID latch{ 0 };
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Orb
		{
			PendingEssence::Receipt refundable;
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Construct::Charge          charge{};
			Phase                      phase{ Phase::kCharging };
			RE::NiPoint3               pos;
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			float                      speed{ 0.0f };
			float                      mass{ 0.4f };
			float                      radius{ 80.0f };
			float                      spawnZ{ 0.0f };
			float                      chargeAge{ 0.0f };
			float                      releasedAge{ 0.0f };
			float                      life{ 4.0f };
			float                      travelled{ 0.0f };
			// Hollow brew remaining (1 = full). Each Shell_* break vents a share.
			float                      payloadLeft{ 1.0f };
			float                      lastShellIntegrity{ 1.0f };
			std::uint32_t              shellsBroken{ 0 };
			std::uint32_t              vinesBroken{ 0 };
			bool                       venting{ false };
			std::vector<Vine>          vines;
			RE::TESFormID              primaryLatch{ 0 };
			std::uint32_t              hydraGen{ 0 };
			std::uint32_t              clusterBombGen{ 0 };
			std::uint32_t              forkingGen{ 0 };
			bool                       forkingGrew{ false };
			std::uint32_t              splitterGen{ 0 };
			bool                       splitterGrew{ false };
			std::uint32_t              pierceHits{ 0 };
			std::uint32_t              loopSound{ 0 };
			bool                       released{ false };
			Seeking::Guidance          seek{};
			Spirally::Helix            helix{};
			LobbingGrenade::Fuse       grenade{};
			Travel::Motion             travel{};
			RE::TESFormID              twineId{ 0 };
			RE::NiPoint3               center;
			std::vector<Immune>        immune;
		};

		std::vector<Orb> g_orbs;
		std::vector<Orb> g_pendingHydra;

		void DropTwine(Orb& a_orb)
		{
			if (a_orb.twineId) {
				Twining::OnLost(a_orb.twineId);
				a_orb.twineId = 0;
			}
		}

		void InheritTwinePending(Orb& a_parent, std::uint32_t a_spawned)
		{
			if (a_spawned == 0) {
				return;
			}
			if (a_spawned >= 2 && a_parent.twineId && Twining::CanInherit(a_parent.twineId)) {
				const auto base = g_pendingHydra.size() - a_spawned;
				for (std::uint32_t i = 0; i < a_spawned; ++i) {
					g_pendingHydra[base + i].twineId = 0;
				}
				auto& strandA = g_pendingHydra[base];
				auto& strandB = g_pendingHydra[base + 1];
				strandA.twineId = Twining::AllocId();
				strandB.twineId = Twining::AllocId();
				strandA.center = strandA.pos;
				strandB.center = strandB.pos;
				Twining::Inherit(
					a_parent.twineId,
					strandA.twineId,
					strandB.twineId,
					strandA.pos,
					strandA.dir);
			} else {
				for (std::uint32_t i = 0; i < a_spawned; ++i) {
					g_pendingHydra[g_pendingHydra.size() - a_spawned + i].twineId = 0;
				}
			}
		}

		[[nodiscard]] bool HoldingCast()
		{
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		[[nodiscard]] RE::NiPoint3 AimDir(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += 40.0f;
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const auto& cfg = Config::Get();
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_origin,
				cfg.VineOrbVineSeek(),
				a_caster);
			for (auto* candidate : nearby) {
				if (!candidate || !candidate->IsHostileToActor(a_caster)) {
					continue;
				}
				auto aim = candidate->GetPosition();
				aim.z += 40.0f;
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			return RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
		}

		[[nodiscard]] std::uint32_t PayloadMaterial()
		{
			const auto& cfg = Config::Get();
			const auto  name = cfg.VineOrbPayloadMaterial();
			if (const auto id = FLP::Catalog::Lookup(name)) {
				return *id;
			}
			if (const auto id = FLP::Catalog::Lookup("caustic_vapor")) {
				return *id;
			}
			if (const auto id = FLP::Catalog::Lookup("acid")) {
				return *id;
			}
			return 3;
		}

		// Cookbook OilFire SecondMaterial: gas bloom rides the liquid dump.
		[[nodiscard]] std::uint32_t GasMaterial()
		{
			const auto& cfg = Config::Get();
			const auto  name = cfg.VineOrbGasMaterial();
			if (const auto id = FLP::Catalog::Lookup(name)) {
				return *id;
			}
			if (const auto id = FLP::Catalog::Lookup("mist")) {
				return *id;
			}
			return 18;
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

		void ApplyPayloads(RE::Actor* a_caster, const Orb& a_orb, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_orb.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_orb.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		// fConstrictDuration: after the yank the vines keep squeezing -- the
		// body is held where it was caught and takes small crush ticks.
		struct Squeeze
		{
			RE::TESFormID victim{ 0 };
			RE::TESFormID caster{ 0 };
			RE::NiPoint3  anchor{};
			float         left{ 0.0f };
			float         wait{ 0.0f };
			float         tick{ 0.0f };   // damage per crush tick
			std::uint32_t mat{ 0 };
		};
		std::vector<Squeeze> g_squeeze;

		void TickSqueeze(float a_dt)
		{
			for (auto it = g_squeeze.begin(); it != g_squeeze.end();) {
				auto* victim = RE::TESForm::LookupByID<RE::Actor>(it->victim);
				auto* caster = RE::TESForm::LookupByID<RE::Actor>(it->caster);
				it->left -= a_dt;
				if (!victim || victim->IsDead() || it->left <= 0.0f) {
					it = g_squeeze.erase(it);
					continue;
				}
				auto back = it->anchor - victim->GetPosition();
				back.z = 0.0f;
				const float off = back.Length();
				if (off > 0.25f) {
					(void)Motion::Push(victim, back * (std::min(off * 4.0f, 5.0f) / off));
				}
				it->wait -= a_dt;
				if (it->wait <= 0.0f) {
					it->wait = 0.35f;
					Kinetics::ApplyDamage(victim, it->tick);
					if (caster) {
						Kinetics::Track(victim, caster);
					}
					MaterialFx::Wound(victim, it->tick, it->mat);
				}
				++it;
			}
		}

		void Constrict(RE::Actor* a_caster, Orb& a_orb, RE::Actor* a_victim, float durationScale=1.f)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			const auto& cfg = Config::Get();
			const float mass = Kinetics::MassOf(a_victim);
			const auto  yank = Kinetics::Solve(
				mass,
				cfg.VineOrbVineLatch(),
				cfg.VineOrbVineBind() * 12.0f,
				cfg.VineOrbConstrictImpulse(),
				std::max<std::uint32_t>(1, static_cast<std::uint32_t>(a_orb.vines.size())));
			(void)Motion::Yank(a_victim, a_caster, yank.impulse);
			const float crush = std::min(cfg.VineOrbMaxDamage() * 0.35f, yank.damage * 0.15f);
			Kinetics::ApplyDamage(a_victim, crush);
			Kinetics::Track(a_victim, a_caster);
			if (const float hold = cfg.VineOrbConstrictDuration()*durationScale; hold > 0.05f) {
				std::erase_if(g_squeeze, [&](const Squeeze& q) { return q.victim == a_victim->GetFormID(); });
				const float ticks = std::max(1.0f, hold / 0.35f);
				g_squeeze.push_back({ a_victim->GetFormID(), a_caster->GetFormID(), a_victim->GetPosition(), hold, 0.35f,
					crush * 0.5f / ticks, a_orb.charge.material });
			}
			MaterialFx::Soak(
				a_victim,
				a_orb.charge.material,
				yank.energy * 0.08f,
				false);
		}

		[[nodiscard]] bool IsImmune(const Orb& a_orb, RE::TESFormID a_id)
		{
			for (const auto& slot : a_orb.immune) {
				if (slot.id == a_id && slot.remaining > 0.0f) {
					return true;
				}
			}
			return false;
		}

		void MakeImmune(Orb& a_orb, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& slot : a_orb.immune) {
				if (slot.id == a_id) {
					slot.remaining = std::max(slot.remaining, a_seconds);
					return;
				}
			}
			a_orb.immune.push_back({ a_id, a_seconds });
		}

		void TickImmune(Orb& a_orb, float a_seconds)
		{
			for (auto it = a_orb.immune.begin(); it != a_orb.immune.end();) {
				it->remaining -= a_seconds;
				if (it->remaining <= 0.0f) {
					it = a_orb.immune.erase(it);
				} else {
					++it;
				}
			}
		}

		void PierceSoak(Orb& a_orb, RE::Actor* a_caster, RE::Actor* a_struck)
		{
			if (!a_caster || !a_struck) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  mat = a_orb.charge.material ? a_orb.charge.material : PayloadMaterial();
			const float kinetic = 0.5f * a_orb.mass * a_orb.speed * a_orb.speed;
			float       hit = std::min(cfg.VineOrbMaxDamage() * 0.35f, kinetic * 0.00025f);
			hit = Piercing::ScaleDamage(a_caster, a_struck, hit);
			if (a_orb.twineId) {
				hit *= Twining::Resonance(a_orb.twineId);
			}
			if (hit > 0.4f) {
				Kinetics::ApplyDamage(a_struck, hit);
				MaterialFx::Wound(a_struck, hit, mat);
				MaterialFx::Soak(a_struck, mat, hit * 0.35f, false);
			}
			(void)FLP::Emit::EmitAt(
				a_orb.pos.x,
				a_orb.pos.y,
				a_orb.pos.z,
				a_orb.dir.x,
				a_orb.dir.y,
				a_orb.dir.z,
				mat,
				12u,
				std::max(0.4f, a_orb.speed * 0.0015f));
			if (a_struck->IsHostileToActor(a_caster) || cfg.VineOrbHurtsCaster()) {
				ApplyPayloads(a_caster, a_orb, a_struck);
			}
			if (a_orb.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::OnHit(
					a_caster, a_struck, a_struck->GetPosition(), a_orb.speed, &a_orb.charge);
			}
			a_orb.payloadLeft *= 0.88f;
			MakeImmune(a_orb, a_struck->GetFormID(), 0.18f);
			if (a_orb.charge.seeking) {
				Seeking::OnHit(a_orb.seek, a_struck);
			}
			if (a_orb.twineId) {
				Twining::OnHit(a_orb.twineId, a_struck->GetPosition());
			}
			Triggers::ReportImpact();
			Triggers::RememberHit(a_orb.pos);
		}

		[[nodiscard]] float DrawFraction(const Orb& a_orb)
		{
			const auto& cfg = Config::Get();
			const float byAge = a_orb.chargeAge / std::max(0.05f, cfg.VineOrbMaxCharge());
			const float byPot =
				a_orb.charge.potential /
				std::max(1.0f, cfg.VineOrbPotentialPerSecond() * cfg.VineOrbMaxCharge());
			return std::clamp(std::max(byAge, byPot), 0.15f, 1.0f);
		}

		[[nodiscard]] float ShellIntegrity(const Orb& a_orb) noexcept
		{
			if (a_orb.charge.maxDurability <= 0.0f) {
				return 0.0f;
			}
			return std::clamp(a_orb.charge.durability / a_orb.charge.maxDurability, 0.0f, 1.0f);
		}

		// Vent liquid + gas from the hollow Brew middle. a_share is fraction of a
		// full vessel (clamped to payloadLeft). Mesh tags on Core/Brew mirror this.
		void VentHollow(Orb& a_orb, float a_share, bool a_final)
		{
			if (a_share <= 0.0f || a_orb.payloadLeft <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			const float share = std::min(a_orb.payloadLeft, std::clamp(a_share, 0.0f, 1.0f));
			a_orb.payloadLeft = std::max(0.0f, a_orb.payloadLeft - share);

			const auto mat = a_orb.charge.material ? a_orb.charge.material : PayloadMaterial();
			const float draw = DrawFraction(a_orb);
			const float pressure = std::clamp(draw * 1.15f, 0.25f, 1.5f);
			const float vesselMass = std::max(0.35f, cfg.VineOrbSprayMass() * pressure) * share;

			RE::NiPoint3 sprayDir = a_orb.dir;
			if (sprayDir.Unitize() <= 0.0f) {
				sprayDir = { 0.0f, 1.0f, 0.0f };
			}
			const float flpFromThrow = a_orb.speed * cfg.VineOrbSpraySpeedMul() * 0.0028f;
			const float liquidSpeed = std::max(
				FLP::Catalog::Speed(mat),
				flpFromThrow * (0.45f + cfg.VineOrbForwardBias() * draw * 0.5f));
			const auto liquidCount = static_cast<std::uint32_t>(std::clamp(
				vesselMass * (a_final ? 140.0f : 90.0f) * (0.70f + 0.30f * pressure),
				a_final ? 48.0f : 8.0f,
				a_final ? 480.0f : 120.0f));

			(void)FLP::Emit::EmitAt(
				a_orb.pos.x,
				a_orb.pos.y,
				a_orb.pos.z,
				sprayDir.x,
				sprayDir.y,
				sprayDir.z,
				mat,
				liquidCount,
				liquidSpeed);

			const auto gasMat = GasMaterial();
			if (cfg.VineOrbGasMass() > 0.0f && gasMat != mat) {
				const auto gasCount = static_cast<std::uint32_t>(std::clamp(
					cfg.VineOrbGasMass() * vesselMass * (a_final ? 90.0f : 60.0f),
					a_final ? 12.0f : 4.0f,
					a_final ? 160.0f : 48.0f));
				const float gasSpeed = std::max(FLP::Catalog::Speed(gasMat), flpFromThrow * 0.45f);
				(void)FLP::Emit::SplashAt(
					a_orb.pos.x,
					a_orb.pos.y,
					a_orb.pos.z,
					gasMat,
					gasCount,
					gasSpeed);
			}

			if (!a_orb.venting) {
				a_orb.venting = true;
				Audio::Play("vineorb_hiss", a_orb.pos, false);
			}
		}

		// Peel Shell_* (then Vine_*) as vessel integrity falls over time / hits.
		// Each broken plate vents liquid+gas from the hollow Brew — matches FLP
		// MULTI_MESH tags (break=detach, leak=, chain=payload).
		void BreakSegmentsFromIntegrity(Orb& a_orb)
		{
			const auto& cfg = Config::Get();
			const float integrity = ShellIntegrity(a_orb);
			a_orb.lastShellIntegrity = integrity;

			const auto shellN = std::max(2u, cfg.VineOrbShellCount());
			const auto vineN = std::max(2u, cfg.VineOrbVineCount());
			// How many plates should already be gone at this integrity.
			const auto wantShells = static_cast<std::uint32_t>(std::floor(
				(1.0f - integrity) * static_cast<float>(shellN) + 1e-4f));
			const float plateShare = 1.0f / static_cast<float>(shellN);

			while (a_orb.shellsBroken < wantShells && a_orb.shellsBroken < shellN) {
				++a_orb.shellsBroken;
				VentHollow(a_orb, plateShare, false);
				Audio::Play("vineorb_pop", a_orb.pos, false);
			}

			// After half the shell is gone, plant-muscle cords start detaching.
			if (a_orb.shellsBroken * 2 < shellN) {
				return;
			}
			const float vineSpan = static_cast<float>(shellN);
			const float vineProgress = std::clamp(
				(static_cast<float>(a_orb.shellsBroken) - vineSpan * 0.5f) / (vineSpan * 0.5f),
				0.0f,
				1.0f);
			const auto wantVines = static_cast<std::uint32_t>(
				std::floor(vineProgress * static_cast<float>(vineN) + 1e-4f));
			while (a_orb.vinesBroken < wantVines && a_orb.vinesBroken < vineN) {
				++a_orb.vinesBroken;
				// Tendril snap — small brew spit as the cord tears free.
				VentHollow(a_orb, plateShare * 0.25f, false);
			}
		}

		void Rupture(Orb& a_orb, RE::Actor* a_struck)
		{
			auto* caster = a_orb.caster ? RE::TESForm::LookupByID<RE::Actor>(a_orb.caster) : nullptr;
			const auto& cfg = Config::Get();
			const auto  mat = a_orb.charge.material ? a_orb.charge.material : PayloadMaterial();

			Audio::Release(a_orb.loopSound);
			Audio::Play("vineorb_pop", a_orb.pos, false);
			if (!a_orb.venting) {
				Audio::Play("vineorb_hiss", a_orb.pos, false);
			}

			const float remaining = std::max(a_orb.payloadLeft, 0.05f);
			VentHollow(a_orb, remaining, true);

			const float draw = DrawFraction(a_orb);
			const float pressure = std::clamp(draw * 1.15f, 0.25f, 1.5f);
			const float kinetic = 0.5f * a_orb.mass * a_orb.speed * a_orb.speed;
			const float vesselMass = std::max(0.35f, cfg.VineOrbSprayMass() * pressure) * remaining;
			const float dumpEnergy = kinetic * pressure + a_orb.charge.potential * 0.25f;
			const float liquidSpeed = std::max(
				FLP::Catalog::Speed(mat),
				a_orb.speed * cfg.VineOrbSpraySpeedMul() * 0.0028f *
					(0.65f + cfg.VineOrbForwardBias() * draw));
			const auto liquidCount = static_cast<std::uint32_t>(std::clamp(
				vesselMass * 140.0f * (0.70f + 0.30f * pressure),
				48.0f,
				480.0f));

			RE::NiPoint3 sprayDir = a_orb.dir;
			if (sprayDir.Unitize() <= 0.0f) {
				sprayDir = { 0.0f, 1.0f, 0.0f };
			}

			const auto coneN = std::max(16u, liquidCount / 3);
			(void)FLP::Emit::EmitAt(
				a_orb.pos.x,
				a_orb.pos.y,
				a_orb.pos.z,
				sprayDir.x * 0.92f,
				sprayDir.y * 0.92f,
				sprayDir.z * 0.92f + 0.25f,
				mat,
				coneN,
				liquidSpeed * 0.75f);

			RE::Actor* soakTarget = nullptr;
			if (a_orb.primaryLatch) {
				soakTarget = RE::TESForm::LookupByID<RE::Actor>(a_orb.primaryLatch);
			}
			if (!soakTarget) {
				soakTarget = a_struck;
			}
			if (soakTarget && caster) {
				const auto streamN = std::max(24u, liquidCount / 2);
				(void)FLP::Emit::StreamToward(
					caster,
					soakTarget,
					mat,
					streamN,
					liquidSpeed * (1.15f + 0.35f * draw));
				const float mul =
					(!soakTarget->IsHostileToActor(caster) && !cfg.VineOrbHurtsCaster()) ?
						cfg.VineOrbFriendlySprayMul() :
						1.0f;
				const float hit =
					std::min(cfg.VineOrbMaxDamage(), dumpEnergy * 0.00045f * mul);
				MaterialFx::Soak(soakTarget, mat, dumpEnergy * 0.002f * mul, false);
				MaterialFx::Wound(soakTarget, hit, mat);
				Constrict(caster, a_orb, soakTarget);
				if (soakTarget->IsHostileToActor(caster) || cfg.VineOrbHurtsCaster()) {
					ApplyPayloads(caster, a_orb, soakTarget);
				}
			}

			const float splashR = a_orb.radius * (1.4f + pressure * 0.6f);
			auto* exclude = cfg.VineOrbHurtsCaster() ? nullptr : caster;
			const auto caught = Targeting::ActorsNearPoint(caster, a_orb.pos, splashR, exclude);
			for (auto* victim : caught) {
				if (!victim || victim->IsDead() || victim == soakTarget) {
					continue;
				}
				if (!cfg.VineOrbHurtsCaster() && !victim->IsHostileToActor(caster)) {
					continue;
				}
				const float dist = a_orb.pos.GetDistance(victim->GetPosition());
				const float share = 1.0f - std::clamp(dist / std::max(splashR, 1.0f), 0.0f, 1.0f);
				if (share <= 0.0f) {
					continue;
				}
				const float dmg = std::min(
					cfg.VineOrbMaxDamage(),
					dumpEnergy * 0.00035f * share * (0.70f + vesselMass * 0.30f));
				MaterialFx::Soak(victim, mat, dumpEnergy * 0.0012f * share, false);
				MaterialFx::Wound(victim, dmg, mat);
			}

			if (cfg.VineOrbPuddleMass() > 0.0f) {
				SurfaceFlow::Seed(
					caster,
					a_orb.pos,
					mat,
					cfg.VineOrbPuddleMass() * vesselMass * pressure);
			}

			MaterialFx::HitWorld(a_orb.pos, mat, splashR, dumpEnergy);

			if (auto* spell = a_orb.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) : nullptr) {
				if (const auto hazard = HazardFor(spell)) {
					auto* anchor = soakTarget ?
						static_cast<RE::TESObjectREFR*>(soakTarget) :
						static_cast<RE::TESObjectREFR*>(caster);
					if (anchor) {
						(void)VmBridge::PlaceHazard(hazard, anchor);
					}
				}
			}

			if (caster && Hydra::CanGrow(a_orb.hydraGen)) {
				const auto& hcfg = Config::Get();
				const auto  heads = Hydra::HeadCount();
				if (Hydra::PayGrow(caster, a_orb.charge.arcane, heads, a_orb.hydraGen)) {
					const float strength = Hydra::HeadStrength();
					std::vector<RE::NiPoint3> dirs;
					Hydra::FillHeadDirs(
						caster,
						a_orb.pos,
						a_orb.dir,
						heads,
						Hydra::Pattern::Chain,
						dirs);
					std::uint32_t spawned = 0;
					for (const auto& dir : dirs) {
						if (g_orbs.size() + g_pendingHydra.size() >= hcfg.VineOrbMaxLive()) {
							break;
						}
						Orb child = a_orb;
						child.hydraGen = a_orb.hydraGen + 1;
						child.phase = Phase::kThrown;
						child.released = true;
						child.venting = false;
						child.loopSound = 0;
						child.mass = std::max(0.12f, a_orb.mass * strength);
						child.radius = std::max(20.0f, a_orb.radius * std::sqrt(strength));
						child.speed = std::max(80.0f, a_orb.speed * std::sqrt(strength));
						child.life = std::max(0.40f, a_orb.life * strength);
						child.payloadLeft = std::clamp(a_orb.payloadLeft * strength, 0.08f, 1.0f);
						child.charge.arcane *= strength;
						child.charge.potential *= strength;
						child.charge.durability *= strength;
						const auto mut = Hydra::MutateHead(
							a_orb.charge.material, spawned, a_orb.hydraGen);
						child.speed *= mut.speedMul;
						child.radius = std::max(20.0f, child.radius * mut.radiusMul);
						child.charge.durability *= mut.durabilityMul;
						child.charge.maxDurability = child.charge.durability;
						if (mut.material) {
							child.charge.material = mut.material;
						}
						child.dir = dir;
						child.pos = a_orb.pos + dir * (child.radius * 1.2f);
						child.center = child.pos;
						child.twineId = 0;
						child.primaryLatch = 0;
						g_pendingHydra.push_back(std::move(child));
						++spawned;
					}
					if (spawned > 0) {
						Hydra::Announce(a_orb.pos);
					}
				}
			}

			if (caster && ClusterBomb::CanSplit(a_orb.clusterBombGen)) {
				const auto& ccfg = Config::Get();
				const auto  subs = ClusterBomb::SubCount();
				const float n = static_cast<float>(std::max(subs, 1u));
				const float even = 1.0f / n;
				const float strength = std::min(even, ClusterBomb::SubStrength());
				const float speedShare = 1.0f / std::sqrt(n);
				std::vector<RE::NiPoint3> dirs;
				ClusterBomb::FillSubDirs(
					caster,
					a_orb.pos,
					a_orb.dir,
					subs,
					ClusterBomb::ResolvePattern(ClusterBomb::Condition::Break),
					dirs);
				std::uint32_t spawned = 0;
				for (const auto& dir : dirs) {
					if (g_orbs.size() + g_pendingHydra.size() >= ccfg.VineOrbMaxLive()) {
						break;
					}
					if (spawned >= ClusterBomb::MaxLiveSubs()) {
						break;
					}
					Orb child = a_orb;
					child.clusterBombGen = a_orb.clusterBombGen + 1;
					child.hydraGen = 0;
					child.phase = Phase::kThrown;
					child.released = true;
					child.venting = false;
					child.loopSound = 0;
					child.mass = std::max(0.12f, a_orb.mass * even);
					child.radius = std::max(20.0f, a_orb.radius * std::sqrt(even));
					child.speed = std::max(80.0f, a_orb.speed * speedShare);
					child.life = std::max(0.40f, a_orb.life * even);
					child.payloadLeft = std::clamp(a_orb.payloadLeft * strength, 0.08f, 1.0f);
					child.charge.arcane *= strength;
					child.charge.potential *= strength;
					child.charge.durability *= strength;
					child.charge.maxDurability = child.charge.durability;
					child.dir = dir;
					child.pos = a_orb.pos + dir * (child.radius * 1.2f);
					child.center = child.pos;
					child.twineId = 0;
					child.primaryLatch = 0;
					g_pendingHydra.push_back(std::move(child));
					++spawned;
				}
				if (spawned > 0) {
					ClusterBomb::Announce(a_orb.pos);
				}
			}

			if (caster && !a_orb.forkingGrew) {
				Forking::NativeShare share;
				if (Forking::PrepareNativeSplit(
						caster,
						a_orb.pos,
						a_orb.dir,
						a_orb.forkingGen,
						Forking::Condition::Impact,
						share)) {
					const auto& fcfg = Config::Get();
					std::uint32_t spawned = 0;
					for (const auto& dir : share.dirs) {
						if (g_orbs.size() + g_pendingHydra.size() >= fcfg.VineOrbMaxLive()) {
							break;
						}
						if (spawned >= Forking::MaxLiveHeads()) {
							break;
						}
						Orb child = a_orb;
						child.forkingGen = a_orb.forkingGen + 1;
						child.forkingGrew = false;
						child.hydraGen = 0;
						child.clusterBombGen = 0;
						child.phase = Phase::kThrown;
						child.released = true;
						child.venting = false;
						child.loopSound = 0;
						child.releasedAge = 0.0f;
						child.mass = std::max(0.12f, a_orb.mass * share.even);
						child.radius = std::max(20.0f, a_orb.radius * std::sqrt(share.even));
						child.speed = std::max(80.0f, a_orb.speed * share.speedShare);
						child.life = std::max(0.40f, a_orb.life * share.even);
						child.payloadLeft = std::clamp(a_orb.payloadLeft * share.strength, 0.08f, 1.0f);
						child.charge.arcane *= share.strength;
						child.charge.potential *= share.strength;
						child.charge.durability *= share.strength;
						child.charge.maxDurability = child.charge.durability;
						child.dir = dir;
						child.pos = a_orb.pos + dir * (child.radius * 1.2f);
						child.center = child.pos;
						child.twineId = 0;
						child.primaryLatch = 0;
						g_pendingHydra.push_back(std::move(child));
						++spawned;
					}
					InheritTwinePending(a_orb, spawned);
					if (spawned > 0) {
						a_orb.forkingGrew = true;
					}
				}
			}

			if (caster && !a_orb.splitterGrew) {
				Splitter::NativeShare share;
				if (Splitter::PrepareNativeSplit(
						caster,
						a_orb.pos,
						a_orb.dir,
						a_orb.splitterGen,
						Splitter::Condition::Impact,
						share)) {
					const auto& scfg = Config::Get();
					std::uint32_t spawned = 0;
					for (const auto& dir : share.dirs) {
						if (g_orbs.size() + g_pendingHydra.size() >= scfg.VineOrbMaxLive()) {
							break;
						}
						if (spawned >= Splitter::MaxLiveChildren()) {
							break;
						}
						Orb child = a_orb;
						child.splitterGen = a_orb.splitterGen + 1;
						child.splitterGrew = false;
						child.hydraGen = 0;
						child.clusterBombGen = 0;
						child.forkingGen = 0;
						child.phase = Phase::kThrown;
						child.released = true;
						child.venting = false;
						child.loopSound = 0;
						child.releasedAge = 0.0f;
						child.mass = std::max(0.12f, a_orb.mass * share.even);
						child.radius = std::max(20.0f, a_orb.radius * std::sqrt(share.even));
						child.speed = std::max(80.0f, a_orb.speed * share.speedShare);
						child.life = std::max(0.40f, a_orb.life * share.even);
						child.payloadLeft = std::clamp(a_orb.payloadLeft * share.strength, 0.08f, 1.0f);
						child.charge.arcane *= share.strength;
						child.charge.potential *= share.strength;
						child.charge.durability *= share.strength;
						child.charge.maxDurability = child.charge.durability;
						child.dir = dir;
						child.pos = a_orb.pos + dir * (child.radius * 1.2f);
						child.center = child.pos;
						child.twineId = 0;
						child.primaryLatch = 0;
						g_pendingHydra.push_back(std::move(child));
						++spawned;
					}
					InheritTwinePending(a_orb, spawned);
					if (spawned > 0) {
						a_orb.splitterGrew = true;
					}
				}
			}

			if (a_struck && a_orb.twineId) {
				Twining::OnHit(a_orb.twineId, a_struck->GetPosition());
			}
			DropTwine(a_orb);
			Triggers::ReportImpact();
			if (a_orb.charge.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					caster,
					a_orb.pos,
					a_orb.charge.arcane,
					a_orb.charge.potential,
					GravityMatrix::Condition::Impact,
					a_orb.charge.material,
					false,
					a_orb.charge.gravityVolley);
			}
			if (a_orb.charge.energyLeach || EnergyLeach::Live()) {
				if (a_struck) {
					(void)EnergyLeach::OnHit(
						caster, a_struck, a_orb.pos, a_orb.speed, &a_orb.charge);
				} else {
					(void)EnergyLeach::HarvestAt(
						caster, a_orb.pos, a_orb.speed, a_orb.charge.arcane, &a_orb.charge);
				}
			}
			if (a_orb.charge.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					caster,
					a_orb.pos,
					a_orb.charge.arcane,
					a_orb.charge.potential,
					DevouringChaos::Condition::Impact,
					a_orb.charge.material,
					false);
			}
			const float leftover = a_orb.charge.potential + kinetic;
			if (!Groundburst::TryBurst(
					caster, a_orb.pos, &a_orb.charge, leftover, a_struck == nullptr)) {
				Construct::Dump(caster, a_orb.pos, a_orb.charge.arcane, a_orb.charge.potential);
			}
			a_orb.charge = {};
			a_orb.payloadLeft = 0.0f;
		}

		void SeekVines(Orb& a_orb, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			const auto  aim = AimDir(a_caster, a_orb.pos);
			a_orb.dir = aim;

			const float grow = (cfg.VineOrbVineSeek() / std::max(0.2f, cfg.VineOrbMaxCharge())) * a_seconds;
			for (auto& vine : a_orb.vines) {
				vine.length = std::min(cfg.VineOrbVineSeek(), vine.length + grow);
			}

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_orb.pos,
				cfg.VineOrbVineSeek(),
				a_caster);

			RE::Actor* best = nullptr;
			float      bestScore = -1.0f;
			for (auto* candidate : nearby) {
				if (!candidate || candidate->IsDead()) {
					continue;
				}
				if (!candidate->IsHostileToActor(a_caster)) {
					continue;
				}
				auto to = candidate->GetPosition() - a_orb.pos;
				const float dist = to.Length();
				if (dist <= 1.0f || dist > cfg.VineOrbVineSeek()) {
					continue;
				}
				to /= dist;
				const float facing = to.x * aim.x + to.y * aim.y + to.z * aim.z;
				if (facing < 0.55f) {
					continue;
				}
				const float score = facing * (1.0f - dist / cfg.VineOrbVineSeek());
				if (score > bestScore) {
					bestScore = score;
					best = candidate;
				}
			}

			if (!best) {
				return;
			}

			const float reach = a_orb.vines.empty() ? 0.0f : a_orb.vines.front().length;
			const float dist = best->GetPosition().GetDistance(a_orb.pos);
			if (dist > std::max(cfg.VineOrbVineLatch(), reach)) {
				return;
			}

			bool anyNew = false;
			for (auto& vine : a_orb.vines) {
				if (vine.latch == 0) {
					vine.latch = best->GetFormID();
					anyNew = true;
				}
			}
			a_orb.primaryLatch = best->GetFormID();
			if (anyNew) {
				Audio::Play("vineorb_latch", a_orb.pos, false);
				const float mass = Kinetics::MassOf(best);
				const auto  yank = Kinetics::Solve(
					mass,
					dist,
					cfg.VineOrbVineBind() * 8.0f,
					cfg.VineOrbConstrictImpulse() * 0.45f,
					static_cast<std::uint32_t>(a_orb.vines.size()));
				(void)Motion::Yank(best, a_caster, yank.impulse * 0.35f);
			} else {
				const float mass = Kinetics::MassOf(best);
				const auto  yank = Kinetics::Solve(
					mass,
					dist,
					cfg.VineOrbVineBind() * 4.0f,
					cfg.VineOrbConstrictImpulse() * 0.25f,
					1);
				(void)Motion::Yank(best, a_caster, yank.impulse * 0.15f * a_seconds);
			}
		}

		void Release(Orb& a_orb, RE::Actor* a_caster)
		{
			if (a_orb.released || a_orb.phase != Phase::kCharging) {
				return;
			}
			const auto& cfg = Config::Get();
			a_orb.released = true;
			a_orb.phase = Phase::kThrown;

			// Draw length → muzzle velocity (slingshot).
			const float draw = DrawFraction(a_orb);
			a_orb.speed = cfg.VineOrbReleaseSpeed() * (0.40f + 0.60f * draw);
			a_orb.dir = AimDir(a_caster, a_orb.pos);
            if(Mouth::Ship(a_caster)) Muzzle::Mouth(a_caster,a_orb.pos,a_orb.dir);

			// Band already hooked: aim hard at the latched hostile.
			if (a_orb.primaryLatch) {
				if (auto* latch = RE::TESForm::LookupByID<RE::Actor>(a_orb.primaryLatch)) {
					auto home = latch->GetPosition() - a_orb.pos;
					home.z += 40.0f;
					if (home.Unitize() > 0.0f) {
						const float latchBias = std::clamp(0.55f + cfg.VineOrbForwardBias() * 0.35f, 0.55f, 0.92f);
						a_orb.dir = a_orb.dir * (1.0f - latchBias) + home * latchBias;
						(void)a_orb.dir.Unitize();
					}
				}
			}

			Audio::Release(a_orb.loopSound);
			Audio::Play("vineorb_throw", a_orb.pos, false);
			a_orb.spawnZ = a_orb.pos.z;
			if (!a_orb.primaryLatch && (a_orb.charge.grenade || LobbingGrenade::Active())) {
				(void)LobbingGrenade::Launch(a_orb.dir, a_orb.speed, a_orb.grenade, false);
			}
		}

		void StepCharging(Orb& a_orb, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_orb.chargeAge += a_seconds;
			a_orb.pos = a_caster->GetPosition();
			a_orb.pos.z += 90.0f;
			a_orb.dir = AimDir(a_caster, a_orb.pos);
            if(Mouth::Ship(a_caster)) Muzzle::Mouth(a_caster,a_orb.pos,a_orb.dir);

			const bool twined = a_orb.twineId != 0;
			const bool twineLeader = twined && Twining::IsLeader(a_orb.twineId);
			const float slice = !twined ?
				1.0f :
				(twineLeader ? Twining::ShareA() : (1.0f - Twining::ShareA()));

			if (cfg.VineOrbEssencePerSecond() > 0.0f) {
				const float cost = cfg.VineOrbEssencePerSecond() * a_seconds;
				if (!twined || twineLeader) {
					if (!Essence::Spend(a_caster, cost)) {
						Release(a_orb, a_caster);
						if (twined) {
							for (auto& other : g_orbs) {
								if (&other != &a_orb &&
								    other.caster == a_orb.caster &&
								    other.phase == Phase::kCharging) {
									Release(other, a_caster);
								}
							}
						}
						return;
					}
					a_orb.refundable.Record(cost);
				}
				a_orb.charge.arcane += cost * 0.35f * slice;
			}

			a_orb.charge.potential += cfg.VineOrbPotentialPerSecond() * a_seconds * slice;
			a_orb.charge.maxDurability = std::max(1.0f, cfg.VineOrbFragileDurability());
			if (a_orb.charge.durability <= 0.0f || a_orb.charge.durability > a_orb.charge.maxDurability) {
				a_orb.charge.durability = a_orb.charge.maxDurability;
			}
			const float stress = cfg.VineOrbPotentialPerSecond() * a_seconds * cfg.VineOrbPressureStress() * slice;
			(void)Construct::Stress(a_orb.charge, stress);
			BreakSegmentsFromIntegrity(a_orb);

			if (twined) {
				if (twineLeader) {
					a_orb.center = a_orb.pos;
				}
				const auto off = Twining::Tick(
					a_orb.twineId, a_orb.center, a_orb.dir, a_seconds);
				a_orb.pos = a_orb.center + off;
			}

			// Draw phase: vines grab first so release has a hooked host.
			SeekVines(a_orb, a_caster, a_seconds);

			if (!cfg.VineOrbHoldToCharge()) {
				Release(a_orb, a_caster);
			} else {
				const bool held = Mouth::Held(a_caster->GetFormID(),HoldingCast() || a_orb.chargeAge < cfg.VineOrbChargeGrace());
				if (!held || a_orb.chargeAge >= cfg.VineOrbMaxCharge()) {
					Release(a_orb, a_caster);
				}
			}
			if (a_orb.charge.durability <= 0.0f) {
				Rupture(a_orb, nullptr);
			}
		}

		void StepThrown(Orb& a_orb, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_orb.releasedAge += a_seconds;
			a_orb.life -= a_seconds;
			TickImmune(a_orb, a_seconds);

			if (a_orb.forkingGen) {
				Forking::Condition cond = Forking::Condition::Timer;
				if (Forking::PickMidair(a_orb.releasedAge, a_orb.forkingGen, a_caster, a_orb.pos, cond)) {
					Forking::NativeShare share;
					if (Forking::PrepareNativeSplit(
							a_caster, a_orb.pos, a_orb.dir, a_orb.forkingGen, cond, share)) {
						std::uint32_t spawned = 0;
						for (const auto& dir : share.dirs) {
							if (g_orbs.size() + g_pendingHydra.size() >= cfg.VineOrbMaxLive()) {
								break;
							}
							if (spawned >= Forking::MaxLiveHeads()) {
								break;
							}
							Orb child = a_orb;
							child.forkingGen = a_orb.forkingGen + 1;
							child.forkingGrew = false;
							child.hydraGen = 0;
							child.clusterBombGen = 0;
							child.loopSound = 0;
							child.releasedAge = 0.0f;
							child.mass = std::max(0.12f, a_orb.mass * share.even);
							child.radius = std::max(20.0f, a_orb.radius * std::sqrt(share.even));
							child.speed = std::max(80.0f, a_orb.speed * share.speedShare);
							child.life = std::max(0.40f, a_orb.life * share.even);
							child.payloadLeft = std::clamp(a_orb.payloadLeft * share.strength, 0.08f, 1.0f);
							child.charge.arcane *= share.strength;
							child.charge.potential *= share.strength;
							child.charge.durability *= share.strength;
							child.charge.maxDurability = child.charge.durability;
							child.dir = dir;
							child.pos = a_orb.pos + dir * (child.radius * 1.2f);
							child.center = child.pos;
							child.twineId = 0;
							if (a_orb.charge.seeking) {
								child.charge.seeking = true;
								Seeking::Inherit(child.seek, a_orb.seek);
							}
							g_pendingHydra.push_back(std::move(child));
							++spawned;
						}
						InheritTwinePending(a_orb, spawned);
						if (spawned > 0) {
							a_orb.forkingGrew = true;
							DropTwine(a_orb);
							a_orb.charge = {};
							a_orb.payloadLeft = 0.0f;
							return;
						}
					}
				}
			}

			if (a_orb.splitterGen && !a_orb.splitterGrew) {
				Splitter::Condition cond = Splitter::Condition::Distance;
				if (Splitter::PickMidair(
						a_orb.releasedAge,
						a_orb.splitterGen,
						a_caster,
						a_orb.pos,
						a_orb.releasedAge * a_orb.speed,
						cond)) {
					Splitter::NativeShare share;
					if (Splitter::PrepareNativeSplit(
							a_caster, a_orb.pos, a_orb.dir, a_orb.splitterGen, cond, share)) {
						std::uint32_t spawned = 0;
						for (const auto& dir : share.dirs) {
							if (g_orbs.size() + g_pendingHydra.size() >= cfg.VineOrbMaxLive()) {
								break;
							}
							if (spawned >= Splitter::MaxLiveChildren()) {
								break;
							}
							Orb child = a_orb;
							child.splitterGen = a_orb.splitterGen + 1;
							child.splitterGrew = false;
							child.hydraGen = 0;
							child.clusterBombGen = 0;
							child.forkingGen = 0;
							child.loopSound = 0;
							child.releasedAge = 0.0f;
							child.mass = std::max(0.12f, a_orb.mass * share.even);
							child.radius = std::max(20.0f, a_orb.radius * std::sqrt(share.even));
							child.speed = std::max(80.0f, a_orb.speed * share.speedShare);
							child.life = std::max(0.40f, a_orb.life * share.even);
							child.payloadLeft = std::clamp(a_orb.payloadLeft * share.strength, 0.08f, 1.0f);
							child.charge.arcane *= share.strength;
							child.charge.potential *= share.strength;
							child.charge.durability *= share.strength;
							child.charge.maxDurability = child.charge.durability;
							child.dir = dir;
							child.pos = a_orb.pos + dir * (child.radius * 1.2f);
							child.center = child.pos;
							child.twineId = 0;
							g_pendingHydra.push_back(std::move(child));
							++spawned;
						}
						InheritTwinePending(a_orb, spawned);
						if (spawned > 0) {
							a_orb.splitterGrew = true;
							DropTwine(a_orb);
							a_orb.charge = {};
							a_orb.payloadLeft = 0.0f;
							return;
						}
					}
				}
			}

			const bool twined = a_orb.twineId != 0;
			const bool twineLeader = twined && Twining::IsLeader(a_orb.twineId);
			if (twined && twineLeader) {
				a_orb.pos = a_orb.center;
			}

			if ((!twined || twineLeader) && a_orb.charge.seeking) {
				(void)Seeking::Tick(
					a_caster,
					a_orb.pos,
					a_orb.dir,
					a_orb.speed,
					a_seconds,
					a_orb.seek,
					&a_orb.charge.arcane);
			} else if ((!twined || twineLeader) && a_orb.primaryLatch) {
				if (auto* latch = RE::TESForm::LookupByID<RE::Actor>(a_orb.primaryLatch)) {
					auto home = latch->GetPosition() - a_orb.pos;
					if (home.Unitize() > 0.0f) {
						const float bias = 0.55f * a_seconds;
						a_orb.dir = a_orb.dir * (1.0f - bias) + home * bias;
						(void)a_orb.dir.Unitize();
					}
				}
			}

			if ((!twined || twineLeader) && LobbingGrenade::OwnsGravity(a_orb.grenade)) {
				if (LobbingGrenade::Tick(
						a_caster,
						a_orb.pos,
						a_orb.dir,
						a_orb.speed,
						a_seconds,
						a_orb.grenade)) {
					Rupture(a_orb, nullptr);
					return;
				}
			}

			if (!twined || twineLeader) {
				Travel::Overlay(
					a_caster,
					a_orb.pos,
					a_orb.dir,
					a_seconds,
					a_orb.mass,
					40.0f,
					&a_orb.charge.arcane,
					a_orb.helix,
					a_orb.charge.wild,
					a_orb.charge.seeking || a_orb.primaryLatch != 0,
					a_orb.travel);
			}

			const auto from = a_orb.pos;
			if (twined) {
				if (twineLeader) {
					if (a_orb.charge.spirally) {
						Travel::Spin(
							a_orb.dir,
							a_orb.helix,
							a_seconds,
							cfg.SpirallySpinRate(),
							cfg.SpirallyRadius(),
							Travel::ChargeMul(a_orb.charge.arcane, a_orb.mass),
							&a_orb.charge.arcane,
							a_orb.charge.wild);
					}
					a_orb.pos += a_orb.dir * (a_orb.speed * a_seconds);
					a_orb.center = a_orb.pos;
				}
				const auto off = Twining::Tick(
					a_orb.twineId, a_orb.center, a_orb.dir, a_seconds);
				a_orb.pos = a_orb.center + off;
			} else if (a_orb.charge.spirally) {
				(void)Spirally::Tick(
					a_caster,
					a_orb.pos,
					a_orb.dir,
					a_orb.speed,
					a_seconds,
					a_orb.helix,
					&a_orb.charge.arcane,
					a_orb.mass,
					a_orb.charge.wild);
			} else {
				a_orb.pos += a_orb.dir * (a_orb.speed * a_seconds);
			}
			a_orb.travelled += a_orb.speed * a_seconds;

			if (LobbingGrenade::OwnsGravity(a_orb.grenade)) {
				const float drop = LobbingGrenade::FloorDrop();
				if (a_orb.pos.z <= a_orb.spawnZ - drop) {
					if (!LobbingGrenade::OnHit(a_orb.dir, a_orb.speed, a_orb.grenade)) {
						a_orb.pos.z = a_orb.spawnZ - drop + 6.0f;
					} else {
						Rupture(a_orb, nullptr);
						return;
					}
				}
			}

			RE::Actor* struck = nullptr;
			float      first = 2.0f;
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_orb.pos,
				a_orb.radius * 2.0f + a_orb.speed * a_seconds,
				cfg.VineOrbHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead() || IsImmune(a_orb, victim->GetFormID())) {
					continue;
				}
				if (!cfg.VineOrbHurtsCaster() && !victim->IsHostileToActor(a_caster)) {
					continue;
				}
				const auto  delta = victim->GetPosition() - from;
				const float along = delta.x * a_orb.dir.x + delta.y * a_orb.dir.y + delta.z * a_orb.dir.z;
				const float span = a_orb.speed * a_seconds;
				if (along < 0.0f || along > span + a_orb.radius) {
					continue;
				}
				const auto  closest = from + a_orb.dir * along;
				const float dist = closest.GetDistance(victim->GetPosition());
				if (dist > a_orb.radius) {
					continue;
				}
				const float t = along / std::max(span, 1.0f);
				if (t < first) {
					first = t;
					struck = victim;
				}
			}

			if (struck) {
				a_orb.pos = from + a_orb.dir * (a_orb.speed * a_seconds * first);
				if ((a_orb.charge.piercing || Piercing::Live()) &&
				    a_orb.pierceHits < Piercing::MultiHitCap()) {
					const bool allyGhost = a_caster &&
						!Piercing::MayHitAlly(a_caster, struck);
					if (!allyGhost) {
						PierceSoak(a_orb, a_caster, struck);
					} else {
						MakeImmune(a_orb, struck->GetFormID(), 0.18f);
					}
					const auto after = Piercing::ConsumeHit(
						a_caster,
						struck,
						a_orb.pierceHits,
						a_orb.speed,
						&a_orb.charge.potential,
						a_orb.pos,
						a_orb.dir);
					if (after != Piercing::After::Stop) {
						return;
					}
				}
				Rupture(a_orb, struck);
				return;
			}

			(void)Construct::Stress(a_orb.charge, cfg.VineOrbPressureStress() * 8.0f * a_seconds);
			BreakSegmentsFromIntegrity(a_orb);
			if (a_orb.charge.durability <= 0.0f || a_orb.payloadLeft <= 0.02f ||
			    a_orb.life <= 0.0f || a_orb.travelled > 6000.0f) {
				Rupture(a_orb, nullptr);
			}
		}
	}

	void Latch(RE::Actor* caster, RE::Actor* victim, float durationScale)
	{
		if (!caster || !victim || !Config::Get().VineOrbEnabled()) return;
		Orb shell{};
		shell.charge.material=PayloadMaterial();
		shell.vines.resize(std::clamp(Config::Get().VineOrbVineCount(),1u,12u));
		Constrict(caster,shell,victim,durationScale);
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.VineOrbEnabled()) {
			return false;
		}

		// Re-Fire while held refreshes existing charging orbs (Wave pattern).
		bool refreshed = false;
		for (auto& live : g_orbs) {
			if (live.phase == Phase::kCharging && live.caster == a_caster->GetFormID()) {
				if (a_caster->IsPlayerRef()) live.refundable.Record(PendingEssence::Claim());
				live.chargeAge = std::min(live.chargeAge, cfg.VineOrbChargeGrace() * 0.5f);
				refreshed = true;
			}
		}
		if (refreshed) {
			return true;
		}

		const std::uint32_t emittersN = std::max<std::uint32_t>(1, a_projectiles);
		const bool          twine = Twining::Active();
		const std::uint32_t need = twine ? 2u : 1u;
		while (g_orbs.size() + need > cfg.VineOrbMaxLive() && !g_orbs.empty()) {
			auto& oldest = g_orbs.front();
			auto* oldCaster = oldest.caster ? RE::TESForm::LookupByID<RE::Actor>(oldest.caster) : nullptr;
			DropTwine(oldest);
			Construct::Dump(oldCaster, oldest.pos, oldest.charge.arcane, oldest.charge.potential);
			Audio::Release(oldest.loopSound);
			g_orbs.erase(g_orbs.begin());
		}

		const float paid = Construct::LastCost();
		auto stamp = [&](Orb& orb, float a_share) {
			orb.caster = a_caster->GetFormID();
			orb.spell = a_spell->GetFormID();
			orb.phase = Phase::kCharging;
			if (a_caster->IsPlayerRef()) orb.refundable.Record(PendingEssence::Claim());
			orb.mass = 0.4f * a_share;
			orb.radius = cfg.VineOrbHitRadius();
			orb.life = 4.0f;
			orb.pos = a_caster->GetPosition();
			orb.pos.z += 90.0f;
			orb.dir = AimDir(a_caster, orb.pos);
            if(Mouth::Ship(a_caster)) Muzzle::Mouth(a_caster,orb.pos,orb.dir);
			orb.center = orb.pos;
			orb.charge = Construct::Make(paid * a_share, orb.mass);
			orb.charge.maxDurability = std::max(1.0f, cfg.VineOrbFragileDurability());
			orb.charge.durability = orb.charge.maxDurability;
			orb.charge.material = PayloadMaterial();
			if (orb.charge.hydra || Hydra::Active()) {
				orb.hydraGen = 1;
			}
			if (orb.charge.clusterBomb || ClusterBomb::Active()) {
				orb.clusterBombGen = 1;
			}
			if (orb.charge.forking || Forking::Active()) {
				orb.forkingGen = 1;
			}
			if (orb.charge.splitter || Splitter::Active()) {
				orb.splitterGen = 1;
			}
			if (orb.charge.seeking || Seeking::Wanted()) {
				orb.charge.seeking = true;
				orb.charge.seekTurnMul = Seeking::TurnMulNow();
				orb.seek.turnMul = orb.charge.seekTurnMul;
			}
			if (orb.charge.piercing || Piercing::Active()) {
				orb.charge.piercing = true;
			}
			const auto vines = twine ?
				std::clamp(cfg.VineOrbVineCount(), 2u, 12u) :
				std::clamp(
					cfg.VineOrbVineCount() + std::max(0, static_cast<int>(emittersN) - 1),
					2u,
					12u);
			orb.vines.resize(vines);
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						orb.payloads.push_back(payload->GetFormID());
					}
				}
			}
			orb.travel = Travel::ReadMotion(a_spell, a_payloads);
			if (orb.travel.spirally) {
				orb.charge.spirally = true;
			}
		};

		Construct::RememberMaterial(cfg.VineOrbPayloadMaterial());

		if (twine) {
			const float shareA = Twining::ShareA();
			Orb         orbA;
			Orb         orbB;
			stamp(orbA, shareA);
			stamp(orbB, 1.0f - shareA);
			orbA.twineId = Twining::AllocId();
			orbB.twineId = Twining::AllocId();
			Twining::Bind(
				orbA.twineId,
				orbB.twineId,
				orbA.pos,
				orbA.dir,
				std::sqrt(static_cast<float>(emittersN)));
			Audio::Play("vineorb_charge", orbA.pos, false);
			orbA.loopSound = Audio::Play("vineorb_charge", orbA.pos, true);
			orbB.loopSound = Audio::Play("vineorb_charge", orbB.pos, true);
			g_orbs.push_back(std::move(orbA));
			g_orbs.push_back(std::move(orbB));
		} else {
			Orb orb;
			stamp(orb, 1.0f);
			Audio::Play("vineorb_charge", orb.pos, false);
			orb.loopSound = Audio::Play("vineorb_charge", orb.pos, true);
			g_orbs.push_back(std::move(orb));
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		TickSqueeze(a_seconds);
		const auto cap = Config::Get().VineOrbMaxLive();
		for (auto& child : g_pendingHydra) {
			if (g_orbs.size() >= cap) {
				break;
			}
			g_orbs.push_back(std::move(child));
		}
		g_pendingHydra.clear();
		if (g_orbs.empty()) {
			return;
		}

		for (auto it = g_orbs.begin(); it != g_orbs.end();) {
			auto* caster = it->caster ? RE::TESForm::LookupByID<RE::Actor>(it->caster) : nullptr;
			if (!caster) {
				Audio::Release(it->loopSound);
				DropTwine(*it);
				it = g_orbs.erase(it);
				continue;
			}

			if (it->phase == Phase::kCharging) {
				if (Input::ReloadThisFrame() && caster && caster->IsPlayerRef()) {
					const float paid = it->refundable.Take();
					if (paid > 0.f) Essence::Set(caster, Essence::Get(caster) + paid);
					Audio::Release(it->loopSound);
					DropTwine(*it);
					it = g_orbs.erase(it);
					continue;
				}
				StepCharging(*it, caster, a_seconds);
				if (caster && caster->IsPlayerRef() && it->phase == Phase::kCharging)
					ConduitVisuals::ReportCharge(DrawFraction(*it));
			} else {
				StepThrown(*it, caster, a_seconds);
			}

			if (it->charge.arcane <= 0.0f && it->charge.potential <= 0.0f &&
			    it->charge.durability <= 0.0f && it->phase == Phase::kThrown) {
				Audio::Release(it->loopSound);
				DropTwine(*it);
				it = g_orbs.erase(it);
				continue;
			}
			// Rupture clears charge; drop spent instances.
			if (it->charge.maxDurability > 0.0f && it->charge.durability <= 0.0f &&
			    it->charge.potential <= 0.0f && it->charge.arcane <= 0.0f) {
				Audio::Release(it->loopSound);
				DropTwine(*it);
				it = g_orbs.erase(it);
				continue;
			}
			++it;
		}

		for (auto& child : g_pendingHydra) {
			if (g_orbs.size() >= cap) {
				break;
			}
			g_orbs.push_back(std::move(child));
		}
		g_pendingHydra.clear();

		// Second pass: ruptured orbs zero the charge in Rupture — erase empties.
		for (auto it = g_orbs.begin(); it != g_orbs.end();) {
			if (it->charge.arcane <= 0.0f && it->charge.potential <= 0.0f &&
			    it->charge.durability <= 0.0f) {
				Audio::Release(it->loopSound);
				DropTwine(*it);
				it = g_orbs.erase(it);
			} else {
				++it;
			}
		}
	}

	std::size_t Count()
	{
		return g_orbs.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& orb : g_orbs) {
			total += orb.charge.potential;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		float taken = 0.0f;
		for (auto& orb : g_orbs) {
			taken += Construct::TakePotential(orb.charge, a_fraction);
		}
		return taken;
	}

	void Collapse()
	{
		for (auto& orb : g_orbs) {
			auto* caster = orb.caster ? RE::TESForm::LookupByID<RE::Actor>(orb.caster) : nullptr;
			Rupture(orb, nullptr);
			(void)caster;
		}
		g_orbs.clear();
		g_pendingHydra.clear();
		g_squeeze.clear();
	}

	void Clear()
	{
		for (auto& orb : g_orbs) {
			Audio::Release(orb.loopSound);
		}
		g_orbs.clear();
		g_pendingHydra.clear();
		g_squeeze.clear();
	}
}
