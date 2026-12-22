#include "PassiveStats.h"
#include "RiftVisuals.h"
#include "Field.h"
#include "RiftCompression.h"
#include "Kinetics.h"
#include "Motion.h"
#include "SpellForms.h"
#include "SpellCraft.h"
#include "FieldContact.h"
#include "DimRift.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Host.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Forking.h"
#include "GravityMatrix.h"
#include "Liquid.h"
#include "PlaceAim.h"
#include "MaterialFx.h"
#include "PlanetContext.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"
#include "Vortex.h"

#include "MaterialCatalog.h"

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

namespace ARC::Field
{
	namespace
	{
		// A standing zone.
		//
		// Held by FormID like everything else that outlives a frame, so a cell
		// change or a save load turns into a failed lookup rather than a
		// dangling read.
		struct Zone
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			float                      radius{ 0.0f };
			float                      compressionStart{ 0.0f };
            bool tear{}, horizon{}, impact{};
            SpellForms::FieldContact slow;
            float slowDelay{};
            SpellForms::FieldContact contact;
			float                      remaining{ 0.0f };
			// Time since the payload last ticked. Kept per zone rather than
			// globally so two fields placed a moment apart do not sync up.
			float sinceTick{ 0.0f };
			float pull{ 0.0f };
			std::uint32_t loopSound{ 0 };
			std::uint32_t material{ 14 };
			float         life0{ 0.0f };
			float         arcane{ 0.0f };
			std::uint32_t hydraGen{ 0 };
			bool          hydraGrew{ false };
			std::uint32_t clusterBombGen{ 0 };
			bool          clusterBombGrew{ false };
			std::uint32_t forkingGen{ 0 };
			bool          forkingGrew{ false };
		};

		std::vector<Zone> g_zones;
		std::vector<Zone> g_pending;

		void Tick(Zone& a_zone, RE::Actor* a_caster);

