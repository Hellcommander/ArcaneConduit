#include "BodyMaterial.h"

#include "Config.h"
#include "MaterialFx.h"
#include "SurfaceFlow.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"

#include "Util/FormLookup.h"
#include "Util/Ini.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESRace.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ARC::BodyMaterial
{
	namespace
	{
		std::unordered_map<std::string, std::uint32_t> g_ids;
		std::vector<std::pair<std::string, std::string>> g_keywordNames;
		std::vector<std::pair<RE::BGSKeyword*, std::uint32_t>> g_keywords;
		std::unordered_map<std::uint32_t, float> g_hitCool;
		std::unordered_set<std::uint32_t>        g_dead;
		bool g_hitInstalled{ false };
		bool g_deathInstalled{ false };

		[[nodiscard]] std::string Fold(std::string_view a_value)
		{
			std::string out;
			out.reserve(a_value.size());
			for (unsigned char c : a_value) {
				if (std::isspace(c) != 0 || c == '_' || c == '-') {
					continue;
				}
				out.push_back(static_cast<char>(std::tolower(c)));
			}
			return out;
		}

		void Bind(std::string_view a_editorID, std::string_view a_material)
		{
			const auto key = Fold(a_editorID);
			if (key.empty()) {
				return;
			}
			const auto id = FLP::Catalog::Lookup(a_material);
			if (!id) {
				REX::WARN("[BodyMaterial] '{}' → unknown material '{}'.", a_editorID, a_material);
				return;
			}
			g_ids[key] = *id;
		}

		void BindKeyword(std::string_view a_keyword, std::string_view a_material)
		{
			const auto key = Fold(a_keyword);
			if (key.empty() || a_material.empty()) {
				return;
			}
			for (auto& pair : g_keywordNames) {
				if (Fold(pair.first) == key) {
					pair = { std::string(a_keyword), std::string(a_material) };
					return;
				}
			}
			g_keywordNames.emplace_back(a_keyword, a_material);
		}

		void SeedDefaults()
		{
			Bind("Arc_NPC_MyconidraPredatrix", "chitin");
			Bind("Arc_NPC_MyconidraJuvenile", "chitin");
			Bind("Arc_Race_Myconidra", "chitin");
			Bind("Arc_NPC_HydromeycelMistCrawler", "slime");
			Bind("Arc_Race_Hydromeycel", "slime");
			Bind("Arc_NPC_IronShellGrazer", "metal");
			Bind("Arc_Race_IronShell", "metal");
			Bind("Arc_NPC_SporeFlier", "chitin");
			Bind("Arc_NPC_MycohydraStrider", "chitin");
			Bind("Arc_Race_Mycohydra", "chitin");
			Bind("Arc_NPC_BurrowbackIronfeeder", "metal");
			Bind("Arc_Race_Burrowback", "metal");
			Bind("Arc_NPC_FogWispSporeling", "chitin");
			Bind("Arc_Race_FogWisp", "chitin");
			Bind("Arc_NPC_BoneGardenReclaimer", "chitin");
			Bind("Arc_Race_BoneGarden", "chitin");
			Bind("Arc_Race_SporeFlier", "chitin");
			BindKeyword("KW_MyconidraSpecies", "chitin");
			BindKeyword("KW_HydromeycelSpecies", "slime");
			BindKeyword("KW_IronShellSpecies", "metal");
			BindKeyword("KW_SporeFlierSpecies", "chitin");
			BindKeyword("KW_MycohydraSpecies", "chitin");
			BindKeyword("KW_BurrowbackSpecies", "metal");
			BindKeyword("KW_FogWispSpecies", "chitin");
			BindKeyword("KW_BoneGardenSpecies", "chitin");
		}

		[[nodiscard]] const char* EditorID(const RE::TESForm* a_form)
		{
			if (!a_form) {
				return nullptr;
			}
			const auto* edid = a_form->GetFormEditorID();
			return edid && edid[0] ? edid : nullptr;
		}

		[[nodiscard]] std::uint32_t FormKey(const RE::TESForm* a_form)
		{
			return a_form ? static_cast<std::uint32_t>(a_form->GetFormID()) : 0;
		}

		void Drip(RE::Actor* a_actor, std::uint32_t a_mat, float a_scale)
		{
			if (!a_actor) {
				return;
			}
			const auto& d = FLP::Catalog::Get(a_mat);
			const auto  n = static_cast<std::uint32_t>(std::clamp(8.0f * a_scale, 4.0f, 48.0f));
			(void)FLP::Emit::SplashFrom(a_actor, a_mat, n, std::max(0.35f, d.speed * 0.45f));
			if (d.emitLiquid || FLP::Catalog::IsLiquid(a_mat) || d.viscosity >= 0.35f) {
				(void)FLP::Emit::StreamFromActor(a_actor, a_mat, n / 2, d.speed * 0.6f, false);
			}
		}

		void SplitAround(RE::Actor* a_actor, std::uint32_t a_mat, float a_energy)
		{
			if (!a_actor) {
				return;
			}
			const auto pos = a_actor->GetPosition();
			const auto lo = static_cast<int>(FLP::Catalog::SplitMin(a_mat));
			const auto hi = static_cast<int>(FLP::Catalog::SplitMax(a_mat));
			const int  extra = std::clamp((lo + hi) / 2, 1, 8);
			for (int i = 0; i < extra; ++i) {
				const float ang = (6.2831853f * static_cast<float>(i)) / static_cast<float>(extra);
				RE::NiPoint3 at{ pos.x + std::cos(ang) * 42.0f, pos.y + std::sin(ang) * 42.0f, pos.z + 12.0f };
				MaterialFx::EmitDebris(at, a_mat, 0.45f);
				MaterialFx::HitWorld(at, a_mat, 70.0f, a_energy * 0.35f);
			}
		}

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESHitEvent& a_event,
				RE::BSTEventSource<RE::TESHitEvent>* /*a_source*/) override
			{
				auto* target = a_event.target.get();
				auto* victim = target ? target->As<RE::Actor>() : nullptr;
				if (!victim || victim->IsPlayerRef()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (!Of(victim)) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (victim->IsDead()) {
					OnDeath(victim);
					return RE::BSEventNotifyControl::kContinue;
				}
				float damage = 18.0f;
				if (a_event.usesHitData) {
					damage = std::max(a_event.hitData.healthDamage, a_event.hitData.totalDamage);
				}
				OnHit(victim, damage);
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class DeathSink final : public RE::BSTEventSink<RE::TESDeathEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESDeathEvent& a_event,
				RE::BSTEventSource<RE::TESDeathEvent>* /*a_source*/) override
			{
				auto* dying = a_event.actorDying.get();
				if (dying && !dying->IsPlayerRef() && Of(dying)) {
					OnDeath(dying);
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		HitSink   g_hitSink{};
		DeathSink g_deathSink{};
	}

	void Load()
	{
		g_ids.clear();
		g_keywordNames.clear();
		g_keywords.clear();
		SeedDefaults();

		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		if (!ini.Exists()) {
			return;
		}
		for (const auto& [key, value] : ini.GetSectionPairs("Bodies")) {
			Bind(key, value);
		}
		for (const auto& [key, value] : ini.GetSectionPairs("BodyKeywords")) {
			BindKeyword(key, value);
		}
	}

	void Init()
	{
		g_keywords.clear();
		for (const auto& [kw, mat] : g_keywordNames) {
			auto* form = SFCF::Forms::ByEditorID<RE::BGSKeyword>(kw);
			const auto id = FLP::Catalog::Lookup(mat);
			if (!form || !id) {
				continue;
			}
			g_keywords.emplace_back(form, *id);
		}
		REX::INFO("[BodyMaterial] {} editor IDs, {} keywords.", g_ids.size(), g_keywords.size());
	}

	void Install()
	{
		if (!g_hitInstalled) {
			if (auto* source = RE::TESHitEvent::GetEventSource()) {
				source->RegisterSink(&g_hitSink);
				g_hitInstalled = true;
			} else {
				REX::WARN("[BodyMaterial] TESHitEvent source missing.");
			}
		}
		if (!g_deathInstalled) {
			if (auto* source = RE::TESDeathEvent::GetEventSource()) {
				source->RegisterSink(&g_deathSink);
				g_deathInstalled = true;
			} else {
				REX::WARN("[BodyMaterial] TESDeathEvent source missing.");
			}
		}
		if (g_hitInstalled || g_deathInstalled) {
			REX::INFO(
				"[BodyMaterial] sinks hit={} death={}.",
				g_hitInstalled ? 1 : 0,
				g_deathInstalled ? 1 : 0);
		}
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		for (auto it = g_hitCool.begin(); it != g_hitCool.end();) {
			it->second -= a_seconds;
			if (it->second <= 0.0f) {
				it = g_hitCool.erase(it);
			} else {
				++it;
			}
		}
	}

	void Clear()
	{
		g_hitCool.clear();
		g_dead.clear();
	}

	std::optional<std::uint32_t> OfRecord(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return std::nullopt;
		}
		if (auto* npc = a_actor->GetNPC()) {
			if (const auto* edid = EditorID(npc)) {
				if (const auto it = g_ids.find(Fold(edid)); it != g_ids.end()) {
					return it->second;
				}
			}
		}
		if (a_actor->race) {
			if (const auto* edid = EditorID(a_actor->race)) {
				if (const auto it = g_ids.find(Fold(edid)); it != g_ids.end()) {
					return it->second;
				}
			}
		}
		for (const auto& [kw, id] : g_keywords) {
			if (kw && a_actor->HasKeyword(kw)) {
				return id;
			}
		}
		return std::nullopt;
	}

	std::optional<std::uint32_t> Of(RE::Actor* a_actor)
	{
		if (auto rec = OfRecord(a_actor)) {
			return rec;
		}
		return FLP::Morph::AuthoredMaterial(a_actor);
	}

	void OnHit(RE::Actor* a_victim, float a_damage)
	{
		if (!a_victim) {
			return;
		}
		const auto mat = Of(a_victim);
		if (!mat) {
			return;
		}
		const auto id = FormKey(a_victim);
		if (g_hitCool.contains(id)) {
			return;
		}
		g_hitCool[id] = 0.22f;
		const float damage = std::max(8.0f, a_damage);
		const auto  pos = a_victim->GetPosition();
		MaterialFx::Wound(a_victim, damage, *mat);
		MaterialFx::EmitDebris(pos, *mat, 0.55f);
		Drip(a_victim, *mat, 0.55f);
		MaterialFx::HitWorld(pos, *mat, 55.0f, damage);
		SurfaceFlow::Seed(a_victim, pos, *mat, 0.55f);
		(void)FLP::Morph::DamageAtAs(a_victim, pos.x, pos.y, pos.z, 48.0f, damage * 0.28f, *mat);
		if (MaterialFx::WantsDetach(*mat) && damage >= 36.0f) {
			(void)FLP::Morph::Detach(a_victim);
		}
		if (Config::Get().Verbose()) {
			REX::DEBUG("[BodyMaterial] hit {:#x} mat {}", id, *mat);
		}
	}

	void OnDeath(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return;
		}
		const auto id = FormKey(a_actor);
		if (!g_dead.insert(id).second) {
			return;
		}
		const auto mat = Of(a_actor);
		if (!mat) {
			return;
		}
		const auto pos = a_actor->GetPosition();
		MaterialFx::EmitDebris(pos, *mat, 1.25f);
		MaterialFx::AfterBreak(nullptr, pos, *mat, 160.0f, 0.35f);
		MaterialFx::HitWorld(pos, *mat, 120.0f, 160.0f);
		SurfaceFlow::Seed(a_actor, pos, *mat, 1.15f);
		SplitAround(a_actor, *mat, 160.0f);
		(void)FLP::Morph::Detach(a_actor);
		if (Config::Get().Verbose()) {
			REX::DEBUG("[BodyMaterial] death {:#x} mat {}", id, *mat);
		}
	}
}
