#include "ModAssembly.h"

#include "DynamicAV.h"
#include "DynamicForms.h"
#include "SaveFileSpy.h"
#include "Util/EditorIDIndex.h"
#include "Util/EngineTables.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/MainThread.h"

#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSKeywordForm.h"
#include "RE/B/BGSMod.h"
#include "RE/B/BGSSaveLoad.h"
#include "RE/B/BSExtraData.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/E/ExtraDataList.h"
#include "RE/G/GameVM.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESObjectARMO.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <cmath>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <unordered_map>
#include <unordered_set>

namespace SFCF::ModAssembly
{
	namespace
	{
		namespace fs = std::filesystem;
		using json = nlohmann::json;
		using Omod = RE::BGSMod::Attachment::Mod;
		using Property = Omod::Data::Property;
		using Raw = std::array<std::uint8_t, sizeof(Property)>;

		constexpr int           kSchema = 1;
		constexpr std::uint32_t kPlayerRef = 0x14;
		constexpr std::size_t   kMaxEffects = 8;  // = PLACEHOLDERS in tools/modassembly_plugin.py
		constexpr std::size_t   kMaxPool = 256;
		constexpr std::size_t   kMaxProps = 64;   // a shipped mod has at most a few dozen
		constexpr auto          kScript = "sfcf_modassembly";

		// ------------------------------------------------------------ registries

		constexpr std::uint8_t kForWeapons = 1, kForArmor = 2;

		// A slot is a named attachment category and, at the same time, a layout
		// rule: which items get it, how many assemblies of it one item takes
		// (one attach point each) and which other attach points it replaces.
		struct SlotDef
		{
			std::string                id;
			std::string                name;
			std::vector<std::string>   keywords;      // EditorIDs of pool attach points; count = capacity
			std::vector<std::uint32_t> keywordIDs;    // 0 where not found
			std::uint8_t               targets{ kForWeapons | kForArmor };
			std::vector<std::string>   itemKeywords;  // item needs one of these (empty = every item)
			std::vector<std::string>   remove;        // attach points taken off the matching items
			bool                       allowBare{ false };  // opt-in for filtered wearable forms with no vanilla OMODs
			bool                       vanilla{ false };  // "ap:<keyword>": an attach point items already have
		};

		// An effect a mod author declares in the config instead of shipping an
		// OMOD property: actor values changed on whoever has the item equipped.
		struct ValueRow
		{
			std::string av;  // DynamicAV name or AVIF EditorID
			float       amount{ 0.0f };
			bool        derived{ false };  // read directly from worn gear, never written to the saved AV
		};

		struct Declared
		{
			std::string              id;
			std::string              name;
			std::string              category;
			Target                   target{ Target::kNone };
			std::string              requiredSlot;
			bool                     known{ false };  // every character starts with it
			std::vector<std::string> sources;         // OMOD EditorIDs that teach it when extracted
			float                    strength{ 0.0f };  // power it costs, 0 = the default
			std::vector<ValueRow>    values;
		};

		struct RankDef
		{
			float         xp{ 0.0f };
			std::uint32_t maxEffects{ 1 };
			bool          crossCategory{ false };
			float         budget{ 0.0f };  // power one enchantment may hold at this rank
		};

		// Auto balance. Every effect has a strength: where its number stands
		// among the same property on every loaded object mod (so mods from any
		// plugin rate themselves), stretched between min and max. The strengths
		// of an enchantment add up to its power, held against the rank's budget.
		struct Balance
		{
			bool  enabled{ true };
			bool  scale{ false };  // false: over budget is refused. true: numeric effects are weakened to fit
			float minStrength{ 1.0f };
			float maxStrength{ 5.0f };
			float defaultStrength{ 2.0f };  // switches, whole numbers, declared effects
			float formStrength{ 3.0f };     // properties that add a form (keyword, enchantment, ...)
			float minScale{ 0.25f };
			std::unordered_map<std::string, float> codes;    // property code -> multiplier
			std::unordered_map<std::string, float> mods;     // source mod EditorID -> multiplier
			std::unordered_map<std::string, float> effects;  // effect id -> fixed strength
		};

		struct CostRow
		{
			std::string   item;  // EditorID
			std::uint32_t count{ 0 };
		};

		struct RecipeDef
		{
			std::string          id;
			Target               target{ Target::kNone };  // kNone = any
			std::string          slot;                     // "" = any
			std::vector<CostRow> cost;
			std::vector<CostRow> perEffect;
		};

		struct Rules
		{
			float                    xpPerEffect{ 10.0f };
			float                    xpPerAssembly{ 25.0f };
			bool                     importRequiresLearned{ true };
			bool                     patchAttachParents{ true };
			std::vector<std::string> blockedProperties;  // four-character codes
		};

		struct Learned
		{
			std::string   id;
			std::string   label;
			std::string   category;
			Target        target{ Target::kNone };
			std::uint32_t code{ 0 };  // propertyID of the source property when learned
		};

		struct Assembly
		{
			std::string              id;
			std::string              name;
			std::string              slot;
			int                      slotIndex{ 0 };  // which of the slot's attach points
			Target                   target{ Target::kNone };
			std::vector<std::string> effects;
			int                      pool{ -1 };
			bool dynamic{ false };
			std::uint32_t            revision{ 0 };
		};

		struct InstanceRow
		{
			std::string   assembly;
			std::uint32_t holder{ 0 };
			std::string   itemKey;
		};

		struct PoolEntry
		{
			Omod*         mod{ nullptr };
			Target        target{ Target::kNone };
			std::uint32_t capacity{ 0 };
			std::string   assembly;   // id bound in this game, "" = free
			std::size_t   content{ 0 };  // hash of what was last written
		};

		std::recursive_mutex g_lock;
		std::atomic_bool     g_installed{ false };
		bool                 g_enabled{ true };
		bool                 g_persist{ true };

		std::vector<SlotDef>   g_slots;
		std::vector<RankDef>   g_ranks;
		std::vector<RecipeDef> g_recipes;
		Rules                  g_rules;
		std::vector<PoolEntry> g_pool;
		std::size_t g_legacyCount{};
		constexpr std::string_view kOwner = "ModAssembly";
		RE::BSFixedString g_weaponType, g_armorType;
		std::vector<Declared>  g_declared;
		Balance                g_balance;
		// |value| of every numeric property of every loaded object mod, by
		// property code, sorted: the scale effect strengths are read from.
		// Key: property code, with the operation in the upper half (a "set to 5"
		// and a "+20%" of the same property are not comparable).
		std::unordered_map<std::uint64_t, std::vector<float>> g_magnitudes;

		// Calibration. A plugin file names a property by four letters and stores
		// its value type and operation as small numbers; in memory the engine
		// uses its own numbers for all three. ModAssembly.esm carries one mod per
		// property code (MA_Ros_<code>_t<type>_<name>) and three that differ
		// only in the operation (MA_RosOp_0/1/2); reading them back at data load
		// gives the translation, whatever the game version does.
		struct CodeInfo
		{
			std::string fourcc;
			std::string name;  // "weapon_damage_physical"
		};
		std::unordered_map<std::uint32_t, CodeInfo> g_codes;
		std::array<std::int8_t, 256>                g_fileType{};  // by in-memory type byte, -1 unknown
		std::array<std::int8_t, 256>                g_fileOp{};    // by in-memory operation byte, -1 unknown
		int                                         g_opAt{ -1 };  // offset of the operation byte in a property
		bool                                        g_calibrated{ false };
		bool                                        g_valueAtZero{ true };
		// What the declared effects of the player's equipped items currently add,
		// per actor value name (saved, so a load does not add it twice).
		std::unordered_map<std::string, float> g_applied;

		std::unordered_map<std::string, Learned> g_learned;  // by lower-case id
		std::vector<Assembly>                    g_assemblies;
		std::vector<InstanceRow>                 g_instances;
		float                                    g_xp{ 0.0f };

		std::string   g_error;
		std::string   g_currentStem;
		json          g_pendingSave;
		json          g_beforeLoad;
		std::string   g_beforeLoadStem;
		std::uint64_t g_playerID{ 0 };
		bool          g_loading{ false };
		bool          g_needsRefresh{ false };
		std::size_t   g_preBindContent{ 0 };
		std::chrono::steady_clock::time_point g_lastLoad{};

		// ---------------------------------------------------------------- text

		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string s{ a_text };
			std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return s;
		}

		bool Fail(std::string a_why)
		{
			g_error = std::move(a_why);
			return false;
		}

		[[nodiscard]] const char* TargetName(Target a_target)
		{
			switch (a_target) {
				case Target::kWeapon: return "weapon";
				case Target::kArmor: return "armor";
				case Target::kOther: return "other";
				default: return "none";
			}
		}

		[[nodiscard]] Target TargetFromName(std::string_view a_name)
		{
			const auto n = Lower(a_name);
			return n == "weapon" ? Target::kWeapon : n == "armor" ? Target::kArmor : n == "other" ? Target::kOther : Target::kNone;
		}

		[[nodiscard]] std::string CodeText(std::uint32_t a_code)
		{
			char c[5]{};
			std::memcpy(c, &a_code, 4);
			for (int i = 0; i < 4; ++i) {
				if (!std::isalnum(static_cast<unsigned char>(c[i]))) {
					return std::format("{:08X}", a_code);
				}
			}
			return c;
		}

		// ---------------------------------------------------- guarded engine reads
		// Structured exception handling only (no C++ objects in these): a wrong
		// guess about engine memory must not end the game.

		bool GuardedCopy(void* a_out, const void* a_from, std::size_t a_size) noexcept
		{
			__try {
				std::memcpy(a_out, a_from, a_size);
				return true;
			} __except (1) {
				return false;
			}
		}

		bool GuardedFormID(const void* a_form, std::uint32_t& a_id) noexcept
		{
			__try {
				a_id = static_cast<const RE::TESForm*>(a_form)->GetFormID();
				return true;
			} __except (1) {
				return false;
			}
		}

		bool GuardedTargetName(const Omod* a_mod, char* a_out, std::size_t a_size) noexcept
		{
			__try {
				const char* s = a_mod->name.c_str();
				if (!s) {
					return false;
				}
				std::size_t i = 0;
				for (; i + 1 < a_size && s[i]; ++i) {
					a_out[i] = s[i];
				}
				a_out[i] = 0;
				return true;
			} __except (1) {
				return false;
			}
		}

		bool GuardedFullName(Omod* a_mod, char* a_out, std::size_t a_size) noexcept
		{
			__try {
				const char* s = static_cast<RE::TESFullName*>(a_mod)->GetFullName();
				if (!s) {
					return false;
				}
				std::size_t i = 0;
				for (; i + 1 < a_size && s[i]; ++i) {
					a_out[i] = s[i];
				}
				a_out[i] = 0;
				return true;
			} __except (1) {
				return false;
			}
		}

		[[nodiscard]] bool IsLiveForm(const void* a_ptr, RE::FormType a_type)
		{
			std::uint32_t id = 0;
			if (!a_ptr || !GuardedFormID(a_ptr, id) || id == 0) {
				return false;
			}
			auto* form = RE::TESForm::LookupByID(id);
			return form == a_ptr && form->GetFormType() == a_type;
		}

		// --------------------------------------------------------------- forms

		[[nodiscard]] Omod* AsOmod(RE::TESForm* a_form)
		{
			return a_form && a_form->GetFormType() == RE::FormType::kOMOD ? static_cast<Omod*>(a_form) : nullptr;
		}

		// Load-order independent name of a form: its EditorID, else "id:XXXXXXXX".
		[[nodiscard]] std::string KeyOf(const RE::TESForm* a_form)
		{
			if (!a_form) {
				return {};
			}
			const auto id = static_cast<std::uint32_t>(a_form->GetFormID());
			if (const auto edid = EditorIDIndex::EditorIDOf(id); !edid.empty()) {
				return std::string{ edid };
			}
			if (const char* own = a_form->GetFormEditorID(); own && own[0]) {
				return own;
			}
			return std::format("id:{:08X}", id);
		}

		[[nodiscard]] RE::TESForm* FormOf(std::string_view a_key)
		{
			if (a_key.empty()) {
				return nullptr;
			}
			if (a_key.starts_with("id:")) {
				try {
					return RE::TESForm::LookupByID(static_cast<std::uint32_t>(std::stoul(std::string{ a_key.substr(3) }, nullptr, 16)));
				} catch (...) {
					return nullptr;
				}
			}
			return Forms::ByEditorID(a_key);
		}

		[[nodiscard]] bool ReadProps(Omod* a_mod, std::vector<Raw>& a_out)
		{
			a_out.clear();
			const auto n = a_mod->data.properties.size();
			if (n == 0) {
				return true;
			}
			const auto* data = a_mod->data.properties.data();
			if (n > kMaxProps || !data) {
				return false;
			}
			a_out.resize(n);
			return GuardedCopy(a_out.data(), data, n * sizeof(Property));
		}

		[[nodiscard]] std::uint32_t CodeOf(const Raw& a_raw)
		{
			std::uint32_t code = 0;
			std::memcpy(&code, a_raw.data() + offsetof(Property, propertyID), sizeof(code));
			return code;
		}

		constexpr std::size_t kTypeAt = offsetof(Property, type);

		// File value types (PluginForge omod.py): 0 int, 1 float, 2 bool, 3 string,
		// 4 form+int, 5 enum, 6 form+float.
		[[nodiscard]] int FileTypeOf(const Raw& a_raw)
		{
			return g_calibrated ? g_fileType[a_raw[kTypeAt]] : -1;
		}

		// A plain number the balance can rate and scale.
		[[nodiscard]] bool IsNumeric(const Raw& a_raw)
		{
			if (!g_valueAtZero) {
				return false;
			}
			return g_calibrated ? FileTypeOf(a_raw) == 1 : a_raw[kTypeAt] == 2;  // uncalibrated: CommonLibSF's "type 2 = float"
		}

