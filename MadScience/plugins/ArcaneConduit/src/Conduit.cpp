#include "Conduit.h"

#include "Config.h"
#include "ConduitClone.h"
#include "Essence.h"
#include "Targeting.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSContainer.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>

namespace ARC::Conduit
{
	namespace
	{
		RE::ActorValueInfo* g_rankAV{ nullptr };
		bool                g_warned{ false };
	}

	bool Resolve()
	{
		if (g_rankAV) {
			return true;
		}

		const auto& cfg = Config::Get();
		g_rankAV = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(cfg.RankActorValue());
		if (!g_rankAV) {
			// Not fatal: an absent rank actor value just means every Conduit is
			// rank 1, which is a playable state. Warn once, not every cast.
			if (!g_warned) {
				g_warned = true;
				REX::WARN(
					"[Conduit] rank actor value '{}' not found; treating every Conduit "
					"as rank 1. Is ArcaneConduit.esm enabled?",
					cfg.RankActorValue());
			}
			return false;
		}

		REX::INFO("[Conduit] resolved rank '{}' -> {:08X}", cfg.RankActorValue(), g_rankAV->formID);
		return true;
	}

	namespace
	{
		float EquippedCustomCapacity(RE::Actor* a_actor)
		{
			if (!a_actor || (a_actor == Essence::PlayerActor() && Config::Get().PlayerRankOverride() != 0)) {
				return 0.0f;
			}
			float capacity = 0.0f;
			a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
				auto* weapon = item.object && item.IsEquipped() ? item.object->As<RE::TESObjectWEAP>() : nullptr;
				if (weapon && weapon->HasKeywordString(Targeting::kMagitechCasterKeyword)) {
					capacity = std::max(capacity, ConduitClone::CapacityOf(weapon));
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return capacity;
		}
	}

	std::uint32_t Rank(RE::Actor* a_actor)
	{
		const auto& config = Config::Get();
		const auto maxRank = std::max(1u, config.MaxRank());
		if (!a_actor) {
			return 1;
		}
		if (const auto overrideRank = config.PlayerRankOverride();
			overrideRank != 0 && a_actor == Essence::PlayerActor()) {
			return std::min(overrideRank, maxRank);
		}
		if (const float capacity = EquippedCustomCapacity(a_actor); capacity > 0.0f) {
			std::uint32_t rank = 1;
			while (rank < maxRank && capacity >= config.CapacityForRank(rank + 1)) {
				++rank;
			}
			return rank;
		}
		std::uint32_t craftedRank = 0;
		a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
			auto* weapon = a_item.object && a_item.IsEquipped() ? a_item.object->As<RE::TESObjectWEAP>() : nullptr;
			if (weapon && weapon->HasKeywordString(Targeting::kMagitechCasterKeyword)) {
				craftedRank = std::max(craftedRank, ConduitClone::RankOf(weapon));
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		if (craftedRank != 0) {
			return std::min(craftedRank, maxRank);
		}
        return CharacterRank(a_actor);
    }

    std::uint32_t CharacterRank(RE::Actor* a_actor)
    {
        const auto maxRank = std::max(1u, Config::Get().MaxRank());
        if (!a_actor || !Resolve()) return 1;
        const float raw = a_actor->GetActorValue(*g_rankAV);
        if (!std::isfinite(raw) || raw < 1.0f) return 1;
        if (raw >= static_cast<double>(maxRank)) return maxRank;
        return static_cast<std::uint32_t>(raw);
    }

	std::uint32_t Rank()
	{
		return Rank(Essence::PlayerActor());
	}

	float Capacity(RE::Actor* a_actor)
	{
		if (const float capacity = EquippedCustomCapacity(a_actor); capacity > 0.0f) {
			return capacity;
		}
		return Config::Get().CapacityForRank(Rank(a_actor));
	}

	float Capacity()
	{
		return Capacity(Essence::PlayerActor());
	}

	float FusionCapacity()
	{
		return Capacity() * Config::Get().FusionCapacityBonus();
	}

	bool FusionUnlocked()
	{
		return Rank() >= Config::Get().MinFusionRank();
	}

	const char* RankName()
	{
		if (EquippedCustomCapacity(Essence::PlayerActor()) > 0.0f) return "Custom";
		// Roman numerals because the Conduit is a piece of hardware with a mark
		// number, not a character sheet with a level.
		switch (Rank()) {
		case 1:
			return "Mk I";
		case 2:
			return "Mk II";
		case 3:
			return "Mk III";
		case 4:
			return "Mk IV";
		case 5:
			return "Mk V";
		default:
			return "Mk V+";
		}
	}

	bool Equipped(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return false;
		}
		auto* weapon = SFCF::Forms::ByEditorID(Config::Get().ConduitWeapon());
		const auto id = weapon ? weapon->GetFormID() : 0;

		bool held = false;
		a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
			if (!a_item.object || !a_item.IsEquipped()) {
				return RE::BSContainer::ForEachResult::kContinue;
			}
			if (id && a_item.object->GetFormID() == id) {
				held = true;
				return RE::BSContainer::ForEachResult::kStop;
			}
			auto* weap = a_item.object->As<RE::TESObjectWEAP>();
			if (weap && weap->HasKeywordString(Targeting::kMagitechCasterKeyword)) {
				held = true;
				return RE::BSContainer::ForEachResult::kStop;
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return held;
	}

	bool Equipped()
	{
		return Equipped(Essence::PlayerActor());
	}

	std::uint32_t MaxNodes()
	{
		const auto& cfg = Config::Get();
		const auto  n = cfg.MaxNodesForRank(Rank());
		const auto  ceiling = std::max<std::uint32_t>(1, cfg.NodeCeiling());
		return std::min(n, ceiling);
	}
}
