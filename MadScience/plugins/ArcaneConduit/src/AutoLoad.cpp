#include "Templates.h"

#include "Config.h"
#include "Conduit.h"
#include "Essence.h"
#include "SpellGrid.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSKeywordForm.h"
#include "RE/B/BGSLocation.h"
#include "RE/B/BSContainer.h"
#include "RE/B/BSFixedString.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESObjectARMO.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/U/UI.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Templates
{
	namespace
	{
		struct Context
		{
			RE::TESFormID location{ 0 };
			RE::TESFormID cell{ 0 };
			RE::TESFormID ship{ 0 };
			bool          equipped{ false };
			std::string   suits;
			std::string   school;
			std::vector<std::string> zoneTokens;
			std::vector<std::string> suitTokens;
		};

		Context     g_last;
		bool        g_have{ false };
		float       g_cool{ 0.0f };
		std::string g_applied;

		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string out(a_text);
			for (char& ch : out) {
				ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			}
			return out;
		}

		void AddToken(std::vector<std::string>& a_out, std::string_view a_text)
		{
			auto s = Lower(a_text);
			if (s.empty()) {
				return;
			}
			if (std::ranges::find(a_out, s) == a_out.end()) {
				a_out.push_back(std::move(s));
			}
		}

		void AddFormTokens(std::vector<std::string>& a_out, RE::TESForm* a_form)
		{
			if (!a_form) {
				return;
			}
			if (const auto* edid = a_form->GetFormEditorID(); edid && *edid) {
				AddToken(a_out, edid);
			}
			const char* name = nullptr;
			if (auto* loc = a_form->As<RE::BGSLocation>()) {
				name = loc->GetFullName();
			} else if (auto* armor = a_form->As<RE::TESObjectARMO>()) {
				name = armor->GetFullName();
			} else if (auto* cell = a_form->As<RE::TESObjectCELL>()) {
				name = cell->GetFullName();
			} else if (auto* refr = a_form->As<RE::TESObjectREFR>()) {
				name = refr->GetDisplayFullName();
			}
			if (name && *name) {
				AddToken(a_out, name);
			}
		}

		void AddKeywords(std::vector<std::string>& a_out, RE::BGSKeywordForm* a_form)
		{
			if (!a_form) {
				return;
			}
			a_form->ForEachKeyword([&](RE::BGSKeyword* a_kw) {
				AddFormTokens(a_out, a_kw);
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}

		[[nodiscard]] bool BlockingMenu()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui) {
				return false;
			}
			static constexpr const char* kMenus[] = {
				"PauseMenu",
				"DialogueMenu",
				"ContainerMenu",
				"DataMenu",
				"LoadingMenu",
				"MessageBoxMenu",
				"WorkshopMenu",
				"MainMenu",
				"SpaceshipEditorMenu",
				"PhotoModeMenu"
			};
			for (const auto* name : kMenus) {
				if (ui->IsMenuOpen(RE::BSFixedString{ name })) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool NeedleHits(const std::vector<std::string>& a_tokens, std::string_view a_needle)
		{
			const auto needle = Lower(a_needle);
			if (needle.empty()) {
				return false;
			}
			for (const auto& token : a_tokens) {
				if (token.find(needle) != std::string::npos) {
					return true;
				}
				if (needle.size() >= 4 && needle.find(token) != std::string::npos) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool AnyHit(
			const std::vector<std::string>& a_needles,
			const std::vector<std::string>& a_tokens)
		{
			for (const auto& needle : a_needles) {
				if (NeedleHits(a_tokens, needle)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] Context Sample()
		{
			Context ctx;
			auto* player = Essence::PlayerActor();
			if (!player) {
				return ctx;
			}

			ctx.equipped = Conduit::Equipped();
			ctx.school = Lower(DominantSchool());

			if (auto* loc = player->GetCurrentLocation()) {
				ctx.location = loc->GetFormID();
				AddFormTokens(ctx.zoneTokens, loc);
				AddKeywords(ctx.zoneTokens, loc);
				std::uint32_t depth = 0;
				// Raw pointers on purpose: copying the BSTSmartPointer releases through
				// TESForm::DecExternalRefCount, which is unmapped (ID 0) on 1.16.244 and
				// aborts the game on the first location change. Locations are never freed.
				for (auto* parent = loc->parentLocation.get(); parent && depth < 8; parent = parent->parentLocation.get(), ++depth) {
					AddFormTokens(ctx.zoneTokens, parent);
					AddKeywords(ctx.zoneTokens, parent);
				}
			}
			if (auto* cell = player->parentCell) {
				ctx.cell = cell->GetFormID();
				AddFormTokens(ctx.zoneTokens, cell);
				if (cell->IsInterior()) {
					AddToken(ctx.zoneTokens, "interior");
				} else {
					AddToken(ctx.zoneTokens, "exterior");
					if (cell->UsesPlanetGravity()) {
						AddToken(ctx.zoneTokens, "planet");
					} else {
						AddToken(ctx.zoneTokens, "vacuum");
						AddToken(ctx.zoneTokens, "space");
					}
				}
			}
			if (auto* ship = player->GetSpaceship()) {
				ctx.ship = ship->GetFormID();
				AddToken(ctx.zoneTokens, "ship");
				AddFormTokens(ctx.zoneTokens, ship);
			}

			std::vector<std::string> suitIds;
			player->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object || !a_item.IsEquipped()) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				auto* armor = a_item.object->As<RE::TESObjectARMO>();
				if (!armor) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				AddFormTokens(ctx.suitTokens, armor);
				AddKeywords(ctx.suitTokens, armor);
				if (const auto* edid = armor->GetFormEditorID(); edid && *edid) {
					suitIds.emplace_back(Lower(edid));
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			std::sort(suitIds.begin(), suitIds.end());
			for (const auto& id : suitIds) {
				if (!ctx.suits.empty()) {
					ctx.suits += "|";
				}
				ctx.suits += id;
			}
			if (NeedleHits(ctx.suitTokens, "spacesuit") || NeedleHits(ctx.suitTokens, "space_suit")) {
				AddToken(ctx.suitTokens, "spacesuit");
			}
			if (NeedleHits(ctx.suitTokens, "boostpack") || NeedleHits(ctx.suitTokens, "boost_pack")) {
				AddToken(ctx.suitTokens, "boostpack");
			}
			return ctx;
		}

		[[nodiscard]] int Score(
			const Entry&   a_entry,
			bool           a_zone,
			bool           a_suit,
			bool           a_school,
			const Context& a_ctx)
		{
			if (a_entry.source == "suggested") {
				return -1;
			}
			if (a_entry.fusion && !Conduit::FusionUnlocked()) {
				return -1;
			}
			bool hit = false;
			int  score = 0;
			if (a_zone && !a_entry.autoZones.empty()) {
				if (!AnyHit(a_entry.autoZones, a_ctx.zoneTokens)) {
					return -1;
				}
				hit = true;
				score += 4;
			} else if (a_zone) {
				return -1;
			}
			if (a_suit && !a_entry.autoSuits.empty()) {
				if (!AnyHit(a_entry.autoSuits, a_ctx.suitTokens)) {
					return -1;
				}
				hit = true;
				score += 5;
			} else if (a_suit) {
				return -1;
			}
			if (a_school && !a_entry.autoSchools.empty()) {
				if (!AnyHit(a_entry.autoSchools, { a_ctx.school })) {
					return -1;
				}
				hit = true;
				score += 2;
			} else if (a_school) {
				return -1;
			}

			if (!hit) {
				return -1;
			}
			if (a_entry.source == "personal") {
				score += 10;
			}
			if (!a_school && !a_entry.autoSchools.empty() &&
			    AnyHit(a_entry.autoSchools, { a_ctx.school })) {
				score += 2;
			}
			if (a_entry.fusion) {
				score += 1;
			}
			return score;
		}

		bool ApplyBest(bool a_zone, bool a_suit, bool a_school, const Context& a_ctx)
		{
			const auto list = List(false, false);
			const Entry* best = nullptr;
			int          bestScore = -1;
			for (const auto& entry : list) {
				if (!entry.hasAutoLoad) {
					continue;
				}
				const auto score = Score(entry, a_zone, a_suit, a_school, a_ctx);
				if (score > bestScore) {
					bestScore = score;
					best = &entry;
				}
			}
			if (!best || best->id == g_applied) {
				return false;
			}

			const auto result = Apply(best->id, best->source == "personal");
			if (!result.ok) {
				if (Config::Get().Verbose()) {
					REX::DEBUG("[AutoLoad] {} failed: {}", best->id, result.error);
				}
				return false;
			}
			g_applied = best->id;
			Grid::ClearDirty();
			REX::INFO(
				"[AutoLoad] applied '{}' ({})",
				best->name.empty() ? best->id : best->name,
				a_suit ? "suit" : a_zone ? "zone" : "school");
			return true;
		}
	}

	void ResetAutoLoad()
	{
		g_last = {};
		g_have = false;
		g_cool = 0.0f;
		g_applied.clear();
	}

	void PollAutoLoad(float a_seconds)
	{
		const auto& cfg = Config::Get();
		if (!cfg.AutoLoadEnabled()) {
			return;
		}
		if (a_seconds > 0.0f && g_cool > 0.0f) {
			g_cool = std::max(0.0f, g_cool - a_seconds);
		}
		if (BlockingMenu()) {
			return;
		}

		const auto ctx = Sample();
		if (!g_have) {
			g_last = ctx;
			g_have = true;
			return;
		}

		const bool equippedOk = !cfg.AutoLoadRequireEquipped() || ctx.equipped;
		const bool zoneChanged =
			ctx.location != g_last.location ||
			ctx.cell != g_last.cell ||
			ctx.ship != g_last.ship;
		const bool suitChanged = ctx.suits != g_last.suits;
		const bool drew = ctx.equipped && !g_last.equipped;
		const bool schoolEdge = drew && !ctx.school.empty();

		g_last = ctx;

		if (!equippedOk || g_cool > 0.0f) {
			return;
		}

		bool did = false;
		if (cfg.AutoLoadOnSuit() && suitChanged) {
			did = ApplyBest(false, true, false, ctx);
		}
		if (!did && cfg.AutoLoadOnZone() && zoneChanged) {
			did = ApplyBest(true, false, false, ctx);
		}
		if (!did && cfg.AutoLoadOnSchoolAffinity() && schoolEdge && !Grid::IsDirty()) {
			did = ApplyBest(false, false, true, ctx);
		}
		if (did) {
			g_cool = std::max(0.5f, cfg.AutoLoadCooldown());
		}
	}
}