		[[nodiscard]] bool IsFormValue(const Raw& a_raw)
		{
			const auto t = FileTypeOf(a_raw);
			return g_calibrated ? (t == 4 || t == 6) : a_raw[kTypeAt] == 4;
		}

		// 0 set, 1 multiply-add, 2 add; -1 when the operation byte is not known.
		[[nodiscard]] int OpOf(const Raw& a_raw)
		{
			return g_opAt >= 0 ? g_fileOp[a_raw[static_cast<std::size_t>(g_opAt)]] : -1;
		}

		[[nodiscard]] float ValueOf(const Raw& a_raw)
		{
			float value = 0.0f;
			std::memcpy(&value, a_raw.data(), sizeof(value));
			return value;
		}

		[[nodiscard]] std::uint64_t MagnitudeKey(const Raw& a_raw)
		{
			return static_cast<std::uint64_t>(CodeOf(a_raw)) | (static_cast<std::uint64_t>(static_cast<std::uint8_t>(OpOf(a_raw) + 1)) << 32);
		}

		// Four-letter code when calibration knows it, else the number.
		[[nodiscard]] std::string CodeName(std::uint32_t a_code)
		{
			const auto it = g_codes.find(a_code);
			return it != g_codes.end() ? it->second.fourcc : CodeText(a_code);
		}

		// "Damage physical +20%", "Ammo capacity +10", "00009003" when nothing is known.
		[[nodiscard]] std::string EffectText(const Raw& a_raw)
		{
			const auto  code = CodeOf(a_raw);
			const auto  it = g_codes.find(code);
			std::string text = CodeText(code);
			if (it != g_codes.end()) {
				text = it->second.name;
				for (const auto* prefix : { "weapon_", "armor_" }) {
					if (text.starts_with(prefix)) {
						text.erase(0, std::strlen(prefix));
					}
				}
				std::ranges::replace(text, '_', ' ');
				if (!text.empty()) {
					text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
				}
			}
			if (g_calibrated && IsNumeric(a_raw)) {
				const auto v = ValueOf(a_raw);
				switch (OpOf(a_raw)) {
					case 1: text += std::format(" {:+.0f}%", v * 100.0f); break;
					case 2: text += std::format(" {:+.3g}", v); break;
					case 0: text += std::format(" = {:.3g}", v); break;
					default: text += std::format(" {:.3g}", v); break;
				}
			}
			return text;
		}

		[[nodiscard]] Target TargetOf(Omod* a_mod)
		{
			char text[96]{};
			if (GuardedTargetName(a_mod, text, sizeof(text)) && text[0]) {
				const auto t = Lower(text);
				if (t.find("weap") != std::string::npos) {
					return Target::kWeapon;
				}
				if (t.find("armo") != std::string::npos) {
					return Target::kArmor;
				}
				if (t.find("instancedata") != std::string::npos) {
					return Target::kOther;
				}
			}
			// The field did not hold the target type name: go by the attach point.
			if (IsLiveForm(a_mod->attachPoint, RE::FormType::kKYWD)) {
				const auto ap = Lower(KeyOf(a_mod->attachPoint));
				if (ap.find("gun") != std::string::npos || ap.find("weapon") != std::string::npos || ap.find("melee") != std::string::npos) {
					return Target::kWeapon;
				}
				if (ap.find("armor") != std::string::npos || ap.find("suit") != std::string::npos || ap.find("helmet") != std::string::npos ||
					ap.find("pack") != std::string::npos || ap.find("apparel") != std::string::npos) {
					return Target::kArmor;
				}
			}
			return Target::kNone;
		}

		[[nodiscard]] std::string CategoryOf(Omod* a_mod)
		{
			return IsLiveForm(a_mod->attachPoint, RE::FormType::kKYWD) ? KeyOf(a_mod->attachPoint) : std::string{};
		}

		[[nodiscard]] std::string DisplayName(Omod* a_mod)
		{
			char text[128]{};
			if (GuardedFullName(a_mod, text, sizeof(text)) && text[0]) {
				return text;
			}
			return KeyOf(a_mod);
		}

		[[nodiscard]] bool SplitEffect(std::string_view a_id, std::string& a_source, std::size_t& a_index)
		{
			const auto hash = a_id.rfind('#');
			if (hash == std::string_view::npos || hash == 0 || hash + 1 >= a_id.size()) {
				return false;
			}
			a_source = std::string{ a_id.substr(0, hash) };
			try {
				a_index = static_cast<std::size_t>(std::stoul(std::string{ a_id.substr(hash + 1) }));
			} catch (...) {
				return false;
			}
			return true;
		}

		// The live property behind an effect id. a_code (when not 0) is the
		// property the effect was learned as: if the source mod was updated and
		// the list shifted, the first property with that code is taken instead.
		[[nodiscard]] bool Resolve(std::string_view a_id, std::uint32_t a_code, Raw& a_raw, Omod** a_source = nullptr)
		{
			std::string source;
			std::size_t index = 0;
			if (!SplitEffect(a_id, source, index)) {
				return false;
			}
			auto* mod = AsOmod(FormOf(source));
			if (!mod) {
				return false;
			}
			std::vector<Raw> props;
			if (!ReadProps(mod, props)) {
				return false;
			}
			if (index < props.size() && (a_code == 0 || CodeOf(props[index]) == a_code)) {
				a_raw = props[index];
			} else {
				const auto it = std::ranges::find_if(props, [&](const Raw& a_p) { return a_code != 0 && CodeOf(a_p) == a_code; });
				if (it == props.end()) {
					return false;
				}
				a_raw = *it;
			}
			if (a_source) {
				*a_source = mod;
			}
			return true;
		}

		// ------------------------------------------------------------- lookups

		[[nodiscard]] Assembly* FindAssembly(std::string_view a_id)
		{
			const auto it = std::ranges::find_if(g_assemblies, [&](const Assembly& a_a) { return a_a.id == a_id; });
			return it != g_assemblies.end() ? &*it : nullptr;
		}

		// "ap:<keyword EditorID>" names an attach point the items already have
		// (a vanilla or mod-added OMOD slot). An assembly put there replaces
		// the object mod sitting on it. Such slots are made on first use.
		[[nodiscard]] const SlotDef* FindSlot(std::string_view a_id)
		{
			const auto want = Lower(a_id);
			const auto it = std::ranges::find_if(g_slots, [&](const SlotDef& a_s) { return Lower(a_s.id) == want; });
			if (it != g_slots.end()) {
				return &*it;
			}
			if (!want.starts_with("ap:")) {
				return nullptr;
			}
			const std::string edid{ a_id.substr(3) };
			auto*             keyword = FormOf(edid);
			if (!keyword || keyword->GetFormType() != RE::FormType::kKYWD) {
				return nullptr;
			}
			SlotDef s;
			s.id = "ap:" + edid;
			s.name = edid;
			s.keywords.push_back(s.name);
			s.keywordIDs.push_back(static_cast<std::uint32_t>(keyword->GetFormID()));
			s.vanilla = true;
			g_slots.push_back(std::move(s));
			return &g_slots.back();
		}

		[[nodiscard]] const Learned* FindLearned(std::string_view a_id)
		{
			const auto it = g_learned.find(Lower(a_id));
			return it != g_learned.end() ? &it->second : nullptr;
		}

		[[nodiscard]] const Declared* FindDeclared(std::string_view a_id)
		{
			const auto want = Lower(a_id);
			const auto it = std::ranges::find_if(g_declared, [&](const Declared& a_d) { return Lower(a_d.id) == want; });
			return it != g_declared.end() ? &*it : nullptr;
		}

		// Learned, or declared as known from the start.
		[[nodiscard]] bool Knows(std::string_view a_id)
		{
			if (FindLearned(a_id)) {
				return true;
			}
			const auto* d = FindDeclared(a_id);
			return d && d->known;
		}

		[[nodiscard]] std::uint32_t SlotKeyword(const SlotDef& a_slot, int a_index)
		{
			if (a_slot.keywordIDs.empty()) {
				return 0;
			}
			const auto i = std::clamp<std::size_t>(a_index < 0 ? 0 : static_cast<std::size_t>(a_index), 0, a_slot.keywordIDs.size() - 1);
			return a_slot.keywordIDs[i];
		}

		[[nodiscard]] std::uint32_t RankLocked()
		{
			std::uint32_t rank = 1;
			for (std::size_t i = 0; i < g_ranks.size(); ++i) {
				if (g_xp >= g_ranks[i].xp) {
					rank = static_cast<std::uint32_t>(i + 1);
				}
			}
			return rank;
		}

		[[nodiscard]] const RankDef& RankDefLocked()
		{
			return g_ranks[std::min<std::size_t>(RankLocked(), g_ranks.size()) - 1];
		}

		[[nodiscard]] float BudgetLocked()
		{
			return g_ranks.empty() ? 0.0f : RankDefLocked().budget;
		}

		// Power one effect costs (see Balance).
		[[nodiscard]] float StrengthLocked(std::string_view a_id)
		{
			const auto key = Lower(a_id);
			if (const auto it = g_balance.effects.find(key); it != g_balance.effects.end()) {
				return std::max(0.0f, it->second);
			}
			if (key.find('#') == std::string::npos) {
				const auto* d = FindDeclared(a_id);
				return d && d->strength > 0.0f ? d->strength : g_balance.defaultStrength;
			}
			const auto* known = FindLearned(a_id);
			Raw         raw{};
			Omod*       source = nullptr;
			if (!Resolve(a_id, known ? known->code : 0, raw, &source)) {
				return g_balance.defaultStrength;  // source mod missing: it applies nothing
			}
			float      strength = g_balance.defaultStrength;
			const auto code = CodeOf(raw);
			if (IsNumeric(raw)) {
				const auto value = std::abs(ValueOf(raw));
				const auto it = g_magnitudes.find(MagnitudeKey(raw));
				if (it != g_magnitudes.end() && it->second.size() > 1) {
					const auto& all = it->second;
					const auto  below = static_cast<float>(std::ranges::lower_bound(all, value) - all.begin());
					const auto  share = std::clamp(below / static_cast<float>(all.size() - 1), 0.0f, 1.0f);
					strength = g_balance.minStrength + (g_balance.maxStrength - g_balance.minStrength) * share;
				}
			} else if (IsFormValue(raw)) {
				strength = g_balance.formStrength;
			}
			// A config may name the property by its four letters or by its number.
			auto mult = g_balance.codes.find(Lower(CodeName(code)));
			if (mult == g_balance.codes.end()) {
				mult = g_balance.codes.find(Lower(CodeText(code)));
			}
			if (mult != g_balance.codes.end()) {
				strength *= mult->second;
			}
			if (const auto it = g_balance.mods.find(Lower(KeyOf(source))); it != g_balance.mods.end()) {
				strength *= it->second;
			}
			return std::max(0.0f, strength);
		}

		[[nodiscard]] float PowerLocked(const Assembly& a_asm)
		{
			float total = 0.0f;
			for (const auto& id : a_asm.effects) {
				total += StrengthLocked(id);
			}
			return total;
		}

		// 1 = effects at full strength. Below 1 only in scale mode, when the
		// enchantment holds more power than the rank's budget.
		[[nodiscard]] float ScaleLocked(const Assembly& a_asm)
		{
			if (!g_balance.enabled || !g_balance.scale) {
				return 1.0f;
			}
			const auto power = PowerLocked(a_asm);
			const auto budget = BudgetLocked();
			return power > budget && power > 0.0f ? std::clamp(budget / power, g_balance.minScale, 1.0f) : 1.0f;
		}

		[[nodiscard]] EffectInfo InfoLocked(std::string_view a_id)
		{
			EffectInfo info;
			info.id = std::string{ a_id };
			const auto* known = FindLearned(a_id);
			if (known) {
				info.id = known->id;
				info.label = known->label;
				info.category = known->category;
				info.target = known->target;
			}
			if (a_id.find('#') == std::string_view::npos) {
				// Declared in a config file, not read from an OMOD.
				const auto* d = FindDeclared(a_id);
				if (!d) {
					info.state = EffectState::kMissing;  // the declaring mod is gone
					if (info.label.empty()) {
						info.label = info.id;
					}
					return info;
				}
				info.id = d->id;
				info.label = d->name;
				info.category = d->category;
				info.target = d->target;
				info.state = Knows(a_id) || !g_rules.importRequiresLearned ? EffectState::kActive : EffectState::kLocked;
				return info;
			}
			Raw   raw{};
			Omod* source = nullptr;
			if (!Resolve(a_id, known ? known->code : 0, raw, &source)) {
				info.state = EffectState::kMissing;
				if (info.label.empty()) {
					info.label = info.id;
				}
				return info;
			}
			info.label = std::format("{}: {}", DisplayName(source), EffectText(raw));
			if (!known) {
				info.category = CategoryOf(source);
				info.target = TargetOf(source);
			}
			info.state = known || !g_rules.importRequiresLearned ? EffectState::kActive : EffectState::kLocked;
			return info;
		}

		// --------------------------------------------------------------- pool

		[[nodiscard]] std::size_t HashRaw(std::size_t a_seed, const void* a_data, std::size_t a_size)
		{
			const auto* p = static_cast<const std::uint8_t*>(a_data);
			for (std::size_t i = 0; i < a_size; ++i) {
				a_seed = (a_seed ^ p[i]) * 1099511628211ull;
			}
			return a_seed;
		}

		void ClearEntry(PoolEntry& a_entry)
		{
			a_entry.assembly.clear();
			a_entry.content = 0;
			if (a_entry.mod) {
				a_entry.mod->data.properties.resize(0);  // shrinking never allocates
			}
		}

