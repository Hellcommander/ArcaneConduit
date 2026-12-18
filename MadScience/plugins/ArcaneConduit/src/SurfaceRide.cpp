#include "SpellArt.h"
#include "SurfaceRide.h"

#include "Config.h"
#include "Kinetics.h"
#include "MaterialCatalog.h"
#include "SpellForms.h"
#include "Motion.h"
#include "Muzzle.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "WorldRay.h"

#include "Util/EditorIDIndex.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <numbers>
#include <utility>

namespace ARC::SurfaceRide
{
	namespace
	{
		struct Settings
		{
			float         speed{ 8.0f };
			float         range{ 25.0f };
			float         castReach{ 40.0f };
			float         climbDeg{ 95.0f };
			float         climbCost{ 1.5f };
			float         leapCost{ 4.0f };
			float         leapUp{ 3.5f };
			float         hitRadius{ 1.0f };
			float         hitCooldown{ 1.0f };
			float         hitCost{ 2.0f };
			float         seek{ 6.0f };
			float         steer{ 2.5f };
			float         fanDeg{ 14.0f };
			float         friendlyScale{ 0.25f };  // spells hit the caster's friends weaker
			std::uint32_t maxPerCaster{ 6 };
			// Visible trail: a weak copy of the base spell's own hazard every
			// fTrailEvery metres (sTrailHazard when the form has none).
			float         trailEvery{ 2.0f };
			float         trailScale{ 0.3f };
			std::uint32_t trailMax{ 10 };
			std::string   trailHazard{};
			// Spike Wave rune: spikes rise under enemies ahead instead of contact hits.
			float         spikeDetect{ 3.5f };     // m ahead
			float         spikeConeDeg{ 35.0f };   // half angle
			float         spikeCooldown{ 0.6f };   // s between spikes per rider
			float         spikeTargetCooldown{ 1.2f };
			float         spikeLift{ 4.0f };       // m/s upward shove
			float         spikeScale{ 0.6f };      // spike HAZD copy scale
			std::string   spikeHazard{ "Arc_Hazd_ElinDruidStoneSpikes" };
			// Ember Torrent rune: the base spell flies as itself, then splits into
			// fire walls that ride surfaces on one shared pool.
			std::uint32_t torrentWalls{ 4 };
			float         torrentPool{ 40.0f };    // shared metres
			float         torrentSpread{ 120.0f }; // deg, walls fanned across
			float         torrentFlight{ 30.0f };  // m/s, when the shot never lands on a body
			float         torrentBurst{ 2.5f };    // m, where a wall dies
			float         torrentJump{ 1.5f };     // m above the wall: leap to reach
			// Living Vines rune: slow growing vines that seek, latch, root, tether, bloom.
			std::uint32_t vineCount{ 3 };
			float         vineSpeed{ 3.0f };       // m/s growth
			float         vineLength{ 12.0f };     // m each, x cast charge
			float         vineSpread{ 60.0f };     // deg
			float         vineSeek{ 12.0f };       // m
			float         vineRoot{ 2.5f };        // s held, x cast charge
			float         vineDotEvery{ 1.0f };    // s
			float         vineDotScale{ 0.3f };    // magnitude of each tick's copy
			float         vineHold{ 6.0f };        // m/s max pull back to the anchor
			float         vineTether{ 3.0f };      // m/s pull of two held bodies together
			float         vineTrailEvery{ 1.0f };
			float         vineTrailScale{ 0.35f };
			float         vineLatchScale{ 0.5f };
			float         vineBloomScale{ 0.6f };
			std::string   vineTrail{ "Arc_Hazd_ElinDruidGraspingVines" };
			std::string   vineLatch{ "Arc_Hazd_ElinDruidEntanglingVines" };
			std::string   vineBloom{ "Arc_Hazd_ElinDruidThornWall" };
		};

		struct Struck
		{
			RE::TESFormID id{ 0 };
			float         until{ 0.0f };
		};

		struct Rider
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			std::uint32_t              mat{ 0 };
			RE::NiPoint3               pos{};
			RE::NiPoint3               normal{ 0.0f, 0.0f, 1.0f };
			RE::NiPoint3               heading{ 0.0f, 1.0f, 0.0f };
			RE::NiPoint3               vel{};     // while leaping
			std::shared_ptr<float>     pool;            // metres left (shared by an Ember Torrent's walls)
			bool                       torrent{ false };
			// Living Vines
			bool                       vines{ false };
			std::uint32_t              group{ 0 };      // vines of one cast
			RE::TESFormID              held{ 0 };       // latched body
			RE::NiPoint3               anchor{};
			float                      holdLeft{ 0.0f };
			float                      dotWait{ 0.0f };
			float                      power{ 1.0f };
			RE::TESFormID              trail{ 0 };      // scaled HAZD copy, 0 = none
			float                      sinceTrail{ 0.0f };
			std::uint32_t              trails{ 0 };
			float                      age{ 0.0f };
			float                      air{ 0.0f };     // seconds in the current leap
			bool                       leaping{ false };
			bool                       spikes{ false };      // Spike Wave
			float                      spikeWait{ 0.0f };
			RE::TESFormID              spikeForm{ 0 };
			std::vector<Struck>        struck;
			SpellArt::Ticket visualTicket{};
		};

		Settings           g_cfg;
		bool               g_loaded{ false };
		std::vector<Rider> g_live;
		float              g_travel{ 0.0f };
		std::uint32_t      g_logged{ 0 };
		bool               g_ownHit{ false };  // our own CastSpell: not a torrent landing

		const RE::NiPoint3     kUp{ 0.0f, 0.0f, 1.0f };
		constexpr float        kGravity = 9.81f;
		constexpr float        kHover = 0.25f;   // probe start above the surface
		constexpr float        kMaxAir = 2.0f;   // a leap that finds nothing ends

