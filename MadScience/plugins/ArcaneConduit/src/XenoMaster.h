#pragma once

#include "Util/FormLookup.h"
#include "DynamicAV.h"
#include "Util/Ini.h"

#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSListForm.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"

#include "REX/LOG.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace ARC::XenoMaster
{
    void DeclareReserved(const std::string& list, std::uint32_t id);

	// The creature-side keywords Xeno Master tests on a modded creature (see Inject).
	inline void TagNPC(const std::string& a_npcEditorID)
	{
		if (!SFCF::Forms::ByEditorID<RE::BGSListForm>("aaXM_FL_CustomModdedCreaturesFormlists")) {
			return;  // Xeno Master not installed
		}
		if (auto* npc = SFCF::Forms::ByEditorID<RE::TESNPC>(a_npcEditorID)) {
			for (const char* kw : { "aaXMCustom_IsModdedCreature", "aaXMCustom_NoCustomSpeciesInfo", "aaXMCustom_NoCustomSkinSound" }) {
				if (auto* k = SFCF::Forms::ByEditorID<RE::BGSKeyword>(kw); k && !npc->HasKeywordString(kw)) {
					npc->AddKeyword(k);
				}
			}
		}
	}

	// Built-in Xeno Master (G231_XenoMaster.esm) support for one of our xeno species.
	// Soft-fails when Xeno Master is not loaded (nothing in our plugin masters it).
	//
	// Xeno Master finds a modded creature through two PARALLEL FormLists:
	// aaXM_FL_CustomModdedCreaturesKeyWords[i] is the species keyword and
	// aaXM_FL_CustomModdedCreaturesFormlists[i] our per-species list (it checks the
	// list contains the keyword). Both lists start with one reserved entry; index 0
	// means "not found". So the pair is pushed together, or not at all.
	//
	// The per-species list (Arc_FLST_XM_<X>) is built by
	// ArcaneConduit/tools/xeno_master_lists.py in the layout Xeno Master's capture
	// code reads (decoded from aaxmmainscript XC_TryToFillSlot, 2026-12-07):
	// 0 species keyword, 1 skin ARMO, 2 FLST of WEAP, 3 FLST of SPEL, 4 FLST of PERK,
	// 5 FLST [ranged WEAP, AMMO], 6 species-info MESG, 7 skin-sound keyword.
	// Slots 6/7 are read unless the creature has aaXMCustom_NoCustomSpeciesInfo /
	// aaXMCustom_NoCustomSkinSound, so those keywords go on the NPC here (the old
	// code wrote them into slots 6/7 of the list, where Xeno Master never looks).
	inline void Inject(
		const char* a_tag,
		const std::string& a_xmList,
		const std::string& a_speciesEditorID,
		const std::string& a_npcEditorID,
		bool& a_injected)
	{
		if (a_injected) {
			return;
		}
		a_injected = true;
		// [XenoBrain] bXenoMaster=0 skips registering our creatures with Xeno Master (diagnosis switch, 2026-12-07:
		// our xenos stay hostile but never enter combat; is it Xeno Master's handling of modded creatures?).
		static const bool enabled = SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetBool("XenoBrain", "bXenoMaster", true);
		if (!enabled) {
			REX::INFO("[{}] Xeno Master registration off ([XenoBrain] bXenoMaster=0).", a_tag);
			return;
		}

		auto* master = SFCF::Forms::ByEditorID<RE::BGSListForm>("aaXM_FL_CustomModdedCreaturesFormlists");
		auto* kwMaster = SFCF::Forms::ByEditorID<RE::BGSListForm>("aaXM_FL_CustomModdedCreaturesKeyWords");
		if (!master || !kwMaster) {
			return;  // Xeno Master not installed
		}
		auto* ours = SFCF::Forms::ByEditorID<RE::BGSListForm>(a_xmList);
		auto* species = SFCF::Forms::ByEditorID<RE::BGSKeyword>(a_speciesEditorID);
		if (!ours || !species) {
			REX::WARN("[{}] Xeno Master: our list '{}' or species keyword '{}' missing; not registered.", a_tag, a_xmList,
				a_speciesEditorID);
			return;
		}

        // Reserved lists identify their species on disk. Consume only that
        // exact marker before exposing the typed, empty slots to Xeno Master.
        for (unsigned i = 2; i < 6 && i < ours->arrayOfForms.size(); ++i) {
            auto* entry = ours->arrayOfForms[i];
            auto* slot = entry ? entry->As<RE::BGSListForm>() : nullptr;
            if (!slot) continue;
            auto& forms = slot->arrayOfForms;
            // Preserve equipment added by another plugin alongside the marker.
            for (auto it = forms.begin(); it != forms.end(); ++it) {
                if (*it == species) {
                    forms.erase(it);
                    break;
                }
            }
            if (forms.empty()) DeclareReserved(a_xmList, slot->GetFormID());
        }
        auto indexOf = [](RE::BGSListForm* a_list, RE::TESForm* a_form) -> std::ptrdiff_t {
			for (std::uint32_t i = 0; i < a_list->arrayOfForms.size(); ++i) {
				if (a_list->arrayOfForms[i] == a_form) {
					return static_cast<std::ptrdiff_t>(i);
				}
			}
			return -1;
		};

		const auto li = indexOf(master, ours);
		const auto ki = indexOf(kwMaster, species);
		if (li >= 0 || ki >= 0) {
			if (li != ki) {
				REX::WARN("[{}] Xeno Master: list at {} but keyword at {} (not paired); left as is.", a_tag, li, ki);
			}
		} else if (master->arrayOfForms.size() != kwMaster->arrayOfForms.size()) {
			REX::WARN("[{}] Xeno Master: its two custom lists differ in length ({} vs {}), another patch left them "
					  "unpaired; not registered (would point at the wrong species).",
				a_tag, master->arrayOfForms.size(), kwMaster->arrayOfForms.size());
			return;
		} else {
			master->arrayOfForms.push_back(ours);
			kwMaster->arrayOfForms.push_back(species);
		}

		TagNPC(a_npcEditorID);
		REX::INFO("[{}] registered with Xeno Master (custom list index {}).", a_tag, indexOf(master, ours));
	}
}