		// Writes the assembly's usable effects into its slot mod. False when it
		// has no slot mod or nothing usable.
		bool WriteEntry(Assembly& a_asm)
		{
			if (a_asm.pool < 0 || static_cast<std::size_t>(a_asm.pool) >= g_pool.size()) {
				return false;
			}
			auto& entry = g_pool[static_cast<std::size_t>(a_asm.pool)];
			std::vector<Raw> raws;
			std::size_t      declared = 0;  // carried by the mod as a marker; applied by ApplyDeclared
			const float      scale = ScaleLocked(a_asm);
			for (const auto& id : a_asm.effects) {
				const auto* known = FindLearned(id);
				if (!Knows(id) && g_rules.importRequiresLearned) {
					continue;  // locked
				}
				if (id.find('#') == std::string::npos) {
					declared += FindDeclared(id) ? 1 : 0;
					continue;
				}
				Raw raw{};
				if (Resolve(id, known ? known->code : 0, raw)) {
					// Weakening multiplies the number, which is only right for "+20%" and
					// "+5"; a property that sets a value is left alone. Without the
					// calibration mods the operation is unknown and nothing is scaled.
					if (scale < 1.0f && IsNumeric(raw) && (OpOf(raw) == 1 || OpOf(raw) == 2)) {
						const float value = ValueOf(raw) * scale;
						std::memcpy(raw.data(), &value, sizeof(value));
					}
					raws.push_back(raw);
				}
			}
			const auto n = static_cast<std::uint32_t>(std::min<std::size_t>({ raws.size(), entry.capacity, kMaxEffects }));
			auto&      props = entry.mod->data.properties;
			props.resize(n);  // n <= capacity: no allocation
			if (n > 0) {
				std::memcpy(props.data(), raws.data(), n * sizeof(Property));
			}
			const auto* slot = FindSlot(a_asm.slot);
			if (const auto id = slot ? SlotKeyword(*slot, a_asm.slotIndex) : 0u) {
				if (auto* kw = RE::TESForm::LookupByID(id); kw && kw->GetFormType() == RE::FormType::kKYWD) {
					entry.mod->attachPoint = static_cast<RE::BGSKeyword*>(kw);
					if (static_cast<std::size_t>(a_asm.pool) >= g_legacyCount) {
						const auto index = static_cast<std::size_t>(a_asm.slotIndex);
						if (index >= slot->keywords.size()) return false;
						DynamicForms::SetData(entry.mod, json{ { "assembly", a_asm.id },
							{ "armor", a_asm.target == Target::kArmor }, { "point", slot->keywords[index] } });
					}
				}
			}
			std::size_t content = HashRaw(14695981039346656037ull, raws.data(), n * sizeof(Property));
			content = HashRaw(content, a_asm.slot.data(), a_asm.slot.size());
			content = HashRaw(content, &a_asm.slotIndex, sizeof(a_asm.slotIndex));
			if (content != entry.content && entry.assembly == a_asm.id) {
				const bool carried = std::ranges::any_of(g_instances, [&](const InstanceRow& a_r) { return a_r.assembly == a_asm.id; });
				g_needsRefresh = g_needsRefresh || carried;
			}
			entry.assembly = a_asm.id;
			entry.content = content;
			return n > 0 || declared > 0;
		}

		void PatchAttachParents();

		// Only MA-owned points may be manufactured. A missing third-party
		// keyword must still fail instead of silently changing its meaning.
		void ResolvePoints(bool create)
		{
			bool changed = false;
			for (auto& slot : g_slots) {
				for (std::size_t i = 0; i < slot.keywords.size(); ++i) {
					const auto& name = slot.keywords[i];
					auto& id = slot.keywordIDs[i];
					if (slot.vanilla || !name.starts_with("MA_AP_") || (id && (id >> 24) != 0xFF)) continue;
					auto* kw = DynamicForms::Find(kOwner, name);
					if (!kw && create) kw = DynamicForms::CreateNew(kOwner, RE::FormType::kKYWD, json::object(), name);
					const auto next = kw && kw->GetFormType() == RE::FormType::kKYWD ?
						static_cast<std::uint32_t>(kw->GetFormID()) : 0u;
					changed |= next != id;
					id = next;
				}
			}
			if (changed && g_rules.patchAttachParents) PatchAttachParents();
		}

		int RuntimeEntry(const Assembly& a, bool create)
		{
			if (a.target != Target::kWeapon && a.target != Target::kArmor) return -1;
			const auto key = "assembly:" + a.id;
			auto* mod = AsOmod(DynamicForms::Find(kOwner, key));
			if (!mod && create) {
				mod = AsOmod(DynamicForms::CreateNew(kOwner, RE::FormType::kOMOD, json{ { "assembly", a.id } }, key));
			}
			if (!mod) return -1;
			mod->name = a.target == Target::kWeapon ? g_weaponType : g_armorType;
			static_cast<RE::TESFullName&>(*mod).fullName = std::string_view{ a.name };
			mod->data.properties.reserve(static_cast<std::uint32_t>(kMaxEffects));
			if (mod->data.properties.capacity() < kMaxEffects) return -1;
			for (std::size_t i = g_legacyCount; i < g_pool.size(); ++i) {
				if (g_pool[i].mod == mod) return static_cast<int>(i);
			}
			PoolEntry e;
			e.mod = mod;
			e.target = a.target;
			e.capacity = mod->data.properties.capacity();
			g_pool.push_back(std::move(e));
			return static_cast<int>(g_pool.size() - 1);
		}

		// After a load or reset: every slot mod back to empty, then the save's
		// bindings written again. Returns a hash of everything written.
		std::size_t RebindAllLocked(bool final = true)
		{
			for (auto& e : g_pool) {
				ClearEntry(e);
			}
			std::size_t all = 0;
			if (final) ResolvePoints(false);
			for (auto& a : g_assemblies) {
				if (a.dynamic) {
					a.pool = final ? RuntimeEntry(a, false) : -1;
					if (final && a.pool < 0) REX::WARN("[ModAssembly] missing dynamic form for '{}'.", a.id);
				}
				if (a.pool < 0) {
					continue;
				}
				const auto i = static_cast<std::size_t>(a.pool);
				if (i >= g_pool.size() || g_pool[i].target != a.target || !g_pool[i].assembly.empty()) {
					// The pool changed under the save (smaller plugin, other order):
					// the item keeps whatever mod it has; the assembly binds anew.
					REX::WARN("[ModAssembly] '{}' lost its slot mod #{}: re-apply it to its items.", a.name, a.pool);
					a.pool = -1;
					continue;
				}
				WriteEntry(a);
				all = HashRaw(all ^ g_pool[i].content, &i, sizeof(i));
			}
			return all;
		}

		void PatchAttachParents()
		{
			const auto keyword = [](std::uint32_t a_id) -> RE::BGSKeyword* {
				auto* kw = a_id ? RE::TESForm::LookupByID(a_id) : nullptr;
				return kw && kw->GetFormType() == RE::FormType::kKYWD ? static_cast<RE::BGSKeyword*>(kw) : nullptr;
			};
			const auto byName = [](const std::vector<std::string>& a_names) {
				std::vector<RE::BGSKeyword*> out;
				for (const auto& n : a_names) {
					if (auto* kw = Forms::ByEditorID(n); kw && kw->GetFormType() == RE::FormType::kKYWD) {
						out.push_back(static_cast<RE::BGSKeyword*>(kw));
					}
				}
				return out;
			};
			// One layout rule per slot, resolved once.
			struct Layout
			{
				std::uint8_t                 targets;
				bool                         filtered;
				bool                         allowBare;
				std::vector<RE::BGSKeyword*> add, need, remove;
			};
			std::vector<Layout> layouts;
			for (const auto& s : g_slots) {
				if (s.vanilla) {
					continue;  // the items have this attach point already
				}
				Layout l{ s.targets, !s.itemKeywords.empty(), s.allowBare && !s.itemKeywords.empty(), {}, byName(s.itemKeywords), byName(s.remove) };
				for (const auto id : s.keywordIDs) {
					if (auto* kw = keyword(id)) {
						l.add.push_back(kw);
					}
				}
				if (!l.add.empty()) {
					layouts.push_back(std::move(l));
				}
			}
			if (layouts.empty()) {
				return;
			}
			// Keywords of an item, read with the array checked first.
			const auto itemHas = [](RE::BGSKeywordForm& a_form, const std::vector<RE::BGSKeyword*>& a_any) {
				const auto n = a_form.keywords.size();
				const auto* data = a_form.keywords.data();
				if (n == 0 || n > 256 || !data) {
					return false;
				}
				std::vector<RE::BGSKeyword*> own(n);
				if (!GuardedCopy(own.data(), data, n * sizeof(RE::BGSKeyword*))) {
					return false;
				}
				return std::ranges::any_of(a_any, [&](RE::BGSKeyword* a_kw) { return std::ranges::find(own, a_kw) != own.end(); });
			};
			std::vector<RE::TESForm*> items;
			const bool walked = EngineTables::ForEachForm([&](RE::TESForm& a_form) {
				const auto type = a_form.GetFormType();
				if (type == RE::FormType::kWEAP || type == RE::FormType::kARMO) {
					items.push_back(&a_form);
				}
			});
			if (!walked) {
				REX::WARN("[ModAssembly] form table not readable: items get no assembly slots, attaching will be refused by the game.");
				return;
			}
			std::size_t patched = 0, skipped = 0, bare = 0, removed = 0;
			static std::unordered_set<RE::TESFormID> originallyBareArmor;
			for (auto* form : items) {
				auto& parents = form->GetFormType() == RE::FormType::kWEAP ?
				                    static_cast<RE::TESObjectWEAP*>(form)->attachParents :
				                    static_cast<RE::TESObjectARMO*>(form)->attachParents;
				// Check the array before trusting it: begin <= end <= capacity, a
				// sane size, and every entry a live keyword.
				struct Triplet
				{
					RE::BGSKeyword** begin;
					RE::BGSKeyword** end;
					RE::BGSKeyword** cap;
				} t{};
				auto* view = static_cast<RE::BGSTypedKeywordValueArray<RE::KeywordType::kAttachPoint>*>(&parents);
				if (!GuardedCopy(&t, view, sizeof(t))) {
					++skipped;
					continue;
				}
				const bool wasBare = t.begin == t.end;
				// A truly empty triplet is valid. Never patch a partially null or malformed one.
				if ((!t.begin && (t.end || t.cap)) || (t.begin && (!t.end || !t.cap))) {
					++skipped;
					continue;
				}
				const auto n = wasBare ? 0u : static_cast<std::size_t>(t.end - t.begin);
				if (t.end < t.begin || t.cap < t.end || n > 64) {
					++skipped;
					continue;
				}
				bool sound = true;
				for (std::size_t i = 0; i < n && sound; ++i) {
					RE::BGSKeyword* kw = nullptr;
					sound = GuardedCopy(&kw, t.begin + i, sizeof(kw)) && IsLiveForm(kw, RE::FormType::kKYWD);
				}
				if (!sound) {
					++skipped;
					continue;
				}
				const bool    weapon = form->GetFormType() == RE::FormType::kWEAP;
				if (wasBare && !weapon) originallyBareArmor.insert(form->GetFormID());
				const bool restrictedBare = wasBare || (!weapon && originallyBareArmor.contains(form->GetFormID()));
				auto&         ownKeywords = weapon ? static_cast<RE::BGSKeywordForm&>(*static_cast<RE::TESObjectWEAP*>(form)) :
				                                     static_cast<RE::BGSKeywordForm&>(*static_cast<RE::TESObjectARMO*>(form));
				bool          touched = false;
				for (const auto& l : layouts) {
					if (restrictedBare && (weapon || !l.allowBare)) continue;
					if (!(l.targets & (weapon ? kForWeapons : kForArmor))) {
						continue;
					}
					if (l.filtered && !itemHas(ownKeywords, l.need)) {
						continue;
					}
					for (auto* kw : l.add) {
						touched = view->AddKeyword(kw) || touched;
					}
					for (auto* kw : l.remove) {
						if (view->RemoveKeyword(kw)) {
							touched = true;
							++removed;
						}
					}
				}
				patched += touched ? 1 : 0;
				if (wasBare && !touched) ++bare;
			}
			REX::INFO("[ModAssembly] slot layouts: {} rule(s) applied to {} moddable weapon/armor form(s), {} vanilla attach point(s) swapped out; {} without mods left alone, {} skipped (array not as expected).",
				layouts.size(), patched, removed, bare, skipped);
		}

		// ---------------------------------------------------------- inventory

		// Attached mods of one inventory stack. ExtraObjectInstance is not in this
		// CommonLibSF; layout measured live on 1.16.244 (ArcaneConduit Parts.cpp):
		// after the BSExtraData header u32 count, u32 capacity, entries of 16
		// bytes with the attached mod's form at +0.
		bool ModsOf(RE::ExtraDataList* a_extra, std::vector<RE::TESForm*>& a_out)
		{
			if (!a_extra || !a_extra->HasType(RE::ExtraDataType::kObjectInstance)) {
				return true;
			}
			auto* extra = a_extra->GetByType(RE::ExtraDataType::kObjectInstance);
			if (!extra) {
				return false;
			}
			struct Header
			{
				std::uint32_t       count;
				std::uint32_t       capacity;
				const std::uint8_t* entries;
			} h{};
			const auto* raw = reinterpret_cast<const std::uint8_t*>(extra);
			if (!GuardedCopy(&h, raw + sizeof(RE::BSExtraData), sizeof(h)) || h.count > 64 || h.count > h.capacity || (h.count && !h.entries)) {
				return false;
			}
			for (std::uint32_t i = 0; i < h.count; ++i) {
				void* mod = nullptr;
				if (GuardedCopy(&mod, h.entries + static_cast<std::size_t>(i) * 16, sizeof(mod)) && IsLiveForm(mod, RE::FormType::kOMOD)) {
					a_out.push_back(static_cast<RE::TESForm*>(mod));
				} else return false;
			}
			return true;
		}

