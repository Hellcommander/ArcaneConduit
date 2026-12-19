#include "Flight.h"
#include "Spells.h"
#include "SpellCraft.h"
#include "SpellForms.h"
#include "Air.h"
#include "MaterialConservation.h"
#include "MaterialHeat.h"
#include "MaterialCatalog.h"
#include "Muzzle.h"
#include "Input.h"

#include "Audio.h"
#include "Chamber.h"
#include "ChargedRunes.h"
#include "HollowBurst.h"
#include "Hydra.h"
#include "HydraGrowthCore.h"
#include "ClusterBomb.h"
#include "Piercing.h"
#include "Forking.h"
#include "Splitter.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Storm.h"
#include "Groundburst.h"
#include "Shadowphase.h"
#include "Seeking.h"
#include "StaticMark.h"
#include "LobbingGrenade.h"
#include "LiveProjectile.h"
#include "MiniTwister.h"
#include "Spirally.h"
#include "Twining.h"
#include "Travel.h"
#include "Config.h"
#include "Construct.h"
#include "SwapPreview.h"
#include "Parts.h"
#include "DimRift.h"
#include "Kinetics.h"
#include "Motion.h"
#include "Orbit.h"
#include "PlanetContext.h"
#include "SlowTime.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "MaterialFx.h"
#include "Shrinkwarp.h"
#include "WarpStrike.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace ARC::Flight
{
	namespace
	{
		// Logging / shatter identity. Motion and contact flags on the round
		// are what the integrator actually stacks.
		enum class Shape : std::uint8_t
		{
			kSpiral,
			kHoming,
			kOrbit,
			kPierce,
			kBounce,
			kCluster,
			kShatter
		};

		// A body this round has already dealt with. Orbit needs it so a target
		// it keeps sweeping through is not hit every frame; pierce and bounce
		// need it so a round cannot tunnel back into the body it just left.
		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Round
		{
			std::uint64_t impactTicket{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 pos;
			RE::NiPoint3 dir;
			float        spawnZ{ 0.0f };
			// Helix frame: two unit vectors perpendicular to dir, fixed at
			// launch. Recomputing them per frame would make the corkscrew
			// wobble as floating point drifted the basis.
			RE::NiPoint3 axisU;
			RE::NiPoint3 axisV;
			// Where the helix's centre line has reached. The round's own
			// position is this plus the current offset, so the spiral does not
			// integrate its own wobble back into its heading.
			RE::NiPoint3 center;

			float mass{ 40.0f };
			float temperatureC{ 15.f };
			float liquidFraction{};
			std::uint32_t phaseSolid{}, phaseLiquid{};
			float speed{ 0.0f };
			float radius{ 40.0f };
			float packedRadius{ 40.0f };
			float fullRadius{ 40.0f };
			float growDistance{ 220.0f };
			float lifeScale{ 1.0f };  // Swelling Charge: end size / start
			float lifeSpan{ 0.0f };   // initial remaining for life swell
			float knockBounce{ 0.0f }; // Hard Rebound shove mult on bounce
			std::uint32_t condBounceLeft{ 0 }; // Volt Latch hops if foe is Static
			float hollowBurstFrac{ -1.0f }; // Hollow Burst void micro-AoE
			bool  hollowBurstDone{ false };
			float elapsed{ 0.0f };
			float travelled{ 0.0f };
			float remaining{ 0.0f };
			float phase{ 0.0f };
			bool  chamber{ false };
			RE::NiPoint3 packedDir;
			RE::NiPoint3 exitDir;

			Shape shape{ Shape::kSpiral };
			bool  motionSpiral{ false };
			bool  motionHoming{ false };
			bool  motionOrbit{ false };
			bool  motionSpirally{ false };
			bool  contactPierce{ false };
			bool  contactBounce{ false };
			bool  contactCluster{ false };
			// Bodies this round may still pierce or bounce off. One for the
			// simple shapes, which spend it on their only contact.
			std::uint32_t contactsLeft{ 1 };
			// Cluster generations remaining, so a fragment cannot split again
			// and turn one cast into an unbounded cascade.
			std::uint32_t splitsLeft{ 0 };

			Construct::Charge charge{};

			// Synthetic ChargedRunes id when Arc_Behavior_ChargedRunes is on
			// the branch (plugin-flown rounds have no TESForm).
			RE::TESFormID runeId{ 0 };

			// Hydra generation. 0 = not a hydra head. 1 = parent shot.
			// Children increment; CanGrow fails at uMaxGeneration.
			std::uint32_t hydraGen{ 0 };

			// ClusterBomb generation. 0 = off. 1 = parent. Divides budget;
			// CanSplit fails at uMaxGeneration. Orthogonal to hydraGen and
			// Shape::kCluster Fracture.
			std::uint32_t clusterBombGen{ 0 };

			// Payload tag Arc_Behavior_Piercing. Hits do not stop the round.
			bool          piercing{ false };
			std::uint32_t pierceHits{ 0 };
			bool          canWrap{ false };
			bool          hasWrapped{ false };

			// Payload tag Arc_Behavior_Shadowphase. Synthetic id; Flight has
			// no TESForm. AllowsHit gates Strike. Tick expires on swap cap.
			RE::TESFormID phaseId{ 0 };

			// Payload tag Arc_Behavior_Forking. 0 = off. 1 = parent. Divides
			// budget mid-flight or on trigger. Orthogonal to hydraGen and
			// clusterBombGen.
			std::uint32_t forkingGen{ 0 };

			// Payload tag Arc_Behavior_Splitter. 0 = off. 1 = parent. Equal
			// E/N divide. Orthogonal to forkingGen.
			std::uint32_t splitterGen{ 0 };

			// The fire trigger was down at some tick of this round's flight.
			// The Release split condition waits for it to come back up, so a
			// tap shot never splits on release; a held charge does.
			bool triggerHeldSeen{ false };

			// Payload tag Arc_Behavior_Seeking. Lock + angular steer.
			bool              seeking{ false };
			Seeking::Guidance seek{};
			Spirally::Helix   helix{};
			float             twisterTrail{ 0.0f };  // metres since the last Mini Twister trail drop
			LobbingGrenade::Fuse grenade{};
			RE::TESFormID     twineId{ 0 };

			std::vector<Immune> immune;
		};

		std::vector<Round> g_rounds;
		std::vector<Round>* g_pendingBirths{ nullptr };

		// Split helpers can run inside Strike/Update. Never append to the
		// vector we are iterating: even one reallocation invalidates the parent.
		[[nodiscard]] std::vector<Round>& SpawnQueue()
		{
			return g_pendingBirths ? *g_pendingBirths : g_rounds;
		}

		[[nodiscard]] std::size_t LiveCount()
		{
			return g_rounds.size() + (g_pendingBirths ? g_pendingBirths->size() : 0);
		}

		void BuildFrame(const RE::NiPoint3& a_dir, RE::NiPoint3& a_outU, RE::NiPoint3& a_outV);

		[[nodiscard]] float InitialTemperature(std::uint32_t material)
		{
			return MaterialThermal::LaunchTemperature(material, FLP::Catalog::Get(material), PlanetContext::TemperatureC());
		}

		// Only true reversible catalog phase pairs are allowed here. Chemical
		// decay and one-way hardening remain the material system's responsibility.
		void ResolvePhase(Round& round)
		{
			const auto material = round.charge.material;
			if (round.phaseSolid && (material == round.phaseSolid || material == round.phaseLiquid)) return;
			round.phaseSolid = round.phaseLiquid = 0;
			round.liquidFraction = 0.f;
			const auto& d = FLP::Catalog::Get(material);
			const bool isSolid = d.solid || material == MaterialThermal::iceId;
			const auto solid = isSolid ? material : d.becomeSolid;
			const auto liquid = isSolid ? d.becomeLiquid : material;
			if (!solid || solid >= FLP::Catalog::kMaxSlots || liquid >= FLP::Catalog::kMaxSlots) return;
			if (!MaterialThermal::Reversible(solid, liquid,
				FLP::Catalog::Get(solid), FLP::Catalog::Get(liquid))) return;
			round.phaseSolid = solid;
			round.phaseLiquid = liquid;
			round.liquidFraction = material == liquid ? 1.f : 0.f;
		}

		void TickThermal(Round& round, float dt)
		{
			if (dt <= 0.f) return;
			ResolvePhase(round);
			constexpr float unitsPerMetre = 70.f;
			const auto profile = MaterialThermal::FlightProfile(round.mass, round.charge.material,
				round.phaseSolid, round.phaseLiquid, round.phaseSolid ? FLP::Catalog::Get(round.phaseSolid).meltC : 0.f);
			const float power = round.motionOrbit ? 0.f : MaterialThermal::DragHeatPower(
				PlanetContext::AirDensity(), round.radius / unitsPerMetre, round.speed / unitsPerMetre);
			const auto next = MaterialThermal::Step({ round.temperatureC, round.liquidFraction },
				profile, power, PlanetContext::TemperatureC(), dt);
			round.temperatureC = std::clamp(next.temperatureC, -273.15f, 10000.f);
			if (profile.phase) {
				const float solidDensity = FLP::Catalog::Density(round.phaseSolid);
				const float liquidDensity = FLP::Catalog::Density(round.phaseLiquid);
				const float previous = MaterialThermal::MixedDensity(solidDensity, liquidDensity, round.liquidFraction);
				const float density = MaterialThermal::MixedDensity(solidDensity, liquidDensity, next.liquidFraction);
				const float scale = std::cbrt(previous / density);
				round.radius *= scale;
				round.fullRadius *= scale;
				round.packedRadius *= scale;
				round.liquidFraction = next.liquidFraction;
				if (next.liquidFraction >= 1.f) round.charge.material = round.phaseLiquid;
				else if (next.liquidFraction <= 0.f) round.charge.material = round.phaseSolid;
			}
		}

		// Finalize only the actually-created children. The authored fan gives
		// relative velocities; shift its mean to inherited parent velocity.
		// Scatter energy is a magical impulse, distinct from conserved momentum.
		void ConserveBirths(std::vector<Round>& births, std::size_t first,
			float mass, float radius, const RE::NiPoint3& parentDir, float parentSpeed, const RE::NiPoint3& origin)
		{
			if (first >= births.size()) return;
			const auto count = static_cast<unsigned>(births.size() - first);
			if (count > 1) Air::Gust(origin, radius, false);
			RE::NiPoint3 sum{ 0.f, 0.f, 0.f };
			for (std::size_t i = first; i < births.size(); ++i)
				sum = sum + births[i].dir * births[i].speed;
			const auto correction = MaterialConservation::FanCorrection(parentDir * parentSpeed, sum, count);
			for (std::size_t i = first; i < births.size(); ++i) {
				auto& child = births[i];
				child.mass = mass / static_cast<float>(count);
				child.radius = MaterialConservation::FragmentRadius(radius, count);
				child.fullRadius = child.radius;
				child.packedRadius = child.radius;
				auto velocity = child.dir * child.speed + correction;
				const float speed = velocity.Unitize();
				child.speed = speed;
				if (speed > 0.f) child.dir = velocity;
				child.exitDir = child.dir;
				child.packedDir = child.dir;
				BuildFrame(child.dir, child.axisU, child.axisV);
			}
		}

		template <class Split>
		bool SplitWithRunes(Round& a_parent, Split&& a_split)
		{
			const auto first = BirthMark();
			if (!a_split()) return false;
			auto& births = SpawnQueue();
			for (std::size_t i = first; i < births.size(); ++i) {
				auto& child = births[i];
				child.temperatureC = a_parent.temperatureC;
				child.liquidFraction = a_parent.liquidFraction;
				child.phaseSolid = a_parent.phaseSolid;
				child.phaseLiquid = a_parent.phaseLiquid;
			}
			InheritSplitRune(a_parent.runeId, first, a_parent.pos);
			return true;
		}
		float              g_tickTravel{ 0.0f };

		[[nodiscard]] float LengthOf(const RE::NiPoint3& a_v)
		{
			return std::sqrt(a_v.SqrLength());
		}

		[[nodiscard]] RE::NiPoint3 Cross(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b)
		{
			return RE::NiPoint3{
				(a_a.y * a_b.z) - (a_a.z * a_b.y),
				(a_a.z * a_b.x) - (a_a.x * a_b.z),
				(a_a.x * a_b.y) - (a_a.y * a_b.x)
			};
		}

		// The whole damage model: kinetic energy, converted by the same
		// constant the chain and flail use. Nothing else here sets a number.
		[[nodiscard]] float Energy(const Round& a_round)
		{
			return 0.5f * a_round.mass * a_round.speed * a_round.speed;
		}

		void ConvertLeftover(Round& a_round, RE::Actor* a_caster, bool a_kineticSpent)
		{
			const float potential = a_round.charge.potential + (a_kineticSpent ? 0.0f : Energy(a_round));
			if (a_round.charge.gravityMatrix || GravityMatrix::Armed()) {
				(void)GravityMatrix::OnBreak(
					a_caster,
					a_round.pos,
					a_round.charge.arcane,
					potential,
					a_round.charge.gravityVolley);
			}
			if (a_round.charge.devouringChaos || DevouringChaos::Armed()) {
				(void)DevouringChaos::OnBreak(a_caster, a_round.pos, a_round.charge.arcane, potential);
			}
			if (a_round.phaseId) {
				Shadowphase::OnExpire(a_round.phaseId, a_caster, a_round.pos);
				a_round.phaseId = 0;
			}
			Construct::Dump(a_caster, a_round.pos, a_round.charge.arcane, potential);
			a_round.charge = {};
		}

		void DropRoundAttachments(Round& a_round)
		{
			// The round is retiring; independent planted anchors must survive.
			ChargedRunes::Discard(a_round.runeId);
			a_round.runeId = 0;
			if (a_round.twineId) {
				Twining::OnLost(a_round.twineId);
				a_round.twineId = 0;
			}
		}

		void InheritTwineVolley(std::uint32_t a_spawned, RE::TESFormID a_parent)
		{
			if (!a_parent || a_spawned < 2 || !Twining::CanInherit(a_parent)) {
				return;
			}
			auto& births = SpawnQueue();
			auto& strandA = births[births.size() - a_spawned];
			auto& strandB = births[births.size() - a_spawned + 1];
			strandA.twineId = Twining::AllocId();
			strandB.twineId = Twining::AllocId();
			Twining::Inherit(
				a_parent,
				strandA.twineId,
				strandB.twineId,
				strandA.pos,
				strandA.dir);
		}

		[[nodiscard]] bool HostileNear(RE::Actor* a_caster, const RE::NiPoint3& a_pos, float a_range)
		{
			if (!a_caster) {
				return false;
			}
			const auto nearby = Targeting::ActorsNearPoint(
				static_cast<RE::TESObjectREFR*>(a_caster), a_pos, a_range, a_caster);
			for (auto* actor : nearby) {
				if (actor && !actor->IsDead() && actor->IsHostileToActor(a_caster)) {
					return true;
				}
			}
			return false;
		}

		// Twining ForwardSpeed band (canvas: 8-50 parent m/s), in the units
		// round.speed uses.
		constexpr float kTwineSpeedMin = 560.0f;
		constexpr float kTwineSpeedMax = 3500.0f;

		[[nodiscard]] bool FireHeld()
		{
			static const bool watched = [] {
				Input::Watch(Input::kMouseLeft);
				Input::Watch(Input::kGamepadRT);
				return true;
			}();
			(void)watched;
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		// Release split condition (Forking / Splitter): true once the trigger
		// has been seen held during this round's flight and is now up.
		[[nodiscard]] bool Released(Round& a_round)
		{
			if (FireHeld()) {
				a_round.triggerHeldSeen = true;
				return false;
			}
			return a_round.triggerHeldSeen;
		}

		[[nodiscard]] bool TryForkMidair(Round& a_round, RE::Actor* a_caster)
		{
			if (!a_caster || !a_round.forkingGen || a_round.motionOrbit) {
				return false;
			}
			if (!Forking::CanSplit(a_round.forkingGen)) {
				return false;
			}
			Forking::Condition cond = Forking::Condition::Timer;
			bool               fire = false;
			const float delay = Forking::SplitDelay() *
				(a_round.forkingGen > 1 ? 0.70f : 1.0f);
			if (Forking::Wants(Forking::Condition::Timer) && a_round.elapsed >= delay) {
				fire = true;
				cond = Forking::Condition::Timer;
			}
			if (!fire && Forking::Wants(Forking::Condition::Proximity) &&
			    HostileNear(a_caster, a_round.pos, Forking::ProximityRange())) {
				fire = true;
				cond = Forking::Condition::Proximity;
			}
			if (!fire && Forking::Wants(Forking::Condition::Release) && Released(a_round)) {
				fire = true;
				cond = Forking::Condition::Release;
			}
			if (!fire) {
				return false;
			}
			auto* spell = a_round.spell ?
				RE::TESForm::LookupByID<RE::SpellItem>(a_round.spell) :
				nullptr;
			Twining::NoteInherit(a_round.twineId);
			const bool ok = SplitWithRunes(a_round, [&] { return Forking::SplitFlight(
				a_caster,
				spell,
				a_round.payloads,
				a_round.pos,
				a_round.dir,
				a_round.charge.arcane,
				a_round.charge.potential,
				a_round.charge.durability,
				a_round.charge.material,
				a_round.mass,
				a_round.speed,
				a_round.radius,
				a_round.remaining,
				a_round.forkingGen,
				cond,
				a_round.piercing,
				a_round.seeking); });
			(void)Twining::ConsumeInherit();
			return ok;
		}

		[[nodiscard]] bool TrySplitterMidair(Round& a_round, RE::Actor* a_caster)
		{
			if (!a_caster || !a_round.splitterGen || a_round.motionOrbit) {
				return false;
			}
			if (!Splitter::CanSplit(a_round.splitterGen)) {
				return false;
			}
			Splitter::Condition cond = Splitter::Condition::Distance;
			if (Splitter::Wants(Splitter::Condition::Release) && Released(a_round)) {
				cond = Splitter::Condition::Release;
			} else if (!Splitter::PickMidair(
					a_round.elapsed,
					a_round.splitterGen,
					a_caster,
					a_round.pos,
					a_round.travelled,
					cond)) {
				return false;
			}
			auto* spell = a_round.spell ?
				RE::TESForm::LookupByID<RE::SpellItem>(a_round.spell) :
				nullptr;
			Twining::NoteInherit(a_round.twineId);
			const bool ok = SplitWithRunes(a_round, [&] { return Splitter::SplitFlight(
				a_caster,
				spell,
				a_round.payloads,
				a_round.pos,
				a_round.dir,
				a_round.charge.arcane,
				a_round.charge.potential,
				a_round.charge.durability,
				a_round.charge.material,
				a_round.mass,
				a_round.speed,
				a_round.radius,
				a_round.remaining,
				a_round.splitterGen,
				cond,
				a_round.piercing || Splitter::ChildPierce(),
				a_round.seeking || Splitter::ChildSeek()); });
			(void)Twining::ConsumeInherit();
			return ok;
		}

		struct Closest
		{
			float distance{ 0.0f };
			float along{ 0.0f };
		};

		// Closest approach between a point and the segment travelled this tick.
		//
		// Kept local rather than shared with Bloom deliberately: it is fifteen
		// lines of geometry, and hoisting it into a header would couple two
		// verified modules together for no gain. A round moves further per
		// frame than its own diameter, so testing only the endpoint would let
		// it tunnel straight through a body.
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

		[[nodiscard]] bool IsImmune(const Round& a_round, RE::TESFormID a_id)
		{
			return std::any_of(
				a_round.immune.begin(),
				a_round.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Round& a_round, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_round.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_round.immune.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] Shape ShapeFrom(const Travel::Motion& a_motion, const Travel::Contact& a_contact)
		{
			if (a_contact.Shatter()) {
				return Shape::kShatter;
			}
			if (a_contact.cluster) {
				return Shape::kCluster;
			}
			if (a_contact.bounce) {
				return Shape::kBounce;
			}
			if (a_contact.pierce) {
				return Shape::kPierce;
			}
			if (a_motion.orbit) {
				return Shape::kOrbit;
			}
			if (a_motion.homing) {
				return Shape::kHoming;
			}
			return Shape::kSpiral;
		}

		void StampTravel(
			Round&                                 a_round,
			RE::SpellItem*                         a_spell,
			const std::vector<RE::SpellItem*>*     a_payloads)
		{
			const auto motion = Travel::ReadMotion(a_spell, a_payloads);
			const auto contact = Travel::ReadContact(a_spell, a_payloads);
			a_round.motionSpiral = motion.spiral;
			a_round.motionHoming = motion.homing;
			a_round.motionOrbit = motion.orbit;
			a_round.motionSpirally = motion.spirally;
			a_round.contactPierce = contact.pierce;
			a_round.contactBounce = contact.bounce;
			a_round.contactCluster = contact.cluster;
			a_round.shape = ShapeFrom(motion, contact);
		}

		void StampTravel(
			Round&                                a_round,
			RE::SpellItem*                        a_spell,
			const std::vector<RE::TESFormID>&     a_payloadIds)
		{
			const auto motion = Travel::ReadMotion(a_spell, a_payloadIds);
			const auto contact = Travel::ReadContact(a_spell, a_payloadIds);
			a_round.motionSpiral = motion.spiral;
			a_round.motionHoming = motion.homing;
			a_round.motionOrbit = motion.orbit;
			a_round.motionSpirally = motion.spirally;
			a_round.contactPierce = contact.pierce;
			a_round.contactBounce = contact.bounce;
			a_round.contactCluster = contact.cluster;
			a_round.shape = ShapeFrom(motion, contact);
		}

		[[nodiscard]] Shape ShapeOf(RE::SpellItem* a_spell)
		{
			return ShapeFrom(
				Travel::ReadMotion(a_spell, nullptr),
				Travel::ReadContact(a_spell, nullptr));
		}

		[[nodiscard]] const char* NameOf(Shape a_shape)
		{
			switch (a_shape) {
			case Shape::kSpiral:
				return "spiral";
			case Shape::kHoming:
				return "homing";
			case Shape::kOrbit:
				return "orbit";
			case Shape::kPierce:
				return "pierce";
			case Shape::kBounce:
				return "bounce";
			case Shape::kCluster:
				return "cluster";
			case Shape::kShatter:
				return "shatter";
			default:
				return "?";
			}
		}

		// Launch heading: the combat target if there is one so the round aims
		// where every other spell in the mod aims, and the caster's facing
		// otherwise.
		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += Config::Get().FlightLaunchHeight();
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

		// Any unit vector perpendicular to a_dir, plus its partner. The seed
		// axis is swapped when the heading is near-vertical, because crossing
		// two nearly parallel vectors gives a near-zero result that normalises
		// into noise.
		void BuildFrame(const RE::NiPoint3& a_dir, RE::NiPoint3& a_outU, RE::NiPoint3& a_outV)
		{
			const RE::NiPoint3 seed = std::abs(a_dir.z) > 0.9f ?
				RE::NiPoint3{ 1.0f, 0.0f, 0.0f } :
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f };

			a_outU = Cross(a_dir, seed);
			if (a_outU.Unitize() <= 0.0f) {
				a_outU = RE::NiPoint3{ 1.0f, 0.0f, 0.0f };
			}
			a_outV = Cross(a_dir, a_outU);
			if (a_outV.Unitize() <= 0.0f) {
				a_outV = RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
		}

		void ApplyPayloads(RE::Actor* a_caster, const Round& a_round, RE::Actor* a_victim)
		{
			for (const auto id : a_round.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		// One contact. Damage is the round's live kinetic energy, so a slowed
		// or already-spent round hits softly without any separate falloff rule.
		bool Strike(Round& a_round, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto& cfg = Config::Get();
			const float energy = Energy(a_round);
			float damage = std::min(
				energy * cfg.FlightEnergyToDamage(),
				cfg.FlightMaxDamage());
			if (a_round.piercing) {
				damage = Piercing::ScaleDamage(a_caster, a_victim, damage);
			} else if (a_round.phaseId) {
				damage = Shadowphase::ScaleDamage(a_caster, a_victim, damage);
			} else {
				if (a_round.hydraGen) {
					damage *= Hydra::FriendlyScale(a_caster, a_victim);
				}
				if (a_round.clusterBombGen) {
					damage *= ClusterBomb::FriendlyScale(a_caster, a_victim);
				}
				if (a_round.forkingGen) {
					damage *= Forking::FriendlyScale(a_caster, a_victim);
				}
			if (a_round.splitterGen) {
				damage *= Splitter::FriendlyScale(a_caster, a_victim);
			}
			if (a_round.twineId) {
				damage *= Twining::Resonance(a_round.twineId);
			}
			}

			Kinetics::ApplyDamage(a_victim, damage);

			// The SPEL and any mutation payload ride along on hostiles only.
			// The plugin already owns the damage, and a bystander clipped by a
			// stray round should not also be set alight by it.
			if (a_caster && a_victim->IsHostileToActor(a_caster)) {
				if (auto* spell = a_round.spell ?
						RE::TESForm::LookupByID<RE::SpellItem>(a_round.spell) :
						nullptr) {
					(void)VmBridge::CastSpell(a_caster, spell, a_victim);
				}
				ApplyPayloads(a_caster, a_round, a_victim);
			}

			// Momentum has to go somewhere: whatever the body then hits is
			// priced by Kinetics, exactly as the chain's victims are.
			float shoveMul = 1.0f;
			if (a_round.shape == Shape::kBounce && a_round.knockBounce > 0.0f) {
				shoveMul = a_round.knockBounce;
			}
			const float shove = std::clamp(
				energy * cfg.FlightEnergyToShove() * shoveMul,
				1.0f,
				28.0f);
			(void)Motion::Shove(a_caster, a_victim, shove);
			Kinetics::Track(a_victim, a_caster);

			MakeImmune(a_round, a_victim->GetFormID(), cfg.FlightHitCooldown());
			if (a_round.seeking) {
				Seeking::OnHit(a_round.seek, a_victim);
			}
			if (a_round.twineId) {
				Twining::OnHit(a_round.twineId, a_victim->GetPosition());
			}
			Triggers::RememberHit(a_victim->GetPosition());
			if (a_round.impactTicket) {
				(void)Spells::NotifyPellet(a_round.impactTicket, a_caster);
				a_round.impactTicket = 0;
			}
			Triggers::ReportImpact();
			if (a_round.hollowBurstFrac >= 0.0f && !a_round.hollowBurstDone &&
			    a_caster && a_victim->IsHostileToActor(a_caster)) {
				a_round.hollowBurstDone = true;
				HollowBurst::Pop(
					a_caster,
					a_victim->GetPosition(),
					damage,
					a_round.charge.material,
					a_round.hollowBurstFrac);
			}
			if (a_round.hydraGen && Hydra::CanGrow(a_round.hydraGen) &&
			    a_round.shape != Shape::kShatter &&
			    a_caster && a_victim->IsHostileToActor(a_caster)) {
				(void)Hydra::GrowFlight(
					a_caster,
					a_round.spell ?
						RE::TESForm::LookupByID<RE::SpellItem>(a_round.spell) :
						nullptr,
					a_round.payloads,
					a_victim->GetPosition(),
					a_round.dir,
					a_round.charge.arcane,
					a_round.charge.potential,
					a_round.charge.durability,
					a_round.charge.material,
					a_round.mass,
					a_round.speed,
					a_round.radius,
					a_round.remaining,
					a_round.hydraGen,
					Hydra::Condition::Impact,
					a_round.seeking);
			}
			if (a_round.clusterBombGen &&
			    ClusterBomb::CanSplit(a_round.clusterBombGen) &&
			    a_round.shape != Shape::kShatter &&
			    a_round.shape != Shape::kCluster &&
			    a_caster && a_victim->IsHostileToActor(a_caster)) {
				if (SplitWithRunes(a_round, [&] { return ClusterBomb::SplitFlight(
						a_caster,
						a_round.spell ?
							RE::TESForm::LookupByID<RE::SpellItem>(a_round.spell) :
							nullptr,
						a_round.payloads,
						a_victim->GetPosition(),
						a_round.dir,
						a_round.charge.arcane,
						a_round.charge.potential,
						a_round.charge.durability,
						a_round.charge.material,
						a_round.mass,
						a_round.speed,
						a_round.radius,
						a_round.remaining,
						a_round.clusterBombGen,
						ClusterBomb::Condition::Impact,
						a_round.seeking); })) {
					a_round.charge = {};
					a_round.contactsLeft = 0;
					a_round.clusterBombGen = 0;
					return true;
				}
			}
			if (a_round.forkingGen &&
			    Forking::CanSplit(a_round.forkingGen) &&
			    Forking::Wants(Forking::Condition::Impact) &&
			    a_round.shape != Shape::kShatter &&
			    a_round.shape != Shape::kCluster &&
			    a_caster && a_victim->IsHostileToActor(a_caster)) {
				Twining::NoteInherit(a_round.twineId);
				if (SplitWithRunes(a_round, [&] { return Forking::SplitFlight(
						a_caster,
						a_round.spell ?
							RE::TESForm::LookupByID<RE::SpellItem>(a_round.spell) :
							nullptr,
						a_round.payloads,
						a_victim->GetPosition(),
						a_round.dir,
						a_round.charge.arcane,
						a_round.charge.potential,
						a_round.charge.durability,
						a_round.charge.material,
						a_round.mass,
						a_round.speed,
						a_round.radius,
						a_round.remaining,
						a_round.forkingGen,
						Forking::Condition::Impact,
						a_round.piercing,
						a_round.seeking); })) {
					a_round.charge = {};
					a_round.contactsLeft = 0;
					a_round.forkingGen = 0;
					(void)Twining::ConsumeInherit();
					return true;
				}
				(void)Twining::ConsumeInherit();
			}
			if (a_round.splitterGen &&
			    Splitter::CanSplit(a_round.splitterGen) &&
			    Splitter::Wants(Splitter::Condition::Impact) &&
			    a_round.shape != Shape::kShatter &&
			    a_round.shape != Shape::kCluster &&
			    a_caster && a_victim->IsHostileToActor(a_caster)) {
				Twining::NoteInherit(a_round.twineId);
				if (SplitWithRunes(a_round, [&] { return Splitter::SplitFlight(
						a_caster,
						a_round.spell ?
							RE::TESForm::LookupByID<RE::SpellItem>(a_round.spell) :
							nullptr,
						a_round.payloads,
						a_victim->GetPosition(),
						a_round.dir,
						a_round.charge.arcane,
						a_round.charge.potential,
						a_round.charge.durability,
						a_round.charge.material,
						a_round.mass,
						a_round.speed,
						a_round.radius,
						a_round.remaining,
						a_round.splitterGen,
						Splitter::Condition::Impact,
						a_round.piercing || Splitter::ChildPierce(),
						a_round.seeking || Splitter::ChildSeek()); })) {
					a_round.charge = {};
					a_round.contactsLeft = 0;
					a_round.splitterGen = 0;
					(void)Twining::ConsumeInherit();
					return true;
				}
				(void)Twining::ConsumeInherit();
			}
			if (a_round.runeId && !(a_round.shape == Shape::kCluster && a_round.splitsLeft > 0)) {
				ChargedRunes::OnImpact(a_round.runeId, a_victim->GetPosition());
			}
			if ((a_round.charge.gravityMatrix || GravityMatrix::Active()) &&
			    GravityMatrix::Wants(GravityMatrix::Condition::Impact) &&
			    a_caster) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_victim->GetPosition(),
					a_round.charge.arcane,
					a_round.charge.potential,
					GravityMatrix::Condition::Impact,
					a_round.charge.material,
					false,
					a_round.charge.gravityVolley);
			}
			if (a_round.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::OnHit(
					a_caster,
					a_victim,
					a_victim->GetPosition(),
					a_round.speed,
					&a_round.charge);
			}
			if ((a_round.charge.devouringChaos || DevouringChaos::Active()) &&
			    DevouringChaos::Wants(DevouringChaos::Condition::Impact) &&
			    a_caster && a_victim->IsHostileToActor(a_caster)) {
				if (DevouringChaos::OpenField(
						a_caster,
						a_victim->GetPosition(),
						a_round.charge.arcane,
						a_round.charge.potential,
						DevouringChaos::Condition::Impact,
						a_round.charge.material,
						false)) {
					a_round.charge = {};
					a_round.contactsLeft = 0;
				}
			}

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Flight] {} struck '{}' at {:.0f}u/s: m {:.0f}, E {:.0f} -> {:.1f} damage.",
					NameOf(a_round.shape),
					a_victim->GetDisplayFullName(),
					a_round.speed,
					a_round.mass,
					energy,
					damage);
			}
			return false;
		}

		// HAZD named on the spell's [Spells] row (Arc_Hazd_Shardball, etc.).
		// Cached by SPEL form ID; misses degrade to silent (no mesh shell).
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
				} else {
					REX::WARN(
						"[Flight] '{}' names hazard '{}', which is not in the load order.",
						form.displayName,
						form.hazardEditorID);
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
		}

		// Fragments a cluster or shatter round. Divide the actual parent mass
		// and charge; the fan impulse is centred on its original momentum.
		void Fracture(Round& a_parent, std::vector<Round>& a_out, std::uint32_t a_count)
		{
			const auto&         cfg = Config::Get();
			// The parent retires on this contact, so its slot can be reused.
			const auto limit = static_cast<std::size_t>(cfg.FlightMaxInFlight());
			const auto occupied = LiveCount() > 0 ? LiveCount() - 1 : 0;
			if (occupied >= limit) return;
			const auto count = static_cast<std::uint32_t>(
				std::min<std::size_t>(std::max<std::uint32_t>(2, a_count), limit - occupied));
			const auto first = a_out.size();
			const float share = 1.0f / std::sqrt(static_cast<float>(count));

			RE::NiPoint3 u;
			RE::NiPoint3 v;
			BuildFrame(a_parent.dir, u, v);

			const float spread = cfg.FlightClusterSpread();
			const auto childRunes = count >= 2 ?
				ChargedRunes::OnSplit(a_parent.runeId, count, a_parent.pos) :
				std::vector<RE::TESFormID>{ a_parent.runeId };
			if (count == 1) a_parent.runeId = 0; // transfer the sole remaining glyph, don't discard it

			for (std::uint32_t i = 0; i < count; ++i) {
				Round child = a_parent;
				child.runeId = i < childRunes.size() ? childRunes[i] : 0;
				child.shape = Shape::kPierce;
				child.splitsLeft = 0;
				child.contactsLeft = 1;
				child.hydraGen = 0;
				child.clusterBombGen = 0;
				child.forkingGen = 0;
				child.splitterGen = 0;
				child.pierceHits = 0;
				child.piercing = a_parent.piercing;
				if (child.piercing) {
					child.contactsLeft = std::max(child.contactsLeft, Piercing::MultiHitCap());
				}
				child.speed = a_parent.speed * share;
				child.remaining = cfg.FlightClusterLifetime();
				child.travelled = 0.0f;
				child.elapsed = 0.0f;
				child.immune = a_parent.immune;

				// Fan the fragments evenly around the parent's heading rather
				// than randomly, so a cluster covers the arc it looks like it
				// covers instead of occasionally putting every shard in one
				// place.
				const float angle = (6.2831853f * static_cast<float>(i)) /
				                    static_cast<float>(count);
				auto        dir = a_parent.dir +
				           ((u * std::cos(angle)) + (v * std::sin(angle))) * spread;
				if (dir.Unitize() > 0.0f) {
					child.dir = dir;
				}
				BuildFrame(child.dir, child.axisU, child.axisV);
				child.center = child.pos;
				child.chamber = false;
				child.radius = a_parent.fullRadius > 1e-3f ? a_parent.fullRadius : a_parent.radius;
				child.packedRadius = child.radius;
				child.fullRadius = child.radius;
				child.charge.arcane = a_parent.charge.arcane / static_cast<float>(count);
				child.charge.potential = a_parent.charge.potential / static_cast<float>(count);
				child.charge.durability = a_parent.charge.durability / static_cast<float>(count);
				child.charge.maxDurability = a_parent.charge.maxDurability / static_cast<float>(count);
				Seeking::Inherit(child.seek, a_parent.seek);
				if (a_parent.charge.spirally) {
					Spirally::Inherit(
						child.helix,
						a_parent.helix,
						(6.2831853f * static_cast<float>(i)) / static_cast<float>(count));
				}

				a_out.push_back(std::move(child));
			}
			ConserveBirths(a_out, first, a_parent.mass, a_parent.radius, a_parent.dir, a_parent.speed, a_parent.pos);
		}

		// Re-aims a bounced round at the next hostile it could plausibly reach.
		// Returns false when there is nothing left to ricochet into, which ends
		// the round rather than sending it off in a meaningless direction.
		[[nodiscard]] bool SeekBounce(Round& a_round, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_round.pos,
				cfg.FlightBounceRange(),
				cfg.FlightHurtsCaster() ? nullptr : a_caster);

			for (auto* candidate : nearby) {
				if (!candidate || IsImmune(a_round, candidate->GetFormID())) {
					continue;
				}
				if (a_caster && !candidate->IsHostileToActor(a_caster)) {
					continue;
				}
				auto aim = candidate->GetPosition();
				aim.z += cfg.FlightLaunchHeight() * 0.5f;
				auto dir = aim - a_round.pos;
				if (dir.Unitize() <= 0.0f) {
					continue;
				}
				a_round.dir = dir;
				BuildFrame(a_round.dir, a_round.axisU, a_round.axisV);
				a_round.center = a_round.pos;
				if (a_round.seeking) {
					Seeking::Relock(a_round.seek);
				}
				return true;
			}
			return false;
		}

		// Steers a homing round. The turn rate is capped, so guidance can be
		// beaten by something that changes bearing faster than the round can
		// follow -- which is the difference between a guided round and a hit.
		void Steer(Round& a_round, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();

			RE::Actor* target = Targeting::CombatTarget(a_caster);
			if (!target) {
				const auto nearby = Targeting::ActorsNearPoint(
					a_caster,
					a_round.pos,
					cfg.FlightHomingRange(),
					a_caster);
				for (auto* candidate : nearby) {
					if (candidate && (!a_caster || candidate->IsHostileToActor(a_caster))) {
						target = candidate;
						break;
					}
				}
			}
			if (!target) {
				return;
			}

			auto aim = target->GetPosition();
			aim.z += cfg.FlightLaunchHeight() * 0.5f;
			auto wanted = aim - a_round.pos;
			if (wanted.Unitize() <= 0.0f) {
				return;
			}

			// Rotate toward the wanted heading by at most turnRate * dt. Done
			// as a clamped linear blend of the two unit vectors rather than a
			// true slerp: at frame-sized steps the two are indistinguishable,
			// and this cannot produce a NaN when the headings coincide.
			const float step = std::clamp(cfg.FlightHomingTurnRate() * a_seconds, 0.0f, 1.0f);
			auto        blended = a_round.dir + ((wanted - a_round.dir) * step);
			if (blended.Unitize() > 0.0f) {
				a_round.dir = blended;
			}
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		ImpactTicket* ticket)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		if (!cfg.FlightEnabled()) {
			return false;
		}

		const bool          twine = Twining::Active();
		const std::uint32_t emitters = std::max<std::uint32_t>(1, a_projectiles);
		const std::uint32_t rounds = twine ? 2u : emitters;
		if (LiveCount() + rounds > cfg.FlightMaxInFlight()) {
			// Refusing beats dropping something already in the air: the player
			// paid for this cast, and voiding a live round would read as the
			// spell randomly failing.
			if (cfg.Verbose()) {
				REX::DEBUG("[Flight] {} round(s) already live; cast refused.", LiveCount());
			}
			return false;
		}

		Round base;
		base.caster = a_caster->GetFormID();
		base.spell = a_spell->GetFormID();
		StampTravel(base, a_spell, a_payloads);
		base.mass = cfg.FlightMass();
		base.speed = cfg.FlightSpeed() * SpellForms::TuningFor(a_spell, 'G').extent;
		LiveProjectile::ApplyKineticTune(base.speed, base.mass);
		float shrinkSz = Shrinkwarp::OutgoingSizeFor(a_caster->GetFormID());
		float shrinkDmg = Shrinkwarp::OutgoingDamageFor(a_caster->GetFormID());
		float shrinkMom = Shrinkwarp::OutgoingMomentumFor(a_caster->GetFormID());
		Shrinkwarp::ConsumeCapacitor(a_caster->GetFormID(), shrinkSz, shrinkDmg, shrinkMom);
		base.mass *= shrinkDmg;
		base.speed *= shrinkMom;
		if (twine) {
			base.speed = std::clamp(base.speed, kTwineSpeedMin, kTwineSpeedMax);
		}
		base.remaining = (cfg.FormLifeSeconds(a_spell) + Spirally::ExtraLife()) * SpellForms::TuningFor(a_spell, 'G').secondary;
		base.lifeSpan = base.remaining;
		if (ticket) {
			static std::uint64_t nextTicket = 1;
			base.impactTicket = nextTicket++;
			*ticket = { base.impactTicket, base.remaining };
		}
		base.lifeScale = LiveProjectile::TuneLifeScale();
		if (base.lifeScale < 1.0f) {
			base.lifeScale = 1.0f;
		}
		base.hollowBurstFrac = LiveProjectile::TuneHollowBurstFrac();
		const auto bounceAdd = LiveProjectile::TuneBounceAdd();
		base.knockBounce = LiveProjectile::TuneKnockBounce();
		if (bounceAdd > 0 || base.knockBounce > 0.0f) {
			base.contactBounce = true;
			if (base.shape == Shape::kSpiral ||
			    base.shape == Shape::kHoming ||
			    base.shape == Shape::kOrbit) {
				base.shape = Shape::kBounce;
			}
			const auto hops = bounceAdd > 0 ?
				static_cast<std::uint32_t>(bounceAdd) :
				std::max<std::uint32_t>(1, cfg.FlightBounces());
			base.contactsLeft = std::max(base.contactsLeft, hops);
			if (base.knockBounce <= 0.0f) {
				base.knockBounce = 1.0f;
			}
		}
		const auto condBounce = LiveProjectile::TuneCondBounce();
		if (condBounce > 0) {
			base.condBounceLeft = static_cast<std::uint32_t>(condBounce);
		}
		base.pos = a_caster->GetPosition();
		base.pos.z += cfg.FlightLaunchHeight();
		base.pos = Muzzle::From(a_caster, base.pos);
		base.spawnZ = base.pos.z;
		base.dir = AimFrom(a_caster, base.pos);
		BuildFrame(base.dir, base.axisU, base.axisV);
		base.center = base.pos;

		const float sizeM = Parts::SizeMult() * shrinkSz;
		const bool  orbiting = base.motionOrbit;
		const auto  plan = (orbiting || twine) ?
			Chamber::Plan{} :
			Chamber::Make(rounds, sizeM, cfg.FlightRadius());
		base.fullRadius = plan.active ? plan.fullRadius : std::max(4.0f, cfg.FlightRadius() * sizeM);
		base.packedRadius = plan.active ? plan.packedRadius : base.fullRadius;
		base.radius = base.packedRadius;
		base.growDistance = plan.growDistance;
		base.chamber = plan.active;
		base.packedDir = base.dir;
		base.exitDir = base.dir;

		if (base.contactPierce) {
			const float pierceM = std::max(0.1f, Parts::PierceMult());
			const auto  pierces = static_cast<std::uint32_t>(
				std::lround(static_cast<float>(cfg.FlightPierces()) * pierceM));
			base.contactsLeft = std::max<std::uint32_t>(1, pierces);
		}
		if (base.contactBounce) {
			const auto hops = bounceAdd > 0 ?
				static_cast<std::uint32_t>(bounceAdd) :
				std::max<std::uint32_t>(1, cfg.FlightBounces());
			base.contactsLeft = std::max(base.contactsLeft, hops);
		}
		if (base.contactCluster) {
			base.splitsLeft = 1;
		}

		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					base.payloads.push_back(payload->GetFormID());
				}
			}
		}

		// Extra projectiles are extra rounds, each carrying full energy, so the
		// count scales damage linearly -- the same bargain extra fuel makes on
		// a bloom. They fan so a burst covers an arc instead of stacking every
		// round on one line. Multi / wide shots stay packed in the bore first;
		// the fan and contact radius open as they leave.
		RE::NiPoint3 u;
		RE::NiPoint3 v;
		BuildFrame(base.dir, u, v);
		// Taxed multi-spawns (Branching Valor: damageÃƒâ€”0.8 + speedÃƒâ€”0.5) open a
		// wider fan so the +2 reads as a branching pattern, not a tight stack.
		float spread = cfg.FlightBurstSpread();
		if (LiveProjectile::TuneDamageMult() < 0.999f &&
		    LiveProjectile::TuneSpeedMult() < 0.999f) {
			spread *= 1.55f;
		}

		for (std::uint32_t i = 0; i < rounds; ++i) {
			Round round = base;
			if (!twine && rounds > 1) {
				const float angle = (6.2831853f * static_cast<float>(i)) /
				                    static_cast<float>(rounds);
				auto exit = base.dir + ((u * std::cos(angle)) + (v * std::sin(angle))) * spread;
				if (exit.Unitize() <= 0.0f) {
					exit = base.dir;
				}
				round.exitDir = exit;
				if (round.chamber) {
					round.pos = base.pos + Chamber::PackOffset(
						i, rounds, plan.packRing, u, v);
					round.dir = base.dir;
					round.packedDir = base.dir;
					round.center = round.pos;
				} else {
					round.dir = exit;
					round.packedDir = exit;
				}
				BuildFrame(round.dir, round.axisU, round.axisV);
			}

			// An orbiting round starts on its circle rather than at the muzzle,
			// and each one is given a different phase so a stacked cast spreads
			// around the caster instead of overlapping.
			if (round.motionOrbit && !twine) {
				round.phase = (6.2831853f * static_cast<float>(i)) /
				              static_cast<float>(rounds);
			}

			if (twine) {
				const float share = (i == 0) ?
					Twining::ShareA() :
					(1.0f - Twining::ShareA());
				round.mass = base.mass * share;
				const float sizeShare = std::cbrt(share);
				round.radius *= sizeShare;
				round.packedRadius *= sizeShare;
				round.fullRadius *= sizeShare;
				round.twineId = Twining::AllocId();
				round.charge = Construct::Make(
					Construct::LastCost() * share,
					round.mass);
			} else {
				round.charge = Construct::Make(
					Construct::LastCost() / static_cast<float>(rounds),
					round.mass);
			}
			round.temperatureC = InitialTemperature(round.charge.material);
			bool captured = false;
			if (!twine && Orbit::Wanted() && !round.motionOrbit) {
				Orbit::Seed seed;
				seed.caster = a_caster;
				seed.spell = a_spell;
				seed.payloads = a_payloads;
				seed.pos = round.pos;
				seed.dir = round.dir;
				seed.mass = round.mass;
				seed.speed = round.speed;
				seed.hitRadius = round.radius;
				seed.remaining = round.remaining;
				captured = Orbit::Capture(seed);
			}
			if (!captured) {
				if (ChargedRunes::Active()) {
					round.runeId = ChargedRunes::AllocId();
					ChargedRunes::Attach(round.runeId, round.pos);
				}
				if (Hydra::Active()) {
					round.hydraGen = 1;
				}
				if (ClusterBomb::Active()) {
					round.clusterBombGen = 1;
				}
				if (Piercing::Active()) {
					round.piercing = true;
					round.contactsLeft = std::max(
						round.contactsLeft,
						Piercing::MultiHitCap());
				}
				if (Shadowphase::Active()) {
					round.phaseId = Shadowphase::AllocId();
					Shadowphase::Attach(round.phaseId);
				}
				if (Forking::Active()) {
					round.forkingGen = 1;
				}
				if (Splitter::Active()) {
					round.splitterGen = 1;
				}
				if (Seeking::Wanted()) {
					round.seeking = true;
					round.seek.turnMul = Seeking::TurnMulNow();
				}
				if (!round.motionOrbit &&
				    (round.charge.grenade || LobbingGrenade::Active())) {
					(void)LobbingGrenade::Launch(round.dir, round.speed, round.grenade, false);
				}
				if (round.charge.spirally || round.motionSpirally || round.motionSpiral) {
					const float phase = (rounds > 1) ?
						(6.2831853f * static_cast<float>(i) / static_cast<float>(rounds)) :
						0.0f;
					Spirally::Begin(round.helix, round.pos, round.dir, phase);
					if (round.motionSpirally) {
						round.charge.spirally = true;
					}
				}
				round.canWrap = WarpStrike::Armed();
				SpawnQueue().push_back(std::move(round));
			}
		}

		if (twine && SpawnQueue().size() >= 2) {
			auto& strandB = SpawnQueue()[SpawnQueue().size() - 1];
			auto& strandA = SpawnQueue()[SpawnQueue().size() - 2];
			if (strandA.twineId && strandB.twineId) {
				const float fatten = std::sqrt(static_cast<float>(emitters));
				Twining::Bind(
					strandA.twineId,
					strandB.twineId,
					strandA.pos,
					strandA.dir,
					fatten);
				const float shareA = Twining::ShareA();
				const float pe =
					std::max(strandA.charge.potential, strandB.charge.potential) *
					static_cast<float>(emitters);
				strandA.charge.potential = pe * shareA;
				strandB.charge.potential = pe * (1.0f - shareA);
			}
		}

		if (base.shape == Shape::kShatter) {
			Audio::Play("shardball_spawn", base.pos, false);
		}

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Flight] launched {} {} round(s): m {:.0f}, v {:.0f}u/s, E {:.0f} each.",
				rounds,
				NameOf(base.shape),
				base.mass,
				base.speed,
				Energy(base));
		}
		return true;
	}

	bool ForkHeads(
		RE::Actor*                        a_caster,
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		const RE::NiPoint3&               a_dir,
		float                             a_arcane,
		float                             a_potential,
		float                             a_durability,
		std::uint32_t                    a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                    a_parentGeneration,
		bool                              a_seeking)
	{
		if (!a_caster || !Hydra::CanGrow(a_parentGeneration)) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.FlightEnabled()) {
			return false;
		}
		const auto heads = Hydra::HeadCount();
		const auto cap = std::min(cfg.FlightMaxInFlight(), Hydra::MaxLiveHeads());
		if (LiveCount() + heads > cap) {
			return false;
		}

		Round proto;
		proto.caster = a_caster->GetFormID();
		proto.spell = a_spell ? a_spell->GetFormID() : 0;
		proto.payloads = a_payloads;
		if (a_spell) {
			StampTravel(proto, a_spell, a_payloads);
		} else {
			proto.shape = Shape::kPierce;
			proto.contactPierce = true;
		}
		if (proto.shape == Shape::kCluster) {
			proto.shape = Shape::kPierce;
		}
		if (proto.shape == Shape::kShatter) {
			proto.splitsLeft = 1;
			proto.contactsLeft = std::max<std::uint32_t>(1, cfg.FlightBounces());
		} else {
			proto.splitsLeft = 0;
			proto.contactsLeft = 1;
		}
		const float strength = Hydra::HeadStrength();
		proto.mass = HydraGrowth::HeadMass(a_mass, strength);
		if (!(proto.mass > 0.f) || !std::isfinite(proto.mass)) return false;
		proto.speed = std::max(cfg.FlightMinSpeed() * 2.0f, a_speed * std::sqrt(strength));
		proto.radius = HydraGrowth::HeadRadius(a_radius, proto.mass, a_mass, 1.f, 1.f);
		proto.fullRadius = proto.radius;
		proto.packedRadius = proto.radius;
		proto.remaining = std::max(0.15f, a_remaining * strength);
		proto.pos = a_pos;
		auto dir = a_dir;
		if (dir.Unitize() <= 0.0f) {
			dir = AimFrom(a_caster, a_pos);
		}
		proto.dir = dir;
		proto.exitDir = dir;
		proto.packedDir = dir;
		proto.center = a_pos + dir * (proto.radius * 2.0f);
		proto.pos = proto.center;
		proto.hydraGen = a_parentGeneration + 1;
		proto.seeking = a_seeking;
		proto.charge.arcane = std::max(0.0f, a_arcane) * strength;
		proto.charge.potential = std::max(0.0f, a_potential) * strength;
		proto.charge.durability = std::max(0.0f, a_durability) * strength;
		proto.charge.maxDurability = proto.charge.durability;
		proto.charge.material = a_material;
		proto.temperatureC = InitialTemperature(a_material);
		if (Hydra::SpawnPattern() == Hydra::Pattern::Chain &&
		    proto.shape != Shape::kShatter) {
			proto.shape = Shape::kHoming;
			proto.motionHoming = true;
		}

		std::vector<RE::NiPoint3> dirs;
		Hydra::FillHeadDirs(
			a_caster,
			a_pos,
			proto.dir,
			heads,
			Hydra::SpawnPattern(),
			dirs);

		if (dirs.empty() || !Hydra::PayFlightGrow(a_caster, a_arcane,
				static_cast<std::uint32_t>(dirs.size()), a_parentGeneration, proto.mass)) {
			return false;
		}
		std::uint32_t spawned = 0;
		std::uint32_t index = 0;
		for (const auto& fan : dirs) {
			if (LiveCount() >= cap) {
				break;
			}
			Round child = proto;
			auto heading = fan;
			if (heading.Unitize() <= 0.0f) {
				heading = proto.dir;
			}
			const auto mut = Hydra::MutateHead(
				proto.charge.material,
				index,
				a_parentGeneration);
			child.speed = std::max(cfg.FlightMinSpeed() * 2.0f, proto.speed * mut.speedMul);
						child.charge.durability *= mut.durabilityMul;
			child.charge.maxDurability = child.charge.durability;
			if (mut.material) {
				child.charge.material = mut.material;
			}
			child.temperatureC = InitialTemperature(child.charge.material);
			child.radius = HydraGrowth::HeadRadius(a_radius, child.mass, a_mass,
				FLP::Catalog::Density(a_material), FLP::Catalog::Density(child.charge.material)) * mut.radiusMul;
			child.fullRadius = child.radius;
			child.packedRadius = child.radius;
			if (mut.seek && child.shape != Shape::kShatter) {
				child.shape = Shape::kHoming;
				child.motionHoming = true;
			}
			child.dir = heading;
			child.exitDir = heading;
			child.packedDir = heading;
			child.pos = a_pos + heading * (child.radius * 2.0f);
			child.center = child.pos;
			BuildFrame(child.dir, child.axisU, child.axisV);
			child.canWrap = false;
			SpawnQueue().push_back(std::move(child));
			Hydra::Crackle(SpawnQueue().back().pos, heading, SpawnQueue().back().charge.material);
			++spawned;
			++index;
		}

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Flight] hydra gen {} -> {} heads at {:.0f}u/s.",
				a_parentGeneration,
				spawned,
				proto.speed);
		}
		return spawned > 0;
	}

	bool SplitClusterBomb(
		RE::Actor*                        a_caster,
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		const RE::NiPoint3&               a_dir,
		float                             a_arcane,
		float                             a_potential,
		float                             a_durability,
		std::uint32_t                    a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                    a_parentGeneration,
		bool                              a_seeking)
	{
		if (!a_caster || !ClusterBomb::CanSplit(a_parentGeneration)) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.FlightEnabled()) {
			return false;
		}
		const auto subs = ClusterBomb::SubCount();
		const auto cap = std::min(cfg.FlightMaxInFlight(), ClusterBomb::MaxLiveSubs());
		if (LiveCount() + subs > cap) {
			return false;
		}

		const float n = static_cast<float>(std::max(subs, 1u));
		const float speedShare = 1.0f / std::sqrt(n);
		const float even = 1.0f / n;
		const float strength = std::min(even, ClusterBomb::SubStrength());
		const float kick = ClusterBomb::ScatterImpulse() * 0.05f;

		Round proto;
		proto.caster = a_caster->GetFormID();
		proto.spell = a_spell ? a_spell->GetFormID() : 0;
		proto.payloads = a_payloads;
		if (a_spell) {
			StampTravel(proto, a_spell, a_payloads);
		} else {
			proto.shape = Shape::kPierce;
			proto.contactPierce = true;
		}
		if (proto.shape == Shape::kCluster || proto.shape == Shape::kShatter) {
			proto.shape = Shape::kPierce;
		}
		proto.splitsLeft = 0;
		proto.contactsLeft = 1;
		proto.mass = a_mass / n;
		proto.speed = std::max(cfg.FlightMinSpeed() * 2.0f, a_speed * speedShare + kick);
		proto.radius = MaterialConservation::FragmentRadius(a_radius, static_cast<unsigned>(n));
		proto.fullRadius = proto.radius;
		proto.packedRadius = proto.radius;
		proto.remaining = std::max(0.15f, a_remaining * even);
		proto.pos = a_pos;
		auto dir = a_dir;
		if (dir.Unitize() <= 0.0f) {
			dir = AimFrom(a_caster, a_pos);
		}
		proto.dir = dir;
		proto.exitDir = dir;
		proto.packedDir = dir;
		proto.center = a_pos + dir * (proto.radius * 2.0f);
		proto.pos = proto.center;
		proto.hydraGen = 0;
		proto.clusterBombGen = a_parentGeneration + 1;
		proto.seeking = a_seeking;
		proto.charge.arcane = std::max(0.0f, a_arcane) * strength;
		proto.charge.potential = std::max(0.0f, a_potential) * strength;
		proto.charge.durability = std::max(0.0f, a_durability) * strength;
		proto.charge.maxDurability = proto.charge.durability;
		proto.charge.material = a_material;
		proto.temperatureC = InitialTemperature(a_material);
		if (ClusterBomb::SpawnPattern() == ClusterBomb::Pattern::Seek) {
			proto.shape = Shape::kHoming;
			proto.motionHoming = true;
		}

		std::vector<RE::NiPoint3> dirs;
		ClusterBomb::FillSubDirs(
			a_caster,
			a_pos,
			proto.dir,
			subs,
			ClusterBomb::SpawnPattern(),
			dirs);

		const auto first = SpawnQueue().size();
		std::uint32_t spawned = 0;
		for (const auto& fan : dirs) {
			if (LiveCount() >= cap) {
				break;
			}
			Round child = proto;
			auto heading = fan;
			if (heading.Unitize() <= 0.0f) {
				heading = proto.dir;
			}
			child.dir = heading;
			child.exitDir = heading;
			child.packedDir = heading;
			child.pos = a_pos + heading * (child.radius * 2.0f);
			child.center = child.pos;
			BuildFrame(child.dir, child.axisU, child.axisV);
			child.canWrap = false;
			SpawnQueue().push_back(std::move(child));
			++spawned;
		}

		ConserveBirths(SpawnQueue(), first, a_mass, a_radius, proto.dir, a_speed, a_pos);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Flight] clusterbomb gen {} -> {} subs at {:.0f}u/s (divide).",
				a_parentGeneration,
				spawned,
				proto.speed);
		}
		return spawned > 0;
	}

	bool SplitForking(
		RE::Actor*                        a_caster,
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		const RE::NiPoint3&               a_dir,
		float                             a_arcane,
		float                             a_potential,
		float                             a_durability,
		std::uint32_t                    a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                    a_parentGeneration,
		bool                              a_piercing,
		bool                              a_seeking)
	{
		if (!a_caster || !Forking::CanSplit(a_parentGeneration)) {
			return false;
		}
		const auto twineParent = Twining::ConsumeInherit();
		const auto& cfg = Config::Get();
		if (!cfg.FlightEnabled()) {
			return false;
		}
		const auto heads = Forking::HeadCount();
		const auto cap = std::min(cfg.FlightMaxInFlight(), Forking::MaxLiveHeads());
		if (LiveCount() + heads > cap) {
			return false;
		}

		const float n = static_cast<float>(std::max(heads, 1u));
		const float speedShare = 1.0f / std::sqrt(n);
		const float even = Forking::EnergyRetention() / n;
		const float strength = std::min(even, Forking::HeadStrength());

		Round proto;
		proto.caster = a_caster->GetFormID();
		proto.spell = a_spell ? a_spell->GetFormID() : 0;
		proto.payloads = a_payloads;
		if (a_spell) {
			StampTravel(proto, a_spell, a_payloads);
		} else {
			proto.shape = Shape::kPierce;
			proto.contactPierce = true;
		}
		if (proto.shape == Shape::kCluster || proto.shape == Shape::kShatter) {
			proto.shape = Shape::kPierce;
		}
		proto.splitsLeft = 0;
		proto.contactsLeft = a_piercing ? std::max(1u, Piercing::MultiHitCap()) : 1;
		proto.piercing = a_piercing;
		proto.seeking = a_seeking;
		proto.mass = a_mass / n;
		proto.speed = std::max(cfg.FlightMinSpeed() * 2.0f, a_speed * speedShare);
		proto.radius = MaterialConservation::FragmentRadius(a_radius, static_cast<unsigned>(n));
		proto.fullRadius = proto.radius;
		proto.packedRadius = proto.radius;
		proto.remaining = std::max(0.15f, a_remaining * even);
		proto.pos = a_pos;
		auto dir = a_dir;
		if (dir.Unitize() <= 0.0f) {
			dir = AimFrom(a_caster, a_pos);
		}
		proto.dir = dir;
		proto.exitDir = dir;
		proto.packedDir = dir;
		proto.center = a_pos + dir * (proto.radius * 2.0f);
		proto.pos = proto.center;
		proto.hydraGen = 0;
		proto.clusterBombGen = 0;
		proto.forkingGen = a_parentGeneration + 1;
		proto.charge.arcane = std::max(0.0f, a_arcane) * strength;
		proto.charge.potential = std::max(0.0f, a_potential) * strength;
		proto.charge.durability = std::max(0.0f, a_durability) * strength;
		proto.charge.maxDurability = proto.charge.durability;
		proto.charge.material = a_material;
		proto.temperatureC = InitialTemperature(a_material);
		if (Forking::SpawnPattern() == Forking::Pattern::Seek) {
			proto.shape = Shape::kHoming;
			proto.motionHoming = true;
		}

		std::vector<RE::NiPoint3> dirs;
		Forking::FillHeadDirs(
			a_caster,
			a_pos,
			proto.dir,
			heads,
			Forking::SpawnPattern(),
			dirs);

		const auto first = SpawnQueue().size();
		std::uint32_t spawned = 0;
		for (const auto& fan : dirs) {
			if (LiveCount() >= cap) {
				break;
			}
			Round child = proto;
			auto heading = fan;
			if (heading.Unitize() <= 0.0f) {
				heading = proto.dir;
			}
			child.dir = heading;
			child.exitDir = heading;
			child.packedDir = heading;
			child.pos = a_pos + heading * (child.radius * 2.0f);
			child.center = child.pos;
			BuildFrame(child.dir, child.axisU, child.axisV);
			child.canWrap = false;
			SpawnQueue().push_back(std::move(child));
			++spawned;
		}

		ConserveBirths(SpawnQueue(), first, a_mass, a_radius, proto.dir, a_speed, a_pos);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Flight] forking gen {} -> {} heads at {:.0f}u/s (divide).",
				a_parentGeneration,
				spawned,
				proto.speed);
		}
		InheritTwineVolley(spawned, twineParent);
		return spawned > 0;
	}

	bool SplitSplitter(
		RE::Actor*                        a_caster,
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		const RE::NiPoint3&               a_dir,
		float                             a_arcane,
		float                             a_potential,
		float                             a_durability,
		std::uint32_t                     a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                     a_parentGeneration,
		bool                              a_piercing,
		bool                              a_seeking)
	{
		if (!a_caster || !Splitter::CanSplit(a_parentGeneration)) {
			return false;
		}
		const auto twineParent = Twining::ConsumeInherit();
		const auto& cfg = Config::Get();
		if (!cfg.FlightEnabled()) {
			return false;
		}
		const auto heads = Splitter::SplitCount();
		const auto cap = std::min(cfg.FlightMaxInFlight(), Splitter::MaxLiveChildren());
		if (LiveCount() + heads > cap) {
			return false;
		}

		const float n = static_cast<float>(std::max(heads, 1u));
		const float even = 1.0f / n;
		const float strength = std::min(even, Splitter::EnergyShare());
		const float speedShare = Splitter::VelocityRetention();

		Round proto;
		proto.caster = a_caster->GetFormID();
		proto.spell = a_spell ? a_spell->GetFormID() : 0;
		proto.payloads = a_payloads;
		if (a_spell) {
			StampTravel(proto, a_spell, a_payloads);
		} else {
			proto.shape = Shape::kPierce;
			proto.contactPierce = true;
		}
		if (proto.shape == Shape::kCluster || proto.shape == Shape::kShatter) {
			proto.shape = Shape::kPierce;
		}
		proto.splitsLeft = 0;
		proto.contactsLeft = a_piercing ? std::max(1u, Piercing::MultiHitCap()) : 1;
		proto.piercing = a_piercing;
		proto.seeking = a_seeking;
		proto.mass = a_mass / n;
		proto.speed = std::max(cfg.FlightMinSpeed() * 2.0f, a_speed * speedShare);
		proto.radius = MaterialConservation::FragmentRadius(a_radius, static_cast<unsigned>(n));
		proto.fullRadius = proto.radius;
		proto.packedRadius = proto.radius;
		proto.remaining = std::max(0.15f, a_remaining * even);
		proto.pos = a_pos;
		auto dir = a_dir;
		if (dir.Unitize() <= 0.0f) {
			dir = AimFrom(a_caster, a_pos);
		}
		proto.dir = dir;
		proto.exitDir = dir;
		proto.packedDir = dir;
		proto.center = a_pos + dir * (proto.radius * 2.0f);
		proto.pos = proto.center;
		proto.hydraGen = 0;
		proto.clusterBombGen = 0;
		proto.forkingGen = 0;
		proto.splitterGen = a_parentGeneration + 1;
		proto.charge.arcane = std::max(0.0f, a_arcane) * strength;
		proto.charge.potential = std::max(0.0f, a_potential) * strength;
		proto.charge.durability = std::max(0.0f, a_durability) * strength;
		proto.charge.maxDurability = proto.charge.durability;
		proto.charge.material = a_material;
		proto.temperatureC = InitialTemperature(a_material);
		if (Splitter::SpawnPattern() == Splitter::Pattern::Seek) {
			proto.shape = Shape::kHoming;
			proto.motionHoming = true;
		}

		std::vector<RE::NiPoint3> dirs;
		Splitter::FillChildDirs(
			a_caster,
			a_pos,
			proto.dir,
			heads,
			Splitter::SpawnPattern(),
			dirs);

		const auto first = SpawnQueue().size();
		std::uint32_t spawned = 0;
		for (const auto& fan : dirs) {
			if (LiveCount() >= cap) {
				break;
			}
			Round child = proto;
			auto heading = fan;
			if (heading.Unitize() <= 0.0f) {
				heading = proto.dir;
			}
			child.dir = heading;
			child.exitDir = heading;
			child.packedDir = heading;
			child.pos = a_pos + heading * (child.radius * 2.0f);
			child.center = child.pos;
			BuildFrame(child.dir, child.axisU, child.axisV);
			child.canWrap = false;
			SpawnQueue().push_back(std::move(child));
			++spawned;
		}

		ConserveBirths(SpawnQueue(), first, a_mass, a_radius, proto.dir, a_speed, a_pos);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Flight] splitter gen {} -> {} cleaved children at {:.0f}u/s (1/N mitosis).",
				a_parentGeneration,
				spawned,
				proto.speed);
		}
		InheritTwineVolley(spawned, twineParent);
		return spawned > 0;
	}

	std::size_t BirthMark()
	{
		return SpawnQueue().size();
	}

	void InheritNativeHeat(std::size_t a_first, float a_temperatureC)
	{
		auto& births = SpawnQueue();
		for (std::size_t i = a_first; i < births.size(); ++i) {
			births[i].temperatureC = a_temperatureC;
		}
	}

	void InheritSplitRune(RE::TESFormID a_parent, std::size_t a_first, const RE::NiPoint3& a_pos)
	{
		if (!a_parent || !ChargedRunes::Has(a_parent)) return;
		auto& births = SpawnQueue();
		if (a_first >= births.size()) return;
		const auto count = births.size() - a_first;
		if (count < 2) return;
		const auto ids = ChargedRunes::OnSplit(a_parent, static_cast<std::uint32_t>(count), a_pos);
		for (std::size_t i = 0; i < ids.size(); ++i) {
			births[a_first + i].runeId = ids[i];
			ChargedRunes::SetPosition(ids[i], births[a_first + i].pos);
		}
	}

	void Update(float a_seconds)
	{
		if (g_pendingBirths || g_rounds.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto&        cfg = Config::Get();
		float              tickMax = 0.0f;
		std::vector<Round> spawned;
		struct BirthScope { ~BirthScope() { g_pendingBirths = nullptr; } } scope;
		g_pendingBirths = &spawned;

		// Snapshot before moving anything so the draft is independent of iteration order.
		for (const auto& body : g_rounds)
			Air::Draft(body.pos, body.radius, body.temperatureC);

		for (auto it = g_rounds.begin(); it != g_rounds.end();) {
			auto& round = *it;

			const float dt = round.motionOrbit ?
				a_seconds :
				a_seconds * SlowTime::ScaleAt(round.pos);

			round.elapsed += dt;
			round.remaining -= dt;
			Construct::TickLife(round.charge, dt, std::max(round.remaining, 0.0f));
			if (round.runeId) {
				ChargedRunes::SetPosition(round.runeId, round.pos);
			}
			if (round.remaining <= 0.0f) {
				auto* caster = round.caster ? RE::TESForm::LookupByID<RE::Actor>(round.caster) : nullptr;
				ConvertLeftover(round, caster, false);
				DropRoundAttachments(round);
				it = g_rounds.erase(it);
				continue;
			}

			auto* caster = RE::TESForm::LookupByID<RE::Actor>(round.caster);
			if (!caster) {
				ConvertLeftover(round, nullptr, false);
				DropRoundAttachments(round);
				it = g_rounds.erase(it);
				continue;
			}

			for (auto& entry : round.immune) {
				entry.remaining -= a_seconds;
			}

			TickThermal(round, dt);

			// Air drag. This is what makes range cost damage on every thrown
			// shape at once: energy is v-squared, so a round that has lost a
			// third of its speed has lost more than half its punch.
			//
			// An orbiting round is exempt because it is held on its circle by
			// the emitter rather than coasting. Letting drag bleed it would
			// make the ring quietly stop hurting halfway through its lifetime,
			// which reads as the spell breaking rather than as physics.
			if (!round.motionOrbit) {
				const float areaMass = MaterialConservation::DragAreaMassRatio(
					round.radius, round.mass, cfg.FlightRadius(), cfg.FlightMass());
				const float retain = std::exp(-PlanetContext::Drag(cfg.FlightDrag()) * areaMass * dt);
				round.speed *= retain;
				// Relax toward moving air with the same drag coefficient. Keep
				// constrained twine paths and orbit motion under their own controllers.
				if (!round.twineId && retain < 1.f) {
					const auto flow = Air::Flow(round.pos);
					if (flow.SqrLength() > 0.f) {
						auto v = round.dir * round.speed + flow * (70.f * (1.f - retain));
						const float speed = v.Unitize();
						if (speed > 0.f) round.dir = v;
						round.speed = speed;
					}
				}
			}
			if (Storm::Encloses(round.pos)) {
				round.speed *= Storm::ProjectileSlow(round.pos);
			}

			const auto  from = round.pos;
			const float fuel = Travel::ChargeMul(round.charge.arcane, round.mass);
			const bool  twined = round.twineId != 0;
			const bool  twineLeader = twined && Twining::IsLeader(round.twineId);

			if (twined && twineLeader) {
				round.pos = round.center;
			}

			if ((!twined || twineLeader) && round.seeking) {
				(void)Seeking::Tick(
					caster,
					round.pos,
					round.dir,
					round.speed,
					dt,
					round.seek,
					&round.charge.arcane);
			} else if ((!twined || twineLeader) && round.motionHoming) {
				(void)Travel::Steer(
					caster,
					round.pos,
					round.dir,
					dt,
					cfg.FlightHomingTurnRate(),
					cfg.FlightHomingRange(),
					cfg.FlightLaunchHeight(),
					fuel,
					&round.charge.arcane);
			}

			if ((!twined || twineLeader) &&
			    !round.motionOrbit &&
			    LobbingGrenade::OwnsGravity(round.grenade)) {
				if (LobbingGrenade::Tick(
						caster,
						round.pos,
						round.dir,
						round.speed,
						dt,
						round.grenade)) {
					ConvertLeftover(round, caster, false);
					DropRoundAttachments(round);
					it = g_rounds.erase(it);
					continue;
				}
			}

			if (round.motionOrbit && (!twined || twineLeader)) {
				Travel::Orbit(
					caster,
					round.pos,
					round.dir,
					round.speed,
					dt,
					cfg.FlightOrbitRadius(),
					cfg.FlightOrbitRate(),
					cfg.FlightLaunchHeight(),
					fuel);
			}

			if (twined) {
				if (twineLeader) {
					if (round.charge.spirally || round.motionSpirally || round.motionSpiral) {
						const float rps = (round.charge.spirally || round.motionSpirally) ?
							cfg.SpirallySpinRate() :
							cfg.FlightSpiralRate();
						const float rad = (round.charge.spirally || round.motionSpirally) ?
							cfg.SpirallyRadius() :
							cfg.FlightSpiralRadius();
						Travel::Spin(
							round.dir,
							round.helix,
							dt,
							rps,
							rad,
							fuel,
							&round.charge.arcane,
							round.charge.wild);
					}
					// Twining's ForwardSpeed band is a clamp overlay, held every
					// tick, not only at spawn: kicks and splits must not push a
					// braid out of it.
					round.speed = std::clamp(round.speed, kTwineSpeedMin, kTwineSpeedMax);
					Travel::Step(round.pos, round.dir, round.speed, dt);
					round.center = round.pos;
				}
				const auto off = Twining::Tick(
					round.twineId, round.center, round.dir, dt);
				round.pos = round.center + off;
			} else if (round.charge.spirally || round.motionSpirally) {
				const float helixStep = Spirally::Tick(
					caster,
					round.pos,
					round.dir,
					round.speed,
					dt,
					round.helix,
					&round.charge.arcane,
					round.mass,
					round.charge.wild);
				// A Mini Twister riding the helix drops small columns along it.
				MiniTwister::TrailAlong(caster, round.payloads, round.pos, helixStep, round.twisterTrail, round.charge.arcane);
			} else {
				if (round.motionSpiral) {
					Travel::Spin(
						round.dir,
						round.helix,
						dt,
						cfg.FlightSpiralRate(),
						cfg.FlightSpiralRadius(),
						fuel,
						&round.charge.arcane,
						round.charge.wild);
				}
				Travel::Step(round.pos, round.dir, round.speed, dt);
			}
			if (!round.motionOrbit) {
				RE::NiPoint3 contact{};
				if (round.impactTicket && DimRift::IntakeContact(caster, from, round.pos, contact)) {
					Triggers::RememberHit(contact);
					const bool fired = Spells::NotifyPellet(round.impactTicket, caster);
					round.impactTicket = 0;
					if (fired) {
						DropRoundAttachments(round);
						it = g_rounds.erase(it);
						continue;
					}
				}
				(void)DimRift::Warp(round.pos, round.dir, round.speed, round.mass, dt);
			}
			if (round.charge.gravityMatrix) {
				GravityMatrix::Follow(
					caster,
					round.pos,
					round.charge.arcane,
					round.charge.potential,
					round.charge.material,
					round.charge.gravityVolley);
			}
			VisualFx::Trail(round.pos, round.dir, round.charge.material);
			if (TryForkMidair(round, caster)) {
				DropRoundAttachments(round);
				it = g_rounds.erase(it);
				continue;
			}
			if (TrySplitterMidair(round, caster)) {
				DropRoundAttachments(round);
				it = g_rounds.erase(it);
				continue;
			}

			const float stepped = from.GetDistance(round.pos);
			round.travelled += stepped;
			tickMax = std::max(tickMax, stepped);

			if (round.canWrap && !round.hasWrapped && !round.motionOrbit) {
				auto vel = round.dir * round.speed;
				const auto out = WarpStrike::Evaluate(
					caster,
					nullptr,
					round.pos,
					vel,
					round.travelled,
					round.hasWrapped);
				if (out.kind == WarpStrike::Kind::Detonate) {
					ConvertLeftover(round, caster, false);
					DropRoundAttachments(round);
					it = g_rounds.erase(it);
					continue;
				}
				if (out.kind == WarpStrike::Kind::Wrapped) {
					WarpStrike::Commit(WarpStrike::OwnerOf(caster), round.pos, out.exit);
					round.pos = out.exit;
					round.center = out.exit;
					round.dir = out.dir;
					round.hasWrapped = true;
					round.canWrap = false;
				}
			}

			if (round.phaseId) {
				if (!Shadowphase::Tick(round.phaseId, dt, round.pos, round.dir, stepped)) {
					ConvertLeftover(round, caster, false);
					DropRoundAttachments(round);
					it = g_rounds.erase(it);
					continue;
				}
			}

			if (!round.motionOrbit) {
				float contact = round.fullRadius > 1e-3f ? round.fullRadius : round.radius;
				if (round.chamber) {
					const float t = Chamber::Grow01(round.travelled, round.growDistance);
					contact = Chamber::Lerp(round.packedRadius, round.fullRadius, t);
					if (!round.motionHoming) {
						auto opened = round.packedDir +
							((round.exitDir - round.packedDir) * t);
						if (opened.Unitize() > 0.0f) {
							round.dir = opened;
							BuildFrame(round.dir, round.axisU, round.axisV);
						}
					}
				}
				if (round.lifeScale > 1.001f && round.lifeSpan > 0.01f) {
					const float lifeT = Chamber::Grow01(round.elapsed, round.lifeSpan);
					contact *= Chamber::Lerp(1.0f, round.lifeScale, lifeT);
				}
				round.radius = contact;
			}

			if (!round.motionOrbit && LobbingGrenade::OwnsGravity(round.grenade)) {
				const float drop = LobbingGrenade::FloorDrop();
				if (round.pos.z <= round.spawnZ - drop) {
					if (!LobbingGrenade::OnHit(round.dir, round.speed, round.grenade)) {
						round.pos.z = round.spawnZ - drop + 6.0f;
					} else {
						const float leftover = round.charge.potential + Energy(round);
						if (!Groundburst::TryBurst(
								caster, round.pos, &round.charge, leftover, true)) {
							ConvertLeftover(round, caster, false);
						} else {
							round.charge = {};
						}
						DropRoundAttachments(round);
						it = g_rounds.erase(it);
						continue;
					}
				}
			}

			// Sweep the whole step, not just where it ended up.
			const auto midpoint = from + ((round.pos - from) * 0.5f);
			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				midpoint,
				round.radius + (stepped * 0.5f),
				cfg.FlightHurtsCaster() ? nullptr : caster);

			// Orbit is the one shape that is not spent by contact, so it hits
			// everything it swept this frame and keeps going.
			if (round.motionOrbit) {
				bool splitConsumed = false;
				for (auto* victim : nearby) {
					if (!victim || IsImmune(round, victim->GetFormID())) {
						continue;
					}
					const auto hit = ClosestOnSegment(victim->GetPosition(), from, round.pos);
					if (hit.distance <= round.radius) {
						if (round.phaseId && !Shadowphase::AllowsHit(round.phaseId, victim)) {
							continue;
						}
						if (Strike(round, caster, victim)) { splitConsumed = true; break; }
					}
				}
				if (splitConsumed) {
					DropRoundAttachments(round);
					it = g_rounds.erase(it);
					continue;
				}
				++it;
				continue;
			}

			// Whichever body it reached first along the step.
			RE::Actor* struck = nullptr;
			float      first = 2.0f;
			for (auto* victim : nearby) {
				if (!victim || IsImmune(round, victim->GetFormID())) {
					continue;
				}
				const auto hit = ClosestOnSegment(victim->GetPosition(), from, round.pos);
				if (hit.distance <= round.radius && hit.along < first) {
					first = hit.along;
					struck = victim;
				}
			}

			if (struck) {
				// Wind back to the moment of contact so a fracture or a
				// ricochet happens where the round met the body rather than
				// wherever the step happened to end.
				round.pos = from + ((round.pos - from) * first);
				if (round.phaseId && !Shadowphase::AllowsHit(round.phaseId, struck)) {
					MakeImmune(round, struck->GetFormID(), cfg.FlightHitCooldown());
					++it;
					continue;
				}
				const bool piercingShot = round.piercing;
				const bool allyGhost = piercingShot && caster &&
					!Piercing::MayHitAlly(caster, struck);
				// Shatter owns its own contact: a bounce while coherent still
				// Strikes; a snap must not, or the parent would bank 1/2mv^2
				// and then divide the same energy among fragments.
				if (round.shape != Shape::kShatter && !allyGhost) {
					if (Strike(round, caster, struck)) {
						DropRoundAttachments(round);
						it = g_rounds.erase(it);
						continue;
					}
				}

				bool spent = true;
				if (allyGhost) {
					MakeImmune(round, struck->GetFormID(), cfg.FlightHitCooldown());
					const auto after = Piercing::ConsumeHit(
						caster,
						struck,
						round.pierceHits,
						round.speed,
						&round.charge.potential,
						round.pos,
						round.dir);
					spent = after == Piercing::After::Stop;
				} else if (piercingShot &&
				           round.shape != Shape::kShatter &&
				           round.shape != Shape::kCluster) {
					const auto after = Piercing::ConsumeHit(
						caster,
						struck,
						round.pierceHits,
						round.speed,
						&round.charge.potential,
						round.pos,
						round.dir);
					spent = after == Piercing::After::Stop;
					if (after == Piercing::After::Ricochet) {
						spent = !SeekBounce(round, caster);
					}
				} else {
				if (round.condBounceLeft > 0 && StaticMark::Has(struck)) {
					--round.condBounceLeft;
					round.speed *= std::clamp(cfg.FlightRestitution(), 0.0f, 1.0f);
					spent = !SeekBounce(round, caster);
				} else {
				switch (round.shape) {
				case Shape::kPierce:
					// Punching through costs momentum, so a pierce round fades
					// as it penetrates instead of clearing a whole line for
					// the price of one hit.
					round.speed *= std::clamp(1.0f - cfg.FlightPierceLoss(), 0.0f, 1.0f);
					spent = --round.contactsLeft == 0;
					break;

				case Shape::kBounce:
					round.speed *= std::clamp(cfg.FlightRestitution(), 0.0f, 1.0f);
					spent = (--round.contactsLeft == 0) || !SeekBounce(round, caster);
					break;

				case Shape::kShatter: {
					const bool friendly = caster && !struck->IsHostileToActor(caster) &&
					                      !cfg.FlightHurtsCaster();
					if (friendly) {
						round.charge = {};
						spent = true;
						break;
					}
					const float energy = Energy(round);
					const float stress = energy * cfg.FlightShatterStress();
					const float snapAt = round.charge.maxDurability * cfg.FlightShatterSnap();
					const bool  snapped = Construct::Stress(round.charge, stress) ||
					                     (snapAt > 0.0f && stress >= snapAt);
					if (snapped && round.splitsLeft > 0) {
						round.splitsLeft = 0;
						const auto n = std::max<std::uint32_t>(2, cfg.FlightShatterFragments());
						const float pen = std::min(
							cfg.FlightMaxDamage() * 0.25f,
							cfg.FlightShatterPen() * static_cast<float>(n));
						Kinetics::ApplyDamage(struck, pen);
						const float shove = std::clamp(
							energy * cfg.FlightEnergyToShove(),
							1.0f,
							20.0f);
						(void)Motion::Shove(caster, struck, shove);
						Kinetics::Track(struck, caster);
						auto* spell = round.spell ?
							RE::TESForm::LookupByID<RE::SpellItem>(round.spell) :
							nullptr;
						if (caster && struck->IsHostileToActor(caster)) {
							if (spell) {
								(void)VmBridge::CastSpell(caster, spell, struck);
							}
							ApplyPayloads(caster, round, struck);
						}
						MakeImmune(round, struck->GetFormID(), cfg.FlightHitCooldown());
						Triggers::RememberHit(round.pos);
						Triggers::ReportImpact();
						Audio::Play("shardball_shatter", round.pos, false);
						Audio::Play("shardball_shard", round.pos, false);
						if (spell) {
							if (const auto hazard = HazardFor(spell)) {
								(void)VmBridge::PlaceHazard(hazard, struck);
							}
						}
						// Ice Splash debris + world FLP react/detach (Shard_*).
						MaterialFx::EmitDebris(round.pos, round.charge.material, 1.45f);
						MaterialFx::HitWorld(
							round.pos,
							round.charge.material,
							round.radius * 3.0f,
							energy);
						MaterialFx::AfterBreak(
							caster,
							round.pos,
							round.charge.material,
							energy,
							1.0f - std::clamp(
								round.charge.maxDurability > 0.0f ?
									round.charge.durability / round.charge.maxDurability :
									0.0f,
								0.0f,
								1.0f));
						Audio::Play("shardball_react", round.pos, false);
						if (round.hydraGen && Hydra::CanGrow(round.hydraGen) &&
						    caster && struck->IsHostileToActor(caster)) {
							(void)Hydra::GrowFlight(
								caster,
								spell,
								round.payloads,
								round.pos,
								round.dir,
								round.charge.arcane,
								round.charge.potential,
								round.charge.durability,
								round.charge.material,
								round.mass,
								round.speed,
								round.radius,
								round.remaining,
								round.hydraGen,
								Hydra::Condition::Break,
								round.seeking);
						}
						bool clustered = false;
						if (round.clusterBombGen &&
						    ClusterBomb::CanSplit(round.clusterBombGen) &&
						    caster) {
							clustered = SplitWithRunes(round, [&] { return ClusterBomb::SplitFlight(
								caster,
								spell,
								round.payloads,
								round.pos,
								round.dir,
								round.charge.arcane,
								round.charge.potential,
								round.charge.durability,
								round.charge.material,
								round.mass,
								round.speed,
								round.radius,
								round.remaining,
								round.clusterBombGen,
								ClusterBomb::Condition::Break,
								round.seeking); });
						}
						bool forked = false;
						if (!clustered && round.forkingGen &&
						    Forking::CanSplit(round.forkingGen) &&
						    caster) {
							const auto forkCond = Forking::Wants(Forking::Condition::Threshold) ?
								Forking::Condition::Threshold :
								Forking::Condition::Impact;
							Twining::NoteInherit(round.twineId);
							forked = SplitWithRunes(round, [&] { return Forking::SplitFlight(
								caster,
								spell,
								round.payloads,
								round.pos,
								round.dir,
								round.charge.arcane,
								round.charge.potential,
								round.charge.durability,
								round.charge.material,
								round.mass,
								round.speed,
								round.radius,
								round.remaining,
								round.forkingGen,
								forkCond,
								round.piercing,
								round.seeking); });
							(void)Twining::ConsumeInherit();
						}
						bool split = false;
						if (!clustered && !forked &&
						    round.splitterGen &&
						    Splitter::CanSplit(round.splitterGen) &&
						    caster) {
							Twining::NoteInherit(round.twineId);
							split = SplitWithRunes(round, [&] { return Splitter::SplitFlight(
								caster,
								spell,
								round.payloads,
								round.pos,
								round.dir,
								round.charge.arcane,
								round.charge.potential,
								round.charge.durability,
								round.charge.material,
								round.mass,
								round.speed,
								round.radius,
								round.remaining,
								round.splitterGen,
								Splitter::Condition::Impact,
								round.piercing || Splitter::ChildPierce(),
								round.seeking || Splitter::ChildSeek()); });
							(void)Twining::ConsumeInherit();
						}
						if (!clustered && !forked && !split) {
							Fracture(round, spawned, n);
						}
						spent = true;
					} else {
						Strike(round, caster, struck);
						Audio::Play("shardball_bounce", round.pos, false);
						round.speed *= std::clamp(cfg.FlightRestitution(), 0.0f, 1.0f);
						spent = (--round.contactsLeft == 0) || !SeekBounce(round, caster);
					}
					break;
				}

				case Shape::kCluster:
					if (round.splitsLeft > 0) {
						round.splitsLeft = 0;
						Fracture(round, spawned, cfg.FlightClusterCount());
					}
					break;

				default:
					break;
				}
				}
				}

				if (spent) {
					const bool kidsTookEnergy =
						round.shape == Shape::kCluster ||
						(round.shape == Shape::kShatter && round.splitsLeft == 0);
					if (kidsTookEnergy) {
						round.charge = {};
					} else {
						ConvertLeftover(round, caster, true);
					}
					DropRoundAttachments(round);
					it = g_rounds.erase(it);
					continue;
				}
			}

			// Orbit is excluded above; everything else is bounded by how far it
			// can fly and by how slow it is allowed to get before it is no
			// longer a projectile.
			if (round.travelled >= PlanetContext::Range(cfg.FlightMaxRange()) || round.speed <= cfg.FlightMinSpeed()) {
				if (cfg.Verbose()) {
					REX::DEBUG(
						"[Flight] {} round spent at {:.0f}u, {:.0f}u/s.",
						NameOf(round.shape),
						round.travelled,
						round.speed);
				}
				ConvertLeftover(round, caster, false);
				DropRoundAttachments(round);
				it = g_rounds.erase(it);
				continue;
			}

			++it;
		}

		g_pendingBirths = nullptr;
		for (auto& child : spawned) {
			if (g_rounds.size() >= cfg.FlightMaxInFlight()) {
				ChargedRunes::Discard(child.runeId);
				continue;
			}
			child.canWrap = false;
			g_rounds.push_back(std::move(child));
		}

		// The parent's path, not the sum of every round, so a burst or a
		// cluster does not make a distance trigger fire N times as fast.
		g_tickTravel += tickMax;
	}

	std::size_t Count()
	{
		return LiveCount();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& round : g_rounds) {
			total += round.charge.potential;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		float taken = 0.0f;
		for (auto& round : g_rounds) {
			taken += Construct::TakePotential(round.charge, a_fraction);
		}
		return taken;
	}

	float DevourNear(const RE::NiPoint3& a_origin, float a_radius)
	{
		if (g_rounds.empty() || a_radius <= 0.0f) {
			return 0.0f;
		}
		const float rangeSq = a_radius * a_radius;
		float taken = 0.0f;
		for (auto it = g_rounds.begin(); it != g_rounds.end();) {
			const auto d = it->pos - a_origin;
			if (d.SqrLength() > rangeSq) {
				++it;
				continue;
			}
			taken += std::max(0.0f, it->charge.arcane) + std::max(0.0f, it->charge.potential);
			it->charge = {};
			DropRoundAttachments(*it);
			it = g_rounds.erase(it);
		}
		return taken;
	}

	void PullToward(
		const RE::NiPoint3& a_origin,
		float               a_radius,
		float               a_impulse,
		float               a_seconds)
	{
		if (g_rounds.empty() || a_radius <= 0.0f || a_impulse <= 0.0f || a_seconds <= 0.0f) {
			return;
		}
		const float rangeSq = a_radius * a_radius;
		for (auto& round : g_rounds) {
			auto to = a_origin - round.pos;
			if (to.SqrLength() > rangeSq || to.Unitize() <= 0.0f) {
				continue;
			}
			const float kick = a_impulse * a_seconds / std::max(8.0f, round.mass);
			auto vel = round.dir * round.speed + to * (kick * 60.0f);
			const float speed = std::sqrt(vel.SqrLength());
			if (speed > 1.0f && vel.Unitize() > 0.0f) {
				round.dir = vel;
				round.speed = std::min(round.speed + kick * 40.0f, speed);
			}
		}
	}

	void Nudge(
		const RE::NiPoint3& a_origin,
		float               a_radius,
		float               a_accel,
		float               a_seconds,
		NudgeKind           a_kind,
		std::uint32_t       a_skipCaster,
		std::uint32_t       a_skipVolley)
	{
		if (g_rounds.empty() || a_radius <= 0.0f || a_seconds <= 0.0f) {
			return;
		}
		const float rangeSq = a_radius * a_radius;
		const auto  up = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
		const bool  skipSiblings = a_skipVolley != 0 && a_skipCaster != 0;
		for (auto& round : g_rounds) {
			if (skipSiblings &&
			    round.caster == a_skipCaster &&
			    round.charge.gravityVolley == a_skipVolley) {
				continue;
			}
			auto to = a_origin - round.pos;
			const float distSq = to.SqrLength();
			if (distSq > rangeSq) {
				continue;
			}
			if (a_kind == NudgeKind::Drag) {
				round.speed *= std::clamp(1.0f - 1.8f * a_seconds, 0.35f, 1.0f);
				continue;
			}
			if (to.Unitize() <= 0.0f) {
				continue;
			}
			const float fall = 1.0f - std::sqrt(distSq) / std::max(a_radius, 1.0f);
			const float kick = a_accel * fall * a_seconds / std::max(8.0f, round.mass);
			RE::NiPoint3 dir = to;
			if (a_kind == NudgeKind::Repel) {
				dir = to * -1.0f;
			} else if (a_kind == NudgeKind::Spin) {
				dir = {
					(to.y * up.z) - (to.z * up.y),
					(to.z * up.x) - (to.x * up.z),
					(to.x * up.y) - (to.y * up.x)
				};
				if (dir.Unitize() <= 0.0f) {
					continue;
				}
				dir = dir + (to * 0.22f);
				if (dir.Unitize() <= 0.0f) {
					continue;
				}
			} else if (a_kind == NudgeKind::Shear) {
				dir = {
					(up.y * to.z) - (up.z * to.y),
					(up.z * to.x) - (up.x * to.z),
					0.0f
				};
				if (dir.Unitize() <= 0.0f) {
					continue;
				}
			}
			auto vel = round.dir * round.speed + dir * (kick * 60.0f);
			const float speed = std::sqrt(vel.SqrLength());
			if (speed > 1.0f && vel.Unitize() > 0.0f) {
				round.dir = vel;
				round.speed = std::min(round.speed + kick * 40.0f, speed);
			}
		}
	}

	std::size_t PluckNear(
		const RE::NiPoint3&       a_origin,
		float                     a_radius,
		float                     a_maxMass,
		float                     a_momentumLimit,
		RE::TESFormID             a_skipCaster,
		std::vector<CaughtRound>& a_out)
	{
		if (g_rounds.empty() || a_radius <= 0.0f) {
			return 0;
		}
		const float rangeSq = a_radius * a_radius;
		const std::size_t before = a_out.size();
		for (auto it = g_rounds.begin(); it != g_rounds.end();) {
			if (a_skipCaster && it->caster == a_skipCaster) {
				++it;
				continue;
			}
			const auto d = it->pos - a_origin;
			if (d.SqrLength() > rangeSq) {
				++it;
				continue;
			}
			if (it->mass > a_maxMass) {
				++it;
				continue;
			}
			const float mom = it->mass * it->speed;
			if (mom > a_momentumLimit) {
				++it;
				continue;
			}
			CaughtRound shot;
			shot.caster = it->caster;
			shot.spell = it->spell;
			shot.payloads = it->payloads;
			shot.pos = it->pos;
			shot.dir = it->dir;
			shot.mass = it->mass;
			shot.speed = it->speed;
			shot.radius = it->radius;
			shot.remaining = it->remaining;
			shot.arcane = it->charge.arcane;
			shot.potential = it->charge.potential;
			shot.material = it->charge.material;
			shot.temperatureC = it->temperatureC;
			shot.liquidFraction = it->liquidFraction;
			shot.phaseSolid = it->phaseSolid;
			shot.phaseLiquid = it->phaseLiquid;
			a_out.push_back(std::move(shot));
			DropRoundAttachments(*it);
			it->charge = {};
			it = g_rounds.erase(it);
		}
		return a_out.size() - before;
	}

	bool Relaunch(const CaughtRound& a_shot, RE::Actor* a_catcher, const RE::NiPoint3& a_dir)
	{
		if (!a_catcher) {
			return false;
		}
		Round round;
		round.caster = a_catcher->GetFormID();
		round.spell = a_shot.spell;
		round.payloads = a_shot.payloads;
		round.pos = a_shot.pos;
		round.center = a_shot.pos;
		round.spawnZ = a_shot.pos.z;
		round.dir = a_dir;
		if (round.dir.Unitize() <= 0.0f) {
			round.dir = a_shot.dir;
			if (round.dir.Unitize() <= 0.0f) {
				round.dir = RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
		}
		BuildFrame(round.dir, round.axisU, round.axisV);
		round.mass = a_shot.mass;
		round.temperatureC = a_shot.temperatureC;
		round.liquidFraction = a_shot.liquidFraction;
		round.phaseSolid = a_shot.phaseSolid;
		round.phaseLiquid = a_shot.phaseLiquid;
		round.speed = std::max(80.0f, a_shot.speed);
		round.radius = a_shot.radius;
		round.fullRadius = round.radius;
		round.packedRadius = round.radius;
		round.remaining = std::max(0.45f, a_shot.remaining);
		round.lifeSpan = round.remaining;
		round.charge.arcane = std::max(0.0f, a_shot.arcane);
		round.charge.potential = std::max(0.0f, a_shot.potential);
		round.charge.material = a_shot.material;
		round.shape = Shape::kHoming;
		round.motionHoming = true;
		if (LiveCount() >= Config::Get().FlightMaxInFlight()) return false;
		SpawnQueue().push_back(std::move(round));
		return true;
	}

	float ConsumeTravel()
	{
		const float travelled = g_tickTravel;
		g_tickTravel = 0.0f;
		return travelled;
	}

	void Clear()
	{
		for (const auto& round : g_rounds) ChargedRunes::Discard(round.runeId);
		g_rounds.clear();
		g_tickTravel = 0.0f;
	}

	void Collapse()
	{
		for (auto& round : g_rounds) {
			auto* caster = round.caster ? RE::TESForm::LookupByID<RE::Actor>(round.caster) : nullptr;
			ConvertLeftover(round, caster, false);
		}
		Clear();
	}
}

namespace ARC::Preview
{
	std::string Round(std::size_t a_index)
	{
		if (a_index >= Flight::g_rounds.size()) return {};
		const auto& r = Flight::g_rounds[a_index];
		return Describe("Flight", r.charge) + std::format(" + {:.1f} kinetic", Flight::Energy(r));
	}
}