		const Settings& Cfg()
		{
			if (!g_loaded) {
				const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
				Settings   s;
				const auto get = [&](const char* key, float& v, float lo, float hi) {
					v = std::clamp(ini.GetFloat("SurfaceRide", key, v), lo, hi);
				};
				get("fSpeed", s.speed, 1.0f, 40.0f);
				get("fRange", s.range, 2.0f, 200.0f);
				get("fCastReach", s.castReach, 2.0f, 150.0f);
				get("fClimbDeg", s.climbDeg, 10.0f, 135.0f);
				get("fClimbCost", s.climbCost, 1.0f, 10.0f);
				get("fLeapCost", s.leapCost, 0.0f, 50.0f);
				get("fLeapUp", s.leapUp, 0.0f, 20.0f);
				get("fHitRadius", s.hitRadius, 0.2f, 5.0f);
				get("fHitCooldown", s.hitCooldown, 0.1f, 10.0f);
				get("fHitCost", s.hitCost, 0.0f, 50.0f);
				get("fSeek", s.seek, 0.0f, 30.0f);
				get("fSteer", s.steer, 0.0f, 20.0f);
				get("fFan", s.fanDeg, 0.0f, 90.0f);
				get("fFriendlyScale", s.friendlyScale, 0.0f, 1.0f);
				get("fTrailEvery", s.trailEvery, 0.5f, 20.0f);
				get("fTrailScale", s.trailScale, 0.05f, 1.0f);
				s.trailMax = static_cast<std::uint32_t>(
					std::clamp<std::uint64_t>(ini.GetUInt("SurfaceRide", "uTrailMax", s.trailMax), 0, 40));
				s.trailHazard = ini.GetString("SurfaceRide", "sTrailHazard", s.trailHazard);
				get("fSpikeDetect", s.spikeDetect, 0.5f, 20.0f);
				get("fSpikeCone", s.spikeConeDeg, 5.0f, 90.0f);
				get("fSpikeCooldown", s.spikeCooldown, 0.05f, 10.0f);
				get("fSpikeTargetCooldown", s.spikeTargetCooldown, 0.1f, 20.0f);
				get("fSpikeLift", s.spikeLift, 0.0f, 30.0f);
				get("fSpikeScale", s.spikeScale, 0.05f, 2.0f);
				s.spikeHazard = ini.GetString("SurfaceRide", "sSpikeHazard", s.spikeHazard);
				s.torrentWalls = static_cast<std::uint32_t>(
					std::clamp<std::uint64_t>(ini.GetUInt("SurfaceRide", "uTorrentWalls", s.torrentWalls), 1, 8));
				get("fTorrentPool", s.torrentPool, 2.0f, 300.0f);
				get("fTorrentSpread", s.torrentSpread, 0.0f, 360.0f);
				get("fTorrentFlight", s.torrentFlight, 5.0f, 300.0f);
				get("fTorrentBurst", s.torrentBurst, 0.0f, 10.0f);
				get("fTorrentJump", s.torrentJump, 0.5f, 10.0f);
				s.vineCount = static_cast<std::uint32_t>(
					std::clamp<std::uint64_t>(ini.GetUInt("SurfaceRide", "uVineCount", s.vineCount), 1, 8));
				get("fVineSpeed", s.vineSpeed, 0.5f, 20.0f);
				get("fVineLength", s.vineLength, 1.0f, 60.0f);
				get("fVineSpread", s.vineSpread, 0.0f, 360.0f);
				get("fVineSeek", s.vineSeek, 0.0f, 40.0f);
				get("fVineRoot", s.vineRoot, 0.2f, 30.0f);
				get("fVineDotEvery", s.vineDotEvery, 0.1f, 10.0f);
				get("fVineDotScale", s.vineDotScale, 0.0f, 1.0f);
				get("fVineHold", s.vineHold, 0.0f, 30.0f);
				get("fVineTether", s.vineTether, 0.0f, 30.0f);
				get("fVineTrailEvery", s.vineTrailEvery, 0.25f, 10.0f);
				get("fVineTrailScale", s.vineTrailScale, 0.05f, 2.0f);
				get("fVineLatchScale", s.vineLatchScale, 0.05f, 2.0f);
				get("fVineBloomScale", s.vineBloomScale, 0.05f, 2.0f);
				s.vineTrail = ini.GetString("SurfaceRide", "sVineTrail", s.vineTrail);
				s.vineLatch = ini.GetString("SurfaceRide", "sVineLatch", s.vineLatch);
				s.vineBloom = ini.GetString("SurfaceRide", "sVineBloom", s.vineBloom);
				s.maxPerCaster = static_cast<std::uint32_t>(
					std::clamp<std::uint64_t>(ini.GetUInt("SurfaceRide", "uMaxPerCaster", s.maxPerCaster), 1, 32));
				g_cfg = s;
				g_loaded = true;
			}
			return g_cfg;
		}