		// What the player carries replaces the recorded rows for the player, so
		// sold, dropped or stripped items leave the list on their own.
		void SyncPlayerInstances()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			std::vector<InstanceRow> found;
			player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				std::vector<RE::TESForm*> mods;
				for (const auto& stack : a_item.stacks) {
					ModsOf(stack.extra.get(), mods);
				}
				for (auto* mod : mods) {
					for (const auto& e : g_pool) {
						if (e.mod == mod && !e.assembly.empty()) {
							InstanceRow row{ e.assembly, kPlayerRef, KeyOf(a_item.object) };
							const bool dup = std::ranges::any_of(found, [&](const InstanceRow& a_r) { return a_r.assembly == row.assembly && a_r.itemKey == row.itemKey; });
							if (!dup) {
								found.push_back(std::move(row));
							}
						}
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			std::erase_if(g_instances, [](const InstanceRow& a_r) { return a_r.holder == kPlayerRef; });
			g_instances.insert(g_instances.end(), found.begin(), found.end());
		}

		// Declared effects change actor values on the player while an item with
		// the assembly is equipped. The wanted total per value is worked out
		// from what is equipped now and only the difference is applied, so the
		// saved g_applied and the character's values stay in step across loads.
		void ApplyDeclared()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || (g_declared.empty() && g_applied.empty())) {
				return;
			}
			std::unordered_map<std::string, float> want;
			if (!g_declared.empty()) {
				player->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
					if (!a_item.object || !a_item.IsEquipped()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					std::vector<RE::TESForm*> mods;
					for (const auto& stack : a_item.stacks) {
						ModsOf(stack.extra.get(), mods);
					}
					for (auto* mod : mods) {
						const auto entry = std::ranges::find_if(g_pool, [&](const PoolEntry& a_e) { return a_e.mod == mod && !a_e.assembly.empty(); });
						const auto* assembly = entry != g_pool.end() ? FindAssembly(entry->assembly) : nullptr;
						if (!assembly) {
							continue;
						}
						for (const auto& id : assembly->effects) {
							const auto* d = id.find('#') == std::string::npos ? FindDeclared(id) : nullptr;
							if (!d || (!Knows(id) && g_rules.importRequiresLearned)) {
								continue;
							}
							for (const auto& v : d->values) {
								if (!v.derived) want[v.av] += v.amount;
							}
						}
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			for (const auto& [av, amount] : g_applied) {
				want.try_emplace(av, 0.0f);  // no longer wanted: take it back
			}
			for (const auto& [av, amount] : want) {
				const float have = g_applied.contains(av) ? g_applied[av] : 0.0f;
				const float delta = amount - have;
				if (delta > -0.0001f && delta < 0.0001f) {
					continue;
				}
				const auto handle = DynamicAV::Find(av);
				if (handle == DynamicAV::kNone || !DynamicAV::Mod(player, handle, delta)) {
					continue;  // value not declared (its mod is gone): try again later
				}
				if (amount == 0.0f) {
					g_applied.erase(av);
				} else {
					g_applied[av] = amount;
				}
			}
		}

		float EquippedDerivedLocked(RE::TESObjectREFR* wearer, std::string_view value)
		{
			if (!wearer || !g_enabled || g_loading || g_declared.empty() || g_assemblies.empty()) return 0.0f;
			const auto key = Lower(value);
			float total = 0.0f;
			std::unordered_set<RE::TESFormID> countedArmor;
			wearer->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
				if (!item.object || !item.IsEquipped() || item.object->GetFormType() != RE::FormType::kARMO)
					return RE::BSContainer::ForEachResult::kContinue;
				if (!countedArmor.insert(item.object->GetFormID()).second)
					return RE::BSContainer::ForEachResult::kContinue;
				// Entries are grouped by instance data. If stacks disagree, only mods
				// shared by every stack can be proven worn. Never count spare copies.
				std::vector<RE::TESForm*> common;
				bool first = true;
				for (const auto& stack : item.stacks) {
					if (!stack.count) continue;
					std::vector<RE::TESForm*> mods;
					ModsOf(stack.extra.get(), mods);
					if (first) {
						for (auto* m : mods)
							if (std::ranges::find(common, m) == common.end()) common.push_back(m);
						first = false;
					} else {
						std::erase_if(common, [&](auto* m) { return std::ranges::find(mods, m) == mods.end(); });
					}
				}
				for (auto* mod : common) {
					const auto entry = std::ranges::find_if(g_pool, [&](const PoolEntry& e) { return e.mod == mod && !e.assembly.empty(); });
					const auto* a = entry != g_pool.end() ? FindAssembly(entry->assembly) : nullptr;
					if (!a || a->target != Target::kArmor) continue;
					if (g_balance.enabled && !g_balance.scale && PowerLocked(*a) > BudgetLocked() + 0.001f) continue;
					const float scale = ScaleLocked(*a);
					for (const auto& id : a->effects) {
						const auto* d = FindDeclared(id);
						if (!d || d->target != Target::kArmor || (!Knows(id) && g_rules.importRequiresLearned)) continue;
						if (!d->requiredSlot.empty() && a->slot != d->requiredSlot) continue;
						for (const auto& v : d->values)
							if (v.derived && Lower(v.av) == key) total += v.amount * scale;
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return std::isfinite(total) ? total : 0.0f;
		}

		// --------------------------------------------------------- persistence

		[[nodiscard]] std::string StemOf(std::string_view a_raw)
		{
			std::string s{ a_raw };
			if (const auto slash = s.find_last_of("\\/"); slash != std::string::npos) {
				s.erase(0, slash + 1);
			}
			if (const auto dot = s.find_last_of('.'); dot != std::string::npos && dot > 0) {
				s.erase(dot);
			}
			for (char& c : s) {
				const auto u = static_cast<unsigned char>(c);
				if (u < 0x20 || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
					c = '_';
				}
			}
			return s;
		}

		[[nodiscard]] std::string MostRecentStem()
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			return mgr && mgr->mostRecentSaveGame ? StemOf(mgr->mostRecentSaveGame) : std::string{};
		}

		// Newest .sfs in Documents/My Games/Starfield/Saves written within a_maxAgeSec.
		[[nodiscard]] std::string NewestSaveStem(int a_maxAgeSec)
		{
			char* profile = nullptr;
			if (_dupenv_s(&profile, nullptr, "USERPROFILE") != 0 || !profile) {
				return {};
			}
			const fs::path dir = fs::path(profile) / "Documents" / "My Games" / "Starfield" / "Saves";
			std::free(profile);
			std::error_code    ec;
			fs::path           best;
			fs::file_time_type bestTime{};
			for (const auto& e : fs::directory_iterator(dir, ec)) {
				if (e.path().extension() != ".sfs") {
					continue;
				}
				const auto t = e.last_write_time(ec);
				if (!ec && (best.empty() || t > bestTime)) {
					best = e.path();
					bestTime = t;
				}
			}
			if (best.empty() || fs::file_time_type::clock::now() - bestTime > std::chrono::seconds(a_maxAgeSec)) {
				return {};
			}
			return StemOf(best.filename().string());
		}

		// 1.16.244 facts (DynamicForms / DynamicAV bot runs, 2026-12-09): on a cold
		// launch the manager has no name at load begin, so the .sfs the game
		// opened is asked first.
		[[nodiscard]] std::string LoadedStem()
		{
			if (auto spied = SaveFileSpy::LastOpenedStem(); !spied.empty()) {
				return spied;
			}
			return MostRecentStem();
		}

		[[nodiscard]] std::string WrittenStem()
		{
			auto stem = MostRecentStem();
			return stem.empty() ? NewestSaveStem(120) : stem;
		}

		[[nodiscard]] fs::path LocalDir()
		{
			char* local = nullptr;
			if (_dupenv_s(&local, nullptr, "LOCALAPPDATA") != 0 || !local) {
				return {};
			}
			fs::path p = fs::path(local) / "MadScience" / "ModAssembly";
			std::free(local);
			return p;
		}

		[[nodiscard]] fs::path SidecarPath(std::string_view a_stem)
		{
			const auto dir = LocalDir();
			return a_stem.empty() || dir.empty() ? fs::path{} : dir / (std::string{ a_stem } + ".json");
		}

		[[nodiscard]] std::string SafeFile(std::string_view a_name)
		{
			std::string s;
			for (const char c : a_name) {
				if (std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '_' || c == '-') {
					s += c;
				}
			}
			while (!s.empty() && s.back() == ' ') {
				s.pop_back();
			}
			return s.substr(0, 64);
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
					REX::WARN("[ModAssembly] cannot write {}", a_path.string());
					return;
				}
				out << a_doc.dump(1);
			}
			fs::rename(tmp, a_path, ec);
			if (ec) {
				REX::WARN("[ModAssembly] cannot replace {}: {}", a_path.string(), ec.message());
			}
		}

		[[nodiscard]] std::optional<json> ReadFile(const fs::path& a_path)
		{
			std::error_code ec;
			if (a_path.empty() || !fs::exists(a_path, ec)) {
				return std::nullopt;
			}
			std::ifstream in(a_path, std::ios::binary);
			try {
				return json::parse(in);
			} catch (const std::exception& e) {
				REX::WARN("[ModAssembly] {}: {}", a_path.string(), e.what());
				return std::nullopt;
			}
		}

		[[nodiscard]] json EffectJson(const Learned& a_e)
		{
			return json{ { "id", a_e.id }, { "label", a_e.label }, { "category", a_e.category },
				{ "target", TargetName(a_e.target) }, { "code", CodeText(a_e.code) } };
		}

		[[nodiscard]] Learned EffectFromJson(const json& a_row)
		{
			Learned e;
			e.id = a_row.value("id", std::string{});
			e.label = a_row.value("label", e.id);
			e.category = a_row.value("category", std::string{});
			e.target = TargetFromName(a_row.value("target", std::string{}));
			const auto code = a_row.value("code", std::string{});
			if (code.size() == 4) {
				std::memcpy(&e.code, code.data(), 4);
			} else if (code.size() == 8) {
				try {
					e.code = static_cast<std::uint32_t>(std::stoul(code, nullptr, 16));
				} catch (...) {
				}
			}
			return e;
		}

		[[nodiscard]] json AssemblyJson(const Assembly& a_a, bool a_blueprint)
		{
			json effects = json::array();
			for (const auto& id : a_a.effects) {
				if (const auto* known = FindLearned(id)) {
					effects.push_back(EffectJson(*known));
				} else {
					effects.push_back(json{ { "id", id } });
				}
			}
			json doc{ { "name", a_a.name }, { "slot", a_a.slot }, { "target", TargetName(a_a.target) }, { "effects", std::move(effects) } };
			doc["slotIndex"] = a_a.slotIndex;
			if (!a_blueprint) {
				doc["id"] = a_a.id;
				doc["pool"] = a_a.dynamic ? -1 : a_a.pool;
				doc["dynamic"] = a_a.dynamic;
				doc["revision"] = a_a.revision;
			}
			return doc;
		}

		[[nodiscard]] json StateLocked()
		{
			json learned = json::array();
			for (const auto& [key, e] : g_learned) {
				learned.push_back(EffectJson(e));
			}
			json assemblies = json::array();
			for (const auto& a : g_assemblies) {
				assemblies.push_back(AssemblyJson(a, false));
			}
			json instances = json::array();
			for (const auto& r : g_instances) {
				instances.push_back(json{ { "assembly", r.assembly }, { "holder", std::format("{:08X}", r.holder) }, { "item", r.itemKey } });
			}
			json applied = json::object();
			for (const auto& [av, amount] : g_applied) {
				applied[av] = amount;
			}
			return json{ { "schema", kSchema }, { "learnedEffects", std::move(learned) }, { "assemblies", std::move(assemblies) },
				{ "instances", std::move(instances) }, { "appliedValues", std::move(applied) }, { "progress", json{ { "experience", g_xp } } } };
		}

		void ResetLocked()
		{
			g_learned.clear();
			g_assemblies.clear();
			g_pool.resize(g_legacyCount);
			g_instances.clear();
			g_applied.clear();  // the values live in the character's own data, which is replaced too
			g_xp = 0.0f;
			g_needsRefresh = false;
			for (auto& e : g_pool) {
				ClearEntry(e);
			}
		}

		void AdoptLocked(const json& a_doc)
		{
			for (const auto& row : a_doc.value("learnedEffects", json::array())) {
				auto e = EffectFromJson(row);
				if (!e.id.empty()) {
					g_learned[Lower(e.id)] = std::move(e);
				}
			}
			for (const auto& row : a_doc.value("assemblies", json::array())) {
				Assembly a;
				a.id = row.value("id", std::string{});
				a.name = row.value("name", std::string{});
				a.slot = Lower(row.value("slot", std::string{}));
				a.slotIndex = row.value("slotIndex", 0);
				a.target = TargetFromName(row.value("target", std::string{}));
				a.dynamic = row.value("dynamic", false);
				a.pool = a.dynamic ? -1 : row.value("pool", -1);
				if (a.pool >= static_cast<int>(g_legacyCount)) a.pool = -1;
				a.revision = row.value("revision", 0u);
				for (const auto& e : row.value("effects", json::array())) {
					if (auto id = e.is_string() ? e.get<std::string>() : e.value("id", std::string{}); !id.empty()) {
						a.effects.push_back(std::move(id));
					}
				}
				if (!a.id.empty() && !FindAssembly(a.id)) {
					g_assemblies.push_back(std::move(a));
				}
			}
			for (const auto& row : a_doc.value("instances", json::array())) {
				InstanceRow r;
				r.assembly = row.value("assembly", std::string{});
				r.itemKey = row.value("item", std::string{});
				try {
					r.holder = static_cast<std::uint32_t>(std::stoul(row.value("holder", std::string{ "0" }), nullptr, 16));
				} catch (...) {
				}
				if (!r.assembly.empty() && !r.itemKey.empty()) {
					g_instances.push_back(std::move(r));
				}
			}
			if (const auto applied = a_doc.find("appliedValues"); applied != a_doc.end() && applied->is_object()) {
				for (const auto& [av, amount] : applied->items()) {
					if (amount.is_number()) {
						g_applied[av] = amount.get<float>();
					}
				}
			}
			if (const auto progress = a_doc.find("progress"); progress != a_doc.end() && progress->is_object()) {
				g_xp = progress->value("experience", 0.0f);
			}
		}

		// Reads the save's sidecar and binds its assemblies to their slot mods.
		// Returns the hash of what the slot mods now hold.
		std::size_t Restore(const std::string& a_stem, bool a_log)
		{
			const auto doc = ReadFile(SidecarPath(a_stem));
			std::lock_guard lock(g_lock);
			ResetLocked();
			g_currentStem = a_stem;
			if (auto* mgr = RE::BGSSaveLoadManager::GetSingleton()) {
				g_playerID = mgr->currentPlayerID;
			}
			if (!doc) {
				if (a_log) {
					REX::INFO("[ModAssembly] no sidecar for '{}': nothing learned, no assemblies.", a_stem);
				}
				return 0;
			}
			AdoptLocked(*doc);
			const auto content = RebindAllLocked(a_log);
			if (a_log) {
				std::size_t missing = 0;
				for (const auto& a : g_assemblies) {
					for (const auto& id : a.effects) {
						missing += InfoLocked(id).state == EffectState::kMissing ? 1 : 0;
					}
				}
				REX::INFO("[ModAssembly] restored '{}': {} learned effect(s), {} assembl(ies), {} instance(s), {} effect(s) missing their source mod.",
					a_stem, g_learned.size(), g_assemblies.size(), g_instances.size(), missing);
			}
			return content;
		}

		void CallScript(const char* a_function)
		{
			const auto game = RE::GameVM::GetSingleton();
			auto*      vm = game ? game->GetVM() : nullptr;
			if (!vm) {
				return;
			}
			const RE::BSFixedString script{ kScript };
			const RE::BSFixedString fn{ a_function };
			vm->DispatchStaticCall(
				script, fn,
				[](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					return true;
				},
				nullptr, 0);
		}

		void AfterLoad()
		{
			const auto stem = LoadedStem();
			const auto content = Restore(stem, true);
			std::lock_guard lock(g_lock);
			g_loading = false;
			g_beforeLoad = json{};
			g_lastLoad = std::chrono::steady_clock::now();
			// The slot mods were filled from the sidecar when the load began. If
			// that guess held the same data, the engine built the items with the
			// right properties and nothing needs re-attaching.
			g_needsRefresh = !g_instances.empty() && content != g_preBindContent;
			if (g_needsRefresh) {
				REX::INFO("[ModAssembly] slot mods changed during the load: asking {}.RefreshPlayer to re-attach {} instance(s).", kScript, g_instances.size());
				CallScript("RefreshPlayer");
			}
		}

		[[nodiscard]] bool IsSaveOp(RE::SaveLoadEvent::OpType a_op)
		{
			using Op = RE::SaveLoadEvent::OpType;
			return a_op == Op::kAutosave || a_op == Op::kQuicksave || a_op == Op::kManualSave || a_op == Op::kExitSaveToMainMenu ||
			       a_op == Op::kExitSaveToDesktop;
		}

		[[nodiscard]] bool IsLoadOp(RE::SaveLoadEvent::OpType a_op)
		{
			using Op = RE::SaveLoadEvent::OpType;
			return a_op == Op::kLoadMostRecent || a_op == Op::kQuickload || a_op == Op::kLoad || a_op == Op::kLoadNamedFile;
		}

		// Same event handling as DynamicAV: SFSE kPreLoadGame never arrives and
		// save ops never report kSaveCompleted on 1.16.244 (any status after
		// kBegin that is not kFailed means the save was written).
		class SaveLoadSink final : public RE::BSTEventSink<RE::SaveLoadEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::SaveLoadEvent& a_event, RE::BSTEventSource<RE::SaveLoadEvent>*) override
			{
				using Status = RE::SaveLoadEvent::Status;
				const bool save = IsSaveOp(a_event.opType);
				const bool load = IsLoadOp(a_event.opType);
				if (save && a_event.status == Status::kBegin) {
					std::lock_guard lock(g_lock);
					g_pendingSave = StateLocked();
				} else if (save && a_event.status != Status::kFailed) {
					json doc;
					{
						std::lock_guard lock(g_lock);
						doc = std::move(g_pendingSave);
						g_pendingSave = json{};
					}
					if (!doc.is_null()) {
						const auto stem = WrittenStem();
						WriteFile(SidecarPath(stem), doc);
						std::lock_guard lock(g_lock);
						g_currentStem = stem;
						REX::INFO("[ModAssembly] save written: sidecar '{}'.", stem);
					}
				} else if (load && a_event.status == Status::kBegin) {
					// Best guess at the save being loaded, so the engine reads the
					// items with their slot mods already filled.
					{
						std::lock_guard lock(g_lock);
						g_loading = true;
						g_beforeLoad = StateLocked();  // put back if the load fails
						g_beforeLoadStem = g_currentStem;
					}
					const auto content = Restore(LoadedStem(), false);
					std::lock_guard lock(g_lock);
					g_preBindContent = content;
				} else if (load && a_event.status == Status::kLoadSucceeded) {
					if (MainThread::Available()) {
						MainThread::Post([]() { AfterLoad(); });
					} else {
						AfterLoad();
					}
				} else if (load && (a_event.status == Status::kFailed || a_event.status == Status::kLoadDispatchRefused)) {
					std::lock_guard lock(g_lock);
					g_loading = false;
					if (!g_beforeLoad.is_null()) {
						ResetLocked();
						AdoptLocked(g_beforeLoad);
						RebindAllLocked();
						g_currentStem = g_beforeLoadStem;
						g_beforeLoad = json{};
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		SaveLoadSink g_saveSink;

		void Tick()
		{
			using Clock = std::chrono::steady_clock;
			static auto last = Clock::now();
			const auto  now = Clock::now();
			if (now - last < std::chrono::seconds(1)) {
				return;
			}
			last = now;
			std::lock_guard lock(g_lock);
			if (g_loading) {
				return;
			}
			// A new game has no load event: the player id changes instead.
			if (auto* mgr = RE::BGSSaveLoadManager::GetSingleton(); mgr && mgr->currentPlayerID != g_playerID) {
				g_playerID = mgr->currentPlayerID;
				// The id may settle a moment after the load event: that is the
				// loaded character, not a new one.
				if (now - g_lastLoad < std::chrono::seconds(60)) {
					return;
				}
				if (!g_learned.empty() || !g_assemblies.empty()) {
					REX::INFO("[ModAssembly] new character: starting empty.");
				}
				ResetLocked();
				g_currentStem.clear();
				return;
			}
			if (std::ranges::any_of(g_pool, [](const PoolEntry& a_e) { return !a_e.assembly.empty(); })) {
				SyncPlayerInstances();
			}
			ApplyDeclared();
		}

		// -------------------------------------------------------------- config

		void DefaultConfig()
		{
			g_slots.clear();
			const char* names[] = { "Enchantment", "Core", "Catalyst", "Matrix", "Conduit", "Trait", "Utility" };
			for (std::size_t i = 0; i < std::size(names); ++i) {
				SlotDef s;
				s.id = Lower(names[i]);
				s.name = names[i];
				s.keywords = { std::format("MA_AP_{:02d}", i) };
				g_slots.push_back(std::move(s));
			}
			g_declared.clear();
			g_ranks = {
				RankDef{ 0.0f, 1, false, 4.0f },     // 1: extract, single-effect assemblies
				RankDef{ 100.0f, 2, false, 7.0f },   // 2: combine two
				RankDef{ 300.0f, 3, false, 11.0f },  // 3: combine three
				RankDef{ 700.0f, 4, true, 16.0f },   // 4: effects from different attach points
				RankDef{ 1500.0f, 6, true, 24.0f },  // 5: advanced hybrids
			};
			g_balance = Balance{};
			g_recipes.clear();
			g_rules = Rules{};
		}

		[[nodiscard]] std::vector<CostRow> CostRows(const json& a_rows)
		{
			std::vector<CostRow> out;
			if (!a_rows.is_array()) {
				return out;
			}
			for (const auto& r : a_rows) {
				CostRow c{ r.value("item", std::string{}), r.value("count", 1u) };
				if (!c.item.empty() && c.count > 0) {
					out.push_back(std::move(c));
				}
			}
			return out;
		}

		void AdoptConfig(const json& a_doc, const std::string& a_source)
		{
			for (const auto& row : a_doc.value("slots", json::array())) {
				const auto strings = [&](const char* a_key) {
					std::vector<std::string> out;
					if (const auto it = row.find(a_key); it != row.end() && it->is_array()) {
						for (const auto& v : *it) {
							if (v.is_string() && !v.get<std::string>().empty()) {
								out.push_back(v.get<std::string>());
							}
						}
					}
					return out;
				};
				SlotDef s;
				s.id = Lower(row.value("id", std::string{}));
				s.name = row.value("name", std::string{});
				s.keywords = strings("keywords");
				if (auto one = row.value("keyword", std::string{}); !one.empty()) {
					s.keywords.insert(s.keywords.begin(), std::move(one));
				}
				s.itemKeywords = strings("itemKeywords");
				s.remove = strings("remove");
				s.allowBare = row.value("allowBare", false);
				if (const auto targets = strings("targets"); !targets.empty()) {
					s.targets = 0;
					for (const auto& t : targets) {
						const auto kind = TargetFromName(t);
						s.targets |= kind == Target::kWeapon ? kForWeapons : kind == Target::kArmor ? kForArmor : 0;
					}
				}
				if (s.id.empty() || s.keywords.empty()) {
					REX::WARN("[ModAssembly] {}: a slot needs 'id' and 'keyword' (or 'keywords').", a_source);
					continue;
				}
				if (s.name.empty()) {
					s.name = s.id;
				}
				const auto it = std::ranges::find_if(g_slots, [&](const SlotDef& a_s) { return a_s.id == s.id; });
				if (it != g_slots.end()) {
					*it = std::move(s);
				} else {
					g_slots.push_back(std::move(s));
				}
			}
			for (const auto& row : a_doc.value("effects", json::array())) {
				Declared d;
				d.id = row.value("id", std::string{});
				d.name = row.value("name", d.id);
				d.category = row.value("category", std::string{});
				d.target = TargetFromName(row.value("target", std::string{}));
				d.known = row.value("known", false);
				d.requiredSlot = Lower(row.value("requiredSlot", std::string{}));
				d.strength = row.value("strength", 0.0f);
				if (const auto sources = row.find("sources"); sources != row.end() && sources->is_array()) {
					for (const auto& s : *sources) {
						if (s.is_string()) {
							d.sources.push_back(s.get<std::string>());
						}
					}
				}
				for (const auto& v : row.value("values", json::array())) {
					ValueRow value{ v.value("av", std::string{}), v.value("mod", 0.0f), v.value("derived", false) };
					if (!value.av.empty() && std::isfinite(value.amount) && value.amount != 0.0f) {
						d.values.push_back(std::move(value));
					}
				}
				if (d.id.empty() || d.id.find('#') != std::string::npos || (d.target != Target::kWeapon && d.target != Target::kArmor)) {
					REX::WARN("[ModAssembly] {}: an effect needs 'id' (without '#') and 'target' weapon or armor.", a_source);
					continue;
				}
				const auto want = Lower(d.id);
				std::erase_if(g_declared, [&](const Declared& a_d) { return Lower(a_d.id) == want; });
				g_declared.push_back(std::move(d));
			}
			if (const auto ranks = a_doc.find("ranks"); ranks != a_doc.end() && ranks->is_array() && !ranks->empty()) {
				g_ranks.clear();
				for (const auto& row : *ranks) {
					g_ranks.push_back(RankDef{ row.value("xp", 0.0f),
						std::clamp<std::uint32_t>(row.value("maxEffects", 1u), 1u, static_cast<std::uint32_t>(kMaxEffects)),
						row.value("crossCategory", false), row.value("budget", 0.0f) });
				}
				std::ranges::sort(g_ranks, {}, &RankDef::xp);
				for (std::size_t i = 0; i < g_ranks.size(); ++i) {
					if (g_ranks[i].budget <= 0.0f) {
						g_ranks[i].budget = 4.0f + 4.0f * static_cast<float>(i);
					}
				}
			}
			for (const auto& row : a_doc.value("recipes", json::array())) {
				RecipeDef r;
				r.id = row.value("id", std::string{});
				r.target = TargetFromName(row.value("target", std::string{}));
				r.slot = Lower(row.value("slot", std::string{}));
				r.cost = CostRows(row.value("cost", json::array()));
				r.perEffect = CostRows(row.value("perEffect", json::array()));
				if (r.id.empty()) {
					REX::WARN("[ModAssembly] {}: a recipe needs 'id'.", a_source);
					continue;
				}
				std::erase_if(g_recipes, [&](const RecipeDef& a_r) { return a_r.id == r.id; });
				g_recipes.push_back(std::move(r));
			}
			if (const auto balance = a_doc.find("balance"); balance != a_doc.end() && balance->is_object()) {
				g_balance.enabled = balance->value("enabled", g_balance.enabled);
				if (const auto mode = balance->value("mode", std::string{}); !mode.empty()) {
					g_balance.scale = Lower(mode) == "scale";
				}
				g_balance.minStrength = balance->value("minStrength", g_balance.minStrength);
				g_balance.maxStrength = balance->value("maxStrength", g_balance.maxStrength);
				g_balance.defaultStrength = balance->value("defaultStrength", g_balance.defaultStrength);
				g_balance.formStrength = balance->value("formStrength", g_balance.formStrength);
				g_balance.minScale = std::clamp(balance->value("minScale", g_balance.minScale), 0.01f, 1.0f);
				// Later files add to these tables, so every mod can rate its own content.
				const auto table = [&](const char* a_name, std::unordered_map<std::string, float>& a_out) {
					if (const auto t = balance->find(a_name); t != balance->end() && t->is_object()) {
						for (const auto& [k, v] : t->items()) {
							if (v.is_number()) {
								a_out[Lower(k)] = v.get<float>();
							}
						}
					}
				};
				table("properties", g_balance.codes);
				table("mods", g_balance.mods);
				table("effects", g_balance.effects);
			}
			if (const auto rules = a_doc.find("rules"); rules != a_doc.end() && rules->is_object()) {
				g_rules.xpPerEffect = rules->value("xpPerEffect", g_rules.xpPerEffect);
				g_rules.xpPerAssembly = rules->value("xpPerAssembly", g_rules.xpPerAssembly);
				g_rules.importRequiresLearned = rules->value("importRequiresLearned", g_rules.importRequiresLearned);
				g_rules.patchAttachParents = rules->value("patchAttachParents", g_rules.patchAttachParents);
				if (const auto blocked = rules->find("blockedProperties"); blocked != rules->end() && blocked->is_array()) {
					g_rules.blockedProperties.clear();
					for (const auto& b : *blocked) {
						if (b.is_string()) {
							g_rules.blockedProperties.push_back(b.get<std::string>());
						}
					}
				}
			}
		}

		void LoadConfig()
		{
			DefaultConfig();
			const fs::path dir = fs::path(Ini::FromPluginModule("MadScience.ini").Path()).parent_path() / "MadScience" / "ModAssembly";
			std::error_code ec;
			std::vector<fs::path> files;
			if (fs::is_directory(dir, ec)) {
				for (const auto& e : fs::directory_iterator(dir, ec)) {
					if (e.path().extension() == ".json") {
						files.push_back(e.path());
					}
				}
			}
			std::ranges::sort(files);
			for (const auto& f : files) {
				if (const auto doc = ReadFile(f); doc && doc->is_object()) {
					AdoptConfig(*doc, f.filename().string());
				}
			}
			for (auto& s : g_slots) {
				s.keywordIDs.clear();
				for (const auto& name : s.keywords) {
					auto* kw = Forms::ByEditorID(name);
					s.keywordIDs.push_back(kw && kw->GetFormType() == RE::FormType::kKYWD ? static_cast<std::uint32_t>(kw->GetFormID()) : 0u);
				}
			}
			REX::INFO("[ModAssembly] config: {} slot(s), {} declared effect(s), {} rank(s), {} recipe(s) from {} file(s) in {}.", g_slots.size(),
				g_declared.size(), g_ranks.size(), g_recipes.size(), files.size(), dir.string());
		}

		void BindPool()
		{
			g_pool.clear();
			const std::pair<char, Target> kinds[] = { { 'W', Target::kWeapon }, { 'A', Target::kArmor } };
			for (const auto& [letter, target] : kinds) {
				for (std::size_t i = 0; i < kMaxPool; ++i) {
					auto* mod = AsOmod(Forms::ByEditorID(std::format("MA_Slot_{}_{:03d}", letter, i)));
					if (!mod) {
						break;
					}
					PoolEntry e;
					e.mod = mod;
					e.target = target;
					e.capacity = mod->data.properties.capacity();
					g_pool.push_back(std::move(e));
					ClearEntry(g_pool.back());
				}
			}
		}

		// One line per target and the commonest property codes: shows on the first
		// run whether the in-memory OMOD layout reads as expected.
		void Census()
		{
			std::vector<RE::TESForm*> mods;
			if (!EngineTables::ForEachForm([&](RE::TESForm& a_form) {
					if (a_form.GetFormType() == RE::FormType::kOMOD) {
						mods.push_back(&a_form);
					}
				})) {
				REX::WARN("[ModAssembly] census: form table not readable.");
				return;
			}
			std::size_t byTarget[4]{}, props = 0, unreadable = 0;
			std::unordered_map<std::uint32_t, std::size_t> codes;
			std::vector<Raw>                               raws;
			g_magnitudes.clear();

			// Calibration mods first: what follows reads types and operations through them.
			g_codes.clear();
			g_fileType.fill(-1);
			g_fileOp.fill(-1);
			g_opAt = -1;
			g_calibrated = false;
			g_valueAtZero = true;
			std::array<Raw, 3>          opProbe{};
			std::array<bool, 3>         opSeen{};
			std::vector<RE::TESForm*>   real;
			std::size_t                 typeClash = 0;
			real.reserve(mods.size());
			for (auto* form : mods) {
				const auto key = KeyOf(form);
				if (!key.starts_with("MA_Ros")) {
					real.push_back(form);
					continue;
				}
				if (!ReadProps(static_cast<Omod*>(form), raws) || raws.size() != 1) {
					continue;  // the engine dropped or changed the property: this code stays unnamed
				}
				const auto& r = raws.front();
				if (key.starts_with("MA_RosOp_") && key.size() == 10) {
					const auto i = static_cast<std::size_t>(key[9] - '0');
					if (i < opProbe.size()) {
						opProbe[i] = r;
						opSeen[i] = true;
					}
					continue;
				}
				// MA_Ros_<4 letters>_t<type digit>_<name>
				if (key.size() < 15 || key[6] != '_' || key[11] != '_' || key[12] != 't' || key[14] != '_') {
					continue;
				}
				const auto fileType = static_cast<std::int8_t>(key[13] - '0');
				g_codes[CodeOf(r)] = CodeInfo{ key.substr(7, 4), key.substr(15) };
				auto& seen = g_fileType[r[kTypeAt]];
				if (seen >= 0 && seen != fileType) {
					++typeClash;
				}
				seen = fileType;
			}
			if (opSeen[0] && opSeen[1] && opSeen[2]) {
				for (std::size_t at = kTypeAt + 1; at < sizeof(Property); ++at) {
					if (at >= offsetof(Property, propertyID) && at < offsetof(Property, propertyID) + 4) {
						continue;
					}
					const auto a = opProbe[0][at], b = opProbe[1][at], c = opProbe[2][at];
					if (a != b && b != c && a != c) {
						g_opAt = static_cast<int>(at);
						g_fileOp[a] = 0;
						g_fileOp[b] = 1;
						g_fileOp[c] = 2;
						break;
					}
				}
				g_valueAtZero = std::abs(ValueOf(opProbe[1]) - 1.5f) < 0.001f;  // the probes carry 1.5
			}
			g_calibrated = !g_codes.empty() && typeClash == 0;
			if (g_codes.empty()) {
				REX::INFO("[ModAssembly] calibration: no MA_Ros mods loaded (older ModAssembly.esm); properties show as numbers, numeric = type 2 assumed.");
			} else {
				REX::INFO("[ModAssembly] calibration: {} property code(s) named, operation byte at +0x{:X}{}, value {}{}.", g_codes.size(),
					g_opAt >= 0 ? g_opAt : 0, g_opAt >= 0 ? "" : " (NOT FOUND: scale mode scales nothing)", g_valueAtZero ? "at +0" : "NOT at +0: numbers are not rated",
					typeClash ? std::format("; {} value-type clash(es): types not trusted", typeClash) : std::string{});
			}
			mods = std::move(real);

			for (auto* form : mods) {
				auto* mod = static_cast<Omod*>(form);
				if (!ReadProps(mod, raws)) {
					++unreadable;
					continue;
				}
				++byTarget[static_cast<std::size_t>(TargetOf(mod))];
				props += raws.size();
				for (const auto& r : raws) {
					++codes[CodeOf(r)];
					if (IsNumeric(r)) {
						if (const auto value = ValueOf(r); std::isfinite(value)) {
							g_magnitudes[MagnitudeKey(r)].push_back(std::abs(value));
						}
					}
				}
			}
			for (auto& [code, all] : g_magnitudes) {
				std::ranges::sort(all);
			}
			REX::INFO("[ModAssembly] balance: {} numeric property/operation pair(s) rated.", g_magnitudes.size());
			std::vector<std::pair<std::uint32_t, std::size_t>> top(codes.begin(), codes.end());
			std::ranges::sort(top, [](const auto& a_l, const auto& a_r) { return a_l.second > a_r.second; });
			std::string line;
			for (std::size_t i = 0; i < top.size() && i < 8; ++i) {
				line += std::format("{}{} x{}", i ? ", " : "", CodeName(top[i].first), top[i].second);
			}
			REX::INFO("[ModAssembly] census: {} mod(s), {} propert(ies); weapon {}, armor {}, other {}, target unknown {}, unreadable {}. Commonest: {}.",
				mods.size(), props, byTarget[1], byTarget[2], byTarget[3], byTarget[0], unreadable, line);
		}

		[[nodiscard]] std::string NewID()
		{
			static std::mt19937 rng{ std::random_device{}() };
			for (;;) {
				auto id = std::format("asm-{:08x}", rng());
				if (!FindAssembly(id)) {
					return id;
				}
			}
		}

		[[nodiscard]] bool Blocked(std::uint32_t a_code)
		{
			const auto text = Lower(CodeText(a_code)), name = Lower(CodeName(a_code));
			return std::ranges::any_of(g_rules.blockedProperties, [&](const std::string& a_b) { return Lower(a_b) == text || Lower(a_b) == name; });
		}

		std::size_t LearnLocked(Omod* a_mod)
		{
			const auto target = TargetOf(a_mod);
			if (target != Target::kWeapon && target != Target::kArmor) {
				Fail("this mod does not change a weapon or armor");
				return 0;
			}
			for (const auto& e : g_pool) {
				if (e.mod == a_mod) {
					Fail("an assembly cannot be extracted again");
					return 0;
				}
			}
			std::vector<Raw> props;
			if (!ReadProps(a_mod, props)) {
				Fail("the mod's property list could not be read");
				return 0;
			}
			const auto  source = KeyOf(a_mod);
			const auto  name = DisplayName(a_mod);
			const auto  category = CategoryOf(a_mod);
			std::size_t fresh = 0;
			for (std::size_t i = 0; i < props.size(); ++i) {
				const auto code = CodeOf(props[i]);
				if (Blocked(code)) {
					continue;
				}
				Learned e{ std::format("{}#{}", source, i), std::format("{}: {}", name, CodeName(code)), category, target, code };
				const auto key = Lower(e.id);
				if (!g_learned.contains(key)) {
					++fresh;
					g_xp += g_rules.xpPerEffect;
				}
				g_learned[key] = std::move(e);
			}
			// Effects a config file ties to this mod.
			for (const auto& d : g_declared) {
				if (std::ranges::none_of(d.sources, [&](const std::string& a_s) { return Lower(a_s) == Lower(source); })) {
					continue;
				}
				const auto key = Lower(d.id);
				if (!g_learned.contains(key)) {
					++fresh;
					g_xp += g_rules.xpPerEffect;
				}
				g_learned[key] = Learned{ d.id, d.name, d.category, d.target, 0 };
			}
			if (fresh == 0 && g_error.empty()) {
				Fail(props.empty() ? "this mod has no effects" : "every effect of this mod is already known");
			}
			return fresh;
		}
	}

	// ================================================================== api

	float EquippedDerivedValue(RE::TESObjectREFR* wearer, std::string_view value)
	{
		std::lock_guard lock(g_lock);
		return EquippedDerivedLocked(wearer, value);
	}

	std::string LastError()
	{
		std::lock_guard lock(g_lock);
		return g_error;
	}

	std::size_t LearnFromMod(RE::TESForm* a_omod)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		auto* mod = AsOmod(a_omod);
		if (!mod) {
			Fail("not an object mod");
			return 0;
		}
		return LearnLocked(mod);
	}

