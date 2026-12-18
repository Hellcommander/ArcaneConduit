#include "StaticMark.h"

#include "Config.h"

#include "RE/A/Actor.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include <algorithm>
#include <cstring>
#include <string_view>
#include <unordered_map>

namespace ARC::StaticMark
{
	namespace
	{
		std::unordered_map<RE::TESFormID, float> g_left;

		[[nodiscard]] bool SameI(std::string_view a_a, std::string_view a_b)
		{
			if (a_a.size() != a_b.size()) {
				return false;
			}
			return _strnicmp(a_a.data(), a_b.data(), a_a.size()) == 0;
		}

		[[nodiscard]] bool SpellLeavesStatic(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return false;
			}
			const char* edid = a_spell->GetFormEditorID();
			if (!edid || !edid[0]) {
				return false;
			}
			const auto  id = std::string_view{ edid };
			const auto& cfg = Config::Get();
			if (const auto* form = cfg.FindFormByEditorID(id)) {
				if (SameI(form->school, "Voltaics")) {
					return true;
				}
			}
			for (const auto& element : cfg.Elements()) {
				if (element.payloadSpellEditorID == id && SameI(element.displayName, "Shock")) {
					return true;
				}
			}
			return false;
		}
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f || g_left.empty()) {
			return;
		}
		for (auto it = g_left.begin(); it != g_left.end();) {
			it->second -= a_seconds;
			if (it->second <= 0.0f) {
				it = g_left.erase(it);
			} else {
				++it;
			}
		}
	}

	void Clear()
	{
		g_left.clear();
	}

	void Mark(RE::Actor* a_actor)
	{
		if (!a_actor || a_actor->IsDead()) {
			return;
		}
		const auto id = a_actor->GetFormID();
		if (!id) {
			return;
		}
		const float life = std::clamp(Config::Get().StaticMarkLife(), 1.0f, 20.0f);
		auto&       left = g_left[id];
		left = std::max(left, life);
	}

	void NoteSpell(RE::SpellItem* a_spell, RE::TESObjectREFR* a_target)
	{
		if (!a_target || !SpellLeavesStatic(a_spell)) {
			return;
		}
		if (auto* actor = a_target->As<RE::Actor>()) {
			Mark(actor);
		}
	}

	bool Has(RE::Actor* a_actor)
	{
		if (!a_actor || a_actor->IsDead()) {
			return false;
		}
		const auto id = a_actor->GetFormID();
		if (!id) {
			return false;
		}
		const auto it = g_left.find(id);
		return it != g_left.end() && it->second > 0.0f;
	}
}