		[[nodiscard]] float Dot(const RE::NiPoint3& a, const RE::NiPoint3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

		[[nodiscard]] RE::NiPoint3 Cross(const RE::NiPoint3& a, const RE::NiPoint3& b)
		{
			return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
		}

		// v projected onto the plane with normal n, unit length; a_fallback when degenerate.
		[[nodiscard]] RE::NiPoint3 Tangent(const RE::NiPoint3& v, const RE::NiPoint3& n, const RE::NiPoint3& a_fallback)
		{
			auto t = v - n * Dot(v, n);
			if (t.Unitize() <= 1e-4f) {
				t = a_fallback - n * Dot(a_fallback, n);
				if (t.Unitize() <= 1e-4f) {
					t = Cross(n, RE::NiPoint3{ 1.0f, 0.0f, 0.0f });
					(void)t.Unitize();
				}
			}
			return t;
		}

		[[nodiscard]] RE::NiPoint3 Rotate(const RE::NiPoint3& v, const RE::NiPoint3& axis, float a_rad)
		{
			// Rodrigues; axis unit.
			const float c = std::cos(a_rad);
			const float s = std::sin(a_rad);
			return v * c + Cross(axis, v) * s + axis * (Dot(axis, v) * (1.0f - c));
		}

		[[nodiscard]] bool Climbable(const RE::NiPoint3& n)
		{
			// Angle of the face from flat ground: 0 floor, 90 wall, 180 ceiling.
			const float deg = std::acos(std::clamp(Dot(n, kUp), -1.0f, 1.0f)) * 180.0f / std::numbers::pi_v<float>;
			return deg <= Cfg().climbDeg;
		}

		[[nodiscard]] RE::NiPoint3 SafeNormal(const WorldRay::Hit& h, const RE::NiPoint3& a_fallback)
		{
			auto n = h.normal;
			return n.Unitize() > 0.5f ? n : a_fallback;
		}

		[[nodiscard]] bool Seen(Rider& a_r, RE::TESFormID a_id)
		{
			for (const auto& s : a_r.struck) {
				if (s.id == a_id && a_r.age < s.until) {
					return true;
				}
			}
			return false;
		}

		// A non-hostile body in the path: the same spells as a weaker runtime
		// copy (magnitudes x fFriendlyScale). No copy available (runtime spells
		// off, not a catalog rune) -> no hit rather than full damage.
		void Graze(RE::Actor* a_caster, Rider& a_r, RE::Actor* a_friend)
		{
			const float scale = Cfg().friendlyScale;
			std::erase_if(a_r.struck, [&](const Struck& s) { return a_r.age >= s.until; });
			a_r.struck.push_back({ a_friend->GetFormID(), a_r.age + Cfg().hitCooldown });
			if (scale <= 0.0f) {
				return;
			}
			std::uint32_t landed = 0;
			const auto cast = [&](RE::TESFormID a_id) {
				auto* full = a_id ? RE::TESForm::LookupByID<RE::SpellItem>(a_id) : nullptr;
				if (!full) {
					return;
				}
				auto* weak = SpellForms::ForCast(full, a_caster, scale);
				if (weak && (weak != full || scale >= 0.999f)) {
					(void)VmBridge::CastSpell(a_caster, weak, a_friend);
					++landed;
				}
			};
			g_ownHit = true;
			cast(a_r.spell);
			for (const auto id : a_r.payloads) {
				cast(id);
			}
			g_ownHit = false;
			if (g_logged++ < 12) {
				REX::INFO("[SurfaceRide] grazed friendly {:08X} at x{:.2f} ({} spell(s)).", a_friend->GetFormID(), scale, landed);
			}
		}

		void Strike(RE::Actor* a_caster, Rider& a_r, RE::Actor* a_victim)
		{
			g_ownHit = true;
			if (auto* spell = a_r.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_r.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_r.payloads) {
				if (auto* p = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, p, a_victim);
				}
			}
			g_ownHit = false;
			std::erase_if(a_r.struck, [&](const Struck& s) { return a_r.age >= s.until; });
			a_r.struck.push_back({ a_victim->GetFormID(), a_r.age + Cfg().hitCooldown });
			*a_r.pool -= Cfg().hitCost;
			Kinetics::Track(a_victim, a_caster);
			Triggers::RememberHit(a_victim->GetPosition());
			Triggers::ReportImpact();
			if (a_r.mat) {
				VisualFx::OverlayBurst(a_victim->GetPosition(), a_r.mat, 0.45f);
			}
			if (g_logged++ < 12) {
				REX::INFO("[SurfaceRide] hit {:08X} at ({:.1f}, {:.1f}, {:.1f}), {:.1f} m left.", a_victim->GetFormID(),
					a_r.pos.x, a_r.pos.y, a_r.pos.z, *a_r.pool);
			}
		}

		// Bend the heading toward the nearest hostile in seek range, on the surface plane.
		void Steer(RE::Actor* a_caster, Rider& a_r, float a_dt)
		{
			const auto& cfg = Cfg();
			const float seek = a_r.vines ? cfg.vineSeek : cfg.seek;
			if (seek <= 0.0f || cfg.steer <= 0.0f) {
				return;
			}
			RE::Actor* best = nullptr;
			float      bestD = seek;
			for (auto* a : Targeting::ActorsNearPoint(a_caster, a_r.pos, seek, a_caster)) {
				if (!a || a->IsDead() || !a->IsHostileToActor(a_caster) || Seen(a_r, a->GetFormID())) {
					continue;
				}
				const float d = a->GetPosition().GetDistance(a_r.pos);
				if (d < bestD) {
					bestD = d;
					best = a;
				}
			}
			if (!best) {
				return;
			}
			const auto want = Tangent(best->GetPosition() - a_r.pos, a_r.normal, a_r.heading);
			const float ang = std::acos(std::clamp(Dot(a_r.heading, want), -1.0f, 1.0f));
			const float turn = std::min(ang, cfg.steer * a_dt);
			if (ang > 1e-3f) {
				auto axis = Cross(a_r.heading, want);
				if (axis.Unitize() > 1e-4f) {
					a_r.heading = Tangent(Rotate(a_r.heading, axis, turn), a_r.normal, a_r.heading);
				}
			}
		}

