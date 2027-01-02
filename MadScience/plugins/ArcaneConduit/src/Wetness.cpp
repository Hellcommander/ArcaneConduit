#include "Wetness.h"

#include "Essence.h"
#include "Kinetics.h"
#include "VmBridge.h"
#include "MorphDrive.h"
#include "SegmentRegistry.h"
#include "RE/A/ActorValues.h"
#include "RE/S/SpellItem.h"
#include "MaterialFx.h"
#include "PlanetContext.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "WaveField.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "OccupancyVolume.h"
#include "ParticleSim.h"

#include "Util/Ini.h"
#include "Util/TickProfile.h"

#include "REX/LOG.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/Sky.h"
#include "RE/T/TES.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

// Labelled TickProfile timer for statements with commas (SFCF_TICK takes one
// macro argument). Added 2026-12-07 to find which Wetness step froze the game
// for 3.3 s after a large spill (bolt_stages_20261207-014928).
#define WET_TICK(label, ...)                                          	do {                                                              		static ::SFCF::TickProfile::Slot wetSlot_{ "Wetness: " label }; 		const auto wetT0_ = ::SFCF::TickProfile::Now();               		__VA_ARGS__;                                                  		wetSlot_.Add(::SFCF::TickProfile::Now() - wetT0_);            	} while (0)

namespace ARC::Wetness
{
	namespace
	{
		enum class Stage : std::uint8_t
		{
			Dry = 0,
			Wet,
			Drip,
			DryOut
		};

		struct Coat
		{
			RE::TESFormID id{ 0 };
			std::uint32_t mat{ 0 };
			float         amount{ 0 };
			float         feet{ 0 };
			float         body{ 0 };
			float         head{ 0 };
			Stage         stage{ Stage::Dry };
			bool          inVolume{ false };
			float         pulse{ 0 };
			float         walked{ 0 };
			float         heatPulse{ 0 };
			float         steam{ 0 };
			RE::NiPoint3  last{};
			bool          haveLast{ false };
			bool          ownPuddle{ false };   // player stands in a puddle of the coat's own liquid
			float         soakBackoff{ 0 };     // seconds until the next body soak may run
			std::uint8_t  slowSoaks{ 0 };       // body soaks that blew the time budget
		};

		// A body soak (MaterialFx::Soak: mesh morph, limb damage, detach) must stay
		// far under a frame. One that runs longer backs off; after kMaxSlowSoaks
		// slow calls that actor gets no more body soaks until its coat dries.
		constexpr double       kSlowSoakMs = 2.0;
		constexpr float        kSlowSoakBackoff = 20.0f;
		constexpr std::uint8_t kMaxSlowSoaks = 3;

		bool  g_enabled{ true };
		float g_soakRate{ 1.35f };
		float g_dryRate{ 0.22f };
		float g_heatDry{ 1.80f };
		float g_dripThreshold{ 0.18f };
		float g_footprintWet{ 0.28f };
		float g_fireMul{ 0.45f };
		float g_shockMul{ 1.55f };
		float g_rainMul{ 1.0f };

