#include "Bloom.h"
#include "SpellForms.h"
#include "SpellCraft.h"
#include "Muzzle.h"

#include "Config.h"
#include "Construct.h"
#include "SwapPreview.h"
#include "LobbingGrenade.h"
#include "DimRift.h"
#include "Kinetics.h"
#include "PlaceAim.h"
#include "Motion.h"
#include "Orbit.h"
#include "PlanetContext.h"
#include "Targeting.h"
#include "Triggers.h"
#include "Twining.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace ARC::Bloom
{
	namespace
	{
		// A bolt in flight.
		//
		// Held by FormID like everything else that outlives a frame, so a cell
		// change or a save load turns into a failed lookup rather than a
		// dangling read.
		struct Bolt
		{
			RE::TESFormID caster{ 0 };
			RE::TESFormID spell{ 0 };
			RE::NiPoint3  pos;
			// Fixed at launch. The bolt does not home, so it can miss.
			RE::NiPoint3 dir;
			float        energy0{ 0.0f };
			float        radius0{ 0.0f };
			float        elapsed{ 0.0f };
			float        travelled{ 0.0f };
			float        speed{ 0.0f };
			float        spawnZ{ 0.0f };
			Construct::Charge    charge{};
			LobbingGrenade::Fuse grenade{};
			RE::TESFormID     twineId{ 0 };
			RE::NiPoint3      center;
			// Mutation payloads, by FormID for the same reason the caster and
			// spell are: the detonation is frames away from the cast.
			std::vector<RE::TESFormID> payloads;
		};

		std::vector<Bolt> g_bolts;
		float             g_tickTravel{ 0.0f };

		// Radiating heat away: a fixed fraction of what is left is lost per unit
		// time, which is an exponential.
		[[nodiscard]] float EnergyAt(const Bolt& a_bolt, float a_elapsed)
		{
			return a_bolt.energy0 * std::exp(-a_elapsed / Config::Get().BloomDecayTime());
		}

		// Expanding at a constant rate as it entrains air. Growth is capped so
		// a bolt that somehow lives a long time cannot end up enveloping the
		// district.
		[[nodiscard]] float RadiusAt(const Bolt& a_bolt, float a_elapsed)
		{
			const auto& cfg = Config::Get();
			return std::min(
				a_bolt.radius0 + (cfg.BloomExpandRate() * a_elapsed),
				cfg.BloomMaxRadius());
		}

		[[nodiscard]] float Energy(const Bolt& a_bolt) { return EnergyAt(a_bolt, a_bolt.elapsed); }
		[[nodiscard]] float Radius(const Bolt& a_bolt) { return RadiusAt(a_bolt, a_bolt.elapsed); }

		void DropTwine(Bolt& a_bolt)
		{
			if (a_bolt.twineId) {
				Twining::OnLost(a_bolt.twineId);
				a_bolt.twineId = 0;
			}
		}

		// Remaining fuel that was never spent as a bloom blast. Collapse, a
		// miss, a fizzle, and a range cut all dump it through the conservation
		// formula rather than deleting it.
		void ConvertLeftover(Bolt& a_bolt, RE::Actor* a_caster, bool a_fuelSpent)
		{
			DropTwine(a_bolt);
			if (!a_fuelSpent) {
				Construct::AddPotential(a_bolt.charge, Energy(a_bolt));
			}
			Construct::Burst(a_caster, a_bolt.pos, a_bolt.charge);
		}

		struct Closest
		{
			float distance{ 0.0f };
			// Position along the segment, 0 at the start and 1 at the end.
			float along{ 0.0f };
		};

		// Closest approach between a_point and the segment a_from-a_to.
		//
		// The bolt moves in steps, and at its speed a step can be longer than
		// its own diameter -- so testing only where it ended up would let it
		// tunnel straight through somebody. Sweeping the segment makes contact
		// detection independent of the frame rate, and `along` is what lets the
		// blast happen where the bolt met the body instead of at the end of the
		// step it happened to die on.
		[[nodiscard]] Closest ClosestOnSegment(
			const RE::NiPoint3& a_point,
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_to)
		{
			const auto  span = a_to - a_from;
			const float lenSq = span.SqrLength();
			if (lenSq <= 0.0001f) {
				return { a_point.GetDistance(a_from), 0.0f };
			}
			const float t = std::clamp((a_point - a_from).Dot(span) / lenSq, 0.0f, 1.0f);
			return { a_point.GetDistance(a_from + (span * t)), t };
		}

		// The detonation visual, sized to the blast. Resolved on first use
		// because these records live in ArcaneConduit.esm.
		[[nodiscard]] RE::TESFormID ExplosionFor(float a_radius)
		{
			static bool          tried = false;
			static RE::TESFormID small = 0;
			static RE::TESFormID medium = 0;
			static RE::TESFormID large = 0;

			if (!tried) {
				tried = true;
				const auto& cfg = Config::Get();
				const auto  resolve = [](const std::string& a_edid) -> RE::TESFormID {
                    if (a_edid.empty()) {
                        return 0;
                    }
                    if (auto* form = SFCF::Forms::ByEditorID(a_edid)) {
                        return form->GetFormID();
                    }
                    REX::WARN("[Bloom] explosion '{}' not found; detonation will be silent.", a_edid);
                    return 0;
				};
				small = resolve(cfg.BloomExplosionSmall());
				medium = resolve(cfg.BloomExplosionMedium());
				large = resolve(cfg.BloomExplosionLarge());
			}

			const auto& cfg = Config::Get();
			if (a_radius >= cfg.BloomLargeRadius() && large) {
				return large;
			}
			if (a_radius >= cfg.BloomMediumRadius() && medium) {
				return medium;
			}
			return small ? small : (medium ? medium : large);
		}

		// Everything the bolt does on arrival.
		//
		// The energy remaining is the entire damage budget, spread over the
		// blast by a linear falloff to zero at the edge. So a wide late bloom
		// and a tight early one can carry the same total and feel completely
		// different: the late one spreads a small budget thinly over a large
		// volume, which is exactly the trade the spell is about.
		void Detonate(Bolt& a_bolt, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const float radius = Radius(a_bolt);
			const float energy = Energy(a_bolt);

			auto* spell = a_bolt.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_bolt.spell) : nullptr;

			// The caster is excluded from the search rather than filtered
			// afterwards when bHurtsCaster is off, so they cannot even be
			// chosen as the anchor the explosion is placed on.
			const auto caught = Targeting::ActorsNearPoint(
				a_caster,
				a_bolt.pos,
				radius,
				cfg.BloomHurtsCaster() ? nullptr : a_caster);

			if (caught.empty()) {
				if (a_bolt.twineId) {
					Twining::OnHit(a_bolt.twineId, a_bolt.pos);
				}
				if (a_caster) {
					(void)VmBridge::PlaceExplosion(ExplosionFor(radius), a_caster);
				}
				ConvertLeftover(a_bolt, a_caster, true);
				return;
			}

			// PlaceAtMe hangs the explosion on a reference, and a detonation in
			// mid-air has none -- which is also why a fizzle is silent. The
			// nearest body caught is the closest thing to the blast centre,
			// since contact with it is what set the blast off.
			auto* anchor = caught.front();
			(void)VmBridge::PlaceExplosion(ExplosionFor(radius), anchor);

			std::size_t hurt = 0;
			if (a_bolt.twineId) {
				Twining::OnHit(a_bolt.twineId, a_bolt.pos);
			}
			for (auto* victim : caught) {
				const float distance = a_bolt.pos.GetDistance(victim->GetPosition());
				const float share = 1.0f - std::clamp(distance / radius, 0.0f, 1.0f);
				if (share <= 0.0f) {
					continue;
				}

				float damage = std::min(
					energy * cfg.BloomEnergyToDamage() * share,
					cfg.BloomMaxDamage());
				if (a_bolt.twineId) {
					damage *= Twining::Resonance(a_bolt.twineId);
				}

				Kinetics::ApplyDamage(victim, damage);
				++hurt;

				// The SPEL rides along for its own payload -- the burn, the
				// status, the hit art -- on hostiles only, since the plugin
				// already owns the damage and a friendly caught in the edge of
				// the blast should not be set on fire by their own spell.
				if (spell && a_caster && victim->IsHostileToActor(a_caster)) {
					(void)VmBridge::CastSpell(a_caster, spell, victim);

					// A mutation's element burns whoever the blast caught, on
					// the same hostiles-only rule and for the same reason: the
					// plugin already owns the damage, and a bystander clipped
					// by the edge should not also be set alight by it.
					for (const auto id : a_bolt.payloads) {
						if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
							(void)VmBridge::CastSpell(a_caster, payload, victim);
						}
					}
				}

				// Blast overpressure throws bodies, and Kinetics prices what
				// they hit on the way down. None of that is scripted here: it
				// is the same measurement the chain's victims go through.
				//
				// PushActorAway throws the target away from the reference it is
				// called on, so bodies are pushed away from the anchor. The
				// anchor itself is pushed away from itself, which is the
				// engine's own idiom for ragdolling in place -- it has nothing
				// to be thrown away from, being at the centre.
				const float shove = std::clamp(
					energy * cfg.BloomEnergyToShove() * share,
					1.0f,
					20.0f);
				(void)Motion::Shove(anchor, victim, shove);
				Kinetics::Track(victim, a_caster);
			}

			if (hurt > 0) {
				Triggers::ReportImpact();
			}

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Bloom] detonated after {:.2f}s / {:.0f}u: R {:.0f}u, E {:.0f} "
					"({:.0f}% left) -> {} of {} caught.",
					a_bolt.elapsed,
					a_bolt.travelled,
					radius,
					energy,
					a_bolt.energy0 > 0.0f ? (energy / a_bolt.energy0) * 100.0f : 0.0f,
					hurt,
					caught.size());
			}

			ConvertLeftover(a_bolt, a_caster, true);
		}

		// Launch heading. The combat target if there is one, so the spell aims
		// where every other spell in the mod aims; the caster's facing
		// otherwise, which at least sends it somewhere sensible.
		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			// Elin bloom with a confirmed aim marker (PlaceAim): fly at the marker.
			if (RE::NiPoint3 marked; PlaceAim::TakePoint(marked)) {
				auto dir = marked - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				// Aim at the body, not the feet, or a bolt fired level will
				// dive into the floor on the way there.
				aim.z += Config::Get().BloomLaunchHeight();
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}

			// Bethesda heading: angle.z is the yaw with 0 along +Y, angle.x the
			// pitch, positive looking down.
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}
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
		if (!cfg.BloomEnabled()) {
			return false;
		}

		const bool          twine = Twining::Active();
		const std::uint32_t need = twine ? 2u : 1u;
		if (g_bolts.size() + need > cfg.BloomMaxInFlight()) {
			// Refusing is better than dropping the oldest: the player paid for
			// this cast, and silently voiding a bolt already in the air would
			// look like the spell randomly failing.
			if (cfg.Verbose()) {
				REX::DEBUG("[Bloom] {} bolt(s) already in flight; cast refused.", g_bolts.size());
			}
			return false;
		}

		const float charges = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
		const auto  origin = a_caster->GetPosition();
		auto        spawn = origin;
		spawn.z += cfg.BloomLaunchHeight();
		spawn = Muzzle::From(a_caster, spawn);
		const auto heading = AimFrom(a_caster, spawn);
		const auto tuning = SpellForms::TuningFor(a_spell, 'L');
		const float radius0 = PlanetContext::Radius(cfg.BloomRadius() * tuning.extent * std::cbrt(charges));

		auto make = [&](float a_share) {
			Bolt bolt;
			bolt.caster = a_caster->GetFormID();
			bolt.spell = a_spell->GetFormID();
			bolt.pos = spawn;
			bolt.center = spawn;
			bolt.spawnZ = spawn.z;
			bolt.dir = heading;
			bolt.energy0 = cfg.BloomEnergy() * (twine ? a_share : charges);
			bolt.radius0 = radius0;
			bolt.speed = std::max(1.0f, cfg.BloomSpeed() * tuning.secondary);
			bolt.charge = Construct::Make(Construct::LastCost() * a_share, 1.0f);
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						bolt.payloads.push_back(payload->GetFormID());
					}
				}
			}
			return bolt;
		};

		auto armGrenade = [](Bolt& a_bolt) {
			if (a_bolt.charge.grenade || LobbingGrenade::Active()) {
				(void)LobbingGrenade::Launch(a_bolt.dir, a_bolt.speed, a_bolt.grenade, false);
			}
		};

		if (twine) {
			const float shareA = Twining::ShareA();
			auto        boltA = make(shareA);
			auto        boltB = make(1.0f - shareA);
			boltA.twineId = Twining::AllocId();
			boltB.twineId = Twining::AllocId();
			const float pe = std::max(boltA.charge.potential, boltB.charge.potential);
			boltA.charge.potential = pe * shareA;
			boltB.charge.potential = pe * (1.0f - shareA);
			Twining::Bind(
				boltA.twineId,
				boltB.twineId,
				spawn,
				heading,
				std::sqrt(charges));
			armGrenade(boltA);
			armGrenade(boltB);
			g_bolts.push_back(std::move(boltA));
			g_bolts.push_back(std::move(boltB));
		} else {
			auto bolt = make(1.0f);
			Orbit::Seed seed;
			seed.caster = a_caster;
			seed.spell = a_spell;
			seed.payloads = a_payloads;
			seed.pos = bolt.pos;
			seed.dir = bolt.dir;
			{
				const float speed = std::max(1.0f, cfg.BloomSpeed());
				seed.mass = std::clamp(
					(2.0f * bolt.energy0) / (speed * speed),
					4.0f,
					cfg.OrbitMaxMass());
				seed.speed = speed;
				seed.hitRadius = bolt.radius0;
				seed.remaining = cfg.BloomMaxRange() / speed;
			}
			if (!Orbit::Capture(seed)) {
				armGrenade(bolt);
				g_bolts.push_back(std::move(bolt));
			}
		}

		if (cfg.Verbose()) {
			const float energy0 = g_bolts.empty() ? cfg.BloomEnergy() * charges : g_bolts.back().energy0;
			REX::DEBUG(
				"[Bloom] launched x{:.0f} charge(s){}: E {:.0f}, R {:.0f}u, {:.0f}u/s.",
				charges,
				twine ? " twined" : "",
				energy0,
				radius0,
				cfg.BloomSpeed());
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_bolts.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		float       tickMax = 0.0f;

		for (auto it = g_bolts.begin(); it != g_bolts.end();) {
			auto& bolt = *it;

			auto* caster = RE::TESForm::LookupByID<RE::Actor>(bolt.caster);
			if (!caster) {
				ConvertLeftover(bolt, nullptr, false);
				it = g_bolts.erase(it);
				continue;
			}

			float speed = bolt.speed > 0.0f ? bolt.speed : cfg.BloomSpeed();
			const bool twined = bolt.twineId != 0;
			const bool twineLeader = twined && Twining::IsLeader(bolt.twineId);
			if (twined && twineLeader) {
				bolt.pos = bolt.center;
			}
			if ((!twined || twineLeader) && LobbingGrenade::OwnsGravity(bolt.grenade)) {
				if (LobbingGrenade::Tick(
						caster,
						bolt.pos,
						bolt.dir,
						speed,
						a_seconds,
						bolt.grenade)) {
					bolt.speed = speed;
					Detonate(bolt, caster);
					it = g_bolts.erase(it);
					continue;
				}
				bolt.speed = speed;
			}
			if (!twined || twineLeader) {
				(void)DimRift::Warp(bolt.pos, bolt.dir, speed, 16.0f, a_seconds);
			}
			const float step = speed * a_seconds;
			const float lifeLeft = (cfg.BloomMaxRange() - bolt.travelled) / std::max(speed, 1.0f);
			Construct::TickLife(bolt.charge, a_seconds, std::max(lifeLeft, 0.0f));
			tickMax = std::max(tickMax, step);
			const auto from = bolt.pos;
			auto       to = from;
			if (!twined || twineLeader) {
				to = from + (bolt.dir * step);
				bolt.center = to;
			}
			if (twined) {
				const auto off = Twining::Tick(bolt.twineId, bolt.center, bolt.dir, a_seconds);
				to = bolt.center + off;
			}

			if ((!twined || twineLeader) && LobbingGrenade::OwnsGravity(bolt.grenade)) {
				const float drop = LobbingGrenade::FloorDrop();
				if (to.z <= bolt.spawnZ - drop) {
					if (!LobbingGrenade::OnHit(bolt.dir, speed, bolt.grenade)) {
						to.z = bolt.spawnZ - drop + 6.0f;
						bolt.speed = speed;
					} else {
						bolt.pos = to;
						Detonate(bolt, caster);
						it = g_bolts.erase(it);
						continue;
					}
				}
			}
			const auto span = to - from;

			// The bolt is still growing during the step, so the sweep uses the
			// radius it will have reached by the end of it. Testing with the
			// starting radius would miss a body that the growth caught.
			const float endElapsed = bolt.elapsed + a_seconds;
			const float radius = RadiusAt(bolt, endElapsed);

			// Search a sphere big enough to contain the whole swept volume,
			// then keep only what the bolt's own radius actually reached.
			const auto midpoint = from + ((to - from) * 0.5f);
			const float sweep = from.GetDistance(to);
			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				midpoint,
				radius + (sweep * 0.5f),
				cfg.BloomHurtsCaster() ? nullptr : caster);

			// Whichever body it reaches first along the step, not whichever
			// happens to be nearest to the end of it.
			float first = 2.0f;
			for (auto* actor : nearby) {
				const auto hit = ClosestOnSegment(actor->GetPosition(), from, to);
				if (hit.distance <= radius && hit.along < first) {
					first = hit.along;
				}
			}

			if (first <= 1.0f) {
				// Wind the bolt forward to the moment of contact, so the blast
				// is sized and placed where it actually happened rather than
				// wherever this step ended.
				bolt.elapsed += a_seconds * first;
				bolt.travelled += step * first;
				bolt.pos = from + (span * first);
				Detonate(bolt, caster);
				it = g_bolts.erase(it);
				continue;
			}

			bolt.elapsed = endElapsed;
			bolt.travelled += step;
			bolt.pos = to;

			const float left = Energy(bolt) / (bolt.energy0 > 0.0f ? bolt.energy0 : 1.0f);
			if (left <= cfg.BloomFizzleFraction()) {
				if (cfg.Verbose()) {
					REX::DEBUG(
						"[Bloom] burned out after {:.2f}s / {:.0f}u with {:.0f}% left.",
						bolt.elapsed,
						bolt.travelled,
						left * 100.0f);
				}
				Detonate(bolt, caster);
				it = g_bolts.erase(it);
				continue;
			}

			if (bolt.travelled >= cfg.BloomMaxRange()) {
				if (cfg.Verbose()) {
					REX::DEBUG("[Bloom] out of range at {:.0f}u.", bolt.travelled);
				}
				Detonate(bolt, caster);
				it = g_bolts.erase(it);
				continue;
			}

			++it;
		}

		// Parent path length, not the sum of every extra projectile. Orbiting
		// a bloom must not make AfterRange fire on the first step.
		g_tickTravel += tickMax;
	}

	std::size_t Count()
	{
		return g_bolts.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		const float tau = Config::Get().BloomDecayTime();
		for (const auto& bolt : g_bolts) {
			total += bolt.charge.potential;
			total += bolt.energy0 * std::exp(-bolt.elapsed / tau);
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		if (a_fraction <= 0.0f) {
			return 0.0f;
		}
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		const float tau = Config::Get().BloomDecayTime();
		float       taken = 0.0f;
		for (auto& bolt : g_bolts) {
			taken += Construct::TakePotential(bolt.charge, frac);
			const float fuel = bolt.energy0 * std::exp(-bolt.elapsed / tau) * frac;
			bolt.energy0 *= (1.0f - frac);
			taken += fuel;
		}
		return taken;
	}

	float ConsumeTravel()
	{
		const float travelled = g_tickTravel;
		g_tickTravel = 0.0f;
		return travelled;
	}

	void Clear()
	{
		for (auto& bolt : g_bolts) {
			DropTwine(bolt);
		}
		g_bolts.clear();
		g_tickTravel = 0.0f;
	}

	void Collapse()
	{
		for (auto& bolt : g_bolts) {
			auto* caster = bolt.caster ? RE::TESForm::LookupByID<RE::Actor>(bolt.caster) : nullptr;
			if (caster) {
				Detonate(bolt, caster);
			} else {
				ConvertLeftover(bolt, nullptr, false);
			}
		}
		Clear();
	}
}

namespace ARC::Preview
{
	std::string Bolt(std::size_t a_index)
	{
		if (a_index >= Bloom::g_bolts.size()) return {};
		const auto& b = Bloom::g_bolts[a_index];
		return Describe("Bloom", b.charge) + std::format(" + {:.1f} remaining energy", Bloom::Energy(b));
	}
}
