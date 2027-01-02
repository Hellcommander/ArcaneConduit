#include "Possess.h"
#include "CreatureDatabase.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESFile.h"
#include "RE/T/TESNPC.h"
#include "RE/E/EffectItem.h"
#include "RE/E/EffectSetting.h"
#include "RE/P/PlayerCamera.h"
#include "RE/B/BGSKeyword.h"
#include <future>
#include "GaleForm.h"
#include "Conduit.h"
#include "WorldRay.h"
#include "RoboKitten.h"
#include "../../FriendlyFire/src/Game.h"
#include "RE/T/TESRace.h"
#include "RE/T/TESObjectCELL.h"
#include "ImportedSpellRuntime.h"
#include "SpellForms.h"
#include "SpellCraft.h"
#include "SpellDB.h"
#include "SummonCapture.h"
#include "RE/B/BSFixedString.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiNode.h"
#include "Device.h"
#include "SummonMotion.h"
#include "SummonActors.h"
#include "SummonSeal.h"
#include "SummonTames.h"
#include "Util/EditorIDIndex.h"
#include "MorphDrive.h"
#include "LiveProjectile.h"
#include "Muzzle.h"

#include "ArcPath.h"
#include "WeaveGrowth.h"
#include "SurfaceFlow.h"
#include "WeaveVisual.h"
#include "AstralRuntime.h"
#include "WeaveSpatial.h"
#include "WorldRay.h"
#include "Audio.h"
#include "Bloom.h"
#include "Cloak.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Field.h"
#include "PlaceAim.h"
#include "Repair.h"
#include "Groundburst.h"
#include "Havok.h"
#include "Input.h"
#include "MouthInput.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "PlanetContext.h"
#include "Seeking.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "Ward.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

namespace ARC::FluxRuntime
{
	namespace
	{
		constexpr float kCaptureGrace = 10.f;  // seconds a capture-device hit adds to a summon, once
		namespace fs = std::filesystem;

		enum class Mode : std::uint8_t
		{
			kBolt,
			kField,
			kBeam,
			kBreath,
			kBloom,
			kCloak,
			kWard,
			kRepair,
			kSummon
		};

		struct Profile
		{
			Mode          mode{ Mode::kBolt };
			std::string   material{ "gel" };
			float         mass{ 12.0f };
			float         speed{ 34.0f };        // m/s
			float         radius{ 0.37f };       // metres
			float         life{ 2.4f };
			std::uint32_t pierce{ 0 };
			bool          homing{ false };
			bool          cluster{ false };
			bool          groundburst{ false };
			float         fieldRadius{ 4.0f };   // metres
			float         fieldDuration{ 6.0f };
			float         coneDegrees{ 28.0f };
			float         coneRange{ 13.0f };    // metres
			float         damageScale{ 1.0f };
			float         essencePerSecond{ 4.0f };
			float         leash{ 20.0f };        // metres
			std::uint32_t summons{ 1 };
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Shot
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Mode                       mode{ Mode::kBolt };
			RE::NiPoint3               pos;
			RE::NiPoint3               dir;
			float                      mass{ 12.0f };
			float                      speed{ 34.0f };   // m/s
			float                      radius{ 0.37f };  // metres
			float                      remaining{ 2.4f };
			float                      spawnZ{ 0.0f };
			std::uint32_t              material{ 14 };
			std::uint32_t              pierceLeft{ 0 };
			bool                       homing{ false };
			bool                       groundburst{ false };
			float                      damageScale{ 1.0f };
			float                      beamWidth{ 1.f };
			float                      coneCos{ 0.88f };
			float                      coneRange{ 13.0f };  // metres
			float                      essencePerSecond{ 0.0f };
			float                      sinceTrail{ 0.0f };
			float                      leash{ 20.0f };      // metres
			float                      orbit{ 0.0f };
			float                      gather{};
			std::int32_t               summonTicket{};
			std::string                summonID;
			float                      bindWait{}, decision{}, effectCooldown{};
			WeaveGrowth::Leader wispLeader{};
			std::array<unsigned,3> relays{};
			unsigned hops{},destination{};
			bool			           guide{};
			SummonActors::Wisp         wisp{};
			SummonActors::Orders       orders{};
			SummonSeal::State          seal{};
			SummonTames::Plan          tame{};      // creature tier x cast power (SummonTames.json)
			bool                       tameApplied{};
			bool                       familiar{};
			bool                       captureGrace{};  // a Xeno Master capture device already gave it extra time
			unsigned			       pulse{};
			RE::TESFormID			  markedEnemy{};
			std::array<RE::TESFormID, 4> scanned{};
			float                      linger{};
			RE::NiPoint3               anchor{};
			Seeking::Guidance          seek;
			std::vector<Immune>        immune;
		};

		std::vector<Shot>                         g_live;
		std::unordered_map<std::string, Profile>  g_profiles;
		bool                                      g_loaded{ false };

		[[nodiscard]] fs::path PluginDir()
		{
			HMODULE self = nullptr;
			if (!::GetModuleHandleExW(
					GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
					reinterpret_cast<LPCWSTR>(&PluginDir),
					&self) ||
				!self) {
				return {};
			}
			wchar_t buffer[MAX_PATH]{};
			const auto len = ::GetModuleFileNameW(self, buffer, MAX_PATH);
			if (len > 0 && len < MAX_PATH) {
				return fs::path(std::wstring(buffer, static_cast<std::size_t>(len))).parent_path();
			}
			return {};
		}

		[[nodiscard]] fs::path GameRoot()
		{
			wchar_t    path[MAX_PATH]{};
			const auto n = ::GetModuleFileNameW(nullptr, path, MAX_PATH);
			if (n == 0 || n >= MAX_PATH) {
				return {};
			}
			return fs::path(std::wstring(path, static_cast<std::size_t>(n))).parent_path();
		}

		[[nodiscard]] fs::path ProfilesPath()
		{
			const auto name = Config::Get().FluxProfilesFile();
			const auto installed = PluginDir() / "MadScience" / name;
			if (!installed.empty() && fs::exists(installed)) {
				return installed;
			}
			const auto assets = GameRoot() / "ArcaneConduit" / "spells" / name;
			if (!assets.empty() && fs::exists(assets)) {
				return assets;
			}
			return installed;
		}

		[[nodiscard]] Mode ParseMode(std::string_view a_text)
		{
			if (a_text == "repair") return Mode::kRepair;
			if (a_text == "field") {
				return Mode::kField;
			}
			if (a_text == "beam") {
				return Mode::kBeam;
			}
			if (a_text == "breath") {
				return Mode::kBreath;
			}
			if (a_text == "bloom") {
				return Mode::kBloom;
			}
			if (a_text == "cloak") {
				return Mode::kCloak;
			}
			if (a_text == "ward") {
				return Mode::kWard;
			}
			if (a_text == "summon" || a_text == "drone") {
				return Mode::kSummon;
			}
			return Mode::kBolt;
		}

		Profile ParseProfile(const nlohmann::json& a_row)
		{
			Profile p;
			if (!a_row.is_object()) {
				return p;
			}
			// ImportedSpellProfiles.json lengths and speeds are legacy units (70/m); the world
			// is metres, so a value read from a row is converted here.
			const auto metres = [&](const char* a_key, float a_fallback) {
				return a_row.contains(a_key) ? FromLegacyUnits(a_row.value(a_key, 0.0f)) : a_fallback;
			};
			p.mode = ParseMode(a_row.value("mode", std::string{ "bolt" }));
			p.material = a_row.value("material", p.material);
			p.mass = a_row.value("mass", p.mass);
			p.speed = metres("speed", p.speed);
			p.radius = metres("radius", p.radius);
			p.life = a_row.value("life", p.life);
			p.pierce = a_row.value("pierce", p.pierce);
			p.homing = a_row.value("homing", p.homing);
			p.cluster = a_row.value("cluster", p.cluster);
			p.groundburst = a_row.value("groundburst", p.groundburst);
			p.fieldRadius = metres("fieldRadius", p.fieldRadius);
			p.fieldDuration = a_row.value("fieldDuration", p.fieldDuration);
			p.coneDegrees = a_row.value("coneDegrees", p.coneDegrees);
			p.coneRange = metres("coneRange", p.coneRange);
			p.damageScale = a_row.value("damageScale", p.damageScale);
			p.essencePerSecond = a_row.value("essencePerSecond", p.essencePerSecond);
			p.leash = metres("leash", metres("coneRange", p.leash));
			p.summons = a_row.value("summons", p.summons);
			if (p.summons < 1) {
				p.summons = 1;
			}
			return p;
		}

