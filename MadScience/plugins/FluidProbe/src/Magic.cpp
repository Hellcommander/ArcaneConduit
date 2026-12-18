#include "Magic.h"

#include "Dip.h"
#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"
#include "Util/Detour.h"
#include "Util/Ini.h"
#include "Util/MainThread.h"
#include "Util/Memory.h"
#include "Util/SigScan.h"

#include "Magitech/Cassiopeia.h"
#include "Magitech/UnifyingForce.h"

#include "RE/A/ActiveEffect.h"
#include "RE/A/Actor.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BSFixedString.h"
#include "RE/E/EffectSetting.h"
#include "RE/E/Events.h"
#include "RE/F/FormTypes.h"
#include "RE/M/MagicItem.h"
#include "RE/M/MagicSystem.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REL/Relocation.h"
#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstring>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace FLP::Magic
{
	namespace
	{
		constexpr auto kIniName = "FluidProbe.ini"sv;

		struct Recipe
		{
			std::uint32_t material{ 0 };
			std::uint32_t second{ ~0u };
			std::uint32_t count{ 256 };
			std::uint32_t secondCount{ 0 };
			float         speed{ 4.0f };
			float         secondSpeed{ 2.4f };
			float         breakDamage{ 28.0f };
			float         breakRadius{ 160.0f };
			std::uint32_t streamCount{ 24 };
			float         streamSpeed{ 3.2f };
			float         pulseSeconds{ 0.12f };
			float         streamBreak{ 6.0f };
			float         streamRadius{ 56.0f };
			float         lifetime{ 0.0f };
		};

		struct GrowSettings
		{
			float         startFill{ 0.15f };
			float         endFill{ 1.0f };
			float         morphSeconds{ 3.0f };
			bool          shrinkOnFinish{ true };
			float         shrinkSeconds{ 1.8f };
			std::uint32_t splashCount{ 0 };
		};

		enum class Kind
		{
			None,
			Blast,
			Stream,
			Spray,
			Drip,
			Splash,
			React,
			Break,
			Shatter,
			Limb,
			Cripple,
			Grow
		};

		enum class StreamMode : std::uint8_t
		{
			Toward,
			Spray,
			Drip
		};

		struct LiveStream
		{
			RE::ActiveEffect* effect{ nullptr };
			std::uint32_t     casterID{ 0 };
			std::uint32_t     targetID{ 0 };
			std::uint32_t     spellID{ 0 };
			std::uint32_t     material{ 0 };
			std::uint32_t     second{ ~0u };
			std::uint32_t     count{ 24 };
			std::uint32_t     secondCount{ 0 };
			float             speed{ 3.2f };
			float             secondSpeed{ 2.4f };
			float             pulse{ 0.12f };
			float             accum{ 0.0f };
			float             breakDamage{ 6.0f };
			float             breakRadius{ 56.0f };
			StreamMode        mode{ StreamMode::Toward };
			float             lifetime{ 0.0f };
		};

		struct LiveGrow
		{
			RE::ActiveEffect* effect{ nullptr };
			std::uint32_t     refID{ 0 };
			bool              shrinkOnFinish{ true };
			float             shrinkSeconds{ 1.8f };
		};

		struct Recent
		{
			std::string key;
			float       x{ 0.0f };
			float       y{ 0.0f };
			float       z{ 0.0f };
			std::chrono::steady_clock::time_point when{};
		};

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESHitEvent& a_event,
				RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				OnHit(a_event);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class ApplySink final : public RE::BSTEventSink<RE::TESMagicEffectApplyEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESMagicEffectApplyEvent& a_event,
				RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override
			{
				OnApply(a_event);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class LoadedSink final : public RE::BSTEventSink<RE::TESObjectLoadedEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESObjectLoadedEvent& a_event,
				RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
			{
				if (!a_event.loaded) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const auto id = a_event.formID;
				if (!SFCF::MainThread::Available()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				SFCF::MainThread::Post([id]() {
					if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id)) {
						OnLoaded(ref);
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class FinishSink final : public RE::BSTEventSink<RE::TESActiveEffectApplyFinishEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESActiveEffectApplyFinishEvent& a_event,
				RE::BSTEventSource<RE::TESActiveEffectApplyFinishEvent>*) override
			{
				OnApplyFinish(a_event);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class RemovedSink final : public RE::BSTEventSink<RE::TESActiveEffectRemovedEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESActiveEffectRemovedEvent& a_event,
				RE::BSTEventSource<RE::TESActiveEffectRemovedEvent>*) override
			{
				OnRemoved(a_event);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class CastSink final : public RE::BSTEventSink<RE::TESSpellCastEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESSpellCastEvent& a_event,
				RE::BSTEventSource<RE::TESSpellCastEvent>*) override
			{
				OnCast(a_event);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class CastFailSink final : public RE::BSTEventSink<RE::TESSpellCastFailureEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESSpellCastFailureEvent& a_event,
				RE::BSTEventSource<RE::TESSpellCastFailureEvent>*) override
			{
				OnCastFail(a_event);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class PlayerEffectSink final : public RE::BSTEventSink<RE::TESPlayerActiveEffectEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESPlayerActiveEffectEvent& a_event,
				RE::BSTEventSource<RE::TESPlayerActiveEffectEvent>*) override
			{
				OnPlayerEffect(a_event);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class LimbCrippleSink final : public RE::BSTEventSink<RE::TESLimbCrippleEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESLimbCrippleEvent& a_event,
				RE::BSTEventSource<RE::TESLimbCrippleEvent>*) override
			{
				OnLimbCripple(a_event);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		std::mutex                                g_mutex;
		std::unordered_map<std::string, Recipe>   g_recipes;
		std::unordered_map<std::uint32_t, std::string> g_forms;
		std::vector<Recent>                       g_recent;
		std::vector<LiveStream>                   g_streams;
		std::vector<LiveGrow>                     g_grows;
		HitSink                                   g_hitSink;
		ApplySink                                 g_applySink;
		LoadedSink                                g_loadedSink;
		FinishSink                                g_finishSink;
		RemovedSink                               g_removedSink;
		CastSink                                  g_castSink;
		CastFailSink                              g_castFailSink;
		PlayerEffectSink                          g_playerEffectSink;
		LimbCrippleSink                           g_limbSink;
		GrowSettings                              g_grow{};
		Recipe                                    g_limb{};
		bool                                      g_enabled{ true };
		bool                                      g_nativeStreams{ true };
		bool                                      g_nativeSplash{ true };
		bool                                      g_nativeReact{ true };
		bool                                      g_nativeBreak{ true };
		bool                                      g_nativeLimbs{ true };
		bool                                      g_nativeGrow{ true };
		float                                     g_reactMorph{ 0.5f };
		bool                                      g_started{ false };
		float                                     g_dedupRadius{ 96.0f };
		float                                     g_dedupSeconds{ 0.35f };

		struct MappedKind
		{
			Kind        kind{ Kind::None };
			std::string stem;
		};
		std::unordered_map<std::string, MappedKind> g_mapped;

		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string out{ a_text };
			for (auto& c : out) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return out;
		}

		[[nodiscard]] std::string Trim(std::string_view a_text)
		{
			std::size_t a = 0;
			std::size_t b = a_text.size();
			while (a < b && std::isspace(static_cast<unsigned char>(a_text[a]))) {
				++a;
			}
			while (b > a && std::isspace(static_cast<unsigned char>(a_text[b - 1]))) {
				--b;
			}
			return std::string{ a_text.substr(a, b - a) };
		}

		[[nodiscard]] std::uint32_t ResolveMat(std::string_view a_name, std::uint32_t a_fallback)
		{
			const auto key = Lower(Trim(a_name));
			if (key.empty() || key == "none" || key == "-1") {
				return a_fallback;
			}
			if (const auto id = Catalog::Lookup(key)) {
				return *id;
			}
			return a_fallback;
		}

		void Seed(std::string a_key, Recipe a_recipe)
		{
			g_recipes.emplace(Lower(std::move(a_key)), a_recipe);
		}

		void SeedDefaults()
		{
			Seed("water", { 0, ~0u, 384, 0, 4.0f, 2.4f, 12.0f, 120.0f });
			Seed("oil", { 1, ~0u, 280, 0, 2.2f, 2.4f, 16.0f, 140.0f });
			Seed("oilfire", { 1, 2, 280, 96, 2.2f, 2.4f, 24.0f, 140.0f });
			Seed("lava", { 2, ~0u, 160, 0, 2.8f, 2.4f, 36.0f, 128.0f });
			Seed("acid", { 3, ~0u, 220, 0, 4.0f, 2.4f, 32.0f, 140.0f });
			Seed("blood", { 10, ~0u, 200, 0, 2.6f, 2.4f, 18.0f, 110.0f });
			Seed("glass", { 7, ~0u, 200, 0, 3.6f, 2.4f, 40.0f, 120.0f });
			Seed("salt", { 27, ~0u, 240, 0, 3.2f, 2.4f, 20.0f, 128.0f });
			Seed("plasma", { 20, ~0u, 180, 0, 5.0f, 2.4f, 22.0f, 96.0f });
			Seed("bleach", { 37, ~0u, 160, 0, 3.8f, 2.4f, 18.0f, 120.0f });
			Seed("volatile", { 16, 2, 200, 48, 4.4f, 2.4f, 26.0f, 132.0f });
			Seed("magnetite", { 28, ~0u, 180, 0, 2.4f, 2.4f, 22.0f, 112.0f });
			// Dual-reagent reaction flasks. Fire() splashes both then
			// Morph::ReactRadius on tagged meshes (same pairs as ReactionDelta).
			Seed("bleachacid", { 37, 3, 140, 80, 3.8f, 4.0f, 28.0f, 148.0f });
			Seed("mercuryamalgam", { 19, 36, 120, 48, 2.6f, 2.2f, 18.0f, 112.0f });
			Seed("acidcopper", { 3, 34, 180, 64, 4.0f, 2.4f, 30.0f, 136.0f });
			Seed("saltbrine", { 27, 0, 200, 160, 3.2f, 4.0f, 18.0f, 132.0f });
			Seed("plasmasilver", { 20, 33, 140, 48, 5.0f, 2.6f, 24.0f, 104.0f });
			Seed("paperfire", { 2, 32, 120, 80, 2.8f, 2.4f, 34.0f, 128.0f });
		}

		void OverlaySection(const SFCF::Ini& a_ini, std::string_view a_section, Recipe& a_out)
		{
			const auto mat = a_ini.GetString(a_section, "Material", "");
			if (!mat.empty()) {
				a_out.material = ResolveMat(mat, a_out.material);
			}
			const auto second = a_ini.GetString(a_section, "Second", "");
			if (!second.empty()) {
				a_out.second = ResolveMat(second, ~0u);
			}
			a_out.count = static_cast<std::uint32_t>((std::max)(
				std::int64_t{ 0 }, a_ini.GetInt(a_section, "Count", static_cast<std::int64_t>(a_out.count))));
			a_out.secondCount = static_cast<std::uint32_t>((std::max)(
				std::int64_t{ 0 }, a_ini.GetInt(a_section, "SecondCount", static_cast<std::int64_t>(a_out.secondCount))));
			a_out.speed = std::max(0.1f, a_ini.GetFloat(a_section, "Speed", a_out.speed));
			a_out.secondSpeed = std::max(0.1f, a_ini.GetFloat(a_section, "SecondSpeed", a_out.secondSpeed));
			a_out.breakDamage = std::max(0.0f, a_ini.GetFloat(a_section, "BreakDamage", a_out.breakDamage));
			a_out.breakRadius = std::max(0.0f, a_ini.GetFloat(a_section, "BreakRadius", a_out.breakRadius));
			a_out.lifetime = a_ini.GetFloat(a_section, "Lifetime", a_out.lifetime);
		}

		void OverlayStream(const SFCF::Ini& a_ini, std::string_view a_section, Recipe& a_out)
		{
			a_out.streamCount = static_cast<std::uint32_t>((std::max)(
				std::int64_t{ 0 }, a_ini.GetInt(a_section, "Count", static_cast<std::int64_t>(a_out.streamCount))));
			a_out.streamSpeed = std::max(0.1f, a_ini.GetFloat(a_section, "Speed", a_out.streamSpeed));
			a_out.pulseSeconds = std::max(0.04f, a_ini.GetFloat(a_section, "PulseSeconds", a_out.pulseSeconds));
			a_out.streamBreak = std::max(0.0f, a_ini.GetFloat(a_section, "BreakDamage", a_out.streamBreak));
			a_out.streamRadius = std::max(0.0f, a_ini.GetFloat(a_section, "BreakRadius", a_out.streamRadius));
			const auto mat = a_ini.GetString(a_section, "Material", "");
			if (!mat.empty()) {
				a_out.material = ResolveMat(mat, a_out.material);
			}
		}

		void OverlayGrow(const SFCF::Ini& a_ini, std::string_view a_section, GrowSettings& a_out)
		{
			a_out.startFill = std::clamp(a_ini.GetFloat(a_section, "StartFill", a_out.startFill), 0.0f, 1.0f);
			a_out.endFill = std::clamp(a_ini.GetFloat(a_section, "EndFill", a_out.endFill), 0.0f, 1.0f);
			a_out.morphSeconds = std::max(0.05f, a_ini.GetFloat(a_section, "MorphSeconds", a_out.morphSeconds));
			a_out.shrinkOnFinish = a_ini.GetBool(a_section, "ShrinkOnFinish", a_out.shrinkOnFinish);
			a_out.shrinkSeconds = std::max(0.05f, a_ini.GetFloat(a_section, "ShrinkSeconds", a_out.shrinkSeconds));
			a_out.splashCount = static_cast<std::uint32_t>((std::max)(
				std::int64_t{ 0 }, a_ini.GetInt(a_section, "Count", static_cast<std::int64_t>(a_out.splashCount))));
		}

		[[nodiscard]] std::string StemFromEditorID(std::string_view a_edid)
		{
			auto key = Lower(Trim(a_edid));
			static constexpr std::string_view kPrefixes[] = {
				"flp_blastref_",
				"flp_blast_",
				"ms_fluid_",
			};
			bool matched = false;
			for (const auto prefix : kPrefixes) {
				if (key.starts_with(prefix)) {
					key.erase(0, prefix.size());
					matched = true;
					break;
				}
			}
			if (!matched) {
				return {};
			}
			static constexpr std::string_view kSuffixes[] = {
				"_grenade", "_projectile", "_explosion", "_charge",
				"_placer", "_acti", "_weap", "_ref",
			};
			bool stripped = true;
			while (stripped && !key.empty()) {
				stripped = false;
				for (const auto suffix : kSuffixes) {
					if (key.ends_with(suffix)) {
						key.resize(key.size() - suffix.size());
						stripped = true;
						break;
					}
				}
			}
			return key;
		}

		[[nodiscard]] Kind KindFromEditorID(std::string_view a_edid)
		{
			const auto key = Lower(Trim(a_edid));
			if (key.starts_with("flp_blastref_") || key.starts_with("flp_blast_") ||
				key.starts_with("ms_fluid_")) {
				return Kind::Blast;
			}
			if (key.starts_with("flp_stream_")) {
				return Kind::Stream;
			}
			if (key.starts_with("flp_sprayback_") || key.starts_with("flp_drip_")) {
				return Kind::Drip;
			}
			if (key.starts_with("flp_spray_")) {
				return Kind::Spray;
			}
			if (key.starts_with("flp_splash_")) {
				return Kind::Splash;
			}
			if (key.starts_with("flp_react_")) {
				return Kind::React;
			}
			if (key.starts_with("flp_shatter_")) {
				return Kind::Shatter;
			}
			if (key.starts_with("flp_break_")) {
				return Kind::Break;
			}
			if (key.starts_with("flp_cripple_")) {
				return Kind::Cripple;
			}
			if (key.starts_with("flp_limb_")) {
				return Kind::Limb;
			}
			if (key.starts_with("flp_grow_")) {
				return Kind::Grow;
			}
			return Kind::None;
		}

		[[nodiscard]] Kind KindFromToken(std::string_view a_token)
		{
			const auto key = Lower(Trim(a_token));
			if (key == "stream") {
				return Kind::Stream;
			}
			if (key == "spray") {
				return Kind::Spray;
			}
			if (key == "drip" || key == "sprayback") {
				return Kind::Drip;
			}
			if (key == "splash") {
				return Kind::Splash;
			}
			if (key == "react") {
				return Kind::React;
			}
			if (key == "break") {
				return Kind::Break;
			}
			if (key == "shatter") {
				return Kind::Shatter;
			}
			if (key == "grow") {
				return Kind::Grow;
			}
			if (key == "none" || key == "off" || key == "skip") {
				return Kind::None;
			}
			return Kind::None;
		}

		void MapEditorID(std::string_view a_edid, Kind a_kind, std::string_view a_stem)
		{
			auto key = Lower(Trim(a_edid));
			if (key.empty()) {
				return;
			}
			if (a_kind == Kind::None) {
				g_mapped.erase(key);
				return;
			}
			if (a_stem.empty()) {
				return;
			}
			g_mapped[key] = MappedKind{ a_kind, Lower(Trim(a_stem)) };
		}

		void ApplyKindMaps(const auto& a_ini, std::string_view a_section)
		{
			for (const auto& [edid, spec] : a_ini.GetSectionPairs(a_section)) {
				auto value = Lower(Trim(spec));
				const auto split = value.find(':');
				if (split == std::string::npos || split == 0 || split + 1 >= value.size()) {
					continue;
				}
				MapEditorID(edid, KindFromToken(value.substr(0, split)), value.substr(split + 1));
			}
		}

		void SeedUnifyingForceMaps()
		{
			MapEditorID("madForceStorm", Kind::Stream, "plasma");
			MapEditorID("madForceStorm_MgEff", Kind::Stream, "plasma");
			MapEditorID("madForceStormDamage_MgEff", Kind::Splash, "plasma");
			MapEditorID("madForceStormDamage_Spell", Kind::Splash, "plasma");
			MapEditorID("MadMojo_FLightningSpell", Kind::Stream, "plasma");
			MapEditorID("MadMojo_FLightning", Kind::Stream, "plasma");
			MapEditorID("madPowerScriptEffect_FLightning", Kind::Stream, "plasma");
			MapEditorID("Mojo_ForceFireSpell", Kind::Splash, "lava");
			MapEditorID("Mojo_ForceFireEffect", Kind::Splash, "lava");
			MapEditorID("Mojo_ForceFireExplosionEffect", Kind::Splash, "oilfire");
			MapEditorID("Mojo_ContagionSpell", Kind::Splash, "acid");
			MapEditorID("Mojo_Contagion_Disease", Kind::Splash, "acid");
		}

		[[nodiscard]] std::optional<MappedKind> MappedFromEditorID(std::string_view a_edid)
		{
			const auto key = Lower(Trim(a_edid));
			if (key.empty()) {
				return std::nullopt;
			}
			if (const auto it = g_mapped.find(key); it != g_mapped.end()) {
				return it->second;
			}
			return std::nullopt;
		}

		[[nodiscard]] std::string StemFromKind(std::string_view a_edid, Kind a_kind)
		{
			auto key = Lower(Trim(a_edid));
			std::string_view prefix;
			switch (a_kind) {
			case Kind::Blast:
				return StemFromEditorID(a_edid);
			case Kind::Stream:
				prefix = "flp_stream_";
				break;
			case Kind::Spray:
				prefix = "flp_spray_";
				break;
			case Kind::Drip:
				prefix = key.starts_with("flp_sprayback_") ? "flp_sprayback_" : "flp_drip_";
				break;
			case Kind::Splash:
				prefix = "flp_splash_";
				break;
			case Kind::React:
				prefix = "flp_react_";
				break;
			case Kind::Break:
				prefix = "flp_break_";
				break;
			case Kind::Shatter:
				prefix = "flp_shatter_";
				break;
			case Kind::Cripple:
				prefix = "flp_cripple_";
				break;
			case Kind::Limb:
				prefix = "flp_limb_";
				break;
			case Kind::Grow:
				prefix = "flp_grow_";
				break;
			default:
				return {};
			}
			if (!key.starts_with(prefix)) {
				return {};
			}
			key.erase(0, prefix.size());
			static constexpr std::string_view kSuffixes[] = {
				"_grenade", "_projectile", "_explosion", "_charge",
				"_placer", "_acti", "_weap", "_ref", "_spell", "_mgef",
			};
			bool stripped = true;
			while (stripped && !key.empty()) {
				stripped = false;
				for (const auto suffix : kSuffixes) {
					if (key.ends_with(suffix)) {
						key.resize(key.size() - suffix.size());
						stripped = true;
						break;
					}
				}
			}
			return key;
		}

		[[nodiscard]] const char* EditorID(const RE::TESForm* a_form)
		{
			if (!a_form) {
				return nullptr;
			}
			const auto* id = a_form->GetFormEditorID();
			return id && id[0] ? id : nullptr;
		}

		void RememberForm(std::uint32_t a_formID, const std::string& a_key)
		{
			if (a_formID && !a_key.empty()) {
				g_forms[a_formID] = a_key;
			}
		}

		void BindEditorID(std::string_view a_edid, const std::string& a_key)
		{
			if (a_edid.empty()) {
				return;
			}
			const std::string id{ a_edid };
			if (auto* form = RE::TESForm::LookupByEditorID(id.c_str())) {
				RememberForm(form->GetFormID(), a_key);
			}
		}

		void BindRecipeForms(const std::string& a_key)
		{
			const auto titled = a_key;
			BindEditorID("FLP_Blast_" + titled, a_key);
			BindEditorID("FLP_Blast_" + titled + "_Grenade", a_key);
			BindEditorID("FLP_Blast_" + titled + "_Projectile", a_key);
			BindEditorID("FLP_Blast_" + titled + "_Explosion", a_key);
			BindEditorID("FLP_Blast_" + titled + "_Charge", a_key);
			BindEditorID("FLP_BlastRef_" + titled, a_key);
		}

		// ESP keys are Acid / OilFire — LookupByEditorID is case-insensitive on
		// TES, but we still try the seeded lowercase and a first-letter capital.
		[[nodiscard]] std::string TitleKey(std::string_view a_key)
		{
			std::string out{ a_key };
			if (!out.empty()) {
				out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
			}
			return out;
		}

		[[nodiscard]] std::optional<std::string> KeyFromForm(std::uint32_t a_formID)
		{
			if (!a_formID) {
				return std::nullopt;
			}
			if (const auto it = g_forms.find(a_formID); it != g_forms.end()) {
				return it->second;
			}
			auto* form = RE::TESForm::LookupByID(a_formID);
			const auto* edid = EditorID(form);
			if (!edid) {
				return std::nullopt;
			}
			auto stem = StemFromEditorID(edid);
			if (stem.empty()) {
				return std::nullopt;
			}
			if (g_recipes.contains(stem) || Catalog::Lookup(stem)) {
				g_forms[a_formID] = stem;
				return stem;
			}
			return std::nullopt;
		}

		[[nodiscard]] std::optional<Recipe> FindRecipe(std::string_view a_key)
		{
			const auto key = Lower(Trim(a_key));
			if (key.empty()) {
				return std::nullopt;
			}
			if (const auto it = g_recipes.find(key); it != g_recipes.end()) {
				return it->second;
			}
			if (const auto id = Catalog::Lookup(key)) {
				Recipe fallback{};
				fallback.material = *id;
				fallback.count = Catalog::BreakDebris(*id);
				fallback.speed = Catalog::Speed(*id);
				fallback.breakDamage = Catalog::BreakHP(*id) * 0.7f;
				return fallback;
			}
			return std::nullopt;
		}

		[[nodiscard]] bool ShouldSkip(const std::string& a_key, float a_x, float a_y, float a_z)
		{
			const auto now = std::chrono::steady_clock::now();
			const float r2 = g_dedupRadius * g_dedupRadius;
			const auto window = std::chrono::duration<float>(g_dedupSeconds);
			std::erase_if(g_recent, [&](const Recent& a_row) {
				return (now - a_row.when) > window;
			});
			for (const auto& row : g_recent) {
				if (row.key != a_key) {
					continue;
				}
				const float dx = row.x - a_x;
				const float dy = row.y - a_y;
				const float dz = row.z - a_z;
				if (dx * dx + dy * dy + dz * dz <= r2) {
					return true;
				}
			}
			g_recent.push_back(Recent{ a_key, a_x, a_y, a_z, now });
			return false;
		}

		void DisablePlacer(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref || a_ref->As<RE::Actor>()) {
				return;
			}
			if (a_ref->IsCreated()) {
				// Engine Disable + Delete via Papyrus; a C++ SetDelete left the freed marker in the
				// cell's list and crashed the next radius scan (2026-12-07).
				Morph::DeleteCreatedRef(a_ref);
				return;
			}
			a_ref->formFlags.set(true, RE::TESForm::FormFlags::kDisabled);
			a_ref->SetAltered(true);
		}

		[[nodiscard]] const char* FormEditorID(std::uint32_t a_formID)
		{
			return EditorID(RE::TESForm::LookupByID(a_formID));
		}

		[[nodiscard]] Kind KindOfForm(std::uint32_t a_formID)
		{
			if (const auto* edid = FormEditorID(a_formID)) {
				return KindFromEditorID(edid);
			}
			return Kind::None;
		}

		void HitLimb(RE::TESObjectREFR* a_target, std::string_view a_limb, bool a_cripple, const Recipe& a_recipe)
		{
			Emit::MagicScope magicBorn;  // spell liquid clears up instead of leaving residue
			if (!a_target) {
				return;
			}
			std::string limb{ a_limb };
			if (limb.empty()) {
				const auto p = a_target->GetPosition();
				limb = Morph::FindNearest(a_target, p.x, p.y, p.z).c_str();
			}
			if (!limb.empty()) {
				if (a_cripple) {
					Morph::Cripple(a_target, limb);
				} else if (a_recipe.breakDamage > 0.0f) {
					Morph::DamageAs(a_target, limb, a_recipe.breakDamage, a_recipe.material);
				}
			}
			const auto splash = (std::min)(a_recipe.count, 96u);
			if (splash > 0) {
				Emit::SplashFrom(a_target, a_recipe.material, splash, a_recipe.speed, a_recipe.lifetime);
			}
		}

		void BeginStream(
			RE::ActiveEffect*   a_effect,
			RE::TESObjectREFR*  a_caster,
			RE::TESObjectREFR*  a_target,
			const Recipe&       a_recipe,
			std::uint32_t       a_spellID,
			StreamMode          a_mode)
		{
			if (!a_caster) {
				return;
			}
			const auto casterID = a_caster->GetFormID();
			const auto targetID = a_target ? a_target->GetFormID() : 0u;
			const std::scoped_lock lock{ g_mutex };
			for (auto& row : g_streams) {
				if (a_effect && row.effect == a_effect) {
					return;
				}
				if (row.casterID == casterID && row.material == a_recipe.material &&
					row.mode == a_mode) {
					if (a_effect && !row.effect) {
						row.effect = a_effect;
						row.targetID = targetID;
						if (a_spellID) {
							row.spellID = a_spellID;
						}
					}
					if (!a_effect && !row.effect && a_target) {
						row.targetID = targetID;
					}
					return;
				}
			}
			g_streams.push_back(LiveStream{
				a_effect,
				casterID,
				targetID,
				a_spellID,
				a_recipe.material,
				a_recipe.second,
				a_recipe.streamCount,
				a_recipe.secondCount ? (std::min)(a_recipe.secondCount, a_recipe.streamCount) : 0u,
				a_recipe.streamSpeed,
				a_recipe.secondSpeed,
				a_recipe.pulseSeconds,
				0.0f,
				a_recipe.streamBreak,
				a_recipe.streamRadius,
				a_mode,
				a_recipe.lifetime,
			});
		}

		void StopFacing(std::uint32_t a_casterID, std::uint32_t a_spellID)
		{
			if (!a_casterID) {
				return;
			}
			const std::scoped_lock lock{ g_mutex };
			std::erase_if(g_streams, [&](const LiveStream& a_row) {
				if (a_row.effect || a_row.casterID != a_casterID) {
					return false;
				}
				return !a_spellID || !a_row.spellID || a_row.spellID == a_spellID;
			});
		}

		// ActorMagicCaster / MagicCaster: owner TESObjectREFR* at +0x1C0
		// (TESSpellCastEvent packs the same pointer). 1.16.244.0.
		void StopFacingMagicCaster(void* a_self)
		{
			if (!a_self || !g_nativeStreams) {
				return;
			}
			auto* caster = *reinterpret_cast<RE::TESObjectREFR**>(
				reinterpret_cast<std::byte*>(a_self) + 0x1C0);
			if (caster) {
				StopFacing(caster->GetFormID(), 0);
			}
		}

		[[nodiscard]] RE::TESObjectREFR* CasterOf(RE::ActiveEffect* a_effect)
		{
			if (!a_effect) {
				return nullptr;
			}
			const auto raw = *reinterpret_cast<const std::uint32_t*>(
				reinterpret_cast<const std::byte*>(a_effect) + 0x44);
			if (!raw) {
				return nullptr;
			}
			RE::BSPointerHandle<RE::TESObjectREFR> handle{};
			reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle) =
				RE::BSUntypedPointerHandle<>{ raw };
			return RE::BSPointerHandleManagerInterface<RE::TESObjectREFR>::GetSmartPointer(handle).get();
		}

		// ActorMagicCaster vtable slot 7 (0x1745220): FinishCast. Success
		// path never sends TESSpellCastFailure, which is why NPC empty-air
		// streams leaked past CastFail + player-only TESPlayerActiveEffectEvent.
		constexpr std::size_t    kFinishVtSlot = 7;
		constexpr std::uintptr_t kFinishVtRva = 0x1745220;
		constexpr std::uint8_t   kFinishImplPrologue[]{ 0x40, 0x55, 0x56, 0x57, 0x41, 0x55 };

		using FinishVtFn = void (*)(void*);
		using FinishImplFn = bool (*)(void*, void*, bool);
		FinishVtFn   g_originalFinishVt{ nullptr };
		FinishImplFn g_originalFinishImpl{ nullptr };

		void FinishVtHook(void* a_self)
		{
			if (g_originalFinishVt) {
				g_originalFinishVt(a_self);
			}
			StopFacingMagicCaster(a_self);
		}

		bool FinishImplHook(void* a_self, void* a_arg, bool a_flag)
		{
			const auto ok = g_originalFinishImpl ? g_originalFinishImpl(a_self, a_arg, a_flag) : false;
			StopFacingMagicCaster(a_self);
			return ok;
		}

		void InstallConcentrationEndHook()
		{
			const auto base = SFCF::Memory::ModuleBase();
			if (!base) {
				return;
			}

			const auto impl = SFCF::Sig::FindUnique(
				SFCF::Sig::Pattern::kFinishCastImpl, "Magic.FinishCastImpl");
			if (impl && SFCF::Sig::BytesMatch(*impl, kFinishImplPrologue, "Magic.FinishCastImpl")) {
				const auto original = SFCF::Detour::Install(
					*impl, &FinishImplHook, sizeof(kFinishImplPrologue));
				if (original) {
					g_originalFinishImpl = reinterpret_cast<FinishImplFn>(original);
					REX::INFO("[Magic] MagicCaster FinishCastImpl hooked at {:#x}.", *impl);
				} else {
					REX::WARN("[Magic] FinishCastImpl detour failed.");
				}
			}

			if (!SFCF::Sig::AddressLibraryPresent()) {
				return;
			}

			constexpr std::uintptr_t kAmcVtableRva = 0x4CA2C98;
			REL::Relocation<std::uintptr_t> vt{ base + kAmcVtableRva };
			const auto slotAddr = vt.address() + sizeof(void*) * kFinishVtSlot;
			const auto slot = *reinterpret_cast<std::uintptr_t*>(slotAddr);
			if (slot != base + kFinishVtRva) {
				REX::WARN(
					"[Magic] ActorMagicCaster FinishCast slot {} is {:#x} (need {:#x}). "
					"NPC empty-air stream release vtable hook skipped.",
					kFinishVtSlot,
					slot,
					base + kFinishVtRva);
				return;
			}
			g_originalFinishVt = reinterpret_cast<FinishVtFn>(
				vt.write_vfunc(kFinishVtSlot, &FinishVtHook));
			REX::INFO("[Magic] ActorMagicCaster FinishCast hooked (vtable {:#x} slot {}).", vt.address(), kFinishVtSlot);
		}

		[[nodiscard]] std::string_view LimbQuery(const RE::ActorValueInfo* a_av)
		{
			const auto* values = RE::ActorValue::GetSingleton();
			if (!values || !a_av) {
				return {};
			}
			if (a_av == values->leftAttackCondition) {
				return "larm";
			}
			if (a_av == values->rightAttackCondition) {
				return "rarm";
			}
			if (a_av == values->leftMobilityCondition) {
				return "lleg";
			}
			if (a_av == values->rightMobilityCondition) {
				return "rleg";
			}
			if (a_av == values->perceptionCondition || a_av == values->brainCondition) {
				return "head";
			}
			if (a_av == values->enduranceCondition) {
				return "torso";
			}
			return {};
		}

		void BeginGrow(RE::ActiveEffect* a_effect, RE::TESObjectREFR* a_ref, const Recipe* a_recipe)
		{
			Emit::MagicScope magicBorn;  // spell liquid clears up instead of leaving residue
			if (!a_effect || !a_ref) {
				return;
			}
			{
				const std::scoped_lock lock{ g_mutex };
				for (const auto& row : g_grows) {
					if (row.effect == a_effect) {
						return;
					}
				}
				g_grows.push_back(LiveGrow{
					a_effect,
					a_ref->GetFormID(),
					g_grow.shrinkOnFinish,
					g_grow.shrinkSeconds,
				});
			}
			Morph::SetFill(a_ref, g_grow.startFill);
			Morph::MorphTo(a_ref, g_grow.endFill, g_grow.morphSeconds);
			const auto splash = g_grow.splashCount;
			if (splash > 0 && a_recipe) {
				Emit::SplashFrom(a_ref, a_recipe->material, splash, a_recipe->streamSpeed, a_recipe->lifetime);
			}
		}

		void StopTracked(RE::ActiveEffect* a_effect)
		{
			if (!a_effect) {
				return;
			}
			std::optional<LiveGrow> grow;
			{
				const std::scoped_lock lock{ g_mutex };
				std::erase_if(g_streams, [&](const LiveStream& a_row) {
					return a_row.effect == a_effect;
				});
				for (auto it = g_grows.begin(); it != g_grows.end(); ++it) {
					if (it->effect == a_effect) {
						grow = *it;
						g_grows.erase(it);
						break;
					}
				}
			}
			if (grow && grow->shrinkOnFinish) {
				if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(grow->refID)) {
					Morph::MorphTo(ref, 0.0f, grow->shrinkSeconds);
				}
			}
		}

		std::int32_t Fire(float a_x, float a_y, float a_z, const std::string& a_key, const Recipe& a_recipe)
		{
			{
				const std::scoped_lock lock{ g_mutex };
				if (ShouldSkip(a_key, a_x, a_y, a_z)) {
					return 1;
				}
			}
			std::int32_t n = 0;
			if (a_recipe.count > 0) {
				n += static_cast<std::int32_t>(Emit::SplashAt(
					a_x, a_y, a_z, a_recipe.material, a_recipe.count, a_recipe.speed, a_recipe.lifetime));
			}
			if (a_recipe.second != ~0u && a_recipe.secondCount > 0) {
				n += static_cast<std::int32_t>(Emit::SplashAt(
					a_x, a_y, a_z, a_recipe.second, a_recipe.secondCount, a_recipe.secondSpeed, a_recipe.lifetime));
			}
			if (a_recipe.breakDamage > 0.0f && a_recipe.breakRadius > 0.0f) {
				n += Morph::DamageRadiusAs(
					a_x, a_y, a_z, a_recipe.breakRadius, a_recipe.breakDamage, a_recipe.material);
			}
			if (a_recipe.second != ~0u) {
				const float reactR = a_recipe.breakRadius > 0.0f ? a_recipe.breakRadius : 160.0f;
				n += Morph::ReactRadius(
					a_x, a_y, a_z, reactR, a_recipe.material, a_recipe.second, g_reactMorph);
			}
			return n > 0 ? n : 1;
		}

		[[nodiscard]] float MagScale(const RE::EffectItem* a_item)
		{
			if (!a_item || a_item->data.magnitude <= 1.0f) {
				return 1.0f;
			}
			return a_item->data.magnitude;
		}

		[[nodiscard]] Recipe Scaled(const Recipe& a_recipe, float a_mag)
		{
			if (a_mag <= 1.0f) {
				return a_recipe;
			}
			auto out = a_recipe;
			out.count = static_cast<std::uint32_t>(a_recipe.count * a_mag);
			out.secondCount = static_cast<std::uint32_t>(a_recipe.secondCount * a_mag);
			out.streamCount = static_cast<std::uint32_t>(a_recipe.streamCount * a_mag);
			out.breakDamage = a_recipe.breakDamage * a_mag;
			out.streamBreak = a_recipe.streamBreak * a_mag;
			return out;
		}

		[[nodiscard]] RE::MagicItem* AsMagicItem(RE::TESForm* a_form)
		{
			if (!a_form) {
				return nullptr;
			}
			if (a_form->Is(RE::FormType::kSPEL, RE::FormType::kENCH, RE::FormType::kALCH)) {
				return static_cast<RE::MagicItem*>(a_form);
			}
			return nullptr;
		}

		[[nodiscard]] RE::MagicSystem::Delivery DeliveryOf(const RE::EffectSetting* a_mgef)
		{
			if (!a_mgef) {
				return RE::MagicSystem::Delivery::kAimed;
			}
			return a_mgef->data.deliveryType.get();
		}

		[[nodiscard]] StreamMode ModeFrom(Kind a_kind, const RE::EffectSetting* a_mgef)
		{
			if (a_kind == Kind::Drip) {
				return StreamMode::Drip;
			}
			if (a_kind == Kind::Spray ||
				(a_kind == Kind::Stream && DeliveryOf(a_mgef) == RE::MagicSystem::Delivery::kSelf)) {
				return StreamMode::Spray;
			}
			return StreamMode::Toward;
		}

		[[nodiscard]] bool KindEnabled(Kind a_kind)
		{
			switch (a_kind) {
			case Kind::Stream:
			case Kind::Spray:
			case Kind::Drip:
				return g_nativeStreams;
			case Kind::Splash:
				return g_nativeSplash;
			case Kind::React:
				return g_nativeReact;
			case Kind::Break:
			case Kind::Shatter:
				return g_nativeBreak;
			case Kind::Limb:
			case Kind::Cripple:
				return g_nativeLimbs;
			case Kind::Grow:
				return g_nativeGrow;
			default:
				return false;
			}
		}

		[[nodiscard]] bool IsPulseKind(Kind a_kind)
		{
			return a_kind == Kind::Stream || a_kind == Kind::Spray || a_kind == Kind::Drip;
		}

		[[nodiscard]] bool IsPulseEffect(RE::ActiveEffect* a_effect)
		{
			auto* mgef = a_effect ? a_effect->GetBaseObject() : nullptr;
			const auto* edid = EditorID(mgef);
			if (!edid) {
				return false;
			}
			auto kind = KindFromEditorID(edid);
			if (kind == Kind::None) {
				const auto mapped = MappedFromEditorID(edid);
				return mapped && IsPulseKind(mapped->kind);
			}
			return IsPulseKind(kind);
		}

		[[nodiscard]] bool ParseReact(
			std::string_view a_stem,
			const Recipe*    a_recipe,
			std::uint32_t&   a_matA,
			std::uint32_t&   a_matB)
		{
			if (a_recipe && a_recipe->second != ~0u) {
				a_matA = a_recipe->material;
				a_matB = a_recipe->second;
				return true;
			}
			const auto stem = Lower(Trim(a_stem));
			const auto split = stem.rfind('_');
			if (split == std::string::npos || split == 0 || split + 1 >= stem.size()) {
				return false;
			}
			const auto a = Catalog::Lookup(stem.substr(0, split));
			const auto b = Catalog::Lookup(stem.substr(split + 1));
			if (!a || !b) {
				return false;
			}
			a_matA = *a;
			a_matB = *b;
			return true;
		}

		void HitSplash(RE::TESObjectREFR* a_at, const std::string& a_key, const Recipe& a_recipe)
		{
			Emit::MagicScope magicBorn;  // spell liquid clears up instead of leaving residue
			if (!a_at) {
				return;
			}
			const auto p = a_at->GetPosition();
			Fire(p.x, p.y, p.z, std::string{ "splash:" } + a_key, a_recipe);
		}

		void HitReact(
			RE::TESObjectREFR* a_at,
			const std::string& a_key,
			const Recipe&      a_recipe,
			std::uint32_t      a_matA,
			std::uint32_t      a_matB)
		{
			Emit::MagicScope magicBorn;  // spell liquid clears up instead of leaving residue
			if (!a_at) {
				return;
			}
			const auto p = a_at->GetPosition();
			{
				const std::scoped_lock lock{ g_mutex };
				if (ShouldSkip(std::string{ "react:" } + a_key, p.x, p.y, p.z)) {
					return;
				}
			}
			const auto splash = a_recipe.count > 0 ? a_recipe.count : 180u;
			if (splash > 0) {
				Emit::SplashAt(p.x, p.y, p.z, a_matA, splash, a_recipe.speed, a_recipe.lifetime);
			}
			if (a_recipe.second != ~0u && a_recipe.secondCount > 0) {
				Emit::SplashAt(p.x, p.y, p.z, a_recipe.second, a_recipe.secondCount, a_recipe.secondSpeed, a_recipe.lifetime);
			}
			(void)Morph::React(a_at, a_matA, a_matB);
			Morph::MorphTo(a_at, Morph::GetFill(a_at), g_reactMorph);
			const float reactR = a_recipe.breakRadius > 0.0f ? a_recipe.breakRadius : 160.0f;
			(void)Morph::ReactRadius(
				p.x, p.y, p.z, reactR, a_matA, a_matB, g_reactMorph, a_at->GetFormID());
		}

		void HitBreak(RE::TESObjectREFR* a_at, const std::string& a_key, const Recipe& a_recipe, bool a_shatter)
		{
			Emit::MagicScope magicBorn;  // spell liquid clears up instead of leaving residue
			if (!a_at) {
				return;
			}
			const auto p = a_at->GetPosition();
			{
				const std::scoped_lock lock{ g_mutex };
				if (ShouldSkip(std::string{ "break:" } + a_key, p.x, p.y, p.z)) {
					return;
				}
			}
			if (a_recipe.breakDamage > 0.0f) {
				if (a_recipe.breakRadius > 0.0f) {
					Morph::DamageAtAs(
						a_at, p.x, p.y, p.z, a_recipe.breakRadius, a_recipe.breakDamage, a_recipe.material);
					Morph::DamageRadiusAs(
						p.x, p.y, p.z, a_recipe.breakRadius, a_recipe.breakDamage, a_recipe.material);
				} else {
					Morph::DamageAll(a_at, a_recipe.breakDamage);
				}
			}
			if (a_shatter && !a_at->As<RE::Actor>() && Morph::GetHP(a_at, "") <= 0.0f) {
				Morph::BreakRef(a_at);
			}
			const auto splash = (std::min)(a_recipe.count, 120u);
			if (splash > 0) {
				Emit::SplashFrom(a_at, a_recipe.material, splash, a_recipe.speed, a_recipe.lifetime);
			}
		}

		void CastMiss(RE::TESObjectREFR* a_caster, const Recipe& a_recipe)
		{
			Emit::MagicScope magicBorn;  // spell liquid clears up instead of leaving residue
			if (!a_caster) {
				return;
			}
			if (a_recipe.count > 0) {
				Emit::StreamToward(
					a_caster, nullptr, a_recipe.material, a_recipe.count, a_recipe.speed, a_recipe.lifetime);
			}
			if (a_recipe.second != ~0u && a_recipe.secondCount > 0) {
				Emit::StreamToward(
					a_caster, nullptr, a_recipe.second, a_recipe.secondCount, a_recipe.secondSpeed, a_recipe.lifetime);
			}
			if (a_recipe.breakDamage > 0.0f && a_recipe.breakRadius > 0.0f) {
				const auto p = a_caster->GetPosition();
				Morph::DamageRadiusAs(
					p.x, p.y, p.z, a_recipe.breakRadius, a_recipe.breakDamage, a_recipe.material);
			}
		}

		void DispatchEdid(
			const char*         a_edid,
			RE::EffectSetting*  a_mgef,
			RE::TESObjectREFR*  a_caster,
			RE::TESObjectREFR*  a_target,
			RE::ActiveEffect*   a_effect,
			std::uint32_t       a_spellID,
			float               a_mag,
			bool                a_fromCast);

		void DispatchMGEF(
			RE::EffectSetting*  a_mgef,
			RE::TESObjectREFR*  a_caster,
			RE::TESObjectREFR*  a_target,
			RE::ActiveEffect*   a_effect,
			std::uint32_t       a_spellID,
			float               a_mag,
			bool                a_fromCast)
		{
			if (!a_mgef) {
				return;
			}
			DispatchEdid(EditorID(a_mgef), a_mgef, a_caster, a_target, a_effect, a_spellID, a_mag, a_fromCast);
		}

		void DispatchEdid(
			const char*         a_edid,
			RE::EffectSetting*  a_mgef,
			RE::TESObjectREFR*  a_caster,
			RE::TESObjectREFR*  a_target,
			RE::ActiveEffect*   a_effect,
			std::uint32_t       a_spellID,
			float               a_mag,
			bool                a_fromCast)
		{
			if (!a_edid) {
				return;
			}
			auto kind = KindFromEditorID(a_edid);
			std::string stem;
			if (kind == Kind::None) {
				const auto mapped = MappedFromEditorID(a_edid);
				if (!mapped) {
					return;
				}
				kind = mapped->kind;
				stem = mapped->stem;
			} else if (kind == Kind::Blast) {
				return;
			} else {
				stem = StemFromKind(a_edid, kind);
			}
			if (!KindEnabled(kind)) {
				return;
			}
			auto rec = FindRecipe(stem);
			Recipe scaled{};
			const Recipe* use = nullptr;
			if (rec) {
				scaled = Scaled(*rec, a_mag);
				use = &scaled;
			}
			auto* hit = a_target ? a_target : a_caster;
			switch (kind) {
			case Kind::Stream:
			case Kind::Spray:
			case Kind::Drip:
				if (use && a_caster) {
					BeginStream(a_effect, a_caster, a_target, *use, a_spellID, ModeFrom(kind, a_mgef));
				}
				break;
			case Kind::Splash:
				if (use) {
					if (a_fromCast && !a_target) {
						CastMiss(a_caster, *use);
					} else if (hit) {
						HitSplash(hit, stem, *use);
					}
				}
				break;
			case Kind::React:
				if (hit && !(a_fromCast && !a_target)) {
					std::uint32_t a = 0;
					std::uint32_t b = 0;
					if (ParseReact(stem, use, a, b)) {
						const Recipe reactRec = use ? *use : Recipe{};
						HitReact(hit, stem, reactRec, a, b);
					}
				} else if (use && a_fromCast && !a_target) {
					CastMiss(a_caster, *use);
				}
				break;
			case Kind::Break:
			case Kind::Shatter:
				if (a_fromCast && !a_target) {
					if (use) {
						CastMiss(a_caster, *use);
					}
				} else if (hit && use) {
					HitBreak(hit, stem, *use, kind == Kind::Shatter);
				}
				break;
			case Kind::Limb:
			case Kind::Cripple:
				if (!a_fromCast && hit) {
					HitLimb(hit, stem, kind == Kind::Cripple, Scaled(use ? *use : g_limb, a_mag));
				}
				break;
			case Kind::Grow:
				if (!a_fromCast && a_effect && hit) {
					BeginGrow(a_effect, hit, use);
				}
				break;
			default:
				break;
			}
		}

		template <class Fn>
		void VisitSpellEffects(std::uint32_t a_formID, Fn&& a_fn)
		{
			auto* form = RE::TESForm::LookupByID(a_formID);
			if (!form) {
				return;
			}
			if (auto* item = AsMagicItem(form)) {
				for (auto* ei : item->listOfEffects) {
					if (ei && ei->effectSetting) {
						a_fn(ei->effectSetting, ei);
					}
				}
				return;
			}
			if (form->Is(RE::FormType::kMGEF)) {
				a_fn(static_cast<RE::EffectSetting*>(form), static_cast<RE::EffectItem*>(nullptr));
			}
		}
	}

	void Start()
	{
		if (g_started) {
			return;
		}
		const auto ini = SFCF::Ini::FromPluginModule(kIniName);
		g_enabled = ini.GetBool("Magic", "Enabled", true);
		g_nativeStreams = ini.GetBool("Magic", "NativeStreams", true);
		g_nativeSplash = ini.GetBool("Magic", "NativeSplash", true);
		g_nativeReact = ini.GetBool("Magic", "NativeReact", true);
		g_nativeBreak = ini.GetBool("Magic", "NativeBreak", true);
		g_nativeLimbs = ini.GetBool("Magic", "NativeLimbs", true);
		g_nativeGrow = ini.GetBool("Magic", "NativeGrow", true);
		g_reactMorph = std::max(0.05f, ini.GetFloat("Magic.React", "MorphSeconds", 0.5f));
		g_dedupRadius = std::max(16.0f, ini.GetFloat("Magic", "DedupRadius", 96.0f));
		g_dedupSeconds = std::max(0.05f, ini.GetFloat("Magic", "DedupSeconds", 0.35f));
		SeedDefaults();
		g_limb.material = 29;
		g_limb.breakDamage = 40.0f;
		g_limb.count = 80;
		g_limb.speed = 2.2f;
		OverlaySection(ini, "Magic.Limb", g_limb);
		OverlayGrow(ini, "Magic.Grow", g_grow);
		for (const auto& section : ini.GetSectionNames()) {
			if (!section.starts_with("Magic.") || section == "Magic.Bombs") {
				continue;
			}
			if (section.starts_with("Magic.Stream.") || section == "Magic.Stream") {
				continue;
			}
			if (section.starts_with("Magic.Grow.") || section == "Magic.Grow") {
				continue;
			}
			if (section == "Magic.Limb" || section == "Magic.React" ||
				section == "Magic.Splash" || section == "Magic.Break" ||
				section == "Magic.Map" || section == "Magic.UnifyingForce") {
				continue;
			}
			auto key = Lower(section.substr(6));
			Recipe rec{};
			if (const auto it = g_recipes.find(key); it != g_recipes.end()) {
				rec = it->second;
			} else if (const auto id = Catalog::Lookup(key)) {
				rec.material = *id;
				rec.count = Catalog::BreakDebris(*id);
				rec.speed = Catalog::Speed(*id);
			} else {
				continue;
			}
			OverlaySection(ini, section, rec);
			g_recipes[key] = rec;
		}
		for (const auto& section : ini.GetSectionNames()) {
			if (section == "Magic.Stream") {
				for (auto& [key, rec] : g_recipes) {
					(void)key;
					OverlayStream(ini, section, rec);
				}
			} else if (section.starts_with("Magic.Stream.")) {
				auto key = Lower(section.substr(13));
				if (auto it = g_recipes.find(key); it != g_recipes.end()) {
					OverlayStream(ini, section, it->second);
				}
			} else if (section.starts_with("Magic.Grow.")) {
				OverlayGrow(ini, section, g_grow);
			}
		}
		for (const auto& [key, rec] : g_recipes) {
			(void)rec;
			BindRecipeForms(TitleKey(key));
			BindRecipeForms(key);
		}
		static constexpr std::string_view kEspStems[] = {
			"Water", "Oil", "OilFire", "Lava", "Acid", "Blood", "Glass",
			"Salt", "Plasma", "Bleach", "Volatile", "Magnetite",
			"BleachAcid", "MercuryAmalgam", "AcidCopper", "SaltBrine",
			"PlasmaSilver", "PaperFire",
		};
		for (const auto stem : kEspStems) {
			BindRecipeForms(std::string{ stem });
		}
		for (const auto& [form, recipe] : ini.GetSectionPairs("Magic.Bombs")) {
			auto key = Lower(Trim(recipe));
			if (key.empty() || (!g_recipes.contains(key) && !Catalog::Lookup(key))) {
				continue;
			}
			if (form.size() > 2 && (form[0] == '0' && (form[1] == 'x' || form[1] == 'X'))) {
				RememberForm(static_cast<std::uint32_t>(std::strtoul(form.c_str(), nullptr, 16)), key);
			} else {
				BindEditorID(form, key);
			}
		}
		const bool ufReady = Magitech::UnifyingForce::ContentReady();
		if (ufReady) {
			SeedUnifyingForceMaps();
		}
		ApplyKindMaps(ini, "Magic.UnifyingForce");
		ApplyKindMaps(ini, "Magic.Map");
		if (g_nativeStreams && ini.GetBool("Magic", "RequireUnifyingForce", false) && !ufReady) {
			REX::ERROR(
				"[Magic] RequireUnifyingForce=1 and {} + {} are missing. "
				"Native FLP_* streams off. Grenades / splash / break still work.",
				Magitech::UnifyingForce::kMasterFile,
				Magitech::UnifyingForce::kExtenderDll);
			g_nativeStreams = false;
		} else if (g_nativeStreams && ufReady) {
			REX::INFO(
				"[Magic] native FLP_* streams plus Unifying Force overlay "
				"(SetSlowTime / MoveToCross stay in {}).",
				Magitech::UnifyingForce::kExtenderDll);
		} else if (g_nativeStreams) {
			REX::INFO("[Magic] native FLP_* streams (Unifying Force overlay idle).");
		}
		if (ini.GetBool("Magic", "FixUnifyingForceFirstPerson", true)) {
			(void)Magitech::UnifyingForce::InstallFirstPersonLookFix();
		}
		if (g_nativeStreams) {
			InstallConcentrationEndHook();
		}
		if (Magitech::Cassiopeia::ContentReady()) {
			REX::INFO(
				"[Magic] Cassiopeia Papyrus Extender present — GetCrosshairRef / "
				"GetMagicEffects / FirstThirdPersonSwitch stay in {}. Native FLP_* does not call them.",
				Magitech::Cassiopeia::kExtenderDll);
		} else if (ini.GetBool("Magic", "RequireCassiopeia", false)) {
			REX::ERROR(
				"[Magic] RequireCassiopeia=1 and {} is missing. Native streams still run; "
				"Papyrus that Imports {} will fail until the Nexus 10896 mod is loaded.",
				Magitech::Cassiopeia::kExtenderDll,
				Magitech::Cassiopeia::kScript);
		}
		if (g_enabled) {
			if (auto* hits = RE::TESHitEvent::GetEventSource()) {
				hits->RegisterSink(&g_hitSink);
			}
			if (auto* apply = RE::TESMagicEffectApplyEvent::GetEventSource()) {
				apply->RegisterSink(&g_applySink);
			}
			if (auto* loaded = RE::TESObjectLoadedEvent::GetEventSource()) {
				loaded->RegisterSink(&g_loadedSink);
			}
			if (g_nativeStreams || g_nativeLimbs || g_nativeGrow ||
				g_nativeSplash || g_nativeReact || g_nativeBreak) {
				if (auto* finish = RE::TESActiveEffectApplyFinishEvent::GetEventSource()) {
					finish->RegisterSink(&g_finishSink);
				}
				if (auto* removed = RE::TESActiveEffectRemovedEvent::GetEventSource()) {
					removed->RegisterSink(&g_removedSink);
				}
				if (g_nativeStreams || g_nativeSplash || g_nativeReact || g_nativeBreak) {
					if (auto* casts = RE::TESSpellCastEvent::GetEventSource()) {
						casts->RegisterSink(&g_castSink);
					}
					if (g_nativeStreams) {
						if (auto* fails = RE::TESSpellCastFailureEvent::GetEventSource()) {
							fails->RegisterSink(&g_castFailSink);
						}
						if (auto* playerFx = RE::TESPlayerActiveEffectEvent::GetEventSource()) {
							playerFx->RegisterSink(&g_playerEffectSink);
						}
					}
				}
				if (g_nativeLimbs) {
					if (auto* limbs = RE::TESLimbCrippleEvent::GetEventSource()) {
						limbs->RegisterSink(&g_limbSink);
					}
				}
				if (SFCF::MainThread::Available()) {
					SFCF::MainThread::PostPermanent([]() {
						Tick();
					}, "TASK FluidProbe Magic (blasts, streams, splash)");
				}
			}
			REX::INFO(
				"[Magic] {} blast recipes (apply 64150, finish 64102, removed 64103, cast 64172, cripple 64186). streams={} splash={} react={} break={} limbs={} grow={}.",
				g_recipes.size(),
				g_nativeStreams ? 1 : 0,
				g_nativeSplash ? 1 : 0,
				g_nativeReact ? 1 : 0,
				g_nativeBreak ? 1 : 0,
				g_nativeLimbs ? 1 : 0,
				g_nativeGrow ? 1 : 0);
		} else {
			REX::INFO("[Magic] disabled in config.");
		}
		Dip::Start();
		g_started = true;
	}

	std::int32_t DetonateAt(float a_x, float a_y, float a_z, std::string_view a_recipe)
	{
		if (!g_enabled) {
			return 0;
		}
		auto key = StemFromEditorID(a_recipe);
		if (key.empty()) {
			key = Lower(Trim(a_recipe));
		}
		const auto rec = FindRecipe(key);
		if (!rec) {
			return 0;
		}
		return Fire(a_x, a_y, a_z, key, *rec);
	}

	std::int32_t CoatAt(float a_x, float a_y, float a_z, std::string_view a_recipe, float a_dose)
	{
		if (!g_enabled) {
			return 0;
		}
		auto key = StemFromEditorID(a_recipe);
		if (key.empty()) {
			key = Lower(Trim(a_recipe));
		}
		const auto rec = FindRecipe(key);
		if (!rec) {
			return 0;
		}
		const float dose = std::clamp(a_dose, 0.02f, 1.0f);
		auto scaled = *rec;
		scaled.count = static_cast<std::uint32_t>(rec->count * dose);
		scaled.secondCount = static_cast<std::uint32_t>(rec->secondCount * dose);
		scaled.breakDamage = rec->breakDamage * dose;
		scaled.breakRadius = (std::max)(24.0f, rec->breakRadius * std::min(dose * 2.5f, 0.55f));
		return Fire(a_x, a_y, a_z, std::string{ "coat:" } + key, scaled);
	}

	bool RecipeMaterials(std::string_view a_key, std::uint32_t& a_mat, std::uint32_t& a_second)
	{
		auto key = StemFromEditorID(a_key);
		if (key.empty()) {
			key = Lower(Trim(a_key));
		}
		if (const auto rec = FindRecipe(key)) {
			a_mat = rec->material;
			a_second = rec->second;
			return true;
		}
		return false;
	}

	void OnHit(const RE::TESHitEvent& a_event)
	{
		Dip::OnHit(a_event);
		if (!g_enabled) {
			return;
		}
		auto key = KeyFromForm(a_event.projectileFormID);
		if (!key) {
			key = KeyFromForm(a_event.sourceFormID);
		}
		if (!key) {
			return;
		}
		const auto rec = FindRecipe(*key);
		if (!rec) {
			return;
		}
		float x = 0.0f;
		float y = 0.0f;
		float z = 0.0f;
		if (a_event.usesHitData) {
			const auto& loc = a_event.hitData.impactData.location;
			x = loc.x;
			y = loc.y;
			z = loc.z;
		} else if (auto* target = a_event.target.get()) {
			const auto p = target->GetPosition();
			x = p.x;
			y = p.y;
			z = p.z;
		} else {
			return;
		}
		Fire(x, y, z, *key, *rec);
	}

	void OnApply(const RE::TESMagicEffectApplyEvent& a_event)
	{
		if (!g_enabled) {
			return;
		}
		const auto kind = KindOfForm(a_event.magicEffect);
		if (kind != Kind::None && kind != Kind::Blast && kind != Kind::Splash &&
			kind != Kind::React && kind != Kind::Break && kind != Kind::Shatter) {
			return;
		}
		if (kind != Kind::None && kind != Kind::Blast && !KindEnabled(kind)) {
			return;
		}
		if (kind == Kind::Splash || kind == Kind::React || kind == Kind::Break ||
			kind == Kind::Shatter) {
			if (auto* mgef = RE::TESForm::LookupByID<RE::EffectSetting>(a_event.magicEffect)) {
				DispatchMGEF(
					mgef,
					a_event.caster.get(),
					a_event.target.get(),
					nullptr,
					0,
					1.0f,
					false);
			}
			return;
		}
		auto key = KeyFromForm(a_event.magicEffect);
		if (!key) {
			if (auto* form = RE::TESForm::LookupByID(a_event.magicEffect)) {
				if (const auto* edid = EditorID(form)) {
					auto stem = StemFromEditorID(edid);
					if (!stem.empty()) {
						key = stem;
					}
				}
			}
		}
		if (!key) {
			return;
		}
		const auto rec = FindRecipe(*key);
		if (!rec) {
			return;
		}
		auto* origin = a_event.target.get();
		if (!origin) {
			origin = a_event.caster.get();
		}
		if (!origin) {
			return;
		}
		const auto p = origin->GetPosition();
		Fire(p.x, p.y, p.z, *key, *rec);
	}

	void OnLoaded(RE::TESObjectREFR* a_ref)
	{
		if (!g_enabled || !a_ref) {
			return;
		}
		auto* base = a_ref->GetBaseObject().get();
		if (!base || !base->Is(RE::FormType::kACTI)) {
			return;
		}
		const auto* edid = EditorID(base);
		if (!edid) {
			return;
		}
		auto stem = StemFromEditorID(edid);
		if (stem.empty()) {
			return;
		}
		// Only the explosion-placed marker detonates on load. Grenades sitting
		// in the world must not go off when their 3D streams in.
		const auto lower = Lower(edid);
		if (!lower.starts_with("flp_blastref_")) {
			return;
		}
		const auto rec = FindRecipe(stem);
		if (!rec) {
			return;
		}
		const auto p = a_ref->GetPosition();
		Fire(p.x, p.y, p.z, stem, *rec);
		DisablePlacer(a_ref);
	}

	void OnApplyFinish(const RE::TESActiveEffectApplyFinishEvent& a_event)
	{
		if (!g_enabled || !a_event.applied) {
			return;
		}
		auto* effect = a_event.effect.get();
		auto* mgef = effect ? effect->GetBaseObject() : nullptr;
		if (!mgef) {
			return;
		}
		DispatchMGEF(
			mgef,
			a_event.caster.get(),
			a_event.target.get(),
			effect,
			0,
			MagScale(effect->GetEffectItem()),
			false);
	}

	void OnRemoved(const RE::TESActiveEffectRemovedEvent& a_event)
	{
		if (!g_enabled) {
			return;
		}
		auto* effect = a_event.effect.get();
		StopTracked(effect);
		if (!g_nativeStreams || !IsPulseEffect(effect)) {
			return;
		}
		if (auto* caster = CasterOf(effect)) {
			StopFacing(caster->GetFormID(), 0);
		}
	}

	void OnCast(const RE::TESSpellCastEvent& a_event)
	{
		if (!g_enabled) {
			return;
		}
		auto* caster = a_event.caster.get();
		if (!caster) {
			return;
		}
		bool pulsed = false;
		bool sawNative = false;
		VisitSpellEffects(a_event.spell, [&](RE::EffectSetting* a_mgef, RE::EffectItem* a_item) {
			const auto* edid = EditorID(a_mgef);
			if (!edid) {
				return;
			}
			const auto kind = KindFromEditorID(edid);
			Kind resolved = kind;
			if (resolved == Kind::None) {
				if (const auto mapped = MappedFromEditorID(edid)) {
					resolved = mapped->kind;
				}
			}
			if (resolved != Kind::None && resolved != Kind::Blast) {
				sawNative = true;
			}
			if (IsPulseKind(resolved)) {
				pulsed = true;
			}
			DispatchMGEF(
				a_mgef,
				caster,
				a_event.target.get(),
				nullptr,
				a_event.spell,
				MagScale(a_item),
				true);
		});
		if (!sawNative) {
			if (const auto* edid = FormEditorID(a_event.spell)) {
				auto kind = KindFromEditorID(edid);
				if (kind == Kind::None) {
					if (const auto mapped = MappedFromEditorID(edid)) {
						kind = mapped->kind;
					}
				}
				if (IsPulseKind(kind)) {
					pulsed = true;
				}
				DispatchEdid(
					edid,
					nullptr,
					caster,
					a_event.target.get(),
					nullptr,
					a_event.spell,
					1.0f,
					true);
			}
		}
		if (!pulsed && g_nativeStreams) {
			StopFacing(caster->GetFormID(), 0);
		}
	}

	void OnCastFail(const RE::TESSpellCastFailureEvent& a_event)
	{
		if (!g_enabled || !g_nativeStreams) {
			return;
		}
		auto* caster = a_event.caster.get();
		if (!caster) {
			return;
		}
		StopFacing(caster->GetFormID(), a_event.spell);
	}

	void OnPlayerEffect(const RE::TESPlayerActiveEffectEvent& a_event)
	{
		if (!g_enabled || !g_nativeStreams) {
			return;
		}
		auto* effect = a_event.effect.get();
		auto* mgef = effect ? effect->GetBaseObject() : nullptr;
		const auto* edid = EditorID(mgef);
		if (!edid) {
			return;
		}
		auto kind = KindFromEditorID(edid);
		std::string stem;
		if (kind == Kind::None) {
			const auto mapped = MappedFromEditorID(edid);
			if (!mapped || !IsPulseKind(mapped->kind)) {
				return;
			}
			kind = mapped->kind;
			stem = mapped->stem;
		} else if (!IsPulseKind(kind)) {
			return;
		} else {
			stem = StemFromKind(edid, kind);
		}
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return;
		}
		if (a_event.applied) {
			const auto rec = FindRecipe(stem);
			if (rec) {
				BeginStream(
					effect,
					player,
					nullptr,
					Scaled(*rec, MagScale(effect->GetEffectItem())),
					0,
					ModeFrom(kind, mgef));
			}
		} else {
			StopTracked(effect);
			StopFacing(player->GetFormID(), 0);
		}
	}

	void OnLimbCripple(const RE::TESLimbCrippleEvent& a_event)
	{
		if (!g_enabled || !g_nativeLimbs) {
			return;
		}
		auto* actor = a_event.actor.get();
		if (!actor) {
			return;
		}
		const auto query = LimbQuery(a_event.condition);
		if (query.empty()) {
			return;
		}
		if (a_event.crippled) {
			Morph::Cripple(actor, query);
		} else {
			Morph::RestoreLimb(actor, query);
		}
	}

	void Tick()
	{
	Emit::MagicScope magicBorn;  // spell liquid clears up instead of leaving residue
		if (!g_enabled || !g_nativeStreams) {
			return;
		}
		using clock = std::chrono::steady_clock;
		static auto last = clock::now();
		const auto now = clock::now();
		float dt = std::chrono::duration<float>(now - last).count();
		last = now;
		dt = std::clamp(dt, 0.0f, 0.25f);
		if (dt <= 0.0f) {
			return;
		}

		struct Pulse
		{
			std::uint32_t casterID{ 0 };
			std::uint32_t targetID{ 0 };
			std::uint32_t material{ 0 };
			std::uint32_t second{ ~0u };
			std::uint32_t count{ 0 };
			std::uint32_t secondCount{ 0 };
			float         speed{ 0.0f };
			float         secondSpeed{ 2.4f };
			float         breakDamage{ 0.0f };
			float         breakRadius{ 0.0f };
			StreamMode    mode{ StreamMode::Toward };
			float         lifetime{ 0.0f };
		};
		std::vector<Pulse> pulses;
		{
			const std::scoped_lock lock{ g_mutex };
			std::erase_if(g_streams, [](const LiveStream& a_row) {
				return !RE::TESForm::LookupByID<RE::TESObjectREFR>(a_row.casterID);
			});
			for (auto& row : g_streams) {
				row.accum += dt;
				while (row.accum >= row.pulse && row.pulse > 0.0f) {
					row.accum -= row.pulse;
					pulses.push_back(Pulse{
						row.casterID,
						row.targetID,
						row.material,
						row.second,
						row.count,
						row.secondCount,
						row.speed,
						row.secondSpeed,
						row.breakDamage,
						row.breakRadius,
						row.mode,
						row.lifetime,
					});
				}
			}
		}
		for (const auto& pulse : pulses) {
			auto* from = RE::TESForm::LookupByID<RE::TESObjectREFR>(pulse.casterID);
			if (!from) {
				continue;
			}
			auto* toward = pulse.targetID
				? RE::TESForm::LookupByID<RE::TESObjectREFR>(pulse.targetID)
				: nullptr;
			if (pulse.count > 0) {
				if (pulse.mode == StreamMode::Toward) {
					Emit::StreamToward(from, toward, pulse.material, pulse.count, pulse.speed, pulse.lifetime);
				} else {
					Emit::StreamFromActor(
						from, pulse.material, pulse.count, pulse.speed, pulse.mode == StreamMode::Drip, pulse.lifetime);
				}
			}
			if (pulse.second != ~0u && pulse.secondCount > 0) {
				if (pulse.mode == StreamMode::Toward) {
					Emit::StreamToward(from, toward, pulse.second, pulse.secondCount, pulse.secondSpeed, pulse.lifetime);
				} else {
					Emit::StreamFromActor(
						from, pulse.second, pulse.secondCount, pulse.secondSpeed, pulse.mode == StreamMode::Drip, pulse.lifetime);
				}
			}
			if (pulse.breakDamage > 0.0f && pulse.breakRadius > 0.0f) {
				RE::NiPoint3 p;
				if (toward && toward->As<RE::Actor>() && !toward->As<RE::Actor>()->IsDead()) {
					p = toward->GetPosition();
				} else {
					RE::NiPoint3 origin;
					RE::NiPoint3 dir;
					if (Emit::AimLook(from, origin, dir)) {
						const float reach = (std::max)(pulse.breakRadius, Emit::LookDistance());
						p = origin + (dir * reach);
					} else {
						auto* hit = toward ? toward : from;
						p = hit->GetPosition();
					}
				}
				Morph::DamageRadiusAs(
					p.x, p.y, p.z, pulse.breakRadius, pulse.breakDamage, pulse.material);
			}
		}
	}
}