		// One surface step of a_dist metres. False when the rider left the surface.
		bool Step(Rider& a_r, float a_dist)
		{
			const auto& n = a_r.normal;
			const auto& t = a_r.heading;
			const auto  lift = a_r.pos + n * kHover;

			// 1. Concave: something in the way ahead -> climb onto it.
			if (const auto h = WorldRay::Cast(lift, lift + t * (a_dist + 0.2f)); h.hit) {
				const auto n2 = SafeNormal(h, n);
				if (Climbable(n2)) {
					a_r.pos = h.point;
					// The old normal is the "up the new face" direction.
					a_r.heading = Tangent(n, n2, t);
					a_r.normal = n2;
					*a_r.pool -= a_dist * Cfg().climbCost;
					return true;
				}
				// Overhang: turn back along this face.
				a_r.heading = Tangent(t - n2 * (2.0f * Dot(t, n2)), n, t);
				return true;
			}

			// 2. Flat: the surface continues under the next point.
			const auto ahead = lift + t * a_dist;
			if (const auto h = WorldRay::Cast(ahead, ahead - n * (kHover + 0.6f)); h.hit) {
				const auto n2 = SafeNormal(h, n);
				const float steep = 1.0f - std::max(0.0f, Dot(n2, kUp));  // 0 flat .. 1 wall
				a_r.pos = h.point;
				a_r.normal = n2;
				a_r.heading = Tangent(t, n2, t);
				*a_r.pool -= a_dist * (1.0f + (Cfg().climbCost - 1.0f) * steep);
				return true;
			}

			// 3. Convex: roll over the edge onto the next face.
			const auto past = a_r.pos + t * (a_dist + 0.25f) - n * 0.3f;
			if (const auto h = WorldRay::Cast(past + t * 0.05f, past - t * (a_dist + 0.6f)); h.hit) {
				const auto n2 = SafeNormal(h, n);
				if (Climbable(n2)) {
					a_r.pos = h.point;
					a_r.heading = Tangent(n * -1.0f, n2, t);
					a_r.normal = n2;
					*a_r.pool -= a_dist;
					return true;
				}
			}
			return false;
		}