	std::size_t LearnFromItem(RE::TESObjectREFR* a_holder, RE::TESForm* a_item)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		if (!a_holder || !a_item) {
			Fail("no holder or item");
			return 0;
		}
		std::vector<RE::TESForm*> mods;
		a_holder->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_entry) {
			if (a_entry.object == a_item) {
				for (const auto& stack : a_entry.stacks) {
					ModsOf(stack.extra.get(), mods);
				}
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		if (mods.empty()) {
			Fail("the item carries no mods");
			return 0;
		}
		std::size_t fresh = 0;
		for (auto* mod : mods) {
			fresh += LearnLocked(static_cast<Omod*>(mod));
		}
		if (fresh > 0) {
			g_error.clear();
		}
		return fresh;
	}

	bool LearnEffect(std::string_view a_effect)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		const auto* d = FindDeclared(a_effect);
		if (!d) {
			return Fail("only effects declared in a config file can be taught by id");
		}
		const auto key = Lower(d->id);
		if (g_learned.contains(key)) {
			return Fail("already known");
		}
		g_learned[key] = Learned{ d->id, d->name, d->category, d->target, 0 };
		g_xp += g_rules.xpPerEffect;
		return true;
	}

	std::vector<EffectInfo> LearnedEffects()
	{
		std::lock_guard lock(g_lock);
		std::vector<EffectInfo> out;
		out.reserve(g_learned.size());
		for (const auto& [key, e] : g_learned) {
			out.push_back(InfoLocked(e.id));
		}
		for (const auto& d : g_declared) {
			if (d.known && !g_learned.contains(Lower(d.id))) {
				out.push_back(InfoLocked(d.id));
			}
		}
		std::ranges::sort(out, {}, &EffectInfo::label);
		return out;
	}

