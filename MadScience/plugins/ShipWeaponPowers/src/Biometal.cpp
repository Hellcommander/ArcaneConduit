#include "Biometal.h"

#include "../../ArcaneConduit/src/Anchorage.h"

#include "Util/FormLookup.h"

#include "RE/A/ActorValueInfo.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/B/BGSKeyword.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <string_view>

#include "Util/EditorIDIndex.h"
namespace SWP::Biometal
{
	Animal::Progression ProgressionOf(const BiometalConfig& cfg)
	{
		// PlayerUnityTimesEntered belongs to the active save, not the ship.
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* av = RE::TESForm::LookupByID<RE::ActorValueInfo>(0x00219529);
		return Animal::progression(player && av ? player->GetActorValue(*av) : 0.f,
			cfg.maxLevel, cfg.levelsPerUnity, cfg.xpBonusPerUnity);
	}

	int RankFromLevel(int a_level, const std::vector<int>& a_thresholds)
	{
		int rank = 1;
		for (const auto threshold : a_thresholds) {
			if (a_level >= threshold) {
				++rank;
			} else {
				break;
			}
		}
		return std::min(rank, 5);
	}

	int ReadLevel(RE::TESObjectREFR* a_ship, const BiometalConfig& a_cfg)
	{
		if (!a_ship || a_cfg.levelActorValue.empty()) {
			return 1;
		}

		auto* av = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(a_cfg.levelActorValue);
		if (!av) {
			return 1;
		}

		const auto raw = static_cast<int>(a_ship->GetActorValue(*av) + 0.5f);
		const auto maxLevel = ProgressionOf(a_cfg).cap;
		return std::clamp(raw, 1, maxLevel);
	}

	int ReadRank(RE::TESObjectREFR* a_ship, const BiometalConfig& a_cfg)
	{
		return RankFromLevel(ReadLevel(a_ship, a_cfg), a_cfg.rankAtLevels);
	}

	bool WriteLevel(RE::TESObjectREFR* a_ship, int a_level, const BiometalConfig& a_cfg)
	{
		if (!a_ship || a_cfg.levelActorValue.empty()) {
			return false;
		}
		auto* av = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(a_cfg.levelActorValue);
		if (!av) {
			return false;
		}
		const auto maxLevel = ProgressionOf(a_cfg).cap;
		const auto clamped = static_cast<float>(std::clamp(a_level, 1, maxLevel));
		a_ship->SetActorValue(*av, clamped);
		return true;
	}

	float XpToNext(int a_level, const BiometalConfig& a_cfg)
	{
		const int level = std::max(1, a_level);
		return a_cfg.xpPerLevel * (1.0f + static_cast<float>(level - 1) * a_cfg.xpLevelCurve);
	}

	GrowthFx GrowthOf(int a_level, int a_rank, const BiometalConfig& a_cfg)
	{
		const int n = std::max(0, a_level - 1);
		const int rank = std::clamp(a_rank, 1, 5);
		GrowthFx fx{};
		fx.heart = 1.0f + static_cast<float>(n) * a_cfg.heartPerLevel;
		fx.lungs = 1.0f + static_cast<float>(n) * a_cfg.lungsPerLevel;
		fx.vascular = 1.0f + static_cast<float>(n) * a_cfg.vascularPerLevel;
		fx.mantle = 1.0f + static_cast<float>(n) * a_cfg.mantlePerLevel;
		fx.instabilityCap = 1.0f + static_cast<float>(n) * a_cfg.instabilityCapPerLevel;
		fx.gland = 1.0f + static_cast<float>(n) * a_cfg.glandPerLevel;
		fx.extraHexCap = rank >= 5 ? 4u : rank >= 4 ? 3u : rank >= 2 ? 2u : 1u;
		fx.multiMod = rank >= 2;
		fx.riftWeapons = rank >= 3;
		fx.chaosWeave = rank >= 4;
		fx.shipScale = rank >= 5;
		return fx;
	}

	bool KeywordResolved(const BiometalConfig& a_cfg)
	{
		if (a_cfg.keywordEditorID.empty()) {
			return false;
		}
		return SFCF::Forms::ByEditorID<RE::BGSKeyword>(a_cfg.keywordEditorID) != nullptr;
	}

	bool IsBiometalHull(RE::TESObjectREFR* a_ship, const BiometalConfig& a_cfg)
	{
		if (!a_ship) {
			return false;
		}
		if (ARC::Anchorage::IsClaimed(a_ship)) {
			return true;
		}
		if (!a_cfg.keywordEditorID.empty()) {
			if (auto* keyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(a_cfg.keywordEditorID)) {
				if (a_ship->HasKeyword(keyword)) {
					return true;
				}
			}
		}
		// Small-master ships cannot master ArcaneConduit, so KW_BiometalHull
		// cannot live in their KWDA. Bind by EditorID instead.
		auto has = [](const char* a_edid, std::string_view a_tok) {
			return a_edid && std::string_view{ a_edid }.find(a_tok) != std::string_view::npos;
		};
		if (has(a_ship->GetFormEditorID(), "Biometal")) {
			return true;
		}
		if (const auto base = a_ship->GetBaseObject()) {
			if (has(base->GetFormEditorID(), "Biometal") ||
				SFCF::EditorIDIndex::EditorIDOf(base->GetFormID()).find("Biometal")!=std::string_view::npos) {
				return true;
			}
		}
		return false;
	}
}
