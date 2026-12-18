#include "Magitech/Conduit.h"
#include "Magitech/Masters.h"
#include "Magitech/Schools.h"

#include "../../plugins/ArcaneConduit/src/Config.h"
#include "../../plugins/ArcaneConduit/src/Essence.h"

#include "Util/FormLookup.h"

#include "RE/A/ActorValueInfo.h"

#include "REX/LOG.h"

#include <cctype>
#include <string>
#include <string_view>

namespace Magitech::Conduit
{
	namespace
	{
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

		[[nodiscard]] bool SameFolded(std::string_view a_left, std::string_view a_right)
		{
			return Fold(a_left) == Fold(a_right);
		}
	}

	bool ContentReady()
	{
		if (!PluginLoaded(kMasterFile)) {
			return false;
		}

		if (ARC::Essence::Resolve()) {
			return true;
		}

		return SFCF::Forms::ByEditorID<RE::ActorValueInfo>(kEssenceAV) != nullptr;
	}

	float EssenceOf(RE::Actor* a_actor)
	{
		if (!ARC::Essence::Resolve()) {
			return 0.0f;
		}
		return ARC::Essence::Get(a_actor);
	}

	bool SpendEssence(RE::Actor* a_actor, float a_amount)
	{
		if (a_amount <= 0.0f) {
			return true;
		}
		if (!ARC::Essence::Resolve()) {
			REX::WARN("[Conduit] essence actor value missing; cannot spend.");
			return false;
		}
		return ARC::Essence::Spend(a_actor, a_amount);
	}

	float EssenceCost(std::string_view a_spellEditorID)
	{
		if (a_spellEditorID.empty()) {
			return 0.0f;
		}

		for (const auto& def : ARC::Config::Get().Forms()) {
			if (SameFolded(def.spellEditorID, a_spellEditorID)) {
				return def.essenceCost;
			}
		}
		return 0.0f;
	}

	School SchoolOf(std::string_view a_spellEditorID)
	{
		return SchoolOfEditorID(a_spellEditorID);
	}
}