		// The base spell's own hazard ([Spells] hazard column), scaled down.
		[[nodiscard]] RE::TESFormID TrailFor(const RE::SpellItem* a_spell)
		{
			const auto& cfg = Cfg();
			if (cfg.trailMax == 0) {
				return 0;
			}
			std::string edid;
			if (a_spell) {
				const auto spellEdid = SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>(a_spell->GetFormID()));
				if (!spellEdid.empty()) {
					for (const auto& f : Config::Get().Forms()) {
						if (f.spellEditorID == spellEdid && !f.hazardEditorID.empty()) {
							edid = f.hazardEditorID;
							break;
						}
					}
				}
			}
			if (edid.empty()) {
				edid = cfg.trailHazard;
			}
			if (edid.empty()) {
				return 0;
			}
			auto* base = SFCF::Forms::ByEditorID(edid);
			if (!base) {
				return 0;
			}
			auto* weak = SpellForms::HazardVariant(base, cfg.trailScale);
			return weak ? weak->GetFormID() : 0;  // no full-size fallback: a trail of full hazards is too much
		}

		void DropTrail(RE::Actor* a_caster, Rider& a_r, float a_moved)
		{
			const auto& cfg = Cfg();
			if (!a_r.trail || a_r.trails >= (a_r.vines ? cfg.trailMax + 4u : cfg.trailMax) || a_r.leaping) {
				return;
			}
			a_r.sinceTrail += a_moved;
			if (a_r.sinceTrail < (a_r.vines ? cfg.vineTrailEvery : cfg.trailEvery)) {
				return;
			}
			a_r.sinceTrail = 0.0f;
			++a_r.trails;
			(void)VmBridge::PlaceHazardAt(a_r.trail, a_caster, a_r.pos);
		}

		[[nodiscard]] RE::TESFormID SpikeForm()
		{
			const auto& cfg = Cfg();
			auto*       base = cfg.spikeHazard.empty() ? nullptr : SFCF::Forms::ByEditorID(cfg.spikeHazard);
			if (!base) {
				return 0;
			}
			auto* sized = std::abs(cfg.spikeScale - 1.0f) < 0.01f ? nullptr : SpellForms::HazardVariant(base, cfg.spikeScale);
			return sized ? sized->GetFormID() : base->GetFormID();
		}

		// Spike Wave: one spike per rider per fSpikeCooldown, under the nearest
		// hostile inside the cone ahead (fSpikeDetect, fSpikeCone half angle).
		void RaiseSpikes(RE::Actor* a_caster, Rider& a_r, float a_dt)
		{
			const auto& cfg = Cfg();
			a_r.spikeWait = std::max(0.0f, a_r.spikeWait - a_dt);
			if (a_r.spikeWait > 0.0f || a_r.leaping) {
				return;
			}
			const float cosCone = std::cos(cfg.spikeConeDeg * std::numbers::pi_v<float> / 180.0f);
			RE::Actor*  best = nullptr;
			float       bestD = cfg.spikeDetect + 1.0f;
			for (auto* a : Targeting::ActorsNearPoint(a_caster, a_r.pos, cfg.spikeDetect + 1.0f, a_caster)) {
				if (!a || a->IsDead() || !a->IsHostileToActor(a_caster) || Seen(a_r, a->GetFormID())) {
					continue;
				}
				auto        to = a->GetPosition() - a_r.pos;
				const float d = to.Length();
				auto        flat = to - a_r.normal * Dot(to, a_r.normal);
				// Close enough to be standing on the wave counts whatever the angle.
				const bool inCone = d < 1.0f || (flat.Unitize() > 1e-3f && Dot(flat, a_r.heading) >= cosCone);
				if (inCone && d <= cfg.spikeDetect && d < bestD) {
					bestD = d;
					best = a;
				}
			}
			if (!best) {
				return;
			}
			// The spike rises from the surface under the target's feet.
			const auto feet = best->GetPosition();
			RE::NiPoint3 at = feet;
			if (const auto h = WorldRay::Cast(feet + kUp * 0.6f, feet - kUp * 2.5f); h.hit) {
				at = h.point;
			}
			if (a_r.spikeForm) {
				(void)VmBridge::PlaceHazardAt(a_r.spikeForm, a_caster, at);
			}
			Strike(a_caster, a_r, best);
			a_r.struck.back().until = a_r.age + cfg.spikeTargetCooldown;
			if (cfg.spikeLift > 0.0f) {
				(void)Motion::Push(best, kUp * cfg.spikeLift);
			}
			if (a_r.mat) {
				VisualFx::OverlayBurst(at, a_r.mat, 0.6f);
			}
			a_r.spikeWait = cfg.spikeCooldown;
		}

		[[nodiscard]] RE::TESFormID HazardNamed(const std::string& a_edid, float a_scale)
		{
			auto* base = a_edid.empty() ? nullptr : SFCF::Forms::ByEditorID(a_edid);
			if (!base) {
				return 0;
			}
			auto* sized = std::abs(a_scale - 1.0f) < 0.01f ? nullptr : SpellForms::HazardVariant(base, a_scale);
			return sized ? sized->GetFormID() : base->GetFormID();
		}

		void PlaceNamed(RE::Actor* a_caster, const std::string& a_edid, float a_scale, const RE::NiPoint3& a_at)
		{
			if (const auto id = HazardNamed(a_edid, a_scale)) {
				(void)VmBridge::PlaceHazardAt(id, a_caster, a_at);
			}
		}

		[[nodiscard]] RE::NiPoint3 Ground(const RE::NiPoint3& a_at)
		{
			if (const auto h = WorldRay::Cast(a_at + kUp * 0.6f, a_at - kUp * 2.5f); h.hit) {
				return h.point;
			}
			return a_at;
		}

		// A growing vine touched a hostile: it latches, the base spell lands once
		// and the entangle hazard rises at its feet.
		void Latch(RE::Actor* a_caster, Rider& a_r, RE::Actor* a_victim)
		{
			const auto& cfg = Cfg();
			Strike(a_caster, a_r, a_victim);
			a_r.held = a_victim->GetFormID();
			a_r.anchor = a_victim->GetPosition();
			a_r.holdLeft = cfg.vineRoot * std::clamp(a_r.power, 0.5f, 2.0f);
			a_r.dotWait = cfg.vineDotEvery;
			PlaceNamed(a_caster, cfg.vineLatch, cfg.vineLatchScale, Ground(a_r.anchor));
		}

		void Bloom(RE::Actor* a_caster, Rider& a_r)
		{
			const auto& cfg = Cfg();
			PlaceNamed(a_caster, cfg.vineBloom, cfg.vineBloomScale, Ground(a_r.held ? a_r.anchor : a_r.pos));
		}

		// A held body: pinned to its anchor (or, with a second held body from
		// the same cast, both dragged toward their midpoint), the spell ticking
		// on it as a weaker copy. False when the hold is over.
		bool Hold(RE::Actor* a_caster, Rider& a_r, float a_dt)
		{
			const auto& cfg = Cfg();
			auto*       victim = RE::TESForm::LookupByID<RE::Actor>(a_r.held);
			a_r.holdLeft -= a_dt;
			if (!victim || victim->IsDead() || a_r.holdLeft <= 0.0f) {
				return false;
			}
			// Tether: another vine of this cast holding someone else.
			for (auto& o : g_live) {
				if (&o == &a_r || !o.vines || o.group != a_r.group || !o.held || o.held == a_r.held) {
					continue;
				}
				if (auto* other = RE::TESForm::LookupByID<RE::Actor>(o.held); other && !other->IsDead()) {
					const auto mid = (victim->GetPosition() + other->GetPosition()) * 0.5f;
					auto       to = mid - a_r.anchor;
					const float d = to.Unitize();
					a_r.anchor = a_r.anchor + to * std::min(d, cfg.vineTether * a_dt);
				}
				break;
			}
			auto        pull = a_r.anchor - victim->GetPosition();
			pull.z = 0.0f;
			const float off = pull.Length();
			if (off > 0.3f && cfg.vineHold > 0.0f) {
				pull = pull * (std::min(off * 4.0f, cfg.vineHold) / off);
				(void)Motion::Push(victim, pull);
			}
			a_r.pos = Ground(victim->GetPosition());
			a_r.dotWait -= a_dt;
			if (a_r.dotWait <= 0.0f) {
				a_r.dotWait = cfg.vineDotEvery;
				if (cfg.vineDotScale > 0.0f) {
					g_ownHit = true;
					const auto tick = [&](RE::TESFormID a_id) {
						auto* full = a_id ? RE::TESForm::LookupByID<RE::SpellItem>(a_id) : nullptr;
						auto* weak = full ? SpellForms::ForCast(full, a_caster, cfg.vineDotScale) : nullptr;
						if (weak && weak != full) {
							(void)VmBridge::CastSpell(a_caster, weak, victim);
						}
					};
					tick(a_r.spell);
					for (const auto id : a_r.payloads) {
						tick(id);
					}
					g_ownHit = false;
				}
				Kinetics::Track(victim, a_caster);
			}
			return true;
		}

		void End(Rider& a_r, const char* a_why)
		{
			if (a_r.mat) {
				VisualFx::OverlayBurst(a_r.pos, a_r.mat, 0.7f);
			}
			if (g_logged++ < 12) {
				REX::INFO("[SurfaceRide] rider ends ({}) after {:.1f} s at ({:.1f}, {:.1f}, {:.1f}).", a_why, a_r.age, a_r.pos.x,
					a_r.pos.y, a_r.pos.z);
			}
		}
	}

	void Init()
	{
		(void)Cfg();
		static bool ticking = false;
		if (ticking) {
			return;
		}
		ticking = true;
		SFCF::MainThread::PostPermanent([] {
			using Clock = std::chrono::steady_clock;
			static auto last = Clock::now();
			const auto  now = Clock::now();
			const float dt = std::chrono::duration<float>(now - last).count();
			last = now;
			if (dt > 0.0f && dt < 0.25f) {
				Update(dt);
			}
		}, "SurfaceRide");
		const auto& c = Cfg();
		REX::INFO("[SurfaceRide] ready ({:.1f} m/s, {:.0f} m budget, climbs to {:.0f} deg).", c.speed, c.range, c.climbDeg);
	}

	namespace
	{
		// a_shared: one pool of a_budget for all riders (Ember Torrent);
		// otherwise a_budget each.
		void Spawn(
			RE::Actor*                        a_caster,
			RE::TESFormID                     a_spell,
			const std::vector<RE::TESFormID>& a_payloads,
			const std::string&                a_material,
			const RE::NiPoint3&               a_at,
			const RE::NiPoint3&               a_normal,
			const RE::NiPoint3&               a_heading,
			std::uint32_t                     a_count,
			float                             a_fanRad,
			float                             a_budget,
			bool                              a_shared,
			bool                              a_spikes,
			bool                              a_torrent,
			bool                              a_vines = false,
			float                             a_power = 1.0f)
		{
			const auto& cfg = Cfg();
			const auto  casterId = a_caster->GetFormID();
			const auto  cap = std::max(cfg.maxPerCaster, a_count);
			while (static_cast<std::uint32_t>(std::ranges::count_if(g_live, [&](const Rider& r) { return r.caster == casterId; })) +
			           a_count > cap) {
				const auto oldest = std::ranges::find_if(g_live, [&](const Rider& r) { return r.caster == casterId; });
				if (oldest == g_live.end()) {
					break;
				}
				g_live.erase(oldest);
			}
			auto*       spell = RE::TESForm::LookupByID<RE::SpellItem>(a_spell);
			const auto  matId = FLP::Catalog::Lookup(a_material.empty() ? std::string("ember") : a_material);
			const auto  trail = a_vines ? HazardNamed(cfg.vineTrail, cfg.vineTrailScale) : TrailFor(spell);
			static std::uint32_t s_group = 0;
			const auto           group = ++s_group;
			const auto  spikeForm = a_spikes ? SpikeForm() : 0;
			const auto  shared = a_shared ? std::make_shared<float>(a_budget) : nullptr;
			for (std::uint32_t i = 0; i < a_count; ++i) {
				Rider r;
				r.caster = casterId;
				r.spell = a_spell;
				r.payloads = a_payloads;
				r.mat = matId ? *matId : 0u;
				r.trail = trail;
				r.spikes = a_spikes;
				r.spikeForm = spikeForm;
				r.torrent = a_torrent;
				r.vines = a_vines;
				r.group = group;
				r.power = a_power;
				r.sinceTrail = cfg.trailEvery;  // first drop where it lands
				r.pos = a_at;
				r.normal = a_normal;
				const float off = a_count > 1 ?
					(static_cast<float>(i) / static_cast<float>(a_count - 1) - 0.5f) * a_fanRad : 0.0f;
				r.heading = Tangent(Rotate(a_heading, a_normal, off), a_normal, a_heading);
				r.pool = shared ? shared : std::make_shared<float>(a_budget);
				g_live.push_back(std::move(r));
			}
			if (matId) {
				VisualFx::OverlayBurst(a_at, *matId, a_torrent ? 1.0f : 0.6f);
			}
			REX::INFO("[SurfaceRide] {:08X} grounds {} {}(s) at ({:.1f}, {:.1f}, {:.1f}), n=({:.2f}, {:.2f}, {:.2f}), {:.1f} m {}, trail {:08X}.",
				casterId, a_count, a_vines ? "vine" : (a_torrent ? "fire wall" : (a_spikes ? "spike wave" : "rider")), a_at.x, a_at.y, a_at.z,
				a_normal.x, a_normal.y, a_normal.z, a_budget, a_shared ? "shared" : "each", trail);
		}

		// ---- Ember Torrent: the shot flies as the base spell, then splits.
		using Clock = std::chrono::steady_clock;

		struct Torrent
		{
			RE::TESFormID                     caster{ 0 };
			RE::TESFormID                     spell{ 0 };
			std::vector<RE::TESFormID>        payloads;
			std::vector<const RE::SpellItem*> spells;  // to match OnApply
			std::string                       material;
			float                             power{ 1.0f };
			RE::NiPoint3                      from{};
			RE::NiPoint3                      aimed{};
			Clock::time_point                 until{};
		};

		std::mutex           g_torrentLock;
		std::vector<Torrent> g_torrents;

		void Split(const Torrent& a_t, const RE::NiPoint3& a_at)
		{
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(a_t.caster);
			if (!caster || caster->IsDead()) {
				return;
			}
			const auto& cfg = Cfg();
			auto        land = WorldRay::Cast(a_at + kUp * 1.0f, a_at - kUp * 4.0f);
			if (!land.hit) {
				if (g_logged++ < 12) {
					REX::INFO("[SurfaceRide] torrent found no ground under ({:.1f}, {:.1f}, {:.1f}).", a_at.x, a_at.y, a_at.z);
				}
				return;
			}
			const auto normal = SafeNormal(land, kUp);
			const auto heading = Tangent(land.point - a_t.from, normal, kUp);
			Spawn(caster, a_t.spell, a_t.payloads, a_t.material, land.point, normal, heading, cfg.torrentWalls,
				cfg.torrentSpread * std::numbers::pi_v<float> / 180.0f, cfg.torrentPool * std::clamp(a_t.power, 0.5f, 2.0f), true,
				false, true);
		}

		// Shot life ran out without landing on a body: split where it was aimed.
		void TickTorrents()
		{
			std::vector<Torrent> due;
			{
				std::scoped_lock lock(g_torrentLock);
				const auto       now = Clock::now();
				for (auto it = g_torrents.begin(); it != g_torrents.end();) {
					if (now >= it->until) {
						due.push_back(std::move(*it));
						it = g_torrents.erase(it);
					} else {
						++it;
					}
				}
			}
			for (const auto& t : due) {
				Split(t, t.aimed);
			}
		}

		// The wall's pool is spent: a last burst where it stands.
		void Burst(RE::Actor* a_caster, Rider& a_r)
		{
			const auto& cfg = Cfg();
			if (cfg.torrentBurst <= 0.0f) {
				return;
			}
			if (a_r.mat) {
				VisualFx::OverlayBurst(a_r.pos, a_r.mat, 1.1f);
			}
			*a_r.pool = std::max(*a_r.pool, 0.0f) + 1000.0f;  // a burst is never stopped by the hit cost
			for (auto* v : Targeting::ActorsNearPoint(a_caster, a_r.pos, cfg.torrentBurst, a_caster)) {
				if (v && !v->IsDead() && v->IsHostileToActor(a_caster) && !Seen(a_r, v->GetFormID())) {
					Strike(a_caster, a_r, v);
				}
			}
			*a_r.pool = 0.0f;
		}

		// A torrent wall leaps to reach a hostile standing above it (a ledge, a crate).
		void ReachUp(RE::Actor* a_caster, Rider& a_r)
		{
			const auto& cfg = Cfg();
			if (a_r.leaping || *a_r.pool < cfg.leapCost) {
				return;
			}
			for (auto* a : Targeting::ActorsNearPoint(a_caster, a_r.pos, cfg.seek, a_caster)) {
				if (!a || a->IsDead() || !a->IsHostileToActor(a_caster) || Seen(a_r, a->GetFormID())) {
					continue;
				}
				const auto  to = a->GetPosition() - a_r.pos;
				const float dz = to.z;
				RE::NiPoint3 flat{ to.x, to.y, 0.0f };
				const float  dist = flat.Unitize();
				if (dz < cfg.torrentJump || dist < 0.5f) {
					continue;
				}
				const float vz = std::sqrt(2.0f * kGravity * (dz + 0.75f));
				const float t = vz / kGravity * 1.6f;
				*a_r.pool -= cfg.leapCost;
				a_r.leaping = true;
				a_r.air = 0.0f;
				a_r.vel = flat * (dist / t) + kUp * vz;
				return;
			}
		}
	}

	void ArmTorrent(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		const std::vector<RE::SpellItem*>* a_payloads,
		const std::string&                 a_material,
		float                              a_power)
	{
		if (!a_caster || !a_spell || !WorldRay::Ready()) {
			return;
		}
		const auto& cfg = Cfg();
		Torrent     t;
		t.caster = a_caster->GetFormID();
		t.spell = a_spell->GetFormID();
		t.spells.push_back(a_spell);
		if (a_payloads) {
			for (auto* p : *a_payloads) {
				if (p && p != a_spell) {
					t.payloads.push_back(p->GetFormID());
					t.spells.push_back(p);
				}
			}
		}
		t.material = a_material;
		t.power = a_power;
		t.from = a_caster->GetPosition();
		if (!WorldRay::AimPoint(a_caster, cfg.castReach * 2.0f, t.aimed)) {
			const float yaw = a_caster->GetAngleZ();
			t.aimed = t.from + RE::NiPoint3{ std::sin(yaw), std::cos(yaw), 0.0f } * (cfg.castReach * 0.5f);
		}
		const float secs = t.aimed.GetDistance(t.from) / cfg.torrentFlight;
		t.until = Clock::now() + std::chrono::milliseconds(static_cast<int>(std::clamp(secs, 0.05f, 10.0f) * 1000.0f));
		std::scoped_lock lock(g_torrentLock);
		std::erase_if(g_torrents, [&](const Torrent& o) { return o.caster == t.caster; });  // one shot in flight per caster
		g_torrents.push_back(std::move(t));
	}

	void OnApply(RE::Actor* a_caster, const RE::SpellItem* a_spell, RE::TESObjectREFR* a_target)
	{
		if (g_ownHit || !a_caster || !a_spell || !a_target || a_target == a_caster) {
			return;
		}
		Torrent hit;
		{
			std::scoped_lock lock(g_torrentLock);
			const auto it = std::ranges::find_if(g_torrents, [&](const Torrent& t) {
				return t.caster == a_caster->GetFormID() && std::ranges::find(t.spells, a_spell) != t.spells.end();
			});
			if (it == g_torrents.end()) {
				return;
			}
			hit = std::move(*it);
			g_torrents.erase(it);
		}
		Split(hit, a_target->GetPosition());
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		const std::string&                 a_material,
		float                              a_power,
		bool                               a_spikes,
		bool                               a_vines)
	{
		if (!a_caster || !a_spell || !WorldRay::Ready()) {
			return false;
		}
		const auto& cfg = Cfg();

		// Where the cast meets the world: the aim point, or straight down in
		// front of the caster when aiming at open sky.
		const auto   base = a_caster->GetPosition();
		const auto   muzzle = Muzzle::From(a_caster, base + kUp * 1.2f);
		RE::NiPoint3 at{};
		RE::NiPoint3 aimDir{};
		if (WorldRay::AimPoint(a_caster, cfg.castReach, at)) {
			aimDir = at - muzzle;
		} else {
			const float yaw = a_caster->GetAngleZ();
			aimDir = { std::sin(yaw), std::cos(yaw), 0.0f };
			at = base + aimDir * 3.0f + kUp * 1.0f;
		}
		if (aimDir.Unitize() <= 0.0f) {
			aimDir = { 0.0f, 1.0f, 0.0f };
		}
		// Re-find the surface (and its normal) just in front of the aim point.
		auto land = WorldRay::Cast(at - aimDir * 0.5f, at + aimDir * 0.5f);
		if (!land.hit) {
			land = WorldRay::Cast(at + kUp * 1.0f, at - kUp * 4.0f);
		}
		if (!land.hit) {
			if (g_logged++ < 12) {
				REX::INFO("[SurfaceRide] no surface near the aim point; casting normally.");
			}
			return false;
		}
		const auto normal = SafeNormal(land, kUp);
		// Head away from the caster across the surface.
		auto away = land.point - base;
		const auto heading = Tangent(away, normal, aimDir);

		std::vector<RE::TESFormID> payloads;
		if (a_payloads) {
			for (auto* p : *a_payloads) {
				if (p && p != a_spell) {
					payloads.push_back(p->GetFormID());
				}
			}
		}
		if (a_vines) {
			const auto count = std::clamp<std::uint32_t>(std::max(a_projectiles, cfg.vineCount), 1, 8);
			Spawn(a_caster, a_spell->GetFormID(), payloads, a_material, land.point, normal, heading, count,
				cfg.vineSpread * std::numbers::pi_v<float> / 180.0f, cfg.vineLength * std::clamp(a_power, 0.5f, 2.0f), false,
				false, false, true, a_power);
			return true;
		}
		const auto  count = std::clamp<std::uint32_t>(a_projectiles, 1, cfg.maxPerCaster);
		const float budget = cfg.range * std::clamp(a_power, 0.5f, 2.0f) / std::sqrt(static_cast<float>(count));
		Spawn(a_caster, a_spell->GetFormID(), payloads, a_material, land.point, normal, heading, count,
			cfg.fanDeg * std::numbers::pi_v<float> / 180.0f, budget, false, a_spikes, false);
		return true;
	}

	void Update(float a_seconds)
	{
		TickTorrents();
		if (g_live.empty() || a_seconds <= 0.0f) {
			return;
		}
		const auto& cfg = Cfg();
		for (auto it = g_live.begin(); it != g_live.end();) {
			auto& r = *it;
			auto* caster = r.caster ? RE::TESForm::LookupByID<RE::Actor>(r.caster) : nullptr;
			if (!caster || caster->IsDead()) {
				it = g_live.erase(it);
				continue;
			}
			if (!r.vines && !r.torrent && !r.spikes) {
				SpellArt::Show(r.visualTicket, SpellArt::Kind::Board, r.caster, r.pos, r.heading, r.normal);
			}
			r.age += a_seconds;
			const auto before = r.pos;

			if (r.vines && r.held) {
				if (!Hold(caster, r, a_seconds)) {
					Bloom(caster, r);
					End(r, "bloomed");
					it = g_live.erase(it);
					continue;
				}
				++it;
				continue;
			}

			if (r.leaping) {
				r.air += a_seconds;
				r.vel.z -= kGravity * a_seconds;
				const auto next = r.pos + r.vel * a_seconds;
				if (const auto h = WorldRay::Cast(r.pos, next); h.hit && Climbable(SafeNormal(h, kUp))) {
					r.pos = h.point;
					r.normal = SafeNormal(h, kUp);
					r.heading = Tangent(r.vel, r.normal, r.heading);
					r.leaping = false;
					r.air = 0.0f;
					if (r.mat) {
						VisualFx::OverlayBurst(r.pos, r.mat, 0.35f);
					}
				} else {
					r.pos = next;
				}
				if (r.leaping && r.air > kMaxAir) {
					End(r, "fell");
					it = g_live.erase(it);
					continue;
				}
			} else {
				Steer(caster, r, a_seconds);
				if (r.torrent) {
					ReachUp(caster, r);
				}
				// Sub-steps keep each ray short at high speed.
				const float total = (r.vines ? cfg.vineSpeed : cfg.speed) * a_seconds;
				const int   steps = std::clamp(static_cast<int>(std::ceil(total / 0.5f)), 1, 6);
				bool        grounded = true;
				for (int s = 0; s < steps && grounded; ++s) {
					grounded = Step(r, total / static_cast<float>(steps));
				}
				if (!grounded) {
					if (r.vines) {
						Bloom(caster, r);  // a vine does not leap: it roots where the ground ends
						End(r, "edge");
						it = g_live.erase(it);
						continue;
					}
					if (*r.pool >= cfg.leapCost) {
						*r.pool -= cfg.leapCost;
						r.leaping = true;
						r.air = 0.0f;
						r.vel = r.heading * cfg.speed + kUp * cfg.leapUp;
					} else {
						End(r, "edge");
						it = g_live.erase(it);
						continue;
					}
				}
			}

			const float moved = r.pos.GetDistance(before);
			DropTrail(caster, r, moved);
			g_travel += moved;
			Triggers::SampleSpeed(moved / a_seconds);
			if (r.mat) {
				VisualFx::Trail(r.pos + r.normal * 0.1f, r.heading, r.mat);
			}

			if (r.spikes) {
				RaiseSpikes(caster, r, a_seconds);
			}
			for (auto* victim : r.spikes ? std::vector<RE::Actor*>{} : Targeting::ActorsNearPoint(caster, r.pos, cfg.hitRadius, caster)) {
				if (!victim || victim->IsDead() || Seen(r, victim->GetFormID())) {
					continue;
				}
				if (r.vines) {
					// Vines only take hold of hostiles, and one body each.
					if (victim->IsHostileToActor(caster) && !r.held) {
						Latch(caster, r, victim);
					}
					continue;
				}
				if (victim->IsHostileToActor(caster)) {
					Strike(caster, r, victim);
				} else {
					Graze(caster, r, victim);
				}
			}

			if (*r.pool <= 0.0f) {
				if (r.torrent) {
					Burst(caster, r);
				}
				if (r.vines) {
					if (r.held) {
						++it;  // the hold runs on its own clock
						continue;
					}
					Bloom(caster, r);
				}
				End(r, "spent");
				it = g_live.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	float ConsumeTravel()
	{
		const float t = g_travel;
		g_travel = 0.0f;
		return t;
	}

	void Clear()
	{
		g_live.clear();
		g_travel = 0.0f;
	}
}