		void EnqueueHydraZones(Zone& a_zone, RE::Actor* a_caster)
		{
			if (!a_caster || a_zone.hydraGrew || !Hydra::CanGrow(a_zone.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, a_zone.arcane, heads, a_zone.hydraGen)) {
				return;
			}
			const float strength = Hydra::HeadStrength();
			std::vector<RE::NiPoint3> dirs;
			Hydra::FillHeadDirs(
				a_caster,
				a_zone.pos,
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
				heads,
				Hydra::ResolvePattern(Hydra::Condition::Break),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_zones.size() + g_pending.size() >= cfg.FieldMaxZones()) {
					break;
				}
				Zone child = a_zone;
				child.loopSound = 0;
				child.sinceTick = 0.0f;
				child.hydraGen = a_zone.hydraGen + 1;
				child.hydraGrew = true;
				child.remaining = std::max(0.40f, a_zone.life0 * strength);
				child.life0 = child.remaining;
				child.radius = std::max(24.0f, a_zone.radius * std::sqrt(strength));
				child.pull *= strength;
				child.arcane *= strength;
				const auto mut = Hydra::MutateHead(a_zone.material, spawned, a_zone.hydraGen);
				child.radius = std::max(24.0f, child.radius * mut.radiusMul);
				if (mut.material) {
					child.material = mut.material;
				}
				child.pos = a_zone.pos + dir * std::max(a_zone.radius * 0.85f, 48.0f);
				g_pending.push_back(std::move(child));
				Hydra::Crackle(g_pending.back().pos, dir, g_pending.back().material);
				++spawned;
			}
			if (spawned > 0) {
				a_zone.hydraGrew = true;
				Hydra::Announce(a_zone.pos);
			}
		}

		void EnqueueClusterBombZones(Zone& a_zone, RE::Actor* a_caster)
		{
			if (!a_caster || a_zone.clusterBombGrew ||
			    !ClusterBomb::CanSplit(a_zone.clusterBombGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  subs = ClusterBomb::SubCount();
			const float n = static_cast<float>(std::max(subs, 1u));
			const float even = 1.0f / n;
			const float strength = std::min(even, ClusterBomb::SubStrength());
			std::vector<RE::NiPoint3> dirs;
			ClusterBomb::FillSubDirs(
				a_caster,
				a_zone.pos,
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
				subs,
				ClusterBomb::ResolvePattern(ClusterBomb::Condition::Break),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_zones.size() + g_pending.size() >= cfg.FieldMaxZones()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				Zone child = a_zone;
				child.loopSound = 0;
				child.sinceTick = 0.0f;
				child.clusterBombGen = a_zone.clusterBombGen + 1;
				child.clusterBombGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.remaining = std::max(0.40f, a_zone.life0 * even);
				child.life0 = child.remaining;
				child.radius = std::max(24.0f, a_zone.radius * std::sqrt(even));
				child.pull *= strength;
				child.arcane *= strength;
				child.pos = a_zone.pos + dir * std::max(a_zone.radius * 0.85f, 48.0f);
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_zone.clusterBombGrew = true;
				ClusterBomb::Announce(a_zone.pos);
			}
		}

		void EnqueueForkingZones(Zone& a_zone, RE::Actor* a_caster)
		{
			if (!a_caster || a_zone.forkingGrew) {
				return;
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster,
					a_zone.pos,
					RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
					a_zone.forkingGen,
					Forking::Condition::Impact,
					share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_zones.size() + g_pending.size() >= cfg.FieldMaxZones()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				Zone child = a_zone;
				child.loopSound = 0;
				child.sinceTick = 0.0f;
				child.forkingGen = a_zone.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.clusterBombGen = 0;
				child.clusterBombGrew = true;
				child.remaining = std::max(0.40f, a_zone.life0 * share.even);
				child.life0 = child.remaining;
				child.radius = std::max(24.0f, a_zone.radius * std::sqrt(share.even));
				child.pull *= share.strength;
				child.arcane *= share.strength;
				child.pos = a_zone.pos + dir * std::max(a_zone.radius * 0.85f, 48.0f);
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_zone.forkingGrew = true;
			}
		}

		void FlushPending()
		{
			const auto cap = Config::Get().FieldMaxZones();
			if (g_pending.empty()) return;
			// A tick can synchronously fire a hanging spell and enqueue a new zone.
			std::vector<Zone> ready;
			ready.swap(g_pending);
			for (auto& child : ready) {
				if (g_zones.size() >= cap) {
					break;
				}
				if (child.compressionStart > 0.0f) {
					if (auto* caster = RE::TESForm::LookupByID<RE::Actor>(child.caster)) {
						auto* form = RE::TESForm::LookupByID<RE::SpellItem>(child.spell);
						if (!form) continue;
						if (const auto hazard = SpellForms::ProfileHazard(form)) {
							(void)VmBridge::PlaceHazardAt(hazard, caster, child.pos);
						}
						child.loopSound = Audio::Play("field_loop", child.pos, true);
						g_zones.push_back(std::move(child));
					}
					continue;
				}
				Audio::Play("field_open", child.pos, false);
				child.loopSound = Audio::Play("field_loop", child.pos, true);
				if (auto* caster = child.caster ?
						RE::TESForm::LookupByID<RE::Actor>(child.caster) :
						nullptr) {
					Tick(child, caster);
				}
				g_zones.push_back(std::move(child));
			}
			g_pending.clear();
		}

		void Crush(Zone& zone, RE::Actor* caster)
		{
			const auto start = zone.compressionStart;
			zone.radius = RiftCompression::Radius(start, zone.remaining * RiftCompression::duration / zone.life0);
			auto victims = Targeting::ActorsNearPoint(caster, zone.pos, zone.radius, caster);
			std::erase_if(victims, [&](RE::Actor* actor) {
				return !actor || actor == caster || actor->IsDead() ||
					actor->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor) ||
					!(actor->IsHostileToActor(caster) || caster->IsHostileToActor(actor));
			});
			const float pressure = RiftCompression::Pressure(static_cast<unsigned>(victims.size()), start, zone.radius);
			for (auto* actor : victims) {
				auto dir = zone.pos - actor->GetPosition();
				const float speed = RiftCompression::Pull(dir.Unitize(), zone.radius);
				bool resisted = false;
				if (speed > 0.0f) {
					resisted = !Motion::Push(actor, dir * std::min(speed, Config::Get().VortexMaxImpulse()));
					if (!resisted) Kinetics::Track(actor, caster);
				}
				zone.contact.Apply(caster, actor);
                // Divide the well's 20-point base budget over ten pulses.
				Kinetics::ApplyDamage(actor, 2.0f * Passive::Vulnerability(actor) * (pressure + (resisted ? 1.0f : 0.0f)));
			}
		}

		// Applies the zone's spell and its mutation payloads to everyone caught.
		void Tick(Zone& a_zone, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();

			// The caster is excluded from the search rather than filtered after
			// it, so they cannot even be chosen as the pull anchor. Standing in
			// your own cryo storm should be survivable by default; standing in
			// somebody else's should not.
			const auto caught = Targeting::ActorsNearPoint(
				a_caster,
				a_zone.pos,
				a_zone.radius,
				cfg.FieldHurtsCaster() ? nullptr : a_caster);

			if (caught.empty()) {
				return;
			}

			// One OnImpact per payload tick, not per body -- coalesced further
			// to one per graphics frame by Triggers::ReportImpact.
			if (!a_zone.impact) Triggers::ReportImpact();

			auto* spell = a_zone.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_zone.spell) : nullptr;

			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				if (a_zone.contact.Bound()) {
                    a_zone.contact.Apply(a_caster, victim);
                    if (a_zone.slow.Bound() && a_zone.slowDelay<=0 &&
                        (victim->IsHostileToActor(a_caster) || a_caster->IsHostileToActor(victim))) {
                        a_zone.slow.Rearm(victim->GetFormID());
                        a_zone.slow.Apply(a_caster,victim);
                    }
                } else if (spell) {
                    (void)VmBridge::CastSpell(a_caster, spell, victim);
				}
				for (const auto id : a_zone.payloads) {
					if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
						(void)VmBridge::CastSpell(a_caster, payload, victim);
					}
				}
			}
		}

		void Drag(const Zone& a_zone, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			Vortex::ForceDesc desc;
			desc.pos = a_zone.pos;
			desc.innerRadius = a_zone.radius * 0.30f;
			desc.outerRadius = a_zone.radius;
			desc.strength = a_zone.pull;
			desc.linearFalloff = true;
			desc.omegaMax = 0.0f;
			desc.dt = a_seconds;
			desc.maxImpulse = cfg.VortexMaxImpulse();
			desc.hurtsCaster = cfg.FieldHurtsCaster();
			desc.projectiles = true;
			desc.debris = false;
			Vortex::ApplyForces(a_caster, desc);
		}

		// The HAZD a spell puts down, looked up from its [Spells] entry.
		//
		// Resolved by Editor ID on demand and cached, the same as every other
		// record this plugin touches: the form does not exist until the master
		// is loaded, and a miss should degrade the spell rather than the plugin.
		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			return SpellForms::ProfileHazard(a_spell);
		}

		[[nodiscard]] RE::NiPoint3 Placement(RE::Actor* a_caster)
		{
			// Two-pull aim marker (PlaceAim): the confirmed floor point wins.
			if (RE::NiPoint3 marked; PlaceAim::TakePoint(marked)) {
				return marked;
			}
			// Thrown at whoever is being fought, since a zone dropped at the
			// caster's feet is a zone the caster is standing in.
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				return target->GetPosition();
			}
			return a_caster->GetPosition();
		}

		bool PlaceZone(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const RE::NiPoint3&                a_pos,
			std::uint32_t                      a_projectiles,
			const std::vector<RE::SpellItem*>* a_payloads,
			float                              a_duration)
		{
			const auto& cfg = Config::Get();

			if (g_zones.size() >= cfg.FieldMaxZones()) {
				auto& oldest = g_zones.front();
				auto* caster = oldest.caster ? RE::TESForm::LookupByID<RE::Actor>(oldest.caster) : nullptr;
				if (!oldest.impact) Construct::Dump(caster, oldest.pos, 0.0f, 0.0f);
				g_zones.erase(g_zones.begin());
			}

			const auto traits = SpellForms::TraitsFor(a_spell);
			const bool impact = traits.tuning.projectileImpact && traits.tuning.mode == 'F';
			const bool well = impact && traits.tuning.variant == "Well";
			Zone zone;
			zone.impact = impact;
			zone.caster = a_caster->GetFormID();
			zone.spell = impact ? 0u : a_spell->GetFormID();
			zone.pos = a_pos;
			zone.contact.Bind(a_spell);
            const auto& variant = traits.tuning.variant;
            zone.tear = variant == "RiftSeed";
            zone.horizon = well || variant == "EventHorizon";
            const auto tuning = SpellForms::TuningFor(a_spell, zone.contact.Bound() ? 'v' : 'F');
			if (impact && !well) zone.contact.BindActorEffects(traits.piercePayload);
			zone.remaining = (a_duration > 0.0f ? a_duration : cfg.FieldDuration()) * tuning.secondary;
			zone.life0 = zone.remaining;
            zone.contact.Prepare(zone.life0, std::max(0.05f, cfg.FieldTickInterval()),1,Passive::Mastery(a_caster,traits.passives));
            if (int rank=Passive::Rank(a_caster,traits.passives,Passive::Horizon))
                zone.slow.Reaction("Arc_MGEF_Slow",Passive::Slow(rank),1);
			zone.material = impact ? FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u) : Construct::LastMaterial();
			zone.arcane = impact ? traits.impactCost : Construct::LastCost();
			if (!impact && Hydra::Active()) {
				zone.hydraGen = 1;
			}
			if (!impact && ClusterBomb::Active()) {
				zone.clusterBombGen = 1;
			}
			if (!impact && Forking::Active()) {
				zone.forkingGen = 1;
			}

			const float emitters = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
			zone.radius = PlanetContext::Radius(cfg.FieldRadius() * tuning.extent * std::sqrt(emitters));

			if (impact) zone.radius = FromLegacyUnits(zone.radius);
			if (well || (!impact && Targeting::IsWellSpell(a_spell))) {
				zone.pull = PlanetContext::Impulse(cfg.FieldPull() * emitters);
			}

			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						zone.payloads.push_back(payload->GetFormID());
					}
				}
			}

			if (const auto hazard = impact ? 0u : HazardFor(a_spell)) {
				// The hazard is the field you see: put it where the zone is (the aim
				// marker, a combat target or the caster), not on the caster.
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, a_pos);
			}

			Tick(zone, a_caster);

			g_zones.push_back(std::move(zone));
			auto& live = g_zones.back();
			Audio::Play("field_open", live.pos, false);
			live.loopSound = Audio::Play("field_loop", live.pos, true);

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Field] placed {} r={:.0f} for {:.1f}s ({} emitter(s), pull {:.0f}).",
					a_spell->GetFullName(),
					g_zones.back().radius,
					g_zones.back().remaining,
					a_projectiles,
					g_zones.back().pull);
			}

			if (!impact) Construct::SpawnAt(a_caster, live.pos, live.remaining);
			return true;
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

		return AtPoint(
			a_caster,
			a_spell,
			Placement(a_caster),
			a_projectiles,
			a_payloads,
			-1.0f);
	}

	bool AtPoint(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		const RE::NiPoint3&                a_point,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		float                              a_duration)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto variant = SpellForms::TraitsFor(a_spell).tuning.variant;
        if (variant == "RiftCollapse")
            return DimRift::DetonateOrOpen(a_caster, a_point, a_spell);
        const bool ok = variant == "SpatialCompression" ? Compress(a_caster, a_spell, a_point) :
            PlaceZone(a_caster, a_spell, a_point, a_projectiles, a_payloads, a_duration);
        if (ok) {
            if (variant == "RiftSeed") Audio::Play("d2_rfc_seed", a_point, false);
            if (variant == "EventHorizon") Audio::Play("d2_rfc_anchor", a_point, false);
            if (variant == "SpatialCompression") Audio::Play("d2_rfc_link", a_point, false);
        }
        return ok;
	}

	bool Compress(RE::Actor* caster, RE::SpellItem* spell, const RE::NiPoint3& point)
	{
		const auto& cfg = Config::Get();
		if (!caster || !spell || g_zones.size() + g_pending.size() >= cfg.FieldMaxZones()) return false;
		Zone zone;
		zone.caster = caster->GetFormID();
		zone.spell = spell->GetFormID();
		zone.pos = point;
		zone.contact.Bind(spell);
        zone.radius = zone.compressionStart = PlanetContext::Radius(cfg.FieldRadius() * zone.contact.radius);
		zone.life0 = zone.remaining = RiftCompression::duration * zone.contact.duration;
        zone.contact.Prepare(zone.life0, RiftCompression::interval,1,Passive::Mastery(caster,SpellForms::TraitsFor(spell).passives));
		g_pending.push_back(std::move(zone));
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}

		FlushPending();
		if (g_zones.empty()) {
			return;
		}

		const auto& cfg = Config::Get();
		const float interval = std::max(0.05f, cfg.FieldTickInterval());

		for (auto it = g_zones.begin(); it != g_zones.end();) {
			auto& zone = *it;

			zone.remaining -= a_seconds;
            if (zone.impact || zone.compressionStart > 0.f || zone.tear || zone.horizon) {
                using K = RiftVisuals::Kind;
                RiftVisuals::Add(zone.tear ? K::Tear : zone.horizon ? K::Vortex : K::Pressure,
                    zone.pos + RE::NiPoint3{0,0,zone.tear ? 1.12f : zone.horizon ? 0.45f : 0.12f},
                    (zone.impact ? zone.radius : FromLegacyUnits(zone.radius)) * (zone.tear ? 0.28f : zone.horizon ? 0.48f : 1.f),
                    zone.life0 - zone.remaining, zone.remaining, zone.tear ? RE::NiPoint3{} : RE::NiPoint3{0,0,1});
            }
			if (zone.compressionStart > 0.0f) {
				auto* caster = RE::TESForm::LookupByID<RE::Actor>(zone.caster);
				zone.slowDelay-=a_seconds;
            zone.sinceTick += a_seconds;
				if (caster && zone.sinceTick + 0.00001f >= RiftCompression::interval) {
					zone.sinceTick = std::fmod(zone.sinceTick + 0.00001f, RiftCompression::interval);
					if (!GravityMatrix::Nullifying(zone.pos)) Crush(zone, caster);
				}
				if (!caster || zone.remaining <= 0.0f) {
					Audio::Release(zone.loopSound);
					it = g_zones.erase(it);
				} else ++it;
				continue;
			}
			if (zone.remaining <= 0.0f) {
				auto* caster = zone.caster ? RE::TESForm::LookupByID<RE::Actor>(zone.caster) : nullptr;
				EnqueueHydraZones(zone, caster);
				EnqueueClusterBombZones(zone, caster);
				EnqueueForkingZones(zone, caster);
				Audio::Release(zone.loopSound);
				it = g_zones.erase(it);
				continue;
			}

			auto* caster = zone.caster ? RE::TESForm::LookupByID<RE::Actor>(zone.caster) : nullptr;
			if (!caster) {
				// The caster is gone, so there is nobody to attribute the field
				// to and no cell to search from.
				Audio::Release(zone.loopSound);
				it = g_zones.erase(it);
				continue;
			}

			// The pull is a rate, so it runs every frame. The payload is a
			// discrete application, so it runs on the interval -- casting a
			// damage spell sixty times a second would be sixty times the
			// intended effect and would flood the VM.
			const bool nullified = GravityMatrix::Nullifying(zone.pos);
			if (zone.pull > 0.0f && !nullified) {
				Drag(zone, caster, a_seconds);
			}

			RE::NiPoint3 wind{ 48.0f, 22.0f, 10.0f };
			if (zone.pull > 0.0f) {
				wind = { 0.0f, 0.0f, -55.0f };
			}
			if (!nullified) {
				Liquid::Stir(zone.pos, zone.radius, wind, 90.0f * a_seconds);
				SurfaceFlow::Stir(zone.pos, zone.radius, wind, 90.0f * a_seconds);
				Host::Stir(zone.pos, zone.radius, wind, 90.0f * a_seconds);
			}

			zone.sinceTick += a_seconds;
			if (!nullified && zone.sinceTick >= interval) {
				zone.sinceTick -= interval;
				Tick(zone, caster);
                if (zone.slowDelay<=0) zone.slowDelay=.8f;
				if (FLP::Catalog::MagneticAffinity(zone.material) > 0.20f) {
					MaterialFx::ArcChain(caster, zone.pos, zone.material, 48.0f);
				}
			}

			++it;
		}

		FlushPending();
	}

	std::size_t Count()
	{
		return g_zones.size();
	}

	float DevourNear(const RE::NiPoint3& a_origin, float a_radius)
	{
		if (g_zones.empty() || a_radius <= 0.0f) {
			return 0.0f;
		}
		const float rangeSq = a_radius * a_radius;
		float taken = 0.0f;
		for (auto it = g_zones.begin(); it != g_zones.end();) {
			const auto d = it->pos - a_origin;
			if (d.SqrLength() > rangeSq) {
				++it;
				continue;
			}
			taken += std::max(0.0f, it->arcane);
			Audio::Release(it->loopSound);
			it = g_zones.erase(it);
		}
		return taken;
	}

	void NudgeZones(
		const RE::NiPoint3& a_origin,
		float               a_radius,
		const RE::NiPoint3& a_delta)
	{
		if (g_zones.empty() || a_radius <= 0.0f) {
			return;
		}
		const float rangeSq = a_radius * a_radius;
		for (auto& zone : g_zones) {
			const auto d = zone.pos - a_origin;
			if (d.SqrLength() > rangeSq) {
				continue;
			}
			zone.pos = zone.pos + a_delta;
		}
	}

	void Collapse()
	{
		Clear();
	}

	void Clear()
	{
		for (auto& zone : g_zones) {
			Audio::Release(zone.loopSound);
		}
		g_zones.clear();
		g_pending.clear();
	}
}