		std::vector<Coat> g_coats;

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool ok = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					const auto a = static_cast<unsigned char>(a_hay[i + j]);
					const auto b = static_cast<unsigned char>(a_needle[j]);
					if (std::tolower(a) != std::tolower(b)) {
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

		[[nodiscard]] std::uint32_t WaterMat() noexcept
		{
			if (const auto bound = WaveField::BoundMaterial()) {
				return bound;
			}
			return static_cast<std::uint32_t>(FLP::Emit::Material::Water);
		}

		[[nodiscard]] float SkyWeatherLive()
		{
			// Sky+0x4E1 is the live-weather flag (ID 69258). windSpeed at 0xEC4
			// is already proven, so 0x4E1 is inside the same object.
			constexpr std::size_t kLive = 0x4E1;
			if (auto* tes = RE::TES::GetSingleton()) {
				if (tes->sky) {
					const auto* bytes = reinterpret_cast<const std::uint8_t*>(tes->sky);
					return bytes[kLive] != 0 ? 1.0f : 0.0f;
				}
			}
			return -1.0f;
		}

		[[nodiscard]] float WindSpeed()
		{
			if (auto* tes = RE::TES::GetSingleton()) {
				if (tes->sky) {
					return std::max(0.0f, tes->sky->windSpeed);
				}
			}
			return 0.0f;
		}

		[[nodiscard]] bool Outdoors(RE::Actor* a_actor)
		{
			if (!a_actor || !a_actor->parentCell) {
				return false;
			}
			return a_actor->parentCell->IsExterior();
		}

		[[nodiscard]] Zone DepthZone(const RE::NiPoint3& a_pos, bool a_inWater)
		{
			if (!a_inWater) {
				return Zone::Body;
			}
			if (WaveField::Active() && a_pos.z > WaveField::PlaneZ() - 0.8f) {
				return Zone::Feet;
			}
			return Zone::All;
		}

		[[nodiscard]] Coat* Find(RE::TESFormID a_id)
		{
			for (auto& c : g_coats) {
				if (c.id == a_id) {
					return &c;
				}
			}
			return nullptr;
		}

		[[nodiscard]] Coat& Ensure(RE::Actor* a_actor, std::uint32_t a_mat)
		{
			const auto id = a_actor->GetFormID();
			if (auto* c = Find(id)) {
				if (a_mat != 0) {
					c->mat = a_mat;
				}
				return *c;
			}
			if (g_coats.size() >= 12) {
				g_coats.erase(g_coats.begin());
			}
			Coat c;
			c.id = id;
			c.mat = a_mat;
			c.last = a_actor->GetPosition();
			c.haveLast = true;
			g_coats.push_back(c);
			return g_coats.back();
		}

		[[nodiscard]] float SoakMul(std::uint32_t a_mat)
		{
			if (a_mat == 0) {
				return 1.0f;
			}
			const auto& d = FLP::Catalog::Get(a_mat);
			if (d.solid || d.granular) {
				return 0.15f;
			}
			if (d.gas) {
				return 0.35f;
			}
			return std::clamp(0.55f + d.density * 0.45f, 0.35f, 1.6f);
		}

		[[nodiscard]] float ClingMul(std::uint32_t a_mat)
		{
			if (a_mat == 0) {
				return 1.0f;
			}
			const auto& d = FLP::Catalog::Get(a_mat);
			return 1.0f + std::clamp(d.viscosity, 0.0f, 1.0f) * 1.4f;
		}

		// Molten rock / metal burns, it does not soak in as a wet coat.
		[[nodiscard]] bool Soaks(std::int32_t a_mat)
		{
			if (a_mat < 0 || !FLP::Catalog::IsLiquid(static_cast<std::uint32_t>(a_mat))) {
				return false;
			}
			const auto& d = FLP::Catalog::Get(static_cast<std::uint32_t>(a_mat));
			return !(d.meltC >= 500.0f && d.meltC < FLP::Catalog::kNoTemp);
		}

		[[nodiscard]] bool NearHeat(const RE::NiPoint3& a_pos)
		{
			const auto s = FLP::Particles::At(a_pos.x, a_pos.y, a_pos.z);
			if (s.material < 0) {
				return false;
			}
			const auto  mat = static_cast<std::uint32_t>(s.material);
			const auto& d = FLP::Catalog::Get(mat);
			if (d.igniteC < FLP::Catalog::kNoTemp) {
				return true;
			}
			return (FLP::Catalog::DamageMask(mat) & FLP::Catalog::Dmg::Fire) != 0;
		}

		[[nodiscard]] std::uint32_t ContactMat(const RE::NiPoint3& a_pos, std::uint32_t a_fallback)
		{
			if (const auto g = WaveField::GrainAt(a_pos.x, a_pos.y)) {
				return g;
			}
			if (const auto b = WaveField::BoundMaterial()) {
				return b;
			}
			const auto s = FLP::Particles::At(a_pos.x, a_pos.y, a_pos.z);
			if (s.material >= 0 && FLP::Catalog::IsLiquid(static_cast<std::uint32_t>(s.material))) {
				return static_cast<std::uint32_t>(s.material);
			}
			return a_fallback;
		}

		void SyncAmount(Coat& a_coat)
		{
			a_coat.amount = std::max({ a_coat.feet, a_coat.body, a_coat.head });
		}

		void AddZone(Coat& a_coat, Zone a_zone, float a_add)
		{
			const float add = std::max(0.0f, a_add);
			if (a_zone == Zone::All || a_zone == Zone::Feet) {
				a_coat.feet = std::clamp(a_coat.feet + add, 0.0f, 1.0f);
			}
			if (a_zone == Zone::All || a_zone == Zone::Body) {
				a_coat.body = std::clamp(a_coat.body + add, 0.0f, 1.0f);
			}
			if (a_zone == Zone::All || a_zone == Zone::Head) {
				a_coat.head = std::clamp(a_coat.head + add, 0.0f, 1.0f);
			}
			SyncAmount(a_coat);
		}

		void DrainDown(Coat& a_coat, float a_seconds)
		{
			const float flow = 0.40f * a_seconds;
			if (a_coat.head > a_coat.body) {
				const float m = std::min(a_coat.head - a_coat.body, flow);
				a_coat.head -= m;
				a_coat.body += m;
			}
			if (a_coat.body > a_coat.feet) {
				const float m = std::min(a_coat.body - a_coat.feet, flow);
				a_coat.body -= m;
				a_coat.feet += m;
			}
			SyncAmount(a_coat);
		}

		// Only liquids that hurt (damage mask) or cling and pull things off
		// (WantsDetach) act on the body mesh. A plain wet coat (water, urine,
		// blood...) just makes the actor wet: no morph, no limb damage.
		// 2026-12-07: an SFMAG stress leak coated the player in urine and every
		// pulse ran the full morph pipeline on the player's 3D, 2.4 s per call.
		[[nodiscard]] bool SoakActsOnBody(std::uint32_t a_mat)
		{
			// Impact / blunt / metal are the splash and shrapnel bits nearly every
			// liquid carries (urine and water have Impact): they do not count.
			namespace Dmg = FLP::Catalog::Dmg;
			constexpr std::uint32_t kSplashOnly = Dmg::Impact | Dmg::Blunt | Dmg::Metal;
			return (FLP::Catalog::DamageMask(a_mat) & ~kSplashOnly) != 0 || MaterialFx::WantsDetach(a_mat);
		}

		void PulseSoak(Coat& a_coat, RE::Actor* a_actor, float a_seconds)
		{
			a_coat.pulse += a_seconds;
			if (a_coat.soakBackoff > 0.0f) {
				a_coat.soakBackoff = std::max(0.0f, a_coat.soakBackoff - a_seconds);
			}
			if (a_coat.pulse < 0.45f || a_coat.mat == 0 || a_coat.amount < 0.08f) {
				return;
			}
			a_coat.pulse = 0.0f;
			if (a_coat.soakBackoff > 0.0f || a_coat.slowSoaks >= kMaxSlowSoaks || !SoakActsOnBody(a_coat.mat)) {
				return;
			}
			const auto t0 = std::chrono::steady_clock::now();
			WET_TICK("MaterialFx::Soak (React, MorphTo, DamageAtAs, Detach)",
				MaterialFx::Soak(a_actor, a_coat.mat, 6.0f * a_coat.amount, MaterialFx::WantsDetach(a_coat.mat)));
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
			if (ms > kSlowSoakMs) {
				++a_coat.slowSoaks;
				a_coat.soakBackoff = kSlowSoakBackoff;
				REX::WARN(
					"[Wetness] body soak on {:08X} (mat {}) took {:.1f} ms; {}.",
					a_coat.id, a_coat.mat, ms,
					a_coat.slowSoaks >= kMaxSlowSoaks ? "no more body soaks for this coat" : "backing off 20 s");
			}
		}

		void Shed(Coat& a_coat, RE::Actor* a_actor, float a_seconds)
		{
			if (a_coat.mat == 0 || a_coat.feet < g_dripThreshold) {
				return;
			}
			// Dripping into the puddle you stand in re-wets your own feet next
			// frame: the coat never dried and the puddle grew by ~100 particles a
			// second (24 -> 2200 in a minute on 2026-12-07). The puddle is
			// already there, so skip the drip until the actor steps out of it.
			if (a_coat.ownPuddle) {
				return;
			}
			const auto pos = a_actor->GetPosition();
			const float lose = std::min(a_coat.feet, 0.12f * a_seconds * 8.0f);
			a_coat.feet = std::max(0.0f, a_coat.feet - lose);
			SyncAmount(a_coat);
			WET_TICK("Shed: WaveField::Ingest", WaveField::Ingest(pos.x, pos.y, a_coat.mat, lose * 2.5f));
			WET_TICK("Shed: SurfaceFlow::Seed", SurfaceFlow::Seed(a_actor, pos, a_coat.mat, lose * 1.4f));
			const bool fromHead = a_coat.head >= 0.40f;
			WET_TICK("Shed: Emit::StreamFromActor", (void)FLP::Emit::StreamFromActor(a_actor, a_coat.mat, 3u, 0.45f, !fromHead, 0.40f));
		}

		void Footprint(Coat& a_coat, RE::Actor* a_actor)
		{
			if (a_coat.inVolume || a_coat.feet < g_footprintWet || a_coat.mat == 0) {
				a_coat.walked = 0;
				return;
			}
			if (a_coat.walked < 0.75f) {  // metres per footprint
				return;
			}
			a_coat.walked = 0;
			const auto pos = a_actor->GetPosition();
			SurfaceFlow::Seed(a_actor, pos, a_coat.mat, 0.28f);
			WaveField::Ingest(pos.x, pos.y, a_coat.mat, 0.35f);
			WET_TICK("Footprint: MaterialFx::HitWorld", MaterialFx::HitWorld(pos, a_coat.mat, 28.0f, 4.0f * a_coat.amount));
			(void)FLP::Emit::SplashAt(pos.x, pos.y, pos.z, a_coat.mat, 2u, 0.22f, 0.35f);
		}

		// Independent of the visible coat. One actor may stand in mixed
		// liquid, receive a splash and touch the same material at the waist.
		struct Exposure
		{
			RE::TESFormID id;
			std::uint32_t mat;
			float remaining{ 0 };
			float cooldown{ 0 };
			float elapsed{ 0 };
			bool touched{ false };
		};
		std::vector<Exposure> g_exposures;
		float g_objectClock{ 0 };
		std::size_t g_objectCursor{ 0 };

		void Touch(RE::Actor* actor, std::uint32_t mat)
		{
			if (mat >= FLP::Catalog::kMaxSlots) { return; }
			const auto& effect = FLP::Catalog::Get(mat).contact;
			if (effect.healthPerSecond == 0.0f && effect.spell.empty()) { return; }
			const auto id = actor->GetFormID();
			for (auto& e : g_exposures) {
				if (e.id == id && e.mat == mat) {
					e.touched = true;
					return;
				}
			}
			if (g_exposures.size() < 256) {
				g_exposures.push_back({ id, mat, 0, 0, 0, true });
			}
		}

		void SampleContact(RE::Actor* actor, const FLP::Particles::Sample& sample)
		{
			if (sample.count && sample.material >= 0) {
				Touch(actor, static_cast<std::uint32_t>(sample.material));
			}
		}

		void ApplyContacts(float dt)
		{
			struct Pulse { RE::TESFormID id; std::uint32_t mat; float hp; bool cast; };
			std::vector<Pulse> pulses;
			for (auto& e : g_exposures) {
				const auto& effect = FLP::Catalog::Get(e.mat).contact;
				e.cooldown = std::max(0.0f, e.cooldown - dt);
				const float active = e.touched ? dt : std::min(dt, e.remaining);
				e.remaining = e.touched ? effect.linger : std::max(0.0f, e.remaining - dt);
				e.elapsed += active;
				const bool cast = active > 0 && e.cooldown <= 0 && !effect.spell.empty();
				if (cast) { e.cooldown = effect.interval; }
				// Spell timing must never reset a partial health dose.
				const bool dose = e.elapsed >= 0.25f || (!e.touched && e.remaining <= 0 && e.elapsed > 0);
				if (cast || dose) {
					pulses.push_back({ e.id, e.mat, dose ? e.elapsed * effect.healthPerSecond : 0.0f, cast });
					if (dose) { e.elapsed = 0; }
				}
				e.touched = false;
			}
			std::erase_if(g_exposures, [](const Exposure& e) {
				return e.remaining <= 0 && e.cooldown <= 0 && e.elapsed <= 0;
			});
			// Callbacks may enqueue another splash. Finish iterating first.
			for (const auto& pulse : pulses) {
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(pulse.id);
				if (!actor || actor->IsDead()) { continue; }
				if (pulse.hp < 0) {
					Kinetics::ApplyDamage(actor, -pulse.hp);
				} else if (pulse.hp > 0) {
					if (const auto av = RE::ActorValue::GetSingleton(); av && av->health) {
						actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, pulse.hp);
					}
				}
				if (pulse.cast && !actor->IsDead()) {
					const auto name = FLP::Catalog::Get(pulse.mat).contact.spell;
					auto* spell = RE::TESForm::LookupByEditorID<RE::SpellItem>(RE::BSFixedString{ name.c_str() });
					if (spell && Targeting::IsSelfSpell(spell)) {
						(void)VmBridge::CastSpell(actor, spell, actor);
					}
				}
			}
		}