		const char* DeliveryName(Mode mode)
		{
			switch (mode) {
			case Mode::kRepair: return "repair";
			case Mode::kField:
				return "field";
			case Mode::kBeam:
				return "beam";
			case Mode::kBreath:
				return "breath";
			case Mode::kBloom:
				return "bloom";
			case Mode::kCloak:
				return "cloak";
			case Mode::kWard:
				return "ward";
			case Mode::kSummon:
				return "summon";
			case Mode::kBolt:
				break;
			}
			return "bolt";
		}

		void LoadProfiles()
		{
			g_profiles.clear();
			SpellCraft::ClearFluxModes();
			g_loaded = true;
			const auto path = ProfilesPath();
			if (path.empty() || !fs::exists(path)) {
				REX::WARN("[FluxRuntime] ImportedSpellProfiles.json missing â€” default bolt profiles");
				return;
			}
			std::ifstream in(path);
			if (!in) {
				REX::WARN("[FluxRuntime] could not read {}", path.string());
				return;
			}
			nlohmann::json doc;
			try {
				in >> doc;
			} catch (const nlohmann::json::exception& e) {
				REX::WARN("[FluxRuntime] parse {}: {}", path.string(), e.what());
				return;
			}
			if (!doc.is_object()) {
				return;
			}
			for (auto it = doc.begin(); it != doc.end(); ++it) {
				g_profiles.emplace(it.key(), ParseProfile(it.value()));
			}
			// Preserve generated profiles on disk. Behaviour overrides change only delivery.
			std::ifstream overrides(PluginDir() / "ArcaneConduit" / "behaviours.json");
			if (overrides) {
				const auto rules = nlohmann::json::parse(overrides, nullptr, false, true);
				if (auto modes = rules.find("fluxModes"); modes != rules.end() && modes->is_object()) {
					for (auto row = modes->begin(); row != modes->end(); ++row) {
						auto profile = g_profiles.find(row.key());
						if (profile == g_profiles.end() || !row.value().is_string()) continue;
						const auto mode = ParseMode(row.value().get<std::string>());
						if (mode != Mode::kBolt) profile->second.mode = mode;
					}
				}
			}
			for (const auto& [id, profile] : g_profiles)
				SpellCraft::SetFluxMode(id, DeliveryName(profile.mode));
			REX::INFO("[FluxRuntime] loaded {} profiles from {}", g_profiles.size(), path.string());
		}

		// The engine drops spell EditorIDs at load (GetFormEditorID returns ""), so FluxProfiles,
		// SummonActors and the order/deployment tables were never matched: every Flux spell fell back
		// to the default bolt profile (found 2026-12-15, summon bot run). Ask the plugin index instead.
		[[nodiscard]] std::string_view SpellEditorID(const RE::TESForm* a_form)
		{
			if (!a_form) return {};
			if (const auto id = SpellForms::BehaviorID(a_form->As<RE::SpellItem>()); !id.empty()) return id;
			if (const char* own = a_form->GetFormEditorID(); own && *own) return own;
			return SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>(a_form->GetFormID()));
		}

		[[nodiscard]] Profile ProfileFor(RE::SpellItem* a_spell)
		{
			static const Profile kDefault{};
			if (!a_spell) {
				return kDefault;
			}
			const auto traits = SpellForms::TraitsFor(a_spell);
			if (!traits.shapeMaterial.empty()) {
				Profile shape;
				shape.mode = traits.tuning.mode == 'E' ? Mode::kBeam :
				             traits.tuning.mode == 'H' ? Mode::kBreath : Mode::kBolt;
				shape.material = traits.shapeMaterial;
				return shape;
			}
			const auto id = SpellEditorID(a_spell);
			if (id.empty()) {
				return kDefault;
			}
			if (const auto it = g_profiles.find(std::string(id)); it != g_profiles.end()) {
				return it->second;
			}
			return kDefault;
		}

