#include "SummonCapture.h"

#include "XenoMaster.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSListForm.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/EffectItem.h"
#include "RE/E/EffectSetting.h"
#include "RE/E/Events.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectARMO.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESObjectWEAP.h"
#include "REX/LOG.h"

#include <Windows.h>

#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace ARC::FluxCapture
{
	namespace
	{
		namespace fs = std::filesystem;

		constexpr const char* kBindFile = "FluxSummons_XenoMaster.json";
		constexpr const char* kCaptureDevices = "aaXM_FL_EmptyCCDs";
		constexpr const char* kCreatureKeyword = "ActorTypeCreature";

		bool                       g_installed{ false };
		bool                       g_initDone{ false };
		std::mutex                 g_hitLock;
		std::vector<std::uint32_t> g_hits;
		RE::BGSListForm*           g_devices{ nullptr };

		[[nodiscard]] fs::path BindPath()
		{
			HMODULE    mod{ nullptr };
			wchar_t    buffer[MAX_PATH]{};
			const auto flags =
				GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
			static int anchor = 0;
			if (::GetModuleHandleExW(flags, reinterpret_cast<LPCWSTR>(&anchor), &mod) && mod) {
				const auto len = ::GetModuleFileNameW(mod, buffer, MAX_PATH);
				if (len > 0 && len < MAX_PATH) {
					return fs::path(std::wstring(buffer, static_cast<std::size_t>(len))).parent_path() / "MadScience" /
					       "Binds" / kBindFile;
				}
			}
			return {};
		}

		[[nodiscard]] bool Contains(RE::BGSListForm* a_list, const RE::TESForm* a_form)
		{
			if (!a_list || !a_form) {
				return false;
			}
			for (auto* f : a_list->arrayOfForms) {
				if (f == a_form) {
					return true;
				}
			}
			return false;
		}

		// Fill one species list in Xeno Master's layout (see XenoMaster.h): 0 species keyword,
		// 1 skin, 2 weapons, 3 spells, 4 perks, 5 ranged. The Flux creatures bring none of the
		// optional parts, so slots 2-5 are the shared empty list.
		bool FillList(RE::BGSListForm* a_list, RE::BGSKeyword* a_kw, RE::TESObjectARMO* a_skin, RE::BGSListForm* a_empty)
		{
			if (!a_list->arrayOfForms.empty()) {
				return a_list->arrayOfForms[0] == a_kw;  // filled already (a second data load)
			}
			a_list->arrayOfForms.push_back(a_kw);
			a_list->arrayOfForms.push_back(a_skin);
			for (int i = 0; i < 4; ++i) {
				a_list->arrayOfForms.push_back(a_empty);
			}
			return true;
		}

		void BindDebugCatch(const nlohmann::json& a_row)
		{
			const auto spellID = a_row.value("spell", std::string{});
			const auto effectID = a_row.value("effect", std::string{});
			auto*      spell = SFCF::Forms::ByEditorID<RE::SpellItem>(spellID);
			auto*      effect = SFCF::Forms::ByEditorID<RE::EffectSetting>(effectID);
			if (!spell || !effect || spell->listOfEffects.empty() || !spell->listOfEffects.front()) {
				REX::WARN("[FluxCapture] debug catch spell '{}' or effect '{}' not found; not bound.", spellID, effectID);
				return;
			}
			spell->listOfEffects.front()->effectSetting = effect;
			REX::INFO("[FluxCapture] {} -> {} (bot tests only).", spellID, effectID);
		}

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESHitEvent& a_event,
				RE::BSTEventSource<RE::TESHitEvent>* /*a_source*/) override
			{
				if (!g_devices) {
					return RE::BSEventNotifyControl::kContinue;
				}
				RE::TESForm* source = nullptr;
				if (a_event.usesHitData) {
					source = a_event.hitData.weapon.object;
				}
				if (!source && a_event.sourceFormID != 0) {
					source = RE::TESForm::LookupByID(a_event.sourceFormID);
				}
				if (!Contains(g_devices, source)) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto* target = a_event.target.get();
				auto* victim = target ? target->As<RE::Actor>() : nullptr;
				if (victim && !victim->IsDead()) {
					std::scoped_lock guard(g_hitLock);
					g_hits.push_back(victim->GetFormID());
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		HitSink g_sink;
	}

	void Init()
	{
		if (g_initDone) {
			return;
		}
		g_initDone = true;

		g_devices = SFCF::Forms::ByEditorID<RE::BGSListForm>(kCaptureDevices);
		if (!g_devices) {
			return;  // Xeno Master not installed
		}
		const auto path = BindPath();
		std::error_code ec;
		if (path.empty() || !fs::exists(path, ec)) {
			REX::INFO("[FluxCapture] {} not installed; Flux summons are not Xeno Master species.", kBindFile);
			return;
		}
		nlohmann::json doc;
		try {
			std::ifstream in(path);
			doc = nlohmann::json::parse(in);
		} catch (const std::exception& e) {
			REX::WARN("[FluxCapture] {}: {}", path.string(), e.what());
			return;
		}
		const auto& xm = doc.contains("xenomaster") ? doc["xenomaster"] : nlohmann::json{};
		auto*       empty = SFCF::Forms::ByEditorID<RE::BGSListForm>(xm.value("empty", std::string{}));
		if (!empty || !xm.contains("species") || !xm["species"].is_array()) {
			REX::WARN("[FluxCapture] {} has no species, or FluxSummons_XenoMaster.esm is not loaded.", kBindFile);
			return;
		}

		auto* creature = SFCF::Forms::ByEditorID<RE::BGSKeyword>(kCreatureKeyword);
		if (!creature) {
			REX::WARN("[FluxCapture] keyword {} not found; Xeno Master's catch effect will refuse the Flux creatures.",
				kCreatureKeyword);
		}
		std::size_t done = 0, skipped = 0;
		for (const auto& row : xm["species"]) {
			const auto npcID = row.value("npc", std::string{});
			const auto kwID = row.value("keyword", std::string{});
			const auto listID = row.value("list", std::string{});
			auto*      npc = SFCF::Forms::ByEditorID<RE::TESNPC>(npcID);
			auto*      kw = SFCF::Forms::ByEditorID<RE::BGSKeyword>(kwID);
			auto*      list = SFCF::Forms::ByEditorID<RE::BGSListForm>(listID);
			auto*      skin = npc ? npc->GetSkin() : nullptr;
			if (!npc || !kw || !list || !skin) {
				REX::WARN("[FluxCapture] {}: npc/keyword/list/skin missing ({}/{}/{}/{}); skipped.", npcID, npc != nullptr,
					kw != nullptr, list != nullptr, skin != nullptr);
				++skipped;
				continue;
			}
			if (!FillList(list, kw, skin, empty)) {
				REX::WARN("[FluxCapture] {} already holds other forms; skipped.", listID);
				++skipped;
				continue;
			}
			if (!npc->HasKeyword(kwID)) {
				npc->AddKeyword(kw);
			}
			// Xeno Master's catch effect is conditioned (aaXM_CCDCatch_COND) on the vanilla
			// ActorTypeCreature keyword; the Flux races carry only their own family keyword.
			if (creature && !npc->HasKeyword(kCreatureKeyword)) {
				npc->AddKeyword(creature);
			}
			bool injected = false;
			XenoMaster::Inject("FluxCapture", listID, kwID, npcID, injected);
			++done;
		}
		if (xm.contains("debug_catch") && xm["debug_catch"].is_object()) {
			BindDebugCatch(xm["debug_catch"]);
		}
		REX::INFO("[FluxCapture] {} Flux species registered with Xeno Master, {} skipped.", done, skipped);
	}

	void Install()
	{
		if (g_installed) {
			return;
		}
		auto* source = RE::TESHitEvent::GetEventSource();
		if (!source) {
			REX::WARN("[FluxCapture] TESHitEvent source missing; no extra time on capture-device hits.");
			return;
		}
		source->RegisterSink(&g_sink);
		g_installed = true;
	}

	std::vector<std::uint32_t> TakeCaptureHits()
	{
		std::scoped_lock guard(g_hitLock);
		std::vector<std::uint32_t> out;
		out.swap(g_hits);
		return out;
	}
}