		void ContactObjects(RE::Actor* player, float dt)
		{
			g_objectClock += dt;
			if (g_objectClock < 0.5f) { return; }
			g_objectClock = 0;
			if (!player->parentCell || !FLP::Particles::LiveCount()) { return; }
			const auto ids = FLP::Seg::KnownIDs();
			const auto pos = player->GetPosition();
			unsigned acted = 0;
			for (std::size_t i = 0; i < ids.size() && i < 32 && acted < 4; ++i) {
				const auto id = ids[g_objectCursor++ % ids.size()];
				auto* form = RE::TESForm::LookupByID(id);
				auto* ref = form ? form->As<RE::TESObjectREFR>() : nullptr;
				if (!ref || ref->As<RE::Actor>() || ref->parentCell != player->parentCell) { continue; }
				const auto p = ref->GetPosition();
				if (p.GetDistance(pos) > 25.0f) { continue; }
				const auto sample = FLP::Particles::At(p.x, p.y, p.z);
				if (!sample.count || sample.material < 0) { continue; }
				const auto mat = static_cast<std::uint32_t>(sample.material);
				if (!FLP::Catalog::Get(mat).contact.reactObjects) { continue; }
				(void)FLP::Morph::React(ref, mat, FLP::Morph::MeshMaterial(ref));
				++acted;
			}
		}