		[[nodiscard]] std::uint32_t ResolveMaterial(const Profile& a_profile)
		{
			if (const auto id = FLP::Catalog::Lookup(a_profile.material)) {
				return *id;
			}
			const auto last = Construct::LastMaterial();
			if (last != 0) {
				return last;
			}
			if (const auto gel = FLP::Catalog::Lookup("gel")) {
				return *gel;
			}
			return 14;
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return 0;
			}
			const auto key = SpellEditorID(a_spell);
			if (key.empty()) return 0;
			for (const auto& form : Config::Get().Forms()) {
				if (form.spellEditorID != key) {
					continue;
				}
				if (form.hazardEditorID.empty()) {
					return 0;
				}
				if (auto* hazard = SFCF::Forms::ByEditorID(form.hazardEditorID)) {
					return hazard->GetFormID();
				}
				return 0;
			}
			return 0;
		}

		[[nodiscard]] bool AttackHeld()
		{
			if (!Input::Live()) {
				return false;
			}
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			RE::NiPoint3 dir;
			RE::NiPoint3 lookOrigin;
			if (FLP::Emit::AimLook(a_caster, lookOrigin, dir) && dir.Unitize() > 0.0f) {
				return dir;
			}
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += 1.15f;
				dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}

		[[nodiscard]] float Energy(const Shot& a_shot)
		{
			return 0.5f * a_shot.mass * a_shot.speed * a_shot.speed;
		}

		[[nodiscard]] bool IsImmune(const Shot& a_shot, RE::TESFormID a_id)
		{
			return std::any_of(
				a_shot.immune.begin(),
				a_shot.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Shot& a_shot, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_shot.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_shot.immune.push_back({ a_id, a_seconds });
		}

		void ApplyPayloads(RE::Actor* a_caster, const Shot& a_shot, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			for (const auto id : a_shot.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void PlaceResidue(RE::SpellItem* a_spell, RE::Actor* a_at)
		{
			if (!a_spell || !a_at) {
				return;
			}
			if (const auto hazard = HazardFor(a_spell)) {
				(void)VmBridge::PlaceHazard(hazard, a_at);
			}
		}

		void Wound(
			RE::Actor*    a_caster,
			Shot&         a_shot,
			RE::Actor*    a_victim,
			float         a_scale)
		{
			if (!a_caster || !a_victim || a_victim->IsDead()) {
				return;
			}
			if (IsImmune(a_shot, a_victim->GetFormID())) {
				return;
			}
			const auto& cfg = Config::Get();
			const float energy = Energy(a_shot);
			const float instability = Overheat::Fraction();
			const float damage = std::min(
				energy * cfg.FluxEnergyToDamage() * a_shot.damageScale * a_scale *
					ArcPath::DamageMul(a_shot.material, instability),
				cfg.FluxMaxDamage());
			MaterialFx::Wound(a_victim, damage, a_shot.material);
			ApplyPayloads(a_caster, a_shot, a_victim);
			const float shove = std::clamp(
				energy * cfg.FluxEnergyToShove() * ArcPath::ShoveMul(a_shot.material),
				1.0f,
				18.0f);
			(void)Havok::Shove(a_caster, a_victim, shove, true);
			Kinetics::Track(a_victim, a_caster);
			MakeImmune(a_shot, a_victim->GetFormID(), 0.18f);
			Triggers::ReportImpact();
			Triggers::RememberHit(a_victim->GetPosition());
		}

		void Trail(const Shot& a_shot)
		{
			(void)FLP::Emit::EmitAt(
				a_shot.pos.x,
				a_shot.pos.y,
				a_shot.pos.z,
				a_shot.dir.x,
				a_shot.dir.y,
				a_shot.dir.z,
				a_shot.material,
				3,
				std::clamp(a_shot.speed * 0.08f, 40.0f, 220.0f),
				0.35f);
		}

		Shot MakeShot(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads,
			const Profile&                     a_profile,
			const RE::NiPoint3&                a_origin,
			const RE::NiPoint3&                a_dir)
		{
			Shot shot;
			shot.caster = a_caster->GetFormID();
			shot.spell = a_spell->GetFormID();
			if (a_payloads) {
				for (auto* p : *a_payloads) {
					if (p) {
						shot.payloads.push_back(p->GetFormID());
					}
				}
			}
			shot.mode = a_profile.mode;
			shot.pos = a_origin;
			shot.dir = a_dir;
			shot.mass = a_profile.mass;
			shot.speed = a_profile.speed;
			shot.radius = a_profile.radius;
			shot.remaining = a_profile.life;
			shot.spawnZ = a_origin.z;
			shot.material = ResolveMaterial(a_profile);
			shot.pierceLeft = a_profile.pierce;
			shot.homing = a_profile.homing;
			shot.groundburst = a_profile.groundburst;
			shot.damageScale = a_profile.damageScale * LiveProjectile::TuneDamageMult();
			// Sample the caster's bond at cast time, never once per impact.
			for (const auto& pet : g_live) {
				if (!pet.familiar || pet.caster!=shot.caster || pet.remaining<=0.f || !pet.summonTicket) continue;
				const auto id=SummonActors::live.Actor(pet.summonTicket);
				auto* actor=id ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr;
				if (!actor || actor->IsDead()) continue;
				shot.damageScale *= SummonActors::FamiliarPower(true,actor->GetPosition().GetDistance(a_caster->GetPosition()));
				break;
			}
			const float coneRad = a_profile.coneDegrees * 0.01745329252f;
			shot.coneCos = std::cos(coneRad);
			shot.coneRange = PlanetContext::Range(a_profile.coneRange);
			shot.essencePerSecond = a_profile.essencePerSecond;
			shot.leash = a_profile.leash > 0.014f ? a_profile.leash : a_profile.coneRange;
			Construct::RememberMaterial(a_profile.material);
			return shot;
		}

		void SpawnBolt(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads,
			const Profile&                     a_profile,
			const RE::NiPoint3&                a_origin,
			RE::NiPoint3                       a_dir)
		{
			if (a_dir.Unitize() <= 0.0f) {
				return;
			}
			auto shot = MakeShot(a_caster, a_spell, a_payloads, a_profile, a_origin, a_dir);
			shot.mode = Mode::kBolt;
			g_live.push_back(std::move(shot));
		}

		void ImpactWorld(Shot& a_shot, RE::Actor* a_caster, const RE::NiPoint3& a_at)
		{
			auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(a_shot.spell);
			VisualFx::OverlayBurst(a_at, a_shot.material, 1.15f);
			MaterialFx::HitWorld(a_at, a_shot.material, a_shot.radius * 2.5f, Energy(a_shot));
			if (a_shot.groundburst && a_caster) {
				(void)Groundburst::TryBurst(a_caster, a_at, nullptr, Energy(a_shot), true);
			}
			if (spell && a_caster) {
				PlaceResidue(spell, a_caster);
			}
			Audio::Play("impact_soft", a_at, false);
			a_shot.remaining = 0.0f;
		}

		void TickBolt(Shot& a_shot, float a_dt)
		{
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(a_shot.caster);
			if (!caster) {
				a_shot.remaining = 0.0f;
				return;
			}
			if (a_shot.homing) {
				(void)Seeking::Tick(
					caster,
					a_shot.pos,
					a_shot.dir,
					a_shot.speed,
					a_dt,
					a_shot.seek,
					nullptr);
			}
			const auto next = a_shot.pos + (a_shot.dir * (a_shot.speed * a_dt));
			// Query the swept segment, not the launch point. Collect uses actor feet,
			// so include the offset used by AimFrom in the search radius.
			const auto span = next - a_shot.pos;
			const float radius = .5f * std::sqrt(span.SqrLength()) + SummonMotion::BoltRadius(a_shot.radius, true) + 1.15f;
			const auto hostiles = Targeting::HostilesNearPoint(caster, a_shot.pos + span * .5f, radius);
			struct Contact { float fraction; RE::Actor* actor; };
			std::vector<Contact> contacts;
			for (auto* actor : hostiles) {
				if (!actor || IsImmune(a_shot, actor->GetFormID())) continue;
				const bool guided = std::any_of(g_live.begin(), g_live.end(), [&](const Shot& source) {
					return source.guide && source.caster == a_shot.caster && source.remaining > 0.f &&
						   source.markedEnemy == actor->GetFormID();
				});
				const float reach = SummonMotion::BoltRadius(a_shot.radius, guided);
				auto center = actor->GetPosition();
				// Preserve foot-level impacts as well as chest-height casts.
				for (float dz : { 0.f, .575f, 1.15f }) {
					center.z = actor->GetPosition().z + dz;
					const float t = SummonMotion::ClosestFraction(a_shot.pos, span, center);
					if ((a_shot.pos + span * t).GetDistance(center) <= reach) {
						contacts.push_back({ t, actor });
						break;
					}
				}
			}
			std::sort(contacts.begin(), contacts.end(), [](const Contact& a, const Contact& b) {
				return a.fraction < b.fraction;
			});
			for (const auto& contact : contacts) {
				auto* actor = contact.actor;
				const auto hit = a_shot.pos + span * contact.fraction;
				const bool exposed = std::any_of(g_live.begin(), g_live.end(), [&](const Shot& w) {
					if (w.guide || w.caster!=a_shot.caster || w.remaining<=0.f) return false;
					if (w.wisp==SummonActors::Wisp::Scanner)
						return std::find(w.scanned.begin(),w.scanned.end(),actor->GetFormID())!=w.scanned.end();
					return w.markedEnemy==actor->GetFormID();
				});
				Wound(caster, a_shot, actor, exposed ? 1.15f : 1.0f);
				Seeking::OnHit(a_shot.seek, actor);
				if (a_shot.pierceLeft == 0) {
					ImpactWorld(a_shot, caster, hit);
					return;
				}
				--a_shot.pierceLeft;
			}
			a_shot.pos = next;
			a_shot.sinceTrail += a_dt;
			if (a_shot.sinceTrail >= 0.05f) {
				a_shot.sinceTrail = 0.0f;
				Trail(a_shot);
			}
			a_shot.remaining -= a_dt;
			if (a_shot.remaining <= 0.0f) {
				ImpactWorld(a_shot, caster, a_shot.pos);
			}
		}

		void TickBeam(Shot& a_shot, float a_dt)
		{
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(a_shot.caster);
			auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(a_shot.spell);
			if (!caster || !spell) {
				a_shot.remaining = 0.0f;
				return;
			}
			if (!Mouth::Held(caster->GetFormID(),AttackHeld())) {
				a_shot.remaining = 0.0f;
				PlaceResidue(spell, caster);
				return;
			}
			if (a_shot.essencePerSecond > 0.0f &&
				!Essence::SpendSpell(caster, a_shot.essencePerSecond * a_dt)) {
				a_shot.remaining = 0.0f;
				return;
			}
			const auto origin = Muzzle::From(caster, caster->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 1.3f });
			a_shot.dir = AimFrom(caster, origin);
			a_shot.pos = origin;
			Trail(a_shot);
			const float reach = a_shot.coneRange;
			const auto end = origin + (a_shot.dir * reach);
			const auto hostiles = Targeting::HostilesInRange(caster, reach, nullptr);
			for (auto* actor : hostiles) {
				if (!actor) {
					continue;
				}
				const auto to = actor->GetPosition() - origin;
				const float dist = to.Length();
				if (dist <= 0.014f || dist > reach) {
					continue;
				}
				const float along = to.Dot(a_shot.dir);
				if (along < 0.0f) {
					continue;
				}
				const auto closest = origin + (a_shot.dir * along);
				if (closest.GetDistance(actor->GetPosition()) > a_shot.beamWidth) {
					continue;
				}
				Wound(caster, a_shot, actor, a_dt * 4.0f);
			}
			(void)end;
			a_shot.remaining = std::max(a_shot.remaining, 0.25f);
		}

		void TickBreath(Shot& a_shot, float a_dt)
		{
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(a_shot.caster);
			if (!caster) {
				a_shot.remaining = 0.0f;
				return;
			}
			const auto origin = Muzzle::From(caster, caster->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 1.15f });
			a_shot.dir = AimFrom(caster, origin);
			a_shot.pos = origin;
			Trail(a_shot);
			const auto hostiles = Targeting::HostilesInRange(caster, a_shot.coneRange, nullptr);
			for (auto* actor : hostiles) {
				if (!actor) {
					continue;
				}
				auto to = actor->GetPosition() - origin;
				const float dist = to.Length();
				if (dist > a_shot.coneRange || dist <= 0.014f) {
					continue;
				}
				to *= 1.0f / dist;
				if (to.Dot(a_shot.dir) < a_shot.coneCos) {
					continue;
				}
				const float falloff = 1.0f - (dist / a_shot.coneRange);
				Wound(caster, a_shot, actor, falloff * a_dt * 6.0f);
			}
			a_shot.remaining -= a_dt;
		}

		// Hold a strong root reference, release loadedData before tree traversal.
		// Do not cache scene pointers across unloads or touch the actor's transforms.
		RE::NiPoint3 MagicPoint(RE::Actor* actor, const char* socket, RE::NiPoint3 fallback)
		{
			RE::NiPointer<RE::NiAVObject> root;
			{
				const auto lock=actor->loadedData.LockRead();
				const auto* data=*lock;
				if (data) root=data->data3D;
			}
			if (root) {
				const RE::BSFixedString key{socket};
				if (auto* anchor=root->GetObjectByName(key)) {
					const auto point=anchor->world.translate;
					if (point.GetDistance(actor->GetPosition())<6.f) return point;
				}
			}
			return fallback;
		}

		// Actor placement and 3D attachment finish on separate ticks. Bind only
		// when MadScience itself can resolve all three independently tagged parts.
		void TickSeal(Shot& shot, RE::Actor* body, float dt)
		{
			auto& state=shot.seal;
			if (!state.companion || state.fading || shot.remaining<=0.f) return;
			state.checkIn-=dt;
			if (state.checkIn<=0.f) {
				state.checkIn=.25f;
				std::uintptr_t current{};
				{
					const auto lock=body->loadedData.LockRead();
					if (const auto* data=*lock)
						current=reinterpret_cast<std::uintptr_t>(data->data3D.get());
				}
				if (state.Observe(current) && current)
					(void)FLP::Morph::Discover(body);
			}
			if (!state.scene) return;
			unsigned mask=0;
			if (!state.bound) {
				if (!state.NeedsProbe(dt)) return;
				const auto count=FLP::Morph::SegmentCount(body);
				for (int i=0; i<count && i<64 && mask!=7; ++i) {
					const auto part=FLP::Morph::SegmentName(body,i);
					if (const auto* key=part.c_str(); key && SummonSeal::Part(key)) {
						const auto group=FLP::Morph::SegmentGroup(body,key);
						if (group.c_str() && std::string_view(group.c_str())=="fluxseal")
							mask|=SummonSeal::Part(key);
					}
				}
			}
			switch (state.Advance(shot.remaining,mask)) {
			case SummonSeal::Action::Open:
				REX::INFO("[FluxSeal] ticket {} bound seed band crown",shot.summonTicket);
				FLP::Morph::MorphTo(body,.84f,.52f);
				break;
			case SummonSeal::Action::Restore:
				FLP::Morph::ReapplyFill(body);
				for (const auto* key : {"seed","band","crown"})
					if (FLP::Morph::IsBroken(body,key)) FLP::Morph::HideSegment(body,key);
				REX::INFO("[FluxSeal] ticket {} restored after reload",shot.summonTicket);
				break;
			case SummonSeal::Action::Fade:
				FLP::Morph::MorphTo(body,0.f,std::min(1.15f,shot.remaining));
				break;
			case SummonSeal::Action::Missing:
				REX::WARN("[FluxSeal] ticket {} incomplete mask {}, skipping",shot.summonTicket,mask);
				break;
			default: break;
			}
		}

		void ReleaseSeal(Shot& shot)
		{
			if (!shot.seal.touched || !shot.summonTicket) return;
			const auto id=SummonActors::live.Actor(shot.summonTicket);
			if (id) {
				if (auto* actor=RE::TESForm::LookupByID<RE::Actor>(id))
					FLP::Morph::ForgetRef(actor);
			}
			shot.seal={};
		}

		// Spell pulses originate at the bound actor and stop with its VM ticket.
		void AdvanceStorm(Shot& shot,RE::Actor* owner,RE::Actor* body,float dt)
		{
			if(!shot.destination) return;
			auto finish=[&] {
				shot.destination=shot.hops=0;
				shot.relays={};
				shot.wispLeader={};
				++shot.pulse;
				shot.effectCooldown=1.25f;
			};
			auto* source=shot.hops ? RE::TESForm::LookupByID<RE::Actor>(shot.relays[shot.hops-1]):body;
			auto* victim=RE::TESForm::LookupByID<RE::Actor>(shot.destination);
			if(!source || source->parentCell!=owner->parentCell || !victim || victim->IsDead() ||
				!victim->IsHostileToActor(owner) || shot.remaining<=0) {finish();return;}
			const auto mat=FLP::Catalog::Lookup("plasma");
			const auto material=mat ? *mat:shot.material;
			if(!AstralFire::GrowOrb(shot.wispLeader,owner,victim,WeaveSpatial::Torso(source->GetPosition()),
				shot.hops ? 4.f:7.f,dt,material,1.f/(1+shot.hops))) {
				if(!shot.wispLeader.tip.target) finish();
				return;
			}
			const auto point=victim->GetPosition();
			shot.relays[shot.hops++]=shot.destination;
			VisualFx::OverlayBurst(point,material,.61f);
			MaterialFx::Wound(victim,std::min(7.f*shot.damageScale/shot.hops,Config::Get().FluxMaxDamage()),material);
			if(shot.hops<shot.relays.size()) {
				for(auto* next:Targeting::ActorsNearPoint(owner,point,4.f,owner)) {
					if(!next || next==body || next->IsDead() || !next->IsHostileToActor(owner) ||
						std::find(shot.relays.begin(),shot.relays.end(),next->GetFormID())!=shot.relays.end()) continue;
					shot.destination=next->GetFormID();
					return;
				}
			}
			finish();
		}

		void PulseWisp(Shot& shot, RE::Actor* owner, RE::Actor* body, RE::Actor* target, float distance)
		{
			using enum SummonActors::Wisp;
			const auto kind = SummonActors::Phase(shot.wisp, shot.pulse);
			if (kind == Scanner || kind == Decoy || kind == None || !target || shot.effectCooldown > 0.f || shot.remaining <= 0.f) return;
			if (kind == Scout || kind == Elite) {
				VisualFx::OverlayBurst(target->GetPosition(), shot.material, kind == Elite ? .8f : .48f);
				shot.effectCooldown = kind == Elite ? .7f : 1.4f;
				return;
			}
			if (distance > (kind == Fire ? 3.5f : 7.f)) return;
			if(kind==Storm) {
				if(!shot.destination) shot.destination=target->GetFormID();
				return;
			}
			const auto mat = FLP::Catalog::Lookup(kind == Fire ? "ember" : "mist");
			const auto material = mat ? *mat : shot.material;
			const auto origin=WeaveSpatial::Torso(body->GetPosition());
			auto axis=WeaveSpatial::Torso(target->GetPosition())-origin;
			if(kind==Fire) {
				if(!(axis.Unitize()>0)) return;
				SurfaceFlow::Heat(owner,origin,axis,3.5,.1,1100,true);
				WeaveVisual::Illuminate(owner,{origin.x,origin.y,origin.z},false);
			}
			auto reachable=[&](RE::Actor* actor) {
				return AstralFire::FlameContact(owner,actor,origin,axis,3.5,1,true);
			};
			if (kind==Fire && !reachable(target)) { shot.effectCooldown=.2f; return; }
			RE::Actor* struck[3]{};
			auto* next = target;
			for (int i=0; next && i<3; ++i) {
				struck[i] = next;
				const auto point = next->GetPosition();
				VisualFx::OverlayBurst(point, material, .61f);
				// One short-range fire pulse or a shadow mark.
				if (kind == Shadow) {
					shot.markedEnemy = next->GetFormID();
					break;
				}
				const float amount = (kind == Fire ? 5.f : 7.f / (i+1)) * shot.damageScale;
				MaterialFx::Wound(next, std::min(amount,Config::Get().FluxMaxDamage()),material);
				if (i==2) break;
				next = nullptr;
				for (auto* other : Targeting::ActorsNearPoint(owner,shot.pos,3.5f,owner)) {
					if (other && other != body && other->IsHostileToActor(owner) &&
						other != struck[0] && other != struck[1] && reachable(other)) {
						next = other;
						break;
					}
				}
			}
			++shot.pulse;
			shot.effectCooldown = 1.25f;
		}

		// Actor AI owns movement and attacks. The spell follows its body, so
		// there is no second invisible projectile dealing contact damage.
		bool TickActor(Shot& shot, RE::Actor* owner, float dt)
		{
			auto& registry = SummonActors::live;
			const auto id = registry.Actor(shot.summonTicket);
			if (!id) {
				shot.bindWait -= dt;
				if (shot.bindWait > 0.f) return true;
				registry.Close(shot.summonTicket);
				shot.summonTicket = 0;
				REX::WARN("[Summon] VM did not bind actor for spell {:#x}; returning to spirit.", shot.spell);
				return false;
			}
			auto* body = RE::TESForm::LookupByID<RE::Actor>(id);
			if (!body || body->IsDead()) {
				shot.remaining = 0.f;
				return true;
			}
			if (!shot.tameApplied) {
				shot.tameApplied = true;
				SummonTames::Apply(body, shot.tame);
			}
			shot.pos = body->GetPosition();
			shot.remaining -= dt;
			shot.effectCooldown -= dt;
			AdvanceStorm(shot,owner,body,dt);
			TickSeal(shot,body,dt);
			if (shot.orders.armor>0.f) {
				const auto* av=RE::ActorValue::GetSingleton();
				if (av && av->health)
					body->RestoreActorValue(*av->health, 6.f*std::min(dt,shot.orders.armor));
			}
			shot.orders.Tick(dt);
			shot.decision -= dt;
			if (shot.decision <= 0.f) {
				shot.decision = .35f;
				RE::Actor* nearest = nullptr;
				float best = std::min(shot.leash, 24.f);
				for (auto* candidate : Targeting::ActorsNearPoint(owner, shot.pos, best, owner)) {
					if (!candidate || candidate == body || candidate == owner || candidate->IsDead() ||
						!candidate->IsHostileToActor(owner)) continue;
					const float range = shot.pos.GetDistance(candidate->GetPosition());
					if (range < best) {
						best = range;
						nearest = candidate;
					}
				}
				// A scan replaces all previous marks, including on an empty sweep.
				if (shot.wisp == SummonActors::Wisp::Scanner && shot.effectCooldown<=0.f) {
					shot.scanned.fill(0);
					unsigned count=0;
					VisualFx::OverlayBurst(MagicPoint(body,"MagicHead",shot.pos),shot.material,.75f);
					for (auto* foe : Targeting::ActorsNearPoint(owner,shot.pos,std::min(shot.leash,14.f),owner)) {
						if (!foe || foe==body || !foe->IsHostileToActor(owner)) continue;
						shot.scanned[count++]=foe->GetFormID();
						VisualFx::OverlayBurst(foe->GetPosition(),shot.material,.52f);
						if (count==shot.scanned.size()) break;
					}
					shot.effectCooldown=1.4f;
				}
				if (shot.wisp == SummonActors::Wisp::Decoy && shot.effectCooldown<=0.f) {
					VisualFx::OverlayBurst(MagicPoint(body,"MagicCore",shot.pos + RE::NiPoint3{0,0,.96f}),shot.material,.55f);
					shot.effectCooldown=1.05f;
				}
				registry.Target(shot.summonTicket, nearest ? nearest->GetFormID() : 0);
				if (shot.guide) shot.markedEnemy = nearest ? nearest->GetFormID() : 0;
				else if (!nearest || nearest->GetFormID()!=shot.markedEnemy || best>7.f) shot.markedEnemy=0;
				if(Possess::pilot!=id) PulseWisp(shot,owner,body,nearest,best);
				if (shot.wisp == SummonActors::Wisp::None && nearest && best <= 1.6f && shot.effectCooldown <= 0.f &&
					(!shot.payloads.empty() || shot.orders.drive>0.f)) {
					if (shot.orders.drive>0.f) {
						VisualFx::OverlayBurst(MagicPoint(body,(shot.pulse++%2) ? "MagicLeft" : "MagicRight",shot.pos),shot.material,.6f);
						MaterialFx::Wound(nearest,std::min(6.f,Config::Get().FluxMaxDamage()),shot.material);
					}
					if (!nearest->IsDead()) ApplyPayloads(owner, shot, nearest);
					shot.effectCooldown = shot.orders.drive>0.f ? .65f : 1.25f;
				}
			}
			if (shot.remaining <= 0.f) VisualFx::OverlayBurst(MagicPoint(body,"MagicCore",shot.pos), shot.material, 1.05f);
			return true;
		}

		void TickSummon(Shot& a_shot, float a_dt)
		{
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(a_shot.caster);
			auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(a_shot.spell);
			if (!caster || caster->IsDead()) {
				a_shot.remaining = 0.0f;
				return;
			}
			if (a_shot.gather > 0.f && a_shot.remaining <= a_shot.gather)
				REX::INFO("[Summon] spell {:#x}: life {:.2f}s ends before gather {:.2f}s.", a_shot.spell, a_shot.remaining, a_shot.gather);

			if (a_shot.gather > 0.f) {
				a_shot.gather -= a_dt;
				a_shot.remaining -= a_dt;
				if (a_shot.gather <= 0.f) {
					VisualFx::OverlayBurst(a_shot.pos, a_shot.material, .85f);
					const std::string_view id = a_shot.summonID;
					const auto* body = !id.empty() ? SummonActors::Find(id) : nullptr;
					if (!body) REX::INFO("[Summon] spell {:#x} '{}': no body in SummonActors; nothing spawned.", a_shot.spell, id);
					if (body) {
						auto* companion = body->companionNPC ? SFCF::Forms::ByEditorID(body->companionNPC) : nullptr;
						auto* form = companion ? companion : SFCF::Forms::ByEditorID(body->npc);
						if (!form) REX::INFO("[Summon] {}: npc form '{}' not found; nothing spawned.", id, body->companionNPC ? body->companionNPC : body->npc);
						if (form) {
							// Level class: a session copy of the creature (SummonTames); Xeno Master keeps only the number.
							// Papyrus PlaceAtMe refuses runtime-created forms, so the original record is placed
							// (disabled) and the bind (VmBridge SummonCommand) switches the actor to the copy.
							RE::TESForm* copy = nullptr;
							if (auto* npc = form->As<RE::TESNPC>()) copy = SummonTames::BaseFor(npc, a_shot.tame);
							auto pos = a_shot.pos;
							pos.z = a_shot.anchor.z + .12f;
							const auto token = SummonActors::live.Open();
							if (token && copy && copy != form) SummonActors::live.SetBase(token, copy->GetFormID());
							if (token && VmBridge::SpawnSummon(caster, form->GetFormID(), token,
								pos, companion ? body->companionScale : body->scale, a_shot.remaining)) {
								a_shot.summonTicket = token;
								a_shot.seal.companion = companion != nullptr;
								a_shot.wisp = SummonActors::WispType(body->name);
								a_shot.orders.construct = SummonActors::IsConstruct(body->name);
								a_shot.guide = body->name == "SpiritGuide" || a_shot.wisp == SummonActors::Wisp::Scout ||
									a_shot.wisp == SummonActors::Wisp::Elite;
								a_shot.bindWait = 2.5f;
								REX::INFO("[Summon] {} -> {} ticket {}", id, companion ? body->companionNPC : body->npc, token);
							} else {
								REX::INFO("[Summon] {}: {} (base {:08X}); nothing spawned.", id,
									token ? "SpawnSummon refused" : "no ticket", form->GetFormID());
								if (token) SummonActors::live.Close(token);
							}
						}
					}
				}
				return;
			}
			if (a_shot.summonTicket && TickActor(a_shot, caster, a_dt)) return;
			a_shot.linger = std::max(0.f, a_shot.linger - a_dt);
			a_shot.orbit += a_dt;
			const auto home = (a_shot.linger > 0.f ? a_shot.anchor : caster->GetPosition()) + RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			RE::Actor* prey = nullptr;
			float      best = a_shot.leash;
			for (auto* actor : Targeting::HostilesInRange(caster, a_shot.leash, nullptr)) {
				if (!actor) {
					continue;
				}
				const float dist = a_shot.pos.GetDistance(actor->GetPosition());
				if (dist < best) {
					best = dist;
					prey = actor;
				}
			}

			RE::NiPoint3 dest = home;
			float        cruise = std::clamp(a_shot.speed, 2.6f, 10.0f);  // m/s
			if (prey) {
				dest = prey->GetPosition();
				dest.z += 0.71f;
			} else {
				const float ang = a_shot.orbit;
				dest = home + RE::NiPoint3{
					std::cos(ang) * 1.6f,
					std::sin(ang) * 1.6f,
					std::sin(ang * 0.7f) * 0.4f
				};
				cruise *= 0.55f;
			}

			auto dir = dest - a_shot.pos;
			if (const float distance = dir.Unitize(); distance > 0.f) {
				a_shot.dir = dir;
				a_shot.pos = a_shot.pos + dir * SummonMotion::Step(distance, cruise, a_dt);
			}

			if (prey && !IsImmune(a_shot, prey->GetFormID()) && a_shot.pos.GetDistance(prey->GetPosition()) <= a_shot.radius + 0.79f) {
				Wound(caster, a_shot, prey, 0.55f);
				VisualFx::OverlayBurst(prey->GetPosition(), a_shot.material, 0.7f);
			}

			a_shot.sinceTrail += a_dt;
			if (a_shot.sinceTrail >= 0.08f) {
				a_shot.sinceTrail = 0.0f;
				Trail(a_shot);
			}

			a_shot.remaining -= a_dt;
			if (a_shot.remaining <= 0.0f) {
				VisualFx::OverlayBurst(a_shot.pos, a_shot.material, 1.05f);
				if (spell) {
					PlaceResidue(spell, caster);
				}
			}
		}

		bool CommandConstruct(RE::Actor* owner, SummonActors::Order order, const Profile& profile, SpellCraft::DeliveryTuning tuning)
		{
			using enum SummonActors::Order;
			auto focus=owner->GetPosition();
			const bool placed=(owner->IsPlayerRef() || PlaceAim::mouthPoint) && PlaceAim::TakePoint(focus);
			float best=(placed ? 4.f : 24.f) * (order == Detonate ? 1.f : tuning.extent);
			Shot* selected=nullptr;
			for (auto& shot : g_live) {
				if (!shot.orders.construct || !shot.summonTicket || shot.caster!=owner->GetFormID()) continue;
				const auto id=SummonActors::live.Actor(shot.summonTicket);
				auto* body=id ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr;
				if (!body || body->IsDead()) continue;
				const auto pos=body->GetPosition();
				if (!shot.orders.Eligible(shot.caster,owner->GetFormID(),shot.remaining,pos.GetDistance(owner->GetPosition()))) continue;
				const float distance=pos.GetDistance(focus);
				if (distance<=best) {
					best=distance;
					selected=&shot;
					shot.pos=pos;
				}
			}
			if (!selected) return false;
			const auto pos=selected->pos;
			const auto mat=ResolveMaterial(profile);
			switch (order) {
			case Overdrive:
				selected->orders.drive=6.f * tuning.secondary;
				selected->effectCooldown=0.f;
				break;
			case Reinforce:
				selected->orders.armor=6.f * tuning.secondary;
				break;
			case Transfer:
				for (auto& shot : g_live)
					if (shot.caster==owner->GetFormID()) shot.orders.link=0.f;
				selected->orders.link=8.f * tuning.secondary;
				break;
			case Detonate:
				// Retire before any impact callbacks. The VM removes the bound actor.
				selected->remaining=0.f;
				ReleaseSeal(*selected);
				Possess::Retire(SummonActors::live.Actor(selected->summonTicket));
				SummonActors::live.Close(selected->summonTicket);
				selected->summonTicket=0;
				for (auto* foe : Targeting::ActorsNearPoint(owner,pos,5.f * tuning.extent,owner)) {
					if (!foe || foe==owner || foe->IsDead() || !foe->IsHostileToActor(owner)) continue;
					const auto range=pos.GetDistance(foe->GetPosition());
					const float radius = 5.f * tuning.extent;
					if (range<radius) MaterialFx::Wound(foe,std::min(45.f*tuning.secondary*(1.f-range/radius),Config::Get().FluxMaxDamage()),mat);
				}
				break;
			default: return false;
			}
			VisualFx::OverlayBurst(pos,mat,order==Detonate ? 2.5f : 1.f);
			return true;
		}

		void FireSummon(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads,
			const Profile&                     a_profile,
			std::uint32_t                      a_projectiles,
			const RE::NiPoint3*                impact = nullptr)
		{
			// Summons gather above the aim marker when one was confirmed (PlaceAim).
			RE::NiPoint3 base = impact ? *impact : a_caster->GetPosition();
			const bool marked = impact || ((a_caster->IsPlayerRef() || PlaceAim::mouthPoint) && PlaceAim::TakePoint(base));
			const auto origin = base + RE::NiPoint3{ 0.0f, 0.0f, 1.15f };
			const auto heading = AimFrom(a_caster, origin);
			std::uint32_t count = std::max<std::uint32_t>(1, a_profile.summons);
			if (a_profile.cluster) {
				count += 1;
			}
			count = std::max(count, std::max<std::uint32_t>(1, a_projectiles));
			const std::string_view name=SpellEditorID(a_spell);
			count=SummonActors::PackSize(name,count);
			const auto limit = Config::Get().FluxMaxLive();
			if (g_live.size() >= limit) { REX::INFO("[Summon] fire {}: live summons at the limit ({}).", name, limit); return; }
			count = std::min(count, static_cast<std::uint32_t>(limit - g_live.size()));
			const auto tuning = SpellForms::TuningFor(a_spell, 'S');
			const float life = std::max(a_profile.life, a_profile.fieldDuration);
			// Tame balance: the creature's tier and the cast's power (charge, modifier runes, trigger patch)
			// set level class, stats and an extra Essence cost on the creature's own curve.
			SummonTames::Plan tame{};
			if (const auto* body = SummonActors::Find(name)) {
				const char* npc = body->companionNPC ? body->companionNPC : body->npc;
				tame = SummonTames::For(body->name, npc ? npc : "", LiveProjectile::TuneDamageMult());
				if (tame.valid && tame.essence > 0.f && a_caster == Essence::PlayerActor()) {
					const float extra = Essence::SpellCost(a_caster, tame.essence * static_cast<float>(count));
					if (!Essence::Spend(a_caster, extra)) {
						REX::INFO("[FluxTames] {}: {:.0f} extra Essence not available; weakest summon instead.", name, extra);
						tame = SummonTames::For(body->name, npc ? npc : "", 1e-6f);  // power = powerRange low end
					}
				}
			}
			REX::INFO("[Summon] fire '{}': {} summon(s), tame {} (power {:.2f}, level {}), live {}/{}.", name, count,
				tame.valid ? "yes" : "no", tame.power, tame.level, g_live.size(), limit);
			for (std::uint32_t i = 0; i < count; ++i) {
				const float ang = (6.2831853f * static_cast<float>(i)) / static_cast<float>(count);
				RE::NiPoint3 right{ -heading.y, heading.x, 0.0f };
				if (right.Unitize() <= 0.0f) {
					right = { 1.0f, 0.0f, 0.0f };
				}
				const auto spawn = origin + (right * (std::cos(ang) * 1.0f)) +
					(heading * (std::sin(ang) * 0.57f));
				auto shot = MakeShot(a_caster, a_spell, a_payloads, a_profile, spawn, heading);
				shot.mode = Mode::kSummon;
				shot.summonID = name;
				shot.familiar = name=="Arc_Spell_FluxSummonFamiliar";
				shot.tame = tame;
				shot.speed = std::clamp(a_profile.speed, 3.1f, 10.0f);  // m/s
				shot.mass = std::max(a_profile.mass, 16.0f);
				shot.remaining = (shot.familiar ? 60.f : std::clamp(life, 6.0f, 18.0f)) * tuning.secondary;
				shot.orbit = ang;
				shot.anchor = base;
				shot.gather = SummonMotion::Gather(i, count);
				shot.linger = marked ? 1.25f : 0.f;
				shot.remaining += shot.gather;
				shot.leash = std::max(a_profile.leash, 13.0f) * tuning.extent;  // metres
				g_live.push_back(std::move(shot));
			}
			VisualFx::OverlayBurst(origin, ResolveMaterial(a_profile), 1.2f);
			PlaceResidue(a_spell, a_caster);
		}

		void FireBloom(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads,
			const Profile&                     a_profile)
		{
			(void)Bloom::Fire(a_caster, a_spell, 1, a_payloads);
			auto origin = a_caster->GetPosition();
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				origin = target->GetPosition();
			}
			VisualFx::OverlayBurst(origin, ResolveMaterial(a_profile), 1.6f);
			PlaceResidue(a_spell, a_caster);
		}

		void FireField(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads,
			const Profile&                     a_profile)
		{
			RE::NiPoint3 at = a_caster->GetPosition();
			// Two-pull aim marker (PlaceAim): the confirmed floor point wins.
			if (RE::NiPoint3 marked; PlaceAim::TakePoint(marked)) {
				at = marked;
			} else if (auto* target = Targeting::CombatTarget(a_caster)) {
				at = target->GetPosition();
			} else {
				const auto origin = a_caster->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 1.3f };
				at = origin + (AimFrom(a_caster, origin) * a_profile.fieldRadius);
			}
			(void)Field::AtPoint(
				a_caster,
				a_spell,
				at,
				1,
				a_payloads,
				a_profile.fieldDuration);
			PlaceResidue(a_spell, a_caster);
		}
	}

