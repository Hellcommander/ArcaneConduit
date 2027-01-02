#include "Telekinesis.h"
#include "TelekinesisDelivery.h"

#include "Config.h"
#include "Construct.h"
#include "SwapPreview.h"
#include "EnergyLeach.h"
#include "Essence.h"
#include "Havok.h"
#include "Kinetics.h"
#include "Motion.h"
#include "NonLethal.h"
#include "SpellCraft.h"
#include "SpellForms.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"
#include "WorldRay.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCamera.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "Util/Ini.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace ARC::Telekinesis
{
	namespace
	{
		using Delivery::Kind;

		struct Grasp
		{
			RE::TESFormID id{ 0 };
			RE::NiPoint3  pin;
			float         mass{ 80.0f };
		};

		// A loose world object the field carries: crates, tools, debris, items
		// -- anything with an NP body that is not an actor. Driven by setting its
		// body velocity toward the hold point each frame (Havok::Drive).
		struct PropGrasp
		{
			RE::TESFormID id{ 0 };
			float         mass{ 2.0f };
		};

		// A released prop still flying: it hurts what it hits with 1/2 m v^2.
		struct Flying
		{
			RE::TESFormID              id{ 0 };
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			std::vector<RE::TESFormID> hit;
			RE::NiPoint3               last;
			float                      mass{ 2.0f };
			float                      left{ 2.5f };
		};

		struct Field
		{
			Kind                       kind{ Kind::kNone };
			bool                       impact{ false };
			RE::NiPoint3               incoming{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			std::vector<Grasp>         held;
			std::vector<PropGrasp>     props;
			RE::NiPoint3               pos;
			float                      energy{ 0.0f };
			float                      remaining{ 0.0f };
			float                      sinceTick{ 0.0f };
			float                      phase{ 0.0f };
			float                      travelled{ 0.0f };
			std::uint32_t              stack{ 1 };
			bool                       stun{ false };
			bool                       energyLeach{ false };
		};

		std::vector<Field>  g_live;
		std::vector<Flying> g_flying;

		// [Telekinesis] world-prop keys, read here so Config stays untouched.
		struct PropSettings
		{
			bool          enabled{ true };
			std::uint32_t maxProps{ 4 };
			float         grabRadius{ 3.0f };   // m around the aim point
			float         gain{ 6.0f };         // 1/s: speed per metre off the hold point
			float         maxSpeed{ 25.0f };    // m/s while held
			float         throwSpeed{ 22.0f };  // m/s on release
			float         hitPerJoule{ 0.04f }; // damage per joule of 1/2 m v^2
			float         minHitSpeed{ 4.0f };  // m/s
			float         hitRadius{ 1.1f };    // m
		};

		[[nodiscard]] const PropSettings& Props()
		{
			static const PropSettings s = [] {
				const auto   ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
				PropSettings p;
				p.enabled = ini.GetBool("Telekinesis", "bProps", p.enabled);
				p.maxProps = static_cast<std::uint32_t>(std::clamp<std::uint64_t>(ini.GetUInt("Telekinesis", "uMaxProps", p.maxProps), 0, 16));
				p.grabRadius = std::clamp(ini.GetFloat("Telekinesis", "fPropGrabRadius", p.grabRadius), 0.5f, 20.0f);
				p.gain = std::clamp(ini.GetFloat("Telekinesis", "fPropGain", p.gain), 0.5f, 30.0f);
				p.maxSpeed = std::clamp(ini.GetFloat("Telekinesis", "fPropMaxSpeed", p.maxSpeed), 1.0f, 100.0f);
				p.throwSpeed = std::clamp(ini.GetFloat("Telekinesis", "fPropThrowSpeed", p.throwSpeed), 1.0f, 120.0f);
				p.hitPerJoule = std::clamp(ini.GetFloat("Telekinesis", "fPropHitPerJoule", p.hitPerJoule), 0.0f, 10.0f);
				p.minHitSpeed = std::clamp(ini.GetFloat("Telekinesis", "fPropMinHitSpeed", p.minHitSpeed), 0.0f, 50.0f);
				p.hitRadius = std::clamp(ini.GetFloat("Telekinesis", "fPropHitRadius", p.hitRadius), 0.2f, 5.0f);
				REX::INFO("[Telekinesis] world props {} (up to {}, grab {:.1f} m around the aim point, throw {:.0f} m/s).",
					p.enabled ? "on" : "off", p.maxProps, p.grabRadius, p.throwSpeed);
				return p;
			}();
			return s;
		}
		float              g_tickTravel{ 0.0f };
		float              g_peakMass{ 0.0f };
		float              g_peakPotential{ 0.0f };

		[[nodiscard]] Kind KindOf(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return Kind::kNone;
			}
			if (a_spell->HasKeywordString(Targeting::kLiftKeyword)) {
				return Kind::kLift;
			}
			if (a_spell->HasKeywordString(Targeting::kCrushKeyword)) {
				return Kind::kCrush;
			}
			if (a_spell->HasKeywordString(Targeting::kThrowKeyword)) {
				return Kind::kThrow;
			}
			if (a_spell->HasKeywordString(Targeting::kSlamKeyword)) {
				return Kind::kSlam;
			}
			if (a_spell->HasKeywordString(Targeting::kGyreKeyword)) {
				return Kind::kGyre;
			}
			if (a_spell->HasKeywordString(Targeting::kPlateKeyword)) {
				return Kind::kPlate;
			}
			if (a_spell->HasKeywordString(Targeting::kScatterKeyword)) {
				return Kind::kScatter;
			}
			if (a_spell->HasKeywordString(Targeting::kRestrainKeyword)) {
				return Kind::kRestrain;
			}
			return Kind::kNone;
		}

		[[nodiscard]] bool IronSights()
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) {
				return false;
			}
			return camera->QCameraEquals(RE::CameraState::kIronSights);
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto dir = target->GetPosition() - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}

			const auto  angle = a_caster->GetAngle();
			const float yaw = -angle.z;
			const float pitch = -angle.x;
			const float cp = std::cos(pitch);
			RE::NiPoint3 dir;
			dir.x = std::sin(yaw) * cp;
			dir.y = std::cos(yaw) * cp;
			dir.z = std::sin(pitch);
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		void ApplyPayloads(RE::Actor* a_caster, const Field& a_field, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_field.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_field.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_field.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void Blast(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			float               a_energy,
			bool                a_outward,
			bool                a_leach, bool a_impact)
		{
			const auto& cfg = Config::Get();
			const float damage = std::min(a_energy * cfg.TkEnergyToDamage(), cfg.TkMaxDamage());
			if (damage < 1.0f) {
				return;
			}
			const float units = std::clamp(140.0f + damage, 80.0f, 700.0f);
			const float radius = a_impact ? FromLegacyUnits(units) : units;
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_pos,
				radius,
				cfg.TkHurtsCaster() ? nullptr : a_caster);

			RE::TESObjectREFR* anchor = caught.empty()
				? static_cast<RE::TESObjectREFR*>(a_caster)
				: caught.front();
			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				const float share =
					1.0f - std::clamp(a_pos.GetDistance(victim->GetPosition()) / radius, 0.0f, 1.0f);
				if (share <= 0.0f) {
					continue;
				}
				Kinetics::ApplyDamage(victim, damage * share);
				if (a_leach) {
					(void)EnergyLeach::OnHit(
						a_caster, victim, victim->GetPosition(), 0.0f, nullptr);
				}
				const float shove = std::clamp(damage * share * cfg.TkEnergyToShove(), 1.0f, 20.0f);
				if (a_impact) {
					auto dir = victim->GetPosition() - a_pos;
					if (dir.Unitize() > 0.f)
						(void)Motion::Push(victim, dir * ((a_outward ? shove : -shove) * cfg.MotionShoveSpeed()));
				} else if (a_outward) {
					(void)Motion::Shove(anchor, victim, shove);
				} else {
					(void)Motion::Yank(victim, a_caster, shove * 40.0f);
				}
				Kinetics::Track(victim, a_caster);
			}
			if (a_impact) return;
			Triggers::ReportImpact();
			Construct::Wound(cfg.ConstructTriggerStress());
		}

		void PullTo(
			RE::Actor*        a_caster,
			RE::Actor*        a_victim,
			const RE::NiPoint3& a_hold,
			std::uint32_t     a_stack, bool a_impact)
		{
			const auto& cfg = Config::Get();
			auto        delta = a_hold - a_victim->GetPosition();
			const float dist = delta.Length();
			if (dist < (a_impact ? FromLegacyUnits(8.f) : 8.f)) {
				return;
			}

			const auto yank = Kinetics::Solve(
				Kinetics::MassOf(a_victim),
				dist,
				cfg.TkStiffness(),
				cfg.ChainMaxSpeed(),
				a_stack);
			if (yank.impulse <= 0.0f) {
				return;
			}

			delta /= dist;
			(void)Motion::Limp(a_victim);
			if (!Motion::Push(a_victim, delta * yank.speed) && !a_impact) {
				(void)Motion::Yank(a_victim, a_caster, yank.impulse);
			}
			if (!a_impact) {
				Triggers::SampleTension(yank.speed);
				Triggers::SampleSpeed(yank.speed);
				Construct::StoreEnergy(yank.energy);
			}
			Kinetics::Track(a_victim, a_caster);
		}

		[[nodiscard]] RE::NiPoint3 Centroid(const Field& a_field)
		{
			RE::NiPoint3 sum{};
			std::uint32_t n = 0;
			for (const auto& grasp : a_field.held) {
				auto* victim = grasp.id ? RE::TESForm::LookupByID<RE::Actor>(grasp.id) : nullptr;
				if (!victim || victim->IsDead()) {
					continue;
				}
				sum += victim->GetPosition();
				++n;
			}
			if (n == 0) {
				return a_field.pos;
			}
			const float inv = 1.0f / static_cast<float>(n);
			return { sum.x * inv, sum.y * inv, sum.z * inv };
		}

		// [Telekinesis] distances are still in legacy units (70 per metre; not
		// in Config::ConvertLegacyUnits yet) while the world is in metres.
		// Props are driven through Havok in metres, so they convert here.
		[[nodiscard]] float Metres(float a_value)
		{
			return a_value > 40.0f ? a_value / 70.0f : a_value;
		}

		[[nodiscard]] RE::NiPoint3 HoldPoint(
			RE::Actor*          a_caster,
			Field&              a_field,
			std::uint32_t       a_index,
			std::uint32_t       a_count,
			const Grasp&        a_grasp)
		{
			const auto& cfg = Config::Get();
			if (a_field.impact) {
				return Delivery::Hold(a_field.kind, a_field.pos, a_field.incoming, a_grasp.pin,
					Metres(cfg.TkLiftHeight()), Metres(cfg.TkOrbitRadius()), a_field.phase, a_index, a_count);
			}
			auto        origin = a_caster->GetPosition();
			origin.z += cfg.TkLiftHeight();
			const auto aim = AimFrom(a_caster, origin);
			const bool sights = IronSights();
			const float reach = cfg.TkHoldDistance() * (sights ? 1.55f : 1.0f);
			const float tau = std::numbers::pi_v<float> * 2.0f;
			const float frac = a_count > 0
				? static_cast<float>(a_index) / static_cast<float>(a_count)
				: 0.0f;

			switch (a_field.kind) {
			case Kind::kRestrain:
				return a_grasp.pin;
			case Kind::kCrush:
				return Centroid(a_field);
			case Kind::kSlam: {
				auto hold = a_grasp.pin;
				hold.z = origin.z - cfg.TkLiftHeight() + 12.0f;
				return hold;
			}
			case Kind::kGyre: {
				const float ang = a_field.phase + (tau * frac);
				RE::NiPoint3 hold = origin;
				hold.x += std::cos(ang) * cfg.TkOrbitRadius();
				hold.y += std::sin(ang) * cfg.TkOrbitRadius();
				return hold;
			}
			case Kind::kPlate: {
				RE::NiPoint3 right{ -aim.y, aim.x, 0.0f };
				if (right.Unitize() <= 0.0f) {
					right = { 1.0f, 0.0f, 0.0f };
				}
				const float spread = (frac - 0.5f) * 140.0f * static_cast<float>(std::max(1u, a_count));
				return origin + (aim * cfg.TkShieldDistance()) + (right * spread);
			}
			default:
				return origin + (aim * reach);
			}
		}

		// HoldPoint() works in the module's own units; for a prop, keep its
		// direction from the lift origin and convert the reach to metres.
		[[nodiscard]] RE::NiPoint3 PropHold(RE::Actor* a_caster, const RE::NiPoint3& a_legacyHold)
		{
			const auto& cfg = Config::Get();
			auto        legacyOrigin = a_caster->GetPosition();
			legacyOrigin.z += cfg.TkLiftHeight();
			auto origin = a_caster->GetPosition();
			origin.z += Metres(cfg.TkLiftHeight());
			const auto offset = a_legacyHold - legacyOrigin;
			const float scale = cfg.TkHoldDistance() > 40.0f ? 1.0f / 70.0f : 1.0f;
			return origin + offset * scale;
		}

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool same = true;
				for (std::size_t j = 0; j < a_needle.size() && same; ++j) {
					same = std::tolower(static_cast<unsigned char>(a_hay[i + j])) ==
					       std::tolower(static_cast<unsigned char>(a_needle[j]));
				}
				if (same) {
					return true;
				}
			}
			return false;
		}

		// Mass by object kind, in kg. Havok's own body mass is not mapped, and
		// the item weight component is not read blind; these are deliberately
		// round numbers that keep a thrown wrench and a thrown crate apart.
		[[nodiscard]] float PropMass(RE::TESForm* a_base)
		{
			if (!a_base) {
				return 2.0f;
			}
			if (a_base->Is<RE::BGSMovableStatic>()) {
				return 25.0f;
			}
			if (a_base->Is<RE::TESObjectWEAP>()) {
				return 6.0f;
			}
			if (a_base->Is<RE::TESObjectARMO>()) {
				return 5.0f;
			}
			if (a_base->Is<RE::TESAmmo>()) {
				return 0.5f;
			}
			return 2.0f;
		}

		// Loose, movable, not ours, not an actor, has a physics body.
		[[nodiscard]] bool IsLooseProp(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref || a_ref->As<RE::Actor>() || a_ref->IsDisabled() || a_ref->IsDeleted()) {
				return false;
			}
			auto* base = a_ref->GetBaseObject().get();
			if (!base) {
				return false;
			}
			if (!base->Is<RE::TESObjectMISC>() && !base->Is<RE::TESObjectWEAP>() && !base->Is<RE::TESAmmo>() &&
				!base->Is<RE::TESObjectARMO>() && !base->Is<RE::BGSMovableStatic>()) {
				return false;
			}
			const char* raw = base->GetFormEditorID();
			const std::string_view edid = raw ? raw : "";
			if (ContainsI(edid, "arc_") && edid.size() >= 4 && ContainsI(edid.substr(0, 4), "arc_")) {
				return false;
			}
			if (ContainsI(edid, "marker")) {
				return false;
			}
			return Havok::HasBody(a_ref);
		}

		// The loose props nearest the point the caster is aiming at, within TK
		// range of the caster. Nearest first, at most a_count.
		[[nodiscard]] std::vector<RE::TESObjectREFR*> FindProps(RE::Actor* a_caster, std::uint32_t a_count, float a_range, const Impact* impact)
		{
			std::vector<RE::TESObjectREFR*> out;
			const auto& props = Props();
			auto*       cell = a_caster ? a_caster->parentCell : nullptr;
			if (!props.enabled || a_count == 0 || !cell) {
				return out;
			}
			const auto& cfg = Config::Get();
			auto        origin = a_caster->GetPosition();
			origin.z += Metres(cfg.TkLiftHeight());
			const float range = impact ? a_range : Metres(a_range);
			RE::NiPoint3 center;
			if (impact) center = impact->point;
			else if (!WorldRay::AimPoint(a_caster, range, center)) {
				center = origin + AimFrom(a_caster, origin) * std::min(range, Metres(cfg.TkHoldDistance()) * 2.0f);
			}
			std::vector<std::pair<float, RE::TESObjectREFR*>> found;
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(center.x, center.y, center.z),
				props.grabRadius,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					auto* ref = a_ref.get();
					if (found.size() < 64 && IsLooseProp(ref) &&
						ref->GetPosition().GetDistance(impact ? center : a_caster->GetPosition()) <= range) {
						found.emplace_back(ref->GetPosition().GetDistance(center), ref);
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			std::ranges::sort(found, {}, &std::pair<float, RE::TESObjectREFR*>::first);
			for (const auto& [dist, ref] : found) {
				if (out.size() >= a_count) {
					break;
				}
				out.push_back(ref);
			}
			return out;
		}

		// One frame of carry: velocity toward the hold point, proportional to
		// how far off it the prop is, capped. Returns the speed driven.
		float DriveProp(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_hold)
		{
			const auto& props = Props();
			auto        delta = a_hold - a_ref->GetPosition();
			const float dist = delta.Length();
			RE::NiPoint3 vel{};
			if (dist > 0.02f) {
				const float speed = std::min(dist * props.gain, props.maxSpeed);
				vel = delta * (speed / dist);
			}
			// A zero velocity would leave the prop falling; hold it still instead.
			if (vel.Length() <= 0.0f) {
				vel = { 0.0f, 0.0f, 0.001f };
			}
			(void)Havok::Drive(a_ref, vel);
			return vel.Length();
		}

		void LaunchProp(RE::Actor* a_caster, const Field& a_field, const PropGrasp& a_prop, const RE::NiPoint3& a_vel)
		{
			auto* ref = a_prop.id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(a_prop.id) : nullptr;
			if (!ref || !Havok::Drive(ref, a_vel)) {
				return;
			}
			Flying fly;
			fly.id = a_prop.id;
			fly.caster = a_caster ? a_caster->GetFormID() : 0;
			fly.spell = a_field.spell;
			fly.payloads = a_field.payloads;
			fly.last = ref->GetPosition();
			fly.mass = a_prop.mass;
			g_flying.push_back(std::move(fly));
			if (!a_field.impact) Triggers::SampleSpeed(a_vel.Length());
		}

		// Thrown props: contact with a hostile inside the hit radius while fast
		// enough deals 1/2 m v^2, once per body, and carries the field's spell.
		void UpdateFlying(float a_seconds)
		{
			if (g_flying.empty() || a_seconds <= 0.0f) {
				return;
			}
			const auto& props = Props();
			const auto& cfg = Config::Get();
			for (auto it = g_flying.begin(); it != g_flying.end();) {
				auto& fly = *it;
				fly.left -= a_seconds;
				auto* ref = fly.id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(fly.id) : nullptr;
				auto* caster = fly.caster ? RE::TESForm::LookupByID<RE::Actor>(fly.caster) : nullptr;
				if (!ref || !caster || fly.left <= 0.0f) {
					it = g_flying.erase(it);
					continue;
				}
				const auto  pos = ref->GetPosition();
				const float speed = pos.GetDistance(fly.last) / a_seconds;
				fly.last = pos;
				if (speed < props.minHitSpeed) {
					++it;
					continue;
				}
				const float joules = 0.5f * fly.mass * speed * speed;
				for (auto* victim : Targeting::ActorsNearPoint(caster, pos, props.hitRadius, cfg.TkHurtsCaster() ? nullptr : caster)) {
					if (!victim || victim->IsDead() || std::ranges::find(fly.hit, victim->GetFormID()) != fly.hit.end()) {
						continue;
					}
					fly.hit.push_back(victim->GetFormID());
					const float damage = std::min(joules * props.hitPerJoule, cfg.TkMaxDamage());
					Kinetics::ApplyDamage(victim, damage);
					if (auto* spell = fly.spell ? RE::TESForm::LookupByID<RE::SpellItem>(fly.spell) : nullptr) {
						(void)VmBridge::CastSpell(caster, spell, victim);
					}
					for (const auto id : fly.payloads) {
						if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
							(void)VmBridge::CastSpell(caster, payload, victim);
						}
					}
					Kinetics::Track(victim, caster);
					if (fly.spell) {
						Triggers::ReportImpact();
						Construct::StoreEnergy(joules * 0.01f);
					}
					static std::uint32_t logged = 0;
					if (logged++ < 6) {
						REX::INFO("[Telekinesis] thrown {:08X} ({:.1f} kg at {:.1f} m/s, {:.0f} J) hit {:08X} for {:.1f}.",
							fly.id, fly.mass, speed, joules, victim->GetFormID(), damage);
					}
				}
				++it;
			}
		}

		void Release(RE::Actor* a_caster, Field& a_field)
		{
			const auto& cfg = Config::Get();
			const auto aim = a_field.impact ? a_field.incoming : AimFrom(a_caster, a_caster->GetPosition());

			for (const auto& grasp : a_field.held) {
				auto* victim = grasp.id ? RE::TESForm::LookupByID<RE::Actor>(grasp.id) : nullptr;
				if (!victim || victim->IsDead()) {
					continue;
				}
				(void)Motion::Limp(victim);
				switch (a_field.kind) {
				case Kind::kThrow: {
					const float speed = cfg.TkThrowForce() * cfg.MotionShoveSpeed() *
					                    (1.0f + a_field.energy * 0.002f);
					if (!Motion::Push(victim, aim * speed) && !a_field.impact) {
						(void)Motion::Shove(a_caster, victim, cfg.TkThrowForce());
					}
					break;
				}
				case Kind::kSlam: {
					RE::NiPoint3 down{ 0.0f, 0.0f, -cfg.TkSlamForce() * cfg.MotionShoveSpeed() };
					if (!Motion::Push(victim, down) && !a_field.impact) {
						(void)Motion::Shove(a_caster, victim, cfg.TkSlamForce());
					}
					break;
				}
				case Kind::kScatter:
				case Kind::kGyre:
					if (a_field.impact) {
						auto out = victim->GetPosition() - a_field.pos;
						if (out.Unitize() <= 0.f) out = aim;
						(void)Motion::Push(victim, out * (cfg.TkScatterForce() * cfg.MotionShoveSpeed()));
					} else {
						(void)Motion::Shove(a_caster, victim, cfg.TkScatterForce());
					}
					break;
				default:
					break;
				}
				Kinetics::Track(victim, a_caster);
			}

			// Props go where the field sends them: thrown along aim, slammed down,
			// scattered outward; any other kind lets them drop.
			const auto& props = Props();
			for (const auto& prop : a_field.props) {
				auto* ref = prop.id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(prop.id) : nullptr;
				if (!ref) {
					continue;
				}
				switch (a_field.kind) {
				case Kind::kThrow:
					LaunchProp(a_caster, a_field, prop, aim * (props.throwSpeed * (1.0f + a_field.energy * 0.001f)));
					break;
				case Kind::kSlam:
					LaunchProp(a_caster, a_field, prop, { 0.0f, 0.0f, -props.throwSpeed });
					break;
				case Kind::kScatter:
				case Kind::kGyre: {
					auto out = ref->GetPosition() - a_field.pos;
					if (out.Unitize() <= 0.0f) {
						out = aim;
					}
					LaunchProp(a_caster, a_field, prop, out * props.throwSpeed);
					break;
				}
				default:
					break;
				}
			}
			a_field.props.clear();

			const bool implode = a_field.kind == Kind::kCrush;
			Blast(a_caster, a_field.pos, a_field.energy, !implode, a_field.energyLeach, a_field.impact);
		}

		[[nodiscard]] std::uint32_t GrabCount(Kind a_kind, std::uint32_t a_stack)
		{
			const auto& cfg = Config::Get();
			switch (a_kind) {
			case Kind::kLift:
			case Kind::kThrow:
			case Kind::kSlam:
			case Kind::kRestrain:
				return 1u + (a_stack - 1u);
			default:
				return cfg.TkMaxHeld() + (a_stack - 1u) * 2u;
			}
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads, const Impact* impact)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		if (!cfg.TkEnabled()) {
			return false;
		}

		const auto tuning = impact && impact->tuning ? *impact->tuning : SpellForms::TuningFor(a_spell, 'Q');
		if (tuning.projectileImpact != (impact != nullptr)) return false;
		const auto kind = impact ? Delivery::Resolve(tuning.variant) : KindOf(a_spell);
		if (kind == Kind::kNone) {
			return false;
		}

		const float range = (impact ? Metres(cfg.TkRange()) : cfg.TkRange()) * tuning.extent;
		const float duration = cfg.TkDuration() * tuning.secondary;
		auto hostiles = impact ? Targeting::HostilesNearPoint(a_caster, impact->point, range)
		                       : Targeting::HostilesInRange(a_caster, range);
		// Prefer a direct hit only if it passed the same hostile/living checks.
		if (impact && impact->victim) {
			auto hit = std::ranges::find(hostiles, impact->victim);
			if (hit != hostiles.end()) std::rotate(hostiles.begin(), hit, hit + 1);
		}
		const auto grab = GrabCount(kind, std::max(1u, a_projectiles));
		const auto want = std::min<std::uint32_t>(grab, static_cast<std::uint32_t>(hostiles.size()));
		// Hands not full of bodies pick up the world instead: crates, tools,
		// debris near where the caster aims. Restrain and Crush act on bodies
		// only (a pinned crate is not a spell).
		std::vector<RE::TESObjectREFR*> loose;
		if (want < grab && kind != Kind::kRestrain && kind != Kind::kCrush) {
			loose = FindProps(a_caster, std::min(grab - want, Props().maxProps), range, impact);
		}
		if (want == 0 && loose.empty()) {
			return false;
		}

		if (!cfg.TkMaxLive()) return false;
		if (g_live.size() >= cfg.TkMaxLive()) {
			auto& oldest = g_live.front();
			auto* caster = oldest.caster ? RE::TESForm::LookupByID<RE::Actor>(oldest.caster) : nullptr;
			if (caster) {
				Release(caster, oldest);
			} else if (!oldest.impact) {
				Construct::Dump(Essence::PlayerActor(), oldest.pos, 0.0f, oldest.energy);
			}
			g_live.erase(g_live.begin());
		}

		Field field;
		field.kind = kind;
		field.caster = a_caster->GetFormID();
		field.spell = impact ? 0 : a_spell->GetFormID();  // Never recast a carrier on ticks or prop hits.
		field.stack = std::max<std::uint32_t>(1, a_projectiles);
		field.remaining = duration;
		field.energy = 180.0f * static_cast<float>(field.stack);
		if (impact) {
			field.impact = true;
			field.pos = impact->point;
			field.incoming = Delivery::Direction(impact->velocity, field.pos - a_caster->GetPosition());
		} else {
			field.pos = a_caster->GetPosition();
			field.pos.z += cfg.TkLiftHeight();
		}

		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					field.payloads.push_back(payload->GetFormID());
				}
			}
		}

		field.stun = NonLethal::SpellStuns(a_spell) || NonLethal::RestrainStuns();
		field.energyLeach = !impact && EnergyLeach::Active();
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (EnergyLeach::SpellHasEnergyLeach(payload)) {
					field.energyLeach = true;
					break;
				}
			}
		}
		if (!field.stun && a_payloads) {
			for (auto* payload : *a_payloads) {
				if (NonLethal::SpellStuns(payload)) {
					field.stun = true;
					break;
				}
			}
		}

		for (std::uint32_t i = 0; i < want; ++i) {
			Grasp grasp;
			grasp.id = hostiles[i]->GetFormID();
			grasp.pin = hostiles[i]->GetPosition();
			grasp.mass = Kinetics::MassOf(hostiles[i]);
			field.held.push_back(grasp);
		}

		for (auto* ref : loose) {
			PropGrasp prop;
			prop.id = ref->GetFormID();
			prop.mass = PropMass(ref->GetBaseObject().get());
			field.props.push_back(prop);
		}
		if (!loose.empty()) {
			REX::INFO("[Telekinesis] '{}' picked up {} world prop(s){}.", a_spell->GetFullName(), loose.size(),
				want ? std::format(" and {} body(ies)", want) : std::string{});
		}

		if (const auto hazard = SpellForms::ProfileHazard(a_spell); hazard && !impact) {
			auto* anchor = Targeting::CombatTarget(a_caster);
			(void)VmBridge::PlaceHazard(
				hazard,
				anchor ? static_cast<RE::TESObjectREFR*>(anchor) : a_caster);
		}

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Telekinesis] '{}' kind {} x{} holding {} for {:.1f}s.",
				a_spell->GetFullName(),
				static_cast<int>(kind),
				field.stack,
				field.held.size() + field.props.size(),
				field.remaining);
		}

		g_live.push_back(std::move(field));
		if (!impact) Construct::Spawn(a_caster, duration);
		return true;
	}

	void Update(float a_seconds)
	{
		g_tickTravel = 0.0f;
		g_peakMass = 0.0f;
		g_peakPotential = 0.0f;
		UpdateFlying(a_seconds);
		if (g_live.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();

		for (auto it = g_live.begin(); it != g_live.end();) {
			auto& field = *it;
			auto* caster = field.caster ? RE::TESForm::LookupByID<RE::Actor>(field.caster) : nullptr;
			if (!caster) {
				it = g_live.erase(it);
				continue;
			}

			const float tax = cfg.TkEssencePerSecond() * a_seconds *
			                  static_cast<float>(field.stack);
			if (tax > 0.0f && !Essence::Spend(caster, tax)) {
				Release(caster, field);
				it = g_live.erase(it);
				continue;
			}

			field.remaining -= a_seconds;
			if (field.remaining <= 0.0f) {
				Release(caster, field);
				it = g_live.erase(it);
				continue;
			}

			field.phase += cfg.TkOrbitRate() * a_seconds;
			field.sinceTick += a_seconds;
			const bool pay = field.sinceTick >= cfg.TkTickInterval();
			if (pay) {
				field.sinceTick = 0.0f;
			}

			const auto before = field.pos;
			if (!field.impact) {
				field.pos = caster->GetPosition();
				field.pos.z += cfg.TkLiftHeight();
			}
			const float baseZ = field.impact ? field.pos.z : caster->GetPosition().z;
			field.travelled += before.GetDistance(field.pos);
			g_tickTravel += before.GetDistance(field.pos);

			float mass = 0.0f;
			std::uint32_t alive = 0;
			const auto count = static_cast<std::uint32_t>(field.held.size());
			const auto total = count + static_cast<std::uint32_t>(field.props.size());

			for (std::uint32_t i = 0; i < count; ++i) {
				auto& grasp = field.held[i];
				auto* victim = grasp.id ? RE::TESForm::LookupByID<RE::Actor>(grasp.id) : nullptr;
				if (!victim || victim->IsDead()) {
					grasp.id = 0;
					continue;
				}

				++alive;
				mass += grasp.mass;
				const auto hold = HoldPoint(caster, field, i, field.impact ? total : count, grasp);
				PullTo(caster, victim, hold, field.stack, field.impact);

				const float height = std::max(0.0f, victim->GetPosition().z - baseZ);
				field.energy += grasp.mass * cfg.TkMassToPotential() * a_seconds;
				field.energy += height * cfg.TkMassToPotential() * 0.15f * a_seconds;

				if (field.kind == Kind::kCrush || field.kind == Kind::kRestrain) {
					const float drain = (field.kind == Kind::kRestrain)
						? cfg.TkRestrainDrain()
						: cfg.TkCrushPerSecond();
					const float amount = drain * a_seconds * static_cast<float>(field.stack);
					if (field.stun) {
						NonLethal::Stun(victim, amount);
					} else {
						Kinetics::ApplyDamage(victim, amount);
					}
					if (!field.impact) Construct::Wound(cfg.ConstructTriggerStress() * a_seconds * 0.25f);
				}

				if (pay) {
					ApplyPayloads(caster, field, victim);
				}
			}

			// Props ride the same hold points as bodies, after them.
			for (std::uint32_t k = 0; k < field.props.size(); ++k) {
				auto& prop = field.props[k];
				auto* ref = prop.id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(prop.id) : nullptr;
				if (!ref || ref->IsDisabled() || ref->IsDeleted() || !Havok::HasBody(ref)) {
					prop.id = 0;
					continue;
				}
				++alive;
				mass += prop.mass;
				Grasp pinned;
				pinned.pin = ref->GetPosition();
				auto hold = HoldPoint(caster, field, count + k, total, pinned);
				if (!field.impact) {
					if (field.kind == Kind::kSlam) {
						hold = pinned.pin;
						hold.z = baseZ + 0.2f;
					} else {
						hold = PropHold(caster, hold);
					}
				}
				const float speed = DriveProp(ref, hold);
				if (!field.impact) Triggers::SampleSpeed(speed);
				const float height = std::max(0.0f, ref->GetPosition().z - baseZ);
				field.energy += prop.mass * cfg.TkMassToPotential() * a_seconds;
				field.energy += height * cfg.TkMassToPotential() * 0.15f * a_seconds;
				if (!field.impact) Construct::StoreEnergy(0.5f * prop.mass * speed * speed * 0.01f * a_seconds);
			}
			std::erase_if(field.props, [](const PropGrasp& p) { return p.id == 0; });

			if (alive == 0) {
				Release(caster, field);
				it = g_live.erase(it);
				continue;
			}

			if (mass > g_peakMass) {
				g_peakMass = mass;
			}
			if (field.energy > g_peakPotential) {
				g_peakPotential = field.energy;
			}
			if (!field.impact) Triggers::SampleMass(mass);
			if (!field.impact) Triggers::SamplePotential(field.energy);

			++it;
		}
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	float ConsumeTravel()
	{
		const float travelled = g_tickTravel;
		g_tickTravel = 0.0f;
		return travelled;
	}

	float PeakMass()
	{
		return g_peakMass;
	}

	float PeakPotential()
	{
		return g_peakPotential;
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& field : g_live) {
			total += field.energy;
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
		for (auto& field : g_live) {
			const float fuel = std::max(0.0f, field.energy) * frac;
			field.energy -= fuel;
			taken += fuel;
		}
		return taken;
	}

	void Collapse()
	{
		for (auto& field : g_live) {
			auto* caster = field.caster ? RE::TESForm::LookupByID<RE::Actor>(field.caster) : nullptr;
			if (caster) {
				Release(caster, field);
			}
		}
		Clear();
	}

	void Clear()
	{
		g_live.clear();
		g_flying.clear();
		g_tickTravel = 0.0f;
		g_peakMass = 0.0f;
		g_peakPotential = 0.0f;
	}
}

namespace ARC::Preview
{
	std::string Field(std::size_t a_index)
	{
		if (a_index >= Telekinesis::g_live.size()) return {};
		const auto& f = Telekinesis::g_live[a_index];
		return std::format("TK {:.1f} PE, {} held, {:.1f}s", f.energy, f.held.size() + f.props.size(), f.remaining);
	}
}