		void Restage(Coat& a_coat)
		{
			if (a_coat.inVolume || a_coat.amount >= 0.55f) {
				a_coat.stage = Stage::Wet;
			} else if (a_coat.amount >= g_dripThreshold) {
				a_coat.stage = Stage::Drip;
			} else if (a_coat.amount > 0.01f) {
				a_coat.stage = Stage::DryOut;
			} else {
				a_coat.stage = Stage::Dry;
				a_coat.amount = 0;
				a_coat.feet = 0;
				a_coat.body = 0;
				a_coat.head = 0;
			}
		}
	}

	void Init()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		g_enabled = ini.GetBool("Anchorage", "bWetness", true);
		g_soakRate = ini.GetFloat("Anchorage", "fSoakRate", 1.35f);
		g_dryRate = ini.GetFloat("Anchorage", "fDryRate", 0.22f);
		g_heatDry = ini.GetFloat("Anchorage", "fHeatDry", 1.80f);
		g_dripThreshold = ini.GetFloat("Anchorage", "fDripThreshold", 0.18f);
		g_footprintWet = ini.GetFloat("Anchorage", "fFootprintWet", 0.28f);
		g_fireMul = ini.GetFloat("Anchorage", "fFireWetMul", 0.45f);
		g_shockMul = ini.GetFloat("Anchorage", "fShockWetMul", 1.55f);
		g_rainMul = ini.GetFloat("Anchorage", "fRainWetMul", 1.0f);
	}

	void Splash(RE::Actor* a_actor, std::uint32_t a_mat, float a_amount, Zone a_zone)
	{
		if (!g_enabled || !a_actor || a_amount <= 0.0f) {
			return;
		}
		Touch(a_actor, a_mat);
		auto& coat = Ensure(a_actor, a_mat);
		AddZone(coat, a_zone, a_amount * SoakMul(coat.mat));
		Restage(coat);
	}

	void EnterVolume(RE::Actor* a_actor, std::uint32_t a_mat)
	{
		if (!g_enabled || !a_actor) {
			return;
		}
		auto& coat = Ensure(a_actor, a_mat);
		coat.inVolume = true;
		Restage(coat);
	}

	void LeaveVolume(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return;
		}
		if (auto* coat = Find(a_actor->GetFormID())) {
			coat->inVolume = false;
			Restage(*coat);
		}
	}

	void Update(float a_seconds)
	{
		if (!g_enabled || a_seconds <= 0.0f) {
			return;
		}

		if (auto* player = Essence::PlayerActor()) {
			const auto pos = player->GetPosition();
			const auto water = WaterMat();
			if (player->IsInWater()) {
				EnterVolume(player, water);
				Splash(player, water, g_soakRate * 0.20f * a_seconds, DepthZone(pos, true));
			} else {
				LeaveVolume(player);
			}
			if (WaveField::Contains(pos.x, pos.y)) {
				const auto mat = ContactMat(pos, water);
				if (mat != 0) {
					Splash(player, mat, g_soakRate * 0.35f * a_seconds, Zone::Body);
				}
			}
			const float rain = RainRate();
			if (rain > 0.0f && Outdoors(player) && !player->IsInWater()) {
				Splash(player, water, rain * a_seconds, Zone::Head);
			}
			const auto sample = FLP::Particles::At(pos.x, pos.y, pos.z + 0.9f);  // metres: waist, not 24 m up
			SampleContact(player, sample);
			if (Soaks(sample.material)) {
				Splash(player, static_cast<std::uint32_t>(sample.material), 0.45f * a_seconds, Zone::Body);
			}
			// Standing in a GPU puddle: liquid rests on the floor, below the
			// waist sample, so it wets the feet.
			const auto feetSample = FLP::Particles::At(pos.x, pos.y, pos.z + 0.15f);
			SampleContact(player, feetSample);
			if (Soaks(feetSample.material)) {
				Splash(player, static_cast<std::uint32_t>(feetSample.material), 0.60f * a_seconds, Zone::Feet);
			}
			if (auto* pc = Find(player->GetFormID())) {
				pc->ownPuddle = Soaks(feetSample.material) && static_cast<std::uint32_t>(feetSample.material) == pc->mat;
			}
			{
				static float s_since = 0.0f;
				static int   s_lines = 0;
				s_since += a_seconds;
				if (feetSample.count > 0 && s_lines < 12 && s_since >= 1.0f) {
					s_since = 0.0f;
					++s_lines;
					REX::INFO(
						"[Wetness] player feet: {} particle(s) mat {} liquid {}; coats {}, player wet {:.3f}, dt {:.4f}",
						feetSample.count, feetSample.material,
						feetSample.material >= 0 && FLP::Catalog::IsLiquid(static_cast<std::uint32_t>(feetSample.material)),
						g_coats.size(), Of(player), a_seconds);
				}
			}
			ContactObjects(player, a_seconds);
			std::vector<RE::Actor*> nearby;
			WET_TICK("Targeting::ActorsNearPoint", nearby = Targeting::ActorsNearPoint(player, pos, 25.0f, player));
			for (auto* other : nearby) {
				if (!other) {
					continue;
				}
				const auto op = other->GetPosition();
				// Floor under nearby actors for the GPU liquid.
				FLP::Occupancy::AddActorGround(other->GetFormID(), op.x, op.y, op.z, 0.8f);
				if (op.GetDistance(pos) < 12.0f) {
					FLP::Particles::AddActorCapsule(other->GetFormID(), op.x, op.y, op.z, 0.32f, 1.75f);
				}
				if (other->IsInWater() || WaveField::Contains(op.x, op.y)) {
					EnterVolume(other, water);
				} else {
					LeaveVolume(other);
				}
				if (WaveField::Contains(op.x, op.y)) {
					const auto mat = ContactMat(op, water);
					if (mat != 0) {
						Splash(other, mat, g_soakRate * 0.28f * a_seconds, DepthZone(op, other->IsInWater()));
					}
				}
				if (rain > 0.0f && Outdoors(other) && !other->IsInWater()) {
					Splash(other, water, rain * 0.85f * a_seconds, Zone::Head);
				}
				if (!other->IsDead()) {
					const auto feet = FLP::Particles::At(op.x, op.y, op.z + 0.15f);
					const auto body = FLP::Particles::At(op.x, op.y, op.z + 0.9f);
					SampleContact(other, feet);
					SampleContact(other, body);
					if (Soaks(feet.material)) {
						Splash(other, static_cast<std::uint32_t>(feet.material), 0.60f * a_seconds, Zone::Feet);
					}
					if (Soaks(body.material) && body.material != feet.material) {
						Splash(other, static_cast<std::uint32_t>(body.material), 0.45f * a_seconds, Zone::Body);
					}
					if (auto* coat = Find(other->GetFormID())) {
						coat->ownPuddle = feet.material >= 0 && static_cast<std::uint32_t>(feet.material) == coat->mat;
					}
				}
				const float playerWet = Of(player);
				const auto  playerMat = MaterialOf(player);
				if (playerWet >= 0.50f && playerMat != 0 && op.GetDistance(pos) < 1.0f) {
					Splash(other, playerMat, 0.12f * a_seconds, Zone::Body);
				}
			}
		}

		ApplyContacts(std::min(a_seconds, 0.5f));

		for (auto it = g_coats.begin(); it != g_coats.end();) {
			auto* actor = RE::TESForm::LookupByID<RE::Actor>(it->id);
			if (!actor && it->id == 0x14) {
				actor = Essence::PlayerActor();  // keep the player's coat even if the form lookup misses
			}
			if (!actor) {
				static int s_dropped = 0;
				if (s_dropped++ < 5) {
					REX::INFO("[Wetness] dropped coat {:08X}: form lookup found no actor.", it->id);
				}
				it = g_coats.erase(it);
				continue;
			}
			auto& coat = *it;
			const auto pos = actor->GetPosition();
			if (coat.haveLast) {
				coat.walked += pos.GetDistance(coat.last);
			}
			coat.last = pos;
			coat.haveLast = true;

			if (coat.inVolume) {
				AddZone(coat, DepthZone(pos, actor->IsInWater()), g_soakRate * SoakMul(coat.mat) * a_seconds);
			} else {
				float dry = g_dryRate / ClingMul(coat.mat);
				const float wind = WindSpeed();
				dry *= 1.0f + std::clamp(wind, 0.0f, 12.0f) * 0.06f;
				const float temp = PlanetContext::TemperatureC();
				if (temp > 32.0f) {
					dry *= 1.0f + std::min(1.4f, (temp - 32.0f) * 0.035f);
				} else if (temp < 5.0f) {
					dry *= 0.55f;
				}
				if (NearHeat(pos)) {
					dry *= g_heatDry;
					if (coat.amount > 0.08f) {  // water is material 0, so no mat != 0 test
						// Steam off the wet coat (was the coat liquid itself, every
						// frame: a wet player in lava sprayed water/lava each tick).
						coat.steam += a_seconds;
						if (coat.steam >= 0.5f) {
							coat.steam = 0.0f;
							(void)FLP::Emit::SplashAt(pos.x, pos.y, pos.z + 0.6f, static_cast<std::uint32_t>(FLP::Emit::Material::Mist), 2u, 0.55f, 0.60f);
						}
					}
				}
				coat.feet = std::max(0.0f, coat.feet - dry * a_seconds);
				coat.body = std::max(0.0f, coat.body - dry * a_seconds);
				coat.head = std::max(0.0f, coat.head - dry * a_seconds);
				SyncAmount(coat);
			}
			DrainDown(coat, a_seconds);

			if (coat.amount >= 0.45f && NearHeat(pos)) {
				coat.heatPulse += a_seconds;
				if (coat.heatPulse >= 0.60f) {
					coat.heatPulse = 0.0f;
					const auto ember = static_cast<std::uint32_t>(FLP::Emit::Material::Ember);
					const auto lava = static_cast<std::uint32_t>(FLP::Emit::Material::Lava);
					WET_TICK("heat: Particles::CullSphere",
						if (FLP::Particles::HasMaterial(pos.x, pos.y, pos.z, ember)) {
							FLP::Particles::CullSphere(pos.x, pos.y, pos.z, 1.3f, ember);
						} else {
							FLP::Particles::CullSphere(pos.x, pos.y, pos.z, 1.3f, lava);
						});
					(void)FLP::Emit::SplashAt(pos.x, pos.y, pos.z + 0.5f, static_cast<std::uint32_t>(FLP::Emit::Material::Mist), 4u, 0.70f, 0.80f);
					coat.feet = std::max(0.0f, coat.feet - 0.08f);
					coat.body = std::max(0.0f, coat.body - 0.08f);
					coat.head = std::max(0.0f, coat.head - 0.08f);
					SyncAmount(coat);
				}
			}

			Restage(coat);
			if (coat.stage == Stage::Dry) {
				it = g_coats.erase(it);
				continue;
			}

			PulseSoak(coat, actor, a_seconds);
			if (coat.stage == Stage::Drip || coat.stage == Stage::DryOut) {
				Shed(coat, actor, a_seconds);
				Footprint(coat, actor);
			}
			++it;
		}
	}

	void Clear()
	{
		g_coats.clear();
		g_exposures.clear();
		g_objectClock = 0;
		g_objectCursor = 0;
	}

	// Transfer from one actual water coat, never oil or a generic bound liquid.
	float TakeWater(RE::Actor* actor, float amount)
	{
		return TakeCoat(actor,static_cast<std::uint32_t>(FLP::Emit::Material::Water),amount);
	}

	float TakeCoat(RE::Actor* actor,std::uint32_t material,float amount)
	{
		if (!actor || !(amount>0) || !g_enabled) return 0;
		auto* coat = Find(actor->GetFormID());
		if (!coat || coat->mat!=material) return 0;
		auto* zone = &coat->body;
		if (coat->feet>*zone) zone=&coat->feet;
		if (coat->head>*zone) zone=&coat->head;
		const float taken=std::min(*zone,amount);
		*zone-=taken;
		SyncAmount(*coat);
		Restage(*coat);
		return taken;
	}

	float Of(RE::Actor* a_actor) noexcept
	{
		if (!a_actor) {
			return 0.0f;
		}
		if (const auto* c = Find(a_actor->GetFormID())) {
			return c->amount;
		}
		return 0.0f;
	}

	std::uint32_t MaterialOf(RE::Actor* a_actor) noexcept
	{
		if (!a_actor) {
			return 0;
		}
		if (const auto* c = Find(a_actor->GetFormID())) {
			return c->mat;
		}
		return 0;
	}

	float FireMul(RE::Actor* a_actor) noexcept
	{
		const float w = Of(a_actor);
		return 1.0f - w * (1.0f - std::clamp(g_fireMul, 0.05f, 1.0f));
	}

	float ShockMul(RE::Actor* a_actor) noexcept
	{
		const float w = Of(a_actor);
		float       cond = 1.0f;
		if (const auto mat = MaterialOf(a_actor)) {
			cond = 0.65f + std::clamp(FLP::Catalog::Get(mat).conductivity, 0.0f, 1.0f) * 0.70f;
		}
		return 1.0f + w * (std::clamp(g_shockMul, 1.0f, 3.0f) - 1.0f) * cond;
	}

	float RainRate() noexcept
	{
		if (!g_enabled) {
			return 0.0f;
		}
		const float live = SkyWeatherLive();
		if (live == 0.0f) {
			return 0.0f;
		}
		float rain = 0.0f;
		const auto& planet = PlanetContext::PlanetEditorID();
		const auto& atmo = PlanetContext::Atmosphere();
		if (ContainsI(planet, "storm") || ContainsI(planet, "fluxmere") ||
		    ContainsI(planet, "rain") || ContainsI(planet, "precip") ||
		    ContainsI(atmo, "rain") || ContainsI(atmo, "storm") ||
		    ContainsI(atmo, "precip") || ContainsI(atmo, "monsoon") ||
		    ContainsI(atmo, "humid")) {
			rain = live > 0.0f ? 0.70f : 0.55f;
		}
		const float pressure = PlanetContext::Pressure();
		const float temp = PlanetContext::TemperatureC();
		if (pressure > 1.15f && temp > 2.0f && temp < 38.0f) {
			rain = std::max(rain, std::clamp((pressure - 1.0f) * 0.18f, 0.0f, 0.35f));
		}
		if (live > 0.0f && rain > 0.0f) {
			rain = std::min(1.0f, rain + 0.12f);
		}
		return rain * std::max(0.0f, g_rainMul);
	}

	std::string Describe(RE::Actor* a_actor)
	{
		char buf[240];
		const float wet = Of(a_actor);
		const auto  mat = MaterialOf(a_actor);
		float       feet = 0;
		float       body = 0;
		float       head = 0;
		if (a_actor) {
			if (const auto* c = Find(a_actor->GetFormID())) {
				feet = c->feet;
				body = c->body;
				head = c->head;
			}
		}
		const char* stage = "dry";
		if (wet >= 0.55f) {
			stage = "wet";
		} else if (wet >= 0.18f) {
			stage = "dripping";
		} else if (wet > 0.01f) {
			stage = "drying";
		}
		std::snprintf(
			buf, sizeof(buf),
			"wet %.0f%% %s (h %.0f b %.0f f %.0f) mat %u rain %.2f wind %.2f fire %.2f shock %.2f",
			wet * 100.0f,
			stage,
			head * 100.0f,
			body * 100.0f,
			feet * 100.0f,
			mat,
			RainRate(),
			WindSpeed(),
			FireMul(a_actor),
			ShockMul(a_actor));
		return buf;
	}
}
