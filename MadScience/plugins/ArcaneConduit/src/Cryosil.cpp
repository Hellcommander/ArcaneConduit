#include "XenoMaster.h"
#include "Cryosil.h"

#include "Essence.h"
#include "PlanetContext.h"
#include "Wetness.h"
#include "Util/FormLookup.h"
#include "Config.h"
#include "Util/Bus.h"
#include "Util/BusPlan.h"
#include "Util/Ini.h"
#include "Util/ProcessActors.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSListForm.h"
#include "RE/B/BSContainer.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/P/ProcessLists.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectACTI.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESRace.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::Cryosil
{
	namespace
	{
		bool        g_enabled{ true };
		std::string g_siliconKeyword{ "KW_Chemosilicon" };
		std::string g_atmoItem{ "Arc_Misc_AtmoShieldModule" };
		std::string g_cryoItem{ "Arc_Misc_CryoCoreStabilizer" };
		std::string g_hydroItem{ "Arc_Misc_HydrophobicArmor" };
		std::string g_siligelItem{ "Arc_Alch_SiligelInfusion" };
		std::string g_nutrientItem{ "Arc_Alch_CryoNutrientPack" };
		std::string g_podKeyword{ "KW_CryosilHabitat" };
		std::string g_podItem{ "Arc_Furn_CryosilHabitatPod" };
		std::string g_isoItem{ "Arc_Misc_CryosilIsolationRig" };
		std::string g_isoKeyword{ "KW_CryosilIsolation" };

		float g_oxygenDps{ 14.0f };
		float g_heatDps{ 8.0f };
		float g_emergencyHeatDps{ 28.0f };
		float g_waterDps{ 22.0f };
		float g_hungerDps{ 2.5f };
		float g_siligelOxygenMul{ 0.30f };
		float g_dampenHeatMul{ 0.50f };
		float g_coreWarmDps{ 3.0f };
		float g_nativeTempC{ -90.0f };
		float g_coreFailTempC{ -20.0f };
		float g_wetThreshold{ 0.12f };
		float g_podRadius{ 420.0f };
		float g_followMax{ 380.0f };
		float g_behindOffset{ 90.0f };
		float g_tick{ 0.35f };
		float g_waterWarpCool{ 2.5f };
		float g_followWarpCool{ 3.0f };
		float g_humanColdDps{ 12.0f };
		float g_humanAtmoDps{ 16.0f };
		float g_humanSolventDps{ 24.0f };
		float g_breathLeakDps{ 10.0f };
		float g_breathRadius{ 180.0f };

		const std::pair<const char*, const char*> kSpecies[] = {
			{ "Arc_FLST_XM_Cryofoam", "Arc_NPC_CryofoamDrifter" },
			{ "Arc_FLST_XM_Silicaraptor", "Arc_NPC_Silicaraptor" },
			{ "Arc_FLST_XM_AmmoniaWraith", "Arc_NPC_AmmoniaWraith" },
			{ "Arc_FLST_XM_Cryoleviathan", "Arc_NPC_Cryoleviathan" },
			{ "Arc_FLST_XM_CeramicSentinel", "Arc_NPC_CeramicSentinel" },
		};
		const char* kSpeciesKeywords[] = {
			"KW_CryofoamDrifter",
			"KW_Silicaraptor",
			"KW_AmmoniaWraith",
			"KW_Cryoleviathan",
			"KW_CeramicSentinel",
		};

		bool            g_injected{ false };
		float           g_accum{ 0.0f };
		RE::TESForm*    g_atmo{ nullptr };
		RE::TESForm*    g_cryo{ nullptr };
		RE::TESForm*    g_hydro{ nullptr };
		RE::TESForm*    g_siligel{ nullptr };
		RE::TESForm*    g_nutrient{ nullptr };
		RE::TESForm*    g_pod{ nullptr };
		RE::TESForm*    g_iso{ nullptr };
		RE::BGSKeyword* g_silicon{ nullptr };
		RE::BGSKeyword* g_podKw{ nullptr };
		RE::BGSKeyword* g_isoKw{ nullptr };

		std::unordered_map<std::uint32_t, float> g_waterCool;
		std::unordered_map<std::uint32_t, float> g_followCool;

		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string out(a_text);
			for (char& ch : out) {
				if (ch >= 'A' && ch <= 'Z') {
					ch = static_cast<char>(ch - 'A' + 'a');
				}
			}
			return out;
		}

		void InjectXenoMaster()
		{
			if (g_injected) {
				return;
			}
			g_injected = true;
			// One paired entry per species (XenoMaster::Inject). The silicon family keyword is not
			// pushed on its own any more: a keyword without a list at the same index shifted every
			// later species onto the wrong list in Xeno Master's lookup.
			static bool done[std::size(kSpecies)]{};
			for (std::size_t i = 0; i < std::size(kSpecies); ++i) {
				XenoMaster::Inject("Cryosil", kSpecies[i].first, kSpeciesKeywords[i], kSpecies[i].second, done[i]);
			}
		}

		[[nodiscard]] std::int32_t CountForm(RE::Actor* a_actor, const RE::TESForm* a_form)
		{
			if (!a_actor || !a_form) {
				return 0;
			}
			std::int32_t count = 0;
			const auto   id = a_form->GetFormID();
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object || a_item.object->GetFormID() != id) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				for (const auto& stack : a_item.stacks) {
					count += static_cast<std::int32_t>(stack.count);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return count;
		}

		[[nodiscard]] bool HasItem(RE::Actor* a_a, RE::Actor* a_b, RE::TESForm* a_form)
		{
			return CountForm(a_a, a_form) > 0 || CountForm(a_b, a_form) > 0;
		}

		[[nodiscard]] bool HasIsolation(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return false;
			}
			if (CountForm(a_actor, g_iso) > 0) {
				return true;
			}
			if (!g_isoKw) {
				return false;
			}
			// TESObjectREFR::WornHasKeyword is CommonLibSF ID 0 on 1.16.244. Papyrus
			// Actor.WornHasKeyword calls ID 63619 (RVA 0xB6B750) as
			// (ref, keyword, 0, 1, 0) and tests the result for non-zero.
			using WornFn = std::int32_t (*)(RE::TESObjectREFR*, RE::BGSKeyword*, std::uint64_t, std::uint64_t, std::uint64_t);
			static REL::Relocation<WornFn> worn{ REL::ID(63619) };
			return worn(a_actor, g_isoKw, 0, 1, 0) != 0;
		}

		[[nodiscard]] bool IsSilicon(RE::Actor* a_actor)
		{
			if (!a_actor || !a_actor->race) {
				return false;
			}
			if (a_actor->race->HasKeywordString(g_siliconKeyword)) {
				return true;
			}
			for (const char* kw : kSpeciesKeywords) {
				if (a_actor->race->HasKeywordString(kw)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool IsTamed(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return false;
			}
			return a_actor->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate) ||
			       a_actor->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor);
		}

		[[nodiscard]] bool NativeWorld()
		{
			const auto planet = Lower(PlanetContext::PlanetEditorID());
			if (planet.find("pyrezero") != std::string::npos ||
			    planet.find("cryosil") != std::string::npos) {
				return true;
			}
			const auto atmo = Lower(PlanetContext::Atmosphere());
			if (atmo.find("orange") != std::string::npos &&
			    PlanetContext::TemperatureC() <= g_nativeTempC) {
				return true;
			}
			return false;
		}

		[[nodiscard]] bool Oxygenated()
		{
			if (PlanetContext::ShirtSleeve()) {
				return true;
			}
			const auto atmo = Lower(PlanetContext::Atmosphere());
			if (atmo.find("oxygen") != std::string::npos ||
			    atmo.find("o2") != std::string::npos ||
			    atmo.find("blue") != std::string::npos) {
				return true;
			}
			return false;
		}

		[[nodiscard]] bool NearHabitatPod(RE::Actor* a_actor)
		{
			if (!a_actor || (!g_pod && g_podKeyword.empty())) {
				return false;
			}
			auto* cell = a_actor->parentCell;
			if (!cell) {
				return false;
			}
			const auto pos = a_actor->GetPosition();
			bool       hit = false;
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(pos.x, pos.y, pos.z),
				g_podRadius,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (hit || !a_ref || a_ref->IsDisabled() || a_ref->IsDeleted()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto* base = a_ref->GetBaseObject().get();
					if (!base) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					bool match = g_pod && base->GetFormID() == g_pod->GetFormID();
					if (!match && g_podKw) {
						match = a_ref->HasKeyword(g_podKw);
					}
					if (!match) {
						if (auto* acti = base->As<RE::TESObjectACTI>()) {
							match = acti->HasKeywordString(g_podKeyword);
						}
					}
					if (!match) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (a_ref->GetPosition().GetDistance(pos) <= g_podRadius) {
						hit = true;
						return RE::BSContainer::ForEachResult::kStop;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			return hit;
		}

		void Wound(RE::Actor* a_victim, float a_damage)
		{
			if (!a_victim || a_damage <= 0.0f) {
				return;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			a_victim->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, -a_damage);
		}

		void WarpBehindPlayer(RE::Actor* a_actor, RE::Actor* a_player)
		{
			if (!a_actor || !a_player) {
				return;
			}
			const float yaw = a_player->GetAngleZ();
			auto        dest = a_player->GetPosition();
			dest.x -= std::sin(yaw) * g_behindOffset;
			dest.y -= std::cos(yaw) * g_behindOffset;
			a_actor->SetPosition(dest, true);
		}

		void VisitHigh(const std::function<void(RE::Actor*)>& a_fn)
		{
			SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kHighAndMiddleHigh, a_fn);
		}

		// --- Survival planned on the event bus (SFCF::BusPlan) ------------------
		// main tick: what each silicon creature carries / stands in (items, wetness,
		//            temperature, oxygen, tamed, distance to the player) as plain data;
		// worker:    the damage rate (oxygen, heat, water, hunger, breath leak) and
		//            whether a tamed one should be warped back to the player;
		// main tick: the warp (cooldowns re-checked) and the rate, which TickActor applies
		//            every tick until the next plan. Creature.Xeno.Cryosil.* events.
		struct SilInput
		{
			std::uint32_t id;
			bool          tamed, native, atmo, core, hydro, gel, fed, leak, inWater, oxygen, player;
			float         wet, temp, dist, waterCool, followCool;
		};

		struct SilOut
		{
			std::uint32_t id;
			float         dps;
			bool          warpWater, warpFollow;
		};

		struct SilBatch : SFCF::BusPlan::BatchBase
		{
			std::vector<SilInput> in;
			std::vector<SilOut>   out;
		};

		void SilWork(SilBatch& a_batch)
		{
			for (const auto& i : a_batch.in) {
				SilOut o{ i.id, 0.0f, false, false };
				o.warpWater = i.tamed && !i.hydro && (i.inWater || i.wet >= 0.85f) && i.waterCool <= 0.0f && i.player;
				o.warpFollow = !o.warpWater && i.tamed && i.oxygen && !i.atmo && i.player && i.followCool <= 0.0f &&
				               i.dist > g_followMax;
				if (i.native) {
					o.dps = i.leak ? g_breathLeakDps : 0.0f;
					a_batch.out.push_back(o);
					continue;
				}
				float dps = 0.0f;
				if (i.oxygen && !i.atmo) {
					dps += g_oxygenDps * (i.gel ? g_siligelOxygenMul : 1.0f);
				}
				if (i.temp > g_coreFailTempC) {
					dps += g_emergencyHeatDps * (i.tamed ? g_dampenHeatMul : 1.0f);
				} else if (i.temp > g_nativeTempC) {
					dps += i.core ? g_coreWarmDps : g_heatDps * (i.tamed ? g_dampenHeatMul : 1.0f);
				}
				if (!i.hydro && (i.inWater || i.wet >= g_wetThreshold)) {
					dps += g_waterDps * (i.inWater ? 1.0f : std::clamp(i.wet, 0.0f, 1.0f));
				}
				if (!i.fed) {
					dps += g_hungerDps;
				}
				o.dps = dps;
				a_batch.out.push_back(o);
			}
		}

		std::unordered_map<std::uint32_t, float> g_dps;  // planned damage rate, tick thread

		void SilApply(SilBatch& a_batch)
		{
			auto* player = Essence::PlayerActor();
			g_dps.clear();
			for (const auto& o : a_batch.out) {
				g_dps[o.id] = o.dps;
				if (!(o.warpWater || o.warpFollow) || !player) {
					continue;
				}
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(o.id);
				if (!actor || actor->IsDead() || !IsSilicon(actor) || !IsTamed(actor)) {
					continue;
				}
				if (o.warpWater && (HasItem(actor, player, g_hydro) ||
					(!actor->IsInWater() && Wetness::Of(actor) < 0.85f))) {
					continue;
				}
				if (o.warpFollow && (actor->GetPosition().GetDistance(player->GetPosition()) <= g_followMax ||
					HasItem(actor, player, g_atmo) || !Oxygenated())) {
					continue;
				}
				auto& cool = o.warpWater ? g_waterCool[o.id] : g_followCool[o.id];
				if (cool > 0.0f) {
					continue;
				}
				WarpBehindPlayer(actor, player);
				cool = o.warpWater ? g_waterWarpCool : g_followWarpCool;
				SFCF::Bus::Event e;
				e.topic = "Creature.Xeno.Cryosil.Warp";
				e.form = o.id;
				e.value = o.warpWater ? 1 : 2;  // 1 = out of the water, 2 = left behind
				(void)SFCF::Bus::Publish(std::move(e));
			}
		}

		SFCF::BusPlan::Planner<SilBatch> g_planner{ "AI.Xeno.Cryosil.Plan.Result", &SilWork, &SilApply };
		std::shared_ptr<SilBatch>        g_snap;  // filled during one Update pass

		void TickActor(RE::Actor* a_actor, RE::Actor* a_player, float a_seconds)
		{
			if (!a_actor || a_actor == a_player || a_actor->IsDead() || !IsSilicon(a_actor)) {
				return;
			}

			const auto id = static_cast<std::uint32_t>(a_actor->GetFormID());
			auto&      waterCool = g_waterCool[id];
			auto&      followCool = g_followCool[id];
			waterCool = std::max(0.0f, waterCool - a_seconds);
			followCool = std::max(0.0f, followCool - a_seconds);

			if (g_snap) {
				SilInput in{};
				in.id = id;
				in.tamed = IsTamed(a_actor);
				in.native = NativeWorld() || NearHabitatPod(a_actor);
				in.atmo = HasItem(a_actor, a_player, g_atmo);
				in.core = HasItem(a_actor, a_player, g_cryo);
				in.hydro = HasItem(a_actor, a_player, g_hydro);
				in.gel = HasItem(a_actor, a_player, g_siligel);
				in.fed = HasItem(a_actor, a_player, g_nutrient);
				in.player = a_player != nullptr;
				in.dist = a_player ? a_actor->GetPosition().GetDistance(a_player->GetPosition()) : 0.0f;
				in.leak = a_player && !HasIsolation(a_player) && !in.atmo && in.dist <= g_breathRadius;
				in.temp = PlanetContext::TemperatureC();
				in.wet = Wetness::Of(a_actor);
				in.inWater = a_actor->IsInWater();
				in.oxygen = Oxygenated();
				in.waterCool = waterCool;
				in.followCool = followCool;
				g_snap->in.push_back(in);
			}

			if (const auto it = g_dps.find(id); it != g_dps.end() && it->second > 0.0f) {
				Wound(a_actor, it->second * a_seconds);
			}
		}

		void TickPlayer(RE::Actor* a_player, float a_seconds)
		{
			if (!a_player || a_player->IsDead()) {
				return;
			}
			if (PlanetContext::ShirtSleeve()) {
				return;
			}
			if (!NativeWorld()) {
				return;
			}
			if (HasIsolation(a_player)) {
				return;
			}

			float dps = g_humanAtmoDps;
			const float temp = PlanetContext::TemperatureC();
			if (temp <= g_nativeTempC) {
				dps += g_humanColdDps;
			} else if (temp < 0.0f) {
				dps += g_humanColdDps * 0.5f;
			}
			const float wet = Wetness::Of(a_player);
			if (a_player->IsInWater() || wet >= g_wetThreshold) {
				dps += g_humanSolventDps * (a_player->IsInWater() ? 1.0f : std::clamp(wet, 0.0f, 1.0f));
			}
			Wound(a_player, dps * a_seconds);
		}

		void ResolveItems()
		{
			g_atmo = SFCF::Forms::ByEditorID(g_atmoItem);
			g_cryo = SFCF::Forms::ByEditorID(g_cryoItem);
			g_hydro = SFCF::Forms::ByEditorID(g_hydroItem);
			g_siligel = SFCF::Forms::ByEditorID(g_siligelItem);
			g_nutrient = SFCF::Forms::ByEditorID(g_nutrientItem);
			g_pod = SFCF::Forms::ByEditorID(g_podItem);
			g_iso = SFCF::Forms::ByEditorID(g_isoItem);
			g_silicon = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_siliconKeyword);
			g_podKw = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_podKeyword);
			g_isoKw = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_isoKeyword);
		}
	}

	namespace
	{
		// Distances are authored in legacy units (70 per metre); positions are metres on
		// 1.16.244, so a tamed silicon was warped 90 m behind the player. Convert once.
		void ToMetres()
		{
			g_podRadius = FromLegacyUnits(g_podRadius);
			g_followMax = FromLegacyUnits(g_followMax);
			g_behindOffset = FromLegacyUnits(g_behindOffset);
			g_breathRadius = FromLegacyUnits(g_breathRadius);
		}
	}

	void Load()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		if (!ini.Exists()) {
			ToMetres();
			return;
		}
		g_enabled = ini.GetBool("Cryosil", "bEnabled", g_enabled);
		g_siliconKeyword = ini.GetString("Cryosil", "sSiliconKeyword", g_siliconKeyword);
		g_atmoItem = ini.GetString("Cryosil", "sAtmoShield", g_atmoItem);
		g_cryoItem = ini.GetString("Cryosil", "sCryoCore", g_cryoItem);
		g_hydroItem = ini.GetString("Cryosil", "sHydroArmor", g_hydroItem);
		g_siligelItem = ini.GetString("Cryosil", "sSiligel", g_siligelItem);
		g_nutrientItem = ini.GetString("Cryosil", "sNutrientPack", g_nutrientItem);
		g_podKeyword = ini.GetString("Cryosil", "sHabitatKeyword", g_podKeyword);
		g_podItem = ini.GetString("Cryosil", "sHabitatPod", g_podItem);
		g_isoItem = ini.GetString("Cryosil", "sIsolationRig", g_isoItem);
		g_isoKeyword = ini.GetString("Cryosil", "sIsolationKeyword", g_isoKeyword);
		g_oxygenDps = ini.GetFloat("Cryosil", "fOxygenDps", g_oxygenDps);
		g_heatDps = ini.GetFloat("Cryosil", "fHeatDps", g_heatDps);
		g_emergencyHeatDps = ini.GetFloat("Cryosil", "fEmergencyHeatDps", g_emergencyHeatDps);
		g_waterDps = ini.GetFloat("Cryosil", "fWaterDps", g_waterDps);
		g_hungerDps = ini.GetFloat("Cryosil", "fHungerDps", g_hungerDps);
		g_siligelOxygenMul = ini.GetFloat("Cryosil", "fSiligelOxygenMul", g_siligelOxygenMul);
		g_dampenHeatMul = ini.GetFloat("Cryosil", "fHeatDampenMul", g_dampenHeatMul);
		g_coreWarmDps = ini.GetFloat("Cryosil", "fCoreWarmDps", g_coreWarmDps);
		g_nativeTempC = ini.GetFloat("Cryosil", "fNativeTempC", g_nativeTempC);
		g_coreFailTempC = ini.GetFloat("Cryosil", "fCoreFailTempC", g_coreFailTempC);
		g_wetThreshold = ini.GetFloat("Cryosil", "fWetThreshold", g_wetThreshold);
		g_podRadius = ini.GetFloat("Cryosil", "fHabitatRadius", g_podRadius);
		g_followMax = ini.GetFloat("Cryosil", "fOxygenFollowMax", g_followMax);
		g_behindOffset = ini.GetFloat("Cryosil", "fStayBehindOffset", g_behindOffset);
		g_tick = ini.GetFloat("Cryosil", "fTick", g_tick);
		g_humanColdDps = ini.GetFloat("Cryosil", "fHumanColdDps", g_humanColdDps);
		g_humanAtmoDps = ini.GetFloat("Cryosil", "fHumanAtmoDps", g_humanAtmoDps);
		g_humanSolventDps = ini.GetFloat("Cryosil", "fHumanSolventDps", g_humanSolventDps);
		g_breathLeakDps = ini.GetFloat("Cryosil", "fBreathLeakDps", g_breathLeakDps);
		g_breathRadius = ini.GetFloat("Cryosil", "fBreathRadius", g_breathRadius);
		ToMetres();
	}

	void Init()
	{
		g_injected = false;
		g_accum = 0.0f;
		g_waterCool.clear();
		g_followCool.clear();
		ResolveItems();
		InjectXenoMaster();

		if (!g_enabled) {
			REX::INFO("[Cryosil] off-world survival disabled.");
			return;
		}
		if (!g_silicon) {
			REX::WARN("[Cryosil] silicon keyword '{}' missing.", g_siliconKeyword);
		}
		if (!g_atmo || !g_cryo || !g_hydro) {
			REX::WARN("[Cryosil] essential modules missing — inject the new EDIDs, then CK-resave.");
		}
		if (!g_iso) {
			REX::WARN("[Cryosil] isolation rig '{}' missing — humans are unshielded on Cryosil Prime.", g_isoItem);
		}
		REX::INFO(
			"[Cryosil] survival on. silicon O2={:.1f}/s heat={:.1f}/s | human atmo={:.1f}/s cold={:.1f}/s leak={:.1f}/s",
			g_oxygenDps,
			g_heatDps,
			g_humanAtmoDps,
			g_humanColdDps,
			g_breathLeakDps);
	}

	void Update(float a_seconds)
	{
		static std::uint64_t lastEra = 0;
		if (const auto era = SFCF::Bus::Era(); era != lastEra) {
			lastEra = era;
			g_dps.clear();
			g_waterCool.clear();
			g_followCool.clear();
		}
		if (!g_enabled || a_seconds <= 0.0f) {
			return;
		}
		g_accum += a_seconds;
		if (g_accum < g_tick) {
			for (auto& [id, cool] : g_waterCool) {
				cool = std::max(0.0f, cool - a_seconds);
			}
			for (auto& [id, cool] : g_followCool) {
				cool = std::max(0.0f, cool - a_seconds);
			}
			return;
		}
		const float dt = g_accum;
		g_accum = 0.0f;

		if (!g_atmo || !g_iso) {
			ResolveItems();
		}

		auto* player = Essence::PlayerActor();
		TickPlayer(player, dt);
		g_snap = std::make_shared<SilBatch>();
		VisitHigh([&](RE::Actor* actor) {
			TickActor(actor, player, dt);
		});
		if (!g_snap->in.empty()) {
			g_planner.Run(std::move(g_snap));
		}
		g_snap.reset();
	}
}
