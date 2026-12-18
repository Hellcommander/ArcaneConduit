#include "XenoMaster.h"
#include "Myconidra.h"

#include "Audio.h"
#include "BodyMaterial.h"
#include "Input.h"
#include "Kinetics.h"
#include "RiftDungeon.h"
#include "Motion.h"
#include "Targeting.h"
#include "Config.h"
#include "Util/Bus.h"
#include "Util/BusPlan.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/Jobs.h"
#include "Util/RefrSidecar.h"
#include "VmBridge.h"

#include "Gameplay.h"

#include "SFSE/InputMap.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSKeywordForm.h"
#include "RE/B/BGSListForm.h"
#include "RE/B/BGSProjectile.h"
#include "RE/B/BSTEvent.h"
#include "RE/C/Calendar.h"
#include "RE/E/Events.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiMatrix3.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiUpdateData.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"

#include <utility>

#include <memory>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace ARC::Myconidra
{
	namespace
	{
		namespace fs = std::filesystem;

		bool        g_enabled{ true };
		bool        g_predation{ true };
		float       g_hungryMinutes{ 120.0f };
		float       g_starvingMinutes{ 360.0f };
		float       g_humidRegen{ 3.0f };
		float       g_starvingSpeed{ 1.10f };
		float       g_drainPerSec{ 8.0f };
		float       g_transferShare{ 0.35f };
		float       g_latchSeconds{ 3.2f };
		float       g_mawRange{ 140.0f };
		float       g_yankForce{ 220.0f };
		float       g_hitCooldown{ 1.25f };
		float       g_mawBiteInterval{ 1.1f };
		bool        g_grabStruggle{ true };
		std::int32_t g_struggleNeeded{ 2 };
		float       g_struggleWindow{ 2.0f };
		float       g_struggleDebounce{ 0.22f };
		float       g_grabYankInterval{ 0.40f };
		float       g_mawYankInterval{ 0.22f };
		float       g_drainYankScale{ 0.70f };
		float       g_mawYankScale{ 1.20f };
		float       g_escapeShove{ 12.0f };
		bool        g_tendrilAim{ true };
		float       g_tendrilRange{ 900.0f };
		float       g_tendrilRate{ 5.0f };
		float       g_tendrilSway{ 0.14f };
		std::int32_t g_tendrilAxis{ 0 };
		std::int32_t g_tendrilCount{ 8 };
		float       g_tendrilClock{ 0.0f };
		bool        g_tendrilBoundLogged{ false };
		std::int32_t g_feedsToEgg{ 3 };
		std::string g_speciesEditorID{ "KW_MyconidraSpecies" };
		std::string g_hungerAV{ "Arc_AV_MyconidraHunger" };
		std::string g_mireCell{ "ArcCELLVeilMire" };
		std::string g_mireMarker{ "Arc_REFR_MireWarp" };
		std::string g_xmList{ "Arc_FLST_XM_Myconidra" };
		std::string g_xmKeyword{ "KW_MyconidraSpecies" };
		std::string g_thornProj{ "Arc_Proj_MyconidraThorn" };
		std::string g_bleedSpell{ "Arc_Spell_ThornBleed" };
		std::string g_slowSpell{ "Arc_Spell_ThornSlow" };
		std::string g_mawBiteSpell{ "Arc_Spell_MawBite" };
		std::string g_mawEnzymeSpell{ "Arc_Spell_MawEnzyme" };
		std::string g_eggForm{ "Arc_ACTI_MyconidraEgg" };
		std::string g_thornImpact{ "Arc_Expl_ThornImpact" };
		std::string g_defensiveExpl{ "Arc_Expl_SporeBurstDefensive" };
		std::string g_sporeBurstExpl{ "Arc_Expl_SporeBurst" };
		std::string g_sporeBreath{ "Arc_Hazd_SporeBreath" };
		std::string g_sporeCloud{ "Arc_Hazd_SporeCloud" };
		std::string g_hallucShader{ "Arc_EFSH_SporeHalluc" };
		float       g_hallucRange{ 300.0f };
		float       g_hallucSeconds{ 10.0f };
		float       g_defensiveCooldown{ 3.0f };
		float       g_breathInterval{ 2.2f };
		bool        g_ryujin{ true };
		std::string g_ryujinContract{ "Arc_Book_RyujinThornContract" };
		std::int32_t g_ryujinStage{ 0 };

		SFCF::RefrSidecar::BoundRefr g_marker;
		RE::BGSKeyword*     g_species{ nullptr };
		RE::ActorValueInfo* g_hungerInfo{ nullptr };
		RE::BGSProjectile*  g_thorn{ nullptr };
		RE::SpellItem*      g_bleed{ nullptr };
		RE::SpellItem*      g_slow{ nullptr };
		RE::SpellItem*      g_mawBite{ nullptr };
		RE::SpellItem*      g_mawEnzyme{ nullptr };
		RE::TESForm*        g_egg{ nullptr };
		RE::TESForm*        g_thornImpactForm{ nullptr };
		RE::TESForm*        g_defensiveForm{ nullptr };
		RE::TESForm*        g_sporeBurstForm{ nullptr };
		RE::TESForm*        g_sporeBreathForm{ nullptr };
		RE::TESForm*        g_sporeCloudForm{ nullptr };
		RE::TESForm*        g_hallucForm{ nullptr };
		float               g_hallucCool{ 0.0f };

		struct ActorState
		{
			float        lastFeedDays{ 0.0f };
			std::int32_t consec{ 0 };
			std::int32_t hunger{ 1 };
		};

		enum class PredStage : std::uint8_t
		{
			Drain = 0,
			Maw = 1,
		};

		struct Latch
		{
			std::uint32_t predator{ 0 };
			std::uint32_t prey{ 0 };
			PredStage     stage{ PredStage::Drain };
			float         elapsed{ 0.0f };
			float         biteCool{ 0.0f };
			float         breathCool{ 0.0f };
			float         yankCool{ 0.0f };
			float         struggleCool{ 0.0f };
			std::int32_t  struggles{ 0 };
			bool          fed{ false };
			bool          escaped{ false };
			bool          hudGrab{ false };
			bool          hudMaw{ false };
			std::uint32_t loopSound{ 0 };
		};

		std::unordered_map<std::uint32_t, ActorState> g_actors;
		std::unordered_map<std::uint32_t, float>      g_eggs;  // formID -> spawn day
		std::unordered_map<std::uint32_t, float>      g_hitCool;  // prey -> remaining
		std::unordered_map<std::uint32_t, float>      g_defensiveCool;  // predator -> remaining
		std::vector<RE::Actor*>                       g_live;
		std::vector<Latch>                            g_latches;
		bool                                          g_injected{ false };
		bool                                          g_installed{ false };

		struct TendrilBone
		{
			RE::NiAVObject* node{ nullptr };
			RE::NiMatrix3   rest{};
			bool            restOk{ false };
		};

		struct TendrilChain
		{
			TendrilBone root;
			TendrilBone mid;
			TendrilBone tip;
		};

		struct TendrilCache
		{
			RE::NiAVObject*            root3D{ nullptr };
			std::array<TendrilChain, 16> chains{};
			std::int32_t               count{ 0 };
			TendrilBone                tongue[3]{};
		};

		std::unordered_map<std::uint32_t, TendrilCache> g_tendrilCache;

		[[nodiscard]] float DaysNow()
		{
			if (auto* cal = RE::Calendar::GetSingleton()) {
				return cal->GetDaysPassedExact();
			}
			return 0.0f;
		}

		[[nodiscard]] fs::path StatePath()
		{
			if (const char* local = std::getenv("LOCALAPPDATA")) {
				return fs::path(local) / "ArcaneConduit" / "myconidra.json";
			}
			return fs::path("ArcaneConduit") / "myconidra.json";
		}

		void SaveState()
		{
			nlohmann::json doc;
			doc["v"] = 2;
			doc["actors"] = nlohmann::json::object();
			for (const auto& [id, st] : g_actors) {
				doc["actors"][SFCF::RefrSidecar::ToHex(id)] = {
					{ "lastFeedDays", st.lastFeedDays },
					{ "consec", st.consec },
					{ "hunger", st.hunger },
				};
			}
			doc["eggs"] = nlohmann::json::object();
			for (const auto& [id, day] : g_eggs) {
				doc["eggs"][SFCF::RefrSidecar::ToHex(id)] = day;
			}
			doc["ryujinStage"] = g_ryujinStage;

			const auto path = StatePath();
			SFCF::Jobs::WriteText(path.string(), doc.dump(2));
		}

		void LoadState()
		{
			const auto path = StatePath();
			std::ifstream in(path);
			if (!in) {
				return;
			}
			try {
				nlohmann::json doc;
				in >> doc;
				g_actors.clear();
				g_eggs.clear();
				if (doc.contains("actors") && doc["actors"].is_object()) {
					for (auto& [key, val] : doc["actors"].items()) {
						const auto id = SFCF::RefrSidecar::Parse(key);
						if (id == 0) {
							continue;
						}
						ActorState st;
						st.lastFeedDays = val.value("lastFeedDays", 0.0f);
						st.consec = val.value("consec", 0);
						st.hunger = val.value("hunger", 1);
						g_actors[id] = st;
					}
				}
				if (doc.contains("eggs") && doc["eggs"].is_object()) {
					for (auto& [key, val] : doc["eggs"].items()) {
						const auto id = SFCF::RefrSidecar::Parse(key);
						if (id == 0) {
							continue;
						}
						g_eggs[id] = val.get<float>();
					}
				}
				g_ryujinStage = doc.value("ryujinStage", 0);
			} catch (const std::exception& e) {
				REX::WARN("[Myconidra] state parse failed: {}", e.what());
			}
		}

		[[nodiscard]] std::int32_t HungerFromMinutes(float a_minutes)
		{
			if (a_minutes < g_hungryMinutes) {
				return 0;
			}
			if (a_minutes < g_starvingMinutes) {
				return 1;
			}
			return 2;
		}

		void ApplyHunger(RE::Actor* a_actor, ActorState& a_st)
		{
			if (!a_actor || a_actor->IsDead()) {
				return;
			}
			const float minutes = std::max(0.0f, (DaysNow() - a_st.lastFeedDays) * 1440.0f);
			const auto  hunger = HungerFromMinutes(minutes);
			a_st.hunger = hunger;
			if (g_hungerInfo) {
				a_actor->SetActorValue(*g_hungerInfo, static_cast<float>(hunger));
			}
			if (auto* av = RE::ActorValue::GetSingleton(); av && av->speedMult) {
				const float speed = hunger >= 2 ? 100.0f * g_starvingSpeed : 100.0f;
				a_actor->SetActorValue(*av->speedMult, speed);
			}
		}

		void InjectXenoMaster()
		{
			XenoMaster::Inject("Myconidra", g_xmList, g_xmKeyword, "Arc_NPC_MyconidraPredatrix", g_injected);
			XenoMaster::TagNPC("Arc_NPC_MyconidraJuvenile");
		}

		[[nodiscard]] bool InMire(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref || !a_ref->parentCell) {
				return false;
			}
			const char* edid = a_ref->parentCell->GetFormEditorID();
			if (!edid) {
				return false;
			}
			// The CK saved the cell as ArcCELLVeilMire; the INI default (and the
			// generator) say ArcCELLVeilMire. Compare with underscores ignored.
			const auto squash = [](std::string_view a_s) {
				std::string out;
				out.reserve(a_s.size());
				for (const char c : a_s) {
					if (c != '_') {
						out.push_back(c);
					}
				}
				return out;
			};
			if (squash(g_mireCell) == squash(edid)) {
				return true;
			}
			// The cave with geometry lives in ArcaneConduit_Rift.esm (RiftBind.json).
			const auto cave = RiftDungeon::CaveCellEditorID();
			return !cave.empty() && squash(cave) == squash(edid);
		}

		[[nodiscard]] bool IsMyconidra(RE::Actor* a_actor)
		{
			return a_actor && g_species && a_actor->HasKeyword(g_species);
		}

		[[nodiscard]] bool IsThornHit(const RE::TESHitEvent& a_event)
		{
			return g_thorn && a_event.projectileFormID != 0 &&
			       a_event.projectileFormID == g_thorn->GetFormID();
		}

		[[nodiscard]] bool IsMeleeHit(const RE::TESHitEvent& a_event)
		{
			return a_event.projectileFormID == 0;
		}

		[[nodiscard]] bool IsEnergyWeapon(const RE::TESHitEvent& a_event)
		{
			if (a_event.sourceFormID == 0) {
				return false;
			}
			auto* form = RE::TESForm::LookupByID(a_event.sourceFormID);
			auto* weap = form ? form->As<RE::TESObjectWEAP>() : nullptr;
			if (!weap) {
				return false;
			}
			return weap->HasKeywordString("WeaponTypeLaser") ||
			       weap->HasKeywordString("WeaponTypeParticleBeam") ||
			       weap->HasKeywordString("WeaponTypeEM");
		}

		void PlaceExpl(RE::TESForm* a_form, RE::TESObjectREFR* a_at)
		{
			if (a_form && a_at) {
				(void)VmBridge::PlaceExplosion(a_form->GetFormID(), a_at);
			}
		}

		void PlaceHaz(RE::TESForm* a_form, RE::TESObjectREFR* a_at)
		{
			if (a_form && a_at) {
				(void)VmBridge::PlaceHazard(a_form->GetFormID(), a_at);
			}
		}

		void TryHallucinate(RE::TESObjectREFR* a_origin)
		{
			if (!a_origin || !g_hallucForm || g_hallucCool > 0.0f) {
				return;
			}
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || player->IsDead()) {
				return;
			}
			if (a_origin->GetPosition().GetDistance(player->GetPosition()) > g_hallucRange) {
				return;
			}
			(void)VmBridge::PlayShader(g_hallucForm->GetFormID(), player, g_hallucSeconds);
			g_hallucCool = g_hallucSeconds;
		}

		void ReleaseSporeCloud(RE::TESObjectREFR* a_at)
		{
			PlaceExpl(g_sporeBurstForm, a_at);
			PlaceHaz(g_sporeCloudForm, a_at);
			TryHallucinate(a_at);
			if (a_at) {
				Audio::Play("myconidra_spore", a_at->GetPosition(), false);
			}
		}

		void DefensiveBurst(RE::Actor* a_myconidra)
		{
			if (!a_myconidra) {
				return;
			}
			const auto id = static_cast<std::uint32_t>(a_myconidra->GetFormID());
			if (g_defensiveCool.contains(id)) {
				return;
			}
			PlaceExpl(g_defensiveForm, a_myconidra);
			Audio::Play("myconidra_spore", a_myconidra->GetPosition(), false);
			g_defensiveCool[id] = g_defensiveCooldown;
		}

		void ApplyThornSpells(RE::Actor* a_predator, RE::Actor* a_prey)
		{
			if (!a_predator || !a_prey) {
				return;
			}
			if (g_bleed) {
				(void)VmBridge::CastSpell(a_predator, g_bleed, a_prey);
			}
			if (g_slow) {
				(void)VmBridge::CastSpell(a_predator, g_slow, a_prey);
			}
		}

		void ApplyMawSpells(RE::Actor* a_predator, RE::Actor* a_prey)
		{
			if (!a_predator || !a_prey) {
				return;
			}
			if (g_mawBite) {
				(void)VmBridge::CastSpell(a_predator, g_mawBite, a_prey);
			}
			if (g_mawEnzyme) {
				(void)VmBridge::CastSpell(a_predator, g_mawEnzyme, a_prey);
			}
		}

		void Hud(const char* a_text)
		{
			(void)VmBridge::NotifyHud(a_text);
		}

		[[nodiscard]] bool IsPlayerPrey(const Latch& a_latch)
		{
			return a_latch.prey == 0x00000014;
		}

		void PullPrey(RE::Actor* a_predator, RE::Actor* a_prey, float a_scale)
		{
			if (!a_predator || !a_prey || a_scale <= 0.0f || g_yankForce <= 0.0f) {
				return;
			}
			const float dist = a_predator->GetPosition().GetDistance(a_prey->GetPosition());
			if (dist < 28.0f) {
				return;
			}
			const float stretch = std::clamp(dist / std::max(40.0f, g_mawRange), 0.40f, 1.55f);
			(void)Motion::Yank(a_prey, a_predator, g_yankForce * a_scale * stretch);
			if (!a_prey->IsPlayerRef()) {
				Kinetics::Track(a_prey, a_predator);
			}
		}

		void ResetLatchCombat(Latch& a_latch, std::uint32_t a_prey)
		{
			a_latch.prey = a_prey;
			a_latch.stage = PredStage::Drain;
			a_latch.elapsed = 0.0f;
			a_latch.biteCool = 0.0f;
			a_latch.breathCool = 0.0f;
			a_latch.yankCool = 0.0f;
			a_latch.struggleCool = 0.0f;
			a_latch.struggles = 0;
			a_latch.fed = false;
			a_latch.escaped = false;
			a_latch.hudGrab = false;
			a_latch.hudMaw = false;
		}

		void NoteStruggle(RE::Actor* a_actor)
		{
			if (!g_grabStruggle || !a_actor || !a_actor->IsPlayerRef()) {
				return;
			}
			const auto id = static_cast<std::uint32_t>(a_actor->GetFormID());
			for (auto& latch : g_latches) {
				if (latch.prey != id || latch.stage != PredStage::Drain || latch.escaped) {
					continue;
				}
				if (latch.struggleCool > 0.0f) {
					return;
				}
				latch.struggleCool = g_struggleDebounce;
				latch.struggles += 1;
				if (latch.struggles >= g_struggleNeeded) {
					latch.escaped = true;
					return;
				}
				Hud("Tearing free — once more.");
				return;
			}
		}

		void TickStruggleInput()
		{
			if (!g_grabStruggle || !Input::Installed() || !Input::Live()) {
				return;
			}
			bool grabbing = false;
			for (const auto& latch : g_latches) {
				if (IsPlayerPrey(latch) && latch.stage == PredStage::Drain && !latch.escaped) {
					grabbing = true;
					break;
				}
			}
			if (!grabbing) {
				return;
			}

			if (Input::ConsumeTap(0x39, 0.40f) ||
			    Input::ConsumeTap(SFSE::InputMap::kGamepadButtonOffset_A, 0.40f)) {
				if (auto* player = RE::PlayerCharacter::GetSingleton()) {
					NoteStruggle(player);
				}
				return;
			}

			const bool sprint =
				Input::Held(0x2A) || Input::Held(0x1D) ||
				Input::Held(SFSE::InputMap::kGamepadButtonOffset_LEFT_THUMB) ||
				Input::Held(SFSE::InputMap::kGamepadButtonOffset_LEFT_SHOULDER);
			static bool wasSprint{ false };
			if (sprint && !wasSprint) {
				if (auto* player = RE::PlayerCharacter::GetSingleton()) {
					NoteStruggle(player);
				}
			}
			wasSprint = sprint;
		}

		void WatchStruggleKeys()
		{
			if (!Input::Installed()) {
				return;
			}
			Input::Watch(0x39);  // Space — jump
			Input::Watch(0x2A);  // LShift — sprint
			Input::Watch(0x1D);  // LCtrl
			Input::Watch(SFSE::InputMap::kGamepadButtonOffset_A);
			Input::Watch(SFSE::InputMap::kGamepadButtonOffset_LEFT_THUMB);
			Input::Watch(SFSE::InputMap::kGamepadButtonOffset_LEFT_SHOULDER);
		}

		[[nodiscard]] RE::NiAVObject* Actor3D(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return nullptr;
			}
			const auto lock = a_actor->loadedData.LockRead();
			const auto* data = *lock;
			if (!data) {
				return nullptr;
			}
			return data->data3D.get();
		}

		[[nodiscard]] RE::NiAVObject* FindNode(RE::NiAVObject* a_root, const char* a_name)
		{
			if (!a_root || !a_name) {
				return nullptr;
			}
			const RE::BSFixedString name{ a_name };
			if (auto* node = a_root->GetAsNiNode()) {
				if (auto* found = node->FindObjectRecursive(name)) {
					return found;
				}
			}
			return a_root->GetObjectByName(name);
		}

		[[nodiscard]] RE::NiMatrix3 LookAt(const RE::NiPoint3& a_forward)
		{
			RE::NiPoint3 fwd = a_forward;
			if (fwd.Unitize() <= 1.0e-4f) {
				return RE::NiMatrix3::IDENTITY;
			}
			RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
			if (std::abs(fwd.Dot(up)) > 0.92f) {
				up = RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
			RE::NiPoint3 right = up.Cross(fwd);
			if (right.Unitize() <= 1.0e-4f) {
				right = RE::NiPoint3{ 1.0f, 0.0f, 0.0f };
			}
			RE::NiPoint3 trueUp = fwd.Cross(right);
			trueUp.Unitize();
			if (g_tendrilAxis == 1) {
				// Y-forward, X-right, Z-up
				return RE::NiMatrix3(
					right.x, fwd.x, trueUp.x, 0.0f,
					right.y, fwd.y, trueUp.y, 0.0f,
					right.z, fwd.z, trueUp.z, 0.0f);
			}
			// X-forward (niftools bone axis), Y-right, Z-up
			return RE::NiMatrix3(
				fwd.x, right.x, trueUp.x, 0.0f,
				fwd.y, right.y, trueUp.y, 0.0f,
				fwd.z, right.z, trueUp.z, 0.0f);
		}

		[[nodiscard]] RE::NiPoint3 Col(const RE::NiMatrix3& a_m, int a_i)
		{
			return RE::NiPoint3{ a_m.entry[0][a_i], a_m.entry[1][a_i], a_m.entry[2][a_i] };
		}

		void SetCol(RE::NiMatrix3& a_m, int a_i, RE::NiPoint3 a_v)
		{
			a_v.Unitize();
			a_m.entry[0][a_i] = a_v.x;
			a_m.entry[1][a_i] = a_v.y;
			a_m.entry[2][a_i] = a_v.z;
		}

		[[nodiscard]] RE::NiMatrix3 Nlerp(const RE::NiMatrix3& a_a, const RE::NiMatrix3& a_b, float a_t)
		{
			const float t = std::clamp(a_t, 0.0f, 1.0f);
			RE::NiMatrix3 out;
			for (int i = 0; i < 3; ++i) {
				const auto a = Col(a_a, i);
				const auto b = Col(a_b, i);
				SetCol(out, i, a + (b - a) * t);
			}
			return out;
		}

		void BindBone(TendrilBone& a_bone, RE::NiAVObject* a_root, const char* a_name)
		{
			a_bone.node = FindNode(a_root, a_name);
			if (a_bone.node && !a_bone.restOk) {
				a_bone.rest = a_bone.node->local.rotate;
				a_bone.restOk = true;
			}
		}

		bool BindTendrils(RE::Actor* a_actor, TendrilCache& a_cache)
		{
			auto* root = Actor3D(a_actor);
			if (!root) {
				a_cache.root3D = nullptr;
				a_cache.count = 0;
				return false;
			}
			if (a_cache.root3D == root && a_cache.count > 0) {
				return true;
			}
			a_cache = TendrilCache{};
			a_cache.root3D = root;
			const int pairs = std::clamp(g_tendrilCount, 1, 8);
			char name[48];
			for (int side = 0; side < 2; ++side) {
				const char* lr = side == 0 ? "L" : "R";
				for (int i = 1; i <= pairs; ++i) {
					auto& chain = a_cache.chains[static_cast<std::size_t>(a_cache.count)];
					std::snprintf(name, sizeof(name), "Tendril_%s_%02d", lr, i);
					BindBone(chain.root, root, name);
					std::snprintf(name, sizeof(name), "TendrilMid_%s_%02d", lr, i);
					BindBone(chain.mid, root, name);
					std::snprintf(name, sizeof(name), "TendrilTip_%s_%02d", lr, i);
					BindBone(chain.tip, root, name);
					if (chain.root.node || chain.mid.node || chain.tip.node) {
						++a_cache.count;
					}
				}
			}
			BindBone(a_cache.tongue[0], root, "TongueTendril_Root");
			BindBone(a_cache.tongue[1], root, "TT_Mid");
			BindBone(a_cache.tongue[2], root, "TT_Tip");
			return a_cache.count > 0;
		}

		void AimBone(TendrilBone& a_bone, const RE::NiPoint3& a_worldTarget, float a_blend, float a_sway)
		{
			if (!a_bone.node || !a_bone.restOk) {
				return;
			}
			auto* parent = a_bone.node->parent;
			RE::NiMatrix3 desired = a_bone.rest;
			const auto origin = a_bone.node->world.translate;
			auto dir = a_worldTarget - origin;
			if (dir.Unitize() > 1.0e-4f) {
				const auto worldAim = LookAt(dir);
				if (parent) {
					desired = parent->world.rotate.Transpose() * worldAim;
				} else {
					desired = worldAim;
				}
			}
			if (std::abs(a_sway) > 1.0e-4f) {
				RE::NiMatrix3 twist = RE::NiMatrix3::IDENTITY;
				const float c = std::cos(a_sway);
				const float s = std::sin(a_sway);
				twist.entry[0][0] = c;
				twist.entry[0][1] = -s;
				twist.entry[1][0] = s;
				twist.entry[1][1] = c;
				desired = desired * twist;
			}
			a_bone.node->local.rotate = Nlerp(a_bone.node->local.rotate, desired, a_blend);
			RE::NiUpdateData upd;
			upd.delta = 0.0f;
			(void)a_bone.node->UpdateWorldData(&upd);
		}

		// Grab milestones on the event bus (sounds, HUD and the planner listen; the
		// latch itself is per-frame physics and damage and stays in UpdateLatches).
		enum class LatchEvent : std::int64_t
		{
			kGrab = 1,
			kMaw = 2,
			kEscape = 3,
			kFed = 4,
			kRelease = 5,
		};

		void PublishLatch(std::uint32_t a_pred, std::uint32_t a_prey, LatchEvent a_kind)
		{
			SFCF::Bus::Event e;
			e.topic = "Creature.Xeno.Myconidra.Latch";
			e.form = a_pred;
			e.other = a_prey;
			e.value = static_cast<std::int64_t>(a_kind);
			(void)SFCF::Bus::Publish(std::move(e));
		}

		// --- Tendril targets planned on the event bus (SFCF::BusPlan) ----------
		// Before: every frame each Myconidra searched all hostiles in range to pick what
		// each tendril looks at. Now the main tick snapshots that every kTendrilPlan s,
		// the worker assigns a target per chain, and AimTendrils (still per frame: bone
		// animation) aims at the assigned actors, re-resolved by FormID.
		struct TendrilSnap
		{
			std::uint32_t              id;
			std::uint32_t              primary;  // latched prey, else combat target, else nearest hostile
			int                        chains;
			std::vector<std::uint32_t> hostiles;
		};

		struct TendrilBatch : SFCF::BusPlan::BatchBase
		{
			std::vector<TendrilSnap> in;
			std::vector<std::pair<std::uint32_t, std::vector<std::uint32_t>>> out;  // id -> [primary, chain targets...]
		};

		void TendrilWork(TendrilBatch& a_batch)
		{
			for (const auto& t : a_batch.in) {
				std::vector<std::uint32_t> targets;
				targets.reserve(static_cast<std::size_t>(t.chains) + 1);
				targets.push_back(t.primary);
				for (int i = 0; i < t.chains; ++i) {
					std::uint32_t pick = t.primary;
					if (!t.hostiles.empty()) {
						pick = t.hostiles[static_cast<std::size_t>(i) % t.hostiles.size()];
						if (t.primary && (i % 3) == 0) {
							pick = t.primary;
						}
					}
					targets.push_back(pick);
				}
				a_batch.out.emplace_back(t.id, std::move(targets));
			}
		}

		std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> g_tendrilPlan;  // tick thread

		void TendrilApply(TendrilBatch& a_batch)
		{
			g_tendrilPlan.clear();
			for (auto& [id, targets] : a_batch.out) {
				g_tendrilPlan[id] = std::move(targets);
			}
		}

		SFCF::BusPlan::Planner<TendrilBatch> g_tendrilPlanner{ "AI.Xeno.Myconidra.Tendril.Plan.Result", &TendrilWork, &TendrilApply };
		float                                g_tendrilPlanCool{ 0.0f };
		constexpr float                      kTendrilPlan{ 0.3f };

		[[nodiscard]] RE::Actor* LatchPreyOf(std::uint32_t a_pred)
		{
			for (const auto& latch : g_latches) {
				if (latch.predator == a_pred) {
					return RE::TESForm::LookupByID<RE::Actor>(latch.prey);
				}
			}
			return nullptr;
		}

		void AimTendrils(RE::Actor* a_actor, float a_seconds)
		{
			if (!g_tendrilAim || !a_actor) {
				return;
			}
			auto& cache = g_tendrilCache[static_cast<std::uint32_t>(a_actor->GetFormID())];
			if (!BindTendrils(a_actor, cache)) {
				if (!g_tendrilBoundLogged) {
					g_tendrilBoundLogged = true;
					REX::WARN("[Myconidra] tendril bones not on live 3D (aim idle).");
				}
				return;
			}
			if (!g_tendrilBoundLogged) {
				g_tendrilBoundLogged = true;
				REX::INFO("[Myconidra] tendril aim bound {} chains.", cache.count);
			}

			const auto predID = static_cast<std::uint32_t>(a_actor->GetFormID());
			auto alive = [](std::uint32_t a_id) -> RE::Actor* {
				auto* a = a_id ? RE::TESForm::LookupByID<RE::Actor>(a_id) : nullptr;
				return a && !a->IsDead() ? a : nullptr;
			};
			const auto planIt = g_tendrilPlan.find(predID);
			RE::Actor* primary = nullptr;
			if (planIt != g_tendrilPlan.end() && !planIt->second.empty()) {
				primary = alive(planIt->second[0]);
			}
			const float blend = 1.0f - std::exp(-g_tendrilRate * std::max(0.016f, a_seconds));

			for (int i = 0; i < cache.count; ++i) {
				RE::Actor* target = primary;
				if (planIt != g_tendrilPlan.end() && static_cast<std::size_t>(i) + 1 < planIt->second.size()) {
					target = alive(planIt->second[static_cast<std::size_t>(i) + 1]);
				}
				RE::NiPoint3 want = a_actor->GetPosition();
				want.z += 0.57f;  // m (was 40 legacy units, read as metres)
				if (target) {
					want = target->GetPosition();
					want.z += 0.69f;  // m (was 48 units)
				}
				const float sway = g_tendrilSway *
					std::sin(g_tendrilClock * (1.15f + 0.17f * static_cast<float>(i)) + static_cast<float>(i));
				auto& chain = cache.chains[static_cast<std::size_t>(i)];
				AimBone(chain.root, want, blend * 0.65f, sway * 0.35f);
				AimBone(chain.mid, want, blend * 0.85f, sway * 0.70f);
				AimBone(chain.tip, want, blend, sway);
			}

			if (primary) {
				auto want = primary->GetPosition();
				want.z += 0.51f;  // m (was 36 units)
				for (auto& bone : cache.tongue) {
					AimBone(bone, want, blend, 0.0f);
				}
			}
		}

		void BeginLatch(RE::Actor* a_predator, RE::Actor* a_prey)
		{
			if (!a_predator || !a_prey) {
				return;
			}
			if (a_prey->IsPlayerRef()) {
				if (CMT::IsMounted()) {
					if (CMT::CurrentMount() == a_predator) {
						return;
					}
					CMT::Dismount();
				}
			}
			const auto predID = static_cast<std::uint32_t>(a_predator->GetFormID());
			const auto preyID = static_cast<std::uint32_t>(a_prey->GetFormID());
			const auto pos = a_predator->GetPosition();

			for (auto& latch : g_latches) {
				if (latch.predator == predID) {
					if (latch.prey != preyID) {
						ResetLatchCombat(latch, preyID);
						Audio::Play("myconidra_latch", pos, false);
					}
					if (!latch.loopSound) {
						latch.loopSound = Audio::Play("myconidra_drain", pos, true);
					}
					return;
				}
			}

			Latch latch;
			latch.predator = predID;
			latch.prey = preyID;
			Audio::Play("myconidra_latch", pos, false);
			latch.loopSound = Audio::Play("myconidra_drain", pos, true);
			g_latches.push_back(latch);
			PublishLatch(predID, preyID, LatchEvent::kGrab);
			REX::INFO(
				"[Myconidra] latch begin pred={:#x} prey={:#x}",
				a_predator->GetFormID(),
				a_prey->GetFormID());
		}

		void SpawnEggNear(RE::Actor* a_predator)
		{
			if (!a_predator || !g_egg) {
				return;
			}
			if (VmBridge::PlaceForm(g_egg->GetFormID(), a_predator)) {
				Audio::Play("myconidra_egg", a_predator->GetPosition(), false);
				REX::INFO("[Myconidra] egg spawned near {:#x}", a_predator->GetFormID());
			} else {
				REX::WARN("[Myconidra] egg PlaceForm failed near {:#x}", a_predator->GetFormID());
			}
		}

		void CompleteFeed(RE::Actor* a_predator, RE::Actor* a_prey)
		{
			if (!a_predator) {
				return;
			}
			OnFeed(a_predator);
			const auto id = static_cast<std::uint32_t>(a_predator->GetFormID());
			auto it = g_actors.find(id);
			if (it != g_actors.end() && it->second.consec >= g_feedsToEgg) {
				SpawnEggNear(a_predator);
				it->second.consec = 0;
				SaveState();
				REX::INFO("[Myconidra] consec reset after egg on {:#x}", a_predator->GetFormID());
				if (auto* player = RE::PlayerCharacter::GetSingleton()) {
					if (!player->IsDead() &&
					    a_predator->GetPosition().GetDistance(player->GetPosition()) <= 420.0f) {
						Hud("Something wet drops into the mire.");
					}
				}
			}
			ReleaseSporeCloud(a_predator);
			if (a_prey && a_prey->IsPlayerRef()) {
				return;
			}
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				if (!player->IsDead() &&
				    a_predator->GetPosition().GetDistance(player->GetPosition()) <= 420.0f) {
					Hud("The Veilcrawler feeds. Cap-light burns amber.");
				}
			}
		}

		void UpdateLatches(float a_seconds)
		{
			if (g_latches.empty()) {
				return;
			}

			TickStruggleInput();

			auto* av = RE::ActorValue::GetSingleton();
			std::erase_if(g_latches, [&](Latch& latch) {
				auto* predator = RE::TESForm::LookupByID<RE::Actor>(latch.predator);
				auto* prey = RE::TESForm::LookupByID<RE::Actor>(latch.prey);
				auto drop = [&]() {
					Audio::Release(latch.loopSound);
					return true;
				};
				if (!predator || predator->IsDead() || !IsMyconidra(predator)) {
					return drop();
				}
				if (!prey) {
					return drop();
				}
				if (prey->IsPlayerRef() && CMT::IsMounted() && CMT::CurrentMount() == predator) {
					return drop();
				}
				if (latch.escaped) {
					PublishLatch(latch.predator, latch.prey, LatchEvent::kEscape);
					Hud("You tear free of the tongue.");
					(void)Motion::Shove(predator, prey, g_escapeShove);
					Audio::Play("myconidra_escape", prey->GetPosition(), false);
					REX::INFO(
						"[Myconidra] grab escape pred={:#x} prey={:#x}",
						predator->GetFormID(),
						prey->GetFormID());
					return drop();
				}
				if (prey->IsDead()) {
					if (!latch.fed) {
						CompleteFeed(predator, prey);
						latch.fed = true;
						PublishLatch(latch.predator, latch.prey, LatchEvent::kFed);
					}
					return drop();
				}

				Audio::Move(latch.loopSound, predator->GetPosition());

				latch.elapsed += a_seconds;
				latch.biteCool = std::max(0.0f, latch.biteCool - a_seconds);
				latch.yankCool = std::max(0.0f, latch.yankCool - a_seconds);
				latch.struggleCool = std::max(0.0f, latch.struggleCool - a_seconds);

				const float dist = predator->GetPosition().GetDistance(prey->GetPosition());
				const float drain = g_drainPerSec * a_seconds *
				                    (latch.stage == PredStage::Maw ? 1.75f : 1.0f);
				Kinetics::ApplyDamage(prey, drain);
				if (av && av->health && g_transferShare > 0.0f) {
					predator->RestoreActorValue(*av->health, drain * g_transferShare);
				}

				const bool playerPrey = prey->IsPlayerRef();
				if (latch.stage == PredStage::Drain) {
					if (playerPrey && g_grabStruggle && !latch.hudGrab) {
						Hud("Tongue-tendril. Attack it or sprint twice — now.");
						latch.hudGrab = true;
					}
					if (latch.yankCool <= 0.0f) {
						PullPrey(predator, prey, g_drainYankScale);
						latch.yankCool = g_grabYankInterval;
					}
					const float grabLimit = playerPrey && g_grabStruggle ? g_struggleWindow : g_latchSeconds;
					const bool timeUp = latch.elapsed >= grabLimit;
					// Close-range skip is NPC-only so the player always gets the grab window.
					const bool close = !playerPrey && dist <= (g_mawRange * 0.45f);
					if (timeUp || close) {
						latch.stage = PredStage::Maw;
						PublishLatch(latch.predator, latch.prey, LatchEvent::kMaw);
						ApplyMawSpells(predator, prey);
						Audio::Play("myconidra_maw", predator->GetPosition(), false);
						if (!playerPrey) {
							(void)Motion::Limp(prey);
						} else if (!latch.hudMaw) {
							Hud("Petals fold. The maw draws you in.");
							latch.hudMaw = true;
						}
						PullPrey(predator, prey, g_mawYankScale);
						latch.yankCool = g_mawYankInterval;
						latch.biteCool = g_mawBiteInterval;
						PlaceHaz(g_sporeBreathForm, predator);
						latch.breathCool = g_breathInterval;
						REX::INFO(
							"[Myconidra] maw stage pred={:#x} prey={:#x}",
							predator->GetFormID(),
							prey->GetFormID());
					}
				} else {
					if (latch.yankCool <= 0.0f && dist <= (g_mawRange * 1.35f)) {
						PullPrey(predator, prey, g_mawYankScale);
						latch.yankCool = g_mawYankInterval;
					}
					if (latch.biteCool <= 0.0f) {
						ApplyMawSpells(predator, prey);
						Audio::Play("myconidra_bite", predator->GetPosition(), false);
						latch.biteCool = g_mawBiteInterval;
					}
					latch.breathCool = std::max(0.0f, latch.breathCool - a_seconds);
					if (latch.breathCool <= 0.0f) {
						PlaceHaz(g_sporeBreathForm, predator);
						latch.breathCool = g_breathInterval;
					}
					if (latch.elapsed >= (g_latchSeconds + 12.0f)) {
						PublishLatch(latch.predator, latch.prey, LatchEvent::kRelease);
						return drop();
					}
				}
				return false;
			});
		}

		void TickHitCooldown(float a_seconds)
		{
			auto tick = [a_seconds](std::unordered_map<std::uint32_t, float>& cool) {
				for (auto it = cool.begin(); it != cool.end();) {
					it->second -= a_seconds;
					if (it->second <= 0.0f) {
						it = cool.erase(it);
					} else {
						++it;
					}
				}
			};
			tick(g_hitCool);
			tick(g_defensiveCool);
			g_hallucCool = std::max(0.0f, g_hallucCool - a_seconds);
		}

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESHitEvent& a_event,
				RE::BSTEventSource<RE::TESHitEvent>* /*a_source*/) override
			{
				if (!g_enabled || !g_predation) {
					return RE::BSEventNotifyControl::kContinue;
				}

				auto* cause = a_event.cause.get();
				auto* target = a_event.target.get();
				auto* attacker = cause ? cause->As<RE::Actor>() : nullptr;
				auto* victim = target ? target->As<RE::Actor>() : nullptr;
				if (!attacker || !victim || victim == attacker) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (IsMyconidra(victim) && !IsMyconidra(attacker)) {
					if (IsEnergyWeapon(a_event)) {
						DefensiveBurst(victim);
					}
					NoteStruggle(attacker);
				}
				if (victim->IsDead()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (!IsMyconidra(attacker)) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (!IsThornHit(a_event) && !IsMeleeHit(a_event)) {
					return RE::BSEventNotifyControl::kContinue;
				}

				const auto preyID = static_cast<std::uint32_t>(victim->GetFormID());
				if (g_hitCool.contains(preyID)) {
					// Still refresh an existing latch so kill attribution sticks.
					BeginLatch(attacker, victim);
					return RE::BSEventNotifyControl::kContinue;
				}

				ApplyThornSpells(attacker, victim);
				BeginLatch(attacker, victim);
				g_hitCool[preyID] = g_hitCooldown;
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		HitSink g_sink{};
	}

	void Load()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		if (ini.Exists()) {
			g_enabled = ini.GetBool("Myconidra", "bEnabled", g_enabled);
			g_predation = ini.GetBool("Myconidra", "bPredation", g_predation);
			g_hungryMinutes = ini.GetFloat("Myconidra", "fHungryMinutes", g_hungryMinutes);
			g_starvingMinutes = ini.GetFloat("Myconidra", "fStarvingMinutes", g_starvingMinutes);
			g_humidRegen = ini.GetFloat("Myconidra", "fHumidRegenPerSec", g_humidRegen);
			g_starvingSpeed = ini.GetFloat("Myconidra", "fStarvingSpeedMult", g_starvingSpeed);
			g_drainPerSec = ini.GetFloat("Myconidra", "fDrainPerSec", g_drainPerSec);
			g_transferShare = ini.GetFloat("Myconidra", "fTransferShare", g_transferShare);
			g_latchSeconds = ini.GetFloat("Myconidra", "fLatchSeconds", g_latchSeconds);
			g_mawRange = ini.GetFloat("Myconidra", "fMawRange", g_mawRange);
			g_yankForce = ini.GetFloat("Myconidra", "fYankForce", g_yankForce);
			g_hitCooldown = ini.GetFloat("Myconidra", "fHitCooldown", g_hitCooldown);
			g_mawBiteInterval = ini.GetFloat("Myconidra", "fMawBiteInterval", g_mawBiteInterval);
			g_grabStruggle = ini.GetBool("Myconidra", "bGrabStruggle", g_grabStruggle);
			g_struggleNeeded = static_cast<std::int32_t>(ini.GetInt("Myconidra", "iStruggleNeeded", g_struggleNeeded));
			g_struggleWindow = ini.GetFloat("Myconidra", "fStruggleWindow", g_struggleWindow);
			g_struggleDebounce = ini.GetFloat("Myconidra", "fStruggleDebounce", g_struggleDebounce);
			g_grabYankInterval = ini.GetFloat("Myconidra", "fGrabYankInterval", g_grabYankInterval);
			g_mawYankInterval = ini.GetFloat("Myconidra", "fMawYankInterval", g_mawYankInterval);
			g_drainYankScale = ini.GetFloat("Myconidra", "fDrainYankScale", g_drainYankScale);
			g_mawYankScale = ini.GetFloat("Myconidra", "fMawYankScale", g_mawYankScale);
			g_escapeShove = ini.GetFloat("Myconidra", "fEscapeShove", g_escapeShove);
			g_tendrilAim = ini.GetBool("Myconidra", "bTendrilAim", g_tendrilAim);
			g_tendrilRange = ini.GetFloat("Myconidra", "fTendrilAimRange", g_tendrilRange);
			g_tendrilRate = ini.GetFloat("Myconidra", "fTendrilAimRate", g_tendrilRate);
			g_tendrilSway = ini.GetFloat("Myconidra", "fTendrilIdleSway", g_tendrilSway);
			g_tendrilAxis = static_cast<std::int32_t>(ini.GetInt("Myconidra", "iTendrilAimAxis", g_tendrilAxis));
			g_tendrilCount = static_cast<std::int32_t>(ini.GetInt("Myconidra", "iTendrilCount", g_tendrilCount));
			g_feedsToEgg = static_cast<std::int32_t>(ini.GetInt("Myconidra", "iFeedsToEgg", g_feedsToEgg));
			g_speciesEditorID = ini.GetString("Myconidra", "sSpeciesKeyword", g_speciesEditorID);
			g_hungerAV = ini.GetString("Myconidra", "sHungerActorValue", g_hungerAV);
			g_mireCell = ini.GetString("Myconidra", "sMireCell", g_mireCell);
			g_mireMarker = ini.GetString("Myconidra", "sMireMarker", g_mireMarker);
			g_thornProj = ini.GetString("Myconidra", "sThornProjectile", g_thornProj);
			g_bleedSpell = ini.GetString("Myconidra", "sThornBleedSpell", g_bleedSpell);
			g_slowSpell = ini.GetString("Myconidra", "sThornSlowSpell", g_slowSpell);
			g_mawBiteSpell = ini.GetString("Myconidra", "sMawBiteSpell", g_mawBiteSpell);
			g_mawEnzymeSpell = ini.GetString("Myconidra", "sMawEnzymeSpell", g_mawEnzymeSpell);
			g_eggForm = ini.GetString("Myconidra", "sEggActivator", g_eggForm);
			g_thornImpact = ini.GetString("Myconidra", "sThornImpactExplosion", g_thornImpact);
			g_defensiveExpl = ini.GetString("Myconidra", "sSporeBurstDefensive", g_defensiveExpl);
			g_sporeBurstExpl = ini.GetString("Myconidra", "sSporeBurstExplosion", g_sporeBurstExpl);
			g_sporeBreath = ini.GetString("Myconidra", "sSporeBreathHazard", g_sporeBreath);
			g_sporeCloud = ini.GetString("Myconidra", "sSporeCloudHazard", g_sporeCloud);
			g_hallucShader = ini.GetString("Myconidra", "sHallucinationShader", g_hallucShader);
			g_hallucRange = ini.GetFloat("Myconidra", "fHallucinationRange", g_hallucRange);
			g_hallucSeconds = ini.GetFloat("Myconidra", "fHallucinationSeconds", g_hallucSeconds);
			g_defensiveCooldown = ini.GetFloat("Myconidra", "fDefensiveCooldown", g_defensiveCooldown);
			g_breathInterval = ini.GetFloat("Myconidra", "fSporeBreathInterval", g_breathInterval);
			g_ryujin = ini.GetBool("Myconidra", "bRyujinHook", g_ryujin);
			g_ryujinContract = ini.GetString("Myconidra", "sRyujinContract", g_ryujinContract);
		}
		g_hungryMinutes = std::max(10.0f, g_hungryMinutes);
		g_starvingMinutes = std::max(g_hungryMinutes + 10.0f, g_starvingMinutes);
		g_humidRegen = std::max(0.0f, g_humidRegen);
		g_starvingSpeed = std::clamp(g_starvingSpeed, 1.0f, 1.5f);
		g_drainPerSec = std::max(0.0f, g_drainPerSec);
		g_transferShare = std::clamp(g_transferShare, 0.0f, 1.0f);
		g_latchSeconds = std::max(0.5f, g_latchSeconds);
		g_mawRange = std::max(40.0f, g_mawRange);
		g_yankForce = std::max(0.0f, g_yankForce);
		g_hitCooldown = std::max(0.1f, g_hitCooldown);
		g_mawBiteInterval = std::max(0.25f, g_mawBiteInterval);
		g_struggleNeeded = std::max(1, g_struggleNeeded);
		g_struggleWindow = std::max(0.75f, g_struggleWindow);
		g_struggleDebounce = std::max(0.05f, g_struggleDebounce);
		g_grabYankInterval = std::max(0.12f, g_grabYankInterval);
		g_mawYankInterval = std::max(0.10f, g_mawYankInterval);
		g_drainYankScale = std::clamp(g_drainYankScale, 0.0f, 3.0f);
		g_mawYankScale = std::clamp(g_mawYankScale, 0.0f, 3.0f);
		g_escapeShove = std::max(0.0f, g_escapeShove);
		g_tendrilRange = FromLegacyUnits(std::max(120.0f, g_tendrilRange));  // m; authored in legacy units
		g_tendrilRate = std::clamp(g_tendrilRate, 0.5f, 20.0f);
		g_tendrilSway = std::clamp(g_tendrilSway, 0.0f, 0.8f);
		g_tendrilAxis = std::clamp(g_tendrilAxis, 0, 1);
		g_tendrilCount = std::clamp(g_tendrilCount, 1, 8);
		g_feedsToEgg = std::max(1, g_feedsToEgg);
		g_hallucRange = std::max(40.0f, g_hallucRange);
		g_hallucSeconds = std::max(1.0f, g_hallucSeconds);
		g_defensiveCooldown = std::max(0.5f, g_defensiveCooldown);
		g_breathInterval = std::max(0.5f, g_breathInterval);
		LoadState();
	}

	void Init()
	{
		g_marker.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(g_mireMarker));
		g_species = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_speciesEditorID);
		g_hungerInfo = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(g_hungerAV);
		g_thorn = SFCF::Forms::ByEditorID<RE::BGSProjectile>(g_thornProj);
		g_bleed = SFCF::Forms::ByEditorID<RE::SpellItem>(g_bleedSpell);
		g_slow = SFCF::Forms::ByEditorID<RE::SpellItem>(g_slowSpell);
		g_mawBite = SFCF::Forms::ByEditorID<RE::SpellItem>(g_mawBiteSpell);
		g_mawEnzyme = SFCF::Forms::ByEditorID<RE::SpellItem>(g_mawEnzymeSpell);
		g_egg = SFCF::Forms::ByEditorID(g_eggForm);
		g_thornImpactForm = SFCF::Forms::ByEditorID(g_thornImpact);
		g_defensiveForm = SFCF::Forms::ByEditorID(g_defensiveExpl);
		g_sporeBurstForm = SFCF::Forms::ByEditorID(g_sporeBurstExpl);
		g_sporeBreathForm = SFCF::Forms::ByEditorID(g_sporeBreath);
		g_sporeCloudForm = SFCF::Forms::ByEditorID(g_sporeCloud);
		g_hallucForm = SFCF::Forms::ByEditorID(g_hallucShader);
		g_live.clear();
		g_latches.clear();
		g_tendrilCache.clear();
		g_tendrilPlan.clear();
		g_tendrilPlanner.Reset();
		g_tendrilBoundLogged = false;
		g_tendrilClock = 0.0f;
		g_hitCool.clear();
		g_defensiveCool.clear();
		g_hallucCool = 0.0f;
		g_injected = false;

		static bool sidecarHooked{ false };
		if (!sidecarHooked) {
			sidecarHooked = true;
			SFCF::RefrSidecar::RegisterInvalidate([]() {
				g_live.clear();
				g_latches.clear();
				g_tendrilCache.clear();
				g_tendrilPlan.clear();
				g_tendrilPlanner.Reset();
			});
		}

		if (!g_enabled) {
			REX::INFO("[Myconidra] disabled.");
			return;
		}
		if (!g_marker) {
			REX::WARN("[Myconidra] mire marker '{}' missing.", g_mireMarker);
		}
		if (!g_species) {
			REX::WARN("[Myconidra] species keyword '{}' missing.", g_speciesEditorID);
		}
		if (g_predation) {
			if (!g_thorn) {
				REX::WARN("[Myconidra] thorn projectile '{}' missing.", g_thornProj);
			}
			if (!g_bleed || !g_slow) {
				REX::WARN("[Myconidra] thorn bleed/slow spells missing.");
			}
			if (!g_mawBite) {
				REX::WARN("[Myconidra] maw bite spell '{}' missing.", g_mawBiteSpell);
			}
			if (!g_egg) {
				REX::WARN("[Myconidra] egg activator '{}' missing.", g_eggForm);
			}
			if (!g_thornImpactForm) {
				REX::WARN("[Myconidra] thorn impact explosion '{}' missing.", g_thornImpact);
			}
			if (!g_defensiveForm || !g_sporeBurstForm) {
				REX::WARN("[Myconidra] spore burst explosions missing.");
			}
			if (!g_sporeBreathForm || !g_sporeCloudForm) {
				REX::WARN("[Myconidra] spore breath/cloud hazards missing.");
			}
			if (!g_hallucForm) {
				REX::WARN("[Myconidra] hallucination shader '{}' missing.", g_hallucShader);
			}
		}
		InjectXenoMaster();
		REX::INFO(
			"[Myconidra] enabled={} predation={} hungry={:.0f}m starving={:.0f}m "
			"drain={:.1f}/s latch={:.1f}s grab={}x{:.1f}s yank={:.0f} maw={:.0f} "
			"feedsToEgg={} vfx thorn={} defensive={} burst={} breath={} cloud={} halluc={}",
			g_enabled,
			g_predation,
			g_hungryMinutes,
			g_starvingMinutes,
			g_drainPerSec,
			g_latchSeconds,
			g_grabStruggle,
			g_struggleWindow,
			g_yankForce,
			g_mawRange,
			g_feedsToEgg,
			g_thornImpactForm != nullptr,
			g_defensiveForm != nullptr,
			g_sporeBurstForm != nullptr,
			g_sporeBreathForm != nullptr,
			g_sporeCloudForm != nullptr,
			g_hallucForm != nullptr);
	}

	void Install()
	{
		if (g_installed) {
			return;
		}
		auto* source = RE::TESHitEvent::GetEventSource();
		if (!source) {
			REX::WARN("[Myconidra] TESHitEvent source missing.");
			return;
		}
		source->RegisterSink(&g_sink);
		WatchStruggleKeys();
		g_installed = true;
		REX::INFO("[Myconidra] TESHitEvent sink registered.");
	}

	void RegisterActor(RE::Actor* a_actor)
	{
		if (!g_enabled || !a_actor) {
			return;
		}
		const auto id = static_cast<std::uint32_t>(a_actor->GetFormID());
		if (!g_actors.contains(id)) {
			ActorState st;
			st.lastFeedDays = DaysNow() - (g_hungryMinutes / 1440.0f);
			st.hunger = 1;
			g_actors[id] = st;
			SaveState();
		}
		if (std::find(g_live.begin(), g_live.end(), a_actor) == g_live.end()) {
			g_live.push_back(a_actor);
		}
		ApplyHunger(a_actor, g_actors[id]);
	}

	void OnDeath(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return;
		}
		BodyMaterial::OnDeath(a_actor);
		ReleaseSporeCloud(a_actor);
		std::erase(g_live, a_actor);
		const auto id = static_cast<std::uint32_t>(a_actor->GetFormID());
		g_tendrilCache.erase(id);
		std::erase_if(g_latches, [id](Latch& latch) {
			if (latch.predator != id) {
				return false;
			}
			Audio::Release(latch.loopSound);
			return true;
		});
	}

	void OnFeed(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return;
		}
		const auto id = static_cast<std::uint32_t>(a_actor->GetFormID());
		auto&      st = g_actors[id];
		st.lastFeedDays = DaysNow();
		st.hunger = 0;
		st.consec += 1;
		ApplyHunger(a_actor, st);
		SaveState();
		Audio::Play("myconidra_feed", a_actor->GetPosition(), false);
		REX::INFO("[Myconidra] feed on {:#x} consec={}", a_actor->GetFormID(), st.consec);
	}

	std::int32_t HungerState(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return 1;
		}
		const auto it = g_actors.find(static_cast<std::uint32_t>(a_actor->GetFormID()));
		return it == g_actors.end() ? 1 : it->second.hunger;
	}

	bool PlayerIsLatched()
	{
		for (const auto& latch : g_latches) {
			if (IsPlayerPrey(latch) && !latch.escaped) {
				return true;
			}
		}
		return false;
	}

	RE::TESObjectREFR* MireMarker()
	{
		// ArcaneConduit.esm's ArcCELLVeilMire has no geometry; with the Rift
		// companion installed the descent lands in its cave instead.
		if (auto* cave = RiftDungeon::CaveArriveMarker()) {
			return cave;
		}
		if (auto* marker = g_marker.Get()) {
			return marker;
		}
		g_marker.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(g_mireMarker));
		return g_marker.Get();
	}

	bool EggReady(RE::TESObjectREFR* a_egg)
	{
		if (!a_egg) {
			return false;
		}
		const auto id = static_cast<std::uint32_t>(a_egg->GetFormID());
		const auto it = g_eggs.find(id);
		if (it == g_eggs.end()) {
			g_eggs[id] = DaysNow();
			SaveState();
			return false;
		}
		return (DaysNow() - it->second) * 1440.0f >= 720.0f;
	}

	void OnEggHatch(RE::TESObjectREFR* a_egg)
	{
		if (!a_egg) {
			return;
		}
		g_eggs.erase(static_cast<std::uint32_t>(a_egg->GetFormID()));
		SaveState();
		Audio::Play("myconidra_hatch", a_egg->GetPosition(), false);
	}

	void OnEggDestroyed(RE::TESObjectREFR* a_egg)
	{
		if (!a_egg) {
			return;
		}
		g_eggs.erase(static_cast<std::uint32_t>(a_egg->GetFormID()));
		SaveState();
		Audio::Play("myconidra_spore", a_egg->GetPosition(), false);
	}

	std::int32_t RyujinStage()
	{
		return g_ryujinStage;
	}

	void SetRyujinStage(std::int32_t a_stage)
	{
		g_ryujinStage = std::clamp(a_stage, 0, 3);
		SaveState();
		REX::INFO("[Myconidra] Ryujin stage -> {}", g_ryujinStage);
	}

	bool OfferRyujinContract()
	{
		if (!g_enabled || !g_ryujin || g_ryujinStage != 0) {
			return false;
		}
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* book = SFCF::Forms::ByEditorID<RE::TESBoundObject>(g_ryujinContract);
		if (!player || !book) {
			REX::WARN("[Myconidra] Ryujin offer failed (player/book).");
			return false;
		}
		player->AddObjectToContainer(
			book,
			RE::BSTSmartPointer<RE::ExtraDataList>{},
			1,
			nullptr,
			RE::ITEM_TRANSFER_REASON::kNone);
		g_ryujinStage = 1;
		SaveState();
		REX::INFO("[Myconidra] Ryujin Thorn Patent offered.");
		return true;
	}

	void Update(float a_seconds)
	{
		if (!g_enabled || a_seconds <= 0.0f) {
			return;
		}

		TickHitCooldown(a_seconds);
		if (g_predation) {
			UpdateLatches(a_seconds);
		}

		g_tendrilClock += a_seconds;

		static std::uint64_t planEra = 0;
		if (const auto era = SFCF::Bus::Era(); planEra != era) {
			planEra = era;
			g_tendrilPlan.clear();
			g_tendrilCache.clear();
		}
		// Tendril targets: snapshot for the bus planner a few times a second.
		g_tendrilPlanCool -= a_seconds;
		if (g_tendrilAim && g_tendrilPlanCool <= 0.0f) {
			g_tendrilPlanCool = kTendrilPlan;
			auto snap = std::make_shared<TendrilBatch>();
			for (auto* actor : g_live) {
				if (!actor || actor->IsDead()) {
					continue;
				}
				const auto id = static_cast<std::uint32_t>(actor->GetFormID());
				const auto cacheIt = g_tendrilCache.find(id);
				TendrilSnap t{ id, 0, cacheIt != g_tendrilCache.end() ? cacheIt->second.count : g_tendrilCount, {} };
				RE::Actor* primary = LatchPreyOf(id);
				if (primary && primary->IsDead()) {
					primary = nullptr;
				}
				if (!primary) {
					primary = Targeting::CombatTarget(actor);
				}
				if (!primary) {
					primary = Targeting::NearestHostile(actor, g_tendrilRange);
				}
				t.primary = primary ? static_cast<std::uint32_t>(primary->GetFormID()) : 0;
				for (auto* h : Targeting::HostilesInRange(actor, g_tendrilRange)) {
					if (h && !h->IsDead()) {
						t.hostiles.push_back(static_cast<std::uint32_t>(h->GetFormID()));
					}
				}
				snap->in.push_back(std::move(t));
			}
			if (!snap->in.empty()) {
				g_tendrilPlanner.Run(std::move(snap));
			}
		}
		auto* av = RE::ActorValue::GetSingleton();
		std::erase_if(g_live, [](RE::Actor* actor) {
			return !actor || actor->IsDead();
		});

		for (auto* actor : g_live) {
			const auto id = static_cast<std::uint32_t>(actor->GetFormID());
			auto&      st = g_actors[id];
			ApplyHunger(actor, st);
			AimTendrils(actor, a_seconds);
			if (InMire(actor) && av && av->health && g_humidRegen > 0.0f) {
				actor->RestoreActorValue(*av->health, g_humidRegen * a_seconds);
			}
		}
	}
}
