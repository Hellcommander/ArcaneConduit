#include "MagiTechMech.h"

#include "Boost.h"
#include "Cloak.h"
#include "Config.h"
#include "Device.h"
#include "DragonBreath.h"
#include "Essence.h"
#include "FlameLance.h"
#include "HostOfChains.h"
#include "Input.h"
#include "Repair.h"
#include "Saw.h"
#include "Shrinkwarp.h"
#include "Telekinesis.h"
#include "VineOrb.h"
#include "VmBridge.h"
#include "Vortex.h"
#include "Ward.h"
#include "Wave.h"

#include "Magitech/Masters.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/ProcessActors.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BSContainer.h"
#include "RE/N/NiPoint.h"
#include "RE/P/ProcessLists.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include "Mount.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::MagiTechMech
{
	namespace
	{
		namespace fs = std::filesystem;
		using json = nlohmann::json;

		struct Ability
		{
			std::string id;
			std::string module;
			std::string spell;
			float       mana{ 10.0f };
			float       cooldown{ 1.0f };
			bool        hold{ false };
			float       instability{ 0.0f };  // added to the frame per use
			float       duration{ 0.0f };     // "overload" only
			float       coolLeft{ 0.0f };
		};

		struct FormDef
		{
			std::string          id;
			std::int32_t         slot{ 0 };
			std::string          npc;
			std::string          core;
			std::string          displayName;
			bool                 segmented{ false };
			float                speed{ 200.0f };
			float                armorMult{ 1.0f };
			float                passiveDrain{ 0.0f };
			float                instabilityOnShift{ 0.0f };   // paid when shifting INTO this form
			float                instabilityPerSecond{ 0.0f }; // builds while this form is held
			float                essenceShield{ 0.0f };        // 0..1 of hull damage paid in Essence instead
			float                shieldCost{ 0.25f };          // Essence per hull HP absorbed
			std::vector<Ability> abilities;
		};

		struct SetDef
		{
			std::string                id;
			std::string                displayName;
			std::string                keyword{ "KW_MagitechMech" };
			float                      manaCost{ 22.0f };
			float                      cooldown{ 2.0f };
			float                      instabilityMax{ 0.0f };   // 0 = no instability on this set
			float                      instabilityDecay{ 5.0f }; // per second in a stable form
			float                      backlashHull{ 0.15f };    // fraction of current hull HP lost
			float                      backlashLock{ 4.0f };     // seconds no shifting after backlash
			std::vector<std::string>   startingForms;
			std::vector<FormDef>       forms;
		};

		struct PendingSwap
		{
			std::string  npc;
			std::string  name;
			RE::NiPoint3 pos{};
			float        timeout{ 0.0f };
		};

		std::vector<SetDef> g_sets;
		std::int32_t        g_set{ -1 };
		std::int32_t        g_slot{ -1 };
		float               g_xformCool{ 0.0f };
		PendingSwap         g_pending{};
		RE::TESFormID       g_hullID{ 0 };
		float               g_hullHealth{ -1.0f };
		bool                g_sealed{ false };
		bool                g_ownedDeploy{ false };
		bool                g_wasRiding{ false };
		RE::TESFormID       g_ownedHull{ 0 };
		std::string         g_ownedCore;
		float               g_instability{ 0.0f };
		bool                g_instabilityWarned{ false };
		float               g_overload{ 0.0f };

		[[nodiscard]] fs::path MechsPath()
		{
			const auto& cfg = Config::Get();
			const auto  ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
			return fs::path(ini.Path()).parent_path() / "MadScience" / cfg.MagitechMechFile();
		}

		[[nodiscard]] std::string Fold(std::string_view a_value)
		{
			std::string out;
			out.reserve(a_value.size());
			for (unsigned char c : a_value) {
				out.push_back(static_cast<char>(std::tolower(c)));
			}
			return out;
		}

		[[nodiscard]] std::string PascalId(std::string_view a_id)
		{
			std::string out;
			bool        up = true;
			for (unsigned char c : a_id) {
				if (c == '_' || c == '-') {
					up = true;
					continue;
				}
				if (up) {
					out.push_back(static_cast<char>(std::toupper(c)));
					up = false;
				} else {
					out.push_back(static_cast<char>(c));
				}
			}
			return out;
		}

		[[nodiscard]] std::string DefaultCore(std::string_view a_id)
		{
			if (a_id.empty()) {
				return {};
			}
			return std::string{ "Arc_Misc_MagitechMechCore" } + PascalId(a_id);
		}

		[[nodiscard]] const char* EditorID(const RE::TESForm* a_form)
		{
			if (!a_form) {
				return nullptr;
			}
			const char* id = a_form->GetFormEditorID();
			return (id && id[0]) ? id : nullptr;
		}

		[[nodiscard]] bool HasKeyword(RE::Actor* a_actor, std::string_view a_edid)
		{
			if (!a_actor || a_edid.empty()) {
				return false;
			}
			if (auto* kw = SFCF::Forms::ByEditorID<RE::BGSKeyword>(a_edid); kw && a_actor->HasKeyword(kw)) {
				return true;
			}
			if (auto* npc = a_actor->GetNPC(); npc && npc->HasKeyword(a_edid)) {
				return true;
			}
			if (a_actor->race && a_actor->race->HasKeywordString(a_edid)) {
				return true;
			}
			return false;
		}

		[[nodiscard]] std::string NpcEditorID(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return {};
			}
			if (const char* id = EditorID(a_actor->GetNPC())) {
				return id;
			}
			if (const char* id = EditorID(a_actor->GetBaseObject().get())) {
				return id;
			}
			return {};
		}

		[[nodiscard]] FormDef* FindForm(SetDef& a_set, std::string_view a_npc)
		{
			const auto key = Fold(a_npc);
			for (auto& form : a_set.forms) {
				if (Fold(form.npc) == key) {
					return &form;
				}
			}
			return nullptr;
		}

		[[nodiscard]] float HealthOf(RE::Actor* a_actor)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->health) {
				return 0.0f;
			}
			return a_actor->GetActorValue(*av->health);
		}

		void WoundHealth(RE::Actor* a_actor, float a_amount)
		{
			if (!a_actor || a_amount <= 0.0f) {
				return;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, -a_amount);
		}

		void WoundPilot(RE::Actor* a_player, float a_amount)
		{
			WoundHealth(a_player, a_amount);
		}

		void MendHealth(RE::Actor* a_actor, float a_amount)
		{
			if (!a_actor || a_amount <= 0.0f) {
				return;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, a_amount);
		}

		[[nodiscard]] float AvNow(RE::Actor* a_actor, RE::ActorValueInfo* a_info)
		{
			if (!a_actor || !a_info) {
				return 0.0f;
			}
			return a_actor->GetActorValue(*a_info);
		}

		[[nodiscard]] float AvCeiling(RE::Actor* a_actor, RE::ActorValueInfo* a_info)
		{
			if (!a_actor || !a_info) {
				return 0.0f;
			}
			float ceiling = a_actor->GetBaseActorValue(*a_info);
			if (ceiling <= 0.0f) {
				ceiling = a_actor->GetPermanentActorValue(*a_info);
			}
			return std::max(0.0f, ceiling);
		}

		void AdjustAv(RE::Actor* a_actor, RE::ActorValueInfo* a_info, float a_delta)
		{
			if (!a_actor || !a_info || std::abs(a_delta) < 0.01f) {
				return;
			}
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *a_info, a_delta);
		}

		float RestoreLoss(RE::Actor* a_actor, RE::ActorValueInfo* a_info, RE::ActorValueInfo* a_maxInfo)
		{
			if (!a_actor || !a_info) {
				return 0.0f;
			}
			float ceiling = AvCeiling(a_actor, a_maxInfo ? a_maxInfo : a_info);
			if (ceiling <= 0.0f) {
				ceiling = AvCeiling(a_actor, a_info);
			}
			const float now = AvNow(a_actor, a_info);
			const float lost = std::max(0.0f, ceiling - now);
			AdjustAv(a_actor, a_info, lost);
			return lost;
		}

		float RestoreFill(RE::Actor* a_actor, RE::ActorValueInfo* a_info)
		{
			if (!a_actor || !a_info) {
				return 0.0f;
			}
			const float now = std::max(0.0f, AvNow(a_actor, a_info));
			AdjustAv(a_actor, a_info, -now);
			return now;
		}

		[[nodiscard]] SetDef* ActiveSet()
		{
			if (g_set < 0 || g_set >= static_cast<std::int32_t>(g_sets.size())) {
				return nullptr;
			}
			return &g_sets[static_cast<std::size_t>(g_set)];
		}

		[[nodiscard]] FormDef* ActiveForm()
		{
			auto* set = ActiveSet();
			if (!set || g_slot < 0) {
				return nullptr;
			}
			for (auto& form : set->forms) {
				if (form.slot == g_slot) {
					return &form;
				}
			}
			return nullptr;
		}

		// Form defence profile, applied to hull damage after the fact (the
		// hull is a plain NPC; there is no per-form armor record). Returns
		// the damage the hull really keeps.
		//   essenceShield: that share is paid from the pilot's Essence and
		//                  healed back (arcane shield instead of plating).
		//   armorMult:     >1 heals back the plated share, <1 wounds extra.
		[[nodiscard]] float ApplyFormDefence(RE::Actor* a_player, RE::Actor* a_hull, float a_taken)
		{
			const auto* form = ActiveForm();
			if (!form || !a_hull || a_taken <= 0.0f || a_hull->IsDead()) {
				return a_taken;
			}
			float kept = a_taken;
			if (form->essenceShield > 0.0f && form->shieldCost > 0.0f) {
				const float want = kept * std::min(1.0f, form->essenceShield);
				if (want > 0.01f && Essence::Spend(a_player, want * form->shieldCost)) {
					MendHealth(a_hull, want);
					kept -= want;
				}
			}
			if (form->armorMult > 0.0f && std::abs(form->armorMult - 1.0f) > 0.001f) {
				const float scaled = kept / form->armorMult;
				if (scaled < kept) {
					MendHealth(a_hull, kept - scaled);
				} else {
					WoundHealth(a_hull, scaled - kept);
				}
				kept = scaled;
			}
			return kept;
		}

		void SealCockpit(bool a_riding)
		{
			const auto& cfg = Config::Get();
			if (!cfg.MagitechMechCockpitSeal() || !a_riding || g_pending.timeout > 0.0f) {
				g_sealed = false;
				return;
			}
			auto* player = Essence::PlayerActor();
			auto* av = RE::ActorValue::GetSingleton();
			if (!player || !av) {
				g_sealed = false;
				return;
			}

			const float o2Lost = RestoreLoss(player, av->oxygen, nullptr);
			const float envLost = RestoreLoss(player, av->envDamage, av->envDamageHealthMax);
			const float soakLost = RestoreLoss(player, av->envDamageSoak, nullptr);
			const float co2Gain = RestoreFill(player, av->carbonDioxide);

			if (!g_sealed) {
				g_sealed = true;
				return;
			}

			auto* mount = CMT::CurrentMount();
			if (!mount) {
				return;
			}
			const float hull =
				o2Lost * cfg.MagitechMechO2ToHull() +
				(envLost + soakLost) * cfg.MagitechMechEnvToHull() +
				co2Gain * cfg.MagitechMechCo2ToHull();
			WoundHealth(mount, hull);
		}

		void ResetHull()
		{
			g_hullID = 0;
			g_hullHealth = -1.0f;
		}

		void BleedHull(bool a_riding, float a_frac)
		{
			if (g_pending.timeout > 0.0f) {
				ResetHull();
				return;
			}
			auto* player = Essence::PlayerActor();
			if (!player) {
				return;
			}
			if (a_riding) {
				auto* mount = CMT::CurrentMount();
				if (!mount) {
					return;
				}
				const auto  id = mount->GetFormID();
				const float hp = std::max(0.0f, HealthOf(mount));
				if (id != g_hullID || g_hullHealth < 0.0f) {
					g_hullID = id;
					g_hullHealth = hp;
					return;
				}
				if (hp < g_hullHealth) {
					const float kept = ApplyFormDefence(player, mount, g_hullHealth - hp);
					if (a_frac > 0.0f) {
						WoundPilot(player, kept * a_frac);
					}
					g_hullHealth = std::max(0.0f, HealthOf(mount));
					return;
				}
				g_hullHealth = hp;
				return;
			}
			if (a_frac > 0.0f && g_hullID) {
				auto* was = RE::TESForm::LookupByID<RE::Actor>(g_hullID);
				if (!was || was->IsDead()) {
					if (g_hullHealth > 0.5f) {
						WoundPilot(player, g_hullHealth * a_frac);
					}
				}
			}
			ResetHull();
		}

		bool BindMounted()
		{
			if (!CMT::IsMounted()) {
				g_set = -1;
				g_slot = -1;
				return false;
			}
			auto* mount = CMT::CurrentMount();
			if (!mount) {
				return false;
			}
			const auto npc = NpcEditorID(mount);
			for (std::int32_t i = 0; i < static_cast<std::int32_t>(g_sets.size()); ++i) {
				if (!HasKeyword(mount, g_sets[static_cast<std::size_t>(i)].keyword)) {
					continue;
				}
				if (auto* form = FindForm(g_sets[static_cast<std::size_t>(i)], npc)) {
					g_set = i;
					g_slot = form->slot;
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] RE::Actor* FindPlaced(std::string_view a_npc, const RE::NiPoint3& a_pos, float a_range)
		{
			const auto want = Fold(a_npc);
			const float range2 = a_range * a_range;
			RE::Actor* best = nullptr;
			float bestD2 = range2;
			SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kHighAndMiddleHigh, [&](RE::Actor* a_actor) {
				if (a_actor->IsDead()) {
					return;
				}
				if (Fold(NpcEditorID(a_actor)) != want) {
					return;
				}
				const auto delta = a_actor->GetPosition() - a_pos;
				const float d2 = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
				if (d2 < bestD2) {
					bestD2 = d2;
					best = a_actor;
				}
			});
			return best;
		}

		void HideOld(RE::Actor* a_old)
		{
			if (!a_old) {
				return;
			}
			auto pos = a_old->GetPosition();
			pos.z -= 8000.0f;
			a_old->SetPosition(pos, true);
		}

		[[nodiscard]] std::int32_t CountCore(RE::Actor* a_actor, std::string_view a_edid)
		{
			if (!a_actor || a_edid.empty()) {
				return 0;
			}
			auto* obj = SFCF::Forms::ByEditorID<RE::TESBoundObject>(a_edid);
			if (!obj) {
				return 0;
			}
			const auto     id = obj->GetFormID();
			std::int32_t   count = 0;
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object || a_item.object->GetFormID() != id) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				if (a_item.stacks.empty()) {
					count += 1;
					return RE::BSContainer::ForEachResult::kContinue;
				}
				for (const auto& stack : a_item.stacks) {
					count += static_cast<std::int32_t>(stack.count);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return count;
		}

		bool TakeCore(RE::Actor* a_actor, std::string_view a_edid)
		{
			if (!a_actor || CountCore(a_actor, a_edid) < 1) {
				return false;
			}
			auto* obj = SFCF::Forms::ByEditorID<RE::TESBoundObject>(a_edid);
			if (!obj) {
				return false;
			}
			std::uint32_t         handle = 0;
			RE::RemoveItemRequest req;
			req.object = obj;
			req.count = 1;
			req.reason = RE::ITEM_TRANSFER_REASON::kScriptRemoveItem;
			a_actor->RemoveItem(handle, req);
			return true;
		}

		void GiveCore(RE::Actor* a_actor, std::string_view a_edid)
		{
			if (!a_actor || a_edid.empty()) {
				return;
			}
			auto* obj = SFCF::Forms::ByEditorID<RE::TESBoundObject>(a_edid);
			if (!obj) {
				REX::WARN("[MagiTechMech] missing core '{}'", a_edid);
				return;
			}
			a_actor->AddObjectToContainer(
				obj,
				RE::BSTSmartPointer<RE::ExtraDataList>{},
				1,
				nullptr,
				RE::ITEM_TRANSFER_REASON::kNone);
		}

		[[nodiscard]] FormDef* FindCoreForm(SetDef& a_set, RE::Actor* a_player)
		{
			std::vector<FormDef*> order;
			std::vector<char>     used(a_set.forms.size(), 0);
			for (const auto& id : a_set.startingForms) {
				const auto key = Fold(id);
				for (std::size_t i = 0; i < a_set.forms.size(); ++i) {
					if (!used[i] && Fold(a_set.forms[i].id) == key) {
						order.push_back(&a_set.forms[i]);
						used[i] = 1;
						break;
					}
				}
			}
			for (std::size_t i = 0; i < a_set.forms.size(); ++i) {
				if (!used[i]) {
					order.push_back(&a_set.forms[i]);
				}
			}
			for (auto* form : order) {
				if (form && CountCore(a_player, form->core) > 0) {
					return form;
				}
			}
			return nullptr;
		}

		void NoteOwnedHull(RE::Actor* a_hull)
		{
			if (!g_ownedDeploy || !a_hull) {
				return;
			}
			g_ownedHull = a_hull->GetFormID();
		}

		void ClearOwned()
		{
			g_ownedDeploy = false;
			g_ownedHull = 0;
			g_ownedCore.clear();
			g_wasRiding = false;
		}

		void Recall()
		{
			auto* player = Essence::PlayerActor();
			auto* hull = g_ownedHull ? RE::TESForm::LookupByID<RE::Actor>(g_ownedHull) : nullptr;
			if (hull && CMT::IsMounted() && CMT::CurrentMount() == hull) {
				CMT::Dismount();
			}
			HideOld(hull);
			GiveCore(player, g_ownedCore);
			(void)VmBridge::NotifyHud("Mech recalled");
			REX::INFO("[MagiTechMech] recalled core '{}'", g_ownedCore);
			ClearOwned();
			g_instability = 0.0f;
			g_instabilityWarned = false;
			g_overload = 0.0f;
		}

		bool BeginPlace(RE::Actor* a_player, const FormDef& a_form, const RE::NiPoint3& a_pos, float a_cooldown)
		{
			auto* npc = SFCF::Forms::ByEditorID<RE::TESNPC>(a_form.npc);
			if (!npc) {
				REX::WARN("[MagiTechMech] missing NPC '{}'", a_form.npc);
				return false;
			}
			if (!VmBridge::PlaceForm(npc->GetFormID(), a_player)) {
				(void)VmBridge::NotifyHud("Mech deploy failed");
				return false;
			}
			g_pending.npc = a_form.npc;
			g_pending.name = a_form.displayName;
			g_pending.pos = a_pos;
			g_pending.timeout = 2.5f;
			g_xformCool = a_cooldown;
			(void)VmBridge::NotifyHud(a_form.displayName.c_str());
			return true;
		}

		void Deploy()
		{
			if (g_xformCool > 0.0f || g_pending.timeout > 0.0f) {
				return;
			}
			auto* player = Essence::PlayerActor();
			if (!player || g_sets.empty()) {
				return;
			}

			if (g_ownedDeploy) {
				auto* hull = g_ownedHull ? RE::TESForm::LookupByID<RE::Actor>(g_ownedHull) : nullptr;
				if (hull && !hull->IsDead()) {
					const auto pos = player->GetPosition();
					hull->SetPosition(pos, true);
					if (CMT::MountActor(hull)) {
						NoteOwnedHull(hull);
						(void)VmBridge::NotifyHud("Mech recalled to you");
						REX::INFO("[MagiTechMech] remounted owned hull {:08X}", g_ownedHull);
					}
					return;
				}
				REX::WARN("[MagiTechMech] owned hull lost; allowing a new core deploy");
				ClearOwned();
			}

			FormDef* form = nullptr;
			std::int32_t setIndex = -1;
			float cooldown = 2.0f;
			for (std::int32_t i = 0; i < static_cast<std::int32_t>(g_sets.size()); ++i) {
				if (auto* found = FindCoreForm(g_sets[static_cast<std::size_t>(i)], player)) {
					form = found;
					setIndex = i;
					cooldown = g_sets[static_cast<std::size_t>(i)].cooldown;
					break;
				}
			}
			if (!form) {
				(void)VmBridge::NotifyHud("Need a Magi-Tech mech core");
				return;
			}
			if (!TakeCore(player, form->core)) {
				(void)VmBridge::NotifyHud("Need a Magi-Tech mech core");
				return;
			}
			if (!BeginPlace(player, *form, player->GetPosition(), cooldown)) {
				GiveCore(player, form->core);
				return;
			}
			g_ownedDeploy = true;
			g_ownedCore = form->core;
			g_ownedHull = 0;
			g_set = setIndex;
			g_slot = form->slot;
			REX::INFO("[MagiTechMech] deploy {} from '{}'", form->displayName, form->core);
		}

		bool FireModule(std::string_view a_module, RE::Actor* a_caster, RE::SpellItem* a_spell)
		{
			const auto key = Fold(a_module);
			if (key == "dragonbreath") {
				return DragonBreath::Fire(a_caster, a_spell);
			}
			if (key == "shrinkwarp") {
				return Shrinkwarp::Fire(a_caster, a_spell);
			}
			if (key == "boost") {
				return Boost::Fire(a_caster, a_spell);
			}
			if (key == "repair") {
				return Repair::Fire(a_caster, a_spell);
			}
			if (key == "device") {
				return Device::Fire(a_caster, a_spell);
			}
			if (key == "hostofchains") {
				return HostOfChains::Fire(a_caster, a_spell);
			}
			if (key == "saw") {
				return Saw::Fire(a_caster, a_spell);
			}
			if (key == "vineorb") {
				return VineOrb::Fire(a_caster, a_spell);
			}
			if (key == "vortex") {
				return Vortex::Fire(a_caster, a_spell);
			}
			if (key == "flamelance") {
				return FlameLance::Fire(a_caster, a_spell);
			}
			if (key == "cloak") {
				return Cloak::Fire(a_caster, a_spell);
			}
			if (key == "ward") {
				return Ward::Fire(a_caster, a_spell);
			}
			if (key == "wave") {
				return Wave::Fire(a_caster, a_spell);
			}
			if (key == "telekinesis") {
				return Telekinesis::Fire(a_caster, a_spell);
			}
			REX::WARN("[MagiTechMech] unknown ability module '{}'", a_module);
			return false;
		}

		void AddInstability(const SetDef& a_set, float a_amount)
		{
			if (a_set.instabilityMax <= 0.0f || a_amount <= 0.0f) {
				return;
			}
			g_instability = std::min(a_set.instabilityMax, g_instability + a_amount);
		}

		// Frame instability: shifting, arcane forms and overload build it;
		// stable forms bleed it off. At the cap the frame backlashes: hull
		// HP is torn off, overload ends and shifting locks for a moment.
		void TickInstability(bool a_riding, float a_seconds)
		{
			auto* set = ActiveSet();
			if (!set || set->instabilityMax <= 0.0f) {
				g_instability = 0.0f;
				return;
			}
			const auto* form = a_riding ? ActiveForm() : nullptr;
			const float gain = form ? form->instabilityPerSecond : 0.0f;
			if (gain > 0.0f) {
				AddInstability(*set, gain * a_seconds);
			} else {
				g_instability = std::max(0.0f, g_instability - set->instabilityDecay * a_seconds);
			}
			if (g_instability < set->instabilityMax * 0.5f) {
				g_instabilityWarned = false;
			} else if (!g_instabilityWarned && g_instability >= set->instabilityMax * 0.75f) {
				g_instabilityWarned = true;
				(void)VmBridge::NotifyHud("Frame instability rising");
			}
			if (!a_riding || g_pending.timeout > 0.0f || g_instability < set->instabilityMax) {
				return;
			}
			auto* hull = CMT::CurrentMount();
			if (!hull) {
				return;
			}
			const float torn = std::max(0.0f, HealthOf(hull)) * std::clamp(set->backlashHull, 0.0f, 0.9f);
			WoundHealth(hull, torn);
			if (hull->GetFormID() == g_hullID) {
				// Self-inflicted: not armor-scaled, not bled to the pilot.
				g_hullHealth = std::max(0.0f, HealthOf(hull));
			}
			g_instability = set->instabilityMax * 0.5f;
			g_overload = 0.0f;
			g_xformCool = std::max(g_xformCool, set->backlashLock);
			(void)VmBridge::NotifyHud("Arcane backlash");
			REX::INFO("[MagiTechMech] backlash: hull -{:.0f}, shift locked {:.1f}s", torn, set->backlashLock);
		}

		void FireAbility(std::size_t a_index)
		{
			auto* player = Essence::PlayerActor();
			if (!player || g_set < 0 || g_slot < 0) {
				return;
			}
			auto& set = g_sets[static_cast<std::size_t>(g_set)];
			FormDef* form = nullptr;
			for (auto& candidate : set.forms) {
				if (candidate.slot == g_slot) {
					form = &candidate;
					break;
				}
			}
			if (!form || a_index >= form->abilities.size()) {
				return;
			}
			auto& ability = form->abilities[a_index];
			if (ability.coolLeft > 0.0f) {
				return;
			}
			if (!Essence::Spend(player, ability.mana)) {
				(void)VmBridge::NotifyHud("Essence too low for mech ability");
				return;
			}
			if (Fold(ability.module) == "overload") {
				// Built in, no SPEL: ability cooldowns run double speed while
				// it lasts, paid for in instability.
				g_overload = ability.duration > 0.0f ? ability.duration : 8.0f;
				ability.coolLeft = ability.cooldown;
				AddInstability(set, ability.instability);
				(void)VmBridge::NotifyHud("Arcane overload");
				REX::INFO("[MagiTechMech] {} / {} ({:.1f}s)", form->displayName, ability.id, g_overload);
				return;
			}
			auto* spell = SFCF::Forms::ByEditorID<RE::SpellItem>(ability.spell);
			if (!spell) {
				REX::WARN("[MagiTechMech] missing SPEL '{}'", ability.spell);
				return;
			}
			if (!FireModule(ability.module, player, spell)) {
				return;
			}
			ability.coolLeft = ability.cooldown;
			AddInstability(set, ability.instability);
			REX::INFO("[MagiTechMech] {} / {}", form->displayName, ability.id);
		}

		void SwapTo(std::int32_t a_slot)
		{
			auto* player = Essence::PlayerActor();
			if (!player || g_set < 0) {
				return;
			}
			auto& set = g_sets[static_cast<std::size_t>(g_set)];
			FormDef* next = nullptr;
			for (auto& form : set.forms) {
				if (form.slot == a_slot) {
					next = &form;
					break;
				}
			}
			if (!next || a_slot == g_slot) {
				return;
			}
			if (g_xformCool > 0.0f) {
				return;
			}
			if (!Essence::Spend(player, set.manaCost)) {
				(void)VmBridge::NotifyHud("Essence too low to transform");
				return;
			}
			auto* old = CMT::CurrentMount();
			RE::NiPoint3 pos = old ? old->GetPosition() : player->GetPosition();
			CMT::Dismount();
			HideOld(old);
			if (g_ownedDeploy) {
				g_ownedHull = 0;
			}
			if (!BeginPlace(player, *next, pos, set.cooldown)) {
				return;
			}
			g_slot = a_slot;
			AddInstability(set, next->instabilityOnShift);
			REX::INFO("[MagiTechMech] transform -> {} ({})", next->displayName, next->npc);
		}

		void CycleForm()
		{
			if (g_set < 0 || g_sets.empty()) {
				return;
			}
			const auto& set = g_sets[static_cast<std::size_t>(g_set)];
			if (set.forms.size() < 2) {
				return;
			}
			std::int32_t best = set.forms.front().slot;
			bool         found = false;
			for (const auto& form : set.forms) {
				if (found) {
					best = form.slot;
					found = false;
					break;
				}
				if (form.slot == g_slot) {
					found = true;
				}
			}
			SwapTo(best);
		}

		[[nodiscard]] bool ReadDoc(const fs::path& a_path, json& a_doc)
		{
			std::ifstream in(a_path);
			if (!in) {
				return false;
			}
			try {
				in >> a_doc;
			} catch (const json::exception& e) {
				REX::WARN("[MagiTechMech] parse '{}': {}", a_path.string(), e.what());
				return false;
			}
			return true;
		}

		void ParseSets(const json& a_doc)
		{
			if (!a_doc.contains("sets") || !a_doc["sets"].is_array()) {
				return;
			}
			for (const auto& row : a_doc["sets"]) {
				SetDef set;
				set.id = row.value("id", std::string{});
				set.displayName = row.value("displayName", set.id);
				set.keyword = row.value("keyword", std::string{ "KW_MagitechMech" });
				set.manaCost = row.value("manaCost", 22.0f);
				set.cooldown = row.value("cooldown", 2.0f);
				set.instabilityMax = row.value("instabilityMax", 0.0f);
				set.instabilityDecay = row.value("instabilityDecay", 5.0f);
				set.backlashHull = row.value("backlashHull", 0.15f);
				set.backlashLock = row.value("backlashLock", 4.0f);
				if (row.contains("startingForms") && row["startingForms"].is_array()) {
					for (const auto& start : row["startingForms"]) {
						if (start.is_string()) {
							set.startingForms.push_back(start.get<std::string>());
						}
					}
				}
				if (!row.contains("forms") || !row["forms"].is_array()) {
					continue;
				}
				for (const auto& frow : row["forms"]) {
					FormDef form;
					form.id = frow.value("id", std::string{});
					form.slot = frow.value("slot", 0);
					form.npc = frow.value("npc", std::string{});
					form.core = frow.value("core", std::string{});
					form.displayName = frow.value("displayName", form.id);
					form.segmented = frow.value("segmented", false);
					form.speed = frow.value("speed", 200.0f);
					form.armorMult = frow.value("armorMult", 1.0f);
					form.passiveDrain = frow.value("passiveDrain", 0.0f);
					form.instabilityOnShift = frow.value("instabilityOnShift", 0.0f);
					form.instabilityPerSecond = frow.value("instabilityPerSecond", 0.0f);
					form.essenceShield = frow.value("essenceShield", 0.0f);
					form.shieldCost = frow.value("shieldCost", 0.25f);
					if (form.core.empty()) {
						form.core = DefaultCore(form.id);
					}
					if (frow.contains("abilities") && frow["abilities"].is_array()) {
						for (const auto& arow : frow["abilities"]) {
							Ability ability;
							ability.id = arow.value("id", std::string{});
							ability.module = arow.value("module", std::string{});
							ability.spell = arow.value("spell", std::string{});
							ability.mana = arow.value("manaCost", 10.0f);
							ability.cooldown = arow.value("cooldown", 1.0f);
							ability.hold = arow.value("hold", false);
							ability.instability = arow.value("instability", 0.0f);
							ability.duration = arow.value("duration", 0.0f);
							form.abilities.push_back(std::move(ability));
						}
					}
					if (!form.npc.empty()) {
						set.forms.push_back(std::move(form));
					}
				}
				if (!set.forms.empty()) {
					g_sets.push_back(std::move(set));
				}
			}
		}

		// Companion small masters cannot list ArcaneConduit.esm in MAST, so
		// they ship MagiTechMechs_<name>.json next to the base file. Each
		// overlay names its plugin in "requires" and links to this mod only
		// by EditorID; it is skipped when that plugin is not loaded.
		void LoadOverlays(const fs::path& a_base)
		{
			const auto dir = a_base.parent_path();
			const auto prefix = Fold(a_base.stem().string()) + "_";
			std::vector<fs::path> overlays;
			std::error_code ec;
			for (const auto& entry : fs::directory_iterator(dir, ec)) {
				if (!entry.is_regular_file(ec)) {
					continue;
				}
				const auto& p = entry.path();
				if (Fold(p.extension().string()) == ".json" && Fold(p.stem().string()).starts_with(prefix)) {
					overlays.push_back(p);
				}
			}
			std::sort(overlays.begin(), overlays.end());
			for (const auto& path : overlays) {
				json doc;
				if (!ReadDoc(path, doc)) {
					continue;
				}
				const auto needs = doc.value("requires", std::string{});
				if (!needs.empty() && !Magitech::PluginLoaded(needs)) {
					REX::INFO("[MagiTechMech] skip '{}': '{}' not loaded", path.filename().string(), needs);
					continue;
				}
				const auto before = g_sets.size();
				ParseSets(doc);
				REX::INFO("[MagiTechMech] overlay '{}' added {} set(s)", path.filename().string(), g_sets.size() - before);
			}
		}

		void LoadJson()
		{
			g_sets.clear();
			const auto path = MechsPath();
			json doc;
			if (ReadDoc(path, doc)) {
				ParseSets(doc);
			} else {
				REX::WARN("[MagiTechMech] missing '{}'", path.string());
			}
			LoadOverlays(path);
			REX::INFO("[MagiTechMech] loaded {} set(s) from '{}' + overlays", g_sets.size(), path.string());
		}
	}

	void Init()
	{
		LoadJson();
		const auto& cfg = Config::Get();
		if (!cfg.MagitechMechEnabled()) {
			return;
		}
		Input::Watch(cfg.MagitechMechCycleKey());
		Input::Watch(cfg.MagitechMechAbility1Key());
		Input::Watch(cfg.MagitechMechAbility2Key());
		Input::Watch(cfg.MagitechMechAbility3Key());
	}

	void Update(float a_seconds)
	{
		const auto& cfg = Config::Get();
		if (!cfg.MagitechMechEnabled() || g_sets.empty()) {
			return;
		}
		g_xformCool = std::max(0.0f, g_xformCool - a_seconds);
		const float coolRate = g_overload > 0.0f ? 2.0f : 1.0f;
		g_overload = std::max(0.0f, g_overload - a_seconds);
		if (g_set >= 0 && g_slot >= 0) {
			auto& set = g_sets[static_cast<std::size_t>(g_set)];
			for (auto& form : set.forms) {
				for (auto& ability : form.abilities) {
					ability.coolLeft = std::max(0.0f, ability.coolLeft - a_seconds * coolRate);
				}
			}
		}

		if (g_pending.timeout > 0.0f) {
			g_pending.timeout -= a_seconds;
			if (auto* placed = FindPlaced(g_pending.npc, g_pending.pos, 900.0f)) {
				placed->SetPosition(g_pending.pos, true);
				(void)CMT::MountActor(placed);
				NoteOwnedHull(placed);
				(void)VmBridge::NotifyHud(g_pending.name.c_str());
				g_pending = {};
			} else if (g_pending.timeout <= 0.0f) {
				REX::WARN("[MagiTechMech] remount timed out for '{}'", g_pending.npc);
				if (auto* parked = FindPlaced(g_pending.npc, g_pending.pos, 2400.0f)) {
					NoteOwnedHull(parked);
				}
				g_pending = {};
			}
		}

		const bool riding = BindMounted();
		if (riding && g_ownedDeploy) {
			NoteOwnedHull(CMT::CurrentMount());
		}
		SealCockpit(riding);
		BleedHull(riding, cfg.MagitechMechBleedThrough());
		TickInstability(riding, a_seconds);

		if (g_ownedDeploy && g_pending.timeout <= 0.0f) {
			auto* hull = g_ownedHull ? RE::TESForm::LookupByID<RE::Actor>(g_ownedHull) : nullptr;
			const bool hullDead = g_ownedHull != 0 && (!hull || hull->IsDead());
			const bool dismounted = g_wasRiding && !riding;
			if (hullDead || dismounted) {
				Recall();
			}
		}

		if (riding && g_set >= 0 && g_slot >= 0) {
			if (auto* player = Essence::PlayerActor()) {
				const auto& set = g_sets[static_cast<std::size_t>(g_set)];
				for (const auto& form : set.forms) {
					if (form.slot == g_slot && form.passiveDrain > 0.0f) {
						Essence::Drain(player, form.passiveDrain * a_seconds);
						break;
					}
				}
			}
		}

		const float tap = cfg.TapSeconds();
		if (Input::ConsumeTap(cfg.MagitechMechCycleKey(), tap)) {
			if (riding) {
				CycleForm();
			} else {
				Deploy();
			}
		}
		if (riding) {
			if (Input::ConsumeTap(cfg.MagitechMechAbility1Key(), tap)) {
				FireAbility(0);
			}
			if (Input::ConsumeTap(cfg.MagitechMechAbility2Key(), tap)) {
				FireAbility(1);
			}
			if (Input::ConsumeTap(cfg.MagitechMechAbility3Key(), tap)) {
				FireAbility(2);
			}
		}
		g_wasRiding = riding;
	}

	void Clear()
	{
		g_set = -1;
		g_slot = -1;
		g_xformCool = 0.0f;
		g_pending = {};
		ResetHull();
		g_sealed = false;
		ClearOwned();
		g_instability = 0.0f;
		g_instabilityWarned = false;
		g_overload = 0.0f;
		for (auto& set : g_sets) {
			for (auto& form : set.forms) {
				for (auto& ability : form.abilities) {
					ability.coolLeft = 0.0f;
				}
			}
		}
	}
}
