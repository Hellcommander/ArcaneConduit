#include "Discovery.h"

#include "Config.h"

#include "Util/EditorIDIndex.h"
#include "Util/EngineTables.h"

#include "RE/B/BSLock.h"
#include "RE/F/FormTypes.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESDataHandler.h"

#include "REX/LOG.h"

#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Discovery
{
	namespace
	{
		[[nodiscard]] bool StartsWithI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_needle.size(); ++i) {
				const auto a = static_cast<unsigned char>(a_hay[i]);
				const auto b = static_cast<unsigned char>(a_needle[i]);
				if (std::tolower(a) != std::tolower(b)) {
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] std::string DisplayName(
			RE::SpellItem*     a_spell,
			std::string_view   a_editorID,
			std::string_view   a_prefix)
		{
			if (const char* name = a_spell->GetFullName(); name && name[0] != '\0') {
				return name;
			}
			if (StartsWithI(a_editorID, a_prefix) && a_editorID.size() > a_prefix.size()) {
				return std::string{ a_editorID.substr(a_prefix.size()) };
			}
			return std::string{ a_editorID };
		}

		[[nodiscard]] bool HasKeyword(RE::SpellItem* a_spell, std::string_view a_editorID)
		{
			if (a_editorID.empty()) {
				return false;
			}
			return a_spell->HasKeywordString(a_editorID);
		}

		[[nodiscard]] std::vector<RE::SpellItem*> CollectSpells()
		{
			std::vector<RE::SpellItem*> out;
			auto* handler = RE::TESDataHandler::GetSingleton();
			if (!handler) {
				REX::WARN("[Discovery] TESDataHandler missing; community spells will not register.");
				return out;
			}

			// TESDataHandler::formArrays is empty on 1.16.244 (this scan found 0
			// SPELs there), so the spells come from the FormID map. Only the
			// type is read under the map lock.
			std::vector<RE::TESForm*> forms;
			const bool walked = SFCF::EngineTables::ForEachForm([&](RE::TESForm& a_form) {
				if (a_form.Is(RE::FormType::kSPEL)) {
					forms.push_back(&a_form);
				}
			});
			if (walked) {
				out.reserve(forms.size());
				for (auto* form : forms) {
					if (auto* spell = form->As<RE::SpellItem>()) {
						out.push_back(spell);
					}
				}
				return out;
			}

			auto& bucket = handler->formArrays[std::to_underlying(RE::FormType::kSPEL)];
			const RE::BSAutoReadLock lock{ bucket.lock };
			out.reserve(bucket.formArray.size());
			for (auto& ptr : bucket.formArray) {
				auto* form = ptr.get();
				if (!form) {
					continue;
				}
				if (auto* spell = form->As<RE::SpellItem>()) {
					out.push_back(spell);
				}
			}
			return out;
		}
	}

	void Scan()
	{
		auto& cfg = Config::Get();
		if (!cfg.DiscoverEnabled()) {
			REX::INFO("[Discovery] disabled in config.");
			return;
		}

		const auto spells = CollectSpells();
		std::uint32_t forms = 0;
		std::uint32_t elements = 0;
		std::uint32_t modifiers = 0;
		std::uint32_t skipped = 0;

		for (auto* spell : spells) {
			// The engine drops spell EditorIDs at load; the plugin-file index
			// still has them.
			const char* engineID = spell->GetFormEditorID();
			const std::string ownedID{ (engineID && engineID[0] != '\0') ?
				std::string_view{ engineID } :
				SFCF::EditorIDIndex::EditorIDOf(spell->GetFormID()) };
			if (ownedID.empty()) {
				continue;
			}
			const char*            rawID = ownedID.c_str();
			const std::string_view edid{ ownedID };
			if (cfg.KnowsSpell(edid)) {
				++skipped;
				continue;
			}

			const bool asRune =
				HasKeyword(spell, cfg.RuneKeyword()) || StartsWithI(edid, cfg.DiscoverPrefix());
			const bool asMod =
				HasKeyword(spell, cfg.ModifierKeyword()) || StartsWithI(edid, cfg.ModifierPrefix());
			const bool asElem =
				HasKeyword(spell, cfg.ElementKeyword()) || StartsWithI(edid, cfg.ElementPrefix());

			if (asRune) {
				FormDef def;
				def.displayName = DisplayName(spell, edid, cfg.DiscoverPrefix());
				def.spellEditorID.assign(edid);
				def.essenceCost = cfg.DiscoverCost();
				cfg.AppendForm(std::move(def));
				++forms;
				if (cfg.Verbose()) {
					REX::INFO("[Discovery] rune '{}' ({})", rawID, spell->GetFullName());
				}
				continue;
			}

			if (asMod) {
				ModifierDef def;
				def.displayName = DisplayName(spell, edid, cfg.ModifierPrefix());
				def.costMultiplier = cfg.DiscoverModCostMult();
				def.addSpellEditorID.assign(edid);
				cfg.AppendModifier(std::move(def));
				++modifiers;
				if (cfg.Verbose()) {
					REX::INFO("[Discovery] modifier '{}' ({})", rawID, spell->GetFullName());
				}
				continue;
			}

			if (asElem) {
				ElementDef def;
				def.displayName = DisplayName(spell, edid, cfg.ElementPrefix());
				def.payloadSpellEditorID.assign(edid);
				def.costMultiplier = 1.0f;
				cfg.AppendElement(std::move(def));
				++elements;
				if (cfg.Verbose()) {
					REX::INFO("[Discovery] element '{}' ({})", rawID, spell->GetFullName());
				}
			}
		}

		REX::INFO(
			"[Discovery] scanned {} SPEL(s): +{} rune(s), +{} element(s), +{} modifier(s), "
			"{} already listed.",
			spells.size(),
			forms,
			elements,
			modifiers,
			skipped);
	}
}