#include "PossessBar.inl"

    static bool OwnSummon(RE::Actor* p, std::uint32_t id) {
        return std::any_of(g_live.begin(),g_live.end(),[&](const Shot& pet){
            return pet.mode==Mode::kSummon && pet.remaining>0 && pet.caster==p->GetFormID() &&
                pet.summonTicket && SummonActors::live.Actor(pet.summonTicket)==id;
        });
    }

    static void TrackBody(RE::Actor* body) {
        const auto pos=body->GetPosition();
        Possess::anchor.Track(body->GetFormID(),body->parentCell->GetFormID(),pos.x,pos.y,pos.z);
    }

    static void ReturnFromSummon(float dt) {
        auto& exit=Possess::pending;
        if (!exit.body) return;
        auto* p=Essence::PlayerActor();
        if (!p || !p->parentCell || p->IsDead() || Possess::actor.load() ||
            GaleForm::thorn.load() || GaleForm::shifted.load()) { exit={}; return; }
        auto* old=RE::TESForm::LookupByID<RE::Actor>(exit.body);
        const RE::NiPoint3 at{exit.x,exit.y,exit.z};
        const bool occupied=old && !old->IsDisabled() && old->parentCell==p->parentCell &&
            old->GetPosition().GetDistance(at)<.85f;
        if (!exit.Ready(p->parentCell->GetFormID(),occupied,dt)) return;
        // A flying summon may have vanished over a drop. Never move into open air.
        const auto ground=WorldRay::CastFor(p,at+RE::NiPoint3{0,0,.45f},at-RE::NiPoint3{0,0,3.f});
        if (!ground.queried || !ground.hit || !(ground.normal.z>=.65f) ||
            !(ground.point.GetDistance(at)<=3.05f)) return;
        const auto feet=ground.point+RE::NiPoint3{0,0,.08f};
        for (const auto offset : {RE::NiPoint3{},RE::NiPoint3{.32f,0,0},RE::NiPoint3{-.32f,0,0},
                                  RE::NiPoint3{0,.32f,0},RE::NiPoint3{0,-.32f,0}}) {
            const auto clear=WorldRay::CastFor(p,feet+offset+RE::NiPoint3{0,0,.18f},
                                                feet+offset+RE::NiPoint3{0,0,2.f});
            if (!clear.queried || clear.hit) return;
        }
        p->SetPosition(feet,true);
    }

    static bool Companion(RE::Actor* p,RE::Actor* a) {
        if(!p || !a || a==p || !p->parentCell || a->parentCell!=p->parentCell ||
           !a->race || a->IsDisabled() || a->IsDead() || a->IsHostileToActor(p)) return false;
        const auto id=a->GetFormID();
        const bool own=OwnSummon(p,id);
        const auto base=a->GetBaseObject();
        const bool kitten=base && RoboKitten::IsKittenActor(a) &&
            SFCF::EditorIDIndex::EditorIDOf(base->GetFormID())=="Arc_NPC_RoboKitten";
        return Possess::Eligible(own,kitten,FFR::Game::IsPlayerTeammate(a),SFCF::EditorIDIndex::EditorIDOf(id));
    }

    bool PossessCompanion(RE::Actor* p,RE::SpellItem* spell) {
        if(Possess::actor.load() || CMT::IsMounted() || !p || !p->IsPlayerRef() || p->IsDead() || GaleForm::thorn.load() || GaleForm::shifted.load()) return false;
        CreatureBar::PumpDatabase();
        if(CreatureBar::building.valid()){ VmBridge::NotifyHud("Possess: creature database still loading");return false; }
        const auto tune=SpellForms::TuningFor(spell,'v');
        RE::NiPoint3 eye{},dir{};
        if(!FLP::Emit::AimLook(p,eye,dir) || !(dir.Unitize()>0)) return false;
        const float reach=15.f*tune.extent;
        float best=1e6f;
        RE::Actor* wanted=nullptr;
        for(auto* a:Targeting::ActorsNearPoint(p,p->GetPosition(),reach,p)){
            if(!Companion(p,a)) continue;
            RE::NiPoint3 center{};
            float radius{};
            {
                const auto lock=a->loadedData.LockRead();
                auto* data=*lock;
                if(!data || !data->data3D) continue;
                center=data->data3D->worldBound.center;
                radius=std::clamp(data->data3D->worldBound.radius*.65f,.25f,1.5f);
            }
            const auto v=center-eye;
            const float depth=v.x*dir.x+v.y*dir.y+v.z*dir.z;
            if(!(depth>0 && depth<best) || !((v-dir*depth).SqrLength()<=radius*radius)) continue;
            const auto hit=WorldRay::CastFor(p,eye,center);
            if(!hit.queried || (hit.hit && hit.distance+radius<eye.GetDistance(center))) continue;
            best=depth; wanted=a;
        }
        if(!wanted){VmBridge::NotifyHud("Possess: aim at your summon, active Xeno companion or Robo Kitten");return false;}
        if(!VmBridge::CastSpell(p,spell,p)) return false;
        Possess::Reset();
        if (OwnSummon(p,wanted->GetFormID())) TrackBody(wanted);
        Possess::left=Possess::Duration(Conduit::Rank(p),tune.secondary);
        const auto* camera=RE::PlayerCamera::GetSingleton();
        Possess::firstPerson=camera && camera->IsInFirstPerson();
        Possess::actor.store(wanted->GetFormID());
        VisualFx::OverlayBurst(wanted->GetPosition(),ResolveMaterial(ProfileFor(spell)),.65f);
        return true;
    }

    bool SummonAt(RE::Actor* caster, std::string_view id, const RE::NiPoint3& point)
	{
		if (!caster || caster->IsDead() || !Config::Get().FluxEnabled() ||
		    !SummonActors::Find(id) || g_live.size() >= Config::Get().FluxMaxLive()) return false;
		if (!g_loaded) LoadProfiles();
		const auto profile = g_profiles.find(std::string(id));
		if (profile == g_profiles.end() || profile->second.mode != Mode::kSummon) return false;
		if (id == "Arc_Spell_FluxSummonFamiliar" &&
		    std::any_of(g_live.begin(),g_live.end(),[&](const Shot& pet) {
			    return pet.familiar && pet.caster==caster->GetFormID() && pet.remaining>0.f;
		    })) return false;
		// The projectile itself must never become a summon attack payload.
		auto* spell = SFCF::Forms::ByEditorID<RE::SpellItem>(std::string(id));
		if (!spell) {
			spell = SpellForms::Get(SpellDB::FormRune(id));
			if (spell) SpellForms::NoteCast(spell);
		}
		if (!spell || SpellEditorID(spell) != id) return false;
		FireSummon(caster,spell,nullptr,profile->second,1,&point);
		return true;
	}

	void Init()
	{
		LoadProfiles();
        CreatureBar::StartDatabase();
	}

	const char* ModeName(RE::SpellItem* a_spell)
	{
		if (!a_spell) {
			return "bolt";
		}
		if (!g_loaded) {
			LoadProfiles();
		}
		return DeliveryName(ProfileFor(a_spell).mode);
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		const auto& cfg = Config::Get();
		if (!cfg.FluxEnabled() || !a_caster || !a_spell) {
			return false;
		}
		if (!g_loaded) {
			LoadProfiles();
		}
		// Deploy Turret consumes a device slot, independent of the spirit pool.
		const auto id = SpellEditorID(a_spell);
		if (!id.empty() && SummonMotion::IsDeployment(id))
			return Device::Fire(a_caster, a_spell, a_projectiles, a_payloads);
		const auto order=!id.empty() ? SummonActors::OrderFor(id) : SummonActors::Order::None;
		if (order!=SummonActors::Order::None)
			return !a_caster->IsDead() && CommandConstruct(a_caster,order,ProfileFor(a_spell),
				SpellForms::TuningFor(a_spell, order == SummonActors::Order::Detonate ? 'X' : 'O'));
		if (id=="Arc_Spell_FluxSummonFamiliar" &&
			std::any_of(g_live.begin(),g_live.end(),[&](const Shot& pet) {
				return pet.familiar && pet.caster==a_caster->GetFormID() && pet.remaining>0.f;
			})) return false;
		if (g_live.size() >= cfg.FluxMaxLive()) {
			return false;
		}

		// Work on a cast-local copy. Never change another recipe or the preset.
		auto profile = ProfileFor(a_spell);
		if (profile.mode == Mode::kBolt) {
			const auto t = SpellForms::TuningFor(a_spell, 'B');
			profile.speed *= t.extent;
			profile.life *= t.secondary;
			if (t.homing) profile.homing = t.homing == 2;
			if (t.burst) profile.groundburst = t.burst == 2;
			profile.pierce += t.pierce;
		} else if (profile.mode == Mode::kBeam || profile.mode == Mode::kBreath) {
			const auto t = SpellForms::TuningFor(a_spell, profile.mode == Mode::kBeam ? 'E' : 'H');
			profile.coneRange *= t.extent;
			if (profile.mode == Mode::kBreath) profile.coneDegrees *= t.secondary;
		}
		switch (profile.mode) {
		case Mode::kRepair:
			return Repair::Fire(a_caster, a_spell, a_projectiles, a_payloads);
		case Mode::kField:
			FireField(a_caster, a_spell, a_payloads, profile);
			return true;
		case Mode::kBloom:
			FireBloom(a_caster, a_spell, a_payloads, profile);
			return true;
		case Mode::kCloak:
			return Cloak::Fire(a_caster, a_spell, a_projectiles, a_payloads);
		case Mode::kWard:
			return Ward::Fire(a_caster, a_spell, a_projectiles, a_payloads);
		case Mode::kSummon:
			FireSummon(a_caster, a_spell, a_payloads, profile, a_projectiles);
			return true;
		case Mode::kBeam:
		case Mode::kBreath:
		case Mode::kBolt:
			break;
		}

		auto origin = Muzzle::From(a_caster, a_caster->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 1.3f });
		auto       dir = AimFrom(a_caster, origin);
		if (profile.mode == Mode::kBeam || profile.mode == Mode::kBreath) {
			auto shot = MakeShot(a_caster, a_spell, a_payloads, profile, origin, dir);
			if (profile.mode == Mode::kBeam) shot.beamWidth = SpellForms::TuningFor(a_spell, 'E').secondary;
			shot.remaining = profile.mode == Mode::kBreath ? 0.45f : 8.0f;
			g_live.push_back(std::move(shot));
			return true;
		}

		const std::uint32_t n = std::max<std::uint32_t>(1, a_projectiles);
		RE::TESFormID conduit{};
		for (const auto& shot : g_live) {
			if (shot.orders.link<=0.f || shot.remaining<=0.f || shot.caster!=a_caster->GetFormID()) continue;
			const auto idBody=SummonActors::live.Actor(shot.summonTicket);
			auto* body=idBody ? RE::TESForm::LookupByID<RE::Actor>(idBody) : nullptr;
			if (!body || body->IsDead() || body->GetPosition().GetDistance(a_caster->GetPosition())>24.f) continue;
			conduit=idBody;
			origin=MagicPoint(body,"MagicCast",body->GetPosition()+RE::NiPoint3{0,0,1.25f});
			dir=AimFrom(a_caster,origin);
			break;
		}
		const std::uint32_t extra = profile.cluster ? 2 : 0;
		for (std::uint32_t i = 0; i < n + extra; ++i) {
			auto spread = dir;
			if (i > 0) {
				const float yaw = (static_cast<float>(i) - 1.0f) * 0.12f;
				spread.x += std::sin(yaw) * 0.15f;
				spread.y += std::cos(yaw) * 0.05f;
			}
			const auto before=g_live.size();
			SpawnBolt(a_caster, a_spell, a_payloads, profile, origin, spread);
			if (conduit && g_live.size()>before) MakeImmune(g_live.back(),conduit,1.f);
		}
		return true;
	}

    void Update(float a_seconds)
    {
        CreatureBar::PumpDatabase();
        ReturnFromSummon(a_seconds);
        if (auto id=Possess::actor.load()) {
            auto* p=Essence::PlayerActor();
            auto* body=RE::TESForm::LookupByID<RE::Actor>(id);
            if (!p || p->IsDead() || !p->parentCell || GaleForm::thorn.load() || GaleForm::shifted.load())
                Possess::End();
            else if (Possess::anchor.body==id && (!body || body->IsDisabled() || body->IsDead() || !OwnSummon(p,id)))
                Possess::Retire(id);
            else if (!Companion(p,body)) Possess::End();
            else if (Possess::anchor.body==id) TrackBody(body);
        }
		// A Xeno Master capture device hit a summon: once per summon, give it time for another throw.
		for (const auto hit : FluxCapture::TakeCaptureHits()) {
			for (auto& shot : g_live) {
				if (shot.mode != Mode::kSummon || !shot.summonTicket || shot.captureGrace || shot.remaining <= 0.f ||
					SummonActors::live.Actor(shot.summonTicket) != hit) continue;
				shot.captureGrace = true;
				shot.remaining += kCaptureGrace;
				REX::INFO("[FluxCapture] capture device hit summon {:08X} (ticket {}): +{:.0f} s", hit, shot.summonTicket,
					kCaptureGrace);
			}
		}
        const auto possessed=Possess::actor.load();
        CreatureBar::Update(possessed?Essence::PlayerActor():nullptr,
            possessed?RE::TESForm::LookupByID<RE::Actor>(possessed):nullptr,a_seconds);
        if (Possess::actor.load() && !Possess::anchor.body) Possess::Tick(a_seconds,true);
		if (g_live.empty() || a_seconds <= 0.0f) {
			return;
		}
		for (auto& shot : g_live) {
			if (shot.remaining<=0.f) continue;
			for (auto& entry : shot.immune) {
				entry.remaining = std::max(0.0f, entry.remaining - a_seconds);
			}
			switch (shot.mode) {
			case Mode::kBeam:
				TickBeam(shot, a_seconds);
				break;
			case Mode::kBreath:
				TickBreath(shot, a_seconds);
				break;
			case Mode::kSummon:
				TickSummon(shot, a_seconds);
				if (shot.summonTicket && shot.remaining <= 0.f) {
					ReleaseSeal(shot);
					Possess::Retire(SummonActors::live.Actor(shot.summonTicket));
					SummonActors::live.Close(shot.summonTicket);
				}
				break;
			default:
				TickBolt(shot, a_seconds);
				break;
			}
		}
        // If both timers expire this frame the disappearing host takes priority.
        if (Possess::anchor.body) Possess::Tick(a_seconds,true);
		g_live.erase(
			std::remove_if(
				g_live.begin(),
				g_live.end(),
				[](const Shot& a_shot) { return a_shot.remaining <= 0.0f; }),
			g_live.end());
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	void Collapse()
	{
        Possess::Retire(Possess::actor.load());
        Possess::End();
		for (auto& shot : g_live) {
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(shot.caster);
			auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(shot.spell);
			ImpactWorld(shot, caster, shot.pos);
			if (spell && caster) {
				PlaceResidue(spell, caster);
			}
		}
		for (auto& shot : g_live) ReleaseSeal(shot);
		SummonActors::live.Clear();
		g_live.clear();
	}

	void Clear()
	{
        CreatureBar::Stop();
        Possess::Reset();
		for (auto& shot : g_live) ReleaseSeal(shot);
		SummonActors::live.Clear();
		g_live.clear();
	}
}
