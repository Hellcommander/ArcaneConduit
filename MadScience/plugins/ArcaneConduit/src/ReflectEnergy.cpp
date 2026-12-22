#include "ReflectEnergy.h"

#include "ArcPath.h"
#include "Audio.h"
#include "Config.h"
#include "FieldImpact.h"
#include "Construct.h"
#include "DimRift.h"
#include "EnergyLeach.h"
#include "Essence.h"
#include "Flight.h"
#include "GravityMatrix.h"
#include "Havok.h"
#include "HostOfChains.h"
#include "LiveProjectile.h"
#include "Overheat.h"
#include "Spells.h"
#include "Targeting.h"
#include "Triggers.h"
#include "Twining.h"
#include "VisualFx.h"
#include "Wildmagic.h"

#include "RE/A/Actor.h"
#include "RE/B/BSContainer.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/N/NiPoint.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace ARC::ReflectEnergy
{
	namespace
	{

		enum class Mode : std::uint8_t
		{
			kReflect,
			kRedirect,
			kAbsorbThenReflect,
			kChaos
		};

		enum class VectorMode : std::uint8_t
		{
			kIncoming,
			kAim,
			kTarget
		};

		enum class Kind : std::uint8_t
		{
			kFlight,
			kTes
		};

		struct Pending
		{
			Kind                kind{ Kind::kFlight };
			Flight::CaughtRound flight;
			RE::TESFormID       tesId{ 0 };
			RE::NiPoint3        pos;
			RE::NiPoint3        inDir;
			float               speed{ 0.0f };
			float               mass{ 8.0f };
			float               arcane{ 0.0f };
			float               delay{ 0.0f };
			float               power{ 1.0f };
			std::uint32_t       material{ 0 };
			bool                twinLost{ false };
		};

		struct Field
		{
			RE::TESFormID                     caster{ 0 };
			std::vector<RE::TESFormID>        payloads;
			RE::NiPoint3                      pos;
			float                             radius{ 2.0f };       // metres
			float                             remaining{ 2.0f };
			float                             maxMass{ 40.0f };
			float                             momentumMin{ 11.0f };  // kg*m/s
			float                             convert{ 0.45f };
			float                             peReturn{ 40.0f };
			float                             reflectDelay{ 0.05f };
			float                             bank{ 0.0f };
			Mode                              mode{ Mode::kReflect };
			VectorMode                        vector{ VectorMode::kIncoming };
			Construct::Charge                 charge{};
			std::vector<Pending>              pending;
			std::unordered_set<RE::TESFormID> immune;
			std::uint32_t                     loopSound{ 0 };
			std::uint32_t                     maxPending{ 6 };
		};

		std::vector<Field> g_fields;
		RE::NiPoint3       g_lastImpact{};
		bool               g_haveImpact{ false };

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			auto fold = [](unsigned char a_c) {
				return static_cast<char>(std::tolower(a_c));
			};
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool hit = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					if (fold(static_cast<unsigned char>(a_hay[i + j])) !=
					    fold(static_cast<unsigned char>(a_needle[j]))) {
						hit = false;
						break;
					}
				}
				if (hit) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().ReflectEnergyEnabled();
		}

		[[nodiscard]] Mode ParseMode(std::string_view a_text, std::string_view a_hint)
		{
			if (ContainsI(a_hint, "chaos") || ContainsI(a_hint, "OnChaos")) {
				return Mode::kChaos;
			}
			if (ContainsI(a_hint, "absorb") || ContainsI(a_hint, "OnAbsorb") ||
			    ContainsI(a_hint, "compress")) {
				return Mode::kAbsorbThenReflect;
			}
			if (ContainsI(a_hint, "redirect") || ContainsI(a_hint, "OnRedirect") ||
			    ContainsI(a_hint, "aim")) {
				return Mode::kRedirect;
			}
			std::string mode{ a_text };
			for (auto& c : mode) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			if (mode == "chaos") {
				return Mode::kChaos;
			}
			if (mode == "absorb" || mode == "absorb-then-reflect" || mode == "absorbthenreflect") {
				return Mode::kAbsorbThenReflect;
			}
			if (mode == "redirect") {
				return Mode::kRedirect;
			}
			return Mode::kReflect;
		}

		[[nodiscard]] VectorMode ParseVector(std::string_view a_text, std::string_view a_hint, Mode a_mode)
		{
			if (ContainsI(a_hint, "OnTarget") || ContainsI(a_hint, "target")) {
				return VectorMode::kTarget;
			}
			if (ContainsI(a_hint, "OnAim") || ContainsI(a_hint, "aim") ||
			    a_mode == Mode::kRedirect) {
				return VectorMode::kAim;
			}
			std::string mode{ a_text };
			for (auto& c : mode) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			if (mode == "target") {
				return VectorMode::kTarget;
			}
			if (mode == "aim" || mode == "redirect") {
				return VectorMode::kAim;
			}
			return VectorMode::kIncoming;
		}

		[[nodiscard]] float LengthOf(const RE::NiPoint3& a_v)
		{
			return std::sqrt(a_v.SqrLength());
		}

		[[nodiscard]] float Rand01()
		{
			return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
		}

		[[nodiscard]] RE::TESObjectREFR* ResolveRefrHandle(std::uint32_t a_raw)
		{
			if (a_raw == 0) {
				return nullptr;
			}
			RE::BSPointerHandle<RE::TESObjectREFR> handle{};
			static_assert(sizeof(handle) == sizeof(RE::BSUntypedPointerHandle<>));
			reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle) =
				RE::BSUntypedPointerHandle<>{ a_raw };
			return RE::BSPointerHandleManagerInterface<RE::TESObjectREFR>::GetSmartPointer(handle).get();
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
			Triggers::RememberHit(a_pos);
		}

		[[nodiscard]] RE::NiPoint3 AimDir(RE::Actor* a_caster, const RE::NiPoint3&)
		{
			if (!a_caster) {
				return RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			auto        dir = RE::NiPoint3{
                std::sin(yaw) * flat,
                std::cos(yaw) * flat,
                -std::sin(pitch)
			};
			if (dir.Unitize() <= 0.0f) {
				return RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] RE::NiPoint3 TargetDir(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += 1.15f; // metres
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			return AimDir(a_caster, a_origin);
		}

		[[nodiscard]] RE::NiPoint3 OutDir(
			Field&              a_field,
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			const RE::NiPoint3& a_inDir)
		{
			RE::NiPoint3 dir;
			switch (a_field.vector) {
			case VectorMode::kAim:
				dir = AimDir(a_caster, a_pos);
				break;
			case VectorMode::kTarget:
				dir = TargetDir(a_caster, a_pos);
				break;
			default:
				dir = a_inDir * (-1.0f);
				break;
			}

			if (DimRift::Count() > 0) {
				RE::NiPoint3 rift;
				if (DimRift::LastImpact(rift)) {
					auto via = rift - a_pos;
					if (via.Unitize() > 0.0f) {
						dir = via;
					}
				}
			}

			if (a_field.mode == Mode::kChaos || Wildmagic::Active()) {
				const float yawJitter = (Rand01() - 0.5f) * 1.10f;
				const float pitchJitter = (Rand01() - 0.5f) * 0.70f;
				const float cy = std::cos(yawJitter);
				const float sy = std::sin(yawJitter);
				const float cp = std::cos(pitchJitter);
				const float sp = std::sin(pitchJitter);
				const auto  x = dir.x * cy - dir.y * sy;
				const auto  y = dir.x * sy + dir.y * cy;
				dir.x = x * cp;
				dir.y = y * cp;
				dir.z = dir.z * cp + sp;
			}

			if (dir.Unitize() <= 0.0f) {
				dir = RE::NiPoint3{ 0.0f, -1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] float InterceptedEnergy(float a_mass, float a_speed, float a_arcane)
		{
			const float kinetic = 0.5f * a_mass * a_speed * a_speed *
				Config::Get().EnergyLeachKineticToPE();
			return kinetic + std::max(0.0f, a_arcane);
		}

		void BankPotential(Field& a_field, RE::Actor* a_caster, const RE::NiPoint3& a_pos, float a_energy)
		{
			const float pe = std::min(a_field.peReturn, a_energy * a_field.convert);
			if (pe <= 0.05f) {
				return;
			}
			a_field.bank += pe;
			Construct::AddPotential(a_field.charge, pe);
			Construct::StoreEnergy(pe);
			if (EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(a_caster, a_pos, 0.0f, pe, &a_field.charge);
			}
		}

		void EmitVisual(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, std::uint32_t a_mat, float a_intensity)
		{
			VisualFx::OverlayBurst(a_from, a_mat, 0.55f * a_intensity);
			ArcPath::Spec spec;
			spec.from = a_from;
			spec.to = a_from + (a_to * (1.7f * a_intensity)); // metres
			spec.material = a_mat;
			spec.intensity = std::clamp(0.40f * a_intensity, 0.20f, 1.20f);
			spec.segments = 6;
			spec.instability = Overheat::Fraction();
			(void)ArcPath::DrawBolt(spec);
			Audio::Play("field_burst", a_from, false);
		}

		void FireFlightShot(
			Field&                    a_field,
			RE::Actor*                a_caster,
			Flight::CaughtRound       a_shot,
			const RE::NiPoint3&       a_dir,
			float                     a_power)
		{
			a_shot.speed = std::max(1.15f, a_shot.speed * a_power); // m/s
			a_shot.arcane = std::max(0.0f, a_shot.arcane * a_power);
			a_shot.potential = std::max(0.0f, a_shot.potential * a_power);
			if (a_field.mode == Mode::kAbsorbThenReflect && a_field.bank > 0.0f) {
				const float amp = 1.0f + std::min(1.50f, a_field.bank / 80.0f);
				a_shot.speed *= amp;
				a_shot.arcane *= amp;
				a_field.bank *= 0.35f;
			}
			if (EnergyLeach::Live()) {
				a_shot.speed *= 1.12f;
				a_shot.arcane *= 1.15f;
			}
			if (Flight::Relaunch(a_shot, a_caster, a_dir)) {
				EmitVisual(a_shot.pos, a_dir, a_shot.material ? a_shot.material : a_field.charge.material, a_power);
			}
		}

		void FireTesShot(
			Field&              a_field,
			RE::Actor*          a_caster,
			RE::TESFormID       a_tesId,
			const RE::NiPoint3& a_pos,
			const RE::NiPoint3& a_dir,
			float               a_speed,
			float               a_power,
			std::uint32_t       a_mat)
		{
			auto* proj = a_tesId ? RE::TESForm::LookupByID<RE::Projectile>(a_tesId) : nullptr;
			float spd = std::max(1.15f, a_speed * a_power); // m/s
			if (a_field.mode == Mode::kAbsorbThenReflect && a_field.bank > 0.0f) {
				spd *= 1.0f + std::min(1.50f, a_field.bank / 80.0f);
				a_field.bank *= 0.35f;
			}
			if (EnergyLeach::Live()) {
				spd *= 1.12f;
			}
			if (proj && !proj->IsDisabled() && !proj->IsDeleted()) {
				proj->velocity = a_dir * spd;
				proj->movementDirection = a_dir;
				(void)Havok::Drive(proj, a_dir * spd);
				a_field.immune.insert(a_tesId);
			}
			EmitVisual(a_pos, a_dir, a_mat, a_power);
			(void)a_caster;
		}

		void ReflectPending(Field& a_field, RE::Actor* a_caster, Pending& a_pend)
		{
			const auto dir = OutDir(a_field, a_caster, a_pend.pos, a_pend.inDir);
			float      power = a_pend.power;
			if (a_field.mode == Mode::kChaos || Wildmagic::Active()) {
				power *= 0.70f + Rand01() * 1.10f;
			}

			const std::uint32_t shots =
				(a_field.mode == Mode::kChaos || Wildmagic::Active()) && Rand01() > 0.55f ?
					(Rand01() > 0.50f ? 3u : 2u) :
					1u;

			if (a_pend.kind == Kind::kFlight) {
				for (std::uint32_t i = 0; i < shots; ++i) {
					auto shot = a_pend.flight;
					auto out = dir;
					if (i > 0) {
						const float j = (Rand01() - 0.5f) * 0.85f;
						out.x += j;
						out.y -= j * 0.40f;
						(void)out.Unitize();
						shot.arcane *= 0.55f;
						shot.speed *= 0.70f;
					}
					FireFlightShot(a_field, a_caster, std::move(shot), out, power);
				}
			} else {
				FireTesShot(
					a_field,
					a_caster,
					a_pend.tesId,
					a_pend.pos,
					dir,
					a_pend.speed,
					power,
					a_pend.material);
				for (std::uint32_t i = 1; i < shots; ++i) {
					auto out = dir;
					const float j = (Rand01() - 0.5f) * 0.85f;
					out.x += j;
					out.y -= j * 0.40f;
					(void)out.Unitize();
					EmitVisual(a_pend.pos, out, a_pend.material, power * 0.55f);
				}
			}

			if (a_pend.twinLost) {
				Audio::Play("rift_collapse", a_pend.pos, false);
			}
		}

		void QueueIntercept(
			Field&              a_field,
			RE::Actor*          a_caster,
			Kind                a_kind,
			Flight::CaughtRound a_flight,
			RE::TESFormID       a_tesId,
			const RE::NiPoint3& a_pos,
			const RE::NiPoint3& a_inDir,
			float               a_speed,
			float               a_mass,
			float               a_arcane,
			std::uint32_t       a_mat,
			bool                a_twinLost)
		{
			if (a_field.pending.size() >= a_field.maxPending) {
				return;
			}

			const float energy = InterceptedEnergy(a_mass, a_speed, a_arcane);
			BankPotential(a_field, a_caster, a_pos, energy);

			Pending pend;
			pend.kind = a_kind;
			pend.flight = std::move(a_flight);
			pend.tesId = a_tesId;
			pend.pos = a_pos;
			pend.inDir = a_inDir;
			if (pend.inDir.Unitize() <= 0.0f) {
				pend.inDir = RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
			pend.speed = a_speed;
			pend.mass = a_mass;
			pend.arcane = a_arcane;
			pend.delay = a_field.reflectDelay;
			if (HostOfChains::Count() > 0) {
				pend.delay = std::min(0.15f, pend.delay + 0.02f);
			}
			pend.power = std::clamp(a_field.convert * (0.85f + energy / 4000.0f), 0.35f, 2.40f);
			pend.material = a_mat ? a_mat : a_field.charge.material;
			pend.twinLost = a_twinLost;

			Remember(a_pos);
			VisualFx::OverlayBurst(a_pos, pend.material, 0.42f);
			Audio::Play("field_open", a_pos, false);

			if (a_field.mode == Mode::kAbsorbThenReflect) {
				pend.delay = std::max(pend.delay, 0.08f);
				VisualFx::OverlayBurst(a_pos, pend.material, 0.22f);
			}

			a_field.pending.push_back(std::move(pend));
		}

		void CaptureFlight(Field& a_field, RE::Actor* a_caster, Flight::CaughtRound&& a_shot)
		{
			const bool twin = Twining::Armed();
			auto       pos = a_shot.pos;
			auto       dir = a_shot.dir;
			const float speed = a_shot.speed;
			const float mass = a_shot.mass;
			const float arcane = a_shot.arcane;
			const auto  mat = a_shot.material;
			QueueIntercept(
				a_field,
				a_caster,
				Kind::kFlight,
				std::move(a_shot),
				0,
				pos,
				dir,
				speed,
				mass,
				arcane,
				mat,
				twin);
		}

		void CaptureTes(Field& a_field, RE::Actor* a_caster, RE::Projectile* a_proj, float a_speed, float a_mass)
		{
			if (!a_proj) {
				return;
			}
			const auto id = a_proj->GetFormID();
			if (!id || a_field.immune.contains(id)) {
				return;
			}
			auto dir = a_proj->velocity;
			if (dir.Unitize() <= 0.0f) {
				dir = a_proj->movementDirection;
				(void)dir.Unitize();
			}
			const auto pos = a_proj->GetPosition();
			// Halt forward motion for the brief reflect delay window.
			a_proj->velocity = {};
			a_proj->movementDirection = {};
			(void)Havok::Drive(a_proj, {});
			QueueIntercept(
				a_field,
				a_caster,
				Kind::kTes,
				{},
				id,
				pos,
				dir,
				a_speed,
				a_mass,
				0.0f,
				a_field.charge.material,
				false);
		}

		void SampleTes(Field& a_field, RE::Actor* a_caster)
		{
			if (!a_caster) {
				return;
			}
			auto* cell = a_caster->parentCell;
			if (!cell) {
				return;
			}
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_field.pos.x, a_field.pos.y, a_field.pos.z),
				a_field.radius,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (!a_ref || a_field.pending.size() >= a_field.maxPending) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto* proj = a_ref->As<RE::Projectile>();
					if (!proj || proj->IsDisabled() || proj->IsDeleted()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (LiveProjectile::Ours(proj)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (auto* shooter = ResolveRefrHandle(proj->shooterHandle)) {
						if (shooter->GetFormID() == a_field.caster) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
					}
					const auto id = proj->GetFormID();
					if (a_field.immune.contains(id)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					for (const auto& pend : a_field.pending) {
						if (pend.tesId == id) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
					}
					float speed = LengthOf(proj->velocity);
					if (speed <= 0.015f) { // m/s
						speed = LengthOf(proj->movementDirection);
					}
					constexpr float mass = 6.0f;
					if (mass > a_field.maxMass) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const float mom = mass * speed;
					if (mom < a_field.momentumMin) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					CaptureTes(a_field, a_caster, proj, speed, mass);
					return RE::BSContainer::ForEachResult::kContinue;
				});
		}

		void TickField(Field& a_field, float a_seconds)
		{
			auto* caster = a_field.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_field.caster) :
				nullptr;

			std::vector<Flight::CaughtRound> plucked;
			// Momentum floor: PluckNear uses a max-limit API, so pass a high
			// ceiling and filter the minimum ourselves.
			(void)Flight::PluckNear(
				a_field.pos,
				a_field.radius,
				a_field.maxMass,
				1300.0f, // kg*m/s
				a_field.caster,
				plucked);
			for (auto& shot : plucked) {
				const float mom = shot.mass * shot.speed;
				if (mom < a_field.momentumMin) {
					// Too soft to reflect — put it back.
					(void)Flight::Relaunch(shot, caster, shot.dir);
					continue;
				}
				CaptureFlight(a_field, caster, std::move(shot));
			}
			SampleTes(a_field, caster);

			for (auto it = a_field.pending.begin(); it != a_field.pending.end();) {
				it->delay -= a_seconds;
				if (it->kind == Kind::kTes && it->tesId) {
					auto* proj = RE::TESForm::LookupByID<RE::Projectile>(it->tesId);
					if (proj && !proj->IsDisabled() && !proj->IsDeleted()) {
						it->pos = proj->GetPosition();
						proj->velocity = {};
						proj->movementDirection = {};
						(void)Havok::Drive(proj, {});
					}
				}
				VisualFx::OverlayBurst(it->pos, it->material, 0.10f);
				if (it->delay > 0.0f) {
					++it;
					continue;
				}
				ReflectPending(a_field, caster, *it);
				it = a_field.pending.erase(it);
			}
		}

		void CloseField(Field& a_field)
		{
			auto* caster = a_field.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_field.caster) :
				nullptr;
			for (auto& pend : a_field.pending) {
				ReflectPending(a_field, caster, pend);
			}
			a_field.pending.clear();
			Audio::Release(a_field.loopSound);
			a_field.loopSound = 0;
			if (a_field.bank > 0.05f || a_field.charge.potential > 0.05f) {
				Construct::Dump(
					caster,
					a_field.pos,
					a_field.charge.arcane,
					a_field.charge.potential + a_field.bank);
			}
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint,
		const RE::NiPoint3*                a_origin,
		const FieldDelivery::Impact*       impact)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		if (!Enabled()) {
			return false;
		}
		if (!impact && !Spells::TriggerBranch()) {
			REX::WARN(
				"[ReflectEnergy] '{}' is a spell trigger: it only fires from a hanging branch, not a root tap.",
				a_spell->GetFullName());
			return false;
		}

		const auto& cfg = Config::Get();
		const auto  emitters = std::max<std::uint32_t>(1, a_projectiles);
		const float fatten = std::sqrt(static_cast<float>(emitters));

		while (g_fields.size() >= cfg.ReflectEnergyMaxLive()) {
			CloseField(g_fields.front());
			g_fields.erase(g_fields.begin());
		}

		auto origin = a_caster->GetPosition();
		origin.z += 0.4f; // metres
		if (a_origin) {
			origin = *a_origin;
			origin.z += 0.17f; // metres
		} else {
			RE::NiPoint3 hit;
			if (Triggers::LastHit(hit)) {
				origin = hit;
				origin.z += 0.17f; // metres
			}
		}

		const float cost = impact ? impact->traits.impactCost : Construct::LastCost();
		float radius = cfg.ReflectEnergyRadius() * fatten * (impact ? impact->traits.tuning.extent : 1.f);
		if (GravityMatrix::Encloses(origin)) {
			radius *= 1.30f;
		}

		Field field;
		field.caster = a_caster->GetFormID();
		field.pos = origin;
		field.radius = std::clamp(radius, 0.5f, 4.0f);
		field.remaining = impact ? 2.f * impact->traits.tuning.secondary : std::max(0.80f, cfg.FormLifeSeconds(a_spell));
		if (field.remaining < 0.80f) {
			field.remaining = 2.0f;
		}
		field.maxMass = cfg.ReflectEnergyMaxMass();
		field.momentumMin = cfg.ReflectEnergyMomentumThreshold();
		field.convert = cfg.ReflectEnergyConversion();
		field.peReturn = cfg.ReflectEnergyPotentialReturn();
		field.reflectDelay = cfg.ReflectEnergyDelay();
		field.mode = ParseMode(cfg.ReflectEnergyMode(), a_hint);
		field.vector = ParseVector(cfg.ReflectEnergyVectorMode(), a_hint, field.mode);
		if (a_spell->HasKeywordString(Targeting::kWildmagicKeyword) ||
		    ContainsI(a_hint, "chaos")) {
			field.mode = Mode::kChaos;
		}
		field.maxPending = cfg.ReflectEnergyMaxPending();
		field.charge = impact ? FieldDelivery::Charge(cost,8.f,impact->material) : Construct::Make(cost, 8.0f * fatten);
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					field.payloads.push_back(payload->GetFormID());
					if (payload->HasKeywordString(Targeting::kWildmagicKeyword)) {
						field.mode = Mode::kChaos;
					}
				}
			}
		}

		const float o2 = cfg.ReflectEnergyOxygenCost() *
			(field.radius / 2.0f);
		if (o2 > 0.0f) {
			Essence::DrainOxygen(a_caster, o2);
		}
		(void)Overheat::Add(
			std::max(1.0f, cost * 0.05f),
			1.0f + cfg.ReflectEnergyInstabilityGain(),
			false);

		g_fields.push_back(std::move(field));
		auto& live = g_fields.back();
		live.loopSound = Audio::Play("field_loop", live.pos, true);
		Audio::Play("field_open", live.pos, false);
		VisualFx::OverlayBurst(live.pos, live.charge.material, 0.48f);
		Remember(live.pos);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[ReflectEnergy] field r={:.2f}m delay={:.3f}s mode={} vec={} ({} emitter(s)).",
				live.radius,
				live.reflectDelay,
				static_cast<int>(live.mode),
				static_cast<int>(live.vector),
				emitters);
		}
		return true;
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
		if (g_fields.empty() || a_seconds <= 0.0f) {
			return;
		}
		for (auto it = g_fields.begin(); it != g_fields.end();) {
			it->remaining -= a_seconds;
			TickField(*it, a_seconds);
			if (it->remaining <= 0.0f) {
				CloseField(*it);
				it = g_fields.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_fields.size();
	}

	void Collapse()
	{
		for (auto& field : g_fields) {
			CloseField(field);
		}
		g_fields.clear();
	}

	void Clear()
	{
		Collapse();
		g_haveImpact = false;
	}
}
