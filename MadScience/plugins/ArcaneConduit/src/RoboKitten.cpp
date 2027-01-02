#include "../../CreatureMount/src/LivingHull.h"
#include "RoboKitten.h"
#include "Possess.h"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>
#include <ShlObj.h>

#include "Audio.h"
#include "EmitQueue.h"
#include "SurfaceMesh.h"
#include "../../CreatureMount/src/Mount.h"
#include "Targeting.h"
#include "VmBridge.h"
#include "WorldRay.h"
#include "../../CombatShields/Guard.h"
#include "../../CombatShields/WallPounce.h"
namespace WallJump = CombatShields::WallPounce;
namespace DW::Akimbo { CombatShields::Bash::Pose HeldShield(RE::Actor*,const char*,bool); }
#include "PlanetContext.h"
#include "DragonBreath.h"
#include "ElectricCharge.h"
#include "DynamicAV.h"
#include "EmitQueue.h"
#include "Kinetics.h"
#include "VisualFx.h"
#include "MaterialCatalog.h"
#include "Util/FormLookup.h"

#include "Util/Bus.h"
#include "Util/Ini.h"
#include "Util/TickProfile.h"
#include "Util/EditorIDIndex.h"
#include "Util/MainThread.h"
#include "Util/ProcessActors.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSScriptUtil.h"
#include "RE/G/GameVM.h"
#include "RE/I/IAnimationGraphManagerHolder.h"
#include "RE/I/INISettingCollection.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESRace.h"
#include "RE/T/TESNPC.h"
#include "RE/B/BGSListForm.h"
#include "RE/T/TESObjectARMO.h"
#include "RE/T/TESWorldSpace.h"

#include "REX/LOG.h"

#include <filesystem>
#include <fstream>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <format>
#include <array>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::RoboKitten
{
	namespace
	{
		// Actors near the player. Not SFCF::ProcessActors: on 1.16.244 its process lists come back empty (the
		// 2026-12-07 kitten test scanned 0 actors every time, so no kitten was ever found). Targeting's
		// ActorsNearPoint also walks the player's cell, which works (hostile lookups use it).
		template <class F>
		void ForEachNearbyActor(float a_range, F&& a_fn)
		{
			// Raw walk of the player's cell, no filter: Targeting::ActorsNearPoint drops dead / downed actors, and the
			// 2026-12-07 QASmoke run met the player and a spawned rat but never the kitten.
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			a_fn(player);
			auto* cell = player->parentCell;
			if (!cell) {
				return;
			}
			const auto p = player->GetPosition();
			cell->ForEachReferenceInRange(RE::NiPoint3A(p.x, p.y, p.z), a_range, [&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
				auto* a = a_ref ? a_ref->As<RE::Actor>() : nullptr;
				if (a && a != player) {
					a_fn(a);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}
	}

	namespace
	{
		constexpr std::string_view kRace = "Arc_Race_RoboKitten";
		constexpr auto kScript = "arc_robokitten";
		constexpr auto kUiScript = "arc_robokitten_ui";   // OSF UI command wheel (optional: needs OSF UI)
		bool           g_uiBound{ false };

		// --- tuning (seconds / metres; first values, tune in game) ---------------------
		// Body size against the body the brain's own measures were tuned on (2026-12-11). Those were taken on the
		// 0.95 m kitten (kitten_gaits.WORLD_SCALE 2.8: back 0.33 m high, head 0.16 m up, 0.3 m wide). The user chose
		// the real size (0.34 m, WORLD_SCALE 1.0), so every measure of the kitten's OWN body is multiplied by this:
		// back height, head height, whisker reach, how deep it wades before it swims, how far its origin sits off a
		// seat. Distances in the world (follow, ranges, the player's shoulder) are not body measures and stay.
		// A set built at another size: WORLD_SCALE / 2.8 here, and kitten_dock_assets.py --scale to match.
		constexpr float kBody = 1.0f / 2.8f;
		constexpr float kDecide = 0.25f;        // ladder interval
		constexpr float kScan = 2.0f;           // look for new kittens
		constexpr float kFoeRange = 25.0f;      // foes this close to the player count
		constexpr float kRetreatHealth = 0.40f; // Broodmother FleeWhenLowHP
		constexpr float kRetreatTime = 4.0f;
		// Self-repair (user, 2026-12-12: "if dropped to at least 20% health the robo kitten will flee from hostiles and hide
		// somewhere where it starts a repair process that repairs it to 40% over time"; "how fast this can repair depends on
		// reserves and drains those reserves if any exist by x"). Rates are share of full health per second; the reserve cost
		// is tail reserve per 1 % healed. INI [RoboKitten] fSelfRepairFast / fSelfRepairSlow / fSelfRepairReserveCost.
		constexpr float kSelfRepairStart = 0.20f;   // at or below this
		constexpr float kSelfRepairTo = 0.40f;      // repairs up to this
		constexpr float kSelfRepairSafe = 8.0f;     // a hostile this close to the kitten: (re)hide before repairing
		constexpr float kSelfRepairScan = 15.0f;    // hostiles this close count
		constexpr float kSelfRepairRehide = 3.0f;   // ask for a new hiding place at most this often
		constexpr float kTauntCooldown = 12.0f;
		constexpr float kGuardRange = 6.0f;     // foe this close to the player while on the player
		constexpr float kStrike = 1.2f;         // hit-and-run: strike window
		constexpr float kWithdraw = 1.8f;       // ... then back to the player
		constexpr float kFollowFar = 4.0f;      // start following beyond this
		constexpr float kFollowStop = 1.5f;     // stop this close
		constexpr float kFollowStopSneak = 1.0f;
		constexpr float kFollowReissue = 2.0f;  // (unused since the own follow package, 2026-12-09)
		// Own follow package (Arc_Pack_KittenFollowPlayer, on while Arc_AV_KittenFollowOn = 1) does the following.
		// The brain only watches it: farther than this and not closing in = stuck -> brief steering.
		constexpr float kPackageFollowFar = 12.0f;
		constexpr float kPackageFollowStop = 2.0f;
		constexpr float kAttackOrderTime = 15.0f;
		// navmesh fallback
		constexpr float kProgressWindow = 5.0f;  // uninterrupted standstill before attempting recovery
		constexpr float kProgressMin = 0.06f;    // ignore contact jitter, count even slow detours
		constexpr float kNoNavHold = 3.0f;       // steer this long, then give the engine another try (user 2026-12-09:
		                                          // steering is a brief worst-case fallback, never the way it walks)
		// 2026-12-12 (user: "the buggy motion is swapping between normal movement and the failsafe"): after the
		// failsafe hands back, the engine gets this long on its own before the failsafe may take over again.
		constexpr float kEngineGrace = 4.0f;
		constexpr int   kSteerBlockLimit = 6;    // failsafe legs refused by walls / missing floor before it gives up
		constexpr float kSteerRun = 2.8f;        // m/s on the surface map
		constexpr float kSteerSneak = 0.9f;
		constexpr float kReroute = 1.0f;         // re-plan at most this often (the map and the goal move)
		// stealth missions (user, 2026-12-07: "stealth missions")
		constexpr float kScoutAim = 40.0f;       // scout point: where the player aims, up to this far
		constexpr float kScoutAhead = 20.0f;     // ... or this far ahead when the aim hits nothing
		constexpr float kScoutLook = 4.0f;       // seconds it watches at the point
		constexpr float kScoutRadius = 25.0f;    // hostiles this close to it are reported
		constexpr float kSnatchPick = 2.5f;      // items this close to the aim point can be snatched
		constexpr float kSnatchReach = 1.0f;
		constexpr float kHuntReach = 1.6f;       // strike from this close
		constexpr float kMissionTime = 45.0f;    // give up after this long
		constexpr float kMissionReissue = 3.0f;  // re-issue the engine path this often
		constexpr auto  kTopicMission = "Companion.Kitten.Mission";
		constexpr float kSeenCheck = 1.0f;       // ask the engine's detection (Papyrus IsDetectedBy) this often
		constexpr int   kSeenAsk = 3;            // ... about this many nearest hostiles
		constexpr float kWitnessRange = 15.0f;   // bystanders this close can witness a snatch
		constexpr float kMarkSeconds = 15.0f;    // scouted hostiles glow (Recon targeting shader) this long
		// cover (ankle-biter withdraw, user 2026-12-07: "finding cover after attacking")
		constexpr float kCoverMin = 1.5f, kCoverMax = 8.0f;   // cover spots this far from the kitten
		constexpr float kCoverFoeMin = 3.0f;                  // ... and at least this far from the foe
		constexpr int   kCoverTries = 12;                     // sight-line casts per search
		constexpr float kCoverWithdraw = 2.6f;                // withdraw phase when hiding (vs kWithdraw to the player)
		// perching (user, 2026-12-07: "jump from location to location including on barrels")
		constexpr float kPerchStill = 4.0f;      // the player stood still this long
		constexpr float kPerchRange = 3.5f;      // tops this close to the player
		constexpr float kPerchRiseMax = 1.1f;    // and at most this far above the kitten (one jump)
		constexpr float kPerchLeave = 3.0f;      // the player moved this far: come down and follow
		// pounce (wheel GADGETS)
		constexpr float kPounceRange = 5.0f;     // leap from this close
		constexpr float kPounceCooldown = 8.0f;
		// shoulder ride (user, 2026-12-07: "having the kitten mount the player could be an interesting design")
		constexpr float kRideReach = 6.0f;       // mount from this close
		constexpr const char* kRideNode = "L_Clavicle";
		constexpr float kRideUp = 0.14f * kBody; // sits this far above the clavicle node (its own leg height)
		constexpr float kRideBack = 0.06f * kBody + 0.02f;   // and this far behind it (out of the first-person view)
		// climbing creatures (user, 2026-12-07: "climbing living entities ... turn foes against each other by getting
		// them to fire at it")
		constexpr float kClimbFaceEnd = 0.70f;
		constexpr float kClingReach = 6.0f;        // climb a big foe this close
		constexpr float kClingTime = 8.0f;         // cling this long, then drop off
		constexpr float kClingCooldown = 12.0f;
		// riding a creature on order (user, 2026-12-08: the creatures' Mount_ points, "so the kitten can mount them").
		// Astra's creature rigs give every creature Mount_Saddle and Mount_BackCargo nodes (+ P- connect points).
		constexpr float kMountHop = 1.6f;          // hop onto the seat from this close
		constexpr float kMountWalk = 40.0f;        // walks over from up to this far; farther: refused
		constexpr const char* kMountSeats[] = { "Mount_KittenPerch_Cockpit", "Mount_KittenPerch_01", "Mount_KittenPerch_02", "Mount_KittenPod", "Mount_Saddle", "Mount_BackCargo" };
		constexpr float kMountSizeRatio = 1.25f;   // the mount's seat must be this many times the kitten's back height
		constexpr float kMountOwnBack = 0.30f * kBody;   // the kitten's back height when its rig has no Mount_Saddle
		constexpr float kInfightCooldown = 4.0f;   // per mount: at most one infight order this often
		// swimming (user, 2026-12-07: "also being able to swim if needed"). Its animation bank has no swim states, so
		// the brain floats and paddles it: head above the surface, toward its goal.
		constexpr float kSwimDepth = 0.12f * kBody;   // water this deep over its feet: swim (about a third of its height)
		constexpr float kSwimFloat = 0.12f * kBody;   // feet this far under the surface while swimming
		constexpr float kSwimSpeed = 1.3f;         // m/s
		constexpr float kPaddleEvery = 0.9f;       // paddle sound
		// Paw taps (2026-12-11: robokitten_step had a file and nothing played it; the clips carry no footstep events
		// the game turns into sound). The brain taps in time with the travel it measures: a slow patter at a walk,
		// a quick one at a run. Sound() already keeps it silent while the player sneaks or a mission runs; the
		// kitten's own stealth stance is silent too (soft paws).
		constexpr float kStepWalk = 0.26f;         // seconds between taps at a walk
		constexpr float kStepRun = 0.13f;          // ... at a run
		constexpr float kStepMinSpeed = 0.25f;     // m/s: slower than this is shuffling on the spot
		constexpr float kStepRunSpeed = 2.3f;      // m/s: the stance switch's own walk / run threshold
		constexpr float kRideHeight = 1.45f;     // seat height above the player's feet when the bone is not usable
		constexpr float kRideSide = 0.17f;       // left of the player's centre line   // out: form = kitten, value = MissionEvent, other = ref
		// jump-away (melee hit)
		constexpr float kMeleeRange = 3.0f;      // an attacker this close hit in melee
		// ankle slash (design "Ankle-biter"): every melee hit the kitten lands slows the victim
		constexpr float kHobbleStep = 30.0f;     // SpeedMult points per slash
		constexpr float kHobbleMax = 50.0f;      // stacked cap
		constexpr float kHobbleTime = 4.0f;
		constexpr float kSlashCooldown = 0.5f;   // one slash per victim per this (a swing can send several hits)
		// playing with loose weapons (user idea 2026-12-07: "play with the weapons that drop")
		constexpr float kPlayRange = 8.0f;       // toys this close to the kitten
		constexpr float kPlayCooldown = 90.0f;   // between play sessions
		constexpr float kPlayTime = 20.0f;       // loses interest after this long
		constexpr float kBatEvery = 1.6f;
		constexpr int   kPlayBats = 3;
		constexpr float kBatForce = 10.0f;       // Havok impulse magnitude (play); a disarm bat is 25 (Papyrus)
		constexpr int   kGiftChance = 35;        // % : after playing, brings the weapon to the player
		// stuck follower (known follower-mod limit: a follower stuck > 12 m away gets moved to the player). The kitten
		// steers first (SurfaceMesh); this teleport is the last resort, done only out of the player's sight.
		constexpr float kCatchUpRange = 12.0f;
		constexpr float kCatchUpStuck = 6.0f;    // seconds without moving 0.5 m
		// SIKU-style care and growth (user, 2026-12-07)
		constexpr float kAlertCooldown = 20.0f;  // warning chirp when foes show up, at most this often
		constexpr float kXPKill = 20.0f, kXPAssist = 5.0f, kXPWorld = 40.0f, kXPMission = 25.0f;
		constexpr float kAssistRange = 15.0f;    // a foe dying this close to a fighting kitten is an assist
		constexpr float kPetReach = 4.0f;
		// Body size (2026-12-11, user: "Real kitten, ~0.35 m"): the pod is built at kitten_gaits.WORLD_SCALE / 2.8 of
		// its fit (kitten_dock_assets.py --scale), so its distances shrink with it. 1.0 = the 0.95 m kitten's pod.
		constexpr float kPodScale = kBody;
		constexpr float kDockFront = 0.45f + 1.25f * kPodScale;   // the spot on the floor in front of the pod it walks to and hops from
		constexpr float kDockReach = 0.30f + 1.7f * kPodScale;    // the charging pod's pedestal is solid out to ~1.05 m x kPodScale
		constexpr float kDockCharge = 4.0f;                // tail reserve per second while it naps on the dock
		constexpr float kSpotReach = 0.9f;   // this close to an assigned free spot: settle in (UseSpot)
		constexpr float kSpotRetry = 4.0f;   // ask UseSpot again after this long without an answer
		constexpr float kBondRead = 5.0f;        // re-read the bond actor value this often
		// scavenging (SIKU "digs up credits, digipicks, med packs"): a short sniff around while calm
		constexpr float kScavFirst = 120.0f;     // first trip this long after meeting it
		constexpr float kScavMin = 180.0f, kScavMax = 300.0f;   // then every 3-5 minutes
		constexpr float kScavOut = 8.0f;         // metres from the player
		constexpr float kScavSniff = 3.0f;
		constexpr float kScavTrip = 14.0f;       // give up on reaching the spot after this long
		// tricks (wheel TRICKS)
		constexpr float kTailSpin = 2.5f;        // chase its tail: seconds, 1.5 turns a second
		constexpr float kStareTime = 6.0f;
		constexpr float kHopDist = 2.5f;

		constexpr auto kTopicState = "Companion.Kitten.State";
		constexpr auto kTopicOpening = "Companion.Kitten.Opening";
		constexpr auto kTopicTaunt = "Companion.Kitten.Taunt";
		constexpr auto kTopicCommand = "Companion.Kitten.Command";
		constexpr auto kTopicHit = "Companion.Kitten.Hit";   // out: form = kitten, other = attacker, value = direction 0..359 deg

		// Hit reactions (user, 2026-12-07: "the kitten should have hit reactions"). The donor creature bank has
		// stagger clips only (no light flinch set) and the engine staggers only on heavy hits, so every hit
		// plays vanilla ActionStaggerStart through Papyrus PlayIdleAction, with the graph's staggerDirection /
		// staggerMagnitude set first, which picks the kitten's stagger_f/b/l/r clip.
		constexpr std::uint32_t kActionStaggerStart = 0x000138D2;   // Starfield.esm AACT ActionStaggerStart
		constexpr float         kHitReactCooldown = 0.9f;          // no stun-lock: at most one reaction per this
		constexpr float         kHitReactMagnitude = 0.35f;        // light: a flinch, not a knock-down

		struct PendingHit
		{
			std::uint32_t target{ 0 };
			std::uint32_t cause{ 0 };
		};
		std::mutex              g_hitLock;
		std::vector<PendingHit> g_hits;   // filled by the hit sink (any thread), drained on the main tick

		struct GearCache
		{
			struct Shape {
				RE::NiPointer<RE::NiAVObject> object;
				std::size_t index;
			};
			RE::NiAVObject* root{}; // identity only
			std::vector<Shape> shapes;
			RE::NiPointer<RE::NiAVObject> com;
			float retryAt{};
			int scans{};
		};

		struct Kitten
		{
			std::uint32_t id{ 0 };
			// Pull-back trace (2026-12-12, user: "robo kitten still has the rollback bug"): last position, smoothed velocity,
			// and which of our ticks last called SetPosition.
			// Compare the actual post-write position to next tick's entry before any new movement.
			RE::NiPoint3 steerWritten{}, steerDirection{};
			bool steerSample{ false };
			bool ownsMovementBlock{ false };
			GearCache gearCache;
			RE::NiPoint3 lastDrawOffset{}, lastBodyOffset{};
			bool drawSample{}, drawNative{};
			RE::NiPoint3 drawActor{};
			float drawStart{}, drawTravel{}, peakBodyForward{}, peakBodyStep{};
			unsigned nativeWindows{};
			int drawFrames{};
			float peakRootBack{}, peakBodyBack{};
			RE::NiPoint3 dockApproach{};
			RE::NiPoint3  tracePos{}; RE::NiPoint3 traceVel{}; bool traceHas{ false }; const char* setBy{ "none" };
			float         setAt{ -100.0f }; float traceWindow{ 0.0f }; int traceLogged{ 0 };
			bool          befriended{ false };
			std::int32_t  voice{ 0 };           // voice layer value on the graph (VoiceClip), 0 = silent
			float         voiceUntil{ 0.0f };   // when the mouth goes back to rest
			float         voiceSentAt{ -1.0f }; // last time the value was written (re-sent after a 3D reload)
			bool          wasDown{ false };     // was powered down: the next time it stands it plays the reboot sound
			bool          tailReady{ false };   // tail raised into the scorpion arch for an aimed tail action (graph layer)
			float         tailReadyUntil{ 0.0f };   // stays raised until then after the last aimed action
			float         tailReadySentAt{ -1.0f }; // last write of the graph value (re-sent after a 3D reload)
			Mode          mode{ Mode::kNone };
			std::uint32_t target{ 0 };
			float         phaseUntil{ 0.0f };   // harass strike/withdraw phase end
			float         retreatUntil{ 0.0f };
			bool          selfRepair{ false };    // kSelfRepair: hiding / repairing to kSelfRepairTo
			int           holdPinned{ -1 };       // Hold order: restrained in place (1), free (0), not sent yet this session (-1)
			float         selfRepairHideAt{ -100.0f };   // next allowed hiding request
			float         selfRepairLogAt{ 0.0f };
			float         tauntReadyAt{ 0.0f };
			float         followAt{ 0.0f };     // next allowed follow re-issue
			bool          waiting{ false };     // Wait command
			bool          hidden{ false };      // Stay hidden command
			std::uint32_t tauntTarget{ 0 };     // Distract command with a chosen foe
			// Tail weapons (2026-12-09): a "Tail shot" order aims the tail first, then fires.
			std::uint32_t tailShotTarget{ 0 };  // ordered target; 0 = no shot pending or running
			int           tailShotKind{ 0 };    // 2 laser, 3 flamer (as fitted when ordered)
			std::uint32_t tailTrackingID{};     // target whose position is being published to the tail aim layer
			float         tailSampleAt{ 0.0f };  // next tail aim log line
			float         tailShotAt{ 0.0f };   // fire once the tail had this long to aim
			int           laserLeft{ 0 };       // pulses still to fire in this burst
			float         laserNextAt{ 0.0f };
			float         flameUntil{ 0.0f };   // the flamer spray ends (DragonBreath::Release) at this time
			bool          flaming{ false };
			std::uint32_t siphonOn{ 0 };        // latched siphon target (after the dart landed)
			float         siphonUntil{ 0.0f };
			float         siphonCheckAt{ 0.0f };
			float         siphonPulseAt{ 0.0f };
			float         siphonDrained{ 0.0f };
			bool          siphonContact{ false }; // energy leech: latched by contact while attached to a machine
			float         superDecayAt{ 0.0f };   // last supercharge burn step
			bool          clawGlow{ false };      // charge glow shown for supercharged claws
			bool          superActive{ false };   // the stored charge is being released (wheel: Supercharge)
			bool          holdPower{ false };     // wheel: Hold power: every drained point goes into the stored charge
			float         appliedSpeed{ 0.0f }; // SpeedMult modifier this module applied (debuff)
			float         appliedClaws{ 0.0f }; // UnarmedDamage modifier this module applied (debuff, blade bonus)
			std::uint32_t orderTarget{ 0 };     // Attack command
			float         orderUntil{ 0.0f };
			float         hitReadyAt{ 0.0f };   // next allowed hit reaction

			// Navmesh fallback (SurfaceMesh::Route). The brain asks to move toward moveGoal (0 = the
			// player) through Follow / Attack; when the engine's pathing makes no progress (no navmesh
			// here, or a top it cannot path onto), the kitten is steered natively along the surface map.
			bool                                moving{ false };
			std::uint32_t                       moveGoal{ 0 };
			float                               moveStop{ 1.5f };
			RE::NiPoint3                        lastPos{};
			float                               progressAt{ 0.0f };
			bool                                noNav{ false };
			bool                                wantFollow{ false };   // the ladder chose "follow the player" this decide step
			int                                 followOn{ -1 };        // last SetFollow sent: -1 unknown, 0 off, 1 on
			float                               noNavUntil{ 0.0f };
			float                               engineGraceUntil{ 0.0f };   // no new failsafe before this (kEngineGrace)
			int                                 steerBlocks{ 0 };           // failsafe moves refused by the collision check
			RE::NiAVObject*                     thrustRoot{ nullptr };      // 3D root the thrust cone nodes were found under
			RE::NiAVObject*                     thrustL{ nullptr };         // RoboKitten_ThrustL / _ThrustR (job robo_kitten_v3b)
			RE::NiAVObject*                     thrustR{ nullptr };
			bool                                thrustShown{ false };
			std::vector<SurfaceMesh::Waypoint>  path;
			std::size_t                         leg{ 0 };
			bool                                legActive{ false };
			RE::NiPoint3                        legFrom{};
			float                               legT{ 0.0f }, legDur{ 0.0f };
			float                               routedAt{ -100.0f };
			bool                                hopping{ false };   // jump-away in progress (beats everything)
			bool                                goalIsPoint{ false };
			RE::NiPoint3                        goalPoint{};

			// stealth mission in progress
			int                                 mission{ 0 };       // 0 none, 1 scout, 2 snatch, 3 hunt
			int                                 missionPhase{ 0 };  // 0 go, 1 look (scout), 2 return
			RE::NiPoint3                        missionPoint{};
			std::uint32_t                       missionRef{ 0 };
			// Threat-aware route (2026-12-09): the detour waypoint toward the mission point, re-planned once a second.
			RE::NiPoint3                        routeWp{};
			float                               routeAt{ -100.0f };
			bool                                routeDetour{ false };
			bool                                routeBlocked{ false };
			bool                                routeStandoff{ false };   // scouting: watching from the edge of danger
			int                                 routeThreats{ 0 };
			float                               routeReportAt{ -100.0f };
			RE::NiPoint3                        routeIssued{};
			float                               missionUntil{ 0.0f };
			float                               missionStepAt{ 0.0f };
			float                               missionIssuedAt{ -100.0f };
			bool                                missionSeen{ false };
			float                               seenCheckAt{ 0.0f };
			bool                                perched{ false };
			RE::NiPoint3                        perchFrom{};        // where the player stood when it perched
			float                               pounceReadyAt{ 0.0f };
            WallJump::Phase wallJump{};
            unsigned boardOwner{};
            float kickApex{};
            bool boardRight{};
            float plantYaw{},kickYaw{};
			bool                                riding{ false };
			float                               shoulderMountAt{ -100.0f };
			float                               shoulderDropUntil{ 0.0f };
			RE::NiPoint3                        shoulderStart{};
			float                               nextBoosterAt{};
			float                               diveUntil{};
			float                               nextDiveAt{};
			RE::NiPoint3                        gaitSample{};
			float                               gaitSampleAt{ -1.0f };
			float                               observedSpeed{};
			bool                                followPathRequested{};
			float                               followPathStartedAt{};
			std::function<bool(RE::Actor*)>     heldCharge;          // Familiar Pounce: a spell branch to discharge
			bool                                swimming{ false };
			std::int32_t                        stanceSneak{ -1 };   // last iKittenSneak / iKittenMove sent to its graph
			std::int32_t                        stanceMove{ -1 };
			float                               stanceAt{ 0.0f };
			float                               paddleAt{ 0.0f };
			float                               stepAt{ 0.0f };            // next paw tap (FootstepTick)
			std::uint32_t                       clingMount{ 0 };     // the creature it is climbing / clinging to
			bool                                clinging{ false };   // on its back (false while still jumping up)
			float                               clingUntil{ 0.0f };
			float                               clingReadyAt{ 0.0f };
			std::uint32_t                       mountRef{ 0 };      // ordered to ride this creature (wheel: Ride that creature)
			std::string                         mountSeat;          // its seat node (Mount_Saddle / Mount_BackCargo / CreatureMount's pick)
			bool                                mounted{ false };   // on it (false while walking over / hopping up)
			std::uint32_t                       witness{ 0 };       // a bystander who saw it (snatch: theft)
			std::uint32_t                       huntNoticed{ 0 };   // the hunt target detected it
			std::uint32_t                       playRef{ 0 };       // weapon it is playing with
			float                               playUntil{ 0.0f };
			float                               playReadyAt{ 30.0f };
			float                               playNextAt{ 0.0f };
			int                                 playBats{ 0 };
			RE::NiPoint3                        stuckPos{};         // catch-up teleport
			float                               stuckSince{ 0.0f };
			float                               gait{ 0.0f };       // graph Speed last sent while steering
			bool                                inFight{ false };   // foes near last tick (warning chirp on the edge)
			float                               alertAt{ 0.0f };
			std::uint32_t                       dockRef{ 0 };       // sent to this dock: walks there and naps
			bool                                docked{ false };    // arrived
			bool                                dockSeated{ false };   // DockTick has put it on the pad (log once)
			float                               dockIssuedAt{ -100.0f };   // earliest next dock request, negative for first approach
			float                               dockLogAt{ 0.0f };         // last "charging" log line
			bool                                dockCharging{ false };     // the dock is topping the reserve up


			// Free spot (creature furniture the player assigned from the wheel, 2026-12-07): walks there and settles in;
			// gets up for a fight near the player and goes back after; any other order clears it.
			std::uint32_t                       spotRef{ 0 };
			int                                 spotKind{ 0 };      // 1 sleep, 2 ambush, 3 ledge (ambush jump-down), 4 graze
			bool                                spotSat{ false };   // settled into it (UseSpot answered yes)
			bool                                spotAsked{ false }; // UseSpot sent, answer pending
			float                               spotRetryAt{ 0.0f };
			float                               bond{ 0.0f };       // cached Arc_AV_KittenBond (0-100)
			float                               bondReadAt{ 0.0f };
			int                                 scavPhase{ 0 };     // 0 idle, 1 going out, 2 sniffing
			float                               scavAt{ -1.0f };    // next trip (set on first decide)
			float                               scavUntil{ 0.0f };
			RE::NiPoint3                        scavPoint{};
			int                                 trick{ 0 };         // 1 chase tail, 2 sit and stare, 3 bat a toy, 4 hop up
			float                               trickUntil{ 0.0f };
		};

		std::unordered_map<std::uint32_t, Kitten> g_kittens;

		// Tail weapon tuning and the fitted-piece lookup (the rest is with the tail weapons further down).
		constexpr float kLaserSpeed = 70.0f;       // m/s: fast, but you see it fly
		constexpr float kLaserRange = 40.0f;
		constexpr float kLaserHitRadius = 0.45f;
		constexpr float kLaserDamage = 9.0f;       // per pulse (a skirmisher, not a damage dealer)
		constexpr float kLaserCost = 6.0f;         // reserve per pulse
		constexpr int   kLaserBurst = 3;
		constexpr float kLaserGap = 0.15f;         // s between pulses
		constexpr float kFlameTime = 1.4f;         // s of spray per order
		constexpr float kFlameStart = 15.0f;       // reserve needed to start spraying
		constexpr float kFlameReservePerEssence = 1.5f;
		constexpr float kAimTime = 0.45f;          // s the tail gets to point before the first shot
		constexpr float kShotRange = 30.0f;
		constexpr float kSpeedDebuff = 150.0f;     // SpeedMult taken off when fully drained (race SpeedMult 300)
		constexpr float kClawDebuff = 0.5f;        // share of UnarmedDamage taken off when fully drained
		constexpr float kBladeBonus = 0.25f;       // share of UnarmedDamage added by the blade tail
		// Siphon tail (kind 4, 2026-12-09) = the energy leech. Contact only (user: "it requires a melee attack while it is
		// climbing a hostile; it should plug its tail at them to use the leech"): a Tail shot while the kitten climbs /
		// clings to or rides a hostile plugs the tail in and drains shields (mod shield actor values,
		// [RoboKitten] sSiphonShields), then machine power (robots, turrets) with an EMP, into the kitten.
		constexpr float kSiphonShieldRate = 25.0f; // shield points per second (x kLeechRateMul)
		constexpr float kSiphonPowerRate = 6.0f;   // machine health per second as power (x kLeechRateMul)
		constexpr float kSiphonGain = 1.0f;        // reserve per point drained
		std::vector<std::string> g_siphonShields;  // EditorIDs of shield actor values from other mods
		// Energy leech (user, 2026-12-09: part of the tail weapon parts): with the siphon tail fitted, a Tail shot while
		// the kitten is attached to a robot / turret (clinging to it or riding it) leeches by contact: no dart, double
		// rates, EMP twice a second, longer. While it leeches, the power runs into its claws (charged, glowing).
		// Drained power refills the reserve; past full (or always, with Hold power on) it goes into a stored charge
		// (Arc_DAV_KittenSupercharge, 0..50) that keeps until the player orders Supercharge (user 2026-12-09: "it
		// can also hold that power in reserve to use at any point on command"; "you can command it to reserve its
		// power"). Released, it burns down: faster, supercharged claws, glowing. Tail shots never draw from it.
		constexpr float kLeechTime = 4.0f;
		constexpr float kLeechRateMul = 2.0f;
		constexpr float kSuperMax = 50.0f;
		constexpr float kSuperBurn = 5.0f;         // stored charge spent per second while released (50 -> 10 s)
		constexpr float kSuperMinStart = 5.0f;     // needed to release it
		constexpr float kSuperSpeed = 60.0f;       // SpeedMult added at full supercharge
		constexpr float kSuperClaws = 0.3f;        // UnarmedDamage share added at full supercharge

		struct Pulse
		{
			std::uint32_t owner{ 0 };
			RE::NiPoint3  pos{};
			RE::NiPoint3  dir{};
			float         travelled{ 0.0f };
		};
		std::vector<Pulse> g_pulses;

		[[nodiscard]] SFCF::DynamicAV::Handle DAV(const char* a_name)
		{
			return SFCF::DynamicAV::Find(a_name);
		}

		[[nodiscard]] float Supercharge(RE::Actor* a_kitten)
		{
			static const auto h = DAV("Arc_DAV_KittenSupercharge");
			return h ? SFCF::DynamicAV::Get(a_kitten, h) : 0.0f;
		}

		// --- equipment (2026-12-11) -------------------------------------------------------------------------
		// User: "upgradable equipment ... making use of omod system of the game and this mods enchantment system to
		// help content scale"; "claw equipment would make sense too that takes melee weapon mods"; "we could also just
		// rescale mods on them to the cat ... as in rescaling the damage and effects ... no as in weakening it";
		// "after all it is a stealth based small kitten companion with metal claws". Design: ROBO_KITTEN.md
		// "Kitten equipment".
		// The kit (Claws = a melee WEAP record, Collar / Barding / Paw Guards / Pack = ARMO) takes the game's own
		// object mods. The items stay in the player's inventory and are never engine-equipped on the kitten, so the
		// engine applies none of their numbers; the brain does, WEAKENED: a bonus times its family's factor (damage
		// 0.4, defence / utility 0.5, stealth 0.75; first guesses, the "#factors" line of the table overrides them),
		// a penalty (worse-than-before: less damage, slower attacks, heavier, louder) in full, or weakened mods would
		// be free upgrades. Multiply-add numbers are already "the part above x1" in the files, so x1.25 -> +0.25 ->
		// +0.10 at 0.4. The numbers come from KittenGear/mods.txt (ArcaneConduit/tools/kitten_gear_mods.py reads
		// them out of the plugin files: Mod Assembly offers no "properties of this mod" call to scripts).
		// arc_kittengear.ApplyGear walks the fitted mods (dock ledger) and any Mod Assembly enchantment on the items
		// (GearBegin / GearAdd / GearAddEffect), reads the totals (GearGet), applies the actor-value part itself and
		// commits the rest here (GearCommit) for what only the brain can do. Nothing is committed = every hook below
		// reads 0 and does nothing.
		enum GearStat : std::int32_t
		{
			kGearHealth,     // hull points (DynamicAV-free: applied as Health by the script)
			kGearArmor,      // physical damage resist points
			kGearEnergy,     // energy resist points
			kGearEM,         // electromagnetic resist points
			kGearSpeed,      // SpeedMult points (heavy gear: negative)
			kGearCarry,      // carry weight points (chassis compartment)
			kGearClaw,       // claw damage, fraction (+0.08 = +8 %)
			kGearClawRate,   // claw attack rate, fraction (counts like damage per second)
			kGearLacerate,   // bleed damage per second for a few seconds after a claw hit
			kGearToxin,      // elemental damage over time, fraction of the hit
			kGearSneak,      // extra on targets that have not noticed the kitten, fraction
			kGearNoise,      // how easy the kitten is to notice: + louder (cuts its unaware bonus), - quieter
			kGearRegen,      // dock charging rate, fraction (Capacitor)
			kGearNanites,    // HealRate points (self-repair)
			kGearSilent,     // > 0: no paw taps (Silent Pads)
			kGearSuperCap,   // stored-charge cap, fraction (Field Charger)
			kGearStats
		};
		struct GearProp
		{
			char          code[5]{};
			int           op{ 0 };       // 0 set, 1 multiply-add, 2 add (file meaning)
			float         value{ 0.0f };
			std::string   ref;           // EditorID of the form the property names (damage type, actor value, ENCH)
			int           index{ -1 };   // place in the mod's own property list (-1: from an included template)
			std::string   extra;         // WENC / AENC: "<MGEF edid>:<duration>"
		};
		struct GearOption
		{
			std::string edid, name, research, cost;
			int         level{ 1 };
		};
		struct GearFamily
		{
			std::string             name;
			std::vector<GearOption> options;
		};
		struct GearSlot
		{
			GearOption              item;    // edid, name, cost; research = the future model bone
			std::vector<GearFamily> families;
		};
		struct GearState
		{
			std::uint32_t kitten{ 0 };
			float         stat[kGearStats]{};
		};
		GearState g_gear;                     // what the fitted set gives, committed by arc_kittengear.ApplyGear
		float     g_gearSum[kGearStats]{};    // running totals between GearBegin and GearCommit
		float     g_gearDamage = 0.40f, g_gearDefence = 0.50f, g_gearStealth = 0.75f;
		std::unordered_map<std::string, std::vector<GearProp>> g_gearMods;
		std::array<GearSlot, 5> g_gearSlots;
		std::unordered_set<std::uint32_t> g_gearApplied;   // kittens ApplyGear ran for since the last load
		bool      g_gearLoaded = false;

		[[nodiscard]] std::string GearLower(std::string a_text)
		{
			std::transform(a_text.begin(), a_text.end(), a_text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_text;
		}

		[[nodiscard]] std::vector<std::string> GearSplit(const std::string& a_line, char a_sep = '|')
		{
			std::vector<std::string> out;
			std::size_t              at = 0;
			while (true) {
				const auto next = a_line.find(a_sep, at);
				out.emplace_back(a_line.substr(at, next == std::string::npos ? std::string::npos : next - at));
				if (next == std::string::npos) {
					return out;
				}
				at = next + 1;
			}
		}

		void LoadGearTable()
		{
			static std::mutex lock;   // natives run on Papyrus threads: load once, whoever comes first
			const std::scoped_lock guard{ lock };
			if (g_gearLoaded) {
				return;
			}
			g_gearLoaded = true;
			std::ifstream in("Data/SFSE/Plugins/MadScience/KittenGear/mods.txt");
			std::string   line;
			std::size_t   props = 0, options = 0;
			while (std::getline(in, line)) {
				if (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				if (line.rfind("#factors", 0) == 0) {
					std::sscanf(line.c_str(), "#factors damage=%f defence=%f stealth=%f", &g_gearDamage, &g_gearDefence, &g_gearStealth);
					g_gearDamage = std::clamp(g_gearDamage, 0.0f, 1.0f);
					g_gearDefence = std::clamp(g_gearDefence, 0.0f, 1.0f);
					g_gearStealth = std::clamp(g_gearStealth, 0.0f, 1.0f);
					continue;
				}
				if (line.empty() || line[0] == '#') {
					continue;
				}
				const auto f = GearSplit(line);
				if (line[0] == '@') {
					const int slot = f.size() > 1 ? std::atoi(f[1].c_str()) : -1;
					if (slot < 0 || slot >= static_cast<int>(g_gearSlots.size())) {
						continue;
					}
					auto& s = g_gearSlots[slot];
					if (f[0] == "@item" && f.size() >= 6) {
						s.item = { f[2], f[3], f[5], f[4], 1 };
					} else if (f[0] == "@fam" && f.size() >= 4) {
						const auto fam = static_cast<std::size_t>(std::max(0, std::atoi(f[2].c_str())));
						if (s.families.size() <= fam) {
							s.families.resize(fam + 1);
						}
						s.families[fam].name = f[3];
					} else if (f[0] == "@opt" && f.size() >= 8) {
						const auto fam = static_cast<std::size_t>(std::max(0, std::atoi(f[2].c_str())));
						if (s.families.size() <= fam) {
							s.families.resize(fam + 1);
						}
						s.families[fam].options.push_back({ f[3], f[4], f[6] == "-" ? std::string{} : f[6], f[7], std::max(1, std::atoi(f[5].c_str())) });
						++options;
					}
					continue;
				}
				if (f.size() < 6) {
					continue;
				}
				GearProp gp;
				std::memcpy(gp.code, f[1].c_str(), (std::min)(std::size_t{ 4 }, f[1].size()));
				gp.op = std::atoi(f[2].c_str());
				gp.value = static_cast<float>(std::atof(f[3].c_str()));
				gp.ref = f[4] == "-" ? std::string{} : f[4];
				gp.index = std::atoi(f[5].c_str());
				gp.extra = f.size() > 6 ? f[6] : std::string{};
				g_gearMods[GearLower(f[0])].push_back(std::move(gp));
				++props;
			}
			REX::INFO("[RoboKitten] gear: {} object mods, {} properties, {} dock options in the table; factors damage {:.2f}, defence {:.2f}, stealth {:.2f}.",
				g_gearMods.size(), props, options, g_gearDamage, g_gearDefence, g_gearStealth);
		}

		// A bonus is weakened by its family's factor; a penalty is kept whole. WeakenLow: for numbers where LOWER is
		// the bonus (noise, weight).
		[[nodiscard]] float Weaken(float a_value, float a_factor) { return a_value > 0.0f ? a_value * a_factor : a_value; }
		[[nodiscard]] float WeakenLow(float a_value, float a_factor) { return a_value < 0.0f ? a_value * a_factor : a_value; }

		[[nodiscard]] bool GearHas(const std::string& a_text, std::string_view a_part) { return GearLower(a_text).find(GearLower(std::string{ a_part })) != std::string::npos; }

		// One property of a mod, weakened, into a_out (kGearStats floats).
		void GearOfProp(const GearProp& a_p, float* a_out)
		{
			const std::string_view code{ a_p.code };
			const float            v = a_p.value;
			if (a_p.op == 0) {
				return;   // "set" numbers replace a weapon's own value: nothing the kitten can scale
			}
			if (code == "ARAT") {
				a_out[kGearArmor] += Weaken(v, g_gearDefence);
			} else if (code == "ADMG") {
				const float pts = a_p.op == 1 ? v * 100.0f : v;   // multiply-add resist: 1 point per 1 % on the kitten
				const int   to = GearHas(a_p.ref, "dtEnergy") ? kGearEnergy : GearHas(a_p.ref, "dtElectromagnetic") ? kGearEM : kGearArmor;
				a_out[to] += Weaken(pts, g_gearDefence);
			} else if (code == "AWGT" || code == "GWEI") {
				// Weight: heavier = slower and louder, in full; lighter = a weakened bonus (faster, quieter).
				if (v > 0.0f) {
					a_out[kGearSpeed] -= 30.0f * v;
					a_out[kGearNoise] += 0.5f * v;
				} else {
					a_out[kGearSpeed] += 30.0f * -v * g_gearDefence;
					a_out[kGearNoise] += 0.5f * v * g_gearStealth;
				}
			} else if (code == "AACT") {
				if (GearHas(a_p.ref, "Detection")) {
					a_out[kGearNoise] += WeakenLow(v, g_gearStealth);
				} else if (GearHas(a_p.ref, "MeleeDamage")) {
					a_out[kGearClaw] += Weaken(v, g_gearDamage);
				} else if (GearHas(a_p.ref, "CarryWeight")) {
					a_out[kGearCarry] += Weaken(v, g_gearDefence);
				}
			} else if (code == "AENC") {
				if (GearHas(a_p.extra, "CarryWeight")) {
					a_out[kGearCarry] += Weaken(v, g_gearDefence);
				} else if (GearHas(a_p.extra, "RegenerateHealth")) {
					a_out[kGearNanites] += Weaken(v, g_gearDefence);
				}
			} else if (code == "WDMG") {
				a_out[kGearClaw] += Weaken(a_p.op == 1 ? v : v / 20.0f, g_gearDamage);
			} else if (code == "WSPD" && a_p.op == 1) {
				a_out[kGearClawRate] += Weaken(v, g_gearDamage);
			} else if (code == "WCDM" && a_p.op == 1) {
				a_out[kGearSneak] += Weaken(v, g_gearDamage);        // critical damage counts on unaware strikes
			} else if (code == "WENC") {
				if (GearHas(a_p.extra, "Lacerate")) {
					a_out[kGearLacerate] += Weaken(v * 100.0f, g_gearStealth);   // 0.02 -> 2 bleed per second
				} else if (GearHas(a_p.extra, "_Damage")) {
					a_out[kGearToxin] += Weaken(v, g_gearDamage);    // corroding / venomous / irradiated / ...
				}
			}
		}

		// What one fitted mod adds, weakened, into a_out.
		void GearOfMod(RE::TESForm* a_mod, float* a_out)
		{
			if (!a_mod) {
				return;
			}
			LoadGearTable();
			const std::string edid = GearLower(std::string{ SFCF::EditorIDIndex::EditorIDOf(a_mod->GetFormID()) });
			if (const auto it = g_gearMods.find(edid); it != g_gearMods.end()) {
				for (const auto& gp : it->second) {
					GearOfProp(gp, a_out);
				}
			}
			// Kitten rule on top of the file numbers: armor quality tiers also carry hull (12 per tier above the first).
			if (const auto q = edid.find("_quality_0"); q != std::string::npos && edid.rfind("mod_armor_", 0) == 0 && q + 10 < edid.size()) {
				a_out[kGearHealth] += 12.0f * static_cast<float>(std::clamp(edid[q + 10] - '1', 0, 4));
			}
			// Our own modules (kitten_gear_records.py): effects only the kitten has, weakened like the rest.
			if (edid == "arc_omod_kittengear_module_claws_1") a_out[kGearLacerate] += 4.0f * g_gearStealth;      // Serrated Edge
			else if (edid == "arc_omod_kittengear_module_claws_2") a_out[kGearSneak] += 0.5f * g_gearStealth;   // Whisper Edge
			else if (edid == "arc_omod_kittengear_module_collar_1") a_out[kGearRegen] += 1.0f * g_gearDefence;  // Capacitor
			else if (edid == "arc_omod_kittengear_module_collar_2") a_out[kGearNanites] += 1.0f;                // Repair Nanites
			else if (edid == "arc_omod_kittengear_module_paws_1") a_out[kGearSpeed] += 16.0f * g_gearDefence;    // Sprint Servos
			else if (edid == "arc_omod_kittengear_module_paws_2") a_out[kGearSilent] += 1.0f;                   // Silent Pads
			else if (edid == "arc_omod_kittengear_module_pack_1") a_out[kGearCarry] += 40.0f * g_gearDefence;    // Cargo Panniers
			else if (edid == "arc_omod_kittengear_module_pack_2") a_out[kGearSuperCap] += 1.0f * g_gearDefence; // Field Charger
			// (Reactive Plating / Insulated Lining: their ADMG rows are in the table.)
		}

		// A Mod Assembly effect "<OMOD EditorID>#<index>" (an enchantment on a kitten item), weakened.
		void GearOfEffect(std::string_view a_effect, float* a_out)
		{
			LoadGearTable();
			const auto hash = a_effect.rfind('#');
			if (hash == std::string_view::npos) {
				return;   // a declared effect (actor values by name): Mod Assembly gives scripts no amounts to read
			}
			const auto edid = GearLower(std::string{ a_effect.substr(0, hash) });
			const int  index = std::atoi(std::string{ a_effect.substr(hash + 1) }.c_str());
			const auto it = g_gearMods.find(edid);
			if (it == g_gearMods.end()) {
				return;
			}
			const GearProp* hit = nullptr;
			for (const auto& gp : it->second) {
				if (gp.index == index) {
					hit = &gp;
					break;
				}
			}
			// Not an own property of the mod (its numbers came from an included template): take the n-th row.
			if (!hit && index >= 0 && index < static_cast<int>(it->second.size())) {
				hit = &it->second[index];
			}
			if (hit) {
				GearOfProp(*hit, a_out);
			}
		}

		[[nodiscard]] float GearOf(std::uint32_t a_kitten, GearStat a_stat)
		{
			return g_gear.kitten != 0 && g_gear.kitten == a_kitten ? g_gear.stat[a_stat] : 0.0f;
		}

		// Stored-charge cap with the Field Charger module (kit equipment) counted.
		[[nodiscard]] float SuperMaxOf(RE::Actor* a_kitten)
		{
			return kSuperMax * (1.0f + (a_kitten ? (std::max)(0.0f, GearOf(a_kitten->GetFormID(), kGearSuperCap)) : 0.0f));
		}

		void SetSupercharge(RE::Actor* a_kitten, float a_value)
		{
			static const auto h = DAV("Arc_DAV_KittenSupercharge");
			if (h) {
				const float cap = SuperMaxOf(a_kitten);   // Field Charger raises it
				SFCF::DynamicAV::Set(a_kitten, h, std::clamp(a_value, 0.0f, cap));
			}
		}

		[[nodiscard]] int TailKind(RE::Actor* a_kitten)
		{
			static const auto h = DAV("Arc_DAV_KittenTailKind");
			return h ? static_cast<int>(std::lround(SFCF::DynamicAV::Get(a_kitten, h))) : 0;
		}

		float           g_now{ 0.0f }, g_decideTimer{ 0.0f }, g_scanTimer{ 0.0f };
		RE::NiPoint3    g_playerStillAt{};          // perching waits for a player who stands still
		float           g_playerStillSince{ 0.0f };
		struct Hobble
		{
			float amount{ 0.0f };
			float until{ 0.0f };
		};
		std::unordered_map<std::uint32_t, std::vector<Hobble>> g_hobbles;   // victim -> active slows
		std::unordered_map<std::uint32_t, float>               g_lastSlash;
		bool g_catchUp{ true };
		bool g_steerGait{ false };   // [RoboKitten] bSteerGait: graph Speed while steered (suspected crash, off)
		bool g_sightDebug{ false };  // [RoboKitten] bSightDebug: log head/tail sight to nearby actors every 3 s
		bool g_tailAimDebug{ false };   // [RoboKitten] bTailAimDebug: the tail always aims at the player (testing)
		bool g_tailAimCombat{ false };  // [RoboKitten] bTailAimCombat: the tail aims at the kitten's combat target
		std::uint32_t g_chargeShader{ 0x00141504 };   // [RoboKitten] iChargeShader: EFSH while it holds a pounce charge
		bool          g_barks{ true };                 // [RoboKitten] bBarks: short machine-readout HUD lines
		float         g_barkAt{ 0.0f };                // next allowed bark
		float         g_idleBarkAt{ 240.0f };
		bool        g_silent{ false };   // silent mode (wheel CARE): no kitten sounds at all
		// Hearing (2026-12-09; ROBO_KITTEN.md "Sharp hearing"): what each hostile is heard as, refreshed once a second.
		struct Heard
		{
			float        at{ -100.0f };   // last time it was heard (or seen)
			float        alerted{ -100.0f };
			float        loud{ 0.0f };    // range of the noise it made, metres
			RE::NiPoint3 lastPos{};
			bool         seen{ false };
		};
		std::unordered_map<std::uint32_t, Heard> g_heard;
		constexpr float kHearMemory = 20.0f;      // a contact stays known this long (threat map fade)
		bool  g_routes{ true };         // [RoboKitten] bThreatRoutes: missions route around known threats
		bool  g_hearingAlerts{ true };  // [RoboKitten] bHearingAlerts: device alerts for what it hears / sees
		bool  g_stealthGlowOff{ true }; // [RoboKitten] bStealthGlowOff: a sneaking kitten wears the no-glow look
		bool  g_whiskers{ true };       // [RoboKitten] bWhiskers: whisker air sensing + touch rays
		bool  g_whiskerDebug{ false };  // [RoboKitten] bWhiskerDebug: log the whisker reading every 2 s
		float g_hearTimer{ 0.0f };
		float g_alertAt{ -100.0f };
		std::string g_name;              // the player's name for it (wheel CARE: Rename); empty = the record's
		bool        g_nameApplied{ false };
		struct Death
		{
			std::uint32_t dying{ 0 };
			std::uint32_t killer{ 0 };
		};
		std::vector<Death> g_deaths;     // filled by the death sink (any thread), drained on the main tick
		std::unordered_set<std::uint32_t> g_worldsSeen;
		std::uint32_t g_lastWorld{ 0 };
		bool g_keepAnimating{ false };
        bool g_wallJumpClips{};
		bool g_farAnimDone{ false };
		SFCF::Bus::Token g_cmdSub, g_soundSub, g_soundOpening, g_soundTaunt, g_soundHit, g_soundMission;

		// --- Papyrus actuators ----------------------------------------------------------
		[[nodiscard]] RE::BSScript::IVirtualMachine* VM()
		{
			const auto game = RE::GameVM::GetSingleton();
			return game ? game->GetVM() : nullptr;
		}

		template <class... Args>
		bool CallIn(const char* a_script, const char* a_fn, Args... a_args)
		{
			auto* vm = VM();
			if (!vm) {
				return false;
			}
			return vm->DispatchStaticCall(
				RE::BSFixedString{ a_script }, RE::BSFixedString{ a_fn },
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					const auto push = [&](auto a_value) {
						RE::BSScript::Variable var;
						RE::BSScript::PackVariable(var, a_value);
						a_out.push_back(var);
					};
					(push(a_args), ...);
					return true;
				},
				nullptr, 0);
		}
		template <class... Args>
		bool Call(const char* a_fn, Args... a_args)
		{
			return CallIn(kScript, a_fn, a_args...);
		}

		// --- helpers ---------------------------------------------------------------------
		[[nodiscard]] RE::Actor* Resolve(std::uint32_t a_id)
		{
			auto* form = a_id ? RE::TESForm::LookupByID(a_id) : nullptr;
			return form ? form->As<RE::Actor>() : nullptr;
		}

		[[nodiscard]] bool IsKittenImpl(RE::Actor* a_actor)
		{
			if (!a_actor || a_actor->IsPlayerRef()) {
				return false;
			}
			if (a_actor->race && SFCF::EditorIDIndex::EditorIDOf(a_actor->race->GetFormID()) == kRace) {
				return true;
			}
			const auto base = a_actor->GetBaseObject();
			return base && SFCF::EditorIDIndex::EditorIDOf(base->GetFormID()) == "Arc_NPC_RoboKitten";
		}
		[[nodiscard]] bool IsKitten(RE::Actor* a_actor) { return IsKittenImpl(a_actor); }

		[[nodiscard]] float HealthFraction(RE::Actor* a_actor)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->health) {
				return 0.0f;
			}
			const float max = a_actor->GetPermanentActorValue(*av->health);
			return max > 0.0f ? std::clamp(a_actor->GetActorValue(*av->health) / max, 0.0f, 1.0f) : 0.0f;
		}

		[[nodiscard]] float Dist(RE::Actor* a, RE::Actor* b)
		{
			return a && b ? a->GetPosition().GetDistance(b->GetPosition()) : 1e9f;
		}

		// --- sight (head + tail vision sensors, 2026-12-08) ---------------------------------------------------------
		// The tail carries vision sensor nodes (Sensor_Tail_01..03, Sensor_TailTip; tools/kitten_tail_sensors.py) that
		// follow the animated tail. The kitten sees a target when a ray from its head or from the tail tip reaches it,
		// so it can watch over cover with only the tail raised (docs/ROBO_KITTEN.md, "Tail vision sensors").
		[[nodiscard]] RE::NiAVObject* Root3D(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return nullptr;
			}
			const auto  lock = a_actor->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}

		// By-name lookups walk the whole scene graph. Callers ask for the same few nodes every frame (whisker pads,
		// tail tip, booster sockets, saddle), which cost 13-17 ms a frame for one kitten (TickProfile, 2026-12-11).
		// Answers, misses included, are kept per 3D root and name for half a second.
		struct NodeMemo
		{
			RE::NiAVObject*                       root{ nullptr };
			std::string                           name;
			RE::NiAVObject*                       node{ nullptr };
			std::chrono::steady_clock::time_point at{};
		};
		inline std::vector<NodeMemo> g_nodeMemo;
		inline std::mutex            g_nodeMemoLock;

		[[nodiscard]] bool NodeMemoGet(RE::NiAVObject* a_root, std::string_view a_name, RE::NiAVObject*& a_out)
		{
			const auto       now = std::chrono::steady_clock::now();
			std::scoped_lock lock(g_nodeMemoLock);
			for (auto& m : g_nodeMemo) {
				if (m.root == a_root && m.name == a_name) {
					if (now - m.at > std::chrono::milliseconds(500)) {
						return false;
					}
					a_out = m.node;
					return true;
				}
			}
			return false;
		}

		void NodeMemoPut(RE::NiAVObject* a_root, std::string_view a_name, RE::NiAVObject* a_node)
		{
			const auto       now = std::chrono::steady_clock::now();
			std::scoped_lock lock(g_nodeMemoLock);
			for (auto& m : g_nodeMemo) {
				if (m.root == a_root && m.name == a_name) {
					m.node = a_node;
					m.at = now;
					return;
				}
			}
			if (g_nodeMemo.size() >= 256) {   // roots come and go with loaded 3D: start over rather than grow
				g_nodeMemo.clear();
			}
			g_nodeMemo.push_back({ a_root, std::string(a_name), a_node, now });
		}

		[[nodiscard]] RE::NiAVObject* FindNodeWalk(RE::NiAVObject* a_obj, std::string_view a_name, int a_depth = 0)
		{
			if (!a_obj || a_depth > 40) {
				return nullptr;
			}
			if (a_obj->name.c_str() && a_name == a_obj->name.c_str()) {
				return a_obj;
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					if (auto* hit = FindNodeWalk(child.get(), a_name, a_depth + 1)) {
						return hit;
					}
				}
			}
			return nullptr;
		}

		[[nodiscard]] RE::NiAVObject* FindNode(RE::NiAVObject* a_root, std::string_view a_name)
		{
			if (!a_root) {
				return nullptr;
			}
			RE::NiAVObject* node = nullptr;
			if (NodeMemoGet(a_root, a_name, node)) {
				return node;
			}
			node = FindNodeWalk(a_root, a_name);
			NodeMemoPut(a_root, a_name, node);
			return node;
		}

		// Where a_actor's body is drawn, mid-height (bound centre of its 3D), else its position + a_fallbackZ.
		[[nodiscard]] RE::NiPoint3 BodyPoint(RE::Actor* a_actor, float a_fallbackZ)
		{
			if (auto* root = Root3D(a_actor); root && root->worldBound.radius > 0.05f) {
				return root->worldBound.center;
			}
			auto p = a_actor->GetPosition();
			p.z += a_fallbackZ;
			return p;
		}

		// Clear line from a_from to a_to: nothing hit, or the hit lies on the target (within a_slack metres of its
		// centre: its bound radius plus a margin). a_start: metres to skip from a_from (off the kitten's own collision).
		// a_hitAt (optional): metres along the ray where something was hit, -1 when nothing.
		[[nodiscard]] bool LineClear(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, float a_slack, float a_start,
			float* a_hitAt = nullptr)
		{
			auto        dir = a_to - a_from;
			const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
			if (a_hitAt) {
				*a_hitAt = -1.0f;
			}
			if (len <= a_start + 0.1f) {
				return true;
			}
			dir = dir * (1.0f / len);
			const RE::NiPoint3 start = a_from + dir * a_start;
			const auto         hit = WorldRay::Cast(start, a_to);
			if (!hit.hit) {
				return true;
			}
			if (a_hitAt) {
				*a_hitAt = a_start + hit.point.GetDistance(start);
			}
			return hit.point.GetDistance(a_to) <= a_slack;
		}

		enum Sight : std::uint32_t { kSightNone = 0, kSightHead = 1, kSightTail = 2 };

		[[nodiscard]] RE::NiPoint3 Unit(const RE::NiPoint3& a)
		{
			const float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
			return l > 1e-6f ? a * (1.0f / l) : RE::NiPoint3{};
		}

		// Which of the kitten's eyes see a_target: bit 1 head (16 cm above its feet, the kitten is ~0.3 m tall),
		// bit 2 tail tip sensor. The target point is its body's bound centre.
		[[nodiscard]] std::uint32_t SightOf(RE::Actor* a_kitten, RE::Actor* a_target, float* a_headHit = nullptr,
			float* a_tailHit = nullptr)
		{
			if (!a_kitten || !a_target) {
				return kSightNone;
			}
			const RE::NiPoint3 to = BodyPoint(a_target, 0.8f);
			// A hit anywhere on the target counts: its bound radius (a 4 m creature is hit well before its centre).
			const auto* troot = Root3D(a_target);
			const float slack = std::clamp(troot ? troot->worldBound.radius : 0.6f, 0.4f, 6.0f) + 0.25f;
			std::uint32_t out = kSightNone;
			auto* root = Root3D(a_kitten);
			auto head = a_kitten->GetPosition();
			head.z += 0.16f * kBody;
			if (const auto* node = FindNode(root, "Head")) head = node->world.translate;
			if (LineClear(head, to, slack, 0.30f, a_headHit)) out |= kSightHead;
			if (const auto* tip = FindNode(root, "Sensor_TailTip")) {
				const auto forward = tip->world.rotate * RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
				const auto direction = Unit(to - tip->world.translate);
				const float facing = forward.x * direction.x + forward.y * direction.y + forward.z * direction.z;
				if (facing >= 0.7071f && LineClear(tip->world.translate, to, slack, 0.10f, a_tailHit))
					out |= kSightTail;
			}
			// The wide camera ring can see a close target around a corner even if the tip faces away.
			if (!(out & kSightTail) && head.GetDistance(to) <= 6.0f + slack) {
				for (const char* name : { "Sensor_TailRing_00", "Sensor_TailRing_01", "Sensor_TailRing_02", "Sensor_TailRing_03", "Sensor_TailRing_04", "Sensor_TailRing_05", "Sensor_TailRing_06", "Sensor_TailRing_07" }) {
					const auto* sensor = FindNode(root, name);
					if (!sensor) continue;
					const auto axis = sensor->world.rotate * RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
					const auto dir = Unit(to - sensor->world.translate);
					const float facing = axis.x * dir.x + axis.y * dir.y + axis.z * dir.z;
					if (facing >= 0.25f && sensor->world.translate.GetDistance(to) <= 6.0f + slack &&
						LineClear(sensor->world.translate, to, slack, 0.10f, a_tailHit)) {
						out |= kSightTail;
						break;
					}
				}
			}
			return out;
		}

		// Event bus toggle (user idea 2026-12-07: "a toggle to turn use of event bus off for the cat"). [RoboKitten]
		// bUseBus=0: the kitten's own events (commands, state, sounds, barks) skip SFCF::Bus and go through a small
		// locked queue that RoboKitten::Update drains on the main tick into the same handlers. Other modules then hear
		// nothing from the kitten (Companion.Kitten.* is not published). For measuring the bus's cost.
		bool                          g_useBus{ true };
		std::mutex                    g_directLock;
		std::vector<SFCF::Bus::Event> g_direct;

		void Emit(SFCF::Bus::Event&& a_e)
		{
			if (g_useBus) {
				SFCF::Bus::Publish(std::move(a_e));
				return;
			}
			const std::scoped_lock lock{ g_directLock };
			if (a_e.coalesce) {
				for (auto& q : g_direct) {
					if (q.topic == a_e.topic && q.form == a_e.form) {
						q = std::move(a_e);
						return;
					}
				}
			}
			if (g_direct.size() < 512) {
				g_direct.push_back(std::move(a_e));
			}
		}

		void Publish(const char* a_topic, std::uint32_t a_form, std::uint32_t a_other, std::int64_t a_value, bool a_coalesce = false)
		{
			SFCF::Bus::Event e;
			e.topic = a_topic;
			e.form = a_form;
			e.other = a_other;
			e.value = a_value;
			e.coalesce = a_coalesce;
			Emit(std::move(e));
		}

		void SetMode(Kitten& a_k, Mode a_mode, std::uint32_t a_target)
		{
			if (a_k.mode == a_mode && a_k.target == a_target) {
				return;
			}
			a_k.mode = a_mode;
			a_k.target = a_target;
			static int logged = 0;
			if (logged < 40) {   // enough to see the brain work in a test run, never a flood
				++logged;
				REX::INFO("[RoboKitten] {:08X} -> mode {} target {:08X}", a_k.id, static_cast<int>(a_mode), a_target);
			}
			Publish(kTopicState, a_k.id, a_target, static_cast<std::int64_t>(a_mode), true);
		}

		void StopSteer(Kitten& a_k);

		void BeginNativeMove(Kitten& k, RE::Actor* actor)
		{
			if (k.hopping) return;
			if (k.noNav) StopSteer(k);
			k.noNav = false;
			k.followPathRequested = false;
			k.lastPos = actor->GetPosition();
			k.progressAt = g_now;
		}

		void WantMove(Kitten& a_k, RE::Actor* a_kitten, std::uint32_t a_goal, float a_stop)
		{
			if (!a_k.moving || a_k.goalIsPoint || a_k.moveGoal != a_goal) {
				BeginNativeMove(a_k, a_kitten);
			}
			a_k.moving = true;
			a_k.goalIsPoint = false;
			a_k.moveGoal = a_goal;
			a_k.moveStop = a_stop;
		}

		// The package owns healthy follow travel. Monitor it beyond the normal follow radius.
		void Follow(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_player, [[maybe_unused]] bool a_sneak, [[maybe_unused]] bool a_force = false)
		{
			a_k.wantFollow = true;
			const float d = Dist(a_kitten, a_player);
			if (d >= kFollowFar) {
				WantMove(a_k, a_kitten, 0, kPackageFollowStop);
			} else if (a_k.moving && !a_k.goalIsPoint && a_k.moveGoal == 0) {
				a_k.noNav = false;
				a_k.moving = false;   // close enough: the package has it
				StopSteer(a_k);
			}
		}

		void Attack(RE::Actor* a_kitten, RE::Actor* a_target)
		{
			Call("Attack", a_kitten, a_target);
			if (a_kitten && a_target) {
				if (auto it = g_kittens.find(a_kitten->GetFormID()); it != g_kittens.end()) {
					WantMove(it->second, a_kitten, a_target->GetFormID(), 1.0f);
				}
			}
		}

		// --- navmesh fallback: native steering over SurfaceMesh ----------------------------
		[[nodiscard]] RE::Actor* GoalActor(const Kitten& a_k)
		{
			return a_k.moveGoal ? Resolve(a_k.moveGoal) : static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton());
		}

		// Where the kitten is headed: a point (missions) or an actor (follow / attack).
		[[nodiscard]] bool GoalPos(const Kitten& a_k, RE::NiPoint3& a_out)
		{
			if (a_k.goalIsPoint) {
				a_out = a_k.goalPoint;
				return true;
			}
			auto* goal = GoalActor(a_k);
			if (!goal || goal->IsDead()) {
				return false;
			}
			a_out = goal->GetPosition();
			return true;
		}

		void WantMovePoint(Kitten& a_k, RE::Actor* a_kitten, const RE::NiPoint3& a_at, float a_stop)
		{
			if (!a_k.moving || !a_k.goalIsPoint || a_k.goalPoint.GetDistance(a_at) > 0.5f) {
				BeginNativeMove(a_k, a_kitten);
			}
			a_k.moving = true;
			a_k.goalIsPoint = true;
			a_k.goalPoint = a_at;
			a_k.moveStop = a_stop;
		}

		// Walk cycle while steered (2026-12-07: steering moves it with SetPosition, which the engine does not animate,
		// so it slides). The locomotion blend reads the graph variable Speed; set it on changes only. Unverified: the
		// engine may overwrite Speed from the character controller every frame.
		void SetGait(Kitten& a_k, RE::Actor* a_kitten, float a_speed)
		{
			// Off by default: the 2026-12-07 QASmoke bot run crashed in the Havok character controller's ground check
			// 0.1 s after the first steered walk leg set Speed (Starfield.exe+30B350E, physics thread).
			if (!g_steerGait || std::abs(a_k.gait - a_speed) < 0.05f || !a_kitten) {
				return;
			}
			a_k.gait = a_speed;
			Call("SetGait", a_kitten, a_speed);
		}

		void ReleaseSteerBlock(Kitten& k, RE::Actor* actor)
		{
			if (!k.ownsMovementBlock || !actor) return;
			actor->boolFlags.reset(RE::Actor::BOOL_FLAGS::kMovementBlocked);
			k.ownsMovementBlock = false;
		}

		void StopSteer(Kitten& a_k)
		{
			if (a_k.ownsMovementBlock) ReleaseSteerBlock(a_k, Resolve(a_k.id));
			if (a_k.gait != 0.0f) {
				SetGait(a_k, Resolve(a_k.id), 0.0f);
			}
			a_k.path.clear();
			a_k.leg = 0;
			a_k.legActive = false;
		}

		void ResumeNativeMove(Kitten& k, RE::Actor* actor)
		{
			k.noNav = false;
			k.engineGraceUntil = g_now + kEngineGrace;
			k.steerBlocks = 0;
			ReleaseSteerBlock(k, actor);
			StopSteer(k);
			k.lastPos = actor->GetPosition();
			k.progressAt = g_now;
			k.followAt = 0.0f;
		}

		// Decide tick: is the engine getting the kitten there? If not, steer.
		void CheckProgress(Kitten& a_k, RE::Actor* a_kitten)
		{
			if (!a_k.hopping && a_k.noNav && (!a_k.moving || (g_now >= a_k.noNavUntil && !a_k.legActive))) {
				ResumeNativeMove(a_k, a_kitten);
				return;
			}
			if (a_k.hopping || !a_k.moving) {
				return;
			}
			RE::NiPoint3 goalAt{};
			if (!GoalPos(a_k, goalAt)) {
				a_k.moving = false;
				StopSteer(a_k);
				return;
			}
			const auto  pos = a_kitten->GetPosition();
			const float d = pos.GetDistance(goalAt);
			if (d <= a_k.moveStop + 0.3f) {
				a_k.moving = false;
				StopSteer(a_k);
				return;
			}
			if (a_k.noNav) return;

			// Progress is travel, even away from a moving target or around a wall.
			// Restart the stall clock on every decision, not just at the end of a window.
			const float moved = std::hypot(pos.x - a_k.lastPos.x, pos.y - a_k.lastPos.y);
			if (moved >= kProgressMin) {
				a_k.lastPos = pos;
				a_k.progressAt = g_now;
				a_k.followPathRequested = false;
				return;
			}
			if (g_now - a_k.progressAt < kProgressWindow || g_now < a_k.engineGraceUntil) return;
			if (d <= a_k.moveStop + 1.0f && !a_k.dockRef) {
				a_k.moving = false;
				StopSteer(a_k);
				return;
			}
			if (a_k.wantFollow && !a_k.goalIsPoint && !a_k.moveGoal) {
				if (!a_k.followPathRequested) {
					a_k.followPathRequested = true;
					a_k.followPathStartedAt = g_now;
					Call("FollowPlayer", a_kitten, a_k.mode == Mode::kStealth ? 0.4f : d >= kPackageFollowFar ? 0.85f : 0.5f, a_k.moveStop);
					return;
				}
				if (d < kPackageFollowFar || g_now - a_k.followPathStartedAt < kProgressWindow) return;
			}
			if (a_kitten->boolFlags.none(RE::Actor::BOOL_FLAGS::kMovementBlocked)) {
				a_k.noNav = true;
				a_k.noNavUntil = g_now + kNoNavHold;
				a_k.routedAt = -100.0f;
				static int logged = 0;
				if (logged < 12) {
					++logged;
					REX::INFO("[RoboKitten] {:08X}: engine path stuck (moved {:.2f} m in {} s, {:.1f} m to go); steering over SurfaceMesh.",
						a_k.id, moved, kProgressWindow, d);
				}
			}
		}

		// Failsafe booster flame (user 2026-12-12: "make use of the real plasma flame code I already have in for fire
		// spells"; the plasma material drew as plain pink spheres, the mesh cones looked static). Ember particles in a
		// hydrogen FuelScope burn as a clean pale-blue flame (the fire spells' flame light), inside a MagicScope so
		// they clear when their time is up and leave nothing on the floor. Aimed along the nozzles' thrust line,
		// back and down in the kitten's own frame (0, -0.898, -0.439; +Y ahead), turned by its heading.
		void Booster(Kitten& k, RE::Actor* actor, const RE::NiPoint3& travel)
		{
			(void)travel;
			if (g_now < k.nextBoosterAt) return;
			k.nextBoosterAt = g_now + 0.04f;
			static const std::uint32_t ember = FLP::Catalog::Lookup("ember").value_or(21u);
			static const std::uint32_t fuel = FLP::Catalog::Lookup("hydrogen").value_or(FLP::Catalog::Lookup("fuel").value_or(0u));
			const float        yaw = actor->GetAngleZ();
			const RE::NiPoint3 axis{ std::sin(yaw) * -0.898f, std::cos(yaw) * -0.898f, -0.439f };
			const float        speed = k.hopping ? 1.1f : 0.8f;
			const float        life = k.hopping ? 0.10f : 0.08f;
			int                lit = 0;
			for (const char* socket : { "BoosterExhaust_L", "BoosterExhaust_R" }) {
				RE::NiPoint3 at{};
				if (!CMT::NodeWorld(actor, socket, at)) continue;
				FLP::Emit::MagicScope magic;
				FLP::Emit::FuelScope  burn(fuel);
				VisualFx::Overlay(at, axis, ember, 6u, speed, life);
				++lit;
			}
			static int logged = 0;
			if (logged < 6) {
				++logged;
				REX::INFO("[RoboKitten] {:08X} booster flame: {} nozzle(s), ember {} fuel {}", k.id, lit, ember, fuel);
			}
		}

		// A failsafe step from a_from to a_to: no wall in between (ray at paw-and-chest height, started a little ahead
		// so the kitten's own capsule is not hit), and for ground legs a floor under the new spot.
		[[nodiscard]] bool SafeStep(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, bool a_needFloor)
		{
			RE::NiPoint3 dir{ a_to.x - a_from.x, a_to.y - a_from.y, 0.0f };
			const float  len = std::hypot(dir.x, dir.y);
			if (len > 1e-4f) {
				dir = dir * (1.0f / len);
				// 2026-12-12 second bot run: with kBody = 1/2.8 the lower ray ran 3 cm above the floor, grazed it and refused
				// good steps ("failsafe gave up" every few seconds, the kitten rocking back and forth). Rays now at about
				// 12 and 25 cm; walkable surfaces (normal mostly up) are not walls; the last 0.35 m before the step's end
				// does not count (the dock pad or the player at the goal).
				for (const float up : { 0.33f * kBody, 0.7f * kBody }) {
					const RE::NiPoint3 s{ a_from.x + dir.x * 0.15f * kBody, a_from.y + dir.y * 0.15f * kBody, a_from.z + up };
					const RE::NiPoint3 e{ a_to.x + dir.x * 0.15f * kBody, a_to.y + dir.y * 0.15f * kBody, a_to.z + up };
					const auto hit = WorldRay::Cast(s, e);
					if (hit.hit && hit.normal.z < 0.6f && hit.point.GetDistance(e) > 0.35f) {
						return false;
					}
				}
			}
			if (a_needFloor) {
				const RE::NiPoint3 top{ a_to.x, a_to.y, a_to.z + 0.4f };
				const RE::NiPoint3 low{ a_to.x, a_to.y, a_to.z - 0.6f };
				if (!WorldRay::Cast(top, low).hit) {
					return false;
				}
			}
			return true;
		}

        bool ShieldPounce(Kitten&,RE::Actor*,RE::Actor*,RE::Actor*);
		// Every frame: move along the current leg. Legs are straight walks inside a patch or hops over a link
		// (jump/drop: ballistic-looking arc; climb: up first, then over the lip).
		void SteerTick(Kitten& a_k, RE::Actor* a_kitten, float a_seconds)
		{
			if (!a_k.hopping && !(a_k.noNav && a_k.moving)) {
				return;
			}
			if (a_kitten->IsDead() || a_k.mode == Mode::kDowned) {
				a_k.hopping = false;
				StopSteer(a_k);
				return;
			}
			const auto pos = a_kitten->GetPosition();
			// A package can start between the stall decision and the first recovery step.
			if (!a_k.hopping && !a_k.ownsMovementBlock &&
				std::hypot(pos.x - a_k.lastPos.x, pos.y - a_k.lastPos.y) >= kProgressMin) {
				ResumeNativeMove(a_k, a_kitten);
				return;
			}
			if (!a_k.legActive) {
				if (!a_k.hopping && (a_k.leg >= a_k.path.size() || g_now - a_k.routedAt >= kReroute)) {
					RE::NiPoint3 goalAt{};
					a_k.routedAt = g_now;
					a_k.leg = 0;
					if (!GoalPos(a_k, goalAt) || !SurfaceMesh::Route(a_k.id, pos, goalAt, a_k.path)) {
						a_k.path.clear();
					}
				}
				if (a_k.leg >= a_k.path.size()) {
					a_k.hopping = false;
					return;
				}
				a_k.legFrom = pos;
				const auto&  wp = a_k.path[a_k.leg];
				const float  flat = std::hypot(wp.at.x - pos.x, wp.at.y - pos.y);
				const bool   sneak = a_k.mode == Mode::kStealth || a_k.hidden;
				switch (wp.how) {
				case SurfaceMesh::LinkKind::kJump:
				case SurfaceMesh::LinkKind::kDrop:
					a_k.legDur = std::max(0.3f, flat / 4.5f + std::abs(wp.at.z - pos.z) * 0.15f);
					break;
				case SurfaceMesh::LinkKind::kClimb:
					a_k.legDur = 0.5f + std::max(0.0f, wp.at.z - pos.z) / 1.8f;
					break;
				default:
					a_k.legDur = std::max(0.05f, flat / (sneak ? kSteerSneak : kSteerRun));
					SetGait(a_k, a_kitten, sneak ? kSteerSneak : kSteerRun);
					break;
				}
				a_k.legT = 0.0f;
				a_k.legActive = true;
			}
			const auto& wp = a_k.path[a_k.leg];
			a_k.legT += a_seconds;
			const float t = std::min(1.0f, a_k.legT / a_k.legDur);
			const auto& a = a_k.legFrom;
			const auto& b = wp.at;
			RE::NiPoint3 p{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
			switch (wp.how) {
			case SurfaceMesh::LinkKind::kJump:
			case SurfaceMesh::LinkKind::kDrop: {
				const float apex = a_k.hopping && a_k.wallJump==WallJump::Phase::rebound ?
                    a_k.kickApex : SurfaceMesh::JumpApex(a, b);
				p.z += 4.0f * apex * t * (1.0f - t);
				break;
			}
			case SurfaceMesh::LinkKind::kClimb: {
				const auto ease = [](float x) { return x * x * (3.0f - 2.0f * x); };
				const float up = ease(std::min(1.0f, t / kClimbFaceEnd));
				const float over = ease(std::clamp((t - kClimbFaceEnd) / (1.0f - kClimbFaceEnd), 0.0f, 1.0f));
				// Raise the paws over the lip during the mantle and settle exactly on the destination.
				const float clearance = 0.05f * (4.0f * over * (1.0f - over));
				p = { a.x + (b.x - a.x) * over, a.y + (b.y - a.y) * over, a.z + (b.z - a.z) * up + clearance };
				break;
			}
			default:
				break;
			}
			const float dx = b.x - a.x, dy = b.y - a.y;
            if(a_k.hopping && a_k.wallJump==WallJump::Phase::approach)
                a_kitten->data.angle.z=WallJump::turn(a_k.plantYaw,a_k.kickYaw,a_k.legDur-a_k.legT);
			if (dx * dx + dy * dy > 1e-4f && !a_k.hopping) {
				const float turn = std::remainder(std::atan2(dx, dy) - a_kitten->data.angle.z, 6.2831853f);
				a_kitten->data.angle.z += turn * (1.0f - std::exp(-12.0f * a_seconds));   // face the way it goes (a hop away keeps facing the foe)
			}
			// 2026-12-12: never a raw move through the world. A failsafe step that would cross a wall, or a ground leg
			// with no floor under the new spot, is refused; the route is planned again, and after kSteerBlockLimit
			// refusals the failsafe hands back (bot runs: the kitten slid 48 m sideways and fell through the floor).
			if (!a_k.hopping && !SafeStep(pos, p, wp.how == SurfaceMesh::LinkKind::kWalk)) {
				a_k.legActive = false;
				a_k.path.clear();
				a_k.routedAt = -100.0f;
				if (++a_k.steerBlocks >= kSteerBlockLimit) {
					a_k.noNav = false;
					a_k.engineGraceUntil = g_now + kEngineGrace;
					a_k.steerBlocks = 0;
					StopSteer(a_k);
					REX::INFO("[RoboKitten] {:08X}: failsafe gave up (blocked by walls/floor {} times); back to the engine.", a_k.id, kSteerBlockLimit);
				}
				return;
			}
			// Keep the controller in sync, but do not let package locomotion drive it too.
			// Never take ownership of a block already set by a scene or another mod.
			if (a_k.noNav && !a_k.hopping) {
				if (!a_k.ownsMovementBlock && !a_kitten->boolFlags.none(RE::Actor::BOOL_FLAGS::kMovementBlocked)) {
					a_k.noNav = false;
					StopSteer(a_k);
					return;
				}
				a_kitten->boolFlags.set(RE::Actor::BOOL_FLAGS::kMovementBlocked);
				a_k.ownsMovementBlock = true;
			}
			a_k.setBy = "steer"; a_k.setAt = g_now; a_kitten->SetPosition(p, true);
			a_k.steerWritten = a_kitten->GetPosition();
			a_k.lastPos = a_k.steerWritten;
			a_k.steerDirection = { dx, dy, 0.0f };
			a_k.steerSample = true;
			// Apply thrust throughout a fallback route, including its flat approach.
			const bool longHop = (wp.how == SurfaceMesh::LinkKind::kJump || wp.how == SurfaceMesh::LinkKind::kDrop) &&
				a.GetDistance(b) > 2.5f;
			if (a_k.noNav || longHop) {
				Booster(a_k, a_kitten, p - pos);
			}
			if (t >= 1.0f) {
				a_k.legActive = false;
				++a_k.leg;
				if (a_k.hopping && a_k.leg >= a_k.path.size()) {
					a_k.hopping = false;
					StopSteer(a_k);
                    // Push off on the contact frame, without hovering for the
                    // next quarter-second mission decision.
                    if(a_k.mission==5 && a_k.wallJump==WallJump::Phase::approach) {
                        auto* foe=Resolve(a_k.missionRef);
                        if(!foe || foe->IsDead() ||
                           !ShieldPounce(a_k,a_kitten,RE::PlayerCharacter::GetSingleton(),foe))
                            a_k.wallJump=WallJump::Phase::missed;
                    }
				}
			}
		}

		// The pad inside the charging pod, in world space (pad offset from the fit of the nap on the cushion, in the
		// dock's own axes: right, forward, up).
		[[nodiscard]] RE::NiPoint3 DockPad(RE::TESObjectREFR* a_dock)
		{
			const auto  dp = a_dock->GetPosition();
			const float yaw = a_dock->GetAngleZ();
			const float lx = 0.006f * kPodScale, ly = -0.222f * kPodScale, lz = 0.579f * kPodScale;
			return RE::NiPoint3{ dp.x + std::cos(yaw) * lx + std::sin(yaw) * ly, dp.y - std::sin(yaw) * lx + std::cos(yaw) * ly, dp.z + lz };
		}

		// One jump to a point (perch, pounce): a single jump leg, facing the landing spot.
		void HopTo(Kitten& a_k, RE::Actor* a_kitten, const RE::NiPoint3& a_land)
		{
			StopSteer(a_k);
			const auto p = a_kitten->GetPosition();
			if (std::hypot(a_land.x - p.x, a_land.y - p.y) > 0.05f) {
				a_kitten->data.angle.z = std::atan2(a_land.x - p.x, a_land.y - p.y);
			}
			a_k.path.push_back({ a_land, SurfaceMesh::LinkKind::kJump });
			a_k.hopping = true;
		}

		// A top near the player the kitten can jump onto: a perch patch within reach of the player and one jump
		// above the kitten. Nearest to the player wins.
		bool FindPerch(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_player, RE::NiPoint3& a_out)
		{
			const auto kpos = a_kitten->GetPosition();
			const auto ppos = a_player->GetPosition();
			float      best = 1e9f;
			bool       found = false;
			for (const auto& pt : SurfaceMesh::Patches(a_k.id)) {
				const RE::NiPoint3 c{ pt.x, pt.y, pt.z };
				const float        rise = pt.z - kpos.z;
				const float        d = std::hypot(c.x - ppos.x, c.y - ppos.y);
				if (!pt.perch || pt.area < 0.06f || rise < 0.2f || rise > kPerchRiseMax || d > kPerchRange || d < 0.8f) {
					continue;
				}
				if (std::hypot(c.x - kpos.x, c.y - kpos.y) > 4.0f) {
					continue;
				}
				if (d < best) {
					best = d;
					a_out = c;
					found = true;
				}
			}
			return found;
		}

		// Melee hit: hop away from the attacker, onto a perch (crate, barrel) when one is in reach.
		bool HopAway(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_attacker)
		{
			const auto pos = a_kitten->GetPosition();
			auto       away = pos - a_attacker->GetPosition();
			away.z = 0.0f;
			const float len = std::hypot(away.x, away.y);
			if (len < 1e-3f) {
				away = { std::sin(a_kitten->GetAngleZ() + 3.14159f), std::cos(a_kitten->GetAngleZ() + 3.14159f), 0.0f };
			} else {
				away = { away.x / len, away.y / len, 0.0f };
			}
			RE::NiPoint3 land{ pos.x + away.x * kHopDist, pos.y + away.y * kHopDist, pos.z };
			bool         perch = false;
			float        best = 1e9f;
			for (const auto& pt : SurfaceMesh::Patches(a_k.id)) {
				if (!pt.perch || pt.z - pos.z > 1.1f) {
					continue;
				}
				const float dx = pt.x - pos.x, dy = pt.y - pos.y;
				const float d = std::hypot(dx, dy);
				if (d < 0.8f || d > 3.0f || (dx * away.x + dy * away.y) < 0.2f * d) {
					continue;   // too close, too far, or not away from the attacker
				}
				if (d < best) {
					best = d;
					land = { pt.x, pt.y, pt.z };
					perch = true;
				}
			}
			if (!perch) {
				RE::NiPoint3 top{};
				if (SurfaceMesh::TopAt(a_k.id, land, top) && std::abs(top.z - pos.z) < 1.0f) {
					land.z = top.z;
				} else if (SurfaceMesh::TopAt(a_k.id, land, top)) {
					land = { pos.x + away.x * 1.2f, pos.y + away.y * 1.2f, pos.z };   // a wall or a drop: short hop
				}
			}
			StopSteer(a_k);
			a_k.path.push_back({ land, SurfaceMesh::LinkKind::kJump });
			a_k.hopping = true;
			static int logged = 0;
			if (logged < 12) {
				++logged;
				REX::INFO("[RoboKitten] {:08X} hops away from {:08X}{}.", a_k.id, a_attacker->GetFormID(), perch ? " onto a perch" : "");
			}
			return true;
		}

		// --- shoulder ride -----------------------------------------------------------------
		void Dismount(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_player, bool a_toward = false, RE::Actor* a_foe = nullptr)
		{
			if (!a_k.riding) {
				return;
			}
			a_k.riding = false;
			const auto  pp = a_player->GetPosition();
			const float yaw = a_player->GetAngleZ();
			RE::NiPoint3 land{ pp.x + std::cos(yaw) * 0.7f, pp.y - std::sin(yaw) * 0.7f, pp.z };   // to the player's right
			if (a_toward && a_foe) {
				const auto  fp = a_foe->GetPosition();
				const float len = std::max(0.01f, std::hypot(fp.x - pp.x, fp.y - pp.y));
				land = { pp.x + (fp.x - pp.x) / len * 1.5f, pp.y + (fp.y - pp.y) / len * 1.5f, pp.z };
			}
			RE::NiPoint3 top{};
			if (SurfaceMesh::TopAt(a_k.id, land, top) && std::abs(top.z - pp.z) < 1.0f) {
				land.z = top.z;
			}
			a_k.shoulderDropUntil = g_now + 1.5f;
			HopTo(a_k, a_kitten, land);
			REX::INFO("[RoboKitten] {:08X} hops down from the player's shoulder.", a_k.id);
		}

		// Every frame while riding: sit on the player's left shoulder, facing where they face.
		// 2026-12-07 in game: on the clavicle node it hovered in the air (the bone is not where the body is, e.g. in
		// first person) and whistled (SetPosition with the character controller each frame read as a fast fall).
		// So the seat comes from the player's own position (shoulder height, left side), the bone only when it sits
		// at a believable shoulder height; and the controller is not dragged along.
		void RideTick(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_player)
		{
			const auto  pp = a_player->GetPosition();
			const float yaw = a_player->GetAngleZ();
			const RE::NiPoint3 fwd{ std::sin(yaw), std::cos(yaw), 0.0f };
			const RE::NiPoint3 left{ -std::cos(yaw), std::sin(yaw), 0.0f };
			RE::NiPoint3 at{ pp.x + left.x * kRideSide - fwd.x * kRideBack, pp.y + left.y * kRideSide - fwd.y * kRideBack,
				pp.z + kRideHeight };
			RE::NiPoint3 bone{};
			if (CMT::NodeWorld(a_player, kRideNode, bone) && bone.z > pp.z + 1.1f && bone.z < pp.z + 1.8f &&
				std::hypot(bone.x - pp.x, bone.y - pp.y) < 0.4f) {
				at = { bone.x - fwd.x * kRideBack, bone.y - fwd.y * kRideBack, bone.z + kRideUp };
			}
			a_kitten->data.angle.z = yaw;
			const float t = std::clamp((g_now - a_k.shoulderMountAt) / 0.55f, 0.0f, 1.0f);
			at = a_k.shoulderStart + (at - a_k.shoulderStart) * t;
			at.z += 0.20f * 4.0f * t * (1.0f - t);
			a_k.setBy = "ride"; a_k.setAt = g_now; a_kitten->SetPosition(at, false);
		}

		// --- swimming ------------------------------------------------------------------------
		void Sound(std::uint32_t a_kitten, const char* a_event);   // defined with the sound listener below
		void BarkVoice();                                          // the nearest kitten mouths a spoken HUD line
		void GiveXP(std::uint32_t a_kitten, float a_amount, const char* a_why);   // growth, defined with the bond helpers

		[[nodiscard]] bool WaterSurface(RE::Actor* a_actor, float& a_z)
		{
			if (!a_actor || !a_actor->IsInWater()) {
				return false;
			}
			const auto lock = a_actor->loadedData.LockRead();
			const auto* data = *lock;
			if (!data || data->relevantWaterHeight < -1.0e5f) {
				return false;
			}
			a_z = data->relevantWaterHeight;
			return true;
		}

		// Every frame: in water deeper than kSwimDepth it floats and paddles toward its goal (native, no controller:
		// the walk type has no swim speeds). Leaving the water: splash, shake off.
		bool SwimTick(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_player, float a_seconds)
		{
			float      surface = 0.0f;
			const auto pos = a_kitten->GetPosition();
			const bool deep = WaterSurface(a_kitten, surface) && surface - pos.z > (a_k.swimming ? kSwimDepth * 0.5f : kSwimDepth);
			if (!deep) {
				if (a_k.swimming) {
					a_k.swimming = false;
					Sound(a_k.id, "robokitten_splash");
					Sound(a_k.id, "robokitten_shake");
					REX::INFO("[RoboKitten] {:08X} climbs out of the water and shakes off.", a_k.id);
				}
				return false;
			}
			if (!a_k.swimming) {
				a_k.swimming = true;
					a_k.nextDiveAt = g_now + 4.0f;
					a_k.diveUntil = 0.0f;
				Sound(a_k.id, "robokitten_splash");
				StopSteer(a_k);
				a_k.hopping = false;
				REX::INFO("[RoboKitten] {:08X} swims.", a_k.id);
			}
			RE::NiPoint3 goal{};
			if (!GoalPos(a_k, goal)) {
				goal = a_player->GetPosition();
			}
			RE::NiPoint3 next{ pos.x, pos.y, surface - kSwimFloat };
			const float  dx = goal.x - pos.x, dy = goal.y - pos.y;
			const float  d = std::hypot(dx, dy);
			if (d > 3.0f && goal.z < surface - 0.45f && g_now >= a_k.nextDiveAt) {
				a_k.diveUntil = g_now + 1.2f;
				a_k.nextDiveAt = g_now + 6.0f;
			}
			if (g_now < a_k.diveUntil) next.z -= 0.28f * std::sin(3.14159265f * (a_k.diveUntil - g_now) / 1.2f);
			if (d > 1.5f) {
				const float step = std::min(d, kSwimSpeed * a_seconds);
				next.x += dx / d * step;
				next.y += dy / d * step;
				a_kitten->data.angle.z = std::atan2(dx, dy);
			}
			a_k.setBy = "swim"; a_k.setAt = g_now; a_kitten->SetPosition(next, false);
			if (g_now >= a_k.paddleAt) {
				a_k.paddleAt = g_now + kPaddleEvery;
				Sound(a_k.id, "robokitten_paddle");
			}
			return true;
		}

		// --- climbing creatures --------------------------------------------------------------
		void StopCling(Kitten& a_k, RE::Actor* a_kitten)
		{
			if (!a_k.clingMount) {
				return;
			}
			auto* mount = Resolve(a_k.clingMount);
			a_k.clingMount = 0;
			a_k.clinging = false;
			a_k.clingReadyAt = g_now + kClingCooldown;
			if (a_kitten && mount) {   // drop off to the side, away from its head
				const auto  mp = mount->GetPosition();
				const float yaw = mount->GetAngleZ();
				const float side = 1.4f;   // clear of a big creature's flank
				RE::NiPoint3 land{ mp.x + std::cos(yaw) * side, mp.y - std::sin(yaw) * side, mp.z };
				HopTo(a_k, a_kitten, land);
			}
			REX::INFO("[RoboKitten] {:08X} lets go of its mount.", a_k.id);
		}

		// Ladder hook: two or more foes and a big one close: jump on it, taunt the others onto itself.
		bool TryCling(Kitten& a_k, RE::Actor* a_kitten, const std::vector<RE::Actor*>& a_foes)
		{
			if (a_k.clingMount || g_now < a_k.clingReadyAt || a_foes.size() < 2 || a_k.hopping) {
				return false;
			}
			RE::Actor*   best = nullptr;
			RE::NiPoint3 seat{};
			float        bestD = kClingReach;
			for (const auto& m : SurfaceMesh::Mounts(a_k.id)) {
				if (m.player || m.dead) {
					continue;
				}
				auto* a = Resolve(m.actor);
				if (!a || a->IsDead() || std::find(a_foes.begin(), a_foes.end(), a) == a_foes.end()) {
					continue;   // only foes get climbed
				}
				const float d = Dist(a_kitten, a);
				if (d < bestD) {
					bestD = d;
					best = a;
					seat = m.seat;
				}
			}
			if (!best) {
				return false;
			}
			CMT::SeatNode(best, seat);   // fresh position
			Call("Calm", a_kitten);
			a_k.moving = false;
			HopTo(a_k, a_kitten, seat);
			a_k.clingMount = best->GetFormID();
			a_k.clingUntil = g_now + kClingTime;
			int taunted = 0;
			for (auto* f : a_foes) {
				if (f != best && taunted < 2) {
					Call("Taunt", f, a_kitten);   // shoot the kitten: the shots land on their friend
					++taunted;
				}
			}
			REX::INFO("[RoboKitten] {:08X} climbs onto {:08X} and taunts {} foe(s).", a_k.id, best->GetFormID(), taunted);
			return true;
		}

		// Every frame while on its back: sit on the mount's seat node, facing where it faces.
		void ClingTick(Kitten& a_k, RE::Actor* a_kitten)
		{
			auto* mount = Resolve(a_k.clingMount);
			RE::NiPoint3 seat{};
			if (!mount || mount->IsDead() || !CMT::SeatNode(mount, seat)) {
				StopCling(a_k, a_kitten);
				return;
			}
			a_kitten->data.angle.z = mount->GetAngleZ();
			a_k.setBy = "cling"; a_k.setAt = g_now; a_kitten->SetPosition(RE::NiPoint3{ seat.x, seat.y, seat.z + 0.05f * kBody }, false);
		}

		// --- riding a creature (on order) ----------------------------------------------------
		// Unlike cling (combat, a foe, timed) this is a peaceful ride the player orders from the wheel. The seat is a
		// named node looked up directly each frame (CMT::NodeWorld); CMT::SeatNode's full search (3D walk + sidecar
		// JSON read) runs once, only when the creature has neither Mount_Saddle nor Mount_BackCargo.
		[[nodiscard]] bool MountSeatName(RE::Actor* a_mount, std::string& a_name)
		{
			RE::NiPoint3 p{};
			for (const char* n : kMountSeats) {
				if (CMT::NodeWorld(a_mount, n, p)) {
					a_name = n;
					return true;
				}
			}
			std::string picked;
			if (CMT::SeatNode(a_mount, p, &picked) && !picked.empty()) {
				a_name = picked;
				return true;
			}
			return false;
		}

		void StopMount(Kitten& a_k, RE::Actor* a_kitten, const char* a_why)
		{
			if (!a_k.mountRef) {
				return;
			}
			auto* mount = Resolve(a_k.mountRef);
			const bool was = a_k.mounted;
			a_k.mountRef = 0;
			a_k.mounted = false;
			a_k.mountSeat.clear();
			if (was && a_kitten && mount) {   // hop down beside it, clear of its flank
				const auto  mp = mount->GetPosition();
				const float yaw = mount->GetAngleZ();
				const float side = 0.7f + std::clamp(a_kitten->GetPosition().z - mp.z, 0.0f, 2.5f);   // bigger mount: wider
				RE::NiPoint3 land{ mp.x + std::cos(yaw) * side, mp.y - std::sin(yaw) * side, mp.z };
				RE::NiPoint3 top{};
				if (SurfaceMesh::TopAt(a_k.id, land, top) && std::abs(top.z - mp.z) < 1.5f) {
					land.z = top.z;
				}
				HopTo(a_k, a_kitten, land);
			}
			REX::INFO("[RoboKitten] {:08X} stops riding ({}).", a_k.id, a_why);
		}

		// Every frame while on it: sit on the seat node, facing where the creature faces.
		void MountTick(Kitten& a_k, RE::Actor* a_kitten)
		{
			auto*        mount = Resolve(a_k.mountRef);
			RE::NiPoint3 seat{};
			if (!mount || mount->IsDead() || !CMT::NodeWorld(mount, a_k.mountSeat, seat)) {
				StopMount(a_k, a_kitten, "mount gone");
				return;
			}
			if (a_k.mountSeat.starts_with("Mount_Kitten")) CMT::Living::KittenSeat(mount, seat);
			a_kitten->data.angle.z = mount->GetAngleZ();
			a_k.setBy = "mount"; a_k.setAt = g_now; a_kitten->SetPosition(RE::NiPoint3{ seat.x, seat.y, seat.z + 0.03f * kBody }, false);
		}

		// --- cover -------------------------------------------------------------------------
		// A surface-map spot near the kitten that the foe cannot see: a WorldRay cast from the foe's eyes to the
		// spot (kitten height) hits something before it gets there. Closest such spot wins.
		bool SeekCover(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_foe)
		{
			if (!a_foe) {
				return false;
			}
			const auto patches = SurfaceMesh::Patches(a_k.id);
			if (patches.empty()) {
				return false;
			}
			const auto kpos = a_kitten->GetPosition();
			const auto fpos = a_foe->GetPosition();
			struct Cand
			{
				RE::NiPoint3 at;
				float        d;
			};
			std::vector<Cand> cands;
			for (const auto& p : patches) {
				const RE::NiPoint3 c{ p.x, p.y, p.z };
				const float        d = kpos.GetDistance(c);
				if (d < kCoverMin || d > kCoverMax || c.GetDistance(fpos) < kCoverFoeMin || p.area < 0.1f || std::abs(p.z - kpos.z) > 1.2f) {
					continue;
				}
				cands.push_back({ c, d });
			}
			std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d < b.d; });
			const RE::NiPoint3 eye{ fpos.x, fpos.y, fpos.z + 1.4f };
			int tries = 0;
			for (const auto& c : cands) {
				if (++tries > kCoverTries) {
					break;
				}
				const RE::NiPoint3 to{ c.at.x, c.at.y, c.at.z + 0.15f };
				auto               dir = to - eye;
				const float        len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
				if (len < 1.0f) {
					continue;
				}
				dir = dir * (1.0f / len);
				const RE::NiPoint3 from = eye + dir * 0.6f;   // clear of the foe's own body
				const auto         hit = WorldRay::Cast(from, to);
				if (hit.hit && hit.point.GetDistance(to) > 0.3f) {
					WantMovePoint(a_k, a_kitten, c.at, 0.4f);
					Call("GoTo", a_kitten, c.at.x, c.at.y, c.at.z, 1.0f);
					static int logged = 0;
					if (logged < 12) {
						++logged;
						REX::INFO("[RoboKitten] {:08X} hides {:.1f} m away, out of {:08X}'s sight ({} spots tried).", a_k.id, c.d,
							a_foe->GetFormID(), tries);
					}
					return true;
				}
			}
			return false;
		}

		// --- stealth missions -------------------------------------------------------------
		// Orders from the wheel's STEALTH branch. Scout: go where the player aims, watch, report the hostiles
		// near it, come back. Snatch: fetch the loose item nearest the aim point into the player's pack.
		// Hunt: stalk the aimed target and strike only while it is unaware. "Unseen" = no hostile had the
		// kitten as its combat target during the run. Goals and rewards: Papyrus arc_robokitten.MissionProgress
		// (0 Ghost Run = unseen scouting runs, 1 Silent Paws = strikes on unaware foes, 2 Light Paws = snatches).
		enum MissionGoal : int { kGoalGhost = 0, kGoalSilent = 1, kGoalSnatch = 2 };

		void Hud(const std::string& a_text)
		{
			VmBridge::NotifyHud(a_text.c_str());
			static int logged = 0;
			if (logged < 400) {   // also in the log, so bot tests can read what the kitten reported
				++logged;
				REX::INFO("[RoboKitten] HUD: {}", a_text);
			}
		}

		// Familiar Pounce charge glow: a vanilla effect shader on the kitten while it carries the charge.
		void ChargeGlow(RE::Actor* a_kitten, bool a_on)
		{
			auto* fx = g_chargeShader ? RE::TESForm::LookupByID(g_chargeShader) : nullptr;
			if (a_kitten && fx) {
				Call("ChargeGlow", a_kitten, fx, a_on);
			}
		}

		// --- personality (design "Lessons from Broodmother": sassy barks tailored to the target's real weakness, short
		// feedback). HUD lines in a robot cat's voice, at most one every kBarkGap s; never while the player sneaks.
		constexpr float kBarkGap = 40.0f;
		bool Bark(const char* const* a_lines, std::size_t a_count, int a_chance = 100)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!g_barks || a_count == 0 || g_now < g_barkAt || (player && player->IsSneaking()) || std::rand() % 100 >= a_chance) {
				return false;
			}
			g_barkAt = g_now + kBarkGap;
			const std::string name = g_name.empty() ? std::string("Kitten") : g_name;
			Hud(name + ": " + a_lines[std::rand() % a_count]);
			BarkVoice();
			return true;
		}
		template <std::size_t N>
		bool Bark(const char* const (&a_lines)[N], int a_chance = 100) { return Bark(a_lines, N, a_chance); }

		bool RaceKeyword(RE::Actor* a_actor, std::uint32_t a_kw)
		{
			auto* race = a_actor ? a_actor->race : nullptr;
			bool  hit = false;
			if (race) {
				race->ForEachKeyword([&](RE::BGSKeyword* a_k) {
					if (a_k && a_k->GetFormID() == a_kw) {
						hit = true;
						return RE::BSContainer::ForEachResult::kStop;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			return hit;
		}

		// Taunt lines picked by what the foe is (its real weakness, Broodmother's Shame insults).
		void TauntBark(std::uint32_t a_foe)
		{
			static constexpr const char* kRobot[]{ "Your firmware predates your warranty.", "Beep boop. That was an insult.",
				"I have more processing power in my tail." };
			static constexpr const char* kCreature[]{ "Big. Slow. Delicious data.", "Here, kitty. Wait. That is me.",
				"Your hide has a weak spot. I found it." };
			static constexpr const char* kHurt[]{ "You are leaking. Try harder.", "Your vitals are adorable.",
				"Lie down. Save us both the time." };
			static constexpr const char* kHuman[]{ "Eyes down here, biped.", "You aim like you have paws.",
				"Ankles detected. Commencing." };
			auto* foe = Resolve(a_foe);
			if (!foe) {
				return;
			}
			if (RaceKeyword(foe, 0x002702C9)) {   // ActorTypeRobot
				Bark(kRobot, 70);
			} else if (HealthFraction(foe) < 0.35f) {
				Bark(kHurt, 70);
			} else if (!RaceKeyword(foe, 0x0025E194)) {   // not ActorTypeHuman: a creature
				Bark(kCreature, 70);
			} else {
				Bark(kHuman, 70);
			}
		}

		void EndMission(Kitten& a_k)
		{
			if (a_k.heldCharge) {   // cut short: discharge where it stands, so the paid cast is never lost
				auto fire = std::move(a_k.heldCharge);
				a_k.heldCharge = nullptr;
				if (auto* a = Resolve(a_k.id); a && !a->IsDead()) {
					ChargeGlow(a, false);
					(void)fire(a);
				}
			}
			a_k.mission = 0;
            if(a_k.wallJump!=WallJump::Phase::none) a_k.hopping=false;
            a_k.wallJump=WallJump::Phase::none;
			a_k.missionPhase = 0;
			a_k.missionRef = 0;
			a_k.goalIsPoint = false;
			a_k.moving = false;
			a_k.followAt = 0.0f;
			StopSteer(a_k);
		}

		void StartMission(Kitten& a_k, int a_kind, const RE::NiPoint3& a_at, std::uint32_t a_ref)
		{
			EndMission(a_k);
			a_k.mission = a_kind;
			{
				static int logged = 0;
				if (logged < 30) {
					++logged;
					static constexpr const char* kNames[]{ "", "scout", "snatch", "hunt", "disarm", "pounce", "carry charge" };
					REX::INFO("[RoboKitten] {:08X} mission {} started (ref {:08X}, point {:.1f},{:.1f},{:.1f}).", a_k.id,
						a_kind >= 1 && a_kind <= 6 ? kNames[a_kind] : "?", a_ref, a_at.x, a_at.y, a_at.z);
				}
			}
			a_k.missionPoint = a_at;
			a_k.missionRef = a_ref;
			a_k.missionUntil = g_now + kMissionTime;
			a_k.missionIssuedAt = -100.0f;
			a_k.missionSeen = false;
			if (a_k.riding) {   // a mission starts from the ground
				if (auto* a = Resolve(a_k.id); a) {
					Dismount(a_k, a, RE::PlayerCharacter::GetSingleton());
				}
			}
			a_k.seenCheckAt = 0.0f;
			a_k.witness = 0;
			a_k.huntNoticed = 0;
			a_k.waiting = false;
			a_k.orderTarget = 0;
		}

		[[nodiscard]] std::vector<RE::Actor*> HostilesNear(RE::Actor* a_player, RE::Actor* a_kitten, float a_radius)
		{
			auto list = Targeting::HostilesInRange(a_player, kScoutAim + a_radius + 10.0f);
			list.erase(std::remove_if(list.begin(), list.end(), [&](RE::Actor* a) {
				return !a || a->IsDead() || IsKitten(a) || Dist(a, a_kitten) > a_radius;
			}), list.end());
			return list;
		}

		// Go toward a point by the engine (Papyrus GoTo, a temporary marker + PathToReference), re-issued now and
		// then; the navmesh fallback takes over through the move intent when the engine makes no progress.
		// --- threat-aware routes (2026-12-09; ROBO_KITTEN.md "Threat-aware routes") ----------------------------------
		// What it heard or saw in the last 20 s (g_heard, from HearingTick) becomes a threat map: a danger circle round
		// each contact (9 m; 14 m while it fights; 25 m for turrets). Travel to a mission point routes around them:
		// if the straight line crosses a circle, a detour point beside that circle is picked, preferring a side the foe
		// cannot see (a ray from its eyes is blocked, as in SeekCover), then the shorter way. A goal inside a danger
		// circle, or no detour that works: it stops and reports on the device. The mission's own target is no threat.
		// Not yet: hazard zones (fire / acid / radiation fields, mines), and a sneak gait across unavoidable gaps.
		constexpr float kRouteReplan = 1.0f;
		constexpr float kThreatRadius = 9.0f;
		constexpr float kThreatRadiusCombat = 14.0f;
		constexpr float kThreatRadiusTurret = 25.0f;
		constexpr float kRouteMargin = 2.0f;
		constexpr float kRouteSightRange = 30.0f;   // beyond this a foe's view does not matter for picking a side

		struct Threat
		{
			std::uint32_t id{ 0 };
			RE::NiPoint3  pos{};
			float         radius{ 0.0f };
		};

		[[nodiscard]] std::vector<Threat> ThreatMap(std::uint32_t a_ignore)
		{
			std::vector<Threat> out;
			for (const auto& [id, h] : g_heard) {
				if (id == a_ignore || g_now - h.at > kHearMemory) {
					continue;
				}
				auto* foe = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!foe || foe->IsDead()) {
					continue;
				}
				const bool turret = RaceKeyword(foe, 0x003C3672);
				out.push_back({ id, foe->GetPosition(), turret ? kThreatRadiusTurret : (foe->IsInCombat() ? kThreatRadiusCombat : kThreatRadius) });
			}
			return out;
		}

		// Can the threat see this spot (kitten height)? A ray from its eyes reaches the spot unblocked.
		[[nodiscard]] bool ThreatSees(const Threat& a_t, const RE::NiPoint3& a_spot)
		{
			if (a_t.pos.GetDistance(a_spot) > kRouteSightRange) {
				return false;
			}
			const RE::NiPoint3 eye{ a_t.pos.x, a_t.pos.y, a_t.pos.z + 1.4f };
			const RE::NiPoint3 to{ a_spot.x, a_spot.y, a_spot.z + 0.15f };
			const auto         dir = Unit(to - eye);
			const auto         hit = WorldRay::Cast(eye + dir * 0.6f, to);
			return !(hit.hit && hit.point.GetDistance(to) > 0.3f);
		}

		[[nodiscard]] float Dist2D(const RE::NiPoint3& a, const RE::NiPoint3& b)
		{
			return std::hypot(a.x - b.x, a.y - b.y);
		}

		// Distance along a->b (2D) at which the segment first enters the circle, or -1 when it misses it.
		[[nodiscard]] float SegmentHits(const RE::NiPoint3& a, const RE::NiPoint3& b, const Threat& t)
		{
			const float dx = b.x - a.x, dy = b.y - a.y;
			const float len = std::hypot(dx, dy);
			if (len < 0.01f) {
				return -1.0f;
			}
			const float ux = dx / len, uy = dy / len;
			const float along = (t.pos.x - a.x) * ux + (t.pos.y - a.y) * uy;
			const float cx = a.x + ux * along, cy = a.y + uy * along;
			const float off = std::hypot(t.pos.x - cx, t.pos.y - cy);
			if (off >= t.radius) {
				return -1.0f;
			}
			const float enter = along - std::sqrt(t.radius * t.radius - off * off);
			return enter <= len ? (std::max)(0.0f, enter) : -1.0f;
		}

		[[nodiscard]] bool InsideAny(const RE::NiPoint3& p, const std::vector<Threat>& a_map)
		{
			for (const auto& t : a_map) {
				if (Dist2D(p, t.pos) < t.radius) {
					return true;
				}
			}
			return false;
		}

		// Next point to walk to: the goal itself, a detour beside the first circle in the way, or nothing (blocked).
		void PlanRoute(Kitten& a_k, RE::Actor* a_kitten, const RE::NiPoint3& a_goal)
		{
			a_k.routeAt = g_now + kRouteReplan;
			const auto map = ThreatMap(a_k.missionRef);
			a_k.routeThreats = static_cast<int>(map.size());
			a_k.routeDetour = false;
			a_k.routeBlocked = false;
			a_k.routeStandoff = false;
			a_k.routeWp = a_goal;
			if (map.empty()) {
				return;
			}
			const auto from = a_kitten->GetPosition();
			RE::NiPoint3 goal = a_goal;
			if (InsideAny(goal, map)) {
				if (a_k.mission != 1) {
					a_k.routeBlocked = true;
					return;
				}
				// Scouting: watch from the edge. Already inside a circle itself: it watches from where it stands.
				if (InsideAny(from, map)) {
					a_k.routeWp = from;
					a_k.routeDetour = true;
					a_k.routeStandoff = true;
					return;
				}
				// Otherwise pull the point back toward the kitten until it is outside every circle.
				const auto back = Unit(RE::NiPoint3{ from.x - goal.x, from.y - goal.y, 0.0f });
				const float span = Dist2D(from, goal);
				bool        found = false;
				for (float d = 1.0f; d < span; d += 1.0f) {
					const RE::NiPoint3 p{ goal.x + back.x * d, goal.y + back.y * d, goal.z };
					if (!InsideAny(p, map)) {
						goal = p;
						found = true;
						break;
					}
				}
				if (!found) {
					a_k.routeBlocked = true;
					return;
				}
				a_k.routeWp = goal;
				a_k.routeDetour = true;   // a stand-off point, not the asked one
				a_k.routeStandoff = true;
			}
			const auto& a_goalUse = goal;
			const Threat* first = nullptr;
			float         firstAt = 1e9f;
			for (const auto& t : map) {
				if (Dist2D(from, t.pos) < t.radius) {
					continue;   // already inside one: just keep going out of it toward the goal
				}
				const float at = SegmentHits(from, a_goalUse, t);
				if (at >= 0.0f && at < firstAt) {
					firstAt = at;
					first = &t;
				}
			}
			if (!first) {
				return;
			}
			// Two candidate points, either side of the circle, square to the line of travel.
			const float dx = a_goalUse.x - from.x, dy = a_goalUse.y - from.y;
			const float len = (std::max)(0.01f, std::hypot(dx, dy));
			const float px = -dy / len, py = dx / len;
			const float r = first->radius + kRouteMargin;
			struct Cand
			{
				RE::NiPoint3 at;
				float        cost;
			};
			std::vector<Cand> cands;
			for (const float side : { 1.0f, -1.0f }) {
				RE::NiPoint3 c{ first->pos.x + px * r * side, first->pos.y + py * r * side, from.z };
				if (InsideAny(c, map)) {
					continue;
				}
				float cost = Dist2D(from, c) + Dist2D(c, a_goalUse);
				for (const auto& t : map) {
					if (ThreatSees(t, c)) {
						cost += 25.0f;   // a side in someone's view: only if there is no hidden one
					}
				}
				cands.push_back({ c, cost });
			}
			if (cands.empty()) {
				a_k.routeBlocked = true;
				return;
			}
			std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.cost < b.cost; });
			a_k.routeWp = cands.front().at;
			a_k.routeDetour = true;
			a_k.routeStandoff = false;   // a detour on the way, not the stand-off point yet
		}

		void MissionGo(Kitten& a_k, RE::Actor* a_kitten, const RE::NiPoint3& a_at, float a_stop)
		{
			RE::NiPoint3 go = a_at;
			float        stop = a_stop;
			if (g_routes) {
				if (g_now >= a_k.routeAt || a_k.routeWp.GetDistance(a_at) > 50.0f) {
					PlanRoute(a_k, a_kitten, a_at);
				}
				if (a_k.routeBlocked) {
					if (g_now - a_k.routeReportAt > 10.0f) {
						a_k.routeReportAt = g_now;
						Hud(std::format("Kitten Remote: path blocked by {} threat{}; holding.", a_k.routeThreats,
							a_k.routeThreats == 1 ? "" : "s"));
					}
					a_k.moving = false;   // stop and wait: the map refreshes every second
					return;
				}
				if (a_k.routeDetour) {
					go = a_k.routeWp;
					stop = 1.0f;
					if (Dist2D(a_kitten->GetPosition(), go) < 1.5f) {
						a_k.routeAt = 0.0f;   // reached the detour point: plan the next leg now
					}
				}
			}
			WantMovePoint(a_k, a_kitten, go, stop);
			const bool newPoint = a_k.routeIssued.GetDistance(go) > 1.5f;
			if (!a_k.noNav && (newPoint || g_now - a_k.missionIssuedAt >= kMissionReissue)) {
				a_k.missionIssuedAt = g_now;
				a_k.routeIssued = go;
				Call("GoTo", a_kitten, go.x, go.y, go.z, 0.6f);
			}
		}

        // Check the same parabolic jump as SteerTick. A failed query cannot
        // authorize an extended leap through scenery.
        WallJump::Clearance ClearPounce(RE::Actor* cat,RE::NiPoint3 end,float apex,bool report)
        {
            auto start=cat->GetPosition();
            start.z+=.14f;
            end.z+=.14f;
            auto prev=start;
            for(int i=1;i<=10;++i) {
                const float t=i*.1f;
                auto p=start+(end-start)*t;
                p.z+=4.f*apex*t*(1.f-t);
                const auto check=WorldRay::CastFor(cat,prev,p);
                if(!check.queried || check.hit) {
                    if(report) REX::INFO("[RoboKitten] kick arc apex={} sample={} queried={} hit={} body={} distance={}",
                        apex,i,check.queried,check.hit,check.body,check.distance);
                    return check.queried ? WallJump::Clearance::blocked : WallJump::Clearance::unknown;
                }
                prev=p;
            }
            return WallJump::Clearance::clear;
        }

        bool ShieldPounce(Kitten& k,RE::Actor* cat,RE::Actor* player,RE::Actor* target)
        {
            using Phase=WallJump::Phase;
            const bool pushing=k.wallJump==Phase::approach;
            if(!player || player->IsDead() || cat->parentCell!=player->parentCell ||
               target->parentCell!=player->parentCell || !target->IsHostileToActor(player)) {
                if(pushing) REX::INFO("[RoboKitten] kick cancelled: carrier context or hostile target lost");
                return false;
            }
            auto point=[](RE::NiPoint3 p){return WallJump::V{p.x,p.y,p.z};};
            const auto from=point(cat->GetPosition()), foe=point(target->GetPosition());
            auto board=[&](RE::Actor* owner,bool right)->std::optional<WallJump::Pose>{
                if(!owner || owner==cat || owner==target || owner->IsDead() ||
                   owner->parentCell!=cat->parentCell) return {};
                if(owner==player) return CombatShields::guard.springboard();
                const auto p=DW::Akimbo::HeldShield(owner,right?"WEAPON":"WeaponLeft",true);
                const float yaw=owner->data.angle.z;
                if(!WallJump::presented(p,point(owner->GetPosition()),{std::sin(yaw),std::cos(yaw),0})) return {};
                return p;
            };
            std::optional<WallJump::V> next;
            if(pushing){
                auto plate=board(k.boardOwner==player->GetFormID() ? player : Resolve(k.boardOwner),k.boardRight);
                if(plate) next=WallJump::rebound(*plate,from,foe);
                if(!next) {
                    const auto pad=plate ? WallJump::pad(*plate) : std::optional<WallJump::V>{};
                    REX::INFO("[RoboKitten] kick cancelled owner={:08X} plate={} pad={} gapM={} forward={}",
                        k.boardOwner,bool(plate),bool(pad),pad ? std::sqrt((*pad-from).norm2()) : -1.f,
                        pad && WallJump::forward(*plate,*pad,foe));
                }
            }else{
                WallJump::Choice choice;
                if(auto p=board(player,false)) choice.consider(player->GetFormID(),false,*p,from,foe);
                for(auto* owner:Targeting::ActorsNearPoint(player,cat->GetPosition(),6.2f,player))
                    for(bool right:{false,true})
                        if(auto p=board(owner,right)) choice.consider(owner->GetFormID(),right,*p,from,foe);
                next=choice.point;
                k.boardOwner=choice.owner;
                k.boardRight=choice.right;
            }
            if(!next) return false;
            const RE::NiPoint3 at{next->x,next->y,next->z};
            const float apex=SurfaceMesh::JumpApex(cat->GetPosition(),at);
            if(pushing) {
                const auto kick=WallJump::kickArc(apex,[&](float height){return ClearPounce(cat,at,height,true);});
                if(!kick) return false;
                k.kickApex=*kick;
                if(*kick<apex) REX::INFO("[RoboKitten] low shield kick apex={} original={}",*kick,apex);
            } else if(ClearPounce(cat,at,apex,false)!=WallJump::Clearance::clear) return false;
            k.moving=false;
            HopTo(k,cat,at);
            if(!pushing) {
                k.plantYaw=cat->data.angle.z;
                k.kickYaw=std::atan2(foe.x-next->x,foe.y-next->y);
            }
            k.wallJump=pushing ? Phase::rebound : Phase::approach;
            // The next tick normally starts a leg from a fresh controller
            // position. Preserve the exact start we just checked at contact.
            if(pushing) {
                k.legFrom=cat->GetPosition();
                k.legT=0.f;
                k.legDur=(std::max)(WallJump::kickTime,.65f*(std::hypot(at.x-k.legFrom.x,at.y-k.legFrom.y)/4.5f+
                    std::abs(at.z-k.legFrom.z)*.15f));
                k.legActive=true;
            }
            REX::INFO("[RoboKitten] {:08X} shield {} toward {:08X} owner={:08X} right={}",k.id,
                pushing ? "push-off" : "approach",target->GetFormID(),k.boardOwner,k.boardRight);
            return true;
        }

		// True while a mission runs this tick (the ladder stops here).
		bool RunMission(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_player)
		{
			if (!a_k.mission) {
				return false;
			}
			if (g_now >= a_k.missionUntil) {
				Hud("Kitten: mission called off (took too long).");
				REX::INFO("[RoboKitten] {:08X} mission {} timed out.", a_k.id, a_k.mission);
				EndMission(a_k);
				return false;
			}
			const auto nearKitten = HostilesNear(a_player, a_kitten, kScoutRadius);
			for (auto* f : nearKitten) {
				if (Targeting::CombatTarget(f) == a_kitten && !a_k.missionSeen) {
					a_k.missionSeen = true;
					Publish(kTopicMission, a_k.id, f->GetFormID(), 1);   // spotted
				}
			}
			// The engine's own detection, asked through Papyrus (kitten.IsDetectedBy(foe)); answers come back through
			// the native ReportSeen, a little later. Hostiles: spotted. Bystanders (snatch only): witnesses.
			if (g_now >= a_k.seenCheckAt && a_k.missionPhase != 2) {
				a_k.seenCheckAt = g_now + kSeenCheck;
				auto ask = nearKitten;
				std::sort(ask.begin(), ask.end(), [&](RE::Actor* a, RE::Actor* b) { return Dist(a, a_kitten) < Dist(b, a_kitten); });
				if (ask.size() > static_cast<std::size_t>(kSeenAsk)) {
					ask.resize(kSeenAsk);
				}
				if (a_k.mission >= 3) {
					if (auto* t = Resolve(a_k.missionRef); t && std::find(ask.begin(), ask.end(), t) == ask.end()) {
						ask.push_back(t);
					}
				}
				for (auto* f : ask) {
					Call("CheckSeen", a_kitten, f, static_cast<std::int32_t>(0));
				}
				if (a_k.mission == 2) {
					int asked = 0;
					ForEachNearbyActor(120.0f, [&](RE::Actor* a) {
						if (asked >= kSeenAsk || !a || a == a_player || a->IsDead() || IsKitten(a) || Dist(a, a_kitten) > kWitnessRange ||
							std::find(nearKitten.begin(), nearKitten.end(), a) != nearKitten.end()) {
							return;
						}
						++asked;
						Call("CheckSeen", a_kitten, a, static_cast<std::int32_t>(1));
					});
				}
			}
			if (HealthFraction(a_kitten) < kRetreatHealth && a_k.missionSeen) {
				Hud("Kitten: spotted and hurt, breaking off.");
				EndMission(a_k);
				return false;   // the ladder retreats
			}
			SetMode(a_k, a_k.mission == 1 ? Mode::kScout : a_k.mission == 2 ? Mode::kSnatch : a_k.mission == 4 ? Mode::kDisarm : a_k.mission >= 5 ? Mode::kPounce : Mode::kHunt, a_k.missionRef);
			const auto pos = a_kitten->GetPosition();

			if (a_k.missionPhase == 2) {   // coming back
				Follow(a_k, a_kitten, a_player, true, g_now >= a_k.followAt);
				if (Dist(a_kitten, a_player) <= kFollowFar) {
					EndMission(a_k);
				}
				return true;
			}

			switch (a_k.mission) {
			case 1: {   // scout
				if (a_k.missionPhase == 0) {
					MissionGo(a_k, a_kitten, a_k.missionPoint, 1.5f);
					// Arrived: at the point, or at the edge of danger the route stopped it at (it watches from there).
					if (pos.GetDistance(a_k.missionPoint) <= 2.0f || (a_k.routeStandoff && Dist2D(pos, a_k.routeWp) <= 2.0f)) {
						a_k.missionPhase = 1;
						a_k.missionStepAt = g_now + kScoutLook;
						a_k.moving = false;
						StopSteer(a_k);
						Call("Calm", a_kitten);
					}
					return true;
				}
				if (g_now < a_k.missionStepAt) {
					return true;   // watching
				}
				// Only what it can see counts (head or tail sensors); the rest is just "sensed" (2026-12-08).
				const auto inRange = HostilesNear(a_player, a_kitten, kScoutRadius);
				std::vector<RE::Actor*> seen;
				int tailOnly = 0;
				for (auto* f : inRange) {
					const auto sight = SightOf(a_kitten, f);
					if (sight != kSightNone) {
						seen.push_back(f);
						tailOnly += sight == kSightTail ? 1 : 0;
					}
				}
				const auto sensed = inRange.size() - seen.size();
				float nearest = 1e9f;
				for (auto* f : seen) {
					nearest = std::min(nearest, Dist(f, a_kitten));
				}
				std::string msg = "Kitten scouted: ";
				if (seen.empty()) {
					msg += "no hostiles in sight";
				} else {
					msg += std::to_string(seen.size()) + (seen.size() == 1 ? " hostile seen" : " hostiles seen") +
					       ", nearest " + std::to_string(static_cast<int>(nearest)) + " m from it";
					if (tailOnly) {
						msg += " (" + std::to_string(tailOnly) + " only by its tail sensors)";
					}
				}
				if (sensed) {
					// Out of sight: heard (its ears, through walls) or merely nearby.
					std::size_t heardN = 0;
					for (auto* f : inRange) {
						if (std::find(seen.begin(), seen.end(), f) == seen.end()) {
							if (auto h = g_heard.find(f->GetFormID()); h != g_heard.end() && g_now - h->second.at < 3.0f) {
								++heardN;
							}
						}
					}
					if (heardN) {
						msg += ", " + std::to_string(heardN) + " heard out of sight";
					}
					if (sensed > heardN) {
						msg += ", " + std::to_string(sensed - heardN) + " more nearby, silent";
					}
				}
				msg += a_k.missionSeen ? " (it was spotted)." : " (unseen).";
				if (!seen.empty()) {
					msg += " Marked for " + std::to_string(static_cast<int>(kMarkSeconds)) + " s.";
				}
				Hud(msg);
				REX::INFO("[RoboKitten] {:08X} scout report: {} hostile(s), {}.", a_k.id, seen.size(), a_k.missionSeen ? "spotted" : "unseen");
				int marked = 0;
				for (auto* f : seen) {   // Recon-style highlight on what it found
					if (++marked > 8) {
						break;
					}
					Call("MarkFoe", f, kMarkSeconds);
				}
				SFCF::Bus::Event e;
				e.topic = kTopicMission;
				e.form = a_k.id;
				e.value = 10 + static_cast<std::int64_t>(seen.size());   // 10 + hostiles counted
				e.x = a_k.missionPoint.x;
				e.y = a_k.missionPoint.y;
				e.z = a_k.missionPoint.z;
				Emit(std::move(e));
				if (!a_k.missionSeen) {
					GiveXP(a_k.id, kXPMission, "mission"); Call("MissionProgress", static_cast<std::int32_t>(kGoalGhost));
				}
				a_k.missionPhase = 2;
				a_k.goalIsPoint = false;
				return true;
			}
			case 2: {   // snatch
				auto* form = a_k.missionRef ? RE::TESForm::LookupByID(a_k.missionRef) : nullptr;
				auto* item = form ? form->As<RE::TESObjectREFR>() : nullptr;
				if (!item || item->IsDisabled() || item->IsDeleted()) {
					Hud("Kitten: the item is gone.");
					a_k.missionPhase = 2;
					a_k.goalIsPoint = false;
					return true;
				}
				const auto at = item->GetPosition();
				MissionGo(a_k, a_kitten, at, 0.6f);
				if (pos.GetDistance(at) <= kSnatchReach) {
					RE::Actor* witness = Resolve(a_k.witness);
					Call("Snatch", a_kitten, item, witness);
					REX::INFO("[RoboKitten] {:08X} snatched {:08X}{}.", a_k.id, a_k.missionRef, witness ? " (witnessed)" : "");
					Publish(kTopicMission, a_k.id, a_k.missionRef, 2);
					if (!a_k.missionSeen) {
						GiveXP(a_k.id, kXPMission, "mission"); Call("MissionProgress", static_cast<std::int32_t>(kGoalSnatch));
					}
					a_k.missionPhase = 2;
					a_k.goalIsPoint = false;
				}
				return true;
			}
			case 6: {   // Familiar Pounce: carry the spell charge in, discharge it on the strike
				auto* t = Resolve(a_k.missionRef);
				if (!t || t->IsDead()) {
					Hud("Kitten: charge target lost; discharging.");
					EndMission(a_k);   // discharges
					return false;
				}
				if (Dist(a_kitten, t) > kHuntReach) {
					MissionGo(a_k, a_kitten, t->GetPosition(), 1.0f);
					return true;
				}
				Attack(a_kitten, t);
				if (a_k.heldCharge) {
					auto fire = std::move(a_k.heldCharge);
					a_k.heldCharge = nullptr;
					ChargeGlow(a_kitten, false);
					const bool ok = fire(a_kitten);
					Hud(ok ? "Kitten: discharged the charge." : "Kitten: the charge fizzled.");
					REX::INFO("[RoboKitten] {:08X} Familiar Pounce discharge at {:08X}: {}.", a_k.id, t->GetFormID(), ok);
				}
				Publish(kTopicMission, a_k.id, t->GetFormID(), 5);   // pounce sound
				const auto target = t->GetFormID();
				EndMission(a_k);
				a_k.phaseUntil = g_now + kStrike;
				SetMode(a_k, Mode::kHarassStrike, target);
				return true;
			}
			case 5: {   // pounce: close to leaping range, then one jump onto the target
                using Phase=WallJump::Phase;
                if(a_k.hopping) return true;
				auto* t = Resolve(a_k.missionRef);
				if (!t || t->IsDead()) {
                    a_k.wallJump=Phase::none;
					Hud("Kitten: pounce target lost.");
					a_k.missionPhase = 2;
					a_k.goalIsPoint = false;
					return true;
				}
				const float d = Dist(a_kitten, t);
                if(a_k.wallJump==Phase::none && ShieldPounce(a_k,a_kitten,a_player,t)) return true;
                if(a_k.wallJump==Phase::missed || a_k.wallJump==Phase::approach) {
                    // An interrupted hop cannot award a mid-air strike.
                    EndMission(a_k);
                    return false;
                }
                const bool landed=a_k.wallJump==Phase::rebound;
                if(landed && (!a_player || d>kHuntReach || !t->IsHostileToActor(a_player) ||
                    t->parentCell!=a_kitten->parentCell)) {
                    EndMission(a_k);
                    return false;
                }
				if (!landed && d > kPounceRange) {
					MissionGo(a_k, a_kitten, t->GetPosition(), kPounceRange - 1.0f);
					return true;
				}
				const auto tp = t->GetPosition();
				const auto kp = a_kitten->GetPosition();
				const float len = std::max(0.01f, std::hypot(tp.x - kp.x, tp.y - kp.y));
				// land just short of the target, on its side facing the kitten
				const RE::NiPoint3 land{ tp.x - (tp.x - kp.x) / len * 0.5f, tp.y - (tp.y - kp.y) / len * 0.5f, tp.z };
				a_k.moving = false;
				if(!landed) HopTo(a_k, a_kitten, land);
				const bool unaware = Targeting::CombatTarget(t) == nullptr && a_k.huntNoticed != t->GetFormID();
				Attack(a_kitten, t);
				Call("Pounce", a_kitten, t, unaware);
				Publish(kTopicMission, a_k.id, t->GetFormID(), 5);   // pounced
				if (unaware) {
					GiveXP(a_k.id, kXPMission, "mission"); Call("MissionProgress", static_cast<std::int32_t>(kGoalSilent));
				}
				const auto target = t->GetFormID();
				EndMission(a_k);
                if(!landed) {
                    a_k.hopping = true;   // EndMission cleared the steering: keep the leap
                    a_k.path.clear();
                    a_k.path.push_back({ land, SurfaceMesh::LinkKind::kJump });
                }
				a_k.phaseUntil = g_now + kStrike;
				SetMode(a_k, Mode::kHarassStrike, target);
				return true;
			}
			case 4: {   // disarm: get in close, rake the weapon hand (Papyrus rolls and drops the weapon)
				auto* t = Resolve(a_k.missionRef);
				if (!t || t->IsDead()) {
					Hud("Kitten: disarm target lost.");
					a_k.missionPhase = 2;
					a_k.goalIsPoint = false;
					return true;
				}
				if (Dist(a_kitten, t) > kHuntReach) {
					MissionGo(a_k, a_kitten, t->GetPosition(), 1.0f);
					return true;
				}
				const bool unaware = Targeting::CombatTarget(t) == nullptr && a_k.huntNoticed != t->GetFormID();
				Attack(a_kitten, t);
				Call("Disarm", a_kitten, t, unaware);
				const auto target = t->GetFormID();
				EndMission(a_k);   // ReportDisarm starts the fetch if the weapon came loose
				a_k.phaseUntil = g_now + kStrike;
				SetMode(a_k, Mode::kHarassStrike, target);
				return true;
			}
			default: {  // hunt
				auto* t = Resolve(a_k.missionRef);
				if (!t || t->IsDead()) {
					Hud("Kitten: hunt target lost.");
					a_k.missionPhase = 2;
					a_k.goalIsPoint = false;
					return true;
				}
				if (Dist(a_kitten, t) > kHuntReach) {
					MissionGo(a_k, a_kitten, t->GetPosition(), 1.0f);
					return true;
				}
				const bool unaware = Targeting::CombatTarget(t) == nullptr && a_k.huntNoticed != t->GetFormID();
				Attack(a_kitten, t);
				Publish(kTopicOpening, a_k.id, t->GetFormID(), 0);
				if (unaware) {
					Hud("Kitten: silent strike.");
					GiveXP(a_k.id, kXPMission, "mission"); Call("MissionProgress", static_cast<std::int32_t>(kGoalSilent));
				}
				const auto target = t->GetFormID();
				EndMission(a_k);
				a_k.phaseUntil = g_now + kStrike;   // then hit-and-run as usual: withdraw after the strike
				SetMode(a_k, Mode::kHarassStrike, target);
				return true;
			}
			}
		}

		// --- the ladder ------------------------------------------------------------------
		// Behaviour graph probe (2026-12-07, user: "yet to see real animations on the rat and cat"): does the actor's
		// graph answer at all, and what are Speed / iState. "no graph" = the graph never loaded.
		std::string GraphProbe(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return "none";
			}
			const auto* g = static_cast<const RE::IAnimationGraphManagerHolder*>(a_actor);
			static const RE::BSFixedString kSpeed{ "Speed" }, kState{ "iState" }, kDriven{ "bAnimationDriven" }, kMoving{ "IsMoving" };
			float speed = 0.0f;
			std::int32_t state = 0;
			bool driven = false, moving = false;
			const bool hasSpeed = g->GetGraphVariableImplFloat(kSpeed, speed);
			const bool hasState = g->GetGraphVariableImplInt(kState, state);
			const bool hasDriven = g->GetGraphVariableImplBool(kDriven, driven);
			const bool hasMoving = g->GetGraphVariableImplBool(kMoving, moving);
			if (!hasSpeed && !hasState && !hasDriven && !hasMoving) {
				return "no graph";
			}
			// Speed lives on the root graph, iState is assigned inside the race's SGNM subgraph: Speed without iState
			// means the root loaded but never swapped the subgraph in (2026-12-07, own RoboKitten_NonStrafing.agx not
			// in the root's Swap Graph list).
			const char* layer = hasSpeed && !hasState ? " [root graph only: subgraph not loaded]" : "";
			return std::format("graph Speed {} iState {} animDriven {} IsMoving {}{}",
				hasSpeed ? std::format("{:.2f}", speed) : "-", hasState ? std::to_string(state) : "-",
				hasDriven ? (driven ? "1" : "0") : "-", hasMoving ? (moving ? "1" : "0") : "-", layer);
		}

		bool TraceBudget(Kitten& k)
		{
			if (g_now - k.traceWindow > 10.0f) {
				k.traceWindow = g_now;
				k.traceLogged = 0;
			}
			if (k.traceLogged >= 12) return false;
			++k.traceLogged;
			return true;
		}

		bool AttachedTo(RE::NiAVObject* obj, RE::NiAVObject* root)
		{
			for (int depth = 0; obj && depth <= 40; ++depth, obj = obj->parent)
				if (obj == root) return true;
			return false;
		}

		// Sample the visible root and centre of mass before the next position write.
		// Keep the maxima rather than sending hundreds of log lines per second.
		void SampleTravelPose(Kitten& k, RE::Actor* actor)
		{
			auto& cache = k.gearCache;
			const bool steering = k.steerSample && k.noNav && !k.hopping;
			const bool native = !k.noNav && !k.steerSample && !k.hopping && !k.docked && !k.mounted &&
				!k.riding && !k.swimming && !k.clinging && !k.perched && k.holdPinned != 1 && !actor->IsDead() &&
				(k.moving || k.observedSpeed > 0.08f);
			auto* root = native || steering ? Root3D(actor) : nullptr;
			const bool valid = root && root == cache.root && AttachedTo(cache.com.get(), root);
			const bool transition = !valid || native != k.drawNative;
			// Fixed time windows approximate one authored run cycle. Keep the boundary
			// sample across windows so a snap exactly on the loop edge is measured.
			if (k.drawSample && (transition || (native && g_now - k.drawStart >= 7.0f / 30.0f))) {
				if (!k.drawNative || ((k.drawTravel > 0.01f || k.peakBodyStep > 0.08f) &&
					(k.nativeWindows++ < 64 || (k.peakBodyStep > 0.08f && TraceBudget(k))))) {
					REX::INFO("[RoboKitten] {:08X} {} pose: {} frames {:.3f} s travel {:.3f} m, peak backward offset changes root {:.3f} m COM {:.3f} m, forward COM {:.3f} m, max horizontal offset step {:.3f} m",
						k.id, k.drawNative ? "native" : "steer", k.drawFrames, g_now - k.drawStart,
						k.drawTravel, k.peakRootBack, k.peakBodyBack, k.peakBodyForward, k.peakBodyStep);
				}
				k.drawFrames = 0;
				k.peakRootBack = k.peakBodyBack = k.peakBodyForward = k.peakBodyStep = k.drawTravel = 0.0f;
				k.drawSample = !transition;
				k.drawStart = g_now;
			}
			if (!valid) return;
			const auto pos = actor->GetPosition();
			const auto r = root->world.translate - pos;
			const auto c = cache.com->world.translate - pos;
			if (k.drawSample) {
				const auto step = pos - k.drawActor;
				const float dist = std::hypot(step.x, step.y);
				k.drawTravel += dist;
				const auto dir = !native ? k.steerDirection : dist > 0.001f ? step :
					RE::NiPoint3{ std::sin(actor->GetAngleZ()), std::cos(actor->GetAngleZ()), 0.0f };
				const float len = std::max(0.001f, std::hypot(dir.x, dir.y));
				const auto back = [&](const RE::NiPoint3& d) { return (d.x * dir.x + d.y * dir.y) / len; };
				const auto dc = k.lastBodyOffset - c;
				const float rb = back(k.lastDrawOffset - r), cb = back(dc);
				k.peakRootBack = std::max(k.peakRootBack, rb);
				k.peakBodyBack = std::max(k.peakBodyBack, cb);
				k.peakBodyForward = std::max(k.peakBodyForward, -cb);
				k.peakBodyStep = std::max(k.peakBodyStep, std::hypot(dc.x, dc.y));
			} else {
				k.drawStart = g_now;
			}
			k.drawNative = native;
			k.drawActor = pos;
			k.lastDrawOffset = r;
			k.lastBodyOffset = c;
			k.drawSample = true;
			++k.drawFrames;
		}

		void CheckSteerHandoff(Kitten& k, RE::Actor* actor)
		{
			if (!k.steerSample) return;
			k.steerSample = false;
			const auto pos = actor->GetPosition();
			const auto delta = pos - k.steerWritten;
			const auto& dir = k.steerDirection;
			const float len = std::hypot(dir.x, dir.y);
			const float back = len > 0.001f ? -(delta.x * dir.x + delta.y * dir.y) / len : 0.0f;
			if ((back > 0.03f || pos.GetDistance(k.steerWritten) > 0.6f) && TraceBudget(k)) {
				REX::INFO("[RoboKitten] trace {:08X}: pre-move after steer back {:.3f} m delta ({:.3f},{:.3f},{:.3f}) dt {:.3f} noNav {} hop {} leg {}",
					k.id, back, delta.x, delta.y, delta.z, g_now - k.setAt, k.noNav, k.hopping, k.leg);
			}
			// An external horizontal move invalidates the interpolation origin. Yield before
			// the next SetPosition can drag the actor back to an obsolete route.
			if (k.noNav && !k.hopping && k.ownsMovementBlock && std::hypot(delta.x, delta.y) > 0.03f) {
				ResumeNativeMove(k, actor);
			}
		}

		// Pull-back trace (2026-12-12). Logs a frame where the kitten moves more than 3 cm against its own smoothed
		// heading, or jumps more than 0.6 m, with what last set its position. At most 12 lines per kitten per 10 s.
		void PullbackTrace(Kitten& a_k, RE::Actor* a_kitten, float a_seconds)
		{
			const auto pos = a_kitten->GetPosition();
			if (!a_k.traceHas || a_seconds <= 0.0f) {
				a_k.tracePos = pos;
				a_k.traceHas = true;
				a_k.traceVel = {};
				return;
			}
			const float dx = pos.x - a_k.tracePos.x, dy = pos.y - a_k.tracePos.y;
			const float step = std::hypot(dx, dy);
			const float vlen = std::hypot(a_k.traceVel.x, a_k.traceVel.y);
			const char* what = nullptr;
			float       back = 0.0f;
			if (step > 0.6f) {
				what = "jump";
			} else if (vlen > 0.4f) {
				back = -(dx * a_k.traceVel.x + dy * a_k.traceVel.y) / vlen;
				if (back > 0.03f) what = "pulled back";
			}
			if (what && TraceBudget(a_k)) {
				REX::INFO("[RoboKitten] trace {:08X}: {} {:.2f} m (back {:.2f}) at ({:.2f}, {:.2f}, {:.2f}) speed {:.2f} m/s; mode {} leg {} noNav {} hop {} docked {}; last set by {} {:.2f} s ago; {}",
					a_k.id, what, step, back, pos.x, pos.y, pos.z, vlen, static_cast<int>(a_k.mode), a_k.legActive, a_k.noNav,
					a_k.hopping, a_k.docked, a_k.setBy, g_now - a_k.setAt, GraphProbe(a_kitten));
			}
			if (step <= 0.6f) {
				const float blend = 1.0f - std::exp(-a_seconds / 0.3f);
				a_k.traceVel.x += (dx / a_seconds - a_k.traceVel.x) * blend;
				a_k.traceVel.y += (dy / a_seconds - a_k.traceVel.y) * blend;
			} else {
				a_k.traceVel = {};
			}
			a_k.tracePos = pos;
		}

		// --- stance on the graph (2026-12-07) -------------------------------------------------------------------
		// RoboKitten_NonStrafing.agx (ArcaneConduit/tools/kitten_graph.py) has two switches on our own graph ints:
		// Values in the custom graph's State02Index switch (kitten_graph.MOTION_TAGS).
		enum Motion : std::int32_t {
			Ground, Paddle, WallClimb, Leap, Walk, Run, Stalk, ShoulderRide, CreatureGrip,
			Dive, ShoulderMount, ShoulderDismount, Mantle, Drop, Nap, ShieldPlant, ShieldKick
		};
        static_assert(Motion::ShieldPlant==15 && Motion::ShieldKick==16);
		using SetGraphIntFn = bool (*)(void* a_holder, const RE::BSFixedString* a_name, std::int32_t a_value, bool a_unk);
		SetGraphIntFn GraphIntSetter()
		{
			static SetGraphIntFn fn = []() -> SetGraphIntFn {
				constexpr std::uintptr_t kRva = 0xF0A370;
				constexpr std::uint8_t   kBytes[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x40 };
				const auto base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
				if (std::memcmp(reinterpret_cast<const void*>(base + kRva), kBytes, sizeof(kBytes)) != 0) {
					REX::WARN("[RoboKitten] graph int setter not found (other game version?): no sneak / swim clips.");
					return nullptr;
				}
				return reinterpret_cast<SetGraphIntFn>(base + kRva);
			}();
			return fn;
		}

		// --- tail aim on the graph (2026-12-10) -------------------------------------------------------------------
		// RoboKitten_Root.agx (ArcaneConduit/tools/kitten_graph.py _tail_aim_nodes) bends the tail itself: the
		// NT_DIRECT_AT layer "KittenTailAim" turns Sensor_TailTip toward a graph vector on the animation job.
		// Its inputs are the kitten's own (kitten_graph.TAIL_AIM_VAR / TAIL_OFF_VAR): declared vanilla variables
		// that no vanilla graph and not the engine use, so nothing but this brain decides when the tail aims,
		// in or out of combat. The brain publishes the world point and holds the off switch at 0 while it has a
		// target, and puts it back to 1 (the graph's default) when it has none.
		using SetGraphVecFn = bool (*)(void* a_holder, const RE::BSFixedString* a_name, const float* a_xyz);
		SetGraphVecFn GraphVecSetter()
		{
			static SetGraphVecFn fn = []() -> SetGraphVecFn {
				constexpr std::uintptr_t kRva = 0xF0A540;   // same setter the Climb plugin uses for its ladder vectors
				constexpr std::uint8_t   kBytes[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x49, 0x8B, 0xF8 };
				const auto base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
				if (std::memcmp(reinterpret_cast<const void*>(base + kRva), kBytes, sizeof(kBytes)) != 0) {
					REX::WARN("[RoboKitten] graph vector setter not found (other game version?): no tail aim.");
					return nullptr;
				}
				return reinterpret_cast<SetGraphVecFn>(base + kRva);
			}();
			return fn;
		}

		// Tail ready (2026-12-11). The clips carry the tail behind the body for balance; the tail aim layer is
		// measured from the scorpion arch over the back. Before any aimed tail action the tail rises into that arch
		// (graph layer KittenTailReady, ArcaneConduit/tools/kitten_graph.py TAIL_READY_VAR, blended over
		// TAIL_READY_BLEND = 0.3 s each way), stays up while the brain aims or fires, and drops kTailReadyHold after
		// the last one. A shot ordered with the tail down waits kTailReadyIn so it never leaves before the tail is up.
		constexpr float kTailReadyIn = 0.35f;
		constexpr float kTailReadyHold = 0.6f;
		void TailReadyTick(Kitten& a_k, RE::Actor* a_kitten)
		{
			const auto set = GraphIntSetter();
			if (!set || !a_kitten) {
				return;
			}
			static const RE::BSFixedString var{ "iSyncMoveDirection" };   // = kitten_graph.TAIL_READY_VAR
			const bool aiming = !a_kitten->IsDead() && (a_k.tailShotTarget != 0 || a_k.tailTrackingID != 0);
			if (aiming) {
				a_k.tailReadyUntil = g_now + kTailReadyHold;
			}
			const bool want = aiming || (a_k.tailReady && g_now < a_k.tailReadyUntil && !a_kitten->IsDead());
			if (want == a_k.tailReady && (!want || g_now - a_k.tailReadySentAt < 2.0f)) {
				return;
			}
			const bool ok = set(static_cast<RE::IAnimationGraphManagerHolder*>(a_kitten), &var, want ? 1 : 0, false);
			a_k.tailReadySentAt = g_now;
			if (want != a_k.tailReady) {
				if (want && a_k.tailShotTarget != 0) {
					a_k.tailShotAt = (std::max)(a_k.tailShotAt, g_now + kTailReadyIn);
				}
				REX::INFO("[RoboKitten] {:08X} tail {} (graph {}).", a_k.id, want ? "rises into the ready arch" : "drops back to its carriage",
					ok ? "took it" : "DID NOT take it");
				a_k.tailReady = want;
			}
		}

		void UpdateTailDirection(Kitten& k, RE::Actor* kitten, RE::Actor* player)
		{
			static const RE::BSFixedString kAimAt{ "LookAtDir" }, kAimOff{ "bNoAdditivePose" }, kAimActive{ "bAimActive" };
			const auto setVec = GraphVecSetter();
			const auto setInt = GraphIntSetter();
			if (!setVec || !setInt) {
				return;
			}
			auto* holder = static_cast<RE::IAnimationGraphManagerHolder*>(kitten);
			auto* target = k.tailShotTarget ? Resolve(k.tailShotTarget) : nullptr;
			if (!target && g_tailAimDebug) target = player;
			if (!target && g_tailAimCombat) target = Targeting::CombatTarget(kitten);
			if (!target || target->IsDead() || kitten->IsDead()) {
				if (k.tailTrackingID && !kitten->IsDead()) {
					setInt(holder, &kAimOff, 1, false);   // layer off: the tail goes back to the clip's pose
				}
				k.tailTrackingID = 0;
				return;
			}
			// Every frame while aiming: two cheap writes; the solve itself is the graph's. Writing the switch
			// each frame also re-arms it after a graph reload put the default (off) back.
			const auto  at = BodyPoint(target, 0.8f);
			const float xyz[3] = { at.x, at.y, at.z };
			const bool taken = setVec(holder, &kAimAt, xyz);
			const bool armed = setInt(holder, &kAimOff, 0, false);
			const bool fresh = k.tailTrackingID != target->GetFormID();
			k.tailTrackingID = target->GetFormID();
			if (!fresh && g_now < k.tailSampleAt) {
				return;
			}
			k.tailSampleAt = g_now + 2.0f;
			static int lines = 0;
			if (lines >= 40) {
				return;
			}
			++lines;
			bool active = false;
			const bool hasActive = holder->GetGraphVariableImplBool(kAimActive, active);
			float off = -1.0f;
			if (const auto* tip = FindNode(Root3D(kitten), "Sensor_TailTip")) {
				const auto  f = tip->world.rotate * RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
				const auto  want = Unit(at - tip->world.translate);
				off = std::acos(std::clamp(f.x * want.x + f.y * want.y + f.z * want.z, -1.0f, 1.0f)) * 57.2958f;
			}
			REX::INFO("[RoboKitten] tail aim: {:08X} -> {:08X}, aim point {}, layer switch {}; bAimActive {}; tip {:.1f} deg off the target",
				kitten->GetFormID(), target->GetFormID(), taken ? "set" : "NOT taken by the graph", armed ? "set" : "NOT taken by the graph",
				hasActive ? (active ? "1" : "0") : "-", off);
		}

		// Trying to sneak: the stealth stance on the graph (iRootSwitch 1) and the dark, no-glow skin.
		[[nodiscard]] bool Sneaks(const Kitten& a_k)
		{
			return (a_k.mode == Mode::kStealth || a_k.hidden || a_k.mode == Mode::kScout || a_k.mode == Mode::kHunt || a_k.mode == Mode::kSnatch) && !a_k.swimming;
		}

		// 2026-12-12 (user: "remove the stomping noises"): the brain's paw taps are off. Kept for a softer sound later.
		constexpr bool kPawTaps = false;

		void FootstepTick(Kitten& a_k, RE::Actor* a_kitten)
		{
			if constexpr (!kPawTaps) {
				return;
			}
			if (!a_kitten || a_kitten->IsDead() || g_now < a_k.stepAt) {
				return;
			}
			const bool onGround = !a_k.riding && !a_k.swimming && !a_k.clinging && !a_k.mounted && !a_k.docked && !a_k.hopping;
			if (!onGround || Sneaks(a_k) || a_k.observedSpeed < kStepMinSpeed || GearOf(a_k.id, kGearSilent) > 0.0f) {   // Silent Pads
				return;
			}
			a_k.stepAt = g_now + (a_k.observedSpeed >= kStepRunSpeed ? kStepRun : kStepWalk);
			Sound(a_k.id, "robokitten_step");
			static int logged = 0;
			if (logged < 3) {
				++logged;
				REX::INFO("[RoboKitten] {:08X} paw taps at {:.2f} m/s.", a_k.id, a_k.observedSpeed);
			}
		}

		void ApplyStance(Kitten& a_k, RE::Actor* a_kitten)
		{
			const auto set = GraphIntSetter();
			if (!set || !a_kitten || a_kitten->IsDead()) {
				return;
			}
			const std::int32_t sneak = Sneaks(a_k) ? 1 : 0;
			const auto pos = a_kitten->GetPosition();
			const float dt = g_now - a_k.gaitSampleAt;
			if (a_k.gaitSampleAt < 0.0f || dt >= 0.10f) {
				const float speed = std::hypot(pos.x - a_k.gaitSample.x, pos.y - a_k.gaitSample.y) / std::max(dt, 0.01f);
				a_k.observedSpeed = a_k.gaitSampleAt >= 0.0f && dt < 0.5f && speed < 12.0f ? speed : 0.0f;
				a_k.gaitSample = pos;
				a_k.gaitSampleAt = g_now;
			}
			Motion move = Motion::Ground;
			if (a_k.riding) move = g_now < a_k.shoulderMountAt + 0.55f ? Motion::ShoulderMount : Motion::ShoulderRide;
			else if ((a_k.clinging || a_k.mounted) && !a_k.hopping) move = Motion::CreatureGrip;
			else if (a_k.swimming) move = g_now < a_k.diveUntil ? Motion::Dive : Motion::Paddle;
			else if (a_k.docked) move = Motion::Nap;
			if (!move && a_k.legActive && a_k.leg < a_k.path.size()) {
				const auto how = a_k.path[a_k.leg].how;
				const float t = a_k.legDur > 0.0f ? a_k.legT / a_k.legDur : 1.0f;
				if (how == SurfaceMesh::LinkKind::kClimb) {
					move = t < kClimbFaceEnd ? Motion::WallClimb : Motion::Mantle;
				} else if (how == SurfaceMesh::LinkKind::kJump || how == SurfaceMesh::LinkKind::kDrop) {
					move = g_now < a_k.shoulderDropUntil ? Motion::ShoulderDismount : how == SurfaceMesh::LinkKind::kDrop ? Motion::Drop : Motion::Leap;
                    if(g_wallJumpClips && a_k.hopping && how==SurfaceMesh::LinkKind::kJump)
                        if(const int index=WallJump::clip(a_k.wallJump,a_k.legT,a_k.legDur))
                            move=static_cast<Motion>(index);
				}
			}
			// Select a ground cycle from measured travel while following or steering.
			// Attack and furniture states retain their own graph decisions.
			// Native package travel stays in the creature locomotion blend.
			const bool groundTravel = a_k.legActive || (a_k.noNav && a_k.moving);
			const bool wasWalking = a_k.stanceMove == Motion::Walk || a_k.stanceMove == Motion::Run || a_k.stanceMove == Motion::Stalk;
			if (!move && groundTravel && !a_k.hopping && !a_k.perched && !a_k.waiting &&
				a_k.observedSpeed > (wasWalking ? 0.08f : 0.16f)) {
				const float runThreshold = a_k.stanceMove == Motion::Run ? 1.9f : 2.3f;
				move = sneak ? Motion::Stalk : a_k.observedSpeed > runThreshold ? Motion::Run : Motion::Walk;
			}
			// Re-sent every 2 s as well: a 3D reload rebuilds the graph and its "assign once" defaults put 0 back.
			if (sneak == a_k.stanceSneak && move == a_k.stanceMove && g_now < a_k.stanceAt) {
				return;
			}
			static const RE::BSFixedString kSneak{ "iRootSwitch" }, kMove{ "State02Index" };  // vanilla ints declared in anim_variables.xtbl that no vanilla graph uses
			auto* holder = static_cast<RE::IAnimationGraphManagerHolder*>(a_kitten);
			const bool okSneak = set(holder, &kSneak, sneak, false);
			const bool okMove = set(holder, &kMove, move, false);
			if (sneak != a_k.stanceSneak || move != a_k.stanceMove) {
				static int logged = 0;
				if (logged < 20) {
					++logged;
					std::int32_t back = -1;
					holder->GetGraphVariableImplInt(kMove, back);
					REX::INFO("[RoboKitten] {:08X} stance: sneak {} move {} (set {} {}, reads back {})", a_k.id, sneak, static_cast<int>(move),
						okSneak, okMove, back);
				}
			}
			a_k.stanceSneak = sneak;
			a_k.stanceMove = move;
			a_k.stanceAt = g_now + (okMove && okSneak ? 2.0f : 0.25f);
		}

		// --- growth and bond (arc_robokitten AddXP / Pet; actor values Arc_AV_KittenXP / Bond) ----------------
		void GiveXP(std::uint32_t a_kitten, float a_amount, const char* a_why)
		{
			if (auto* a = Resolve(a_kitten); a && !a->IsDead()) {
				Call("AddXP", a, a_amount, std::string_view{ a_why });
				static int logged = 0;
				if (logged < 30) {
					++logged;
					REX::INFO("[RoboKitten] {:08X} +{:.0f} XP ({}).", a_kitten, a_amount, a_why);
				}
			}
		}

		float BondOf(Kitten& a_k, RE::Actor* a_kitten)
		{
			if (g_now >= a_k.bondReadAt) {
				a_k.bondReadAt = g_now + kBondRead;
				auto* form = SFCF::EditorIDIndex::Find("Arc_AV_KittenBond");
				auto* av = form ? form->As<RE::ActorValueInfo>() : nullptr;
				a_k.bond = av ? a_kitten->GetActorValue(*av) : 0.0f;
			}
			return a_k.bond;
		}

		// The player's name for the kitten goes on its base NPC (one kitten design, so one name); not in the save, so
		// it is applied again every session from the prefs file.
		void ApplyName(RE::Actor* a_kitten)
		{
			if (g_name.empty() || !a_kitten) {
				return;
			}
			auto* base = a_kitten->GetBaseObject().get();
			auto* npc = base ? base->As<RE::TESNPC>() : nullptr;
			if (npc) {
				npc->fullName = std::string_view{ g_name };
				g_nameApplied = true;
			}
		}

		// A Kitten Dock in the kitten's cell (outpost object Arc_Acti_KittenDock).
		RE::TESObjectREFR* FindDock(RE::Actor* a_near)
		{
			auto* cell = a_near ? a_near->parentCell : nullptr;
			auto* dockBase = SFCF::EditorIDIndex::Find("Arc_Acti_KittenDock");
			if (!cell || !dockBase) {
				return nullptr;
			}
			const auto         p = a_near->GetPosition();
			RE::TESObjectREFR* best = nullptr;
			float              bestD = 1e9f;
			cell->ForEachReferenceInRange(RE::NiPoint3A(p.x, p.y, p.z), 500.0f, [&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
				auto* r = a_ref.get();
				if (r && !r->IsDisabled() && !r->IsDeleted() && r->GetBaseObject().get() == dockBase) {
					const float d = r->GetPosition().GetDistance(p);
					if (d < bestD) {
						bestD = d;
						best = r;
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return best;
		}

		// Drop the assigned spot (an order, the spot vanished, or it was taken); gets up first if settled.
		void ClearSpot(Kitten& a_k, RE::Actor* a_kitten)
		{
			if (a_k.spotRef && a_kitten && (a_k.spotSat || a_k.spotAsked)) {
				Call("LeaveSpot", a_kitten);
			}
			a_k.spotRef = 0;
			a_k.spotKind = 0;
			a_k.spotSat = false;
			a_k.spotAsked = false;
		}

		// A loose weapon near the kitten to play with: a WEAP reference lying in the world, not too far up or down.
		RE::TESObjectREFR* FindToy(RE::Actor* a_kitten)
		{
			auto* cell = a_kitten->parentCell;
			if (!cell) {
				return nullptr;
			}
			const auto         p = a_kitten->GetPosition();
			RE::TESObjectREFR* best = nullptr;
			float              bestD = 1e9f;
			cell->ForEachReferenceInRange(RE::NiPoint3A(p.x, p.y, p.z), kPlayRange, [&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
				auto* r = a_ref.get();
				RE::TESBoundObject* base = nullptr;
				if (r) {
					base = r->GetBaseObject().get();
				}
				if (base && base->GetFormType() == RE::FormType::kWEAP && !r->IsDisabled() && !r->IsDeleted()) {
					const auto  at = r->GetPosition();
					const float d = at.GetDistance(p);
					if (std::abs(at.z - p.z) < 1.2f && d < bestD) {
						bestD = d;
						best = r;
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return best;
		}

		// Playing (no foes, player near): stalk the toy, pounce on it, bat it about kPlayBats times, then lose interest;
		// sometimes it brings the weapon to the player (a snatch run). False = not playing.
		bool PlayTick(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_player)
		{
			if (!a_k.playRef) {
				if (g_now < a_k.playReadyAt || Dist(a_kitten, a_player) > 6.0f) {
					return false;
				}
				a_k.playReadyAt = g_now + 10.0f;   // nothing to play with: look again in a while
				auto* toy = FindToy(a_kitten);
				if (!toy) {
					return false;
				}
				a_k.playRef = toy->GetFormID();
				a_k.playUntil = g_now + kPlayTime;
				a_k.playBats = 0;
				a_k.playNextAt = 0.0f;
				REX::INFO("[RoboKitten] {:08X} plays with {:08X}.", a_k.id, a_k.playRef);
			}
			auto* form = RE::TESForm::LookupByID(a_k.playRef);
			auto* toy = form ? form->As<RE::TESObjectREFR>() : nullptr;
			const bool gone = !toy || toy->IsDisabled() || toy->IsDeleted() || toy->parentCell != a_kitten->parentCell;
			if (gone || g_now >= a_k.playUntil || a_k.playBats >= kPlayBats || Dist(a_kitten, a_player) > 15.0f) {
				const auto ref = a_k.playRef;
				a_k.playRef = 0;
				a_k.playReadyAt = g_now + kPlayCooldown;
				if (!gone && a_k.playBats >= kPlayBats && std::rand() % 100 < kGiftChance) {
					StartMission(a_k, 2, toy->GetPosition(), ref);   // a gift: drags it to the player
					Hud("Kitten brings you a present.");
					return true;
				}
				return false;
			}
			const auto at = toy->GetPosition();
			const auto kp = a_kitten->GetPosition();
			SetMode(a_k, Mode::kPlay, a_k.playRef);
			if (kp.GetDistance(at) > 1.4f) {
				MissionGo(a_k, a_kitten, at, 0.8f);   // stalk up to it
				return true;
			}
			if (g_now < a_k.playNextAt || a_k.hopping) {
				return true;
			}
			a_k.moving = false;
			if (a_k.playBats == 0) {
				HopTo(a_k, a_kitten, { at.x - (at.x - kp.x) * 0.3f, at.y - (at.y - kp.y) * 0.3f, at.z });   // pounce on it
			}
			// Bat it on, roughly the way the kitten faces, give or take 60 degrees.
			const float yaw = a_kitten->GetAngleZ() + (static_cast<float>(std::rand() % 121) - 60.0f) * 0.0174533f;
			Call("Bat", a_kitten, static_cast<RE::TESObjectREFR*>(toy), std::sin(yaw), std::cos(yaw), kBatForce);
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!(player && player->IsSneaking())) {
				Sound(a_k.id, "robokitten_bat");
			}
			++a_k.playBats;
			a_k.playNextAt = g_now + kBatEvery;
			return true;
		}

		// Scavenging: trot out a few metres, sniff, bring a find back into its compartment (Papyrus Scavenge rolls it).
		// False = not scavenging this tick.
		bool ScavengeTick(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_player)
		{
			if (a_k.scavAt < 0.0f) {
				a_k.scavAt = g_now + kScavFirst;
			}
			if (a_k.scavPhase == 0) {
				if (g_now < a_k.scavAt || Dist(a_kitten, a_player) > 6.0f || a_k.hopping) {
					return false;
				}
				const float yaw = static_cast<float>(std::rand() % 360) * 0.0174533f;
				const auto  p = a_player->GetPosition();
				a_k.scavPoint = { p.x + std::sin(yaw) * kScavOut, p.y + std::cos(yaw) * kScavOut, p.z };
				a_k.scavPhase = 1;
				a_k.scavUntil = g_now + kScavTrip;
				a_k.missionIssuedAt = -100.0f;
			}
			if (a_k.scavPhase == 1) {
				const float d = a_kitten->GetPosition().GetDistance(a_k.scavPoint);
				if (d > 1.2f && g_now < a_k.scavUntil) {
					MissionGo(a_k, a_kitten, a_k.scavPoint, 0.8f);
					SetMode(a_k, Mode::kScavenge, 0);
					return true;
				}
				a_k.moving = false;
				StopSteer(a_k);
				a_k.scavPhase = 2;
				a_k.scavUntil = g_now + kScavSniff;
				Sound(a_k.id, "robokitten_chirp");
			}
			if (g_now < a_k.scavUntil) {
				SetMode(a_k, Mode::kScavenge, 0);
				return true;
			}
			Call("Scavenge", a_kitten);
			a_k.scavPhase = 0;
			a_k.scavAt = g_now + kScavMin + static_cast<float>(std::rand() % static_cast<int>(kScavMax - kScavMin));
			a_k.followAt = 0.0f;   // back to the player
			REX::INFO("[RoboKitten] {:08X} scavenged.", a_k.id);
			return false;
		}

		void EndScavenge(Kitten& a_k)
		{
			if (a_k.scavPhase) {
				a_k.scavPhase = 0;
				a_k.scavAt = g_now + 60.0f;
			}
		}

		// Stuck follower, last resort: more than kCatchUpRange away and not moving for kCatchUpStuck s (engine pathing
		// and SurfaceMesh steering both failed): moved behind the player while the player is not looking at it.
		void CatchUp(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_player)
		{
			const auto pos = a_kitten->GetPosition();
			const bool busy = a_k.riding || a_k.clingMount || a_k.mountRef || a_k.mission || a_k.waiting || a_k.perched || a_k.hopping ||
			                  a_k.swimming || a_k.mode == Mode::kDowned || a_kitten->IsDead() ||
			                  // 2026-12-11 bot run: three kittens seated on their dock were moved behind the player. A kitten
			                  // sent home, told to wait or guard, or on a spot is meant to stay away from the player.
			                  a_k.mode == Mode::kDocked || a_k.mode == Mode::kWait || a_k.mode == Mode::kGuard || a_k.mode == Mode::kSpot;
			const bool sameCell = a_kitten->parentCell == a_player->parentCell;
			if (!g_catchUp || busy || (sameCell && Dist(a_kitten, a_player) <= kCatchUpRange) || pos.GetDistance(a_k.stuckPos) > 0.5f) {
				a_k.stuckPos = pos;
				a_k.stuckSince = g_now;
				return;
			}
			if (g_now - a_k.stuckSince < kCatchUpStuck) {
				return;
			}
			if (sameCell) {   // not while the player looks at it (a pop in view)
				const auto  d = pos - a_player->GetPosition();
				const float to = std::atan2(d.x, d.y);
				float       off = std::fmod(std::abs(to - a_player->GetAngleZ()), 6.2831853f);
				if (off > 3.14159265f) {
					off = 6.2831853f - off;
				}
				if (off < 1.75f && Dist(a_kitten, a_player) < 40.0f) {
					return;
				}
			}
			if (sameCell) Booster(a_k, a_kitten, a_player->GetPosition() - pos);
			Call("CatchUp", a_kitten);
			StopSteer(a_k);
			a_k.moving = false;
			a_k.noNav = false;
			a_k.followAt = 0.0f;
			a_k.stuckSince = g_now;
			REX::INFO("[RoboKitten] {:08X} stuck {:.0f} s {} the player: moved behind them.", a_k.id, kCatchUpStuck,
				sameCell ? "far from" : "in another cell than");
		}

		bool SelfRepairDecide(Kitten& a_k, RE::Actor* a_kitten);   // defined with the tail reserve helpers

		// Hold (2026-12-13, user: "the kitten was running its failsafe movement while on hold", "it was moving and
		// rubberbanding during the test"): the Hold order switched only the follow package off, so the default package
		// list walked the kitten about (bot runs: 3-10 m on Hold, the brain itself not moving it). Now Hold restrains it in
		// place (arc_robokitten.HoldPlace -> SetRestrained) while no hostile is near; any other order, a fight or
		// self-repair frees it. -1 = not sent this session: the first decide step sends the real state, so a kitten saved
		// while held is freed after a load (the waiting flag is not saved).
		void HoldPin(Kitten& a_k, RE::Actor* a_kitten, bool a_on)
		{
			if (!a_kitten || a_k.holdPinned == (a_on ? 1 : 0)) {
				return;
			}
			a_k.holdPinned = a_on ? 1 : 0;
			Call("HoldPlace", a_kitten, a_on);
			REX::INFO("[RoboKitten] {:08X} hold: {}.", a_k.id, a_on ? "pinned in place" : "free to move");
		}

		void Decide(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_player)
		{
			if (!a_k.befriended) {
				Call("Befriend", a_kitten);
				if (auto* remote = SFCF::EditorIDIndex::Find("Arc_Alch_KittenRemote")) {
					Call("GiveRemote", remote);   // each kitten comes with its remote
				}
				SurfaceMesh::Watch(a_kitten, 0.0f);
				a_k.befriended = true;
				ApplyName(a_kitten);
				a_k.scavAt = g_now + kScavFirst;
				REX::INFO("[RoboKitten] befriended {:08X}.", a_k.id);
				// A kitten that boots up beside the player (assembled at the dock, deployed from its shell): the reboot
				// sound. Not for kittens found again right after a load or far away.
				if (g_now > 15.0f && a_player && Dist(a_kitten, a_player) <= 8.0f) {
					Sound(a_k.id, "robokitten_reboot");
				}
			}

			if (a_kitten->IsDead() || HealthFraction(a_kitten) <= 0.0f) {
				a_k.wasDown = true;
				SetMode(a_k, Mode::kDowned, 0);
				return;
			}
			if (a_k.wasDown) {   // repaired or rebooted (dock menu / dock panel Repair): back on its feet
				a_k.wasDown = false;
				Sound(a_k.id, "robokitten_reboot");
				REX::INFO("[RoboKitten] {:08X} rebooted.", a_k.id);
			}

			if (a_k.holdPinned != 0 && !a_k.waiting) {
				HoldPin(a_k, a_kitten, false);   // not holding (or first step after a load): free
			}
			// Badly hurt (20 % or less): hide and repair before anything else; not while docked (the dock repairs),
			// riding the player or a creature.
			if (!a_k.dockRef && !a_k.riding && !a_k.mountRef && !a_k.clingMount && SelfRepairDecide(a_k, a_kitten)) {
				return;
			}
			if (RunMission(a_k, a_kitten, a_player)) {
				return;
			}
			// Sent to its dock: walk there, then nap (the curl-up rest idle) until called back.
			if (a_k.dockRef) {
				auto* form = RE::TESForm::LookupByID(a_k.dockRef);
				auto* dock = form ? form->As<RE::TESObjectREFR>() : nullptr;
				if (!dock || dock->IsDisabled() || dock->IsDeleted()) {
					a_k.dockRef = 0;
					a_k.docked = false;
					Call("SetFollow", a_kitten, true);
				} else if (!a_k.docked) {
					const auto dp = dock->GetPosition();
					const auto kp = a_kitten->GetPosition();
					const float flat = Dist2D(kp, dp);
					if (kp.GetDistance(dp) <= kDockReach || (flat <= kDockFront + 0.35f && std::abs(kp.z - dp.z) < 0.5f)) {
						a_k.docked = true;
						a_k.moving = false;
						a_k.noNav = false;
						HopTo(a_k, a_kitten, DockPad(dock));
						REX::INFO("[RoboKitten] {:08X} at the dock: hopping onto the pad.", a_k.id);
					} else if (a_k.followOn == 0) {
						if (!a_k.goalIsPoint || !a_k.moving || a_k.dockApproach.GetDistance(dp) > kDockFront + 0.5f) {
							const float scale = kDockFront / std::max(flat, 0.01f);
							a_k.dockApproach = { dp.x + (kp.x - dp.x) * scale, dp.y + (kp.y - dp.y) * scale, dp.z };
						}
						const auto& front = a_k.dockApproach;
						WantMovePoint(a_k, a_kitten, front, 0.05f);
						if (!a_k.noNav && g_now >= a_k.dockIssuedAt && (a_k.dockIssuedAt < 0.0f || g_now - a_k.progressAt >= kMissionReissue)) {
							a_k.dockIssuedAt = g_now + kMissionReissue;
							Call("WalkToDock", a_kitten, dock, front.x, front.y, front.z);
						}
					}
					SetMode(a_k, Mode::kDocked, a_k.dockRef);
					return;
				} else {
					SetMode(a_k, Mode::kDocked, a_k.dockRef);
					return;
				}
			}
			// Assigned a free spot (wheel CARE > Use a spot): walk there and settle in. A fight near the player gets
			// it up (unless told to stay hidden); it goes back once things are calm. Any other order clears it.
			if (a_k.spotRef) {
				auto* form = RE::TESForm::LookupByID(a_k.spotRef);
				auto* spot = form ? form->As<RE::TESObjectREFR>() : nullptr;
				if (!spot || spot->IsDisabled() || spot->IsDeleted() || spot->parentCell != a_kitten->parentCell) {
					ClearSpot(a_k, a_kitten);
				} else {
					auto threats = Targeting::HostilesInRange(a_player, kGuardRange);
					threats.erase(std::remove_if(threats.begin(), threats.end(), [](RE::Actor* a) { return !a || a->IsDead() || IsKitten(a); }),
						threats.end());
					if (!threats.empty() && !a_k.hidden) {
						if (a_k.spotSat || a_k.spotAsked) {
							Call("LeaveSpot", a_kitten);
							a_k.spotSat = false;
							a_k.spotAsked = false;
						}
						// falls through to the fight rungs below; the spot is kept for afterwards
					} else {
						if (!a_k.spotSat) {
							const float d = a_kitten->GetPosition().GetDistance(spot->GetPosition());
							if (d <= kSpotReach) {
								a_k.moving = false;
								StopSteer(a_k);
								if (!a_k.spotAsked || g_now >= a_k.spotRetryAt) {
									a_k.spotAsked = true;
									a_k.spotRetryAt = g_now + kSpotRetry;
									Call("UseSpot", a_kitten, spot);
								}
							} else {
								WantMovePoint(a_k, a_kitten, spot->GetPosition(), 0.4f);
							}
						}
						SetMode(a_k, Mode::kSpot, a_k.spotRef);
						return;
					}
				}
			}
			// Ordered to ride a creature (wheel: Ride that creature): walk over, hop onto its seat node, ride along.
			// Gets off when the creature dies / leaves / turns on the player, or for a fight near the player (unless
			// told to stay hidden); any other order clears it.
			if (a_k.mountRef) {
				auto* mount = Resolve(a_k.mountRef);
				// Turned on the player or the kitten, or got into a fight: off it goes (checked every decision tick).
				const bool hostile = mount && (mount->IsHostileToActor(a_player) || mount->IsHostileToActor(a_kitten) || mount->IsInCombat());
				if (!mount || mount->IsDead() || mount->IsDisabled() || mount->parentCell != a_kitten->parentCell || hostile) {
					StopMount(a_k, a_kitten, hostile ? "mount turned hostile" : "mount gone");
					if (hostile) {
						Hud("Kitten: its mount turned hostile. Hopping off.");
					}
				} else {
					auto threats = Targeting::HostilesInRange(a_player, kGuardRange);
					threats.erase(std::remove_if(threats.begin(), threats.end(),
						              [&](RE::Actor* a) { return !a || a->IsDead() || IsKitten(a) || a == mount; }),
						threats.end());
					if (!threats.empty() && !a_k.hidden) {
						StopMount(a_k, a_kitten, "fight near the player");
						Hud("Kitten: hopping off to fight.");
						// falls through to the fight rungs below
					} else {
						if (!a_k.mounted && !a_k.hopping) {
							const float d = Dist(a_kitten, mount);
							RE::NiPoint3 seat{};
							if (d > kMountWalk) {
								StopMount(a_k, a_kitten, "too far");
								Hud("Kitten: that creature is too far away.");
							} else if ((d <= kMountHop || (a_k.mountSeat.starts_with("Mount_Kitten") && d <= 14.f)) && CMT::NodeWorld(mount, a_k.mountSeat, seat)) {
								a_k.moving = false;
								StopSteer(a_k);
								HopTo(a_k, a_kitten, RE::NiPoint3{ seat.x, seat.y, seat.z + 0.03f * kBody });
								a_k.mounted = true;
								REX::INFO("[RoboKitten] {:08X} climbs onto {:08X} ({}).", a_k.id, a_k.mountRef, a_k.mountSeat);
							} else {
								WantMovePoint(a_k, a_kitten, mount->GetPosition(), kMountHop * 0.6f);
							}
						} else if (a_k.mounted) {
							a_k.moving = false;
						}
						if (a_k.mountRef) {
							SetMode(a_k, Mode::kMounted, a_k.mountRef);
							return;
						}
					}
				}
			}
			if (a_k.riding) {
				// Stays up while there is no fight, or while told to stay hidden; otherwise jumps down at the foe.
				auto threats = Targeting::HostilesInRange(a_player, kGuardRange * 2.0f);
				threats.erase(std::remove_if(threats.begin(), threats.end(), [](RE::Actor* a) { return !a || a->IsDead() || IsKitten(a); }), threats.end());
				if (threats.empty() || a_k.hidden) {
					a_k.moving = false;
					SetMode(a_k, Mode::kRide, 0);
					return;
				}
				Dismount(a_k, a_kitten, a_player, true, threats.front());
			}

			const bool sneak = a_player->IsSneaking();
			auto foes = Targeting::HostilesInRange(a_player, kFoeRange);
			foes.erase(std::remove_if(foes.begin(), foes.end(), [](RE::Actor* a) { return !a || a->IsDead() || IsKitten(a); }), foes.end());

			// Warning chirp (SIKU's hold-fire growl, kitten version): foes just showed up. A HUD line always; the
			// growl only when the player is not sneaking (and not in silent mode, which Sound checks).
			if (!foes.empty() && !a_k.inFight && g_now >= a_k.alertAt) {
				a_k.alertAt = g_now + kAlertCooldown;
				Hud(foes.size() > 1 ? "Kitten: hostiles nearby." : "Kitten: hostile nearby.");
				if (!sneak) {
					Sound(a_k.id, "robokitten_growl");
				}
			}
			a_k.inFight = !foes.empty();
			// Fight diagnostics (2026-12-07): who is where, health, and each side's combat target, every 2 s, 60 lines.
			if (a_k.inFight) {
				static float nextDiag = 0.0f;
				static int   diagLines = 0;
				if (g_now >= nextDiag && diagLines < 60) {
					nextDiag = g_now + 2.0f;
					++diagLines;
					const auto kp = a_kitten->GetPosition();
					auto* kt = Targeting::CombatTarget(a_kitten);
					REX::INFO("[RoboKitten] fight: kitten {:08X} at ({:.1f}, {:.1f}, {:.1f}) mode {} combat {} target {:08X}; {}",
						a_k.id, kp.x, kp.y, kp.z, static_cast<int>(a_k.mode), a_kitten->IsInCombat(), kt ? kt->GetFormID() : 0u, GraphProbe(a_kitten));
					for (auto* f : foes) {
						const auto fp = f->GetPosition();
						auto* ft = Targeting::CombatTarget(f);
						REX::INFO("[RoboKitten] fight:   foe {:08X} at ({:.1f}, {:.1f}, {:.1f}) {:.1f} m from it, health {:.2f}, combat {} target {:08X}; {}",
							f->GetFormID(), fp.x, fp.y, fp.z, Dist(f, a_kitten), HealthFraction(f), f->IsInCombat(), ft ? ft->GetFormID() : 0u, GraphProbe(f));
					}
				}
			}

			// A chosen taunt (remote: "Distract my target") goes first.
			if (a_k.tauntTarget) {
				if (auto* foe = Resolve(a_k.tauntTarget); foe && !foe->IsDead()) {
					Call("Taunt", foe, a_kitten);
					Attack(a_kitten, foe);
					a_k.tauntReadyAt = g_now + kTauntCooldown;
					Publish(kTopicTaunt, a_k.id, foe->GetFormID(), 0);
					SetMode(a_k, Mode::kDistract, foe->GetFormID());
				}
				a_k.tauntTarget = 0;
				return;
			}

			// Commands first: standing orders beat the follow pull (Broodmother lesson).
			if (a_k.orderTarget && g_now < a_k.orderUntil) {
				auto* t = Resolve(a_k.orderTarget);
				if (t && !t->IsDead()) {
					if (a_k.mode != Mode::kAttackOrder || a_k.target != a_k.orderTarget) {
						Attack(a_kitten, t);
					}
					SetMode(a_k, Mode::kAttackOrder, a_k.orderTarget);
					return;
				}
				a_k.orderTarget = 0;
			}
			HoldPin(a_k, a_kitten, a_k.waiting && foes.empty() && !a_k.selfRepair);
			if (a_k.waiting && foes.empty()) {
				SetMode(a_k, Mode::kWait, 0);
				return;
			}

			// Stay hidden: a stealth companion that only acts on orders (still retreats when hurt).
			if (a_k.hidden && !(HealthFraction(a_kitten) < kRetreatHealth)) {
				if (a_k.mode == Mode::kHarassStrike || a_k.mode == Mode::kGuard || a_k.mode == Mode::kDistract) {
					Call("Calm", a_kitten);
				}
				Follow(a_k, a_kitten, a_player, true);
				SetMode(a_k, Mode::kStealth, 0);
				return;
			}

			if (foes.empty() && a_k.clingMount) {
				StopCling(a_k, a_kitten);
			}
			if (foes.empty()) {
				if (a_k.mode == Mode::kHarassStrike || a_k.mode == Mode::kGuard || a_k.mode == Mode::kDistract) {
					Call("Calm", a_kitten);
				}
				if (!a_k.hopping && Dist(a_kitten, a_player) >= kPackageFollowFar) {
					a_k.perched = false;
					a_k.playRef = 0;
					EndScavenge(a_k);
					Follow(a_k, a_kitten, a_player, sneak);
					SetMode(a_k, sneak ? Mode::kStealth : Mode::kFollow, 0);
					return;
				}
				// Perch: the player stands still, so hop up on a crate / barrel / ledge next to them and watch.
				// A scavenging trip that is due gets it off the perch (a still player would otherwise keep it up there
				// forever: no trip in any 2026-12-07 bot run).
				const bool scavDue = a_k.scavAt >= 0.0f && g_now >= a_k.scavAt && !sneak && !a_k.hidden;
				if (a_k.perched) {
					if (!scavDue && Dist(a_kitten, a_player) <= kFollowFar && a_player->GetPosition().GetDistance(a_k.perchFrom) <= kPerchLeave) {
						SetMode(a_k, Mode::kPerch, 0);
						return;
					}
					a_k.perched = false;   // the player moved on: follow (the steering handles the drop if needed)
				} else if (!scavDue && a_k.scavPhase == 0 && !a_k.hopping && g_now - g_playerStillSince >= kPerchStill && a_k.observedSpeed < 0.08f && Dist(a_kitten, a_player) <= kPackageFollowStop) {
					RE::NiPoint3 top{};
					if (FindPerch(a_k, a_kitten, a_player, top)) {
						Call("Calm", a_kitten);
						a_k.moving = false;
						HopTo(a_k, a_kitten, top);
						a_k.perched = true;
						a_k.perchFrom = a_player->GetPosition();
						SetMode(a_k, Mode::kPerch, 0);
						static int logged = 0;
						if (logged < 12) {
							++logged;
							REX::INFO("[RoboKitten] {:08X} perches {:.2f} m up near the player.", a_k.id, top.z - a_kitten->GetPosition().z);
						}
						return;
					}
				}
				if (a_k.trick && g_now < a_k.trickUntil) {
					if (a_k.trick == 2) {   // sit and stare at the player
						const auto d = a_player->GetPosition() - a_kitten->GetPosition();
						a_kitten->data.angle.z = std::atan2(d.x, d.y);
						a_k.moving = false;
					}
					SetMode(a_k, Mode::kTrick, static_cast<std::uint32_t>(a_k.trick));
					return;
				}
				a_k.trick = 0;
				if (!sneak && !a_k.hidden && !a_k.hopping && ScavengeTick(a_k, a_kitten, a_player)) {
					return;
				}
				if (!sneak && !a_k.hopping && PlayTick(a_k, a_kitten, a_player)) {
					return;
				}
				Follow(a_k, a_kitten, a_player, sneak);
				SetMode(a_k, sneak ? Mode::kStealth : Mode::kFollow, 0);
				return;
			}
			a_k.playRef = 0;   // a fight: drop the toy
			a_k.trick = 0;
			EndScavenge(a_k);

			a_k.perched = false;   // a fight: off the perch
			std::vector<RE::Actor*> onKitten, onPlayer;
			for (auto* f : foes) {
				auto* t = Targeting::CombatTarget(f);
				if (t == a_kitten) {
					onKitten.push_back(f);
				} else if (t == a_player) {
					onPlayer.push_back(f);
				}
			}

			// Climbing a creature: hold on until the time is up, the kitten is hurt or the mount dies.
			if (a_k.clingMount) {
				if (g_now >= a_k.clingUntil || HealthFraction(a_kitten) < kRetreatHealth) {
					StopCling(a_k, a_kitten);
				} else {
					SetMode(a_k, Mode::kCling, a_k.clingMount);
					return;
				}
			}
			if (!a_k.hidden && TryCling(a_k, a_kitten, foes)) {
				SetMode(a_k, Mode::kCling, a_k.clingMount);
				return;
			}

			// Retreat: hurt with something on it.
			const float hp = HealthFraction(a_kitten);
			const float retreatAt = BondOf(a_k, a_kitten) >= 75.0f ? kRetreatHealth - 0.1f : kRetreatHealth;   // devoted: bolder
			if ((hp < retreatAt && !onKitten.empty()) || g_now < a_k.retreatUntil) {
				if (a_k.mode != Mode::kRetreat) {
					Call("Calm", a_kitten);
					Follow(a_k, a_kitten, a_player, false, true);
					a_k.retreatUntil = g_now + kRetreatTime;
				}
				SetMode(a_k, Mode::kRetreat, 0);
				return;
			}

			// Distract: the player is being ganged up on.
			if (onPlayer.size() >= 2 && g_now >= a_k.tauntReadyAt) {
				auto* foe = *std::min_element(onPlayer.begin(), onPlayer.end(),
					[&](RE::Actor* a, RE::Actor* b) { return Dist(a, a_kitten) < Dist(b, a_kitten); });
				Call("Taunt", foe, a_kitten);
				Attack(a_kitten, foe);
				a_k.tauntReadyAt = g_now + kTauntCooldown;
				Publish(kTopicTaunt, a_k.id, foe->GetFormID(), 0);
				SetMode(a_k, Mode::kDistract, foe->GetFormID());
				return;
			}

			// Guard: something is on the player and close to them.
			for (auto* f : onPlayer) {
				if (Dist(f, a_player) <= kGuardRange) {
					if (a_k.mode != Mode::kGuard || a_k.target != f->GetFormID()) {
						Attack(a_kitten, f);
					}
					SetMode(a_k, Mode::kGuard, f->GetFormID());
					return;
				}
			}

			// Harass: hit-and-run, striking on openings.
			if (a_k.mode == Mode::kHarassStrike && g_now < a_k.phaseUntil) {
				return;   // let the strike play out
			}
			if (a_k.mode == Mode::kHarassStrike) {
				Call("Calm", a_kitten);
				if (SeekCover(a_k, a_kitten, Resolve(a_k.target))) {   // ankle-biter: vanish into cover
					a_k.phaseUntil = g_now + kCoverWithdraw;
					SetMode(a_k, Mode::kCover, a_k.target);
					return;
				}
				Follow(a_k, a_kitten, a_player, false, true);
				a_k.phaseUntil = g_now + kWithdraw;
				SetMode(a_k, Mode::kHarassWithdraw, a_k.target);
				return;
			}
			if ((a_k.mode == Mode::kHarassWithdraw || a_k.mode == Mode::kCover) && g_now < a_k.phaseUntil) {
				return;
			}
			RE::Actor* pick = nullptr;
			for (auto* f : foes) {   // nearest to the kitten that is not on the kitten: an opening
				if (std::find(onKitten.begin(), onKitten.end(), f) != onKitten.end()) {
					continue;
				}
				if (!pick || Dist(f, a_kitten) < Dist(pick, a_kitten)) {
					pick = f;
				}
			}
			const bool opening = pick != nullptr;
			if (!pick) {
				pick = *std::min_element(foes.begin(), foes.end(),
					[&](RE::Actor* a, RE::Actor* b) { return Dist(a, a_kitten) < Dist(b, a_kitten); });
			}
			Attack(a_kitten, pick);
			a_k.phaseUntil = g_now + kStrike;
			if (opening) {
				Publish(kTopicOpening, a_k.id, pick->GetFormID(), 0);
			}
			SetMode(a_k, Mode::kHarassStrike, pick->GetFormID());
		}

		void OnCommand(const SFCF::Bus::Event& a_e)
		{
			for (auto& [id, k] : g_kittens) {
				if (a_e.form && a_e.form != id) {
					continue;
				}
				const auto cmd = static_cast<Command>(a_e.value);
				if (k.mission && cmd != Command::kHidden && cmd != Command::kHide && cmd != Command::kEngage) {
					EndMission(k);   // a new order replaces the mission
				}
				// Low bond: now and then it ignores an order (SIKU loyalty; Broodmother's imperfection).
				if ((cmd == Command::kAttack || cmd == Command::kDistract || cmd == Command::kHunt || cmd == Command::kSnatch ||
				        cmd == Command::kScout || cmd == Command::kDisarm || cmd == Command::kPounce)) {
					if (auto* a = Resolve(id); Possess::pilot!=id && a && BondOf(k, a) < 20.0f && std::rand() % 100 < 10) {
						Hud("Kitten flicks its tail and ignores you. (Low bond: pet it.)");
						continue;
					}
				}
				if (k.spotRef && cmd != Command::kHidden && cmd != Command::kHide && cmd != Command::kEngage) {
					ClearSpot(k, Resolve(id));   // a new order (or a new spot) replaces the free spot
				}
				if (k.mountRef && cmd != Command::kHidden && cmd != Command::kHide && cmd != Command::kEngage &&
				    cmd != Command::kMount) {
					StopMount(k, Resolve(id), "new order");   // any other order: off the creature first
				}
				if (k.dockRef && (cmd == Command::kFollow || cmd == Command::kComeBack)) {
					if (k.docked) {   // off the pad: hop down in front of the pod
						auto* form = RE::TESForm::LookupByID(k.dockRef);
						auto* dock = form ? form->As<RE::TESObjectREFR>() : nullptr;
						if (auto* cat = Resolve(id); cat && dock) {
							const auto  dp = dock->GetPosition();
							const float yaw = dock->GetAngleZ();
							HopTo(k, cat, RE::NiPoint3{ dp.x + std::sin(yaw) * kDockFront, dp.y + std::cos(yaw) * kDockFront, dp.z });
						}
					}
					k.dockSeated = false;
					k.dockRef = 0;
					k.docked = false;
					k.waiting = true;   // the follow branch below turns teammate back on
				}
				switch (cmd) {
				case Command::kFollow:
					if (k.waiting) {
						if (auto* a = Resolve(id)) {
							Call("SetFollow", a, true);
						}
					}
					k.waiting = false;
					k.orderTarget = 0;
					k.followAt = 0.0f;
					break;
				case Command::kWait:
					k.waiting = true;
					k.hopping = false;
					k.moving = false;
					k.noNav = false;
					k.perched = false;
					StopSteer(k);
					k.orderTarget = 0;
					if (auto* a = Resolve(id)) {
						Call("Calm", a);
						Call("SetFollow", a, false);   // its own package list follows a teammate: stop being one to hold
					}
					break;
				case Command::kAttack:
					k.orderTarget = a_e.other;
					k.orderUntil = g_now + kAttackOrderTime;
					break;
				case Command::kDistract:
					k.tauntReadyAt = 0.0f;
					k.tauntTarget = a_e.other;
					break;
				case Command::kComeBack:
					if (k.waiting) {
						if (auto* a = Resolve(id)) {
							Call("SetFollow", a, true);
						}
					}
					k.orderTarget = 0;
					k.waiting = false;
					k.retreatUntil = g_now + kRetreatTime;   // reuse the retreat run to the player
					break;
				case Command::kHidden:
					k.hidden = !k.hidden;
					break;
				case Command::kTrick: {
					auto* a = Resolve(id);
					if (!a) {
						break;
					}
					EndScavenge(k);
					k.trick = static_cast<int>(a_e.other);
					switch (k.trick) {
					case 1:
						k.trickUntil = g_now + kTailSpin;
						StopSteer(k);
						k.moving = false;
						Sound(id, "robokitten_trill");
						break;
					case 2:
						k.trickUntil = g_now + kStareTime;
						Sound(id, "robokitten_meow");
						break;
					case 3: {   // bat a toy: play now, cooldown or not
						k.trick = 0;
						k.playReadyAt = 0.0f;
						auto* toy = FindToy(a);
						if (!toy) {
							Hud("Kitten: nothing to bat around here. (Drop a weapon.)");
						}
						break;
					}
					case 4: {   // hop up on something next to the player
						k.trick = 0;
						RE::NiPoint3 top{};
						auto* player = RE::PlayerCharacter::GetSingleton();
						if (player && FindPerch(k, a, player, top)) {
							k.moving = false;
							HopTo(k, a, top);
							k.perched = true;
							k.perchFrom = player->GetPosition();
						} else {
							Hud("Kitten: nothing to hop onto here.");
						}
						break;
					}
					default:
						k.trick = 0;
						break;
					}
					break;
				}
				case Command::kDock: {
					auto* a = Resolve(id);
					auto* dock = a ? FindDock(a) : nullptr;
					if (!dock) {
						Hud("Kitten: no Kitten Dock here.");
						break;
					}
					k.dockRef = dock->GetFormID();
					k.docked = false;
					StopSteer(k);
					k.hopping = k.noNav = k.moving = false;
					k.followPathRequested = false;
					k.dockIssuedAt = -100.0f;
					k.engineGraceUntil = g_now + 10.0f;
					k.waiting = false;
					k.riding = false;
					k.orderTarget = 0;
					Call("Calm", a);
					Call("GoToDock", a, static_cast<RE::TESObjectREFR*>(dock));
					Hud("Kitten: heading home to its dock.");
					break;
				}
				case Command::kHide:
					k.hidden = true;
					break;
				case Command::kEngage:
					k.hidden = false;
					break;
				case Command::kScout:
					StartMission(k, 1, RE::NiPoint3{ a_e.x, a_e.y, a_e.z }, 0);
					break;
				case Command::kSnatch:
					StartMission(k, 2, RE::NiPoint3{ a_e.x, a_e.y, a_e.z }, a_e.other);
					break;
				case Command::kHunt:
					StartMission(k, 3, RE::NiPoint3{ a_e.x, a_e.y, a_e.z }, a_e.other);
					break;
				case Command::kDisarm:
					StartMission(k, 4, RE::NiPoint3{ a_e.x, a_e.y, a_e.z }, a_e.other);
					break;
				case Command::kRide: {
					auto* a = Resolve(id);
					auto* pl = RE::PlayerCharacter::GetSingleton();
					if (!a || !pl) {
						break;
					}
					if (k.riding) {
						Dismount(k, a, pl);
						Hud("Kitten: hopping down.");
					} else if (Dist(a, pl) <= kRideReach && !a->IsDead()) {
						EndMission(k);
						StopSteer(k);
						k.hopping = false;
						k.perched = false;
						k.moving = false;
						Call("Calm", a);
						k.shoulderStart = a->GetPosition();
						k.shoulderMountAt = g_now;
						k.riding = true;
						Hud("Kitten: riding on your shoulder.");
						REX::INFO("[RoboKitten] {:08X} climbs onto the player's shoulder.", k.id);
					} else {
						Hud("Kitten: too far away to climb on.");
					}
					break;
				}
				case Command::kMount: {
					auto* a = Resolve(id);
					auto* pl = RE::PlayerCharacter::GetSingleton();
					if (!a || !pl) {
						break;
					}
					if (k.mountRef) {   // the same button again: hop down
						StopMount(k, a, "ordered off");
						Hud("Kitten: hopping down.");
						break;
					}
					auto* mount = a_e.other ? Resolve(static_cast<std::uint32_t>(a_e.other)) : nullptr;
					std::string seat;
					if (!mount || mount == pl || IsKitten(mount) || mount->IsDead()) {
						Hud("Kitten: aim at a creature to ride.");
						break;
					}
					// Hostility: to the player, to the kitten itself (a wild xeno can ignore the player but not the
					// kitten), or already fighting. Foes stay cling's job (the kitten climbs those on its own).
					if (mount->IsHostileToActor(pl) || mount->IsHostileToActor(a) || mount->IsInCombat()) {
						Hud(mount->IsInCombat() && !mount->IsHostileToActor(pl) && !mount->IsHostileToActor(a)
						        ? "Kitten: that one is in a fight. Not now."
						        : "Kitten: that one is hostile. (It climbs foes on its own in a fight.)");
						break;
					}
					if (Dist(a, mount) > kMountWalk) {
						Hud("Kitten: that creature is too far away.");
						break;
					}
					if (!MountSeatName(mount, seat)) {
						Hud("Kitten: no place to sit on that one.");
						break;
					}
					// Size: the seat must stand clearly higher than the kitten's own back (its Mount_Saddle, same rig
					// convention), so it does not ride something smaller than itself (a Thornquill Rat).
					{
						RE::NiPoint3 ms{}, ks{};
						const float  seatH = CMT::NodeWorld(mount, seat, ms) ? ms.z - mount->GetPosition().z : 0.0f;
						const float  ownH = CMT::NodeWorld(a, "Mount_Saddle", ks) ? ks.z - a->GetPosition().z : kMountOwnBack;
						if (!seat.starts_with("Mount_Kitten") && seatH < ownH * kMountSizeRatio) {
							Hud("Kitten: that one is too small to carry it.");
							REX::INFO("[RoboKitten] {:08X} refuses to ride {:08X}: seat {:.2f} m, own back {:.2f} m.", k.id,
								mount->GetFormID(), seatH, ownH);
							break;
						}
					}
					if (k.riding) {
						Dismount(k, a, pl);
					}
					EndMission(k);
					StopCling(k, a);
					k.dockRef = 0;
					k.docked = false;
					k.waiting = false;
					k.perched = false;
					k.orderTarget = 0;
					k.mountRef = mount->GetFormID();
					k.mountSeat = seat;
					k.mounted = false;
					Call("Calm", a);
					Hud("Kitten: going for a ride.");
					REX::INFO("[RoboKitten] {:08X} ordered to ride {:08X} (seat {}).", k.id, k.mountRef, seat);
					break;
				}
				case Command::kSpot: {
					auto* a = Resolve(id);
					auto* form = a_e.other ? RE::TESForm::LookupByID(static_cast<std::uint32_t>(a_e.other)) : nullptr;
					if (!a || !form || !form->As<RE::TESObjectREFR>()) {
						break;
					}
					if (k.riding) {
						if (auto* pl = RE::PlayerCharacter::GetSingleton()) {
							Dismount(k, a, pl);
						}
					}
					k.dockRef = 0;
					k.docked = false;
					k.waiting = false;
					k.perched = false;
					k.orderTarget = 0;
					k.spotRef = static_cast<std::uint32_t>(a_e.other);
					k.spotKind = static_cast<int>(a_e.x);   // kind rides in x (Command events carry FormIDs and scalars)
					k.spotSat = false;
					k.spotAsked = false;
					Call("Calm", a);
					REX::INFO("[RoboKitten] {:08X} assigned free spot {:08X} (kind {}).", k.id, k.spotRef, k.spotKind);
					break;
				}
				case Command::kTailShot: {
					auto* kitten = Resolve(k.id);
					auto* target = RE::TESForm::LookupByID<RE::Actor>(static_cast<std::uint32_t>(a_e.other));
					const int kind = kitten ? TailKind(kitten) : 0;
					if (!kitten) {
						break;
					}
					if (kind != 2 && kind != 3 && kind != 4) {
						Hud(kind == 1 ? "Kitten: the blade tail only stabs; fit a laser, flamer or siphon tail."
						              : "Kitten: no ranged tail fitted.");
						break;
					}
					if (kind == 4) {   // energy leech: plug the tail into the hostile it is climbing / riding, whatever is aimed at
						const std::uint32_t on = k.clinging ? k.clingMount : (k.mounted ? k.mountRef : 0);
						auto*               host = on ? RE::TESForm::LookupByID<RE::Actor>(on) : nullptr;
						auto*               pc = RE::PlayerCharacter::GetSingleton();
						if (!host || host->IsDead() || !(pc && host->IsHostileToActor(pc))) {
							Hud("Kitten: the siphon tail plugs in by contact; get it climbing a foe first.");
							break;
						}
						{
							k.tailShotTarget = host->GetFormID();
							k.tailShotKind = 4;
							k.tailShotAt = g_now + kAimTime * 0.5f;
							k.laserLeft = 0;
							k.siphonOn = host->GetFormID();
							k.siphonContact = true;
							k.siphonUntil = g_now + kLeechTime;
							k.siphonCheckAt = 0.0f;
							k.siphonPulseAt = 0.0f;
							k.siphonDrained = 0.0f;
							Hud("Kitten: tail plugged in, leeching.");
							break;
						}
					}
					if (!target || target->IsDead()) {
						// Nothing under the player's aim: the nearest hostile the kitten can see (head or tail sensors).
						target = nullptr;
						for (auto* f : Targeting::HostilesInRange(kitten, kShotRange)) {
							if (f && !f->IsDead() && !IsKitten(f) && SightOf(kitten, f) != kSightNone) {
								target = f;
								break;
							}
						}
					}
					if (!target) {
						Hud("Kitten: no target for a tail shot.");
						break;
					}
					if (Dist(kitten, target) > kShotRange) {
						Hud("Kitten: too far for a tail shot.");
						break;
					}
					k.tailShotTarget = target->GetFormID();
					k.tailShotKind = kind;
					k.tailShotAt = g_now + kAimTime;
					k.laserLeft = kind == 2 ? kLaserBurst : kind == 4 ? 1 : 0;
					k.laserNextAt = 0.0f;
					k.siphonOn = 0;
					Hud(kind == 2 ? "Kitten: laser tail, firing." : kind == 3 ? "Kitten: flamer tail, spraying." : "Kitten: siphon tail, latching on.");
					break;
				}
				case Command::kPounce:
					if (g_now < k.pounceReadyAt) {
						Hud("Kitten: pounce not ready yet.");
						break;
					}
					k.pounceReadyAt = g_now + kPounceCooldown;
					StartMission(k, 5, RE::NiPoint3{ a_e.x, a_e.y, a_e.z }, a_e.other);
					break;
				}
			}
		}

		// --- voice: the mouth and face move with every vocal sound (2026-12-11; user: "the other voices still need
		// wired into actions"). The graph has an additive layer KittenVoice over the body (ArcaneConduit/tools/
		// kitten_graph.py VOICE_VAR / VOICE_TAGS: jaw, head, neck, ears, eyelids), picked by a graph integer only this
		// brain writes. Sound() below starts the clip that belongs to a sound, so a muted sound never moves the mouth.
		enum class VoiceClip : std::int32_t { kNone = 0, kTalk, kMeow, kChirp, kTrill, kPurr, kHiss, kGrowl, kYowl, kYelp };
		// Clip lengths in seconds = (frames - 1) / 30 of the staged VoiceTalk .. VoiceYelp clips
		// (robokitten_candidate_assets.py "voice layer": 90, 45, 24, 36, 120, 40, 60, 75, 20 frames).
		constexpr float       kVoiceSeconds[]{ 0.0f, 2.97f, 1.47f, 0.77f, 1.17f, 3.97f, 1.30f, 1.97f, 2.47f, 0.63f };
		constexpr const char* kVoiceNames[]{ "rest", "talk", "meow", "chirp", "trill", "purr", "hiss", "growl", "yowl", "yelp" };

		bool SendVoice(RE::Actor* a_kitten, std::int32_t a_value)
		{
			const auto set = GraphIntSetter();
			if (!set || !a_kitten) {
				return false;
			}
			static const RE::BSFixedString var{ "iSyncTransitions" };   // = kitten_graph.VOICE_VAR
			return set(static_cast<RE::IAnimationGraphManagerHolder*>(a_kitten), &var, a_value, false);
		}

		// a_seconds 0 = one pass of the clip. A state clip loops while it is picked, so a longer time repeats it.
		void Voice(Kitten& a_k, RE::Actor* a_kitten, VoiceClip a_clip, float a_seconds = 0.0f)
		{
			const auto index = static_cast<std::int32_t>(a_clip);
			if (!a_kitten || a_kitten->IsDead() || index <= 0 || index >= static_cast<std::int32_t>(std::size(kVoiceSeconds))) {
				return;
			}
			const float seconds = a_seconds > 0.0f ? a_seconds : kVoiceSeconds[index];
			const bool  ok = SendVoice(a_kitten, index);
			a_k.voice = index;
			a_k.voiceUntil = g_now + seconds;
			a_k.voiceSentAt = g_now;
			REX::INFO("[RoboKitten] {:08X} voice {} for {:.2f} s (graph {}).", a_k.id, kVoiceNames[index], seconds, ok ? "took it" : "DID NOT take it");
		}

		// Every frame per kitten: mouth back to rest when the clip is over; the value re-sent every 2 s while it
		// plays (a 3D reload rebuilds the graph and puts 0 back), and 0 re-sent once after the end for the same reason.
		void VoiceTick(Kitten& a_k, RE::Actor* a_kitten)
		{
			if (a_k.voice == 0) {
				return;
			}
			if (g_now >= a_k.voiceUntil || a_kitten->IsDead()) {
				a_k.voice = 0;
				SendVoice(a_kitten, 0);
			} else if (g_now - a_k.voiceSentAt >= 2.0f) {
				a_k.voiceSentAt = g_now;
				SendVoice(a_kitten, a_k.voice);
			}
		}

		// The face clip that belongs to a sound, and for how long (0 = one pass). Non-vocal sounds (servo, swipe,
		// tail stab, splash, bat, disarm, paddle, shake, pounce, power-down, reboot, step) move nothing.
		[[nodiscard]] VoiceClip VoiceFor(std::string_view a_event, float& a_seconds)
		{
			a_seconds = 0.0f;
			if (a_event == "robokitten_meow") return VoiceClip::kMeow;
			if (a_event == "robokitten_chirp") return VoiceClip::kChirp;
			if (a_event == "robokitten_trill") return VoiceClip::kTrill;
			if (a_event == "robokitten_hiss") return VoiceClip::kHiss;
			if (a_event == "robokitten_growl") return VoiceClip::kGrowl;
			if (a_event == "robokitten_hurt") return VoiceClip::kYelp;
			if (a_event == "robokitten_taunt") return VoiceClip::kYowl;   // a drawn-out challenge call; talk is for spoken lines
			if (a_event == "robokitten_purr") {
				a_seconds = 2.0f * kVoiceSeconds[static_cast<int>(VoiceClip::kPurr)];   // the purr sound is 6 s: two passes
				return VoiceClip::kPurr;
			}
			return VoiceClip::kNone;
		}

		// Never give the player away (user 2026-12-08): silent in silent mode, while the player sneaks, and while a
		// stealth mission runs. One rule for the sound and for the mouth.
		[[nodiscard]] bool Muted(std::uint32_t a_kitten)
		{
			if (g_silent) {
				return true;
			}
			if (auto* pc = RE::PlayerCharacter::GetSingleton(); pc && pc->IsSneaking()) {
				return true;
			}
			const auto it = g_kittens.find(a_kitten);
			return it != g_kittens.end() && it->second.mission != 0;
		}

		// --- sounds: a listener, not part of the brain ----------------------------------
		void Sound(std::uint32_t a_kitten, const char* a_event)
		{
			if (Muted(a_kitten)) {
				return;
			}
			if (auto* a = Resolve(a_kitten)) {
				Audio::Play(a_event, a->GetPosition(), false);
				float      seconds = 0.0f;
				const auto clip = VoiceFor(a_event, seconds);
				if (const auto it = g_kittens.find(a_kitten); clip != VoiceClip::kNone && it != g_kittens.end()) {
					Voice(it->second, a, clip, seconds);
				}
			}
		}

		// A spoken HUD line (Bark): the befriended kitten nearest the player mouths it.
		void BarkVoice()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			Kitten*    who = nullptr;
			RE::Actor* body = nullptr;
			float      best = 40.0f;
			for (auto& [id, k] : g_kittens) {
				auto* a = Resolve(id);
				if (a && !a->IsDead() && k.befriended && k.mode != Mode::kDowned && Dist(a, player) < best) {
					best = Dist(a, player);
					who = &k;
					body = a;
				}
			}
			if (who && !Muted(who->id)) {
				Voice(*who, body, VoiceClip::kTalk);
			}
		}

		void OnState(const SFCF::Bus::Event& a_e)
		{
			// Optimised for stealth: while the player sneaks the kitten makes no idle / follow / order noises.
			auto* player = RE::PlayerCharacter::GetSingleton();
			const bool sneaking = player && player->IsSneaking();
			const auto mode = static_cast<Mode>(a_e.value);
			if (sneaking && (mode == Mode::kFollow || mode == Mode::kStealth || mode == Mode::kWait ||
			                 mode == Mode::kHarassWithdraw || mode == Mode::kPerch)) {
				return;
			}
			switch (static_cast<Mode>(a_e.value)) {
			case Mode::kHarassStrike:
			case Mode::kGuard:
			case Mode::kAttackOrder:
				Sound(a_e.form, "robokitten_hiss");
				break;
			case Mode::kHarassWithdraw:
			case Mode::kCover:
				Sound(a_e.form, "robokitten_servo");
				break;
			case Mode::kRetreat: {
				Sound(a_e.form, "robokitten_hurt");
				static constexpr const char* kRetreatLines[]{ "Chassis integrity low. Tactical retreat.",
					"Falling back. This is a strategy.", "Plating compromised. Hiding behind you." };
				Bark(kRetreatLines, 80);
				break;
			}
			case Mode::kDowned:
				Sound(a_e.form, "robokitten_powerdown");
				break;
			case Mode::kFollow:
				Sound(a_e.form, "robokitten_chirp");
				break;
			case Mode::kWait:
				Sound(a_e.form, "robokitten_meow");
				break;
			case Mode::kPerch:
				Sound(a_e.form, "robokitten_trill");
				break;
			case Mode::kPounce:
				break;   // silent approach; the leap itself plays robokitten_pounce (Papyrus Pounce)
			default:
				break;
			}
		}
	}

	namespace
	{
		void OnOpening(const SFCF::Bus::Event& e) { Sound(e.form, "robokitten_swipe"); }
		void OnTaunt(const SFCF::Bus::Event& e)
		{
			Sound(e.form, "robokitten_taunt");
			TauntBark(e.other);
		}
		void OnHitSound(const SFCF::Bus::Event& e) { Sound(e.form, "robokitten_hurt"); }
		void OnMission(const SFCF::Bus::Event& e)
		{
			if (e.value == 5) {
				Sound(e.form, "robokitten_pounce");
			} else if (e.value == 4) {
				Sound(e.form, "robokitten_disarm");
			} else if (e.value == 9) {
				// a melee hit it landed: the blade tail (tail kind 1) stabs, anything else is a paw swipe
				auto* a = Resolve(e.form);
				Sound(e.form, a && TailKind(a) == 1 ? "robokitten_tailstab" : "robokitten_swipe");
			}   // scouting and snatching stay silent
		}

		// bUseBus=0: deliver the queued events on the main tick, same handlers as the bus subscriptions.
		void DrainDirect()
		{
			std::vector<SFCF::Bus::Event> events;
			{
				const std::scoped_lock lock{ g_directLock };
				events.swap(g_direct);
			}
			for (const auto& e : events) {
				if (e.topic == kTopicCommand) {
					OnCommand(e);
				} else if (e.topic == kTopicState) {
					OnState(e);
				} else if (e.topic == kTopicOpening) {
					OnOpening(e);
				} else if (e.topic == kTopicTaunt) {
					OnTaunt(e);
				} else if (e.topic == kTopicHit) {
					OnHitSound(e);
				} else if (e.topic == kTopicMission) {
					OnMission(e);
				}
			}
		}
	}

	namespace
	{
		constexpr std::string_view kRemote = "Arc_Alch_KittenRemote";
		constexpr std::string_view kMenu = "Arc_MESG_KittenRemote";
		constexpr float kAimRange = 60.0f;    // metres
		constexpr float kAimPickRadius = 3.0f;
		bool g_papyrusBound{ false };

		// Button order = REMOTE_BUTTONS in ArcaneConduit/tools/build_robokitten_plugin.py.
		enum class Button : int { kFollow = 0, kHold = 1, kAttack = 2, kDistract = 3, kComeBack = 4, kHidden = 5, kCancel = 6,
			// command wheel only (arendeth.robokitten/command): explicit set / clear of "stay hidden"
			kEngage = 7, kHide = 8,
			// stealth missions (wheel STEALTH branch)
			kScout = 9, kSnatch = 10, kHunt = 11, kMissionLog = 12,
			// gadgets
			kDisarm = 13, kPounce = 14, kRide = 15, kRelayInfo = 16,
			// care (SIKU comparison): rename is the wheel's text box (view action "rename" -> native Rename)
			kSilent = 17, kDock = 18, kPet = 19, kStatus = 20,
			kCompartment = 21, kJournal = 22,
			// tricks
			kChaseTail = 23, kStare = 24, kBatToy = 25, kHopUp = 26,
			// free spots (creature furniture nobody uses): assign the aimed / nearest one, or list what is free
			kUseSpot = 27, kFreeSpots = 28,
			// riding a creature: the one you aim at (the same button again: hop down)
			kRideCreature = 29,
			// tail weapons (wheel TAIL branch, 2026-12-09): fire the fitted ranged tail at the aimed target; fit a piece
			kTailShot = 30, kTailBlade = 31, kTailLaser = 32, kTailFlamer = 33, kTailBare = 34, kTailSiphon = 35,
			// stored charge (energy leech): release it / toggle banking every drained point
			kSupercharge = 36, kHoldPower = 37,
			// hearing (2026-12-11; ROBO_KITTEN.md "Sharp hearing": "send it to look" was not built): scout the place
			// where it last heard a hostile it has not seen
			kInvestigate = 38 };

		[[nodiscard]] RE::TESForm* FormByEdid(std::string_view a_edid)
		{
			return SFCF::EditorIDIndex::Find(a_edid);
		}

		// Shape order is shared with _robo_kitten_gear.py. Read the same ledger as
		// arc_kittengear.Owns/Fitted when ApplyGear commits, never equip a second skin.
		using GearArt = std::array<bool, 98>;
		GearArt g_gearVisible{};
		void ReadGearArt()
		{
			g_gearVisible.fill(false);
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) return;
			LoadGearTable();
			std::array<RE::TESForm*, 5> items{};
			for (std::size_t i = 0; i < items.size(); ++i) {
				const auto key = "Arc_DAV_KittenGear_S" + std::to_string(i);
				const auto own = DAV((key + "Own").c_str());
				if (own && SFCF::DynamicAV::Get(player, own) > 0.5f)
					items[i] = FormByEdid(g_gearSlots[i].item.edid);
			}
			player->ForEachInventoryItem([&](const RE::BGSInventoryItem& item) {
				if (item.object) {
					for (std::size_t i = 0; i < items.size(); ++i)
						if (items[i] == item.object)
							for (const auto& stack : item.stacks)
								if (stack.count) g_gearVisible[i * 3] = true;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			for (std::size_t i = 0; i < items.size(); ++i) {
				if (!g_gearVisible[i * 3]) continue;
				const auto& families = g_gearSlots[i].families;
				for (std::size_t f = 0; f < families.size(); ++f) {
					// Resolve both kitten modules and standard workbench fittings.
					const auto key = "Arc_DAV_KittenGear_S" + std::to_string(i) + "F" + std::to_string(f);
					const auto h = DAV(key.c_str());
					const auto choice = h ? static_cast<int>(SFCF::DynamicAV::Get(player, h)) : 0;
					if (choice < 1 || static_cast<std::size_t>(choice) > families[f].options.size()) continue;
					if (families[f].name == "Module") {
						if (choice <= 2) g_gearVisible[i * 3 + choice] = true;
					} else if (i == 0) {
						// Resolve by EditorID so a newly inserted dock option cannot shift the art.
						static constexpr std::string_view mods[] = {
							"mod_CombatKnife_Blade_AlloyedSteel", "mod_CombatKnife_Blade_Corroding",
							"mod_CombatKnife_Blade_HighCarbonSteel", "mod_CombatKnife_Blade_Irradiated",
							"mod_CombatKnife_Blade_StainlessSteel", "mod_CombatKnife_Blade_Venomous",
							"mod_CombatKnife_Handle_Alloy", "mod_CombatKnife_Handle_Ergonomic",
							"mod_CombatKnife_Handle_ExperimentalAlloy", "mod_CombatKnife_Handle_ForceExtruded",
							"mod_CombatKnife_Handle_Lightweight", "mod_CombatKnife_Handle_Weighted",
							"mod_wep_melee_statUpgrade_AttackSpeed", "mod_wep_melee_statUpgrade_Damage_new"
						};
						for (std::size_t j = 0; j < std::size(mods); ++j)
							if (mods[j] == families[f].options[choice - 1].edid) g_gearVisible[35 + j] = true;
					} else if (families[f].name == "Quality") {
						for (int rank = 0; rank < choice && rank < 4; ++rank) g_gearVisible[90 + rank] = true;
					} else {
						const auto& id = families[f].options[choice - 1].edid;
						static constexpr std::pair<std::string_view, int> trim[] = {
							{"DamageResist_EM",55}, {"DamageResist_Energy",88}, {"DamageResist_Heavy",86},
							{"DamageResist",85}, {"Perception",82}, {"ReducedExplosive",84},
							{"Stealth",56}, {"ReducedSprint",53}, {"MeleeDamage",97}, {"CarryWeight",94},
							{"ExtraCapacity",95}, {"HazardProtection",62}, {"Oxygen",54},
							{"EmergencyAid",57}, {"Medic",57}, {"Regenerate",60}
						};
						for (const auto& [suffix,shape] : trim)
							if (id.ends_with(suffix)) g_gearVisible[shape] = true;
					}
				}
			}
		}

		// Cosmetic overrides are read on ApplyGear, never in the scene traversal.
		void ReadGearAppearance()
		{
			std::ifstream input("Data/SFSE/Plugins/MadScience/KittenGear/Appearance.ini");
			std::string line;
			while (std::getline(input, line)) {
				unsigned int index = 0;
				int value = -1;
				if (std::sscanf(line.c_str(), "RKG_%u=%d", &index, &value) == 2 &&
					index < g_gearVisible.size() && (index >= 51 || index == 5 || index == 13 || index == 4) &&
					(value == 0 || value == 1)) g_gearVisible[index] = value != 0;
			}
		}

		void IndexGearArt(RE::NiAVObject* obj, GearCache& cache, int depth = 0)
		{
			if (!obj || depth > 40) return;
			if (const auto* name = obj->name.c_str()) {
				const std::string_view id(name);
				if (id == "COM") cache.com.reset(obj);
				if (id.size() == 6 && id.substr(0, 4) == "RKG_" && id[4] >= '0' && id[4] <= '9' && id[5] >= '0' && id[5] <= '9') {
					const auto i = static_cast<std::size_t>((id[4] - '0') * 10 + id[5] - '0');
					if (i < g_gearVisible.size())
						cache.shapes.push_back({ RE::NiPointer<RE::NiAVObject>{ obj }, i });
				}
			}
			if (auto* node = obj->GetAsNiNode())
				for (auto& child : node->Children()) IndexGearArt(child.get(), cache, depth + 1);
		}

		void ApplyGearArt(RE::Actor* cat, Kitten& state)
		{
			auto& cache = state.gearCache;
			auto* root = Root3D(cat);
			if (!root) {
				cache = {};
				return;
			}
			// Retain the shapes, not a detached skeleton. An equipment swap can keep
			// the same root while replacing a whole branch of skinned geometry.
			if (cache.root != root || (cache.shapes.size() < g_gearVisible.size() && g_now >= cache.retryAt) ||
				(cache.com.get() && !AttachedTo(cache.com.get(), root)) ||
				std::any_of(cache.shapes.begin(), cache.shapes.end(), [root](const auto& shape) {
					return !AttachedTo(shape.object.get(), root);
				})) {
				cache.shapes.clear();
				cache.shapes.reserve(g_gearVisible.size());
				cache.com.reset();
				cache.root = root;
				cache.retryAt = g_now + 1.0f;
				SFCF_TICK(IndexGearArt(root, cache));
				if (++cache.scans <= 6)
					REX::INFO("[RoboKitten] {:08X} gear scan {}: {} shapes, COM {}", state.id, cache.scans, cache.shapes.size(), cache.com.get() != nullptr);
			}
			if (cache.shapes.empty()) return;
			GearArt visible = g_gearVisible;
			const int tail = TailKind(cat);
			if (tail >= 1 && tail <= 4) {
				visible[29 + tail] = true;
				visible[34] = true;
			}
			visible[49] = visible[0] && state.legActive && state.leg < state.path.size() &&
				state.path[state.leg].how == SurfaceMesh::LinkKind::kClimb;
			visible[50] = visible[0] && state.siphonOn && state.siphonContact;
			static constexpr const char* marks[] = { "Plating", "Blades", "Servos", "Optics", "Core" };
			for (std::size_t i = 0; i < 5; ++i) {
				auto* form = FormByEdid(std::string("Arc_AV_KittenMk") + marks[i]);
				auto* av = form ? form->As<RE::ActorValueInfo>() : nullptr;
				const int mark = av ? static_cast<int>(cat->GetActorValue(*av)) : 1;
				for (int t = 2; t <= 4; ++t) visible[15 + i * 3 + t - 2] = mark >= t;
			}
			for (auto& shape : cache.shapes) {
				auto& flags = shape.object->flags;
				const bool hidden = !visible[shape.index];
				if (static_cast<bool>(flags & 1ULL) != hidden) flags ^= 1ULL;
			}
		}

		// Plating look (2026-12-08): the kitten's skin follows its plating mark (Arc_AV_KittenMkPlating 1-4), taken from
		// Arc_FLST_KittenPlatingSkins = [Mk I base skin, Mk II, Mk III, Mk IV] (kitten_mk_assets.py; other plugins swap
		// looks by editing that list). Bot test the same day: ObjectReference.AttachMod of the Mk OMODs (vanilla's
		// creature-skin route) returns true on a live kitten but the mod does not stay, so the skin is set on the base
		// NPC here, every decision tick (a base-form change is not saved: this re-applies it after a load), and the 3D
		// is refreshed through arc_robokitten.RefreshLook (3D reload). All kittens share the base:
		// with two kittens of different marks the last one decided wins.
		// Glow (2026-12-10; user: "glow should be disabled when robo kitten is trying to sneak"): the list carries a
		// no-glow twin of each look in entries 5-8 (kitten_mk_assets.py --stealth-records; same body, material without
		// the emissive block). While the kitten sneaks it wears entry mark + 4, Mk I included; a change of sneak
		// state is followed at most once a second. With a four-entry list (older plugin) nothing changes.
		void ApplyPlatingSkin(RE::Actor* a_kitten, bool a_dark)
		{
			static auto* av = FormByEdid("Arc_AV_KittenMkPlating") ? FormByEdid("Arc_AV_KittenMkPlating")->As<RE::ActorValueInfo>() : nullptr;
			static auto* list = FormByEdid("Arc_FLST_KittenPlatingSkins") ? FormByEdid("Arc_FLST_KittenPlatingSkins")->As<RE::BGSListForm>() : nullptr;
			auto* npc = a_kitten ? a_kitten->GetNPC() : nullptr;
			if (!av || !list || !npc) {
				return;
			}
			const int mark = std::clamp(static_cast<int>(a_kitten->GetActorValue(*av)), 1, 4);
			if (static_cast<std::size_t>(mark - 1) >= list->arrayOfForms.size()) {
				return;
			}
			// Plating is equipped like humanoid armor (arc_robokitten.EquipPlating): the Mk ARMO fills the BODY slot over the
			// race skin, and the biped swaps the body without a 3D reload. The old route set the base NPC's skin and ran
			// Disable/Enable, which left the kitten invisible (bot test 2026-12-08). Undo that base-skin change if a save has it.
			for (std::size_t i = 1; i < list->arrayOfForms.size(); ++i) {
				if (npc->formSkin && npc->formSkin == list->arrayOfForms[i]) {
					npc->formSkin = nullptr;
					break;
				}
			}
			static std::unordered_map<std::uint32_t, int> shown;   // kitten -> list entry already equipped this session
			static std::unordered_map<std::uint32_t, float> changedAt;
			const auto id = a_kitten->GetFormID();
			const bool dark = a_dark && g_stealthGlowOff && list->arrayOfForms.size() >= 8;
			const int  look = mark + (dark ? 4 : 0);   // arc_robokitten.EquipPlating takes the list position; 1 = bare
			const auto it = shown.find(id);
			if (it != shown.end() && it->second == look) {
				return;
			}
			if (it != shown.end() && (it->second > 4) != dark && g_now - changedAt[id] < 1.0f) {
				return;   // sneak state flapping: wait
			}
			if (!Call("EquipPlating", a_kitten, static_cast<std::int32_t>(look))) {
				return;
			}
			shown[id] = look;
			changedAt[id] = g_now;
			REX::INFO("[RoboKitten] {:08X} plating Mk {}{}: equipped as armor.", id, mark, dark ? " (dark, glow off: sneaking)" : "");
		}

		// The creature the player is aiming at: the aim ray's hit point, then the nearest living actor
		// within a few metres of it that is neither the player nor a kitten.
		[[nodiscard]] RE::Actor* AimedActor(RE::Actor* a_player)
		{
			RE::NiPoint3 at{};
			if (!WorldRay::AimPoint(a_player, kAimRange, at)) {
				return Targeting::CombatTarget(a_player);
			}
			RE::Actor* best = nullptr;
			float      bestD = 1e9f;
			for (auto* a : Targeting::ActorsNearPoint(a_player, at, kAimPickRadius, a_player)) {
				if (!a || a->IsDead() || IsKitten(a)) {
					continue;
				}
				const float d = a->GetPosition().GetDistance(at);
				if (d < bestD) {
					bestD = d;
					best = a;
				}
			}
			return best;
		}

		void SendCommandAt(Command a_cmd, std::uint32_t a_other, const RE::NiPoint3& a_at)
		{
			SFCF::Bus::Event e;
			e.topic = kTopicCommand;
			e.other = a_other;
			e.value = static_cast<std::int64_t>(a_cmd);
			e.x = a_at.x;
			e.y = a_at.y;
			e.z = a_at.z;
			Emit(std::move(e));
		}

		// The loose item nearest to a point (weapons, aid, ammo, misc, books, keys, apparel lying in the world).
		[[nodiscard]] RE::TESObjectREFR* ItemNear(RE::Actor* a_player, const RE::NiPoint3& a_at, float a_radius)
		{
			auto* cell = a_player ? a_player->parentCell : nullptr;
			if (!cell) {
				return nullptr;
			}
			RE::TESObjectREFR* best = nullptr;
			float              bestD = a_radius * a_radius;
			cell->ForEachReferenceInRange(RE::NiPoint3A(a_at.x, a_at.y, a_at.z), a_radius,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					auto* ref = a_ref.get();
					if (!ref || ref->IsDisabled() || ref->IsDeleted() || ref->As<RE::Actor>()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const auto base = ref->GetBaseObject();
					if (!base || !base->Is(RE::FormType::kMISC, RE::FormType::kALCH, RE::FormType::kAMMO, RE::FormType::kBOOK,
									 RE::FormType::kKEYM, RE::FormType::kWEAP, RE::FormType::kARMO)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const float d = a_at.GetSquaredDistance(ref->GetPosition());
					if (d < bestD) {
						bestD = d;
						best = ref;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			return best;
		}

		void SendCommand(Command a_cmd, std::uint32_t a_target)
		{
			Publish(kTopicCommand, 0, a_target, static_cast<std::int64_t>(a_cmd));
		}

		[[nodiscard]] RE::Actor* NearestKittenActor(RE::Actor* a_player)
		{
			RE::Actor* best = nullptr;
			float      bestD = 1e9f;
			for (auto& [id, k] : g_kittens) {
				auto* a = Resolve(id);
				if (a && !a->IsDead() && !a->IsDisabled()) {
					const float d = Dist(a, a_player);
					if (d < bestD) {
						bestD = d;
						best = a;
					}
				}
			}
			return best;
		}

		// Prefs (name, silent mode) in Documents/My Games/Starfield/SFSE/MadScience_RoboKitten_Prefs.txt: not in the
		// save (no SFSE serialization), so they follow the player across saves and characters.
		[[nodiscard]] std::filesystem::path PrefsPath()
		{
			PWSTR                 docs = nullptr;
			std::filesystem::path out;
			if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)) && docs) {
				out = std::filesystem::path(docs) / L"My Games" / L"Starfield" / L"SFSE" / L"MadScience_RoboKitten_Prefs.txt";
			}
			if (docs) {
				::CoTaskMemFree(docs);
			}
			return out;
		}

		void SavePrefs()
		{
			const auto path = PrefsPath();
			if (path.empty()) {
				return;
			}
			std::error_code ec;
			std::filesystem::create_directories(path.parent_path(), ec);
			std::ofstream out(path, std::ios::trunc);
			out << "silent=" << (g_silent ? 1 : 0) << '\n' << "name=" << g_name << '\n';
		}

		void LoadPrefs()
		{
			const auto path = PrefsPath();
			std::ifstream in(path);
			std::string line;
			while (std::getline(in, line)) {
				if (line.rfind("silent=", 0) == 0) {
					g_silent = line.size() > 7 && line[7] == '1';
				} else if (line.rfind("name=", 0) == 0) {
					g_name = line.substr(5);
				}
			}
		}

		// Test entry (ModBot scenario kitten_voice): the nearest kitten plays voice 1..9 with its sound, whatever
		// the mute rules say, so each face clip can be checked in game.
		void NativeTestVoice(std::monostate, std::int32_t a_voice)
		{
			static constexpr const char* kSounds[]{ "", "", "robokitten_meow", "robokitten_chirp", "robokitten_trill", "robokitten_purr",
				"robokitten_hiss", "robokitten_growl", "robokitten_taunt", "robokitten_hurt" };
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* a = player ? NearestKittenActor(player) : nullptr;
			if (!a || a_voice < 1 || a_voice > 9) {
				REX::INFO("[RoboKitten] voice test {}: no kitten or no such voice.", a_voice);
				return;
			}
			const auto it = g_kittens.find(a->GetFormID());
			if (it == g_kittens.end()) {
				return;
			}
			if (kSounds[a_voice][0]) {
				Audio::Play(kSounds[a_voice], a->GetPosition(), false);
			}
			Voice(it->second, a, static_cast<VoiceClip>(a_voice));
		}

		// Test entry (ModBot scenario kitten_tail_ready): the nearest kitten raises its tail into the ready arch for
		// a_seconds without a target, then drops it by the normal rule.
		void NativeTestTailReady(std::monostate, float a_seconds)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* a = player ? NearestKittenActor(player) : nullptr;
			const auto it = a ? g_kittens.find(a->GetFormID()) : g_kittens.end();
			const auto set = GraphIntSetter();
			if (it == g_kittens.end() || !set) {
				REX::INFO("[RoboKitten] tail ready test: no kitten.");
				return;
			}
			static const RE::BSFixedString var{ "iSyncMoveDirection" };
			const bool ok = set(static_cast<RE::IAnimationGraphManagerHolder*>(a), &var, 1, false);
			it->second.tailReady = true;
			it->second.tailReadySentAt = g_now;
			it->second.tailReadyUntil = g_now + std::clamp(a_seconds, 0.5f, 30.0f);
			REX::INFO("[RoboKitten] {:08X} tail rises into the ready arch (graph {}).", it->second.id, ok ? "took it" : "DID NOT take it");
		}

		void NativeRename(std::monostate, std::string_view a_name)
		{
			std::string name;
			for (char c : a_name) {   // printable, no control characters; 24 characters at most
				if (static_cast<unsigned char>(c) >= 0x20 && name.size() < 24) {
					name.push_back(c);
				}
			}
			while (!name.empty() && name.back() == ' ') {
				name.pop_back();
			}
			if (name.empty()) {
				Hud("Kitten Remote: type a name first.");
				return;
			}
			g_name = name;
			SavePrefs();
			for (auto& [id, k] : g_kittens) {
				ApplyName(Resolve(id));
			}
			Hud(("Your kitten is now called " + g_name + ".").c_str());
			REX::INFO("[RoboKitten] renamed to '{}'.", g_name);
		}

		void NativeChoose(std::monostate, std::int32_t a_button)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || g_kittens.empty()) {
				Hud("Kitten Remote: no kitten in range.");
				return;
			}
			switch (static_cast<Button>(a_button)) {
			case Button::kFollow:
				SendCommand(Command::kFollow, 0);
				Hud("Kitten: following.");
				break;
			case Button::kHold:
				SendCommand(Command::kWait, 0);
				Hud("Kitten: holding here.");
				break;
			case Button::kAttack:
			case Button::kDistract: {
				auto* target = AimedActor(player);
				if (!target) {
					Hud("Kitten Remote: no target in your sights.");
					break;
				}
				const bool attack = static_cast<Button>(a_button) == Button::kAttack;
				SendCommand(attack ? Command::kAttack : Command::kDistract, target->GetFormID());
				Hud(attack ? "Kitten: engaging your target." : "Kitten: drawing your target off.");
				break;
			}
			case Button::kComeBack:
				SendCommand(Command::kComeBack, 0);
				Hud("Kitten: returning.");
				break;
			case Button::kHidden: {
				bool nowHidden = false;
				for (auto& [id, k] : g_kittens) {
					nowHidden = !k.hidden;
				}
				SendCommand(Command::kHidden, 0);
				Hud(nowHidden ? "Kitten: staying hidden (orders only)." : "Kitten: free to engage.");
				break;
			}
			case Button::kEngage:
				SendCommand(Command::kEngage, 0);
				Hud("Kitten: free to engage.");
				break;
			case Button::kHide:
				SendCommand(Command::kHide, 0);
				Hud("Kitten: staying hidden (orders only).");
				break;
			case Button::kScout: {
				RE::NiPoint3 at{};
				if (!WorldRay::AimPoint(player, kScoutAim, at)) {
					const float yaw = player->GetAngleZ();
					const auto  p = player->GetPosition();
					at = { p.x + std::sin(yaw) * kScoutAhead, p.y + std::cos(yaw) * kScoutAhead, p.z };
				}
				SendCommandAt(Command::kScout, 0, at);
				Hud("Kitten: scouting ahead.");
				break;
			}
			case Button::kInvestigate: {
				// The freshest contact still in its memory; one it only heard beats one it already saw (a seen foe
				// needs no look), then the most recent. It goes as a scout: quiet, routed round known threats,
				// watching from the edge of danger, reporting what it finds there.
				const Heard*  pick = nullptr;
				std::uint32_t who = 0;
				for (const auto& [id, h] : g_heard) {
					if (g_now - h.at > kHearMemory) {
						continue;
					}
					if (!pick || (pick->seen && !h.seen) || (pick->seen == h.seen && h.at > pick->at)) {
						pick = &h;
						who = id;
					}
				}
				if (!pick) {
					Hud("Kitten: nothing heard to look at.");
					REX::INFO("[RoboKitten] investigate: no contact in the last {:.0f} s.", kHearMemory);
					break;
				}
				const auto  pp = player->GetPosition();
				const float d = std::hypot(pick->lastPos.x - pp.x, pick->lastPos.y - pp.y);
				SendCommandAt(Command::kScout, 0, pick->lastPos);
				Hud(std::format("Kitten: going to look at what it {} {:.0f} m away.", pick->seen ? "saw" : "heard",
					std::round(d / 5.0f) * 5.0f));
				REX::INFO("[RoboKitten] investigate: contact {:08X} ({}, {:.1f} s ago) at ({:.1f}, {:.1f}, {:.1f}), {:.1f} m from the player.",
					who, pick->seen ? "seen" : "heard only", g_now - pick->at, pick->lastPos.x, pick->lastPos.y, pick->lastPos.z, d);
				break;
			}
			case Button::kSnatch: {
				RE::NiPoint3 at{};
				auto* item = WorldRay::AimPoint(player, kScoutAim, at) ? ItemNear(player, at, kSnatchPick) : nullptr;
				if (!item) {
					Hud("Kitten Remote: aim at an item lying in the open.");
					break;
				}
				SendCommandAt(Command::kSnatch, item->GetFormID(), item->GetPosition());
				Hud("Kitten: fetching it.");
				break;
			}
			case Button::kHunt: {
				auto* target = AimedActor(player);
				if (!target) {
					Hud("Kitten Remote: no target in your sights.");
					break;
				}
				SendCommandAt(Command::kHunt, target->GetFormID(), target->GetPosition());
				Hud("Kitten: stalking your target.");
				break;
			}
			case Button::kMissionLog:
				Call("ShowMissionLog");
				break;
			case Button::kRide:
				SendCommand(Command::kRide, 0);
				break;
			case Button::kRideCreature: {
				auto* target = AimedActor(player);
				SendCommand(Command::kMount, target ? target->GetFormID() : 0);
				break;
			}
			case Button::kSilent:
				g_silent = !g_silent;
				SavePrefs();
				Hud(g_silent ? "Kitten: silent mode (no sounds)." : "Kitten: sounds back on.");
				break;
			case Button::kDock:
				SendCommand(Command::kDock, 0);
				break;
			case Button::kUseSpot:
			case Button::kFreeSpots: {
				// The keyword test and "in use" check run in Papyrus (arc_robokitten.FindSpot / CountSpots); the pick
				// comes back through ReportSpot.
				auto* kitten = NearestKittenActor(player);
				if (!kitten) {
					Hud("Kitten Remote: no kitten in range.");
					break;
				}
				if (static_cast<Button>(a_button) == Button::kFreeSpots) {
					Call("CountSpots", kitten);
					break;
				}
				RE::NiPoint3 at{};
				const bool aimed = WorldRay::AimPoint(player, kScoutAim, at);
				Call("FindSpot", kitten, at.x, at.y, at.z, aimed);
				Hud(aimed ? "Kitten: checking that spot." : "Kitten: looking for a free spot nearby.");
				break;
			}
			case Button::kPet: {
				auto* k = NearestKittenActor(player);
				if (!k || k->GetPosition().GetDistance(player->GetPosition()) > kPetReach) {
					Hud("Get closer to pet your kitten.");
					break;
				}
				Call("Pet", k);
				Sound(k->GetFormID(), "robokitten_purr");
				break;
			}
			case Button::kStatus: {
				auto* k = NearestKittenActor(player);
				if (k) {
					Call("ShowStatus", k, std::string_view{ g_name.empty() ? std::string("Robo-Kitten") : g_name });
				}
				break;
			}
			case Button::kCompartment:
			case Button::kJournal: {
				auto* k = NearestKittenActor(player);
				if (!k) {
					break;
				}
				if (static_cast<Button>(a_button) == Button::kCompartment) {
					if (k->GetPosition().GetDistance(player->GetPosition()) > kPetReach) {
						Hud("Get closer to open its compartment.");
						break;
					}
					Call("OpenCompartment", k);
				} else {
					Call("ShowJournal", k, std::string_view{ g_name.empty() ? std::string("Robo-Kitten") : g_name });
				}
				break;
			}
			case Button::kChaseTail:
			case Button::kStare:
			case Button::kBatToy:
			case Button::kHopUp:
				SendCommand(Command::kTrick, static_cast<std::uint32_t>(a_button - static_cast<int>(Button::kChaseTail) + 1));
				break;
			case Button::kRelayInfo:
				Hud("Spell relay: slot the Familiar Relay rune on a spell branch; that branch leaves from your kitten at its target.");
				break;
			case Button::kSupercharge:
			case Button::kHoldPower: {
				for (auto& [id, k] : g_kittens) {
					auto* a = Resolve(id);
					if (!a || a->IsDead() || !k.befriended) {
						continue;
					}
					if (a_button == static_cast<int>(Button::kHoldPower)) {
						k.holdPower = !k.holdPower;
						Hud(k.holdPower ? "Kitten: holding power (drained power is stored)."
						                                : "Kitten: drained power refills its reserve first.");
					} else if (k.superActive) {
						k.superActive = false;
						Hud(std::format("Kitten: supercharge held back ({:.0f} stored).", Supercharge(a)).c_str());
					} else if (Supercharge(a) < kSuperMinStart) {
						Hud("Kitten: no stored charge to release.");
					} else {
						k.superActive = true;
						k.superDecayAt = g_now;
						Hud(std::format("Kitten: supercharged ({:.0f} stored).", Supercharge(a)).c_str());
					}
				}
				break;
			}
			case Button::kTailShot: {
				// No target needed when the kitten is on a robot with the siphon tail (energy leech); the brain says
				// "no target" otherwise.
				auto* target = AimedActor(player);
				SendCommandAt(Command::kTailShot, target ? target->GetFormID() : 0,
					target ? target->GetPosition() : player->GetPosition());
				break;
			}
			case Button::kTailBlade:
			case Button::kTailLaser:
			case Button::kTailFlamer:
			case Button::kTailSiphon:
			case Button::kTailBare: {
				const int kind = a_button == static_cast<int>(Button::kTailBlade)    ? 1 :
				                 a_button == static_cast<int>(Button::kTailLaser)    ? 2 :
				                 a_button == static_cast<int>(Button::kTailFlamer)   ? 3 :
				                 a_button == static_cast<int>(Button::kTailSiphon)   ? 4 : 0;
				RE::Actor* kitten = nullptr;
				float      best = 8.0f;   // fit the nearest kitten within reach
				for (auto& [id, k] : g_kittens) {
					auto* a = Resolve(id);
					if (a && !a->IsDead() && k.befriended && Dist(a, player) < best) {
						best = Dist(a, player);
						kitten = a;
					}
				}
				if (!kitten) {
					Hud("Kitten: come closer to fit a tail piece.");
					break;
				}
				Call("FitTail", player, kitten, static_cast<std::int32_t>(kind));
				break;
			}
			case Button::kPounce: {
				auto* target = AimedActor(player);
				if (!target) {
					Hud("Kitten Remote: no target in your sights.");
					break;
				}
				SendCommandAt(Command::kPounce, target->GetFormID(), target->GetPosition());
				Hud("Kitten: pouncing.");
				break;
			}
			case Button::kDisarm: {
				auto* target = AimedActor(player);
				if (!target) {
					Hud("Kitten Remote: no target in your sights.");
					break;
				}
				SendCommandAt(Command::kDisarm, target->GetFormID(), target->GetPosition());
				Hud("Kitten: going for the weapon.");
				break;
			}
			default:
				break;   // Cancel / closed
			}
		}

		void ShowRemoteMenu()
		{
			auto* menu = FormByEdid(kMenu);
			auto* remote = FormByEdid(kRemote);
			if (!menu) {
				REX::WARN("[RoboKitten] {} not found: is ArcaneConduit_RoboKitten.esm loaded?", kMenu);
				return;
			}
			// The command wheel when OSF UI is there; arc_robokitten_ui falls back to the message box itself,
			// and if that script cannot run at all (OSF UI scripts missing) the message box opens from here.
			if (!CallIn(kUiScript, "OpenFromRemote", menu, remote)) {
				Call("ShowRemote", menu, remote);
			}
		}

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent& a_event, RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				auto* target = a_event.target.get();
				if (!target) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const auto id = target->GetFormID();
				auto*      cause = a_event.cause.get();
				const std::scoped_lock lock{ g_hitLock };
				if (g_hits.size() < 64) {
					g_hits.push_back({ id, cause ? cause->GetFormID() : 0u });
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		HitSink g_hitSink;

		class DeathSink final : public RE::BSTEventSink<RE::TESDeathEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent& a_event, RE::BSTEventSource<RE::TESDeathEvent>*) override
			{
				auto* dying = a_event.actorDying.get();
				if (!dying || !a_event.dead) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto* killer = a_event.actorKiller.get();
				const std::scoped_lock lock{ g_hitLock };
				if (g_deaths.size() < 64) {
					g_deaths.push_back({ dying->GetFormID(), killer ? killer->GetFormID() : 0u });
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		DeathSink g_deathSink;

		// Kitten core (2026-12-12, user: "when the robo kitten dies it should drop its module that is used to rebuild
		// it"): the player using a powered-down kitten opens arc_robokitten.WreckMenu (Repair here / Salvage the core).
		// The event can come from any thread: the id is queued and handled on the main tick (DrainWreckUse).
		std::uint32_t g_wreckUsed{ 0 };
		class ActivateSink final : public RE::BSTEventSink<RE::TESActivateEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent& a_event, RE::BSTEventSource<RE::TESActivateEvent>*) override
			{
				auto* source = a_event.source.get();
				auto* target = a_event.target.get();
				if (!source || !target || source != RE::PlayerCharacter::GetSingleton()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const std::scoped_lock lock{ g_hitLock };
				g_wreckUsed = target->GetFormID();
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		ActivateSink g_activateSink;

		void DrainWreckUse()
		{
			std::uint32_t id = 0;
			{
				const std::scoped_lock lock{ g_hitLock };
				id = std::exchange(g_wreckUsed, 0u);
			}
			const auto it = id ? g_kittens.find(id) : g_kittens.end();
			if (it == g_kittens.end() || !it->second.befriended) {
				return;
			}
			auto* kitten = Resolve(id);
			if (kitten && (kitten->IsDead() || it->second.mode == Mode::kDowned || HealthFraction(kitten) <= 0.0f)) {
				REX::INFO("[RoboKitten] {:08X} wreck used: wreck menu.", id);
				Call("WreckMenu", kitten);
			}
		}

		// Main tick: experience for kills (the kitten's) and assists (a foe dying near a kitten in a fight), and for
		// worlds the player reaches with a kitten along.
		void DrainDeaths()
		{
			std::vector<Death> deaths;
			{
				const std::scoped_lock lock{ g_hitLock };
				deaths.swap(g_deaths);
			}
			for (const auto& d : deaths) {
				if (g_kittens.contains(d.dying)) {
					continue;
				}
				auto* dying = Resolve(d.dying);
				if (d.killer && g_kittens.contains(d.killer)) {
					GiveXP(d.killer, kXPKill, "kill");
					static constexpr const char* kKill[]{ "Target neutralised. Purring.", "Threat count reduced by one.",
						"Ankles: 1. Them: 0.", "Logged. Moving on.", "Was that yours? It is mine now." };
					Bark(kKill, 60);
					continue;
				}
				if (!dying) {
					continue;
				}
				for (auto& [id, k] : g_kittens) {
					auto* a = Resolve(id);
					if (a && k.inFight && Dist(a, dying) <= kAssistRange) {
						GiveXP(id, kXPAssist, "assist");
					}
				}
			}
		}

		void CheckWorld(RE::Actor* a_player)
		{
			auto* cell = a_player->parentCell;
			auto* world = cell ? cell->GetWorldSpace() : nullptr;
			const auto id = world ? world->GetFormID() : 0u;
			if (!id || id == g_lastWorld) {
				return;
			}
			g_lastWorld = id;
			if (!g_worldsSeen.insert(id).second) {
				return;
			}
			for (auto& [kid, k] : g_kittens) {
				if (auto* a = Resolve(kid); a && !a->IsDead() && Dist(a, a_player) <= 60.0f) {
					GiveXP(kid, kXPWorld, "new world");
				}
			}
		}

		// Main tick: react to hits on kittens.
		void DrainHits()
		{
			std::vector<PendingHit> hits;
			{
				const std::scoped_lock lock{ g_hitLock };
				hits.swap(g_hits);
			}
			for (const auto& h : hits) {
				{   // diagnostics (2026-12-07, attacks that never land): every hit in the area, first 40
					static int logged = 0;
					if (logged < 40) {
						++logged;
						REX::INFO("[RoboKitten] hit event: {:08X} -> {:08X}", h.cause, h.target);
					}
				}
				// Ankle slash: a melee hit the kitten landed. The victim is slowed (stacking, timed on a Papyrus stack so a
				// save in between still restores it); Papyrus adds the sneak-attack bonus and the stagger chance.
				if (h.cause && h.target && g_kittens.contains(h.cause) && !g_kittens.contains(h.target)) {
					auto* kitten = Resolve(h.cause);
					auto* victim = Resolve(h.target);
					auto* player = RE::PlayerCharacter::GetSingleton();
					// Claw equipment: every hit the kitten lands carries its fitted claw mods (weakened): extra or less damage,
					// bleed, elemental damage over time, and the unaware-target bonus that noisy gear cuts
					// (arc_kittengear.ClawHit does the numbers). Nothing fitted: every value is 0 and nothing is called.
					if (kitten && victim && victim != player && !victim->IsDead() && Dist(kitten, victim) <= kMeleeRange) {
						const float claw = GearOf(h.cause, kGearClaw), rate = GearOf(h.cause, kGearClawRate), bleed = GearOf(h.cause, kGearLacerate),
						            toxin = GearOf(h.cause, kGearToxin), sneak = GearOf(h.cause, kGearSneak), noise = GearOf(h.cause, kGearNoise);
						if (claw != 0.0f || rate != 0.0f || bleed != 0.0f || toxin != 0.0f || sneak != 0.0f || noise != 0.0f) {
							CallIn("arc_kittengear", "ClawHit", kitten, victim, claw, rate, bleed, toxin, sneak, noise);
							static int clawLogged = 0;
							if (clawLogged < 6) {
								++clawLogged;
								REX::INFO("[RoboKitten] {:08X} claw gear on {:08X}: damage {:+.1f} %, rate {:+.1f} %, bleed {:.2f}/s, elemental {:.1f} %, unaware {:+.1f} %, noise {:+.2f}.",
									h.cause, h.target, claw * 100.0f, rate * 100.0f, bleed, toxin * 100.0f, sneak * 100.0f, noise);
							}
						}
					}
					if (kitten && victim && victim != player && !victim->IsDead() && Dist(kitten, victim) <= kMeleeRange &&
						g_now - g_lastSlash[h.target] >= kSlashCooldown) {
						g_lastSlash[h.target] = g_now;
						auto& list = g_hobbles[h.target];
						std::erase_if(list, [](const Hobble& x) { return x.until <= g_now; });
						float active = 0.0f;
						for (const auto& x : list) {
							active += x.amount;
						}
						const float add = std::min(kHobbleStep, kHobbleMax - active);
						if (add > 0.5f) {
							list.push_back({ add, g_now + kHobbleTime });
							Call("Hobble", victim, add, kHobbleTime);
						}
						Call("AnkleSlash", kitten, victim);
						Publish(kTopicMission, h.cause, h.target, 9);   // ankle slash (swipe sound)
						static int logged = 0;
						if (logged < 12) {
							++logged;
							REX::INFO("[RoboKitten] {:08X} slashes {:08X}'s ankles (slowed {:.0f}, total {:.0f}).", h.cause, h.target, add, active + std::max(add, 0.0f));
						}
					}
					continue;
				}
				// Infighting: a foe hit the creature a kitten is riding. The creature turns on whoever hit it.
				for (auto& [kid, kk] : g_kittens) {
					if (!kk.clinging || kk.clingMount != h.target || !h.cause || h.cause == kid) {
						continue;
					}
					auto* mount = Resolve(h.target);
					auto* shooter = Resolve(h.cause);
					auto* player = RE::PlayerCharacter::GetSingleton();
					if (!mount || !shooter || shooter == mount || shooter == player || IsKitten(shooter)) {
						continue;
					}
					static std::unordered_map<std::uint32_t, float> lastInfight;
					if (g_now - lastInfight[h.target] < kInfightCooldown) {
						continue;
					}
					lastInfight[h.target] = g_now;
					Call("Taunt", mount, shooter);   // Taunt(foe, target): mount.StartCombat(shooter)
					Publish(kTopicMission, kid, h.cause, 8);   // infight
					REX::INFO("[RoboKitten] infighting: {:08X} turns on {:08X}, who hit it going for the kitten.", h.target, h.cause);
				}
				auto it = g_kittens.find(h.target);
				if (it == g_kittens.end()) {
					continue;
				}
				auto& k = it->second;
				auto* kitten = Resolve(k.id);
				if (!kitten || kitten->IsDead() || k.mode == Mode::kDowned || g_now < k.hitReadyAt) {
					continue;
				}
				k.hitReadyAt = g_now + kHitReactCooldown;
				// Direction the hit came from, relative to the kitten's facing (0 = front, clockwise, 0..1).
				float dir = 0.0f;
				if (auto* attacker = Resolve(h.cause)) {
					const auto  d = attacker->GetPosition() - kitten->GetPosition();
					const float to = std::atan2(d.x, d.y);
					constexpr float kTwoPi = 6.2831853f;
					dir = std::fmod(to - kitten->GetAngleZ() + 2.0f * kTwoPi, kTwoPi) / kTwoPi;
				}
				auto* attackerActor = Resolve(h.cause);
				if (attackerActor && attackerActor->GetPosition().GetDistance(kitten->GetPosition()) <= kMeleeRange) {
					HopAway(k, kitten, attackerActor);   // melee: get out of reach instead of flinching in place
				} else {
					auto* action = RE::TESForm::LookupByID(kActionStaggerStart);
					Call("HitReact", kitten, action, dir, kHitReactMagnitude);
				}
				Publish(kTopicHit, k.id, h.cause, static_cast<std::int64_t>(dir * 360.0f));
				// Ankle-biter: a hit during a strike ends it; withdraw now instead of trading blows.
				if (k.mode == Mode::kHarassStrike) {
					k.phaseUntil = g_now;
				}
				static int logged = 0;
				if (logged < 20) {
					++logged;
					REX::INFO("[RoboKitten] {:08X} hit by {:08X}: reaction dir {:.2f}", k.id, h.cause, dir);
				}
			}
		}

		// --- packed kitten through the Unity -------------------------------------------------
		// The Packed Robo-Kitten (Arc_Alch_PackedKitten) keeps its part marks on the player (actor values), which a
		// new universe wipes along with the inventory. So the DLL keeps a copy outside the save, in
		// Documents/My Games/Starfield/SFSE/MadScience_RoboKitten_Unity.txt: "pending unityTimes p b s o c".
		// When the player's PlayerUnityTimesEntered (Starfield.esm AVIF 0x219529) is above the saved count and a
		// kitten is pending, it is given back (arc_robokitten.RestorePacked). Deploying clears it. A brand-new
		// character starts at 0 Unity entries, so it never picks up another character's kitten.
		constexpr std::uint32_t kAVPlayerUnityTimes = 0x00219529;
		constexpr std::string_view kPackedEdid = "Arc_Alch_PackedKitten";
		constexpr float kUnityCheck = 5.0f;
		// Free Lanes (1.16.236) carries up to a few dozen items through the Unity in the Quantum Entanglement
		// Device, and mods transfer items too (user, 2026-12-07). The file is the one record of the packed kitten
		// and its marks however the item arrives; the DLL's own hand-back is a fallback: it waits this long after
		// a new universe is seen, gives the shell only if the player does not already hold one, and can be
		// switched off ([RoboKitten] bUnityHandBack in ArcaneConduit.ini).
		constexpr float kHandBackDelay = 120.0f;
		float g_unityTimer{ 0.0f };
		float g_newUniverseSeenAt{ -1.0f };
		int   g_newUniverseCount{ -1 };
		bool  g_handBackEnabled{ true };

		struct PackedFile
		{
			bool         pending{ false };
			int          unityTimes{ 0 };
			std::int32_t marks[5]{ 1, 1, 1, 1, 1 };
			std::int32_t xp{ 0 };
			std::int32_t bond{ 0 };
		};

		[[nodiscard]] std::filesystem::path PackedPath()
		{
			PWSTR                 docs = nullptr;
			std::filesystem::path out;
			if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)) && docs) {
				out = std::filesystem::path(docs) / L"My Games" / L"Starfield" / L"SFSE" / L"MadScience_RoboKitten_Unity.txt";
			}
			if (docs) {
				::CoTaskMemFree(docs);
			}
			return out;
		}

		[[nodiscard]] PackedFile ReadPacked()
		{
			PackedFile f;
			const auto path = PackedPath();
			if (path.empty()) {
				return f;
			}
			std::ifstream in(path);
			int pending = 0;
			if (in >> pending >> f.unityTimes >> f.marks[0] >> f.marks[1] >> f.marks[2] >> f.marks[3] >> f.marks[4]) {
				f.pending = pending != 0;
				if (!(in >> f.xp >> f.bond)) {   // files from before growth existed
					f.xp = 0;
					f.bond = 0;
				}
			} else {
				f = PackedFile{};
			}
			return f;
		}

		void WritePacked(const PackedFile& a_f)
		{
			const auto path = PackedPath();
			if (path.empty()) {
				return;
			}
			std::error_code ec;
			std::filesystem::create_directories(path.parent_path(), ec);
			std::ofstream out(path, std::ios::trunc);
			out << (a_f.pending ? 1 : 0) << ' ' << a_f.unityTimes;
			for (auto m : a_f.marks) {
				out << ' ' << m;
			}
			out << ' ' << a_f.xp << ' ' << a_f.bond << '\n';
		}

		[[nodiscard]] int PlayerUnityTimes()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* form = RE::TESForm::LookupByID(kAVPlayerUnityTimes);
			auto* av = form ? form->As<RE::ActorValueInfo>() : nullptr;
			return player && av ? static_cast<int>(player->GetActorValue(*av)) : 0;
		}

		void NativeSavePacked(std::monostate, std::int32_t a_p, std::int32_t a_b, std::int32_t a_s, std::int32_t a_o, std::int32_t a_c)
		{
			PackedFile f;
			f.pending = true;
			f.unityTimes = PlayerUnityTimes();
			f.marks[0] = a_p;
			f.marks[1] = a_b;
			f.marks[2] = a_s;
			f.marks[3] = a_o;
			f.marks[4] = a_c;
			WritePacked(f);
			REX::INFO("[RoboKitten] packed: marks {} {} {} {} {}, Unity entries {} (kept for the next universe).", a_p, a_b, a_s, a_o, a_c, f.unityTimes);
		}

		void NativeClearPacked(std::monostate)
		{
			auto f = ReadPacked();
			if (f.pending) {
				f.pending = false;
				WritePacked(f);
			}
		}

		void NativeSavePackedGrowth(std::monostate, std::int32_t a_xp, std::int32_t a_bond)
		{
			auto f = ReadPacked();
			f.xp = a_xp;
			f.bond = a_bond;
			WritePacked(f);
		}

		std::int32_t NativeGetPackedMark(std::monostate, std::int32_t a_slot)
		{
			const auto f = ReadPacked();
			if (a_slot == 5) {
				return f.pending ? f.xp : 0;
			}
			if (a_slot == 6) {
				return f.pending ? f.bond : 0;
			}
			return f.pending && a_slot >= 0 && a_slot < 5 ? std::max(1, f.marks[a_slot]) : 1;
		}

		bool NativeIsPackedPending(std::monostate)
		{
			return ReadPacked().pending;
		}

		void NativeReportSeen(std::monostate, RE::Actor* a_kitten, RE::Actor* a_by, std::int32_t a_mode)
		{
			if (!a_kitten || !a_by) {
				return;
			}
			auto it = g_kittens.find(a_kitten->GetFormID());
			if (it == g_kittens.end() || !it->second.mission) {
				return;
			}
			auto& k = it->second;
			if (a_mode == 1) {
				if (!k.witness) {
					k.witness = a_by->GetFormID();
					Publish(kTopicMission, k.id, k.witness, 3);   // witnessed
				}
				return;
			}
			if (k.mission >= 3 && a_by->GetFormID() == k.missionRef) {
				k.huntNoticed = k.missionRef;
			}
			if (!k.missionSeen) {
				k.missionSeen = true;
				Publish(kTopicMission, k.id, a_by->GetFormID(), 1);   // spotted
			}
		}

		void NativeReportDisarm(std::monostate, RE::Actor* a_kitten, RE::TESObjectREFR* a_weapon)
		{
			if (!a_kitten || !a_weapon) {
				return;
			}
			auto it = g_kittens.find(a_kitten->GetFormID());
			if (it == g_kittens.end()) {
				return;
			}
			// Plays with the dropped weapon: carries it off to the player (a snatch run on it).
			StartMission(it->second, 2, a_weapon->GetPosition(), a_weapon->GetFormID());
			Publish(kTopicMission, it->second.id, a_weapon->GetFormID(), 4);   // disarmed
		}

		// --- free spots: Papyrus answers ------------------------------------------------------------
		// Is this spot held by a kitten other than the asker (read on the VM thread: a stale read only lets two kittens
		// pick the same spot, which UseSpot's in-use check then refuses).
		bool NativeIsSpotTaken(std::monostate, RE::TESObjectREFR* a_spot, RE::Actor* a_asker)
		{
			if (!a_spot) {
				return false;
			}
			const auto spot = a_spot->GetFormID();
			const auto asker = a_asker ? a_asker->GetFormID() : 0u;
			for (const auto& [id, k] : g_kittens) {
				if (id != asker && k.spotRef == spot) {
					return true;
				}
			}
			return false;
		}

		// FindSpot's pick. The assignment is an order on the bus (addressed to this kitten), applied on the main tick.
		void NativeReportSpot(std::monostate, RE::Actor* a_kitten, RE::TESObjectREFR* a_spot, std::int32_t a_kind)
		{
			if (!a_kitten) {
				return;
			}
			if (!a_spot) {
				Hud("Kitten: no free spot nearby (sleep, ambush, ledge or graze markers within 25 m).");
				return;
			}
			static constexpr const char* kKinds[] = { "spot", "sleeping spot", "ambush spot", "ledge", "grazing spot" };
			const char* kind = (a_kind >= 1 && a_kind <= 4) ? kKinds[a_kind] : kKinds[0];
			SFCF::Bus::Event e;
			e.topic = kTopicCommand;
			e.form = a_kitten->GetFormID();
			e.other = a_spot->GetFormID();
			e.value = static_cast<std::int64_t>(Command::kSpot);
			e.x = static_cast<float>(a_kind);
			Emit(std::move(e));
			Hud((std::string("Kitten: heading for the free ") + kind + ".").c_str());
		}

		// UseSpot's answer: settled in, or the spot was taken / the snap failed (then it is dropped).
		void NativeReportSpotUse(std::monostate, RE::Actor* a_kitten, RE::TESObjectREFR* a_spot, bool a_ok)
		{
			if (!a_kitten || !a_spot) {
				return;
			}
			auto it = g_kittens.find(a_kitten->GetFormID());
			if (it == g_kittens.end() || it->second.spotRef != a_spot->GetFormID()) {
				return;
			}
			it->second.spotAsked = false;
			if (a_ok) {
				it->second.spotSat = true;
				REX::INFO("[RoboKitten] {:08X} settled into free spot {:08X}.", it->second.id, it->second.spotRef);
			} else {
				REX::INFO("[RoboKitten] {:08X} could not use spot {:08X} (in use or no interaction); dropped.", it->second.id,
					it->second.spotRef);
				it->second.spotRef = 0;
				it->second.spotKind = 0;
				it->second.spotSat = false;
				Hud("Kitten: that spot is taken. (Pick another with Use a spot.)");
			}
		}

		RE::Actor* NativeNearestKitten(std::monostate)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			RE::Actor* best = nullptr;
			float      bestD = 1e9f;
			for (auto& [id, k] : g_kittens) {
				auto* a = Resolve(id);
				if (!a || a->IsDead() || a->IsDisabled() || a->IsDeleted()) {
					continue;
				}
				const float d = Dist(a, player);
				if (d < bestD) {
					bestD = d;
					best = a;
				}
			}
			return best;
		}

		void CheckUnity(float a_seconds)
		{
			g_unityTimer += a_seconds;
			if (g_unityTimer < kUnityCheck) {
				return;
			}
			g_unityTimer = 0.0f;
			auto f = ReadPacked();
			if (!f.pending) {
				return;
			}
			const int now = PlayerUnityTimes();
			if (now <= f.unityTimes || !g_handBackEnabled) {
				g_newUniverseSeenAt = -1.0f;
				return;
			}
			if (g_newUniverseCount != now || g_newUniverseSeenAt < 0.0f) {   // first sight of this universe
				g_newUniverseCount = now;
				g_newUniverseSeenAt = g_now;
				REX::INFO("[RoboKitten] new universe (Unity entries {}); packed kitten hand-back in {} s unless it was carried.", now, kHandBackDelay);
				return;
			}
			if (g_now - g_newUniverseSeenAt < kHandBackDelay) {
				return;   // let the Quantum Entanglement Device / transfer mods deliver first
			}
			auto* packed = SFCF::EditorIDIndex::Find(kPackedEdid);
			if (!packed) {
				return;
			}
			g_newUniverseSeenAt = -1.0f;
			REX::INFO("[RoboKitten] hand-back due: Unity entries {} > {}.", now, f.unityTimes);
			if (Call("RestorePacked", packed, f.marks[0], f.marks[1], f.marks[2], f.marks[3], f.marks[4])) {
				f.unityTimes = now;   // still pending until deployed: a later Unity brings it along again
				WritePacked(f);
				REX::INFO("[RoboKitten] new universe (Unity entries {}): packed kitten given back.", now);
			}
		}

		class RemoteSink final : public RE::BSTEventSink<RE::TESEquipEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent& a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
			{
				auto* actor = a_event.actor.get();
				if (!a_event.equipped || !actor || !actor->IsPlayerRef()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const auto edid = SFCF::EditorIDIndex::EditorIDOf(a_event.baseObject);
				if (edid == kPackedEdid) {   // deploy the packed kitten
					const auto id = a_event.baseObject;
					auto deploy = [id]() {
						if (auto* packed = RE::TESForm::LookupByID(id)) {
							Call("Deploy", packed);
						}
					};
					if (SFCF::MainThread::Available()) {
						SFCF::MainThread::Post(deploy);
					} else {
						deploy();
					}
					return RE::BSEventNotifyControl::kContinue;
				}
				if (edid != kRemote) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (SFCF::MainThread::Available()) {
					SFCF::MainThread::Post([]() { ShowRemoteMenu(); });
				} else {
					ShowRemoteMenu();
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		RemoteSink g_remoteSink;
	}

	// --- sharp hearing + silent device alerts (2026-12-09; ROBO_KITTEN.md "Sharp hearing") ---------------------------
	// Ears reach further than sight and through walls. Range by how loud the hostile is: fighting ~60 m, running
	// ~30 m, walking ~15 m, standing ~6 m, sneaking ~5 m; each blocking surface on the line halves it. What it hears
	// or newly sees reaches the player as a Kitten Remote HUD line (direction relative to the player's facing, rough
	// distance), never as a sound, so it never breaks stealth.
	namespace
	{
		constexpr float kHearTick = 1.0f;
		constexpr float kAlertRepeat = 20.0f;     // the same hostile is announced at most this often
		constexpr float kAlertGap = 6.0f;         // at most one alert line this often

		[[nodiscard]] float Loudness(RE::Actor* a_foe, Heard& a_h, float a_dt)
		{
			const auto  pos = a_foe->GetPosition();
			const float speed = a_h.lastPos.x == 0.0f && a_h.lastPos.y == 0.0f ? 0.0f : pos.GetDistance(a_h.lastPos) / (std::max)(a_dt, 0.1f);
			a_h.lastPos = pos;
			if (a_foe->IsInCombat()) {
				return 60.0f;   // fighting / firing
			}
			if (a_foe->IsSneaking()) {
				return 5.0f;
			}
			if (speed > 3.0f) {
				return 30.0f;   // running
			}
			if (speed > 0.3f) {
				return 15.0f;   // walking
			}
			return 6.0f;        // standing: breathing, gear, talk
		}

		// How many surfaces lie between two points (up to 3), for muffling.
		[[nodiscard]] int Walls(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			int  walls = 0;
			auto from = a_from;
			for (int i = 0; i < 3; ++i) {
				const auto ray = WorldRay::Cast(from, a_to);
				if (!ray.hit || ray.distance >= from.GetDistance(a_to) - 0.5f) {
					break;
				}
				++walls;
				from = ray.point + Unit(a_to - from) * 0.4f;   // step through it
			}
			return walls;
		}

		[[nodiscard]] const char* Bearing(RE::Actor* a_player, const RE::NiPoint3& a_at)
		{
			const auto  me = a_player->GetPosition();
			const float to = std::atan2(a_at.x - me.x, a_at.y - me.y);
			float       d = to - a_player->GetAngleZ();
			while (d > 3.14159265f) d -= 6.2831853f;
			while (d < -3.14159265f) d += 6.2831853f;
			const float deg = d * 57.2958f;
			if (deg > -22.5f && deg <= 22.5f) return "ahead";
			if (deg > 22.5f && deg <= 67.5f) return "ahead-right";
			if (deg > 67.5f && deg <= 112.5f) return "right";
			if (deg > 112.5f && deg <= 157.5f) return "behind-right";
			if (deg <= -22.5f && deg > -67.5f) return "ahead-left";
			if (deg <= -67.5f && deg > -112.5f) return "left";
			if (deg <= -112.5f && deg > -157.5f) return "behind-left";
			return "behind";
		}

		void HearingTick(RE::Actor* a_player, float a_seconds)
		{
			g_hearTimer += a_seconds;
			if (g_hearTimer < kHearTick) {
				return;
			}
			const float dt = g_hearTimer;
			g_hearTimer = 0.0f;
			RE::Actor* ears = nullptr;   // the befriended kitten nearest the player listens
			float      best = 1e9f;
			for (auto& [id, k] : g_kittens) {
				auto* a = Resolve(id);
				if (a && !a->IsDead() && k.befriended && k.mode != Mode::kDowned && Dist(a, a_player) < best) {
					best = Dist(a, a_player);
					ears = a;
				}
			}
			if (!ears) {
				return;
			}
			auto head = ears->GetPosition();
			head.z += 0.2f;
			std::vector<std::pair<RE::Actor*, Heard*>> fresh;
			for (auto* foe : Targeting::HostilesInRange(ears, 65.0f)) {
				if (!foe || foe->IsDead() || IsKitten(foe)) {
					continue;
				}
				auto&       h = g_heard[foe->GetFormID()];
				const float loud = Loudness(foe, h, dt);
				const float dist = Dist(foe, ears);
				const bool  seen = SightOf(ears, foe) != kSightNone;
				bool        heard = false;
				if (!seen && dist <= loud) {
					const int walls = Walls(head, BodyPoint(foe, 0.9f));
					heard = dist <= loud * std::pow(0.5f, static_cast<float>(walls));
				}
				if (!seen && !heard) {
					continue;
				}
				const bool isNew = g_now - h.at > kHearMemory;
				h.at = g_now;
				h.loud = loud;
				h.seen = seen;
				if (isNew || g_now - h.alerted > kAlertRepeat) {
					fresh.emplace_back(foe, &h);
				}
			}
			for (auto it = g_heard.begin(); it != g_heard.end();) {   // forget old contacts
				it = g_now - it->second.at > kHearMemory * 3.0f ? g_heard.erase(it) : std::next(it);
			}
			if (!g_hearingAlerts || fresh.empty() || g_now - g_alertAt < kAlertGap) {
				return;
			}
			// One device line: the loudest new contact, plus a count.
			std::sort(fresh.begin(), fresh.end(), [](const auto& a, const auto& b) { return a.second->loud > b.second->loud; });
			auto* top = fresh.front().first;
			int   seenN = 0, heardN = 0;
			for (auto& [foe, h] : fresh) {
				h->alerted = g_now;
				(h->seen ? seenN : heardN) += 1;
			}
			const float d = Dist(top, a_player);
			const char* what = fresh.front().second->seen ? "spotted" : (fresh.front().second->loud >= 60.0f ? "hears fighting" :
			                   fresh.front().second->loud >= 30.0f ? "hears running" : "hears movement");
			std::string line = std::format("Kitten Remote: {} {}, ~{} m", what, Bearing(a_player, top->GetPosition()),
				static_cast<int>(std::round(d / 5.0f) * 5.0f));
			if (fresh.size() > 1) {
				line += std::format(" ({} new: {} seen, {} heard)", fresh.size(), seenN, heardN);
			}
			g_alertAt = g_now;
			Hud(line + ".");
		}
	}

	// --- whiskers: air sensing + touch (2026-12-10; user: "real air sensing ability to whiskers") -------------------
	// The engine has no air flow to read, so the whiskers read what would stir the air: every mover near the kitten
	// adds  size x speed relative to the kitten / distance^2  at each whisker pad (Sensor_Whisker_L / _R on the head;
	// head +/- 6 cm when the body has no such nodes). One ray from the source to the muzzle: something in the way cuts
	// it to 5 %. The kitten's own speed raises the noise floor (sharp when still or stalking, dull at a sprint), the
	// reading is averaged over ~0.2 s, and all of it scales with the air: nothing in vacuum, full in any interior.
	// A hostile that rises three times over the floor becomes a contact in g_heard like a heard one (threat map,
	// routes) and, unseen, a silent Kitten Remote line. Not in the model yet: projectiles, explosions, doors, wind.
	// Touch: a fan of 12 short rays per pad, two rays a frame in rotation, kept as left / right / front clearance
	// (WhiskerClearance) for gap and wall checks; nothing steers by it yet.
	namespace
	{
		constexpr float kWhiskTick = 0.125f;      // air reading interval
		constexpr float kWhiskRange = 8.0f;       // movers further than this are not felt
		constexpr float kWhiskFloor = 0.02f;      // noise floor at rest
		constexpr float kWhiskSelf = 0.03f;       // noise per m/s of the kitten's own speed
		constexpr float kWhiskSnr = 3.0f;         // signal over floor that counts as felt
		constexpr float kWhiskTouch = 0.45f * kBody;   // touch ray length, about one and a half body widths
		constexpr int   kWhiskFan = 12;

		struct Felt
		{
			RE::NiPoint3 lastPos{};
			float        signal{ 0.0f };   // averaged
			float        at{ -100.0f };    // last sample
			bool         has{ false };
		};
		std::unordered_map<std::uint32_t, Felt> g_felt;
		float        g_whiskTimer{ 0.0f };
		std::uint32_t g_whiskCat{ 0 };
		RE::NiPoint3 g_whiskSelfPos{};
		bool         g_whiskSelfHas{ false };
		float        g_touch[2][kWhiskFan]{};   // metres to the first hit per ray, kWhiskTouch = clear
		int          g_touchNext{ 0 };
		bool         g_touchInit{ false };
		// The visible tell: graph int iSyncStateAB (declared vanilla Integer no vanilla graph or the engine uses)
		// 0 = whiskers at rest, 1 = twitch (something faint, over 1.5x the floor), 2 = flare (a felt contact, 3x).
		// The body's graph layer on Whisker_L / Whisker_R reads it; without that layer the write does nothing.
		int          g_whiskTell{ -1 };
		float        g_whiskTellHold{ 0.0f }, g_whiskTellRefresh{ 0.0f };

		void WhiskerTell(RE::Actor* a_cat, int a_level)
		{
			if (a_level < g_whiskTell && g_now < g_whiskTellHold) {
				a_level = g_whiskTell;   // a rise shows at once, a fall waits out the hold (no flicker)
			}
			if (a_level == g_whiskTell && g_now < g_whiskTellRefresh) {
				return;
			}
			static const RE::BSFixedString var{ "iSyncStateAB" };
			if (const auto set = GraphIntSetter(); set && set(static_cast<RE::IAnimationGraphManagerHolder*>(a_cat), &var, a_level, false)) {
				if (a_level > g_whiskTell) {
					g_whiskTellHold = g_now + 0.6f;
				}
				g_whiskTell = a_level;
				g_whiskTellRefresh = g_now + 1.0f;   // again after a graph reload dropped it
			}
		}

		struct Pads
		{
			RE::NiPoint3 left{}, right{}, muzzle{}, forward{}, side{};   // side = toward the kitten's right
		};

		[[nodiscard]] Pads WhiskerPads(RE::Actor* a_cat)
		{
			Pads p;
			const float yaw = a_cat->GetAngleZ();
			p.forward = { std::sin(yaw), std::cos(yaw), 0.0f };
			p.side = { std::cos(yaw), -std::sin(yaw), 0.0f };
			auto* root = Root3D(a_cat);
			// The lookups below walk the whole skeleton by name. Done every frame they cost 13-17 ms a frame
			// (TickProfile, bot runs 2026-12-11: 145 fps -> 35 with one kitten out), so the answers are kept per 3D
			// root and looked up again once a second (the 3D can be rebuilt under the same actor).
			static RE::NiAVObject* cacheRoot = nullptr;
			static RE::NiAVObject* cacheL = nullptr;
			static RE::NiAVObject* cacheR = nullptr;
			static RE::NiAVObject* cacheHead = nullptr;
			static float           cacheAt = -100.0f;
			// 2026-12-12: the once-a-second refresh itself cost up to 63 ms (TickProfile peak, user saw 145 -> 74 fps
			// on a one-second beat). Look the nodes up again only when the 3D root changes, or when a cached node no
			// longer hangs under this root (a few parent hops), with a slow 30 s safety refresh.
			const auto under = [root](const RE::NiAVObject* a_node) {
				int hops = 0;
				for (auto* n = a_node; n && hops < 64; n = n->parent, ++hops) {
					if (n == root) {
						return true;
					}
				}
				return false;
			};
			const bool stale = (cacheL && !under(cacheL)) || (cacheR && !under(cacheR)) || (cacheHead && !under(cacheHead));
			if (root != cacheRoot || stale || g_now - cacheAt >= 30.0f || g_now < cacheAt) {
				cacheRoot = root;
				cacheAt = g_now;
				cacheL = FindNode(root, "Sensor_Whisker_L");
				cacheR = FindNode(root, "Sensor_Whisker_R");
				cacheHead = (cacheL && cacheR) ? nullptr : FindNode(root, "Head");
			}
			const auto* l = cacheL;
			const auto* r = cacheR;
			if (l && r) {
				p.left = l->world.translate;
				p.right = r->world.translate;
			} else {
				auto head = a_cat->GetPosition();
				head.z += 0.16f * kBody;
				if (const auto* node = cacheHead) {
					head = node->world.translate;
				}
				p.left = head - p.side * (0.06f * kBody);
				p.right = head + p.side * (0.06f * kBody);
			}
			p.muzzle = (p.left + p.right) * 0.5f;
			return p;
		}

		// 0 = vacuum (whiskers read nothing), 1 = a full atmosphere. Interiors count as pressurised.
		[[nodiscard]] float WhiskerAir(RE::Actor* a_cat)
		{
			bool interior = false;
			if (WorldRay::CellWorld(a_cat->parentCell, &interior) && interior) {
				return 1.0f;
			}
			if (!PlanetContext::Enabled() || PlanetContext::ShirtSleeve()) {
				return 1.0f;
			}
			return std::clamp(PlanetContext::Pressure(), 0.0f, 1.0f);
		}

		// Two touch rays a frame: ray i of the fan sweeps from straight ahead (0) round to 150 degrees out to the
		// pad's own side, every other ray tipped 20 degrees down to catch low edges.
		void WhiskerTouch(const Pads& a_p)
		{
			if (!g_touchInit) {
				g_touchInit = true;
				for (auto& side : g_touch) {
					std::fill(std::begin(side), std::end(side), kWhiskTouch);
				}
			}
			for (int n = 0; n < 2; ++n) {
				const int   slot = g_touchNext++ % (2 * kWhiskFan);
				const int   pad = slot / kWhiskFan, i = slot % kWhiskFan;
				const float a = (150.0f * 0.0174533f) * static_cast<float>(i) / static_cast<float>(kWhiskFan - 1);
				const auto  out = pad == 0 ? a_p.side * -1.0f : a_p.side;
				auto        dir = a_p.forward * std::cos(a) + out * std::sin(a);
				if (i % 2 == 1) {
					dir = Unit(RE::NiPoint3{ dir.x, dir.y, -0.36f });
				}
				const auto from = pad == 0 ? a_p.left : a_p.right;
				WorldRay::Hit hit;
				SFCF_TICK(hit = WorldRay::Cast(from, from + dir * kWhiskTouch));
				g_touch[pad][i] = hit.hit ? std::min(hit.distance, kWhiskTouch) : kWhiskTouch;
			}
		}
	}

	// Nearest thing the whiskers touch on each side and ahead, metres (kWhiskTouch = nothing in reach).
	// False while no kitten is sensing.
	bool WhiskerClearance(float& a_left, float& a_right, float& a_front)
	{
		if (!g_touchInit || !g_whiskCat) {
			return false;
		}
		a_left = *std::min_element(std::begin(g_touch[0]) + 2, std::end(g_touch[0]));
		a_right = *std::min_element(std::begin(g_touch[1]) + 2, std::end(g_touch[1]));
		a_front = std::min({ g_touch[0][0], g_touch[0][1], g_touch[1][0], g_touch[1][1] });
		return true;
	}

	namespace
	{
		void WhiskerTick(RE::Actor* a_player, float a_seconds)
		{
			if (!g_whiskers) {
				return;
			}
			RE::Actor* cat = nullptr;   // the befriended kitten nearest the player senses (as with hearing)
			float      best = 1e9f;
			for (auto& [id, k] : g_kittens) {
				auto* a = Resolve(id);
				if (a && !a->IsDead() && k.befriended && k.mode != Mode::kDowned && Dist(a, a_player) < best) {
					best = Dist(a, a_player);
					cat = a;
				}
			}
			if (!cat) {
				g_whiskCat = 0;
				return;
			}
			if (g_whiskCat != cat->GetFormID()) {   // another kitten took over: start clean
				g_whiskCat = cat->GetFormID();
				g_whiskSelfHas = false;
				g_touchInit = false;
				g_felt.clear();
				g_whiskTell = -1;
			}
			Pads pads;
			SFCF_TICK(pads = WhiskerPads(cat));
			SFCF_TICK(WhiskerTouch(pads));
			g_whiskTimer += a_seconds;
			if (g_whiskTimer < kWhiskTick) {
				return;
			}
			const float dt = g_whiskTimer;
			g_whiskTimer = 0.0f;
			const auto self = cat->GetPosition();
			const auto selfVel = g_whiskSelfHas ? (self - g_whiskSelfPos) * (1.0f / dt) : RE::NiPoint3{};
			g_whiskSelfPos = self;
			g_whiskSelfHas = true;
			const float air = WhiskerAir(cat);
			if (air <= 0.02f) {   // vacuum: the tail ring and the ears carry it
				g_felt.clear();
				WhiskerTell(cat, 0);
				return;
			}
			const float selfSpeed = std::min(std::sqrt(selfVel.x * selfVel.x + selfVel.y * selfVel.y + selfVel.z * selfVel.z), 12.0f);
			const float floor = kWhiskFloor + kWhiskSelf * selfSpeed;
			RE::Actor*   top = nullptr;
			float        topSignal = 0.0f, topL = 0.0f, topR = 0.0f;
			RE::NiPoint3 heading{};   // signal-weighted direction of everything felt
			for (auto* mover : Targeting::ActorsInRange(cat, kWhiskRange)) {
				if (!mover || mover == a_player || mover->IsDead() || IsKitten(mover)) {
					continue;
				}
				auto&      f = g_felt[mover->GetFormID()];
				const auto pos = mover->GetPosition();
				const bool known = f.has && g_now - f.at < 1.0f;
				const auto vel = known ? (pos - f.lastPos) * (1.0f / std::max(g_now - f.at, 0.05f)) : selfVel;
				f.lastPos = pos;
				f.has = true;
				f.at = g_now;
				const auto  rel = vel - selfVel;
				const float speed = std::min(std::sqrt(rel.x * rel.x + rel.y * rel.y + rel.z * rel.z), 15.0f);
				const auto* root = Root3D(mover);
				const float size = std::clamp(root ? root->worldBound.radius : 0.6f, 0.3f, 4.0f);
				const auto  body = BodyPoint(mover, 0.9f);
				const float dl = std::max(body.GetDistance(pads.left), 0.3f), dr = std::max(body.GetDistance(pads.right), 0.3f);
				const float sl = size * speed / (dl * dl) * air, sr = size * speed / (dr * dr) * air;
				float       raw = (sl + sr) * 0.5f;
				if (raw > floor) {   // worth a ray: is there still air between them?
					const auto ray = WorldRay::Cast(body, pads.muzzle);
					if (ray.hit && ray.distance < body.GetDistance(pads.muzzle) - 0.3f) {
						raw *= 0.05f;
					}
				}
				f.signal += (raw - f.signal) * 0.5f;   // ~0.2 s average at 8 readings a second
				heading = heading + Unit(body - pads.muzzle) * f.signal;
				if (f.signal > topSignal) {
					topSignal = f.signal;
					top = mover;
					topL = sl;
					topR = sr;
				}
				if (f.signal < floor * kWhiskSnr || !(mover->IsHostileToActor(a_player) || mover->IsHostileToActor(cat))) {
					continue;
				}
				// Felt: a contact like a heard one. Announced only when nothing else has it already.
				auto&      h = g_heard[mover->GetFormID()];
				const bool isNew = g_now - h.at > kHearMemory;
				const bool silent = g_now - h.at > 2.0f;   // ears and eyes did not have it in the last pass
				h.at = g_now;
				h.loud = std::max(h.loud, 5.0f);
				if (!silent || !g_hearingAlerts || g_now - g_alertAt < kAlertGap || !(isNew || g_now - h.alerted > kAlertRepeat) ||
					SightOf(cat, mover) != kSightNone) {
					continue;
				}
				h.alerted = g_now;
				h.seen = false;
				g_alertAt = g_now;
				Hud(std::format("Kitten Remote: whiskers feel movement {}, ~{} m.", Bearing(a_player, pos),
					std::max(1, static_cast<int>(std::round(Dist(mover, a_player))))));
			}
			WhiskerTell(cat, topSignal >= floor * kWhiskSnr ? 2 : topSignal >= floor * 1.5f ? 1 : 0);
			for (auto it = g_felt.begin(); it != g_felt.end();) {   // out of reach for a while: forget
				it = g_now - it->second.at > 5.0f ? g_felt.erase(it) : std::next(it);
			}
			if (g_whiskerDebug) {
				static float nextLog = 0.0f;
				static int   lines = 0;
				if (g_now >= nextLog && lines < 80) {
					nextLog = g_now + 2.0f;
					++lines;
					float cl = 0.0f, cr = 0.0f, cf = 0.0f;
					WhiskerClearance(cl, cr, cf);
					const float side = heading.x * pads.side.x + heading.y * pads.side.y;
					REX::INFO("[RoboKitten] whiskers: air {:.2f}, own speed {:.2f} m/s, floor {:.3f}; strongest {:08X} signal {:.3f} "
							  "(pads L {:.3f} R {:.3f}, {}x floor), felt mostly to its {}; touch L {:.2f} R {:.2f} front {:.2f} m{}",
						air, selfSpeed, floor, top ? top->GetFormID() : 0u, topSignal, topL, topR,
						static_cast<int>(topSignal / floor), side > 0.0f ? "right" : "left", cl, cr, cf,
						FindNode(Root3D(cat), "Sensor_Whisker_L") ? "" : " [no Sensor_Whisker nodes: head +/- 6 cm]");
				}
			}
		}
	}

	// --- tail weapons (2026-12-09; ROBO_KITTEN.md "Tail weapon armor", user rules) ----------------------------------
	// Only on the player's order (wheel TAIL > Tail shot). Ranged shots draw from the kitten's tail reserve and leave it
	// drained (slower, weaker claws) until the reserve recharges. Nothing is hitscan (user: "hitscan is boring and
	// unrealistic"): the laser is a plugin-flown pulse drawn with FLP plasma, ~70 m/s, that can miss, be dodged and stop
	// on cover; the flamer is Dragon Breath (our FLP fire jet) cast by the kitten from its tail tip. Blade: no cost,
	// harder claws/stab. Pieces: Arc_DAV_KittenTailKind (0 bare, 1 blade, 2 laser, 3 flamer), fitted by FitTail.
	namespace
	{
		[[nodiscard]] float Reserve(RE::Actor* a_kitten)
		{
			static const auto h = DAV("Arc_DAV_KittenTailReserve");
			return h ? SFCF::DynamicAV::Get(a_kitten, h) : 0.0f;
		}

		float g_selfRepairFast = 0.04f;        // 4 %/s while the reserve lasts (20 % -> 40 % in 5 s)
		float g_selfRepairSlow = 0.005f;       // 0.5 %/s with an empty reserve (40 s)
		float g_selfRepairReserveCost = 2.0f;  // reserve per 1 % healed (20 % -> 40 % costs 40 reserve)

		// Self-repair rung (runs every decide step, kDecide). Returns true while it owns the kitten.
		bool SelfRepairDecide(Kitten& a_k, RE::Actor* a_kitten)
		{
			const float hp = HealthFraction(a_kitten);
			if (!a_k.selfRepair) {
				if (hp <= 0.0f || hp > kSelfRepairStart) {
					return false;
				}
				a_k.selfRepair = true;
				a_k.selfRepairHideAt = -100.0f;
				HoldPin(a_k, a_kitten, false);   // it has to be able to run and hide
				Hud("Kitten: chassis critical. Hiding to self-repair.");
				REX::INFO("[RoboKitten] {:08X} self-repair: health {:.0f} %, reserve {:.0f}.", a_k.id, hp * 100.0f, Reserve(a_kitten));
			}
			if (hp <= 0.0f) {   // went down while repairing: the wreck rules take over
				a_k.selfRepair = false;
				return false;
			}
			if (hp >= kSelfRepairTo) {
				a_k.selfRepair = false;
				Hud("Kitten: self-repair done.");
				REX::INFO("[RoboKitten] {:08X} self-repair done: health {:.0f} %, reserve {:.0f}.", a_k.id, hp * 100.0f, Reserve(a_kitten));
				return false;
			}
			auto foes = Targeting::HostilesInRange(a_kitten, kSelfRepairScan);
			RE::Actor* nearest = nullptr;
			for (auto* f : foes) {
				if (f && !f->IsDead() && !IsKitten(f) && Dist(f, a_kitten) < Dist(nearest, a_kitten)) {
					nearest = f;
				}
			}
			const bool close = nearest && Dist(nearest, a_kitten) < kSelfRepairSafe;
			if (close && g_now >= a_k.selfRepairHideAt) {
				a_k.selfRepairHideAt = g_now + kSelfRepairRehide;
				Call("Calm", a_kitten);
				if (!SeekCover(a_k, a_kitten, nearest)) {
					// No cover spot in reach: run straight away from the foe.
					const auto kp = a_kitten->GetPosition();
					const auto fp = nearest->GetPosition();
					const float d = (std::max)(Dist2D(kp, fp), 0.1f);
					const RE::NiPoint3 away{ kp.x + (kp.x - fp.x) / d * 8.0f, kp.y + (kp.y - fp.y) / d * 8.0f, kp.z };
					WantMovePoint(a_k, a_kitten, away, 0.5f);
					Call("GoTo", a_kitten, away.x, away.y, away.z, 1.0f);
					REX::INFO("[RoboKitten] {:08X} self-repair: no cover from {:08X}, running away.", a_k.id, nearest->GetFormID());
				}
				SetMode(a_k, Mode::kSelfRepair, nearest->GetFormID());
				return true;
			}
			SetMode(a_k, Mode::kSelfRepair, nearest ? nearest->GetFormID() : 0u);
			if (a_k.moving && close) {
				return true;   // still on its way to cover
			}
			// Hidden (or nothing near): repair. Fast while the tail reserve lasts, which it drains; slow without it.
			const float want = (std::min)(kSelfRepairTo - hp, (Reserve(a_kitten) > 0.0f ? g_selfRepairFast : g_selfRepairSlow) * kDecide);
			float heal = want;
			if (Reserve(a_kitten) > 0.0f) {
				const float cost = want * 100.0f * g_selfRepairReserveCost;
				const float paid = (std::min)(cost, Reserve(a_kitten));
				static const auto h = DAV("Arc_DAV_KittenTailReserve");
				if (h && paid > 0.0f) {
					SFCF::DynamicAV::Damage(a_kitten, h, paid);
				}
				heal = cost > 0.0f ? want * (paid / cost) : 0.0f;
				heal = (std::max)(heal, (std::min)(want, g_selfRepairSlow * kDecide));
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (av && av->health && heal > 0.0f) {
				Call("SelfRepairHeal", a_kitten, heal * a_kitten->GetPermanentActorValue(*av->health));
			}
			if (g_now >= a_k.selfRepairLogAt) {
				a_k.selfRepairLogAt = g_now + 2.0f;
				REX::INFO("[RoboKitten] {:08X} self-repairing: health {:.0f} %, reserve {:.0f}, {} .", a_k.id, hp * 100.0f, Reserve(a_kitten),
					nearest ? "hidden" : "no hostile near");
			}
			return true;
		}

		// Shots are paid from the reserve only; the stored charge waits for the Supercharge order.
		bool SpendFromReserve(RE::Actor* a_kitten, float a_amount)
		{
			static const auto h = DAV("Arc_DAV_KittenTailReserve");
			if (!h || Reserve(a_kitten) < a_amount) {
				return false;
			}
			return SFCF::DynamicAV::Damage(a_kitten, h, a_amount);
		}

		// Drained power: refill the reserve first, the rest into the stored charge (all of it with Hold power on).
		void GainPower(bool a_hold, RE::Actor* a_kitten, float a_amount)
		{
			static const auto h = DAV("Arc_DAV_KittenTailReserve");
			if (!h || a_amount <= 0.0f) {
				return;
			}
			float fill = 0.0f;
			if (!a_hold) {
				fill = (std::min)((std::max)(0.0f, 100.0f - Reserve(a_kitten)), a_amount);
				if (fill > 0.0f) {
					SFCF::DynamicAV::Restore(a_kitten, h, fill);
				}
			}
			if (a_amount > fill) {
				const float before = Supercharge(a_kitten);
				SetSupercharge(a_kitten, before + (a_amount - fill));
				if (before < SuperMaxOf(a_kitten) && Supercharge(a_kitten) >= SuperMaxOf(a_kitten)) {
					Hud("Kitten: stored charge full.");
				}
			}
		}

		// Docked (2026-12-10; user: "it should just let the real robo kitten mount it", "it should refill the cats
		// ability energy pool over time"). Like MountTick on a creature: every frame the kitten is held on the pad
		// inside the charging pod (pad offset from the fit of the nap on the cushion, in the dock's own axes), and
		// the dock tops up its tail reserve.
		void DockTick(Kitten& a_k, RE::Actor* a_kitten, float a_seconds)
		{
			auto* form = RE::TESForm::LookupByID(a_k.dockRef);
			auto* dock = form ? form->As<RE::TESObjectREFR>() : nullptr;
			if (!dock) {
				return;
			}
			// Correct only when it has drifted: SetPosition every frame froze the docked kitten (rotation probe 19:01,
			// every bone 0.0 deg over 15 s; the nap clip kept restarting on its first frame).
			const auto  pad = DockPad(dock);
			const float yawOff = std::remainder(a_kitten->data.angle.z - dock->GetAngleZ(), 6.2831853f);
			if (a_kitten->GetPosition().GetDistance(pad) > 0.03f || std::abs(yawOff) > 0.09f) {
				a_kitten->data.angle.z = dock->GetAngleZ();
				a_k.setBy = "dock"; a_k.setAt = g_now; a_kitten->SetPosition(pad, false);
			}
			static const auto h = DAV("Arc_DAV_KittenTailReserve");
			const float       room = 100.0f - Reserve(a_kitten);
			if (h && room > 0.5f) {
				a_k.dockCharging = true;
				SFCF::DynamicAV::Restore(a_kitten, h, (std::min)(room, kDockCharge * (1.0f + GearOf(a_k.id, kGearRegen)) * a_seconds));   // Capacitor
				if (g_now - a_k.dockLogAt >= 5.0f) {
					a_k.dockLogAt = g_now;
					REX::INFO("[RoboKitten] {:08X} charging on its dock, reserve {:.0f}.", a_k.id, Reserve(a_kitten));
				}
			} else if (a_k.dockCharging) {   // full, whoever added the last bit (its own trickle also refills it)
				a_k.dockCharging = false;
				Hud("Kitten: fully charged.");
			}
			if (!a_k.dockSeated) {
				a_k.dockSeated = true;
				REX::INFO("[RoboKitten] {:08X} seated on dock {:08X}, reserve {:.0f}.", a_k.id, a_k.dockRef, Reserve(a_kitten));
			}
		}

		// Dock panel (2026-12-11; user: "a gui that updates with charge status and other data when pet is charging
		// including the option to repair it"). OSF UI view arendeth.robokitten/dock asks arc_robokitten_ui for a
		// refresh twice a second while it is open; these give it the kitten and the brain's numbers in one call each.
		// The kitten shown: a docked one nearest the player, else the nearest kitten.
		[[nodiscard]] RE::Actor* PanelKitten()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return nullptr;
			}
			RE::Actor* best = nullptr;
			float      bestD = 0.0f;
			for (auto& [id, k] : g_kittens) {
				auto* a = Resolve(id);
				if (!a || !k.dockRef) {
					continue;
				}
				const float d = a->GetPosition().GetDistance(player->GetPosition());
				if (!best || d < bestD) {
					best = a;
					bestD = d;
				}
			}
			return best ? best : NearestKittenActor(player);
		}

		RE::Actor* NativeDockKitten(std::monostate)
		{
			return PanelKitten();
		}

		RE::TESObjectREFR* NativeDockOf(std::monostate, RE::Actor* a_kitten)
		{
			if (!a_kitten) {
				return nullptr;
			}
			const auto it = g_kittens.find(a_kitten->GetFormID());
			if (it == g_kittens.end() || !it->second.dockRef) {
				return nullptr;
			}
			auto* form = RE::TESForm::LookupByID(it->second.dockRef);
			return form ? form->As<RE::TESObjectREFR>() : nullptr;
		}

		// "state|reserve|rate|stored|storedMax|hull|hullMax|tailKind|name". state: 0 away from a dock, 1 walking to
		// it, 2 on the pad charging, 3 on the pad and full, 4 wreck. rate = reserve per second from the dock.
		// Equipment natives (arc_kittengear.psc). Forms are found by EditorID: the injector gives the gear records
		// whatever ids are free in the plugin, and vanilla mods are named, not numbered.
		RE::TESForm* NativeFormByEditorID(std::monostate, std::string_view a_edid)
		{
			return FormByEdid(a_edid);
		}

		void NativeGearBegin(std::monostate)
		{
			std::fill(std::begin(g_gearSum), std::end(g_gearSum), 0.0f);
		}

		void NativeGearAdd(std::monostate, RE::TESForm* a_mod)
		{
			GearOfMod(a_mod, g_gearSum);
		}

		void NativeGearAddEffect(std::monostate, std::string_view a_effect)
		{
			GearOfEffect(a_effect, g_gearSum);
		}

		// Tuning past the top quality tier (ledger only): hull per tune step.
		void NativeGearAddHull(std::monostate, float a_amount)
		{
			g_gearSum[kGearHealth] += a_amount;
		}

		float NativeGearGet(std::monostate, std::int32_t a_stat)
		{
			return a_stat >= 0 && a_stat < kGearStats ? g_gearSum[a_stat] : 0.0f;
		}

		void NativeGearCommit(std::monostate, RE::Actor* a_kitten)
		{
			ReadGearArt();
			ReadGearAppearance();
			g_gear.kitten = a_kitten ? a_kitten->GetFormID() : 0;
			std::copy(std::begin(g_gearSum), std::end(g_gearSum), std::begin(g_gear.stat));
			REX::INFO("[RoboKitten] gear on {:08X}: hull {:+.0f}, armor {:+.0f}, energy {:+.0f}, EM {:+.0f}, speed {:+.1f}, carry {:+.0f}, claws {:+.1f} %, "
			          "claw rate {:+.1f} %, laceration {:.2f}/s, elemental {:.1f} %, unaware {:+.1f} %, noise {:+.2f}, dock charging {:+.0f} %, "
			          "self-repair {:+.2f}, silent pads {}, stored charge cap {:+.0f} %.",
				g_gear.kitten, g_gear.stat[kGearHealth], g_gear.stat[kGearArmor], g_gear.stat[kGearEnergy], g_gear.stat[kGearEM], g_gear.stat[kGearSpeed],
				g_gear.stat[kGearCarry], g_gear.stat[kGearClaw] * 100.0f, g_gear.stat[kGearClawRate] * 100.0f, g_gear.stat[kGearLacerate],
				g_gear.stat[kGearToxin] * 100.0f, g_gear.stat[kGearSneak] * 100.0f, g_gear.stat[kGearNoise], g_gear.stat[kGearRegen] * 100.0f,
				g_gear.stat[kGearNanites], g_gear.stat[kGearSilent] > 0.0f ? "on" : "off", g_gear.stat[kGearSuperCap] * 100.0f);
		}

		// What one mod gives ON THE KITTEN after weakening, for the dock panel ("" = nothing the kitten uses).
		[[nodiscard]] std::string GearText(const float* v)
		{
			std::string text;
			const auto  add = [&](const char* a_label, float a_value, const char* a_unit, float a_scale, bool a_precise = false) {
				const float x = a_value * a_scale;
				if (std::abs(x) >= 0.05f) {
					text += text.empty() ? "" : ", ";
					text += a_precise ? std::format("{} {:+.1f}{}", a_label, x, a_unit) : std::format("{} {:+.0f}{}", a_label, x, a_unit);
				}
			};
			add("hull", v[kGearHealth], "", 1.0f);
			add("armor", v[kGearArmor], "", 1.0f);
			add("energy resist", v[kGearEnergy], "", 1.0f);
			add("EM resist", v[kGearEM], "", 1.0f);
			add("speed", v[kGearSpeed], "", 1.0f);
			add("carry", v[kGearCarry], "", 1.0f);
			add("claw damage", v[kGearClaw], " %", 100.0f);
			add("claw rate", v[kGearClawRate], " %", 100.0f);
			add("bleed", v[kGearLacerate], "/s", 1.0f, true);
			add("elemental", v[kGearToxin], " % of a hit", 100.0f, true);
			add("unaware strikes", v[kGearSneak], " %", 100.0f);
			add("noise", v[kGearNoise], "", 100.0f);
			add("dock charging", v[kGearRegen], " %", 100.0f);
			add("self-repair", v[kGearNanites], "", 1.0f, true);
			add("stored charge cap", v[kGearSuperCap], " %", 100.0f);
			if (v[kGearSilent] > 0.0f) {
				text += std::string(text.empty() ? "" : ", ") + "silent paws";
			}
			return text;
		}

		RE::BSFixedString NativeGearModText(std::monostate, RE::TESForm* a_mod)
		{
			float v[kGearStats]{};
			GearOfMod(a_mod, v);
			return RE::BSFixedString{ GearText(v).c_str() };
		}

		RE::BSFixedString NativeGearTotalText(std::monostate)
		{
			return RE::BSFixedString{ GearText(g_gear.stat).c_str() };
		}

		// The dock's choices (KittenGear/mods.txt "@" lines). aiFamily -1 = the item itself.
		[[nodiscard]] const GearOption* GearOpt(std::int32_t a_slot, std::int32_t a_family, std::int32_t a_index)
		{
			LoadGearTable();
			if (a_slot < 0 || a_slot >= static_cast<std::int32_t>(g_gearSlots.size())) {
				return nullptr;
			}
			const auto& s = g_gearSlots[a_slot];
			if (a_family < 0) {
				return s.item.edid.empty() ? nullptr : &s.item;
			}
			if (a_family >= static_cast<std::int32_t>(s.families.size())) {
				return nullptr;
			}
			const auto& opts = s.families[a_family].options;
			return a_index >= 0 && a_index < static_cast<std::int32_t>(opts.size()) ? &opts[a_index] : nullptr;
		}

		std::int32_t NativeGearFamilyCount(std::monostate, std::int32_t a_slot)
		{
			LoadGearTable();
			return a_slot >= 0 && a_slot < static_cast<std::int32_t>(g_gearSlots.size()) ? static_cast<std::int32_t>(g_gearSlots[a_slot].families.size()) : 0;
		}

		RE::BSFixedString NativeGearFamilyName(std::monostate, std::int32_t a_slot, std::int32_t a_family)
		{
			LoadGearTable();
			if (a_slot < 0 || a_slot >= static_cast<std::int32_t>(g_gearSlots.size()) || a_family < 0 ||
				a_family >= static_cast<std::int32_t>(g_gearSlots[a_slot].families.size())) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ g_gearSlots[a_slot].families[a_family].name.c_str() };
		}

		std::int32_t NativeGearOptionCount(std::monostate, std::int32_t a_slot, std::int32_t a_family)
		{
			LoadGearTable();
			if (a_slot < 0 || a_slot >= static_cast<std::int32_t>(g_gearSlots.size()) || a_family < 0 ||
				a_family >= static_cast<std::int32_t>(g_gearSlots[a_slot].families.size())) {
				return 0;
			}
			return static_cast<std::int32_t>(g_gearSlots[a_slot].families[a_family].options.size());
		}

		// Fields: 0 EditorID, 1 name, 2 player level needed, 3 research project EditorID ("" = none), 4 cost
		// ("Edid*n;..."), 5 (item only) the bone a future model hangs on.
		RE::BSFixedString NativeGearOptionField(std::monostate, std::int32_t a_slot, std::int32_t a_family, std::int32_t a_index, std::int32_t a_field)
		{
			const auto* o = GearOpt(a_slot, a_family, a_index);
			if (!o) {
				return RE::BSFixedString{ "" };
			}
			switch (a_field) {
			case 0: return RE::BSFixedString{ o->edid.c_str() };
			case 1: return RE::BSFixedString{ o->name.c_str() };
			case 2: return RE::BSFixedString{ std::to_string(o->level).c_str() };
			case 3: return RE::BSFixedString{ a_family < 0 ? "" : o->research.c_str() };
			case 4: return RE::BSFixedString{ o->cost.c_str() };
			case 5: return RE::BSFixedString{ a_family < 0 ? o->research.c_str() : "" };
			default: return RE::BSFixedString{ "" };
			}
		}

		[[nodiscard]] std::vector<std::pair<std::string, std::int32_t>> GearCost(std::int32_t a_slot, std::int32_t a_family, std::int32_t a_index)
		{
			std::vector<std::pair<std::string, std::int32_t>> out;
			const auto* o = GearOpt(a_slot, a_family, a_index);
			if (!o || o->cost.empty()) {
				return out;
			}
			for (const auto& part : GearSplit(o->cost, ';')) {
				const auto star = part.find('*');
				if (star != std::string::npos) {
					out.emplace_back(part.substr(0, star), std::max(1, std::atoi(part.c_str() + star + 1)));
				}
			}
			return out;
		}

		std::int32_t NativeGearCostCount(std::monostate, std::int32_t a_slot, std::int32_t a_family, std::int32_t a_index)
		{
			return static_cast<std::int32_t>(GearCost(a_slot, a_family, a_index).size());
		}

		RE::TESForm* NativeGearCostForm(std::monostate, std::int32_t a_slot, std::int32_t a_family, std::int32_t a_index, std::int32_t a_k)
		{
			const auto cost = GearCost(a_slot, a_family, a_index);
			return a_k >= 0 && a_k < static_cast<std::int32_t>(cost.size()) ? FormByEdid(cost[a_k].first) : nullptr;
		}

		std::int32_t NativeGearCostAmount(std::monostate, std::int32_t a_slot, std::int32_t a_family, std::int32_t a_index, std::int32_t a_k)
		{
			const auto cost = GearCost(a_slot, a_family, a_index);
			return a_k >= 0 && a_k < static_cast<std::int32_t>(cost.size()) ? cost[a_k].second : 0;
		}

		// "InorgRareTitanium" -> "Titanium", "Mfg_Tier02_PositronBattery" -> "Positron Battery", "Aid_MedPack" -> "Med Pack".
		RE::BSFixedString NativeGearCostName(std::monostate, std::int32_t a_slot, std::int32_t a_family, std::int32_t a_index, std::int32_t a_k)
		{
			const auto cost = GearCost(a_slot, a_family, a_index);
			if (a_k < 0 || a_k >= static_cast<std::int32_t>(cost.size())) {
				return RE::BSFixedString{ "" };
			}
			std::string name = cost[a_k].first;
			for (const char* prefix : { "ResInorg", "ResOrg", "ResMfg_Tier01_", "ResMfg_Tier02_", "ResMfg_Tier03_", "ResMfg_", "Inorg", "Org",
					 "Mfg_Tier01_", "Mfg_Tier02_", "Mfg_Tier03_", "Mfg_", "Aid_", "Y2_miscMod_" }) {
				if (name.rfind(prefix, 0) == 0) {
					name.erase(0, std::strlen(prefix));
					break;
				}
			}
			for (const char* rarity : { "Common", "Uncommon", "Rare", "Exotic", "Unique" }) {
				if (name.rfind(rarity, 0) == 0 && name.size() > std::strlen(rarity) && std::isupper(static_cast<unsigned char>(name[std::strlen(rarity)]))) {
					name.erase(0, std::strlen(rarity));
					break;
				}
			}
			std::string pretty;
			for (std::size_t i = 0; i < name.size(); ++i) {
				const char c = name[i];
				if (c == '_') {
					pretty += ' ';
					continue;
				}
				if (i > 0 && std::isupper(static_cast<unsigned char>(c)) && std::islower(static_cast<unsigned char>(name[i - 1]))) {
					pretty += ' ';
				}
				pretty += c;
			}
			return RE::BSFixedString{ pretty.c_str() };
		}

		RE::BSFixedString NativeDockStatus(std::monostate)
		{
			auto* a = PanelKitten();
			if (!a) {
				return "";
			}
			const auto it = g_kittens.find(a->GetFormID());
			int        state = 0;
			if (a->IsDead()) {
				state = 4;
			} else if (it != g_kittens.end() && it->second.dockRef) {
				state = !it->second.docked ? 1 : it->second.dockCharging ? 2 : 3;
			}
			float hull = 0.0f, hullMax = 0.0f;
			if (auto* av = RE::ActorValue::GetSingleton(); av && av->health) {
				hullMax = a->GetPermanentActorValue(*av->health);
				hull = (std::max)(0.0f, a->GetActorValue(*av->health));
			}
			static const auto kind = DAV("Arc_DAV_KittenTailKind");
			const auto text = std::format("{}|{:.1f}|{:.1f}|{:.1f}|{:.0f}|{:.0f}|{:.0f}|{}|{}", state, Reserve(a),
				state == 2 ? kDockCharge * (1.0f + GearOf(a->GetFormID(), kGearRegen)) : 0.0f, Supercharge(a), SuperMaxOf(a), hull, hullMax,
				kind ? static_cast<int>(SFCF::DynamicAV::Get(a, kind)) : 0, g_name.empty() ? std::string("Robo-Kitten") : g_name);
			return RE::BSFixedString{ text.c_str() };
		}

		[[nodiscard]] bool TipPoint(RE::Actor* a_kitten, RE::NiPoint3& a_out)
		{
			if (auto* tip = FindNode(Root3D(a_kitten), "Sensor_TailTip")) {
				a_out = tip->world.translate;
				return true;
			}
			return false;
		}

		// The player stands in the line of fire: within the shot, closer than the target, inside a 20 degree cone.
		[[nodiscard]] bool PlayerInLine(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, RE::Actor* a_player, float a_reach)
		{
			if (!a_player) {
				return false;
			}
			const auto  me = BodyPoint(a_player, 0.9f);
			const auto  aim = Unit(a_to - a_from);
			const auto  toMe = me - a_from;
			const float along = toMe.x * aim.x + toMe.y * aim.y + toMe.z * aim.z;
			if (along <= 0.0f || along > a_reach) {
				return false;
			}
			const float off = std::sqrt((std::max)(0.0f, toMe.SqrLength() - along * along));
			return off < (std::max)(0.8f, along * 0.36f);   // ~20 degrees, at least 0.8 m
		}

		void FirePulse(RE::Actor* a_kitten, RE::Actor* a_target)
		{
			RE::NiPoint3 from;
			if (!TipPoint(a_kitten, from)) {
				from = a_kitten->GetPosition();
				from.z += 0.25f;
			}
			auto aim = BodyPoint(a_target, 0.8f);
			Pulse p;
			p.owner = a_kitten->GetFormID();
			p.pos = from;
			p.dir = Unit(aim - from);
			g_pulses.push_back(p);
			Audio::Play("robokitten_laser", from, false);
			REX::INFO("[RoboKitten] laser pulse from ({:.2f}, {:.2f}, {:.2f}) at {:08X} {:.1f} m; reserve {:.0f}", from.x, from.y,
				from.z, a_target->GetFormID(), from.GetDistance(aim), Reserve(a_kitten));
			VisualFx::OverlayBurst(from, static_cast<std::uint32_t>(FLP::Emit::Material::Plasma), 0.35f);
		}

		void PulseImpact(const RE::NiPoint3& a_at, const RE::NiPoint3& a_dir)
		{
			const auto plasma = static_cast<std::uint32_t>(FLP::Emit::Material::Plasma);
			VisualFx::OverlayBurst(a_at, plasma, 0.6f);
			(void)FLP::Emit::EmitAt(a_at.x, a_at.y, a_at.z, -a_dir.x, -a_dir.y, -a_dir.z, plasma, 8u, 3.0f, 0.25f);
		}

		// Fly every live pulse one frame: draw it, stop it on cover, damage the first actor it passes through.
		void PulsesTick(float a_seconds)
		{
			if (g_pulses.empty()) {
				return;
			}
			const auto plasma = static_cast<std::uint32_t>(FLP::Emit::Material::Plasma);
			std::vector<RE::Actor*> nearby;
			ForEachNearbyActor(kLaserRange + 10.0f, [&](RE::Actor* a) {
				if (a && !a->IsDead() && !IsKitten(a)) {
					nearby.push_back(a);
				}
			});
			for (auto it = g_pulses.begin(); it != g_pulses.end();) {
				auto&       p = *it;
				const float step = (std::min)(kLaserSpeed * a_seconds, kLaserRange - p.travelled);
				const auto  next = p.pos + p.dir * step;
				bool        done = step <= 0.0f;
				// Actors first: the first one the segment passes within the hit radius of.
				RE::Actor* victim = nullptr;
				float      best = step + 1.0f;
				for (auto* a : nearby) {
					if (a->IsPlayerRef()) {
						continue;   // never the player
					}
					const auto  c = BodyPoint(a, 0.8f);
					const auto  rel = c - p.pos;
					const float along = rel.x * p.dir.x + rel.y * p.dir.y + rel.z * p.dir.z;
					if (along < 0.0f || along > step) {
						continue;
					}
					const auto* root = Root3D(a);
					const float r = kLaserHitRadius + (root ? (std::min)(root->worldBound.radius * 0.5f, 1.5f) : 0.3f);
					if (rel.SqrLength() - along * along <= r * r && along < best) {
						best = along;
						victim = a;
					}
				}
				// Then cover: a pulse stops on the first surface it reaches before any actor.
				auto wall = WorldRay::Cast(p.pos, next);
				if (wall.hit && wall.distance < best) {
					// The "wall" may be a hostile's own collision body (bot run 2026-12-09: 2 of 3 pulses "stopped on
					// cover" 0.3 m short of a creature 1.7 m away). Hit right next to an actor's body = a hit on it.
					for (auto* a : nearby) {
						if (a->IsPlayerRef()) {
							continue;
						}
						const auto* root = Root3D(a);
						const float r = 0.6f + (root ? (std::min)(root->worldBound.radius, 2.0f) : 0.4f);
						if (BodyPoint(a, 0.8f).GetDistance(wall.point) <= r) {
							victim = a;
							best = wall.distance;
							wall.hit = false;
							break;
						}
					}
				}
				if (wall.hit && wall.distance < best) {
					PulseImpact(wall.point, p.dir);
					REX::INFO("[RoboKitten] laser pulse stopped on cover after {:.1f} m", p.travelled + wall.distance);
					done = true;
				} else if (victim) {
					const auto at = p.pos + p.dir * best;
					PulseImpact(at, p.dir);
					Kinetics::ApplyDamage(victim, kLaserDamage);
					REX::INFO("[RoboKitten] laser pulse hit {:08X} after {:.1f} m ({:.0f} damage)", victim->GetFormID(), p.travelled + best, kLaserDamage);
					if (auto* owner = RE::TESForm::LookupByID<RE::Actor>(p.owner)) {
						Kinetics::Track(victim, owner);
					}
					done = true;
				}
				if (!done) {
					(void)FLP::Emit::EmitAt(next.x, next.y, next.z, -p.dir.x, -p.dir.y, -p.dir.z, plasma, 3u, 1.5f, 0.08f);
					VisualFx::Overlay(next, p.dir, plasma, 2u, 1.0f, 0.06f);
					p.pos = next;
					p.travelled += step;
					done = p.travelled >= kLaserRange;
					if (done) {
						REX::INFO("[RoboKitten] laser pulse missed (out of range)");
					}
				}
				it = done ? g_pulses.erase(it) : std::next(it);
			}
		}

		// Debuff from spending reserve (Arc_DAV_KittenDrain 0..1) and the blade's claw bonus, as modifiers this module
		// tracks so it only ever adds or removes its own share.
		void ApplyTailState(Kitten& a_k, RE::Actor* a_kitten)
		{
			static const auto drainH = DAV("Arc_DAV_KittenDrain");
			static const auto speedH = DAV("SpeedMult");
			static const auto clawsH = DAV("UnarmedDamage");
			const float drain = drainH ? std::clamp(SFCF::DynamicAV::Get(a_kitten, drainH), 0.0f, 1.0f) : 0.0f;
			// A released stored charge burns down; it never drains on its own otherwise.
			if (a_k.superDecayAt <= 0.0f) {
				a_k.superDecayAt = g_now;
			}
			if (a_k.superActive) {
				const float left = Supercharge(a_kitten) - kSuperBurn * (g_now - a_k.superDecayAt);
				SetSupercharge(a_kitten, left);
				if (left <= 0.0f) {
					a_k.superActive = false;
					Hud("Kitten: supercharge spent.");
				}
			}
			a_k.superDecayAt = g_now;
			// Leeching or holding a supercharge: the drained power runs into its claws (user 2026-12-09: "it can alter
			// its claws when it's active, it supercharges them"): the boost below, and the charge glow so it shows.
			const bool leeching = a_k.siphonOn && a_k.siphonContact;
			const bool charged = leeching || a_k.superActive;
			if (charged != a_k.clawGlow && !a_k.heldCharge) {   // the pounce charge owns the glow while it is held
				a_k.clawGlow = charged;
				ChargeGlow(a_kitten, charged);
			}
			const float boost = a_k.superActive ? 1.0f : (leeching ? 0.5f : 0.0f);
			if (speedH) {
				const float want = -kSpeedDebuff * drain + kSuperSpeed * boost;
				if (std::abs(want - a_k.appliedSpeed) > 1.0f) {
					const float before = SFCF::DynamicAV::Get(a_kitten, speedH);
					SFCF::DynamicAV::Mod(a_kitten, speedH, want - a_k.appliedSpeed);
					static int logged = 0;
					if (logged < 20) {   // verify plugin-AVIF Mod in game (peer note 2026-12-09)
						++logged;
						REX::INFO("[RoboKitten] SpeedMult {:.1f} -> {:.1f} (base {:.1f}); modifier {:.1f} -> {:.1f}", before,
							SFCF::DynamicAV::Get(a_kitten, speedH), SFCF::DynamicAV::GetBase(a_kitten, speedH), a_k.appliedSpeed, want);
					}
					a_k.appliedSpeed = want;
				}
			}
			if (clawsH) {
				const float base = SFCF::DynamicAV::GetBase(a_kitten, clawsH);
				const float share = (TailKind(a_kitten) == 1 ? kBladeBonus : 0.0f) - kClawDebuff * drain + kSuperClaws * boost;
				const float want = base * share;
				if (std::abs(want - a_k.appliedClaws) > 0.05f) {
					const float before = SFCF::DynamicAV::Get(a_kitten, clawsH);
					SFCF::DynamicAV::Mod(a_kitten, clawsH, want - a_k.appliedClaws);
					static int logged = 0;
					if (logged < 20) {
						++logged;
						REX::INFO("[RoboKitten] UnarmedDamage {:.2f} -> {:.2f} (base {:.2f}); modifier {:.2f} -> {:.2f}", before,
							SFCF::DynamicAV::Get(a_kitten, clawsH), base, a_k.appliedClaws, want);
					}
					a_k.appliedClaws = want;
				}
			}
		}

		void EndTailShot(Kitten& a_k, RE::Actor* a_kitten)
		{
			if (a_k.flaming && a_kitten) {
				DragonBreath::Release(a_kitten);
			}
			a_k.flaming = false;
			a_k.laserLeft = 0;
			a_k.tailShotTarget = 0;
			if (a_k.siphonOn && a_k.siphonDrained > 0.5f) {
				Hud(std::format("Kitten: siphoned {:.0f} power into its reserve.", a_k.siphonDrained));
			}
			a_k.siphonOn = 0;
			a_k.siphonContact = false;
		}

		// Latched siphon, every frame: drain shields first, then robot power; drained power refills the reserve.
		// Lets go when the time is up, the target dies, gets out of reach or out of sight of the tail tip, or has
		// nothing left to drain.
		void SiphonTick(Kitten& a_k, RE::Actor* a_kitten, RE::Actor* a_target, float a_seconds)
		{
			RE::NiPoint3 tip;
			if (!TipPoint(a_kitten, tip)) {
				tip = a_kitten->GetPosition();
			}
			const auto from = BodyPoint(a_target, 0.8f);
			// Plugged in only while it is still on that foe.
			const bool still = (a_k.clinging && a_k.clingMount == a_target->GetFormID()) ||
			                   (a_k.mounted && a_k.mountRef == a_target->GetFormID());
			if (!still || g_now >= a_k.siphonUntil) {
				EndTailShot(a_k, a_kitten);
				return;
			}
			const bool  contact = true;
			const float mul = kLeechRateMul;
			float drained = 0.0f;
			for (const auto& name : g_siphonShields) {
				const auto h = DAV(name.c_str());
				if (!h) {
					continue;
				}
				const float have = SFCF::DynamicAV::Get(a_target, h);
				if (have > 0.0f) {
					const float take = (std::min)(have, kSiphonShieldRate * mul * a_seconds);
					if (SFCF::DynamicAV::Damage(a_target, h, take)) {
						drained += take;
					}
				}
			}
			const bool machine = RaceKeyword(a_target, 0x002702C9) || RaceKeyword(a_target, 0x003C3672);   // robot, turret
			if (drained <= 0.0f && machine) {
				const float take = kSiphonPowerRate * mul * a_seconds;
				Kinetics::ApplyDamage(a_target, take);
				drained += take;
				if (g_now >= a_k.siphonPulseAt) {   // EMP discharge: once a second, twice by contact
					a_k.siphonPulseAt = g_now + (contact ? 0.5f : 1.0f);
					ElectricCharge::TryProc(from, "kitten siphon");
				}
			}
			if (drained <= 0.0f) {
				Hud("Kitten: nothing to leech there (no shield, not a machine).");
				EndTailShot(a_k, a_kitten);
				return;
			}
			GainPower(a_k.holdPower, a_kitten, drained * kSiphonGain);
			a_k.siphonDrained += drained;
			// The drain is visible: energy flows from the target into the tail tip.
			const auto plasma = static_cast<std::uint32_t>(FLP::Emit::Material::Plasma);
			const auto dir = Unit(tip - from);
			const float d = tip.GetDistance(from);
			(void)FLP::Emit::EmitAt(from.x, from.y, from.z, dir.x, dir.y, dir.z, plasma, 4u, d / 0.45f, 0.45f);
		}
	}

	// Per frame per kitten: aim, then fire the ordered laser burst or flamer spray.
	void TailWeaponTick(RE::Actor* a_kitten, RE::Actor* a_player, float a_seconds)
	{
		auto it = g_kittens.find(a_kitten->GetFormID());
		if (it == g_kittens.end()) {
			return;
		}
		auto& k = it->second;
		if (!k.tailShotTarget) {
			return;
		}
		auto* target = RE::TESForm::LookupByID<RE::Actor>(k.tailShotTarget);
		if (!target || target->IsDead() || a_kitten->IsDead() || Dist(a_kitten, target) > kShotRange + 5.0f) {
			EndTailShot(k, a_kitten);
			return;
		}
		if (g_now < k.tailShotAt) {
			return;   // the tail is still swinging round to point
		}
		RE::NiPoint3 tip;
		if (!TipPoint(a_kitten, tip)) {
			tip = a_kitten->GetPosition();
		}
		const auto aim = BodyPoint(target, 0.8f);
		if (PlayerInLine(tip, aim, a_player, tip.GetDistance(aim))) {
			static float warnAt = -100.0f;
			if (g_now - warnAt > 3.0f) {
				warnAt = g_now;
				Hud("Kitten: you're in the line of fire.");
			}
			if (k.flaming) {
				DragonBreath::Release(a_kitten);
				k.flaming = false;
				k.flameUntil = 0.0f;
				EndTailShot(k, a_kitten);
			}
			return;
		}
		if (k.tailShotKind == 2) {
			if (k.laserLeft <= 0) {
				EndTailShot(k, a_kitten);
				return;
			}
			if (g_now >= k.laserNextAt) {
				if (!SpendFromReserve(a_kitten, kLaserCost)) {
					Hud("Kitten: tail reserve drained.");
					EndTailShot(k, a_kitten);
					return;
				}
				FirePulse(a_kitten, target);
				--k.laserLeft;
				k.laserNextAt = g_now + kLaserGap;
			}
		} else if (k.tailShotKind == 4) {
			if (k.siphonOn) {
				if (auto* on = RE::TESForm::LookupByID<RE::Actor>(k.siphonOn); on && !on->IsDead()) {
					SiphonTick(k, a_kitten, on, a_seconds);
				} else {
					EndTailShot(k, a_kitten);
				}
			} else {
				EndTailShot(k, a_kitten);
			}
		} else if (k.tailShotKind == 3) {
			if (!k.flaming) {
				if (Reserve(a_kitten) < kFlameStart) {
					Hud("Kitten: not enough tail reserve to spray.");
					EndTailShot(k, a_kitten);
					return;
				}
				static RE::SpellItem* breath = nullptr;
				if (!breath) {
					breath = SFCF::Forms::ByEditorID<RE::SpellItem>("Arc_Spell_DragonBreath");
				}
				if (!breath || !DragonBreath::Fire(a_kitten, breath)) {
					Hud("Kitten: the flamer tail would not light.");
					EndTailShot(k, a_kitten);
					return;
				}
				k.flaming = true;
				k.flameUntil = g_now + kFlameTime;
				REX::INFO("[RoboKitten] flamer: Dragon Breath lit from the tail at {:08X}; reserve {:.0f}", target->GetFormID(), Reserve(a_kitten));
			} else if (g_now >= k.flameUntil || Reserve(a_kitten) <= 0.5f) {
				EndTailShot(k, a_kitten);
			}
		} else {
			EndTailShot(k, a_kitten);
		}
	}

	bool SpendReserve(RE::Actor* a_kitten, float a_essence)
	{
		return a_kitten && SpendFromReserve(a_kitten, a_essence * kFlameReservePerEssence);
	}

	bool TailMuzzle(RE::Actor* a_kitten, RE::NiPoint3& a_out)
	{
		return a_kitten && TipPoint(a_kitten, a_out);
	}

	bool IsKittenActor(RE::Actor* a_actor) { return IsKittenImpl(a_actor); }

	void PilotOrder(std::uint32_t id, Command command, RE::Actor* foe)
	{
		if (!id || !foe || !IsKittenImpl(Resolve(id))) return;
		SFCF::Bus::Event e;
		e.topic = kTopicCommand;
		e.form = id;
		e.value = static_cast<std::int64_t>(command);
		e.other = foe->GetFormID();
		const auto at=foe->GetPosition();
		e.x=at.x; e.y=at.y; e.z=at.z;
		Emit(std::move(e));
	}

	namespace
	{
		// Far animation (known follower-mod limit: "the game stops animating distant actors, so followers glide").
		// On 1.16.244 that cut is the animation interpolation of actors small on screen ([Animation]
		// bAnimInterpEnable, fAnimInterpScreenSizeThreshold): a boot-high kitten is small on screen after a few metres,
		// so it hits the cut early. [RoboKitten] bKeepAnimating=1 turns the interpolation off for every actor (some CPU
		// cost with many actors about), as the follower mods do. SEH-guarded: the setting list layout is unverified here.
		// Raw walk of the BSSimpleList (head node inline: item, next) so the SEH frame needs no unwinding.
		struct RawNode
		{
			RE::Setting* item;
			RawNode*     next;
		};
		bool KeyIs(const RE::Setting* a_s, const char* a_key)
		{
			const auto k = a_s->GetKey();
			return k.size() == std::strlen(a_key) && std::memcmp(k.data(), a_key, k.size()) == 0;
		}
		RE::Setting* FindIniSetting(RE::INISettingCollection* a_ini, const char* a_key)
		{
			__try {
				const auto* n = reinterpret_cast<const RawNode*>(&a_ini->settings);
				for (int guard = 0; n && guard < 100000; n = n->next, ++guard) {
					if (n->item && KeyIs(n->item, a_key)) {
						return n->item;
					}
				}
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return nullptr;
			}
			return nullptr;
		}
	}

	void ApplyFarAnimation()
	{
		auto* ini = RE::INISettingCollection::GetSingleton();
		auto* s = ini ? FindIniSetting(ini, "bAnimInterpEnable:Animation") : nullptr;
		if (!s || s->GetType() != RE::Setting::Type::kBool) {
			REX::WARN("[RoboKitten] bAnimInterpEnable:Animation not found; distant kittens may glide.");
			return;
		}
		const bool was = s->GetBool();
		if (g_keepAnimating) {
			s->SetBool(false);
		}
		REX::INFO("[RoboKitten] far animation: bAnimInterpEnable was {}, now {} ([RoboKitten] bKeepAnimating={}).", was, s->GetBool(), g_keepAnimating);
	}

	void OnPreLoadGame()
	{
		g_uiBound = false;
		g_lastWorld = 0;
		g_gear = {};            // the loaded save's ledger is applied again by the decide loop
		g_gearVisible.fill(false);
		g_gearApplied.clear();
	}

	bool HoldCharge(std::function<bool(RE::Actor*)> a_fire)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || !a_fire) {
			return false;
		}
		RE::Actor* best = nullptr;
		Kitten*    bestK = nullptr;
		float      bestD = 40.0f;
		for (auto& [id, k] : g_kittens) {
			auto* a = Resolve(id);
			if (!a || a->IsDead() || a->IsDisabled() || k.mode == Mode::kDowned || k.heldCharge) {
				continue;
			}
			const float d = Dist(a, player);
			if (d < bestD) {
				bestD = d;
				best = a;
				bestK = &k;
			}
		}
		if (!best) {
			return false;
		}
		RE::Actor* target = bestK->target ? Resolve(bestK->target) : nullptr;
		if (!target || target->IsDead()) {
			target = AimedActor(player);
		}
		if (!target || target->IsDead()) {
			target = Targeting::NearestHostile(best, 30.0f);
		}
		if (!target) {
			return false;   // nobody to pounce on: cast normally
		}
		StartMission(*bestK, 6, target->GetPosition(), target->GetFormID());
		bestK->heldCharge = std::move(a_fire);
		ChargeGlow(Resolve(bestK->id), true);
		Hud("Familiar Pounce: your kitten carries the charge in.");
		REX::INFO("[RoboKitten] {:08X} carries a Familiar Pounce charge toward {:08X}.", bestK->id, target->GetFormID());
		return true;
	}

	RE::Actor* RelayCaster()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return nullptr;
		}
		constexpr float kRelayRange = 40.0f;
		RE::Actor* best = nullptr;
		Kitten*    bestK = nullptr;
		float      bestD = kRelayRange;
		for (auto& [id, k] : g_kittens) {
			auto* a = Resolve(id);
			if (!a || a->IsDead() || a->IsDisabled() || k.mode == Mode::kDowned || HealthFraction(a) <= 0.0f) {
				continue;
			}
			const float d = Dist(a, player);
			if (d < bestD) {
				bestD = d;
				best = a;
				bestK = &k;
			}
		}
		if (!best) {
			return nullptr;
		}
		// Face its target: the brain's current target, else what the player aims at.
		RE::Actor* target = bestK->target ? Resolve(bestK->target) : nullptr;
		if (!target || target->IsDead()) {
			target = AimedActor(player);
		}
		if (target && target != best) {
			const auto from = best->GetPosition();
			const auto to = target->GetPosition();
			best->data.angle.z = std::atan2(to.x - from.x, to.y - from.y);
			if (Targeting::CombatTarget(best) != target) {
				Call("Attack", best, target);   // the spell picks the kitten's combat target (or its nearest hostile)
			}
		}
		Publish(kTopicMission, bestK->id, target ? target->GetFormID() : 0, 6);   // relayed a spell
		static int logged = 0;
		if (logged < 12) {
			++logged;
			REX::INFO("[RoboKitten] Familiar Relay: {:08X} carries the branch at {:08X}.", bestK->id, target ? target->GetFormID() : 0);
		}
		return best;
	}

	void RegisterPapyrus()
	{
		if (g_papyrusBound) {
			return;
		}
		auto* vm = VM();
		if (!vm) {
			return;
		}
		vm->BindNativeMethod("arc_kittenremote_native", "Choose", &NativeChoose, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "SavePacked", &NativeSavePacked, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "ClearPacked", &NativeClearPacked, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "NearestKitten", &NativeNearestKitten, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GetPackedMark", &NativeGetPackedMark, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "SavePackedGrowth", &NativeSavePackedGrowth, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "Rename", &NativeRename, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "TestVoice", &NativeTestVoice, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "TestTailReady", &NativeTestTailReady, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "DockKitten", &NativeDockKitten, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "DockOf", &NativeDockOf, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "DockStatus", &NativeDockStatus, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "FormByEditorID", &NativeFormByEditorID, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearBegin", &NativeGearBegin, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearAdd", &NativeGearAdd, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearAddEffect", &NativeGearAddEffect, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearAddHull", &NativeGearAddHull, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearGet", &NativeGearGet, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearCommit", &NativeGearCommit, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearModText", &NativeGearModText, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearTotalText", &NativeGearTotalText, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearFamilyCount", &NativeGearFamilyCount, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearFamilyName", &NativeGearFamilyName, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearOptionCount", &NativeGearOptionCount, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearOptionField", &NativeGearOptionField, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearCostCount", &NativeGearCostCount, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearCostForm", &NativeGearCostForm, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearCostAmount", &NativeGearCostAmount, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "GearCostName", &NativeGearCostName, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "IsPackedPending", &NativeIsPackedPending, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "ReportSeen", &NativeReportSeen, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "ReportDisarm", &NativeReportDisarm, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "IsSpotTaken", &NativeIsSpotTaken, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "ReportSpot", &NativeReportSpot, std::nullopt, false);
		vm->BindNativeMethod("arc_kittenremote_native", "ReportSpotUse", &NativeReportSpotUse, std::nullopt, false);
		g_papyrusBound = true;
		REX::INFO("[RoboKitten] Kitten Remote native bound.");
	}

	void Init()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		g_handBackEnabled = ini.GetBool("RoboKitten", "bUnityHandBack", true);
		g_catchUp = ini.GetBool("RoboKitten", "bCatchUp", true);
		g_barks = ini.GetBool("RoboKitten", "bBarks", true);
		g_steerGait = ini.GetBool("RoboKitten", "bSteerGait", false);
		g_sightDebug = ini.GetBool("RoboKitten", "bSightDebug", false);
		g_selfRepairFast = ini.GetFloat("RoboKitten", "fSelfRepairFast", g_selfRepairFast);
		g_selfRepairSlow = ini.GetFloat("RoboKitten", "fSelfRepairSlow", g_selfRepairSlow);
		g_selfRepairReserveCost = ini.GetFloat("RoboKitten", "fSelfRepairReserveCost", g_selfRepairReserveCost);
		g_tailAimDebug = ini.GetBool("RoboKitten", "bTailAimDebug", false);
		g_tailAimCombat = ini.GetBool("RoboKitten", "bTailAimCombat", false);
		g_hearingAlerts = ini.GetBool("RoboKitten", "bHearingAlerts", true);
		g_stealthGlowOff = ini.GetBool("RoboKitten", "bStealthGlowOff", true);
		g_whiskers = ini.GetBool("RoboKitten", "bWhiskers", true);
		g_whiskerDebug = ini.GetBool("RoboKitten", "bWhiskerDebug", false);
		g_routes = ini.GetBool("RoboKitten", "bThreatRoutes", true);
		{
			// Shield actor values the siphon tail drains (other mods' personal shields), comma-separated EditorIDs.
			const auto list = ini.GetString("RoboKitten", "sSiphonShields", "");
			std::size_t start = 0;
			while (start <= list.size()) {
				const auto comma = list.find(',', start);
				auto       tok = list.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
				while (!tok.empty() && tok.front() == ' ') tok.erase(tok.begin());
				while (!tok.empty() && tok.back() == ' ') tok.pop_back();
				if (!tok.empty()) {
					g_siphonShields.push_back(tok);
				}
				if (comma == std::string::npos) {
					break;
				}
				start = comma + 1;
			}
			REX::INFO("[RoboKitten] siphon tail drains {} shield value(s) from other mods.", g_siphonShields.size());
		}
		g_chargeShader = static_cast<std::uint32_t>(ini.GetInt("RoboKitten", "iChargeShader", 0x00141504));
        g_wallJumpClips=ini.GetBool("RoboKitten","bShieldWallJumpClips",false);
		g_keepAnimating = ini.GetBool("RoboKitten", "bKeepAnimating", false);   // FollowerFixes.dll owns this now
		if (auto* source = RE::TESEquipEvent::GetEventSource()) {
			source->RegisterSink(&g_remoteSink);
		} else {
			REX::WARN("[RoboKitten] TESEquipEvent source missing: the Kitten Remote will not open.");
		}
		g_useBus = SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetBool("RoboKitten", "bUseBus", true);
		if (g_useBus) {
			g_cmdSub = SFCF::Bus::Subscribe(kTopicCommand, &OnCommand);
			g_soundSub = SFCF::Bus::Subscribe(kTopicState, &OnState);
			g_soundOpening = SFCF::Bus::Subscribe(kTopicOpening, &OnOpening);
			g_soundTaunt = SFCF::Bus::Subscribe(kTopicTaunt, &OnTaunt);
			g_soundHit = SFCF::Bus::Subscribe(kTopicHit, &OnHitSound);
			g_soundMission = SFCF::Bus::Subscribe(kTopicMission, &OnMission);
		}
		REX::INFO("[RoboKitten] events via {}.", g_useBus ? "the event bus" : "a direct queue (bUseBus=0)");
		LoadPrefs();
		if (auto* deaths = RE::TESDeathEvent::GetEventSource()) {
			deaths->RegisterSink(&g_deathSink);
		} else {
			REX::WARN("[RoboKitten] TESDeathEvent source missing: no kill experience.");
		}
		if (auto* uses = RE::TESActivateEvent::GetEventSource()) {
			uses->RegisterSink(&g_activateSink);
		} else {
			REX::WARN("[RoboKitten] TESActivateEvent source missing: a wreck is repaired / salvaged at the dock only.");
		}
		if (auto* hits = RE::TESHitEvent::GetEventSource()) {
			hits->RegisterSink(&g_hitSink);
		} else {
			REX::WARN("[RoboKitten] TESHitEvent source missing: no hit reactions.");
		}
		REX::INFO("[RoboKitten] brain ready (ladder every {} s; actuators in {}.pex).", kDecide, kScript);
	}

	void Update(float a_seconds)
	{
		g_now += a_seconds;
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return;
		}
		if (!g_uiBound && VM()) {   // once per session (new game or load): OSF UI forgets registrations
			g_uiBound = true;
			if (!CallIn(kUiScript, "BindUi")) {
				REX::INFO("[RoboKitten] command wheel not bound ({}.pex or OSF UI missing); the remote uses the message box.", kUiScript);
			}
		}
		if (!g_farAnimDone) {
			g_farAnimDone = true;
			ApplyFarAnimation();
		}
		SFCF_TICK(CheckUnity(a_seconds));
		SFCF_TICK(PulsesTick(a_seconds));   // tail laser pulses in flight
		SFCF_TICK(HearingTick(player, a_seconds));
		SFCF_TICK(WhiskerTick(player, a_seconds));
		if (player->GetPosition().GetDistance(g_playerStillAt) > 0.4f) {   // perching waits for a still player
			g_playerStillAt = player->GetPosition();
			g_playerStillSince = g_now;
		}
		g_scanTimer += a_seconds;
		if (g_scanTimer >= kScan) {
			g_scanTimer = 0.0f;
			const auto ScanNearbyKittens = [&]() {
				static int diag = 0;
				int        visited = 0;
				ForEachNearbyActor(120.0f, [&](RE::Actor* a_actor) {
					++visited;
					if (!a_actor) {
						return;
					}
					// Every actor the scan meets for the first time, with what decides "kitten" (2026-12-07: spawned kittens
					// were never recognised; this shows whether the scan sees them at all).
					static std::unordered_set<std::uint32_t> met;
					if (met.size() < 60 && met.insert(a_actor->GetFormID()).second) {
						const auto base = a_actor->GetBaseObject();
						REX::INFO("[RoboKitten] scan meets {:08X} base {:08X} '{}' race {:08X} '{}' -> kitten {} (dead {}, health {:.2f})",
							a_actor->GetFormID(), base ? base->GetFormID() : 0,
							base ? SFCF::EditorIDIndex::EditorIDOf(base->GetFormID()) : std::string_view{},
							a_actor->race ? a_actor->race->GetFormID() : 0,
							a_actor->race ? SFCF::EditorIDIndex::EditorIDOf(a_actor->race->GetFormID()) : std::string_view{},
							IsKitten(a_actor), a_actor->IsDead(), HealthFraction(a_actor));
					}
					if (!g_kittens.contains(a_actor->GetFormID()) && IsKitten(a_actor)) {
						g_kittens[a_actor->GetFormID()].id = a_actor->GetFormID();
					}
				});
				if (diag < 6) {
					++diag;
					REX::INFO("[RoboKitten] scan {}: {} actor(s) near the player (cell scan), {} kitten(s) known; index has race: {}",
						diag, visited, g_kittens.size(), SFCF::EditorIDIndex::Find(kRace) != nullptr);
				}
			};
			SFCF_TICK(ScanNearbyKittens());
		}
		SFCF_TICK(DrainHits());
		SFCF_TICK(DrainDeaths());
		DrainWreckUse();
		if (!g_useBus) {
			DrainDirect();
		}
		if (g_scanTimer == 0.0f) {
			SFCF_TICK(CheckWorld(player));
		}
		for (auto& [id, k] : g_kittens) {
			if (auto* kitten = Resolve(id); kitten && !kitten->IsDeleted() && !kitten->IsDisabled()) {
				if (k.steerSample || k.drawSample || k.moving || k.observedSpeed > 0.08f) SampleTravelPose(k, kitten);
				SFCF_TICK(CheckSteerHandoff(k, kitten));
				if (k.riding && !kitten->IsDead()) {
					SFCF_TICK(RideTick(k, kitten, player));
				} else if (!kitten->IsDead() && !k.clingMount && SwimTick(k, kitten, player, a_seconds)) {
					// swimming: floats and paddles (no steering, no hops)
				} else if (k.clingMount && !k.hopping && !kitten->IsDead()) {
					k.clinging = true;
					ClingTick(k, kitten);
				} else if (k.mountRef && k.mounted && !k.hopping && !kitten->IsDead()) {
					SFCF_TICK(MountTick(k, kitten));
				} else if (k.dockRef && k.docked && !k.hopping && !kitten->IsDead()) {
					SFCF_TICK(DockTick(k, kitten, a_seconds));
				} else if (k.trick == 1 && g_now < k.trickUntil && !kitten->IsDead()) {
					kitten->data.angle.z += 6.2831853f * 1.5f * a_seconds;   // chase its tail
				} else {
					SFCF_TICK(SteerTick(k, kitten, a_seconds));
				}
				if (k.ownsMovementBlock && (!k.steerSample || k.hopping || !k.noNav)) {
					ReleaseSteerBlock(k, kitten);
				}
				SFCF_TICK(ApplyStance(k, kitten));
				SFCF_TICK(FootstepTick(k, kitten));
				SFCF_TICK(VoiceTick(k, kitten));
				SFCF_TICK(TailReadyTick(k, kitten));
				SFCF_TICK(PullbackTrace(k, kitten, a_seconds));
				SFCF_TICK(TailWeaponTick(kitten, player, a_seconds));
				if (k.tailShotTarget || g_tailAimDebug || g_tailAimCombat || k.tailTrackingID)
					SFCF_TICK(UpdateTailDirection(k, kitten, player));
			}
		}
		g_decideTimer += a_seconds;
		if (g_decideTimer < kDecide || g_kittens.empty()) {
			return;
		}
		g_decideTimer = 0.0f;
		for (auto it = g_kittens.begin(); it != g_kittens.end();) {
			auto* kitten = Resolve(it->first);
			if (!kitten || kitten->IsDeleted() || kitten->IsDisabled()) {
				ReleaseSteerBlock(it->second, kitten);
				it = g_kittens.erase(it);
				continue;
			}
			it->second.wantFollow = false;
			if (Possess::pilot!=it->first || it->second.mission || it->second.tauntTarget || it->second.clinging) {
				SFCF_TICK(Decide(it->second, kitten, player));
			}
			{
				// Own follow package on only while a befriended kitten's ladder chose to follow (2026-12-09).
				const int on = (it->second.befriended && it->second.wantFollow) ? 1 : 0;
				if (on != it->second.followOn) {
					it->second.followOn = on;
					Call("SetFollow", kitten, on == 1);
					static int logged = 0;
					if (logged < 30) {
						++logged;
						REX::INFO("[RoboKitten] {:08X} follow package {}", it->first, on ? "on" : "off");
					}
				}
			}
			SFCF_TICK(ApplyPlatingSkin(kitten, Sneaks(it->second)));
			if (it->second.befriended) SFCF_TICK(ApplyGearArt(kitten, it->second));
			SFCF_TICK(ApplyTailState(it->second, kitten));
			// Equipment (2026-12-11): once per kitten per session / load, re-apply the gear ledger (arc_kittengear tracks the
			// actor-value part as deltas, so this never adds twice). Only the player's own (befriended) kitten.
			if (it->second.befriended && g_gearApplied.insert(it->first).second) {
				CallIn("arc_kittengear", "ApplyGear", kitten);
			}
			if (g_sightDebug) {   // [RoboKitten] bSightDebug: head/tail sight to nearby actors, every 3 s, first 60 lines
				static float nextSight = 0.0f;
				static int   sightLines = 0;
				if (g_now >= nextSight && sightLines < 60) {
					nextSight = g_now + 3.0f;
					auto* tip = FindNode(Root3D(kitten), "Sensor_TailTip");
					ForEachNearbyActor(15.0f, [&](RE::Actor* a) {
						if (!a || a == kitten || a->IsDead() || IsKitten(a) || sightLines >= 60 || Dist(a, kitten) > 15.0f) {
							return;
						}
						++sightLines;
						float hh = -1.0f, th = -1.0f;
						const auto s = SightOf(kitten, a, &hh, &th);
						REX::INFO("[RoboKitten] sight: {:08X} -> {:08X} at {:.1f} m: head {} (hit at {:.2f} m), tail {} (hit at {:.2f} m){}",
							it->first, a->GetFormID(), Dist(a, kitten), (s & kSightHead) ? "sees" : "blocked", hh,
							(s & kSightTail) ? "sees" : "blocked", th, tip ? "" : " (no Sensor_TailTip node)");
					});
				}
			}
			SFCF_TICK(CheckProgress(it->second, kitten));
			{   // animation diagnostics (2026-12-07): graph state + position every 3 s, first 40 lines
				static float nextAnimDiag = 0.0f;
				static int   animLines = 0;
				if (g_now >= nextAnimDiag && animLines < 40) {
					nextAnimDiag = g_now + 3.0f;
					++animLines;
					const auto p = kitten->GetPosition();
					REX::INFO("[RoboKitten] anim: {:08X} mode {} at ({:.2f}, {:.2f}, {:.2f}) moving {} steering {}; {}", it->first,
						static_cast<int>(it->second.mode), p.x, p.y, p.z, it->second.moving, it->second.noNav, GraphProbe(kitten));
				}
			}
			if (g_now >= g_idleBarkAt && (it->second.mode == Mode::kFollow || it->second.mode == Mode::kPerch || it->second.mode == Mode::kWait)) {
				g_idleBarkAt = g_now + 180.0f + static_cast<float>(std::rand() % 240);
				static constexpr const char* kIdle[]{ "Scanning. Zero threats. One human. Acceptable.",
					"Servo temperature nominal. Mood: superior.", "I could nap. I will not. Probably.",
					"Your stride is inefficient. I adapt.", "Requesting head scratches. Priority: medium." };
				Bark(kIdle, 50);
			} else if (it->second.inFight && HealthFraction(player) < 0.25f) {
				static constexpr const char* kPlayerHurt[]{ "Your vitals are concerning. I am... concerned.",
					"Human integrity low. Recommend not dying.", "Stim. Now. Please." };
				Bark(kPlayerHurt, 25);
			}
			SFCF_TICK(CatchUp(it->second, kitten, player));
			++it;
		}
	}
}
