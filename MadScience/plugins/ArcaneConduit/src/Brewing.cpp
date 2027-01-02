#include "Brewing.h"
#include "RE/B/BGSProjectile.h"
#include "RE/T/TESAmmo.h"
#include <format>
#include "Muzzle.h"
#include "Arc7Motion.h"
#include "Arc7Fuse.h"
#include "PlanetContext.h"
#include "ConduitClone.h"
#include "WorldRay.h"
#include "VisualFx.h"
#include "Targeting.h"
#include "RE/T/TESObjectWEAP.h"
#include "RE/B/BGSExplosion.h"

#include "Conduit.h"
#include "Essence.h"
#include "Overheat.h"
#include "Repair.h"
#include "Templates.h"
#include "VmBridge.h"

#include "DynamicForms.h"
#include "Magitech/Masters.h"
#include "Util/FormLookup.h"
#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/A/AlchemyItem.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSPerk.h"
#include "RE/B/BSContainer.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/EffectItem.h"
#include "RE/E/EffectSetting.h"
#include "RE/E/Events.h"
#include "RE/P/PerkRankData.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESFullName.h"
#include "RE/T/TESObjectMISC.h"
#include "RE/T/TESGlobal.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace ARC::Brewing
{
	namespace
	{
		namespace fs = std::filesystem;
		using json = nlohmann::json;

		constexpr std::size_t kTraitsPerReagent = 4;
		constexpr std::size_t kPicks = 4;  // two required, up to two more
		// CACO: an ingredient's traits are ordered by potency, strongest first.
		constexpr std::array<float, kTraitsPerReagent> kPositionPotency{ 1.0f, 0.85f, 0.75f, 0.65f };

		struct Trait
		{
			std::string          id;
			std::string          name;
			bool                 poison{ false };
			bool                 arcane{ false };
			bool                 mind{ false };
			bool                 overTime{ false };  // mag is a total, spread over dur
			bool                 available{ false };
			float                mag{ 0.0f };
			float                dur{ 0.0f };
			float                value{ 0.0f };
			RE::EffectSetting*   effect{ nullptr };  // engine effect, or the arcane display MGEF
		};

		struct Reagent
		{
			std::string                         edid;
			RE::TESBoundObject*                 form{ nullptr };
			std::string                         rarity;
			float                               quality{ 1.0f };
			std::array<int, kTraitsPerReagent>  traits{ -1, -1, -1, -1 };
			std::vector<std::pair<int, float>>  addiction;  // substance index, potency 0..1
			bool                                available{ false };
		};

		// A habit-forming substance class (stimulant, sedative, ...). Every
		// reagent has at least one: nothing is entirely non-addictive.
		struct Substance
		{
			std::string id;
			std::string name;
			std::string withdrawal;   // regen | delay | max | overcast
			float       severity{ 1.0f };
		};

		// Per-substance dependence state (saved per save).
		struct Habit
		{
			float dependence{ 0.0f };  // 0 = not addicted, 1 = fully
			float tolerance{ 0.0f };   // weakens arcane effects of this substance
			float satisfied{ 0.0f };   // seconds left before withdrawal starts
			float stageTime{ 0.0f };
			int   stage{ 0 };          // 0 none, 1..3 withdrawal
		};

		struct Effect
		{
			int   trait{ -1 };
			float mag{ 0.0f };
			float dur{ 0.0f };
		};

		struct Recipe
		{
			bool                               poison{ false };
			std::string                        name;
			std::vector<Effect>                effects;
			std::vector<std::pair<int, float>> habits;  // substance index, potency (scaled by strength)

			[[nodiscard]] std::string Key() const
			{
				std::string k = poison ? "X" : "P";
				for (const auto& e : effects) {
					k += std::format("|{}:{:.1f}:{:.0f}", e.trait, e.mag, e.dur);
				}
				for (const auto& [s, p] : habits) {
					k += std::format("|h{}:{:.2f}", s, p);
				}
				return k;
			}
		};

		struct Slot
		{
			RE::AlchemyItem*      item{ nullptr };
			std::string           edid;
			std::optional<Recipe> recipe;
			std::uint64_t         stamp{ 0 };  // brew order, for least-recently-brewed reuse
			bool                  dynamic{ false };  // runtime copy (SFCF::DynamicForms), not a plugin slot
		};

		// Timed arcane effect. For over-time traits mag is the per-second rate.
		struct Buff
		{
			int   trait{ -1 };
			float mag{ 0.0f };
			float left{ 0.0f };
		};

		struct Settings
		{
			float skillScale{ 0.10f };
			float perkScale{ 0.10f };
			float rankScale{ 0.10f };
			float mindScale{ 0.15f };
			int   maxEffects{ 3 };
			int   mixerEffects{ 4 };
			float toxMax{ 100.0f };      // full toxicity
			float toxPerValue{ 0.5f };   // toxicity per point of trait value (scaled by strength)
			float toxHalfLife{ 120.0f }; // seconds for toxicity to halve
			float toxResistPerRank{ 0.25f }; // toxicity cut per poison-resist perk rank
			float toxWarn{ 0.75f };      // fraction of max that warns on the HUD
			int   purifyMinRank{ 2 };    // skill rank that unlocks the Purify toggle
			float purifyCost{ 0.15f };   // strength lost when purifying
			int   revealPerRank{ 1 };    // traits revealed per harvest-perk rank
			float addictionScale{ 1.0f };    // chance multiplier
			float satisfySeconds{ 900.0f };  // a dose holds off withdrawal this long (x 0.5+potency)
			float stageSeconds{ 600.0f };    // time per withdrawal stage
			float recoverSeconds{ 900.0f };  // time at the last stage that sheds half the dependence
			float toleranceGain{ 0.15f };    // per drink, x potency
			float toleranceHalfLife{ 1800.0f };
			float toleranceMax{ 0.6f };
			float defaultHabit{ 0.03f };     // reagents with no listed substance
		};

		struct PerkSet
		{
			std::vector<std::string> skill;
			std::vector<std::string> potion;
			std::vector<std::string> poison;
			std::vector<std::string> mixer;
			std::vector<std::string> mind;
			std::vector<std::string> harvest;
			std::vector<std::string> resist;
			int                      mixerMinRank{ 1 };
		};

		bool                                  g_loaded{ false };
		bool                                  g_laoa{ false };
		std::vector<Trait>                    g_traits;
		std::unordered_map<std::string, int>  g_traitIndex;
		std::vector<Reagent>                  g_reagents;
		std::vector<Slot>                     g_potions;
		std::vector<Slot>                     g_poisons;
		RE::EffectSetting*                    g_null{ nullptr };
		std::set<std::string>                 g_known;  // "edid#k"
		std::array<int, kPicks>               g_picks{ -1, -1, -1, -1 };
		std::vector<int>                      g_owned;  // reagent indices the player holds
		std::unordered_map<std::uint32_t, int> g_ownedCount;
		float                                 g_toxicity{ 0.0f };
		std::vector<Buff>                     g_buffs;
		std::uint64_t                         g_stamp{ 0 };
		Settings                              g_settings;
		PerkSet                               g_perks;
		std::set<std::string>                 g_failed;  // "edidA|edidB", sorted
		bool                                  g_purify{ false };
		std::vector<Substance>                g_substances;
		std::unordered_map<std::string, int>  g_substanceIndex;
		std::vector<Habit>                    g_habits;  // parallel to g_substances
		RE::TESForm*                          g_addictionCure{ nullptr };  // vanilla Aid_Addichrone

		[[nodiscard]] float Roll()
		{
			static std::uint64_t state = 0x9E3779B97F4A7C15ull ^ static_cast<std::uint64_t>(::GetTickCount64());
			state ^= state << 13;
			state ^= state >> 7;
			state ^= state << 17;
			return static_cast<float>(state % 1000000ull) / 1000000.0f;
		}

		// Withdrawal penalty of one kind across all substances: sum of
		// stage x severity for every habit in withdrawal of that kind.
		[[nodiscard]] float Withdrawal(std::string_view a_kind)
		{
			float total = 0.0f;
			for (std::size_t i = 0; i < g_substances.size() && i < g_habits.size(); ++i) {
				if (g_habits[i].stage > 0 && g_substances[i].withdrawal == a_kind) {
					total += static_cast<float>(g_habits[i].stage) * g_substances[i].severity;
				}
			}
			return total;
		}

		[[nodiscard]] std::string PairKey(int a_a, int a_b)
		{
			const auto& x = g_reagents[a_a].edid;
			const auto& y = g_reagents[a_b].edid;
			return x < y ? x + "|" + y : y + "|" + x;
		}

		[[nodiscard]] fs::path GameRoot()
		{
			wchar_t    path[MAX_PATH]{};
			const auto n = ::GetModuleFileNameW(nullptr, path, MAX_PATH);
			if (n == 0 || n >= MAX_PATH) {
				return {};
			}
			return fs::path(std::wstring(path, n)).parent_path();
		}

		[[nodiscard]] fs::path CatalogPath()
		{
			return GameRoot() / "Data" / "SFSE" / "Plugins" / "ArcaneConduit" / "Brewing.json";
		}

		[[nodiscard]] RE::Actor* Player()
		{
			return RE::PlayerCharacter::GetSingleton();
		}

		[[nodiscard]] std::vector<std::string> Strings(const json& a_node)
		{
			std::vector<std::string> out;
			if (a_node.is_array()) {
				for (const auto& v : a_node) {
					if (v.is_string()) {
						out.push_back(v.get<std::string>());
					}
				}
			}
			return out;
		}

		[[nodiscard]] std::string NameOf(RE::TESForm* a_form)
		{
			if (!a_form) {
				return {};
			}
			// Reagents are MISC items (LAoA parts, Arcane Conduit materials).
			if (auto* misc = a_form->As<RE::TESObjectMISC>()) {
				const RE::TESFullName& full = *misc;
				if (const char* n = full.GetFullName(); n && n[0] != '\0') {
					return n;
				}
			}
			const char* id = a_form->GetFormEditorID();
			return id ? id : "";
		}

		// Sum of ranks of the player's perks whose EditorID is in a_names.
		[[nodiscard]] int PerkRank(const std::vector<std::string>& a_names)
		{
			auto* player = Player();
			if (a_names.empty() || !player || !player->perks || !player->perks->perkRanks) {
				return 0;
			}
			int rank = 0;
			for (const auto& entry : *player->perks->perkRanks) {
				if (!entry.perk) {
					continue;
				}
				const char* id = entry.perk->GetFormEditorID();
				if (!id) {
					continue;
				}
				if (std::find(a_names.begin(), a_names.end(), std::string_view{ id }) != a_names.end()) {
					rank += std::max(1, static_cast<int>(entry.currentRank));
				}
			}
			return rank;
		}

		// Vanilla skills are separate perks; use the best one, not the sum.
		// Brewing skill = the better of the listed skills (LAoA Alchemy or
		// vanilla Medicine; Medicine alone without LAoA). Not a sum.
		[[nodiscard]] int SkillRank()
		{
			int best = 0;
			for (const auto& s : g_perks.skill) {
				best = std::max(best, PerkRank({ s }));
			}
			return best;
		}

		[[nodiscard]] int MaxEffects()
		{
			return PerkRank(g_perks.mixer) >= g_perks.mixerMinRank ? g_settings.mixerEffects : g_settings.maxEffects;
		}

		[[nodiscard]] bool PurifyAllowed()
		{
			return SkillRank() >= g_settings.purifyMinRank;
		}

		// Harvest skill (Botany, or LAoA's Herbalist) reveals traits outright,
		// first ones first, instead of a separate Experimenter-style perk.
		[[nodiscard]] int RevealCount()
		{
			return std::min<int>(static_cast<int>(kTraitsPerReagent), PerkRank(g_perks.harvest) * g_settings.revealPerRank);
		}

		[[nodiscard]] bool Known(int a_reagent, std::size_t a_k)
		{
			return static_cast<int>(a_k) < RevealCount() ||
			       g_known.contains(std::format("{}#{}", g_reagents[a_reagent].edid, a_k));
		}

		// A shared trait is shown in the preview if any picked reagent that
		// carries it has it discovered.
		[[nodiscard]] bool KnownInPicks(int a_trait)
		{
			for (const int p : g_picks) {
				if (p < 0) {
					continue;
				}
				for (std::size_t k = 0; k < kTraitsPerReagent; ++k) {
					if (g_reagents[p].traits[k] == a_trait && Known(p, k)) {
						return true;
					}
				}
			}
			return false;
		}

		void RefreshOwned()
		{
			g_ownedCount.clear();
			g_owned.clear();
			auto* player = Player();
			if (!player) {
				return;
			}
			std::unordered_map<std::uint32_t, int> want;
			for (std::size_t i = 0; i < g_reagents.size(); ++i) {
				if (g_reagents[i].available && g_reagents[i].form) {
					want.emplace(g_reagents[i].form->GetFormID(), static_cast<int>(i));
				}
			}
			player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				const auto id = a_item.object->GetFormID();
				if (want.contains(id)) {
					int n = 0;
					for (const auto& stack : a_item.stacks) {
						n += static_cast<int>(stack.count);
					}
					g_ownedCount[id] += n;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			for (std::size_t i = 0; i < g_reagents.size(); ++i) {
				const auto& r = g_reagents[i];
				if (r.available && r.form && g_ownedCount[r.form->GetFormID()] > 0) {
					g_owned.push_back(static_cast<int>(i));
				}
			}
			std::sort(g_owned.begin(), g_owned.end(), [](int a, int b) {
				return NameOf(g_reagents[a].form) < NameOf(g_reagents[b].form);
			});
		}

		[[nodiscard]] int Owned(int a_reagent)
		{
			if (a_reagent < 0 || a_reagent >= static_cast<int>(g_reagents.size()) || !g_reagents[a_reagent].form) {
				return 0;
			}
			const auto it = g_ownedCount.find(g_reagents[a_reagent].form->GetFormID());
			return it == g_ownedCount.end() ? 0 : it->second;
		}

		// Skyrim rules: a trait goes in when two or more picked reagents carry it.
		[[nodiscard]] std::optional<Recipe> Mix(std::string& a_problem)
		{
			std::vector<int> picks;
			for (const int p : g_picks) {
				if (p >= 0 && std::find(picks.begin(), picks.end(), p) == picks.end()) {
					picks.push_back(p);
				}
			}
			if (picks.size() < 2) {
				a_problem = "Pick at least two different reagents.";
				return std::nullopt;
			}

			// Per trait: how many picks carry it, and their mean potency.
			// Potency = reagent rarity x position (CACO: an ingredient's first
			// trait is its strongest).
			std::unordered_map<int, int>   carried;
			std::unordered_map<int, float> potency;
			float                          quality = 0.0f;
			for (const int p : picks) {
				const auto& r = g_reagents[p];
				quality += r.quality;
				for (std::size_t k = 0; k < kTraitsPerReagent; ++k) {
					const int t = r.traits[k];
					if (t >= 0 && g_traits[t].available) {
						++carried[t];
						potency[t] += r.quality * kPositionPotency[k];
					}
				}
			}
			quality /= static_cast<float>(picks.size());
			for (auto& [t, sum] : potency) {
				sum /= static_cast<float>(carried[t]);
			}

			const float skill = 1.0f + g_settings.skillScale * static_cast<float>(SkillRank());
			const float potionPerk = 1.0f + g_settings.perkScale * static_cast<float>(PerkRank(g_perks.potion));
			const float poisonPerk = 1.0f + g_settings.perkScale * static_cast<float>(PerkRank(g_perks.poison));
			const float mindPerk = 1.0f + g_settings.mindScale * static_cast<float>(PerkRank(g_perks.mind));
			const float rank = 1.0f + g_settings.rankScale * static_cast<float>(std::max(1u, Conduit::Rank()) - 1u);

			Recipe recipe;
			for (const auto& [t, n] : carried) {
				if (n < 2) {
					continue;
				}
				const auto& tr = g_traits[t];
				const float q = potency[t];
				float mag = tr.mag * q * skill * (tr.poison ? poisonPerk : potionPerk);
				if (tr.mind) {
					mag *= mindPerk;
				}
				if (tr.arcane) {
					mag *= rank;
				}
				// Over-time effects keep their duration so a stronger brew
				// restores faster; timed buffs last longer instead.
				recipe.effects.push_back({ t, mag, tr.overTime ? tr.dur : tr.dur * q * skill });
			}
			if (recipe.effects.empty()) {
				// Remember the failed pairs so the list can dim them (Skyrim).
				for (std::size_t i = 0; i < picks.size(); ++i) {
					for (std::size_t j = i + 1; j < picks.size(); ++j) {
						g_failed.insert(PairKey(picks[i], picks[j]));
					}
				}
				a_problem = "These reagents share no trait. Nothing would brew.";
				return std::nullopt;
			}

			std::sort(recipe.effects.begin(), recipe.effects.end(), [](const Effect& a, const Effect& b) {
				const float va = g_traits[a.trait].value * (g_traits[a.trait].mag > 0 ? a.mag / g_traits[a.trait].mag : 1.0f);
				const float vb = g_traits[b.trait].value * (g_traits[b.trait].mag > 0 ? b.mag / g_traits[b.trait].mag : 1.0f);
				return va != vb ? va > vb : a.trait < b.trait;
			});
			const auto cap = static_cast<std::size_t>(std::max(1, MaxEffects()));
			if (recipe.effects.size() > cap) {
				recipe.effects.resize(cap);
			}

			const auto& top = g_traits[recipe.effects.front().trait];
			recipe.poison = top.poison;

			// Addiction comes from what it is made of: the mean substance
			// potency of the picked reagents, scaled by how strong the brew
			// is. A stronger dose of the same thing hooks harder.
			{
				std::unordered_map<int, float> sum;
				for (const int p : picks) {
					for (const auto& [s, pot] : g_reagents[p].addiction) {
						sum[s] += pot;
					}
				}
				const float dose = std::clamp(quality * skill, 0.5f, 2.0f);
				for (const auto& [s, total] : sum) {
					const float pot = std::min(1.0f, total / static_cast<float>(picks.size()) * dose);
					if (pot > 0.001f) {
						recipe.habits.emplace_back(s, pot);
					}
				}
				std::sort(recipe.habits.begin(), recipe.habits.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
			}

			// Purify (improves on Skyrim's Purity perk): optional, unlocked by
			// skill rank, strips the opposite kind at a strength cost, and the
			// preview shows the real result.
			if (g_purify && PurifyAllowed()) {
				std::erase_if(recipe.effects, [&](const Effect& e) { return g_traits[e.trait].poison != recipe.poison; });
				for (auto& e : recipe.effects) {
					e.mag *= 1.0f - g_settings.purifyCost;
				}
			}

			// CACO naming: 1 effect Potion/Poison, 2 Draught/Venom, 3+ Elixir/Toxin,
			// plus a strength grade so stacks sort strongest last.
			const float strength = quality * skill;
			const char* grade = strength >= 1.8f ? "V" : strength >= 1.5f ? "IV" : strength >= 1.3f ? "III" : strength >= 1.1f ? "II" : "I";
			const auto  n = recipe.effects.size();
			const char* noun = n >= 3 ? (recipe.poison ? "Toxin" : "Elixir")
			                 : n == 2 ? (recipe.poison ? "Venom" : "Draught")
			                          : (recipe.poison ? "Poison" : "Potion");
			recipe.name = std::format("{} of {} {}", noun, top.name, grade);
			return recipe;
		}

		// Potion toxicity a drink adds: every effect counts, scaled by how
		// far the brew's strength is above the trait's base.
		[[nodiscard]] float ToxicityOf(const Recipe& a_recipe)
		{
			float value = 0.0f;
			for (const auto& e : a_recipe.effects) {
				const auto& t = g_traits[e.trait];
				value += t.value * (t.mag > 0.0f ? e.mag / t.mag : 1.0f);
			}
			return value * g_settings.toxPerValue;
		}

		[[nodiscard]] std::string Describe(const Effect& a_effect)
		{
			const auto& t = g_traits[a_effect.trait];
			std::string s = t.name;
			if (t.mag > 0.0f) {
				s += t.mag < 1.0f ? std::format(" {:.0f}%", a_effect.mag * 100.0f) : std::format(" {:.0f}", a_effect.mag);
			}
			if (t.dur > 0.0f) {
				s += std::format(" {} {:.0f}s", t.overTime ? "over" : "for", a_effect.dur);
			}
			if (t.poison) {
				s += " (harmful)";
			}
			return s;
		}

		// Writes name and effects into the slot's ALCH. Unused effect entries
		// point at the hidden null MGEF with zero magnitude.
		void Apply(Slot& a_slot)
		{
			auto* item = a_slot.item;
			if (!item) {
				return;
			}
			const bool poison = std::find_if(g_poisons.begin(), g_poisons.end(),
									[&](const Slot& s) { return &s == &a_slot; }) != g_poisons.end();
			const std::string name = a_slot.recipe ? a_slot.recipe->name : (poison ? "Unbrewed Venom" : "Unbrewed Draught");
			item->fullName = std::string_view{ name };
			// CACO: weight follows effect count (0.3 / 0.4 / 0.5).
			const auto effects = a_slot.recipe ? a_slot.recipe->effects.size() : 1;
			static_cast<RE::TESWeightForm&>(*item).weight = effects >= 3 ? 0.5f : effects == 2 ? 0.4f : 0.3f;

			auto& list = item->listOfEffects;
			for (std::uint32_t i = 0; i < list.size(); ++i) {
				RE::EffectItem* e = list[i];
				if (!e) {
					continue;
				}
				e->magGlobal = nullptr;
				e->areaGlobal = nullptr;
				e->durationGlobal = nullptr;
				e->data.area = 0.0f;
				if (a_slot.recipe && i < a_slot.recipe->effects.size()) {
					const auto& fx = a_slot.recipe->effects[i];
					e->effectSetting = g_traits[fx.trait].effect;
					const auto& tr = g_traits[fx.trait];
					// Engine value modifiers with a duration apply magnitude per
					// second, so an over-time total becomes a per-second rate.
					float mag = fx.mag;
					if (!tr.arcane && tr.overTime && fx.dur >= 1.0f) {
						mag = fx.mag / fx.dur;
					}
					e->data.magnitude = std::round(mag * 100.0f) / 100.0f;
					e->data.duration = static_cast<std::int32_t>(std::lround(fx.dur));
				} else {
					e->effectSetting = g_null;
					e->data.magnitude = 0.0f;
					e->data.duration = 0;
				}
			}
		}

		[[nodiscard]] Slot* PickSlot(std::vector<Slot>& a_slots, const Recipe& a_recipe)
		{
			const auto key = a_recipe.Key();
			for (auto& s : a_slots) {
				if (s.item && s.recipe && s.recipe->Key() == key) {
					return &s;
				}
			}
			for (auto& s : a_slots) {
				if (s.item && !s.recipe && !SFCF::DynamicForms::BrewingAlways()) {
					return &s;
				}
			}
			// Plugin slots used up: a new runtime copy per recipe, so stored
			// copies of older brews keep their effects.
			if (SFCF::DynamicForms::Available()) {
				RE::TESForm* base = nullptr;
				for (const auto& s : a_slots) {
					if (s.item && !s.dynamic) {
						base = s.item;
						break;
					}
				}
				auto* form = base ? SFCF::DynamicForms::Create("Brewing", base) : nullptr;
				if (auto* item = form ? form->As<RE::AlchemyItem>() : nullptr) {
					Slot s;
					s.item = item;
					s.edid = std::format("dyn:{:08X}", static_cast<std::uint32_t>(item->GetFormID()));
					s.dynamic = true;
					a_slots.push_back(std::move(s));
					return &a_slots.back();
				}
				if (form) {
					(void)SFCF::DynamicForms::Dispose(form);
				}
				REX::WARN("[Brewing] dynamic potion copy failed; falling back to slot reuse.");
			}
			// All used: least recently brewed slot the player no longer carries.
			// Copies stored in containers would change too; the log says so.
			Slot* best = nullptr;
			for (auto& s : a_slots) {
				if (!s.item || s.dynamic) {
					continue;
				}
				int carried = 0;
				Player()->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
					if (a_item.object == s.item) {
						for (const auto& stack : a_item.stacks) {
							carried += static_cast<int>(stack.count);
						}
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
				if (carried == 0 && (!best || s.stamp < best->stamp)) {
					best = &s;
				}
			}
			if (best) {
				REX::WARN("[Brewing] all slots used; reusing {} (copies stored elsewhere change to the new brew)", best->edid);
			}
			return best;
		}

		void Remove(RE::Actor* a_actor, RE::TESBoundObject* a_object, int a_count)
		{
			if (!a_actor || !a_object || a_count <= 0) {
				return;
			}
			std::uint32_t         handle = 0;
			RE::RemoveItemRequest req;
			req.object = a_object;
			req.count = a_count;
			req.reason = RE::ITEM_TRANSFER_REASON::kScriptRemoveItem;
			a_actor->RemoveItem(handle, req);
		}

		void Give(RE::Actor* a_actor, RE::TESBoundObject* a_object, int a_count)
		{
			if (!a_actor || !a_object || a_count <= 0) {
				return;
			}
			a_actor->AddObjectToContainer(
				a_object,
				RE::BSTSmartPointer<RE::ExtraDataList>{},
				a_count,
				nullptr,
				RE::ITEM_TRANSFER_REASON::kNone);
		}

		// One step of an over-time arcane effect: a_amount of its total.
		void Tick(const std::string& a_id, float a_amount, float a_remaining = 0.0f)
		{
			auto* player = Player();
			if (!player || a_amount <= 0.0f) {
				return;
			}
			if (a_id == "RestoreEssence") {
				Essence::RefillActive(player, a_amount);
			} else if (a_id == "VentHeat") {
				Overheat::Vent(a_amount);
			} else if (a_id == "HeatSurge") {
				(void)Overheat::AddHeat(a_amount);
			} else if (a_id == "BurnOxygen") {
				Essence::DrainOxygen(player, a_amount / 100.0f);
			} else if (a_id == "StabilizeCorruption") {
				// Refresh against remaining buff time, not its original duration.
				// Also reconstructs the protection after Repair clears on load.
				Repair::Stabilize(player, a_remaining);
				(void)Repair::Purge(player, a_amount);
			}
		}

		// One dose of each substance in the brew: relief from withdrawal, a
		// chance to deepen dependence (higher when already dependent), and
		// tolerance.
		void Dose(const Recipe& a_recipe)
		{
			for (const auto& [s, pot] : a_recipe.habits) {
				if (s < 0 || s >= static_cast<int>(g_habits.size())) {
					continue;
				}
				auto&       h = g_habits[s];
				const auto& sub = g_substances[s];
				h.satisfied = std::max(h.satisfied, g_settings.satisfySeconds * (0.5f + pot));
				if (h.stage > 0) {
					(void)VmBridge::NotifyHud(std::format("The {} craving eases", sub.name).c_str());
				}
				h.stage = 0;
				h.stageTime = 0.0f;
				h.tolerance = std::min(g_settings.toleranceMax, h.tolerance + pot * g_settings.toleranceGain);

				const float chance = std::clamp(pot * g_settings.addictionScale * (1.0f + h.dependence), 0.0f, 0.95f);
				if (Roll() < chance) {
					const bool first = h.dependence <= 0.0f;
					h.dependence = std::min(1.0f, h.dependence + 0.2f + 0.3f * pot);
					if (first) {
						(void)VmBridge::NotifyHud(std::format("You have become dependent on {}", sub.name).c_str());
					}
					REX::INFO("[Brewing] dependence on {} now {:.0f}% (chance was {:.0f}%)", sub.id, h.dependence * 100.0f, chance * 100.0f);
				}
			}
		}

		void Drink(const Recipe& a_recipe)
		{
			auto* player = Player();
			if (!player) {
				return;
			}
			// Toxicity builds with every drink (Chasing the Dragon style).
			// Poison resistance perks (Snakeblood) cut what each drink adds.
			// At or above max you are overdosed: Essence stops refilling until
			// toxicity falls back under max (RegenMult), and a drink taken while
			// overdosed loses its arcane part. The engine has already applied
			// the potion's own effects by now.
			// Tolerance is read before this dose raises it.
			float tolerance = 0.0f;
			for (const auto& [s, pot] : a_recipe.habits) {
				tolerance = std::max(tolerance, g_habits[s].tolerance);
			}
			Dose(a_recipe);

			const float before = g_toxicity;
			const float resist = std::clamp(g_settings.toxResistPerRank * static_cast<float>(PerkRank(g_perks.resist)), 0.0f, 0.9f);
			g_toxicity = std::min(g_settings.toxMax * 1.5f, g_toxicity + ToxicityOf(a_recipe) * (1.0f - resist));
			if (before >= g_settings.toxMax) {
				(void)VmBridge::NotifyHud("Overdosed: the brew does nothing arcane and your Essence will not refill");
				REX::INFO("[Brewing] overdose on '{}' (toxicity {:.0f})", a_recipe.name, g_toxicity);
				return;
			}
			if (g_toxicity >= g_settings.toxMax) {
				(void)VmBridge::NotifyHud("Overdosed: Essence will not refill until toxicity drops");
			}
			if (g_toxicity >= g_settings.toxMax * g_settings.toxWarn) {
				(void)VmBridge::NotifyHud(std::format("Potion toxicity {:.0f}%", 100.0f * g_toxicity / g_settings.toxMax).c_str());
			}
			for (auto e : a_recipe.effects) {
				const auto& t = g_traits[e.trait];
				if (!t.arcane) {
					continue;
				}
				// Tolerance: the more used to it you are, the less it does.
				if (!t.poison) {
					e.mag *= 1.0f - tolerance;
				}
				if (t.id == "StabilizeCorruption" && e.mag > 0.0f) {
					Repair::Stabilize(player, e.dur);
				}
				if (!t.overTime || e.dur >= 1.0f) {
					// CACO: the same effect does not stack. A new drink replaces
					// the running one, keeping whichever is stronger.
					const float rate = t.overTime ? e.mag / e.dur : e.mag;
					const auto  it = std::find_if(g_buffs.begin(), g_buffs.end(), [&](const Buff& b) { return b.trait == e.trait; });
					if (it != g_buffs.end()) {
						it->mag = std::max(it->mag, rate);
						it->left = std::max(it->left, e.dur);
						continue;
					}
					if (e.dur > 0.0f) {
						g_buffs.push_back({ e.trait, rate, e.dur });  // over-time ones tick in Update
					}
				} else {
					Tick(t.id, e.mag);  // over-time with no duration: all at once
				}
			}
			REX::INFO("[Brewing] drank '{}', toxicity {:.0f}/{:.0f}", a_recipe.name, g_toxicity, g_settings.toxMax);
		}

		void OnEquip(std::uint32_t a_formID)
		{
			// Vanilla Addichrone cures every dependence (tolerance stays).
			if (g_addictionCure && g_addictionCure->GetFormID() == a_formID) {
				bool any = false;
				for (auto& h : g_habits) {
					any = any || h.dependence > 0.0f;
					h.dependence = 0.0f;
					h.stage = 0;
					h.stageTime = 0.0f;
				}
				if (any) {
					(void)VmBridge::NotifyHud("Addichrone: your brew dependencies are gone");
				}
				return;
			}
			for (auto& s : g_potions) {
				if (s.item && s.item->GetFormID() == a_formID && s.recipe) {
					Drink(*s.recipe);
					return;
				}
			}
			for (auto& s : g_poisons) {
				if (s.item && s.item->GetFormID() == a_formID && s.recipe) {
					// Weapon coatings are applied, not drunk (step 3, not built yet).
					REX::INFO("[Brewing] '{}' is a weapon coating; drinking it does nothing here", s.recipe->name);
					return;
				}
			}
		}

		class EquipSink final : public RE::BSTEventSink<RE::TESEquipEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESEquipEvent& a_event,
				RE::BSTEventSource<RE::TESEquipEvent>*) override
			{
				auto* actor = a_event.actor.get();
				if (!g_loaded || !a_event.equipped || !actor || !actor->IsPlayerRef()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const auto id = a_event.baseObject;
				if (SFCF::MainThread::Available()) {
					SFCF::MainThread::Post([id]() { OnEquip(id); });
				} else {
					OnEquip(id);
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		EquipSink g_equipSink;

		// ---- sidecar -------------------------------------------------------

		[[nodiscard]] json RecipeJson(const Recipe& a_recipe)
		{
			json fx = json::array();
			for (const auto& e : a_recipe.effects) {
				fx.push_back({ g_traits[e.trait].id, e.mag, e.dur });
			}
			json habits = json::array();
			for (const auto& [s, pot] : a_recipe.habits) {
				habits.push_back({ g_substances[s].id, pot });
			}
			return { { "poison", a_recipe.poison }, { "name", a_recipe.name }, { "effects", fx }, { "habits", habits } };
		}

		[[nodiscard]] std::optional<Recipe> RecipeFrom(const json& a_node)
		{
			if (!a_node.is_object() || !a_node.contains("effects")) {
				return std::nullopt;
			}
			Recipe r;
			r.poison = a_node.value("poison", false);
			r.name = a_node.value("name", std::string{});
			for (const auto& fx : a_node["effects"]) {
				if (!fx.is_array() || fx.size() < 3 || !fx[0].is_string()) {
					continue;
				}
				const auto it = g_traitIndex.find(fx[0].get<std::string>());
				if (it == g_traitIndex.end() || !g_traits[it->second].available) {
					continue;
				}
				r.effects.push_back({ it->second, fx[1].get<float>(), fx[2].get<float>() });
			}
			if (r.effects.empty()) {
				return std::nullopt;
			}
			for (const auto& h : a_node.value("habits", json::array())) {
				if (h.is_array() && h.size() >= 2 && h[0].is_string()) {
					const auto it = g_substanceIndex.find(h[0].get<std::string>());
					if (it != g_substanceIndex.end()) {
						r.habits.emplace_back(it->second, h[1].get<float>());
					}
				}
			}
			return r;
		}

		[[nodiscard]] json StateJson()
		{
			json doc;
			for (const auto* slots : { &g_potions, &g_poisons }) {
				json arr = json::object();
				for (const auto& s : *slots) {
					if (s.recipe && !s.dynamic) {  // dynamic ones live in the DynamicForms payload
						arr[s.edid] = RecipeJson(*s.recipe);
						arr[s.edid]["stamp"] = s.stamp;
					}
				}
				doc[slots == &g_potions ? "potion" : "poison"] = arr;
			}
			doc["known"] = std::vector<std::string>(g_known.begin(), g_known.end());
			doc["failed"] = std::vector<std::string>(g_failed.begin(), g_failed.end());
			json habits = json::object();
			for (std::size_t i = 0; i < g_substances.size() && i < g_habits.size(); ++i) {
				const auto& h = g_habits[i];
				habits[g_substances[i].id] = { h.dependence, h.tolerance, h.satisfied, h.stageTime, h.stage };
			}
			doc["habits"] = habits;
			doc["toxicity"] = g_toxicity;
			json buffs = json::array();
			for (const auto& b : g_buffs) {
				buffs.push_back({ g_traits[b.trait].id, b.mag, b.left });
			}
			doc["buffs"] = buffs;
			doc["stamp"] = g_stamp;
			return doc;
		}

		void WriteFile(const fs::path& a_path, const json& a_doc)
		{
			if (a_path.empty()) {
				return;
			}
			std::error_code ec;
			fs::create_directories(a_path.parent_path(), ec);
			const auto tmp = a_path.string() + ".tmp";
			{
				std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
				if (!out) {
					REX::WARN("[Brewing] cannot write {}", a_path.string());
					return;
				}
				out << a_doc.dump(1);
			}
			fs::rename(tmp, a_path, ec);
			if (ec) {
				REX::WARN("[Brewing] cannot replace {}: {}", a_path.string(), ec.message());
			}
		}

		[[nodiscard]] fs::path LivePath()
		{
			const auto dir = Templates::CharacterFolder();
			return dir.empty() ? fs::path{} : dir / "brewing_live.json";
		}

		[[nodiscard]] fs::path SnapshotPath()
		{
			const auto dir = Templates::CharacterFolder();
			const auto stem = Templates::CurrentSaveName();
			return dir.empty() || stem.empty() ? fs::path{} : dir / (stem + ".brewing.json");
		}

		// ---- catalog entries ----------------------------------------------
		// One entry at a time, so the base file, the drop-in files and the
		// Register* calls all go through the same code. An entry whose id
		// already exists replaces it in place: indices held by picks, buffs
		// and recipes stay valid.

		json g_arcaneMgef = json::object();  // slots.arcane_mgef: trait id -> display MGEF
		json g_rarity = json::object();      // rarity name -> quality
		json g_registered = json::object();  // what Register* added (RegisteredPath)

		int UpsertSubstance(const std::string& a_id, const json& a_def)
		{
			if (a_id.empty() || !a_def.is_object()) {
				return -1;  // "_doc" notes
			}
			Substance sub;
			sub.id = a_id;
			sub.name = a_def.value("name", a_id);
			sub.withdrawal = a_def.value("withdrawal", std::string{ "regen" });
			sub.severity = a_def.value("severity", 1.0f);
			if (const auto it = g_substanceIndex.find(a_id); it != g_substanceIndex.end()) {
				g_substances[it->second] = std::move(sub);
				return it->second;
			}
			const auto index = static_cast<int>(g_substances.size());
			g_substanceIndex[a_id] = index;
			g_substances.push_back(std::move(sub));
			g_habits.resize(g_substances.size());
			return index;
		}

		int UpsertTrait(const std::string& a_id, const json& a_def)
		{
			if (a_id.empty() || !a_def.is_object()) {
				return -1;
			}
			Trait tr;
			tr.id = a_id;
			tr.name = a_def.value("name", a_id);
			tr.poison = a_def.value("kind", std::string{ "potion" }) == "poison";
			tr.arcane = a_def.value("arcane", false);
			tr.mind = a_def.value("mind", false);
			tr.overTime = a_def.value("over_time", false);
			tr.mag = a_def.value("mag", 0.0f);
			tr.dur = a_def.value("dur", 0.0f);
			tr.value = a_def.value("value", 10.0f);
			const auto needs = a_def.value("requires", std::string{});
			if (needs.empty() || Magitech::PluginLoaded(needs)) {
				const auto edid = tr.arcane ? g_arcaneMgef.value(a_id, std::string{}) : a_def.value("mgef", std::string{});
				tr.effect = edid.empty() ? nullptr : SFCF::Forms::ByEditorID<RE::EffectSetting>(edid);
				tr.available = tr.effect != nullptr;
				if (!tr.available) {
					REX::WARN("[Brewing] trait {}: effect '{}' not found", a_id, edid);
				}
			}
			if (const auto it = g_traitIndex.find(a_id); it != g_traitIndex.end()) {
				g_traits[it->second] = std::move(tr);
				return it->second;
			}
			const auto index = static_cast<int>(g_traits.size());
			g_traitIndex[a_id] = index;
			g_traits.push_back(std::move(tr));
			return index;
		}

		int UpsertReagent(const json& a_def)
		{
			if (!a_def.is_object()) {
				return -1;
			}
			Reagent rg;
			rg.edid = a_def.value("edid", std::string{});
			if (rg.edid.empty()) {
				return -1;
			}
			rg.rarity = a_def.value("rarity", std::string{ "Common" });
			rg.quality = g_rarity.value(rg.rarity, 1.0f);
			const auto needs = a_def.value("requires", std::string{});
			if (needs.empty() || Magitech::PluginLoaded(needs)) {
				// As<TESBoundObject>() matches only that exact form type, so a
				// MISC never passed (0 reagents in game, 2026-12-07). Reagents
				// are MISC items; resources (IRES) cannot be carried.
				if (auto* misc = SFCF::Forms::ByEditorID<RE::TESObjectMISC>(rg.edid)) {
					rg.form = misc;
				} else if (SFCF::Forms::ByEditorID(rg.edid)) {
					REX::WARN("[Brewing] reagent {} is not a MISC item; skipped", rg.edid);
				}
			}
			std::size_t k = 0;
			for (const auto& t : Strings(a_def.value("traits", json::array()))) {
				if (k >= kTraitsPerReagent) {
					break;
				}
				const auto it = g_traitIndex.find(t);
				if (it == g_traitIndex.end()) {
					REX::WARN("[Brewing] reagent {}: unknown trait '{}'", rg.edid, t);
				}
				rg.traits[k++] = it == g_traitIndex.end() ? -1 : it->second;
			}
			// Nothing is entirely non-addictive: a reagent with no listed
			// substance still carries a mild comfort habit.
			for (const auto& [sid, pot] : a_def.value("addiction", json::object()).items()) {
				const auto it = g_substanceIndex.find(sid);
				if (it != g_substanceIndex.end() && pot.is_number()) {
					rg.addiction.emplace_back(it->second, pot.get<float>());
				}
			}
			if (const auto comfort = g_substanceIndex.find("comfort"); rg.addiction.empty() && comfort != g_substanceIndex.end()) {
				rg.addiction.emplace_back(comfort->second, g_settings.defaultHabit);
			}
			rg.available = rg.form != nullptr;
			const auto it = std::find_if(g_reagents.begin(), g_reagents.end(), [&](const Reagent& r) { return r.edid == rg.edid; });
			if (it != g_reagents.end()) {
				*it = std::move(rg);
				return static_cast<int>(it - g_reagents.begin());
			}
			g_reagents.push_back(std::move(rg));
			return static_cast<int>(g_reagents.size()) - 1;
		}

		// ---- drop-in catalogs ---------------------------------------------
		// Data/SFSE/Plugins/ArcaneConduit/Brewing/*.json, read in file-name
		// order after Brewing.json. A file may carry "requires" (plugin file
		// name; the whole file is skipped when it is not loaded) and
		// "substances", "traits", "rarity", "reagents" in the base file's
		// format. Same id / edid as an earlier entry replaces it. "slots",
		// "settings" and "perks" stay with the base file.

		[[nodiscard]] fs::path DropInFolder()
		{
			return CatalogPath().parent_path() / "Brewing";
		}

		// Entries added through the Papyrus Register* calls. Kept outside Data
		// (the game folder may be read-only or virtual) and merged last, so a
		// brew made from a registered trait still resolves on the next load,
		// before any script has run.
		[[nodiscard]] fs::path RegisteredPath()
		{
			const char* local = std::getenv("LOCALAPPDATA");
			return local ? fs::path(local) / "ArcaneConduit" / "Brewing" / "registered.json" : fs::path{};
		}

		[[nodiscard]] std::optional<json> ReadJson(const fs::path& a_path)
		{
			std::ifstream in(a_path, std::ios::binary);
			if (!in) {
				return std::nullopt;
			}
			try {
				return json::parse(in, nullptr, true, true);  // comments allowed
			} catch (const std::exception& e) {
				REX::WARN("[Brewing] {}: {}", a_path.string(), e.what());
				return std::nullopt;
			}
		}

		// Adds a_add's entries to a_doc. Returns false when the file was skipped.
		bool MergeCatalog(json& a_doc, const json& a_add, const std::string& a_source)
		{
			if (!a_add.is_object()) {
				REX::WARN("[Brewing] {}: not a JSON object; skipped", a_source);
				return false;
			}
			if (const auto needs = a_add.value("requires", std::string{}); !needs.empty() && !Magitech::PluginLoaded(needs)) {
				REX::INFO("[Brewing] {}: {} not loaded; skipped", a_source, needs);
				return false;
			}
			std::size_t added = 0, replaced = 0;
			for (const char* key : { "substances", "traits", "rarity", "bombs" }) {
				const auto it = a_add.find(key);
				if (it == a_add.end() || !it->is_object()) {
					continue;
				}
				auto& into = a_doc[key];
				if (!into.is_object()) {
					into = json::object();
				}
				for (const auto& [id, def] : it->items()) {
					(into.contains(id) ? replaced : added) += 1;
					into[id] = def;
				}
			}
			if (const auto it = a_add.find("reagents"); it != a_add.end() && it->is_array()) {
				auto& into = a_doc["reagents"];
				if (!into.is_array()) {
					into = json::array();
				}
				for (const auto& r : *it) {
					const auto edid = r.is_object() ? r.value("edid", std::string{}) : std::string{};
					if (edid.empty()) {
						continue;
					}
					const auto old = std::find_if(into.begin(), into.end(), [&](const json& o) {
						return o.is_object() && o.value("edid", std::string{}) == edid;
					});
					if (old != into.end()) {
						*old = r;
						++replaced;
					} else {
						into.push_back(r);
						++added;
					}
				}
			}
			REX::INFO("[Brewing] {}: {} entr{} added, {} replaced", a_source, added, added == 1 ? "y" : "ies", replaced);
			return true;
		}

		void MergeDropIns(json& a_doc)
		{
			std::vector<fs::path> files;
			std::error_code       ec;
			for (fs::directory_iterator it(DropInFolder(), ec), end; !ec && it != end; it.increment(ec)) {
				if (it->is_regular_file(ec) && it->path().extension() == ".json") {
					files.push_back(it->path());
				}
			}
			std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
				return a.filename().native() < b.filename().native();
			});
			for (const auto& f : files) {
				if (const auto add = ReadJson(f)) {
					MergeCatalog(a_doc, *add, f.filename().string());
				}
			}
			if (const auto path = RegisteredPath(); !path.empty()) {
				if (auto add = ReadJson(path); add && add->is_object()) {
					MergeCatalog(a_doc, *add, "registered.json");
					g_registered = std::move(*add);
				}
			}
		}

		[[nodiscard]] std::vector<std::string> Split(const std::string& a_text, char a_sep)
		{
			std::vector<std::string> out;
			std::size_t              from = 0;
			while (from <= a_text.size()) {
				auto to = a_text.find(a_sep, from);
				if (to == std::string::npos) {
					to = a_text.size();
				}
				auto       part = a_text.substr(from, to - from);
				const auto a = part.find_first_not_of(" \t");
				const auto b = part.find_last_not_of(" \t");
				if (a != std::string::npos) {
					out.push_back(part.substr(a, b - a + 1));
				}
				from = to + 1;
			}
			return out;
		}

		void SaveRegistered()
		{
			WriteFile(RegisteredPath(), g_registered);
		}
	}

    namespace
    {
        struct Throw {
            RE::TESFormID caster, target, bomb, explosion;
            RE::NiPoint3 start;
            float age, duration, height, nextPaint;
            bool sling{};
            RE::NiPoint3 releaseAim{}, last{};
            float localG{};
            RE::NiPoint3 Position(RE::NiPoint3 targetPoint,float t) const {
                if (!sling) return BombCarrier::Path(start,targetPoint,t,height);
                auto p=start+(releaseAim-start)*t;
                p.z-=Arc7::Drop(t*duration,localG);
                return p;
            }
        };
        std::vector<Throw> throws;
        int Stock(RE::Actor* actor, RE::TESBoundObject* bomb)
        {
            int n=0;
            actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& item) {
                if (item.object==bomb) for (const auto& st:item.stacks)
                    n+=std::max(0,static_cast<int>(st.count));
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return n;
        }
        void TickThrows(float dt)
        {
            if (dt<=0.f || throws.empty()) return;
            std::erase_if(throws,[dt](Throw& shot) {
                shot.age+=dt;
                if (shot.age<0) return false;
                auto* caster=RE::TESForm::LookupByID<RE::Actor>(shot.caster);
                auto* target=RE::TESForm::LookupByID<RE::Actor>(shot.target);
                if (!caster) return true;
                if (target && caster->parentCell && target->parentCell==caster->parentCell &&
                    !target->IsDead() && (caster->IsHostileToActor(target) || target->IsHostileToActor(caster))) {
                    const auto end=target->GetPosition()+RE::NiPoint3{0,0,0.95f};
                    if (shot.sling) {
                        // Sample the whole segment even if this frame spans the flight.
                        const auto point=shot.Position(end,std::min(1.f,shot.age/shot.duration));
                        const auto hit=WorldRay::CastFor(caster,shot.last,point);
                        const auto contact=hit.hit ? hit.point : point;
                        VisualFx::Overlay(contact,{0,0,1},7u,2,0.19f,0.045f);
                        shot.last=point;
                        if (!hit.hit && shot.age<shot.duration) return false;
                        // A moving target can dodge. Never move the explosion to
                        // an actor outside contact range or behind new cover.
                        if (contact.GetDistance(end)>.85f) return true;
                    } else if (shot.age<shot.duration) {
                        if (shot.age>=shot.nextPaint) {
                            const auto p=BombCarrier::Path(shot.start,end,shot.age/shot.duration,shot.height);
                            VisualFx::Overlay(p,{0,0,1},7u,2,0.4f,0.10f);
                            shot.nextPaint=shot.age+0.055f;
                        }
                        return false;
                    }
                    if (VmBridge::PlaceExplosion(shot.explosion,target)) return true;
                }
                // Lost target or rejected VM dispatch. Return only this paid throw.
                if (auto* item=RE::TESForm::LookupByID<RE::TESObjectWEAP>(shot.bomb))
                    Give(caster,item,1);
                return true;
            });
        }
    }

    void ClearThrows() { throws.clear(); }

    namespace {
        struct Chamber {
            RE::TESObjectWEAP* bomb;
            RE::TESAmmo* round;
            int tier;
        };
        std::unordered_map<std::string,Chamber> chambers;
        std::unordered_map<RE::TESForm*,RE::BGSExplosion*> blasts;
        void BindChambers() {
            for (const auto& [id,def]:BombCarrier::recipes) {
                auto* gun=SFCF::Forms::ByEditorID<RE::TESObjectWEAP>("ARC7_Weapon_"+id);
                auto* ammo=SFCF::Forms::ByEditorID<RE::TESAmmo>("ARC7_Ammo_"+id);
                auto* missile=SFCF::Forms::ByEditorID<RE::BGSProjectile>("ARC7_Projectile_"+id);
                auto* bomb=SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(id);
                auto* blast=SFCF::Forms::ByEditorID<RE::BGSExplosion>(def.explosion);
                if (!gun || !ammo || !bomb || !blast || !missile || !gun->HasKeywordString("ma_ARC7")) continue;
                using Flag=RE::BGSProjectileData::BGSProjectileFlags;
                auto& d=missile->data;
                // Preserve the original rocket type from ARC7.esm.
                d.flags.reset(Flag::kHitScan,Flag::kSeeksTarget,Flag::kPenetratesGeometry);
                d.flags.set(Flag::kExplosion,Flag::kExplosionAltTrigger);
                d.explosionProximity=0.f;
                d.explosionTimer=Arc7::Seconds(Arc7::defaultFuse);
                d.lifetime=std::max(d.lifetime,6.f);
                d.range=std::max(d.range,Arc7::speed*6.f);
                d.explosionType=blast;
                d.speed=Arc7::speed;
                d.gravity=1.f;
                chambers.emplace(id,Chamber{bomb,ammo,def.tier});
                blasts[ammo]=blast;
                blasts[missile]=blast;
            }
            REX::INFO("[ARC7] {} bomb chambers bound",chambers.size());
        }
    }
    unsigned FuseMs(RE::TESForm* weapon) {
        if(weapon && SFCF::DynamicForms::IsDynamic(weapon)){
            const auto data=SFCF::DynamicForms::Data(weapon);
            auto i=data.find("arc7FuseMs");
            if(i!=data.end() && i->is_number_unsigned() && *i<=5000u && Arc7::ValidFuse(i->get<unsigned>()))
                return i->get<unsigned>();
        }
        return Arc7::defaultFuse;
    }
    RE::BGSExplosion* RoundBlast(RE::TESForm* form) {
        auto it=blasts.find(form);
        return it==blasts.end()?nullptr:it->second;
    }
    bool SpendRound(RE::Actor* player,RE::TESAmmo* ammo) {
        if(!player || !ammo || !RoundBlast(ammo))return false;
        const int before=Stock(player,ammo);
        if(before<=0)return false;
        Remove(player,ammo,1);
        return Stock(player,ammo)==before-1;
    }
    void RefundRound(RE::Actor* player,RE::TESAmmo* ammo) {
        Give(player,ammo,1);
    }
    bool ChamberAvailable(const std::string& id) { return chambers.contains(id); }
    BombCarrier::Choices SlingRounds(RE::Actor* actor) {
        BombCarrier::Choices result;
        if (!actor) return result;
        std::unordered_map<RE::TESBoundObject*,int> counts;
        actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& item) {
            for (const auto& st:item.stacks) counts[item.object]+=std::max(0,static_cast<int>(st.count));
            return RE::BSContainer::ForEachResult::kContinue;
        });
        for (const auto& [id,c]:chambers) {
            const RE::TESFullName& full=*c.bomb;
            const auto* label=full.GetFullName();
            result.emplace_back(id,label && *label ? label:id.c_str(),counts[c.bomb],c.tier,counts[c.round]);
        }
        std::sort(result.begin(),result.end());
        return result;
    }
    std::string PackRound(RE::Actor* actor,const std::string& id,int count) {
        if (!actor || count<1 || count>99 || !chambers.contains(id)) return "Choose an available bomb and quantity from 1 to 99.";
        auto c=chambers.at(id);
        const int before=Stock(actor,c.bomb), rounds=Stock(actor,c.round);
        if (before<count) return "Not enough bombs in inventory.";
        Remove(actor,c.bomb,count);
        const int spent=before-Stock(actor,c.bomb);
        if (spent==count) Give(actor,c.round,count);
        const int packed=std::clamp(Stock(actor,c.round)-rounds,0,count);
        if (spent>packed) Give(actor,c.bomb,spent-packed);
        return std::format("Packed {} ARC-7 rounds. {} ready.",packed,Stock(actor,c.round));
    }

    BombCarrier::Choices CarriedBombs(RE::Actor* actor)
    {
        BombCarrier::Choices choices;
        if (!actor) return choices;
        std::vector<std::pair<RE::TESObjectWEAP*,int>> held;
        actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& item) {
            if (auto* weapon=item.object ? item.object->As<RE::TESObjectWEAP>() : nullptr) {
                int n=0;
                for (const auto& st:item.stacks) n+=std::max(0,static_cast<int>(st.count));
                if (n) held.emplace_back(weapon,n);
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        for (const auto& [key,def]:BombCarrier::recipes) {
            auto* weapon=SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(key);
            if (!weapon) continue;
            for (const auto& [item,n]:held) {
                if (weapon!=item || !SFCF::Forms::ByEditorID<RE::BGSExplosion>(def.explosion)) continue;
                const RE::TESFullName& full=*weapon;
                const auto* label=full.GetFullName();
                choices.emplace_back(key,label && *label ? label : key.c_str(),n,def.tier,Conduit::Rank(actor));
            }
        }
        std::sort(choices.begin(),choices.end());
        return choices;
    }

    bool ThrowBomb(RE::Actor* actor,const std::string& id,const std::string& mode)
    {
        const int units=BombCarrier::Units(mode);
        const int tier=BombCarrier::Tier(id);
        if (!actor || !units || !tier || int(Conduit::Rank(actor))<BombCarrier::Rank(tier,mode) || throws.size()+units>24 || !WorldRay::Ready()) return false;
        auto* bomb=SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(id);
        auto* blast=SFCF::Forms::ByEditorID<RE::BGSExplosion>(BombCarrier::recipes.at(id).explosion);
        auto* target=Targeting::CombatTarget(actor);
        if (!target) target=Targeting::NearestHostile(actor,45.f);
        if (!bomb || !blast || !target || target==actor || target->IsDead() ||
            !actor->parentCell || target->parentCell!=actor->parentCell ||
            !(actor->IsHostileToActor(target) || target->IsHostileToActor(actor))) return false;
        const int before=Stock(actor,bomb);
        if (before<units) return false;
        const auto start=Muzzle::From(actor,actor->GetPosition()+RE::NiPoint3{0,0,1.4f});
        const auto end=target->GetPosition()+RE::NiPoint3{0,0,0.95f};
        const float distance=start.GetDistance(end);
        if (!(distance>=2.f && distance<=45.f)) return false;
        const bool sling=ConduitClone::EquippedForm(actor)==ConduitClone::WeaponForm::Sling;
        const float height=sling ? 0.f : BombCarrier::Height(mode,distance);
        const float duration=sling ? distance/Arc7::speed : std::max(.14f,distance/(height>0?15.f:28.f));
        Throw flight{actor->GetFormID(),target->GetFormID(),bomb->GetFormID(),blast->GetFormID(),
            start,0.f,duration,height,0.f,sling,end,start,sling ? PlanetContext::LocalGravity() : 0.f};
        auto prev=start;
        for (int i=1;i<=12;i++) {
            const auto p=flight.Position(end,i/12.f);
            auto hit=WorldRay::CastFor(actor,prev,p);
            if (hit.hit && hit.point.GetDistance(end)>0.85f) return false;
            prev=p;
        }
        Remove(actor,bomb,units);
        const auto spent=before-Stock(actor,bomb);
        if (spent!=units) {
            if (spent>0) Give(actor,bomb,spent);
            return false;
        }
        for (int i=0;i<units;i++) {
            flight.age=-.18f*i;
            throws.push_back(flight);
        }
        return true;
    }

	void Load()
	{
		if (g_loaded) {
			return;
		}
		const auto path = CatalogPath();
		std::ifstream in(path, std::ios::binary);
		if (!in) {
			REX::INFO("[Brewing] no {}: brewing off.", path.string());
			return;
		}
		json doc;
		try {
			doc = json::parse(in);
		} catch (const std::exception& e) {
			REX::WARN("[Brewing] {}: {}", path.string(), e.what());
			return;
		}
		const auto plugin = doc.value("plugin", std::string{ "ArcaneConduit_Brewing.esm" });
		if (!Magitech::PluginLoaded(plugin)) {
			REX::INFO("[Brewing] {} not loaded: brewing off.", plugin);
			return;
		}
		g_laoa = Magitech::PluginLoaded("poisons.esm");
		MergeDropIns(doc);
        if (auto map=doc.find("bombs"); map!=doc.end() && map->is_object()) {
            for (const auto& [id,value] : map->items()) {
                if (!value.is_array() || value.size()!=2 || !value[0].is_string() ||
                    !value[1].is_number_integer() || !BombCarrier::Key(id)) continue;
                auto name=value[0].get<std::string>();
                if (BombCarrier::IsBomb(id) && BombCarrier::Key(name) && value[1]>=1 && value[1]<=5)
                    BombCarrier::recipes[id]={name,value[1].get<int>()};
            }
        }

        BindChambers();
		const auto& slots = doc["slots"];
		g_null = SFCF::Forms::ByEditorID<RE::EffectSetting>(slots.value("null", std::string{}));
		g_arcaneMgef = slots.value("arcane_mgef", json::object());
		g_rarity = doc.value("rarity", json::object());

		const auto& set = doc.value("settings", json::object());
		g_settings.skillScale = set.value("skill_scale", g_settings.skillScale);
		g_settings.perkScale = set.value("perk_scale", g_settings.perkScale);
		g_settings.rankScale = set.value("rank_scale", g_settings.rankScale);
		g_settings.mindScale = set.value("mind_scale", g_settings.mindScale);
		g_settings.maxEffects = set.value("max_effects", g_settings.maxEffects);
		g_settings.mixerEffects = set.value("mixer_effects", g_settings.mixerEffects);
		g_settings.toxMax = std::max(1.0f, set.value("tox_max", g_settings.toxMax));
		g_settings.toxPerValue = set.value("tox_per_value", g_settings.toxPerValue);
		g_settings.toxHalfLife = std::max(1.0f, set.value("tox_half_life", g_settings.toxHalfLife));
		g_settings.toxResistPerRank = set.value("tox_resist_per_rank", g_settings.toxResistPerRank);
		g_settings.toxWarn = set.value("tox_warn", g_settings.toxWarn);
		g_settings.purifyMinRank = set.value("purify_min_rank", g_settings.purifyMinRank);
		g_settings.purifyCost = std::clamp(set.value("purify_cost", g_settings.purifyCost), 0.0f, 0.9f);
		g_settings.revealPerRank = set.value("reveal_per_rank", g_settings.revealPerRank);

		g_settings.addictionScale = set.value("addiction_scale", g_settings.addictionScale);
		g_settings.satisfySeconds = set.value("satisfy_seconds", g_settings.satisfySeconds);
		g_settings.stageSeconds = std::max(1.0f, set.value("stage_seconds", g_settings.stageSeconds));
		g_settings.recoverSeconds = std::max(1.0f, set.value("recover_seconds", g_settings.recoverSeconds));
		g_settings.toleranceGain = set.value("tolerance_gain", g_settings.toleranceGain);
		g_settings.toleranceHalfLife = std::max(1.0f, set.value("tolerance_half_life", g_settings.toleranceHalfLife));
		g_settings.toleranceMax = std::clamp(set.value("tolerance_max", g_settings.toleranceMax), 0.0f, 0.95f);
		g_settings.defaultHabit = set.value("default_habit", g_settings.defaultHabit);

		for (const auto& [id, sdef] : doc.value("substances", json::object()).items()) {
			UpsertSubstance(id, sdef);
		}
		g_habits.assign(g_substances.size(), Habit{});
		g_addictionCure = SFCF::Forms::ByEditorID(set.value("addiction_cure", std::string{ "Aid_Addichrone" }));

		for (const auto& [id, t] : doc.value("traits", json::object()).items()) {
			UpsertTrait(id, t);
		}
		for (const auto& r : doc.value("reagents", json::array())) {
			UpsertReagent(r);
		}

		for (const auto& [key, vec] : { std::pair{ "potion", &g_potions }, std::pair{ "poison", &g_poisons } }) {
			for (const auto& edid : Strings(slots.value(key, json::array()))) {
				Slot s;
				s.edid = edid;
				s.item = SFCF::Forms::ByEditorID<RE::AlchemyItem>(edid);
				vec->push_back(std::move(s));
			}
		}

		const auto& perks = doc.value("perks", json::object());
		const auto& use = perks.value(g_laoa ? "laoa" : "vanilla", json::object());
		g_perks.skill = Strings(use.value("skill", json::array()));
		g_perks.potion = Strings(use.value("potion", json::array()));
		g_perks.poison = Strings(use.value("poison", json::array()));
		g_perks.mixer = Strings(use.value("mixer", json::array()));
		g_perks.mind = Strings(use.value("mind", json::array()));
		g_perks.harvest = Strings(use.value("harvest", json::array()));
		g_perks.resist = Strings(use.value("resist", json::array()));
		g_perks.mixerMinRank = use.value("mixer_min_rank", 1);
		if (g_laoa) {
			// Logged only for now: their scale is unknown, so they do not
			// multiply anything until checked in game.
			for (const auto& [k, edid] : perks["laoa"].value("globals", json::object()).items()) {
				if (auto* g = SFCF::Forms::ByEditorID<RE::TESGlobal>(edid.get<std::string>())) {
					REX::INFO("[Brewing] LAoA global {} ({}) = {}", edid.get<std::string>(), k, g->GetValue());
				}
			}
		}

		std::size_t traits = 0, reagents = 0, slotsOk = 0;
		for (const auto& t : g_traits) {
			traits += t.available;
		}
		for (const auto& r : g_reagents) {
			reagents += r.available;
		}
		for (const auto* v : { &g_potions, &g_poisons }) {
			for (const auto& s : *v) {
				slotsOk += s.item != nullptr;
			}
		}
		if (!g_null || slotsOk == 0) {
			REX::WARN("[Brewing] slots or null effect missing in {}: brewing off.", plugin);
			return;
		}

		if (auto* source = RE::TESEquipEvent::GetEventSource()) {
			source->RegisterSink(&g_equipSink);
		} else {
			REX::WARN("[Brewing] TESEquipEvent source missing: drinking brews will not apply arcane effects.");
		}

		g_loaded = true;

		SFCF::DynamicForms::Install();  // idempotent; ARC may load before OnPostDataLoad
		// Dynamic potions: payload = RecipeJson + "stamp". Restoring one adds
		// (or refreshes) its slot and rewrites the copy.
		SFCF::DynamicForms::RegisterLifetime("Brewing", {}, [] {
			for (auto* slots : { &g_potions, &g_poisons }) {
				std::erase_if(*slots, [](const Slot& s) {
					return s.dynamic && !SFCF::DynamicForms::IsDynamic(s.item);
				});
			}
		});
		SFCF::DynamicForms::RegisterOwner("Brewing", [](RE::TESForm* a_form, const json& a_data) {
			auto* item = a_form ? a_form->As<RE::AlchemyItem>() : nullptr;
			auto  recipe = item ? RecipeFrom(a_data) : std::nullopt;
			if (!recipe) {
				return false;
			}
			auto& vec = recipe->poison ? g_poisons : g_potions;
			auto  it = std::find_if(vec.begin(), vec.end(), [&](const Slot& s) { return s.item == item; });
			if (it == vec.end()) {
				Slot s;
				s.item = item;
				s.edid = std::format("dyn:{:08X}", static_cast<std::uint32_t>(item->GetFormID()));
				s.dynamic = true;
				vec.push_back(std::move(s));
				it = std::prev(vec.end());
			}
			it->recipe = *recipe;
			it->stamp = a_data.value("stamp", std::uint64_t{ 0 });
			g_stamp = std::max(g_stamp, it->stamp);
			Apply(*it);
			return true;
		});

		REX::INFO("[Brewing] {} trait(s), {} reagent(s), {} slot(s); Lost Art of Alchemy {}",
			traits, reagents, slotsOk, g_laoa ? "loaded" : "not loaded (vanilla perks)");
	}

	bool Available()
	{
		return g_loaded;
	}

	bool RegisterSubstance(const std::string& a_id, const std::string& a_name, const std::string& a_withdrawal, float a_severity)
	{
		if (!g_loaded || a_id.empty()) {
			return false;
		}
		json def = { { "name", a_name.empty() ? a_id : a_name },
			{ "withdrawal", a_withdrawal.empty() ? std::string{ "regen" } : a_withdrawal },
			{ "severity", a_severity } };
		if (UpsertSubstance(a_id, def) < 0) {
			return false;
		}
		g_registered["substances"][a_id] = std::move(def);
		SaveRegistered();
		return true;
	}

	bool RegisterTrait(const std::string& a_id, const std::string& a_name, bool a_poison, const std::string& a_effect,
		float a_mag, float a_dur, bool a_overTime)
	{
		if (!g_loaded || a_id.empty() || a_effect.empty()) {
			return false;
		}
		// The arcane traits are part of the Essence model; scripts add
		// engine-effect traits only and cannot replace an arcane one.
		if (const auto it = g_traitIndex.find(a_id); it != g_traitIndex.end() && g_traits[it->second].arcane) {
			REX::WARN("[Brewing] RegisterTrait {}: that id is a built-in arcane trait; refused", a_id);
			return false;
		}
		json def = { { "name", a_name.empty() ? a_id : a_name },
			{ "kind", a_poison ? "poison" : "potion" },
			{ "mgef", a_effect },
			{ "mag", a_mag },
			{ "dur", a_dur },
			{ "over_time", a_overTime } };
		const auto index = UpsertTrait(a_id, def);
		if (index < 0) {
			return false;
		}
		g_registered["traits"][a_id] = std::move(def);
		SaveRegistered();
		return g_traits[index].available;
	}

	bool RegisterReagent(const std::string& a_edid, const std::string& a_rarity, const std::string& a_traits,
		const std::string& a_addiction)
	{
		if (!g_loaded || a_edid.empty()) {
			return false;
		}
		json def = { { "edid", a_edid }, { "rarity", a_rarity.empty() ? std::string{ "Common" } : a_rarity },
			{ "traits", Split(a_traits, ',') } };
		json addiction = json::object();
		for (const auto& part : Split(a_addiction, ',')) {  // "stimulant:0.3,comfort:0.05"
			const auto colon = part.find(':');
			if (colon == std::string::npos) {
				continue;
			}
			try {
				addiction[part.substr(0, colon)] = std::stof(part.substr(colon + 1));
			} catch (const std::exception&) {
				REX::WARN("[Brewing] RegisterReagent {}: bad addiction entry '{}'", a_edid, part);
			}
		}
		if (!addiction.empty()) {
			def["addiction"] = std::move(addiction);
		}
		const auto index = UpsertReagent(def);
		if (index < 0) {
			return false;
		}
		auto& list = g_registered["reagents"];
		if (!list.is_array()) {
			list = json::array();
		}
		const auto old = std::find_if(list.begin(), list.end(), [&](const json& o) {
			return o.is_object() && o.value("edid", std::string{}) == a_edid;
		});
		if (old != list.end()) {
			*old = std::move(def);
		} else {
			list.push_back(std::move(def));
		}
		SaveRegistered();
		return g_reagents[index].available;
	}

	void Update(float a_seconds)
	{
        TickThrows(a_seconds);
		if (!g_loaded || a_seconds <= 0.0f) {
			return;
		}
		// Half-life decay (Chasing the Dragon), with a floor so it reaches 0.
		g_toxicity *= std::exp2(-a_seconds / g_settings.toxHalfLife);
		if (g_toxicity < 0.5f) {
			g_toxicity = 0.0f;
		}
		for (auto& b : g_buffs) {
			const float step = std::min(a_seconds, std::max(0.0f, b.left));
			if (g_traits[b.trait].overTime) {
				Tick(g_traits[b.trait].id, b.mag * step, b.left);
			}
			b.left -= a_seconds;
		}
		std::erase_if(g_buffs, [](const Buff& b) { return b.left <= 0.0f; });

		// Habits: tolerance fades; dependence without a dose walks through
		// withdrawal stages; staying clean at the last stage sheds it.
		for (std::size_t i = 0; i < g_habits.size(); ++i) {
			auto&       h = g_habits[i];
			const auto& sub = g_substances[i];
			h.tolerance *= std::exp2(-a_seconds / g_settings.toleranceHalfLife);
			if (h.dependence <= 0.0f) {
				continue;
			}
			if (h.satisfied > 0.0f) {
				h.satisfied = std::max(0.0f, h.satisfied - a_seconds);
				continue;
			}
			h.stageTime += a_seconds;
			if (h.stage < 3 && h.stageTime >= (h.stage == 0 ? 0.0f : g_settings.stageSeconds)) {
				++h.stage;
				h.stageTime = 0.0f;
				(void)VmBridge::NotifyHud(std::format("{} withdrawal (stage {})", sub.name, h.stage).c_str());
				REX::INFO("[Brewing] {} withdrawal stage {}", sub.id, h.stage);
			} else if (h.stage >= 3 && h.stageTime >= g_settings.recoverSeconds) {
				h.dependence = std::max(0.0f, h.dependence - 0.5f);
				h.stageTime = 0.0f;
				if (h.dependence <= 0.0f) {
					h.stage = 0;
					(void)VmBridge::NotifyHud(std::format("You are free of {}", sub.name).c_str());
				}
			}
		}
	}

	void Flush()
	{
		if (g_loaded) {
			WriteFile(LivePath(), StateJson());
		}
	}

	void Snapshot()
	{
		if (g_loaded) {
			WriteFile(SnapshotPath(), StateJson());
		}
	}

	void Restore()
	{
		if (!g_loaded) {
			return;
		}
		for (auto* v : { &g_potions, &g_poisons }) {
			std::erase_if(*v, [](const Slot& s) { return s.dynamic; });
			for (auto& s : *v) {
				s.recipe.reset();
				s.stamp = 0;
			}
		}
		g_known.clear();
		g_failed.clear();
		g_purify = false;
		g_habits.assign(g_substances.size(), Habit{});
		g_buffs.clear();
		g_toxicity = 0.0f;
		g_stamp = 0;
		g_picks.fill(-1);

		std::optional<json> doc;
		for (const auto& p : { SnapshotPath(), LivePath() }) {
			if (p.empty()) {
				continue;
			}
			std::ifstream in(p, std::ios::binary);
			if (!in) {
				continue;
			}
			try {
				doc = json::parse(in);
				REX::INFO("[Brewing] restored from {}", p.string());
				break;
			} catch (const std::exception& e) {
				REX::WARN("[Brewing] {}: {}", p.string(), e.what());
			}
		}
		if (doc) {
			for (auto* v : { &g_potions, &g_poisons }) {
				const auto& node = (*doc).value(v == &g_potions ? "potion" : "poison", json::object());
				for (auto& s : *v) {
					if (node.contains(s.edid)) {
						s.recipe = RecipeFrom(node[s.edid]);
						s.stamp = node[s.edid].value("stamp", std::uint64_t{ 0 });
					}
				}
			}
			for (const auto& k : Strings((*doc).value("known", json::array()))) {
				g_known.insert(k);
			}
			for (const auto& k : Strings((*doc).value("failed", json::array()))) {
				g_failed.insert(k);
			}
			for (const auto& [id, v] : (*doc).value("habits", json::object()).items()) {
				const auto it = g_substanceIndex.find(id);
				if (it != g_substanceIndex.end() && v.is_array() && v.size() >= 5) {
					auto& h = g_habits[it->second];
					h.dependence = v[0].get<float>();
					h.tolerance = v[1].get<float>();
					h.satisfied = v[2].get<float>();
					h.stageTime = v[3].get<float>();
					h.stage = v[4].get<int>();
				}
			}
			g_toxicity = (*doc).value("toxicity", 0.0f);
			g_stamp = (*doc).value("stamp", std::uint64_t{ 0 });
			for (const auto& b : (*doc).value("buffs", json::array())) {
				if (b.is_array() && b.size() >= 3 && b[0].is_string()) {
					const auto it = g_traitIndex.find(b[0].get<std::string>());
					if (it != g_traitIndex.end()) {
						g_buffs.push_back({ it->second, b[1].get<float>(), b[2].get<float>() });
					}
				}
			}
		}
		// Re-adds the dynamic slots through the "Brewing" owner callback.
		// Safe if DynamicForms' own load sink already ran: it is idempotent.
		SFCF::DynamicForms::Restore();
		for (auto* v : { &g_potions, &g_poisons }) {
			for (auto& s : *v) {
				Apply(s);
			}
		}
	}

	std::int32_t ReagentCount()
	{
		if (!g_loaded) {
			return 0;
		}
		RefreshOwned();
		return static_cast<std::int32_t>(std::min<std::size_t>(g_owned.size(), 120));
	}

	std::string ReagentRow(std::int32_t a_index)
	{
		if (!g_loaded || a_index < 0 || a_index >= static_cast<std::int32_t>(g_owned.size())) {
			return {};
		}
		const int   i = g_owned[a_index];
		const auto& r = g_reagents[i];
		std::string row = std::format("{}|{}|{}|{}", i, NameOf(r.form), Owned(i), r.rarity);
		for (std::size_t k = 0; k < kTraitsPerReagent; ++k) {
			const int t = r.traits[k];
			if (t < 0) {
				row += "|";
			} else if (!g_traits[t].available) {
				row += "|-";
			} else if (Known(i, k)) {
				row += "|" + g_traits[t].name;
			} else {
				row += "|???";
			}
		}
		// 9th field: "x" when this reagent already failed with a current pick.
		bool failed = false;
		for (const int p : g_picks) {
			failed = failed || (p >= 0 && p != i && g_failed.contains(PairKey(p, i)));
		}
		row += failed ? "|x" : "|";
		return row;
	}

	void SetPick(std::int32_t a_slot, std::int32_t a_reagent)
	{
		if (a_slot < 0 || a_slot >= static_cast<std::int32_t>(kPicks)) {
			return;
		}
		if (a_reagent < 0 || a_reagent >= static_cast<std::int32_t>(g_reagents.size()) ||
			!g_reagents[a_reagent].available) {
			a_reagent = -1;
		}
		g_picks[a_slot] = a_reagent;
	}

	void ClearPicks()
	{
		g_picks.fill(-1);
	}

	std::string Picks()
	{
		std::string s;
		for (const int p : g_picks) {
			s += (s.empty() ? "" : ",") + std::to_string(p);
		}
		return s;
	}

	std::string Preview()
	{
		// purify field: 0 locked, 1 available and off, 2 on.
		const int purify = !g_loaded || !PurifyAllowed() ? 0 : g_purify ? 2 : 1;
		if (!g_loaded) {
			return "none|Brewing unavailable||0|0||ArcaneConduit_Brewing.esm is not loaded.";
		}
		std::string problem;
		const auto  recipe = Mix(problem);
		if (!recipe) {
			return std::format("none|||0|{}||{}", purify, problem);
		}
		// Undiscovered effects stay hidden until brewed (fixes the preview
		// giving discovery away). The type is shown; the name only if known.
		std::string effects;
		bool        topKnown = false;
		for (std::size_t i = 0; i < recipe->effects.size(); ++i) {
			const auto& e = recipe->effects[i];
			const bool  known = KnownInPicks(e.trait);
			topKnown = topKnown || (i == 0 && known);
			if (!effects.empty()) {
				effects += ";";
			}
			effects += known ? Describe(e) : (g_traits[e.trait].poison ? "Unknown effect (harmful)" : "Unknown effect");
		}
		const std::string title = topKnown ? recipe->name : (recipe->poison ? "Unknown poison" : "Unknown potion");
		RefreshOwned();
		for (const int p : g_picks) {
			if (p >= 0 && Owned(p) <= 0) {
				problem = std::format("You have no {} left.", NameOf(g_reagents[p].form));
			}
		}
		// Habit risk of one drink, per substance: "Name:chance%" (chance uses
		// your current dependence, so it rises as you get hooked).
		std::string habits;
		if (!recipe->poison) {
			for (const auto& [s, pot] : recipe->habits) {
				const float chance = std::clamp(pot * g_settings.addictionScale * (1.0f + g_habits[s].dependence), 0.0f, 0.95f);
				if (!habits.empty()) {
					habits += ";";
				}
				habits += std::format("{}:{:.0f}", g_substances[s].name, chance * 100.0f);
			}
		}
		return std::format("{}|{}|{}|{:.0f}|{}|{}|{}", recipe->poison ? "poison" : "potion", title,
			effects, recipe->poison ? 0.0f : ToxicityOf(*recipe), purify, habits, problem);
	}

	void SetPurify(bool a_on)
	{
		g_purify = a_on;
	}

	std::int32_t Brew(std::int32_t a_count)
	{
		auto* player = Player();
		if (!g_loaded || !player || a_count <= 0) {
			return 0;
		}
		std::string problem;
		const auto  recipe = Mix(problem);
		if (!recipe) {
			REX::INFO("[Brewing] not brewed: {}", problem);
			return 0;
		}

		RefreshOwned();
		std::vector<int> picks;
		for (const int p : g_picks) {
			if (p >= 0 && std::find(picks.begin(), picks.end(), p) == picks.end()) {
				picks.push_back(p);
			}
		}
		int n = a_count;
		for (const int p : picks) {
			n = std::min(n, Owned(p));
		}
		if (n <= 0) {
			return 0;
		}

		auto& slots = recipe->poison ? g_poisons : g_potions;
		Slot* slot = PickSlot(slots, *recipe);
		if (!slot) {
			REX::WARN("[Brewing] no free {} slot: every slot is still carried.", recipe->poison ? "poison" : "potion");
			(void)VmBridge::NotifyHud("Too many different brews carried. Use or drop some first.");
			return 0;
		}

		for (const int p : picks) {
			Remove(player, g_reagents[p].form, n);
		}
		slot->recipe = *recipe;
		slot->stamp = ++g_stamp;
		Apply(*slot);
		if (slot->dynamic) {
			auto payload = RecipeJson(*recipe);
			payload["stamp"] = slot->stamp;
			SFCF::DynamicForms::SetData(slot->item, std::move(payload));
		}
		Give(player, slot->item, n);

		// Discovery: every picked reagent learns the traits that brewed.
		for (const int p : picks) {
			const auto& r = g_reagents[p];
			for (std::size_t k = 0; k < kTraitsPerReagent; ++k) {
				const int t = r.traits[k];
				const bool brewed = std::any_of(recipe->effects.begin(), recipe->effects.end(),
					[&](const Effect& e) { return e.trait == t; });
				if (t >= 0 && brewed) {
					g_known.insert(std::format("{}#{}", r.edid, k));
				}
			}
		}
		Flush();
		REX::INFO("[Brewing] brewed {} x '{}' into {}", n, recipe->name, slot->edid);
		return n;
	}

	std::string Status()
	{
		std::string buffs;
		for (const auto& b : g_buffs) {
			if (!buffs.empty()) {
				buffs += ";";
			}
			buffs += std::format("{} {:.0f}s", g_traits[b.trait].name, b.left);
		}
		// Habits: "name:dependence%:stage:tolerance%" for every substance in play.
		std::string habits;
		for (std::size_t i = 0; i < g_habits.size(); ++i) {
			const auto& h = g_habits[i];
			if (h.dependence <= 0.0f && h.tolerance < 0.05f) {
				continue;
			}
			if (!habits.empty()) {
				habits += ";";
			}
			habits += std::format("{}:{:.0f}:{}:{:.0f}", g_substances[i].name, h.dependence * 100.0f, h.stage, h.tolerance * 100.0f);
		}
		return std::format("{:.0f}|{:.0f}|{}|{}", g_toxicity, g_settings.toxMax, buffs, habits);
	}

	namespace
	{
		template <class F>
		[[nodiscard]] float Fold(float a_start, F&& a_fn)
		{
			float v = a_start;
			for (const auto& b : g_buffs) {
				v = a_fn(v, g_traits[b.trait].id, b.mag);
			}
			return v;
		}
	}

	float RegenMult()
	{
		// Overdosed: no Essence refill until toxicity drops under max.
		if (g_loaded && g_toxicity >= g_settings.toxMax) {
			return 0.0f;
		}
		// Withdrawal "regen": -10% refill per stage x severity.
		const float withdrawal = std::max(0.1f, 1.0f - 0.10f * Withdrawal("regen"));
		return withdrawal * Fold(1.0f, [](float v, const std::string& id, float mag) {
			if (id == "RegenEssence") {
				return v * (1.0f + mag);
			}
			if (id == "StallEssence") {
				return v * std::max(0.1f, 1.0f - mag);
			}
			return v;
		});
	}

	float RegenDelayMult()
	{
		// Withdrawal "delay": +25% refill pause per stage x severity.
		const float withdrawal = 1.0f + 0.25f * Withdrawal("delay");
		return withdrawal * Fold(1.0f, [](float v, const std::string& id, float mag) {
			return id == "QuickenEssence" ? v * std::max(0.0f, 1.0f - mag) : v;
		});
	}

	float MaxBonus()
	{
		// Withdrawal "max": -8 max Essence per stage x severity.
		const float withdrawal = 8.0f * Withdrawal("max");
		return Fold(0.0f, [](float v, const std::string& id, float mag) {
			return id == "FortifyEssence" ? v + mag : v;
		}) - withdrawal;
	}

	float OvercastMult()
	{
		// Withdrawal "overcast": +25% oxygen per overcast point per stage x severity.
		const float withdrawal = 1.0f + 0.25f * Withdrawal("overcast");
		return withdrawal * Fold(1.0f, [](float v, const std::string& id, float mag) {
			return id == "Overcast" ? v * std::max(0.1f, 1.0f - mag) : v;
		});
	}
}