	EffectInfo Effect(std::string_view a_id)
	{
		std::lock_guard lock(g_lock);
		return InfoLocked(a_id);
	}

	std::string Create(std::string_view a_name, std::string_view a_slot)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		const auto* slot = a_slot.empty() ? (g_slots.empty() ? nullptr : &g_slots.front()) : FindSlot(a_slot);
		if (!slot) {
			Fail(std::format("unknown slot '{}'", a_slot));
			return {};
		}
		Assembly a;
		a.id = NewID();
		a.name = a_name.empty() ? std::string{ "Assembly" } : std::string{ a_name };
		a.slot = slot->id;
		g_assemblies.push_back(a);
		return a.id;
	}

	bool Rename(std::string_view a_assembly, std::string_view a_name)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		auto* a = FindAssembly(a_assembly);
		if (!a || a_name.empty()) {
			return Fail("unknown assembly or empty name");
		}
		a->name = std::string{ a_name };
		if (a->dynamic && a->pool >= 0) {
			static_cast<RE::TESFullName&>(*g_pool[static_cast<std::size_t>(a->pool)].mod).fullName = a_name;
		}
		return true;
	}

	bool Delete(std::string_view a_assembly)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		auto* a = FindAssembly(a_assembly);
		if (!a) {
			return Fail("unknown assembly");
		}
		if (std::ranges::any_of(g_instances, [&](const InstanceRow& a_r) { return a_r.assembly == a->id; })) {
			return Fail("items still carry this assembly: remove it from them first");
		}
		if (a->pool >= 0 && static_cast<std::size_t>(a->pool) < g_pool.size()) {
			auto& entry = g_pool[static_cast<std::size_t>(a->pool)];
			ClearEntry(entry);
			if (a->dynamic) (void)DynamicForms::Dispose(entry.mod);
		}
		std::erase_if(g_assemblies, [&](const Assembly& a_a) { return a_a.id == a_assembly; });
		return true;
	}

	std::string Duplicate(std::string_view a_assembly, std::string_view a_name)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		const auto* a = FindAssembly(a_assembly);
		if (!a) {
			Fail("unknown assembly");
			return {};
		}
		Assembly copy = *a;
		copy.id = NewID();
		copy.name = a_name.empty() ? a->name + " (copy)" : std::string{ a_name };
		copy.pool = -1;
		copy.dynamic = false;
		copy.revision = 0;
		g_assemblies.push_back(copy);
		return copy.id;
	}

	bool AddEffect(std::string_view a_assembly, std::string_view a_effect)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		auto* a = FindAssembly(a_assembly);
		if (!a) {
			return Fail("unknown assembly");
		}
		if (!Knows(a_effect)) {
			return Fail("this effect has not been learned");
		}
		const auto  info = InfoLocked(a_effect);
		const auto* known = &info;
		const auto  key = Lower(known->id);
		if (std::ranges::any_of(a->effects, [&](const std::string& a_id) { return Lower(a_id) == key; })) {
			return Fail("the assembly already has this effect");
		}
		const auto& rank = RankDefLocked();
		if (a->effects.size() >= std::min<std::size_t>(rank.maxEffects, kMaxEffects)) {
			return Fail(std::format("rank {} allows {} effect(s) in one assembly", RankLocked(), rank.maxEffects));
		}
		if (a->target != Target::kNone && !a->effects.empty() && a->target != known->target) {
			return Fail(std::format("this assembly is for {} items; the effect changes {} items", TargetName(a->target), TargetName(known->target)));
		}
		if (g_balance.enabled && !g_balance.scale) {
			const auto power = PowerLocked(*a), cost = StrengthLocked(known->id), budget = BudgetLocked();
			if (power + cost > budget + 0.001f) {
				return Fail(std::format("too strong for rank {}: this effect needs {:.1f} power and {:.1f} of {:.1f} is in use", RankLocked(), cost, power, budget));
			}
		}
		if (!rank.crossCategory) {
			for (const auto& id : a->effects) {
				if (InfoLocked(id).category != known->category) {
					return Fail("mixing effects from different attachment points needs a higher rank");
				}
			}
		}
		if (const auto* d = FindDeclared(known->id); d && !d->requiredSlot.empty() && a->slot != d->requiredSlot) {
			if (!a->effects.empty() || a->pool >= 0 || !FindSlot(d->requiredSlot))
				return Fail(std::format("this effect requires the '{}' slot", d->requiredSlot));
			a->slot = d->requiredSlot;
			a->slotIndex = 0;
		}
		a->target = known->target;
		a->effects.push_back(known->id);
		++a->revision;
		if (a->pool >= 0) {
			WriteEntry(*a);
		}
		return true;
	}

	bool RemoveEffect(std::string_view a_assembly, std::string_view a_effect)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		auto* a = FindAssembly(a_assembly);
		if (!a) {
			return Fail("unknown assembly");
		}
		const auto key = Lower(a_effect);
		if (std::erase_if(a->effects, [&](const std::string& a_id) { return Lower(a_id) == key; }) == 0) {
			return Fail("the assembly does not have this effect");
		}
		++a->revision;
		if (a->effects.empty() && a->pool < 0) {
			a->target = Target::kNone;
		}
		if (a->pool >= 0) {
			WriteEntry(*a);
		}
		return true;
	}

	bool SetSlot(std::string_view a_assembly, std::string_view a_slot, int a_index)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		auto*       a = FindAssembly(a_assembly);
		const auto* slot = FindSlot(a_slot);
		if (!a || !slot) {
			return Fail("unknown assembly or slot");
		}
		if (a_index < 0 || static_cast<std::size_t>(a_index) >= slot->keywords.size()) {
			return Fail(std::format("slot '{}' holds {} assembl(ies) per item", slot->id, slot->keywords.size()));
		}
		for (const auto& id : a->effects) {
			const auto* d = FindDeclared(id);
			if (d && !d->requiredSlot.empty() && d->requiredSlot != slot->id)
				return Fail(std::format("this effect requires the '{}' slot", d->requiredSlot));
		}
		if (a->slot == slot->id && a->slotIndex == a_index) {
			return true;
		}
		if (std::ranges::any_of(g_instances, [&](const InstanceRow& a_r) { return a_r.assembly == a->id; })) {
			return Fail("items carry this enchantment: take it off them before moving it to another slot");
		}
		a->slot = slot->id;
		a->slotIndex = a_index;
		++a->revision;
		if (a->pool >= 0) {
			WriteEntry(*a);
		}
		return true;
	}

	std::vector<std::string> Assemblies()
	{
		std::lock_guard lock(g_lock);
		std::vector<std::string> out;
		for (const auto& a : g_assemblies) {
			out.push_back(a.id);
		}
		return out;
	}

	std::string NameOf(std::string_view a_assembly)
	{
		std::lock_guard lock(g_lock);
		const auto* a = FindAssembly(a_assembly);
		return a ? a->name : std::string{};
	}

	std::vector<EffectInfo> EffectsOf(std::string_view a_assembly)
	{
		std::lock_guard lock(g_lock);
		std::vector<EffectInfo> out;
		if (const auto* a = FindAssembly(a_assembly)) {
			for (const auto& id : a->effects) {
				out.push_back(InfoLocked(id));
			}
		}
		return out;
	}

	std::string StatusOf(std::string_view a_assembly)
	{
		std::lock_guard lock(g_lock);
		const auto* a = FindAssembly(a_assembly);
		if (!a) {
			return "unknown";
		}
		std::size_t active = 0;
		for (const auto& id : a->effects) {
			active += InfoLocked(id).state == EffectState::kActive ? 1 : 0;
		}
		return active == 0 ? "empty" : active == a->effects.size() ? "ok" : "degraded";
	}

	bool Export(std::string_view a_assembly, std::string_view a_file)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		const auto* a = FindAssembly(a_assembly);
		if (!a) {
			return Fail("unknown assembly");
		}
		const auto file = SafeFile(a_file.empty() ? std::string_view{ a->name } : a_file);
		const auto dir = LocalDir();
		if (file.empty() || dir.empty()) {
			return Fail("no usable file name");
		}
		auto doc = AssemblyJson(*a, true);
		doc["schema"] = kSchema;
		WriteFile(dir / "Blueprints" / (file + ".json"), doc);
		return true;
	}

	std::string Import(std::string_view a_file)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		const auto file = SafeFile(a_file);
		const auto dir = LocalDir();
		const auto doc = file.empty() || dir.empty() ? std::nullopt : ReadFile(dir / "Blueprints" / (file + ".json"));
		if (!doc || !doc->is_object()) {
			Fail("blueprint not found or not readable");
			return {};
		}
		Assembly a;
		a.id = NewID();
		a.name = doc->value("name", file);
		a.slot = Lower(doc->value("slot", std::string{}));
		if (!FindSlot(a.slot)) {
			a.slot = g_slots.empty() ? std::string{} : g_slots.front().id;  // slot of another setup
		}
		a.target = TargetFromName(doc->value("target", std::string{}));
		for (const auto& e : doc->value("effects", json::array())) {
			auto id = e.is_string() ? e.get<std::string>() : e.value("id", std::string{});
			if (!id.empty() && a.effects.size() < kMaxEffects) {
				a.effects.push_back(std::move(id));
			}
		}
		if (a.effects.empty() || (a.target != Target::kWeapon && a.target != Target::kArmor)) {
			Fail("the blueprint holds no effects");
			return {};
		}
		g_assemblies.push_back(a);
		return a.id;
	}

	RE::TESForm* Bind(std::string_view a_assembly)
	{
		std::lock_guard lock(g_lock);
		g_error.clear();
		auto* a = FindAssembly(a_assembly);
		if (!a) {
			Fail("unknown assembly");
			return nullptr;
		}
		if (g_loading) {
			Fail("wait for the save to finish loading");
			return nullptr;
		}
		for (const auto& id : a->effects) {
			const auto* d = FindDeclared(id);
			if (d && !d->requiredSlot.empty() && a->slot != d->requiredSlot) {
				Fail(std::format("this effect requires the '{}' slot", d->requiredSlot));
				return nullptr;
			}
		}
		if (DynamicForms::Available()) ResolvePoints(true);
		const auto* slot = FindSlot(a->slot);
		if (!slot || SlotKeyword(*slot, a->slotIndex) == 0) {
			Fail(std::format("slot '{}' has no attach point (its keyword is not loaded)", a->slot));
			return nullptr;
		}
		if (!(slot->targets & (a->target == Target::kWeapon ? kForWeapons : a->target == Target::kArmor ? kForArmor : 0))) {
			Fail(std::format("slot '{}' does not take {} assemblies", a->slot, TargetName(a->target)));
			return nullptr;
		}
		if (g_balance.enabled && !g_balance.scale && PowerLocked(*a) > BudgetLocked() + 0.001f) {
			Fail(std::format("this enchantment holds {:.1f} power; rank {} allows {:.1f}", PowerLocked(*a), RankLocked(), BudgetLocked()));
			return nullptr;
		}
		const bool fresh = a->pool < 0;
		if (fresh) {
			a->pool = RuntimeEntry(*a, !a->dynamic);
			if (a->pool < 0) {
				Fail(a->target == Target::kNone ? "the assembly has no effects" : "dynamic assembly unavailable: check DynamicForms and the save sidecar");
				return nullptr;
			}
		}
		if (!WriteEntry(*a)) {
			if (fresh) {
				auto& entry = g_pool[static_cast<std::size_t>(a->pool)];
				ClearEntry(entry);
				if (!a->dynamic) (void)DynamicForms::Dispose(entry.mod);
				a->pool = -1;
			}
			Fail("nothing in this assembly can be applied (effects missing or not learned)");
			return nullptr;
		}
		if (fresh) a->dynamic = true;
		return g_pool[static_cast<std::size_t>(a->pool)].mod;
	}

	void NoteApplied(std::string_view a_assembly, RE::TESObjectREFR* a_holder, RE::TESForm* a_item)
	{
		std::lock_guard lock(g_lock);
		const auto* a = FindAssembly(a_assembly);
		if (!a || !a_holder || !a_item) {
			return;
		}
		InstanceRow row{ a->id, static_cast<std::uint32_t>(a_holder->GetFormID()), KeyOf(a_item) };
		const bool  known = std::ranges::any_of(g_instances, [&](const InstanceRow& a_r) {
			return a_r.assembly == row.assembly && a_r.holder == row.holder && a_r.itemKey == row.itemKey;
		});
		if (!known) {
			const bool first = std::ranges::none_of(g_instances, [&](const InstanceRow& a_r) { return a_r.assembly == row.assembly; });
			g_instances.push_back(std::move(row));
			if (first) {
				g_xp += g_rules.xpPerAssembly;
			}
		}
	}

	void NoteRemoved(std::string_view a_assembly, RE::TESObjectREFR* a_holder, RE::TESForm* a_item)
	{
		std::lock_guard lock(g_lock);
		if (!a_holder || !a_item) {
			return;
		}
		const auto holder = static_cast<std::uint32_t>(a_holder->GetFormID());
		const auto key = KeyOf(a_item);
		std::erase_if(g_instances, [&](const InstanceRow& a_r) { return a_r.assembly == a_assembly && a_r.holder == holder && a_r.itemKey == key; });
	}

	bool ReadAttachments(RE::ExtraDataList* extra, std::vector<RE::TESForm*>& out)
	{
		std::vector<RE::TESForm*> current;
		if (!ModsOf(extra, current)) return false;
		out.insert(out.end(), current.begin(), current.end());
		return true;
	}

	std::string AssemblyOfMod(const RE::TESForm* a_omod)
	{
		std::lock_guard lock(g_lock);
		for (const auto& e : g_pool) {
			if (e.mod == a_omod) {
				return e.assembly;
			}
		}
		return {};
	}

	std::vector<Instance> Instances()
	{
		std::lock_guard lock(g_lock);
		std::vector<Instance> out;
		for (const auto& r : g_instances) {
			auto* item = FormOf(r.itemKey);
			out.push_back(Instance{ r.assembly, r.holder, item ? static_cast<std::uint32_t>(item->GetFormID()) : 0u, r.itemKey });
		}
		return out;
	}

	bool NeedsRefresh()
	{
		std::lock_guard lock(g_lock);
		return g_needsRefresh;
	}

	void ClearRefresh()
	{
		std::lock_guard lock(g_lock);
		g_needsRefresh = false;
	}

	std::vector<Cost> CostOf(std::string_view a_assembly, bool strict)
	{
		std::lock_guard lock(g_lock);
		std::vector<Cost> out;
		const auto*       a = FindAssembly(a_assembly);
		if (!a) {
			return out;
		}
		auto it = std::ranges::find_if(g_recipes, [&](const RecipeDef& a_r) {
			return (a_r.target == Target::kNone || a_r.target == a->target) && a_r.slot == a->slot;
		});
		if (it == g_recipes.end()) {
			it = std::ranges::find_if(g_recipes, [&](const RecipeDef& a_r) {
				return (a_r.target == Target::kNone || a_r.target == a->target) && a_r.slot.empty();
			});
		}
		if (it == g_recipes.end()) {
			return out;
		}
		std::uint32_t active = 0;
		for (const auto& id : a->effects) {
			active += InfoLocked(id).state == EffectState::kActive ? 1 : 0;
		}
		bool invalid = false;
		const auto add = [&](const std::vector<CostRow>& a_rows, std::uint32_t a_times) {
			for (const auto& row : a_rows) {
				auto* item = Forms::ByEditorID(row.item);
				if (strict && a_times && (!item || !row.count || row.count > 1000000u / a_times)) {
					invalid = true;
					return;
				}
				if (!item || a_times == 0) {
					continue;  // a cost item from a mod that is not loaded is waived
				}
				const auto same = std::ranges::find_if(out, [&](const Cost& a_c) { return a_c.item == item; });
				if (same != out.end()) {
					if (strict && same->count > 1000000u - row.count * a_times) {
						invalid = true;
						return;
					}
					same->count += row.count * a_times;
				} else {
					out.push_back(Cost{ item, row.count * a_times });
				}
			}
		};
		add(it->cost, 1);
		add(it->perEffect, active);
		if (invalid) out.clear();
		return out;
	}

	float EffectStrength(std::string_view a_effect)
	{
		std::lock_guard lock(g_lock);
		return StrengthLocked(a_effect);
	}

	float AssemblyPower(std::string_view a_assembly)
	{
		std::lock_guard lock(g_lock);
		const auto*     a = FindAssembly(a_assembly);
		return a ? PowerLocked(*a) : 0.0f;
	}

	float PowerBudget()
	{
		std::lock_guard lock(g_lock);
		return BudgetLocked();
	}

	std::uint32_t Rank()
	{
		std::lock_guard lock(g_lock);
		return RankLocked();
	}

	float Experience()
	{
		std::lock_guard lock(g_lock);
		return g_xp;
	}

	void AddExperience(float a_amount)
	{
		std::lock_guard lock(g_lock);
		g_xp = std::max(0.0f, g_xp + a_amount);
	}

	// ------------------------------------------------------------------- UI

	namespace
	{
		std::string   g_uiResult;
		std::uint32_t g_uiSeq{ 0 };

		[[nodiscard]] std::string ItemName(RE::TESForm* a_form)
		{
			const char* n = nullptr;
			if (auto* weap = a_form->As<RE::TESObjectWEAP>()) {
				const RE::TESFullName& full = *weap;
				n = full.GetFullName();
			} else if (auto* armo = a_form->As<RE::TESObjectARMO>()) {
				const RE::TESFullName& full = *armo;
				n = full.GetFullName();
			}
			return n && n[0] ? std::string{ n } : KeyOf(a_form);
		}
	}

	void UiSetResult(std::string_view a_text)
	{
		std::lock_guard lock(g_lock);
		g_uiResult = std::string{ a_text };
		++g_uiSeq;
	}

	RE::TESForm* UiItem(std::string_view a_key)
	{
		std::lock_guard lock(g_lock);
		return FormOf(a_key);
	}

	std::string UiState()
	{
		std::lock_guard lock(g_lock);
		json doc;
		doc["available"] = g_enabled && (DynamicForms::Available() || g_legacyCount != 0);
		doc["result"] = g_uiResult;
		doc["seq"] = g_uiSeq;
		if (!g_ranks.empty()) {
			const auto  rank = RankLocked();
			const auto& def = RankDefLocked();
			doc["rank"] = rank;
			doc["ranks"] = g_ranks.size();
			doc["xp"] = g_xp;
			doc["nextXp"] = rank < g_ranks.size() ? g_ranks[rank].xp : -1.0f;
			doc["maxEffects"] = def.maxEffects;
			doc["crossCategory"] = def.crossCategory;
			doc["budget"] = def.budget;
			doc["balance"] = !g_balance.enabled ? "off" : g_balance.scale ? "scale" : "limit";
		}

		auto& slots = doc["slots"] = json::array();
		for (const auto& s : g_slots) {
			slots.push_back({ { "id", s.id }, { "name", s.name.empty() ? s.id : s.name }, { "places", s.keywordIDs.size() }, { "vanilla", s.vanilla },
				{ "weapons", (s.targets & kForWeapons) != 0 }, { "armor", (s.targets & kForArmor) != 0 } });
		}

		auto& effects = doc["effects"] = json::array();
		for (const auto& e : LearnedEffects()) {
			effects.push_back({ { "id", e.id }, { "label", e.label }, { "category", e.category },
				{ "target", static_cast<int>(e.target) }, { "state", static_cast<int>(e.state) }, { "strength", StrengthLocked(e.id) } });
		}

		// What the player carries: weapons and armor for the item list, and the
		// count of everything for the recipe costs.
		struct Carried
		{
			RE::TESForm*             form{ nullptr };
			std::string              name;
			int                      kind{ 0 };
			std::uint32_t            count{ 0 };
			std::size_t              mods{ 0 };
			bool                     equipped{ false };
			std::vector<std::string> assemblies;
			json                     modList = json::array();
		};
		std::vector<Carried>                           carried;
		std::unordered_map<RE::TESForm*, std::uint32_t> have;
		if (auto* player = RE::PlayerCharacter::GetSingleton()) {
			player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				auto* form = static_cast<RE::TESForm*>(a_item.object);
				if (!form) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				std::uint32_t             count = 0;
				std::vector<RE::TESForm*> mods;
				for (const auto& stack : a_item.stacks) {
					count += stack.count;
					ModsOf(stack.extra.get(), mods);
				}
				have[form] += count;
				const auto type = form->GetFormType();
				const int  kind = type == RE::FormType::kWEAP ? 1 : type == RE::FormType::kARMO ? 2 : 0;
				if (kind == 0) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				Carried c{ form, ItemName(form), kind, count, 0, a_item.IsEquipped(), {} };
				for (auto* mod : mods) {
					const auto entry = std::ranges::find_if(g_pool, [&](const PoolEntry& a_e) { return a_e.mod == mod; });
					if (entry == g_pool.end()) {
						++c.mods;
						auto* omod = static_cast<Omod*>(mod);
						c.modList.push_back({ { "key", KeyOf(mod) }, { "name", DisplayName(omod) }, { "point", CategoryOf(omod) } });
					} else if (!entry->assembly.empty() && std::ranges::find(c.assemblies, entry->assembly) == c.assemblies.end()) {
						c.assemblies.push_back(entry->assembly);
					}
				}
				carried.push_back(std::move(c));
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}

		std::ranges::sort(carried, {}, &Carried::name);
		auto& items = doc["items"] = json::array();
		for (const auto& c : carried) {
			items.push_back({ { "key", KeyOf(c.form) }, { "name", c.name }, { "kind", c.kind }, { "count", c.count },
				{ "mods", c.mods }, { "equipped", c.equipped }, { "assemblies", c.assemblies }, { "modList", c.modList } });
		}

		auto& assemblies = doc["assemblies"] = json::array();
		for (const auto& a : g_assemblies) {
			json list = json::array();
			for (const auto& id : a.effects) {
				const auto info = InfoLocked(id);
				list.push_back({ { "id", id }, { "label", info.label.empty() ? id : info.label }, { "state", static_cast<int>(info.state) }, { "strength", StrengthLocked(id) } });
			}
			json cost = json::array();
			for (const auto& row : CostOf(a.id)) {
				const auto it = have.find(row.item);
				cost.push_back({ { "name", KeyOf(row.item) }, { "count", row.count }, { "have", it != have.end() ? it->second : 0u } });
			}
			const auto carriedBy = std::ranges::count_if(g_instances, [&](const InstanceRow& a_r) { return a_r.assembly == a.id; });
			assemblies.push_back({ { "id", a.id }, { "name", a.name }, { "slot", a.slot }, { "place", a.slotIndex },
				{ "target", static_cast<int>(a.target) }, { "status", StatusOf(a.id) }, { "effects", std::move(list) },
				{ "cost", std::move(cost) }, { "items", carriedBy }, { "power", PowerLocked(a) }, { "scale", ScaleLocked(a) } });
		}
		// ASCII only: the script hands the text over in pieces.
		return doc.dump(-1, ' ', true, json::error_handler_t::replace);
	}

	void Install()
	{
		if (g_installed.exchange(true)) {
			return;
		}
		const auto ini = Ini::FromPluginModule("MadScience.ini");
		g_enabled = ini.GetBool("ModAssembly", "bEnabled", true);
		if (!g_enabled) {
			REX::INFO("[ModAssembly] off (MadScience.ini [ModAssembly] bEnabled=0).");
			return;
		}
		g_persist = ini.GetBool("ModAssembly", "bPersist", true);
		std::lock_guard lock(g_lock);
		LoadConfig();
		BindPool();
		g_legacyCount = g_pool.size();
		g_rules.patchAttachParents &= ini.GetBool("ModAssembly", "bPatchAttachParents", true);
		g_weaponType = "TESObjectWEAP_InstanceData";
		g_armorType = "TESObjectARMOR_InstanceData";
		DynamicForms::RegisterLifetime(kOwner, [](RE::TESForm* form, std::string_view key) {
			// Attachment keywords may already be patched into static parent
			// lists. Only orphaned assembly mods can be released.
			if (!form->Is(RE::FormType::kOMOD) || !key.starts_with("assembly:")) return true;
			std::unique_lock lock(g_lock, std::try_to_lock);
			if (!lock || g_loading) return true;
			const auto id = key.substr(9);
			return id.empty() || std::ranges::any_of(g_assemblies, [&](const auto& a) { return a.id == id; }) ||
				std::ranges::any_of(g_instances, [&](const auto& i) { return i.assembly == id; });
		});
		DynamicForms::RegisterOwner(kOwner, [](RE::TESForm* form, const json& data) {
			if (!form || !data.is_object()) return false;
			if (form->GetFormType() == RE::FormType::kKYWD) return true;
			auto* mod = AsOmod(form);
			if (!mod) return false;
			// No property allocation on the loader thread. All keys are indexed
			// before this callback. RebindAllLocked fills effects on the main thread.
			mod->name = data.value("armor", false) ? g_armorType : g_weaponType;
			const auto name = data.value("point", std::string{});
			auto* kw = DynamicForms::Find(kOwner, name);
			if (!kw && !name.empty()) kw = Forms::ByEditorID(name);
			mod->attachPoint = kw && kw->GetFormType() == RE::FormType::kKYWD ? static_cast<RE::BGSKeyword*>(kw) : nullptr;
			return true;
		});
		if (ini.GetBool("ModAssembly", "bCensus", true)) {
			Census();
		}
		if (g_rules.patchAttachParents) PatchAttachParents();
		REX::INFO("[ModAssembly] dynamic creation {}, {} legacy slot mods.", DynamicForms::Available(), g_legacyCount);
		if (auto* mgr = RE::BGSSaveLoadManager::GetSingleton()) {
			g_playerID = mgr->currentPlayerID;
		}
		if (g_persist) {
			SaveFileSpy::Install();
			if (auto* source = RE::SaveLoadEvent::GetEventSource()) {
				source->RegisterSink(&g_saveSink);
			} else {
				REX::WARN("[ModAssembly] SaveLoadEvent source missing: nothing will be saved or restored.");
			}
		}
		MainThread::PostPermanent([]() { Tick(); }, "ModAssembly");
		RegisterPapyrus();
	}

	void Dump()
	{
		std::lock_guard lock(g_lock);
		REX::INFO("[ModAssembly] rank {} ({} xp), {} learned effect(s), {} assembl(ies), {} instance(s), save '{}', refresh {}.", RankLocked(), g_xp,
			g_learned.size(), g_assemblies.size(), g_instances.size(), g_currentStem, g_needsRefresh ? "pending" : "none");
		for (const auto& s : g_slots) {
			std::string points;
			for (std::size_t i = 0; i < s.keywords.size(); ++i) {
				points += std::format("{}{} {}", i ? ", " : "", s.keywords[i], s.keywordIDs[i] ? std::format("{:08X}", s.keywordIDs[i]) : std::string{ "NOT FOUND" });
			}
			REX::INFO("[ModAssembly]   slot '{}' ({}): {}; items: {}{}{}", s.id, s.name, points, s.targets == 3 ? "weapons and armor" : s.targets == 1 ? "weapons" : "armor",
				s.itemKeywords.empty() ? "" : " with a listed keyword", s.remove.empty() ? "" : ", replaces vanilla attach points");
		}
		for (const auto& a : g_assemblies) {
			REX::INFO("[ModAssembly]   {} '{}' slot {} target {} slot-mod {} rev {}", a.id, a.name, a.slot, TargetName(a.target), a.pool, a.revision);
			for (const auto& id : a.effects) {
				const auto info = InfoLocked(id);
				REX::INFO("[ModAssembly]     [{}] {} ({})", info.state == EffectState::kActive ? "ok" : info.state == EffectState::kLocked ? "locked" : "MISSING",
					info.label, info.id);
			}
		}
		for (const auto& r : g_instances) {
			REX::INFO("[ModAssembly]   instance: {} on {} held by {:08X}", r.assembly, r.itemKey, r.holder);
		}
	}
}
