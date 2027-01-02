#include "PassiveStats.h"
#include "SpellForms.h"
#include "Mortar.h"
#include "Portal.h"
#include "D2Art.h"
#include "FieldContact.h"
#include "VmBridge.h"
#include "RE/A/Actor.h"
#include "FusionLook.h"
#include "TriggerPower.h"
#include "VolatileCorpse.h"
#include "CreatureFlight.h"
#include "AnchorSwing.h"
#include "PrimingResidue.h"
#include "SurfaceRide.h"

#include "NativeCast.h"
#include "NativePerks.h"
#include "Config.h"
#include "SpellCraft.h"
#include "SpellDB.h"
#include "Targeting.h"

#include "DynamicForms.h"
#include "DynamicFormsCopiers.h"
#include "DynamicFormsEngine.h"
#include "Util/EditorIDIndex.h"
#include "Util/FormLookup.h"
#include "Util/MainThread.h"
#include "Util/SigScan.h"
#include "Util/StarPower.h"

#include "RE/A/ActorValues.h"
#include "RE/B/BGSHazard.h"
#include "RE/B/BGSProjectile.h"
#include "RE/B/BGSKeywordForm.h"
#include "RE/B/BGSPerk.h"
#include "RE/M/MemoryManager.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/EffectItem.h"
#include "RE/E/EffectSetting.h"
#include "RE/E/Events.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESFullName.h"
#include "RE/U/UI.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <format>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace RE
{
	struct BIUIMenuVisiblePausedBeginEvent;
	struct BIUIMenuVisiblePausedEndEvent;
}

namespace ARC::SpellForms
{
	namespace
	{
		using json = nlohmann::json;

		constexpr std::string_view kOwner = "ArcSpells";

		struct Slot
		{
			RE::SpellItem* form{ nullptr };
			RE::SpellItem* base{ nullptr };  // template it was copied from
			std::string    key;
			std::string    behaviorID;
			std::string recipe;
            std::size_t recipeIndex{};
            SpellCraft::Traits traits;
            double         lastUse{ 0.0 };
			double         holdUntil{ 0.0 };
			float          effectSeconds{ 0.0f };  // longest effect of its spell
		};

		bool        g_installed{ false };
		Settings    g_settings;
		PowerRule   g_powerRule;
		constexpr std::string_view kPowerSuffix = "#power";  // pool key of a rune's Starborn-power variant
		std::string g_testRune;
		std::string g_testProjectile;
		std::string g_testPerk;
		std::string g_genericTemplate;
		std::string g_testDelivery;

		std::vector<Slot>                                 g_slots;
		std::unordered_map<std::string, std::size_t>      g_byKey;   // key -> slot
		std::unordered_map<const RE::SpellItem*, std::size_t> g_byForm;  // form -> slot

		// Unpaused game time in seconds, advanced by our own frame task.
		double           g_clock{ 0.0 };
		std::atomic<int> g_pauseDepth{ 0 };
		// Post-load work waits for this pool-clock time: DynamicForms restores
		// several times right after a load (each pass parks records the save's
		// sidecar does not know), so a spell built before the last pass would
		// be parked and not saved. Seen in game 2026-12-15 (spelldb run 1).
		double g_testDue{ -1.0 };
		double g_perkTestDue{ -1.0 };
		RE::BGSPerk* g_perkTestPerk{ nullptr };
		constexpr double kPerkTestDelay = 2.0;
		constexpr double kAfterLoadDelay = 5.0;

		// [SpellDB] sGenericTemplate when it resolves to a SPEL, else the row's own.
		[[nodiscard]] std::string TemplateFor(const SpellDB::FormSpec& a_spec)
		{
			if (!g_genericTemplate.empty() && SFCF::Forms::ByEditorID<RE::SpellItem>(g_genericTemplate)) {
				return g_genericTemplate;
			}
			return a_spec.spellEditorID;
		}

		// ---- extra effect items (spell DB design §27): the engine's own Copy
		// path - alloc 0x50, EffectItem(this, _, const EffectItem& src), AddEffect.
		constexpr std::uint64_t kEffectCtorID = 44376;  // 0x4F25F0
		constexpr std::uint64_t kAddEffectID = 44529;   // 0x4FBA50
		constexpr std::array<std::uint8_t, 24> kEffectCtorPrologue{
			0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89,
			0x74, 0x24, 0x20, 0x48, 0x89, 0x4C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC
		};
		constexpr std::array<std::uint8_t, 24> kAddEffectPrologue{
			0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
			0x83, 0xEC, 0x30, 0x48, 0x8B, 0xF2, 0x48, 0x8B, 0xD9, 0x48, 0x8D, 0xB9
		};
		using EffectCtor_t = RE::EffectItem* (*)(void*, void*, const RE::EffectItem*);
		using AddEffect_t = void (*)(RE::SpellItem*, RE::EffectItem*);

		// A new effect item on a_spell copied from a_src (its MGEF and numbers,
		// overwritten by the caller). False when the engine functions do not verify.
		bool AppendEffect(RE::SpellItem* a_spell, const RE::EffectItem* a_src)
		{
			static int          state = -1;
			static EffectCtor_t ctor = nullptr;
			static AddEffect_t  add = nullptr;
			if (state < 0) {
				const auto c = SFCF::Sig::TryID(kEffectCtorID, "EffectItem ctor");
				const auto a = SFCF::Sig::TryID(kAddEffectID, "MagicItem::AddEffect");
				const bool ok = c && a && SFCF::Sig::BytesMatch(*c, kEffectCtorPrologue, "EffectItem ctor") &&
				                SFCF::Sig::BytesMatch(*a, kAddEffectPrologue, "MagicItem::AddEffect");
				if (ok) {
					ctor = reinterpret_cast<EffectCtor_t>(*c);
					add = reinterpret_cast<AddEffect_t>(*a);
				}
				state = ok ? 1 : 0;
				if (!ok) {
					REX::WARN("[SpellForms] EffectItem ctor / AddEffect (IDs {}/{}) not verified; spells keep their template's effect count.",
						kEffectCtorID, kAddEffectID);
				}
			}
			if (state != 1 || !a_spell || !a_src || a_spell->listOfEffects.size() >= 0xFF) {
				return false;
			}
			void* mem = RE::malloc(0x50);
			if (!mem) {
				return false;
			}
			add(a_spell, ctor(mem, nullptr, a_src));
			return true;
		}

		// Sets the copy's keywords to the row's (on top of the template's).
		void ApplyKeywords(RE::SpellItem* a_spell, const RE::SpellItem* a_base, const json& a_data, std::string_view a_key)
		{
			const auto it = a_data.find("keywords");
			if (it == a_data.end() || !it->is_array() || it->empty()) {
				return;
			}
			auto&       mine = static_cast<RE::BGSKeywordForm&>(*a_spell);
			const auto* theirs = static_cast<const RE::BGSKeywordForm*>(a_base);
			if (mine.keywords.size() != 0 && (theirs && mine.keywords.data() == theirs->keywords.data())) {
				REX::WARN("[SpellForms] {}: keyword array shared with the template; row keywords not applied.", a_key);
				return;
			}
			for (const auto& k : *it) {
				if (!k.is_string()) {
					continue;
				}
				if (auto* kw = SFCF::Forms::ByEditorID<RE::BGSKeyword>(k.get<std::string>())) {
					mine.AddKeyword(kw);
				} else {
					REX::WARN("[SpellForms] {}: keyword '{}' not found.", a_key, k.get<std::string>());
				}
			}
		}

		// ---- real delivery methods (spell DB design §34/§35) --------------------
		// SPIT (§28): +0x208 casting type, +0x209 delivery, +0x210 range.
		// MGEF (§26): +0x160 casting type, +0x161 delivery, +0x110 projectile,
		// +0xD8 explosion. The native cast runs the engine fire routine, which
		// launches the MGEF's projectile for Aimed/Target Location deliveries.
		constexpr std::size_t kSpellCastType = 0x208;
		constexpr std::size_t kSpellRange = 0x210;
		constexpr std::size_t kMgefCastType = 0x160;
		constexpr std::size_t kMgefDelivery = 0x161;
		constexpr std::size_t kMgefProjectile = 0x110;
		constexpr std::size_t kMgefExplosion = 0xD8;
		constexpr std::size_t kMgefArchetype = 0x15C;

		template <class T>
		[[nodiscard]] T& Field(RE::TESForm* a_form, std::size_t a_offset)
		{
			return *reinterpret_cast<T*>(reinterpret_cast<std::byte*>(a_form) + a_offset);
		}

		[[nodiscard]] int DeliveryCode(std::string_view a_name)
		{
			if (a_name == "self") return 0;
			if (a_name == "touch" || a_name == "contact") return 1;
			if (a_name == "aimed" || a_name == "projectile") return 2;
			if (a_name == "actor" || a_name == "target") return 3;
			if (a_name == "location" || a_name == "point") return 4;
			return -1;
		}

		[[nodiscard]] int CastTypeCode(std::string_view a_name)
		{
			if (a_name == "constant") return 0;
			if (a_name == "ff" || a_name == "fireandforget") return 1;
			if (a_name == "concentration" || a_name == "conc") return 2;
			return -1;
		}

		// Plausibility check of the MGEF offsets on a real effect, once.
		[[nodiscard]] bool MgefLayoutOk(RE::TESForm* a_mgef)
		{
			static int state = -1;
			if (state >= 0) {
				return state == 1;
			}
			const auto cast = Field<std::uint8_t>(a_mgef, kMgefCastType);
			const auto del = Field<std::uint8_t>(a_mgef, kMgefDelivery);
			const auto arch = Field<std::uint32_t>(a_mgef, kMgefArchetype);
			auto*      proj = Field<RE::TESForm*>(a_mgef, kMgefProjectile);
			auto*      expl = Field<RE::TESForm*>(a_mgef, kMgefExplosion);
			const bool ok = cast <= 3 && del <= 4 && arch < 0x38 &&
			                (!proj || proj->GetFormType() == RE::FormType::kPROJ) &&
			                (!expl || expl->GetFormType() == RE::FormType::kEXPL);
			state = ok ? 1 : 0;
			if (ok) {
				REX::INFO("[SpellForms] MGEF layout verified on {:08X}: cast {} delivery {} archetype {}.", a_mgef->GetFormID(), cast, del, arch);
			} else {
				REX::WARN("[SpellForms] MGEF layout check failed on {:08X} (cast {} delivery {} archetype {}); delivery variants are off.",
					a_mgef->GetFormID(), cast, del, arch);
			}
			return ok;
		}

		// Payload keys that ask for a different delivery chain.
		[[nodiscard]] bool WantsDelivery(const json& a_data)
		{
			return a_data.contains("delivery") || a_data.contains("projectile") || a_data.contains("explosion") ||
			       a_data.contains("castType");
		}

		// Writes an MGEF variant's chain fields from its payload ({"mgefVariant": {...}}).
		bool ApplyMgefVariant(RE::TESForm* a_mgef, const json& a_variant)
		{
			if (!a_mgef || a_mgef->GetFormType() != RE::FormType::kMGEF || !MgefLayoutOk(a_mgef)) {
				return false;
			}
			if (const auto d = a_variant.value("delivery", -1); d >= 0 && d <= 4) {
				Field<std::uint8_t>(a_mgef, kMgefDelivery) = static_cast<std::uint8_t>(d);
			}
			if (const auto c = a_variant.value("castType", -1); c >= 0 && c <= 2) {
				Field<std::uint8_t>(a_mgef, kMgefCastType) = static_cast<std::uint8_t>(c);
			}
			auto formOf = [](const json& a_ref, RE::FormType a_type) -> RE::TESForm* {
				if (!a_ref.is_string() || a_ref.get<std::string>().empty()) {
					return nullptr;
				}
				const auto ref = a_ref.get<std::string>();
				// "copy:<edid>" / "proj:..." = a DynamicForms copy of ours; else an EditorID.
				RE::TESForm* f = ref.find(':') != std::string::npos ? SFCF::DynamicForms::Find(kOwner, ref) : SFCF::Forms::ByEditorID(ref);
				return f && f->GetFormType() == a_type ? f : nullptr;
			};
			if (const auto it = a_variant.find("projectile"); it != a_variant.end()) {
				if (auto* p = formOf(*it, RE::FormType::kPROJ)) {
					Field<RE::TESForm*>(a_mgef, kMgefProjectile) = p;
				} else if (a_variant.value("recordChain", false)) return false;
				if (a_variant.value("recordChain", false)) Field<RE::TESForm*>(a_mgef, kMgefExplosion) = nullptr;
			}
			if (const auto it = a_variant.find("explosion"); it != a_variant.end()) {
				if (auto* x = formOf(*it, RE::FormType::kEXPL)) {
					Field<RE::TESForm*>(a_mgef, kMgefExplosion) = x;
				}
			}
			return true;
		}

		// ---- impact payloads on records (§34): explosion + hazard variants -----
		// EXPL (form offsets, data block at +0x148): +0x120 EITM enchantment,
		// +0x160 spawned projectile, +0x168 placed object (HAZD/EXPL),
		// +0x1C4 spawn count (u32, verify), +0x1C8 spawn spread (deg).
		// HAZD: +0x160 the spell it applies (data+0x30).
		constexpr std::size_t kExplEnchantment = 0x120;
		constexpr std::size_t kExplSpawnProjectile = 0x160;
		constexpr std::size_t kExplPlaced = 0x168;
		constexpr std::size_t kExplSpawnCount = 0x1C4;
		constexpr std::size_t kExplSpawnSpread = 0x1C8;
		constexpr std::size_t kHazdSpell = 0x160;

		[[nodiscard]] RE::TESForm* RefForm(const json& a_ref, std::initializer_list<RE::FormType> a_types)
		{
			if (!a_ref.is_string() || a_ref.get<std::string>().empty()) {
				return nullptr;
			}
			const auto   ref = a_ref.get<std::string>();
			RE::TESForm* f = ref.find(':') != std::string::npos ? SFCF::DynamicForms::Find(kOwner, ref) : SFCF::Forms::ByEditorID(ref);
			if (!f) {
				return nullptr;
			}
			for (const auto t : a_types) {
				if (f->GetFormType() == t) {
					return f;
				}
			}
			return nullptr;
		}

		[[nodiscard]] bool ExplLayoutOk(RE::TESForm* a_expl)
		{
			static int state = -1;
			if (state >= 0) {
				return state == 1;
			}
			auto*      sp = Field<RE::TESForm*>(a_expl, kExplSpawnProjectile);
			auto*      pl = Field<RE::TESForm*>(a_expl, kExplPlaced);
			auto*      en = Field<RE::TESForm*>(a_expl, kExplEnchantment);
			const auto n = Field<std::uint32_t>(a_expl, kExplSpawnCount);
			const auto spread = Field<float>(a_expl, kExplSpawnSpread);
			const bool ok = (!sp || sp->GetFormType() == RE::FormType::kPROJ) &&
			                (!pl || pl->GetFormType() == RE::FormType::kHAZD || pl->GetFormType() == RE::FormType::kEXPL) &&
			                (!en || en->GetFormType() == RE::FormType::kENCH) && n < 256 && spread >= 0.0f && spread <= 360.0f;
			state = ok ? 1 : 0;
			const auto line = std::format("[SpellForms] EXPL impact fields {} on {:08X} (spawn {:08X} x{} spread {}, placed {:08X}).",
				ok ? "verified" : "FAILED the check; explosion variants are off", a_expl->GetFormID(), sp ? sp->GetFormID() : 0, n, spread,
				pl ? pl->GetFormID() : 0);
			if (ok) {
				REX::INFO("{}", line);
			} else {
				REX::WARN("{}", line);
			}
			return ok;
		}

		// Only on verified DynamicForms copies. Use the installed Conduit art
		// instead of the invisible helper models used by the weapon donors.
		bool ApplyRecordArt(RE::TESForm* form, const json& v)
		{
			if (!v.contains("art")) return true;
			const auto id = v.at("art").get<std::string>();
			const auto stem = D2Art::Stem(id, form->GetFormType() == RE::FormType::kEXPL);
			if (!stem.empty()) {
				const auto model = std::format("ArcaneConduit\\ArendethD2\\{}.nif", stem);
				Field<RE::TESModel>(form, 0xF8).model = RE::BSFixedString{model.c_str()};
				return true;
			}
			static const std::unordered_map<std::string, const char*> models{
				{"Arc_Proj_Fireburst","proj_flux_element_fireball"},
				{"Arc_Proj_MagitechShell","proj_magitech_shell"},
				{"Arc_Proj_MyconidraThorn","proj_flux_druid_venomous_thorns"},
				{"Arc_Expl_Bloom_Sm","fx_flux_element_fireball"},
				{"Arc_Expl_Bloom_Md","fx_groundburst"},
				{"Arc_Expl_Bloom_Lg","fx_flux_fire_inferno_burst"},
				{"Arc_Expl_ThornImpact","fx_shardball"},
				{"Arc_Expl_SporeBurst","fx_spore"},
				{"Arc_Expl_SporeBurstDefensive","fx_flux_druid_fungal_spore"}
			};
			const auto it = models.find(id);
			if (it == models.end()) return false;
			const auto path = std::format("ArcaneConduit\\{}.nif", it->second);
			Field<RE::TESModel>(form, 0xF8).model = RE::BSFixedString{path.c_str()};
			return true;
		}

		bool ApplyProjVariant(RE::TESForm* form, const json& v)
		{
			auto* proj = form ? form->As<RE::BGSProjectile>() : nullptr;
			if (!proj || !v.is_object()) return false;
			const float speed = v.value("speed", 0.0f), reach = v.value("reach", 0.0f), gravity = v.value("gravity", -1.0f);
			const bool ship = v.value("shipBattery",false);
			if (ship) {
				if (!(speed>0 && speed<=5000 && reach>0 && reach<=10000 && gravity==0) ||
				    v.contains("impact") || v.contains("orbit")) return false;
			} else if (!(speed >= 5 && speed <= 75 && reach >= 5 && reach <= 60 && gravity >= 0 && gravity <= 200)) return false;
			if (!ApplyRecordArt(form, v)) return false;
			static_assert(offsetof(RE::BGSProjectile, data) == 0x130);
			auto& data = proj->data;
			proj->muzzleFlashModel.model = RE::BSFixedString{""};
			if (!std::isfinite(data.speed) || !std::isfinite(data.range)) return false;
			using Flag = RE::BGSProjectileData::BGSProjectileFlags;
			data.type = static_cast<RE::BGSProjectileData::Type>(0);
			data.flags.reset(Flag::kHitScan, Flag::kExplosion, Flag::kExplosionAltTrigger, Flag::kPenetratesGeometry);
			data.explosionType = nullptr;
			if (ship) {
				data.flags.reset(Flag::kSeeksTarget, Flag::kCanPickUp);
				data.speed = speed;
				data.range = reach;
				data.gravity = 0.f;
				data.lifetime = reach/speed + .5f;
				data.collisionRadius = .08f;
				return true;
			}
			// Native PMIS velocity is already in m/s (14 became 980 in QASmoke).
			data.speed = speed;
			const float orbitSeconds = std::clamp(v.value("orbit",0),0,20) * .1f;
			// Reserve travel for the ring before the aimed leg begins.
			data.range = reach + orbitSeconds * (std::min)(speed,9.f);
			data.gravity = gravity / 100.0f;
			data.lifetime = reach / speed + 0.2f + orbitSeconds;
			if (v.contains("impact")) {
				auto* impact = RefForm(v.at("impact"), {RE::FormType::kEXPL});
				if (!impact) return false;
				data.explosionType = reinterpret_cast<RE::BGSExplosion*>(impact);
				data.flags.set(Flag::kExplosion);
			}
			return true;
		}

		bool ApplyHazdVariant(RE::TESForm* a_hazd, const json& a_v)
		{
			if (!a_hazd || a_hazd->GetFormType() != RE::FormType::kHAZD) {
				return false;
			}
			if (auto* spell = RefForm(a_v.value("spell", json{}), { RE::FormType::kSPEL })) {
				Field<RE::TESForm*>(a_hazd, kHazdSpell) = spell;
			}
			// "scale": a weaker copy (dual-cast priming residue). Radius and
			// lifetime are floats in the record (see Records.cpp), scaled only
			// when they read as sane floats.
			if (const auto it = a_v.find("scale"); it != a_v.end() && it->is_number()) {
				const float s = std::clamp(it->get<float>(), 0.05f, 4.0f);
				if (auto* hz = a_hazd->As<RE::BGSHazard>()) {
					for (auto* f : { reinterpret_cast<float*>(&hz->data.radius), reinterpret_cast<float*>(&hz->data.lifetime) }) {
						const float v = *f;
						if (std::isfinite(v) && v > 1.0e-4f && v < 1.0e6f) {
							*f = v * s;
						}
					}
				}
			}
			return true;
		}

		bool ApplyExplVariant(RE::TESForm* a_expl, const json& a_v)
		{
			if (!a_expl || a_expl->GetFormType() != RE::FormType::kEXPL || !ExplLayoutOk(a_expl)) {
				return false;
			}
			if (!ApplyRecordArt(a_expl, a_v)) return false;
			if (a_v.contains("art")) {
				Field<RE::TESForm*>(a_expl, kExplPlaced) = nullptr;
				Field<RE::TESForm*>(a_expl, kExplSpawnProjectile) = nullptr;
				Field<RE::TESForm*>(a_expl, kExplEnchantment) = nullptr;
			}
			if (auto* p = RefForm(a_v.value("spawnProjectile", json{}), { RE::FormType::kPROJ })) {
				Field<RE::TESForm*>(a_expl, kExplSpawnProjectile) = p;
			} else if (a_v.contains("spawnProjectile")) return false;
			if (const auto n = a_v.value("spawnCount", -1); n >= 0 && n < 256) {
				Field<std::uint32_t>(a_expl, kExplSpawnCount) = static_cast<std::uint32_t>(n);
			}
			if (const auto d = a_v.value("spawnSpread", -1.0f); d >= 0.0f && d <= 360.0f) {
				Field<float>(a_expl, kExplSpawnSpread) = d;
			}
			if (auto* pl = RefForm(a_v.value("placed", json{}), { RE::FormType::kHAZD, RE::FormType::kEXPL })) {
				Field<RE::TESForm*>(a_expl, kExplPlaced) = pl;
			}
			if (auto* en = RefForm(a_v.value("enchantment", json{}), { RE::FormType::kENCH })) {
				Field<RE::TESForm*>(a_expl, kExplEnchantment) = en;
			}
			return true;
		}

		// A pooled copy of a_base with a_v applied; returns its DynamicForms key
		// (so other variants can reference it) or "" when refused.
		[[nodiscard]] std::string Variant(RE::TESForm* a_base, std::string_view a_kind, const json& a_v)
		{
			if (!a_base) {
				return {};
			}
			const auto edid = SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>(a_base->GetFormID()));
			const auto key = std::format("{}:{}|{}", a_kind, edid.empty() ? std::format("{:08X}", a_base->GetFormID()) : std::string{ edid }, a_v.dump());
			if (auto* have = SFCF::DynamicForms::Find(kOwner, key)) {
				// Restore indexes all children before applying their payloads. Restore
				// absolute fields on demand, never multiply an existing hazard scale.
				if (a_v.contains("art") && !a_v.value("shipBattery",false) &&
					((a_kind == "proj" && !ApplyProjVariant(have, a_v)) ||
					 (a_kind == "expl" && !ApplyExplVariant(have, a_v)))) return {};
				return key;
			}
			auto* made = SFCF::DynamicForms::Create(kOwner, a_base, json{ { std::string{ a_kind } + "Variant", a_v } }, key);
			if (!made) {
				REX::WARN("[SpellForms] {} variant of {:08X} refused.", a_kind, a_base->GetFormID());
				return {};
			}
			// DynamicForms::Create clones and indexes. Owner callbacks run on restore.
			const bool applied = a_kind == "proj" ? ApplyProjVariant(made, a_v) :
				a_kind == "expl" ? ApplyExplVariant(made, a_v) :
				a_kind == "hazd" && ApplyHazdVariant(made, a_v);
			if (!applied) {
				(void)SFCF::DynamicForms::Dispose(made);
				return {};
			}
			REX::INFO("[SpellForms] {} variant {:08X} of {:08X} ({}).", a_kind, made->GetFormID(), a_base->GetFormID(), a_v.dump());
			return key;
		}

		// "explosion" in a spell payload: an EditorID, or
		// {"base": EXPL, "spawnProjectile": PROJ, "spawnCount": n, "spawnSpread": deg,
		//  "placed": HAZD|EXPL, "placedSpell": SPEL, "enchantment": ENCH}.
		// Returns what the MGEF variant should reference (EditorID or variant key).
		[[nodiscard]] std::string ResolveExplosion(const json& a_spec)
		{
			if (a_spec.is_string()) {
				return a_spec.get<std::string>();
			}
			if (!a_spec.is_object()) {
				return {};
			}
			auto* base = RefForm(a_spec.value("base", json{}), { RE::FormType::kEXPL });
			if (!base) {
				REX::WARN("[SpellForms] explosion spec without a valid base: {}.", a_spec.dump());
				return {};
			}
			json v = a_spec;
			v.erase("base");
			// A hazard that applies a given spell: its own variant first.
			if (v.contains("placedSpell")) {
				auto* hz = RefForm(v.value("placed", json{}), { RE::FormType::kHAZD });
				if (hz) {
					if (const auto key = Variant(hz, "hazd", json{ { "spell", v["placedSpell"] } }); !key.empty()) {
						v["placed"] = key;
					}
				}
				v.erase("placedSpell");
			}
			if (v.empty()) {
				return a_spec.value("base", std::string{});
			}
			return Variant(base, "expl", v);
		}

		// Build dependency leaves first. Fragments have no explosion of their own.
		bool PrepareRecords(json& data)
		{
			auto body = data.at("projectile");
			// Imported art borrows the physical record only. Preserve its own ID
			// in the variant key and restore payload, including fragment copies.
			auto projectile = [](const json& id) {
				return RefForm(D2Art::Stem(id.get_ref<const std::string&>(), false).empty() ?
					id : json("Arc_Proj_Fireburst"), {RE::FormType::kPROJ});
			};
			auto* base = projectile(body.at("base"));
			if (!base) return false;
			body["art"] = body.at("base");
			body.erase("base");
			if (data.contains("explosion")) {
				auto blast = data.at("explosion");
				blast["art"] = blast.at("base");
				if (!D2Art::Stem(blast.at("art").get_ref<const std::string&>(), true).empty())
					blast["base"] = "Arc_Expl_Bloom_Sm";
				if (blast.contains("fragment")) {
					auto* child = projectile(blast.at("fragment"));
					auto fragment = body;
					fragment.erase("orbit");
					fragment["art"] = blast.at("fragment");
					auto key = Variant(child, "proj", fragment);
					if (key.empty()) return false;
					blast.erase("fragment");
					blast["spawnProjectile"] = key;
				}
				auto key = ResolveExplosion(blast);
				if (key.empty()) return false;
				body["impact"] = key;
				data.erase("explosion");
			}
			auto key = Variant(base, "proj", body);
			if (key.empty()) return false;
			data["projectile"] = key;
			data["recordChain"] = true;
			return true;
		}

		// The pooled MGEF copy with a_spellData's delivery chain, or a_base when
		// nothing changes / variants are unavailable.
		[[nodiscard]] RE::EffectSetting* MgefVariant(RE::EffectSetting* a_base, const json& a_spellData)
		{
			if (!a_base || !MgefLayoutOk(a_base)) {
				return a_base;
			}
			json v = json::object();
			if (const auto d = DeliveryCode(a_spellData.value("delivery", std::string{})); d >= 0) {
				v["delivery"] = d;
			}
			if (const auto c = CastTypeCode(a_spellData.value("castType", std::string{})); c >= 0) {
				v["castType"] = c;
			}
			if (const auto p = a_spellData.value("projectile", std::string{}); !p.empty()) {
				v["projectile"] = p;
			}
			if (const auto it = a_spellData.find("explosion"); it != a_spellData.end()) {
				if (const auto x = ResolveExplosion(*it); !x.empty()) {
					v["explosion"] = x;
				}
			}
			if (a_spellData.value("recordChain", false)) v["recordChain"] = true;
			if (v.empty()) {
				return a_base;
			}
			const auto baseID = SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>(a_base->GetFormID()));
			const auto key = std::format("mgef:{}|{}", baseID.empty() ? std::format("{:08X}", a_base->GetFormID()) : std::string{ baseID }, v.dump());
			if (auto* have = SFCF::DynamicForms::Find(kOwner, key)) {
				// The parent SPEL may be visited before this MGEF in pass two.
				if (v.value("recordChain", false) && !ApplyMgefVariant(have, v)) return nullptr;
				return have->As<RE::EffectSetting>();
			}
			auto* made = SFCF::DynamicForms::Create(kOwner, a_base, json{ { "mgefVariant", v } }, key);
			auto* mgef = made ? made->As<RE::EffectSetting>() : nullptr;
			if (!mgef) {
				REX::WARN("[SpellForms] MGEF variant of {:08X} refused; the effect keeps its own delivery.", a_base->GetFormID());
				return a_base;
			}
			if (!ApplyMgefVariant(mgef, v)) {
				(void)SFCF::DynamicForms::Dispose(mgef);
				return a_base;
			}
			REX::INFO("[SpellForms] MGEF variant {:08X} of {:08X} ({}).", mgef->GetFormID(), a_base->GetFormID(), v.dump());
			return mgef;
		}

		[[nodiscard]] json Payload(std::string_view a_key, const SpellDB::FormSpec& a_spec, bool a_power, float a_scale = 1.0f)
		{
			json effects = json::array();
			for (const auto& e : a_spec.effects) {
				effects.push_back({ e.mgef, e.magnitude * a_scale, e.area, e.duration });
			}
			// The DB is the spell: a generic template supplies only the record
			// shape; name, keywords and effects come from the row. "source" is the
			// catalog SPEL the copy stands for (modules, EditorID lookups, legacy).
			const auto tmpl = a_spec.spellEditorID.empty() ? std::string{} : TemplateFor(a_spec);
			json       out{ { "key", a_key }, { "rune", a_spec.rune }, { "name", a_spec.name }, { "template", tmpl },
				      { "source", a_spec.spellEditorID }, { "keywords", a_spec.keywords }, { "effects", std::move(effects) },
				      { "starbornPower", a_power } };
			if (a_spec.rune == "craft:new" && a_spec.effects.empty()) out["materialOnly"] = true;
			if (!a_spec.behaviorRune.empty()) out["behaviorRune"] = a_spec.behaviorRune;
			if (!a_spec.delivery.empty()) out["delivery"] = a_spec.delivery;
			if (!a_spec.castType.empty()) out["castType"] = a_spec.castType;
			if (!a_spec.projectile.empty()) out["projectile"] = a_spec.projectile.front() == '{' ?
				json::parse(a_spec.projectile, nullptr, false) : json(a_spec.projectile);
			if (!a_spec.explosion.empty()) {
				out["explosion"] = a_spec.explosion.front() == '{' ? json::parse(a_spec.explosion, nullptr, false) : json(a_spec.explosion);
			}
			if (a_spec.range > 0.0f) out["range"] = a_spec.range;
			if (a_scale != 1.0f) out["scale"] = a_scale;
			return out;
		}

		[[nodiscard]] float LongestEffect(const json& a_data)
		{
			float longest = 0.0f;
			if (const auto it = a_data.find("effects"); it != a_data.end() && it->is_array()) {
				for (const auto& row : *it) {
					if (row.is_array() && row.size() >= 4) {
						longest = (std::max)(longest, static_cast<float>(row[3].get<std::int32_t>()));
					}
				}
			}
			return longest;
		}

		Slot& SlotFor(RE::SpellItem* a_form)
		{
			if (const auto it = g_byForm.find(a_form); it != g_byForm.end()) {
				return g_slots[it->second];
			}
			g_byForm[a_form] = g_slots.size();
			g_slots.push_back(Slot{ .form = a_form });
			return g_slots.back();
		}

		void Bind(Slot& a_slot, std::string a_key)
		{
			if (!a_slot.key.empty()) {
				if (const auto it = g_byKey.find(a_slot.key); it != g_byKey.end() && g_slots[it->second].form == a_slot.form) {
					g_byKey.erase(it);
				}
			}
			a_slot.key = std::move(a_key);
			g_byKey[a_slot.key] = static_cast<std::size_t>(&a_slot - g_slots.data());
		}

		// Fills the form from its payload: engine copy of the template (so a
		// recycled slot takes the new template's delivery, casting type and
		// keywords), then name and effect items. With a_copy false only name
		// and effects are written (a fresh Create already copied the base).
		// Starborn-power keywords (Starfield.esm). Skill-tree mods scale powers
		// with perk entry points on the spell tab that test HasKeyword
		// Artifact_Power (e.g. Starborn Perk Tree); the player's own powers also
		// carry StarPower_Self or StarPower_Aimed. Design §30.
		constexpr RE::TESFormID kArtifactPower = 0x001EC4E4;
		constexpr RE::TESFormID kStarPowerSelf = 0x002C5A61;
		constexpr RE::TESFormID kStarPowerAimed = 0x002C5A64;
		constexpr std::size_t   kSpellDelivery = 0x209;  // u8, SPIT delivery (0 = self), design §28

		[[nodiscard]] RE::BGSKeyword* Keyword(RE::TESFormID a_id)
		{
			return RE::TESForm::LookupByID<RE::BGSKeyword>(a_id);
		}

		[[nodiscard]] bool IsSelfDelivered(const RE::SpellItem* a_spell)
		{
			return *(reinterpret_cast<const std::uint8_t*>(a_spell) + kSpellDelivery) == 0;
		}

		// Adds Artifact_Power + StarPower_Self/Aimed to a runtime copy. Never
		// touches a keyword array the copy shares with its template.
		void MarkStarbornPower(RE::SpellItem* a_spell, const RE::SpellItem* a_base, std::string_view a_key)
		{
			auto&       mine = static_cast<RE::BGSKeywordForm&>(*a_spell);
			const auto* theirs = static_cast<const RE::BGSKeywordForm*>(a_base);
			if (mine.keywords.size() != 0 && (theirs && mine.keywords.data() == theirs->keywords.data())) {
				REX::WARN("[SpellForms] {}: {:08X} shares its keyword array with template {:08X}; not marked as a Starborn power.",
					a_key, a_spell->GetFormID(), a_base->GetFormID());
				return;
			}
			auto* power = Keyword(kArtifactPower);
			auto* kind = Keyword(IsSelfDelivered(a_spell) ? kStarPowerSelf : kStarPowerAimed);
			if (!power || !kind) {
				static bool warned = false;
				if (!warned) {
					warned = true;
					REX::WARN("[SpellForms] Starborn power keywords not found (Artifact_Power {}, StarPower {}); spells are not marked.",
						power ? "ok" : "missing", kind ? "ok" : "missing");
				}
				return;
			}
			mine.AddKeyword(power);
			mine.AddKeyword(kind);
		}

		// Takes the marks off a recycled slot whose new rune is not a power,
		// keeping any the template itself has.
		void UnmarkStarbornPower(RE::SpellItem* a_spell, const RE::SpellItem* a_base)
		{
			auto&       mine = static_cast<RE::BGSKeywordForm&>(*a_spell);
			const auto* theirs = static_cast<const RE::BGSKeywordForm*>(a_base);
			if (mine.keywords.size() == 0 || (theirs && mine.keywords.data() == theirs->keywords.data())) {
				return;
			}
			for (const auto id : { kArtifactPower, kStarPowerSelf, kStarPowerAimed }) {
				if (auto* kw = Keyword(id); kw && (!theirs || !theirs->HasKeyword(kw))) {
					mine.RemoveKeyword(kw);
				}
			}
		}

		[[nodiscard]] bool WantsStarbornPower(const json& a_data)
		{
			const auto it = a_data.find("starbornPower");
			return (it != a_data.end() && it->is_boolean()) ? it->get<bool>() : g_settings.starbornPower;
		}

		[[nodiscard]] bool Write(RE::SpellItem* a_spell, const json& a_data, bool a_copy)
		{
			auto key = a_data.value("key", a_data.value("rune", std::string{}));
			if (key.empty()) {
				return false;
			}
			auto& slot = SlotFor(a_spell);
			Bind(slot, key);
			slot.recipe.clear();
			slot.traits = {};
            slot.effectSeconds = LongestEffect(a_data);
			if (a_data.contains("projectile") && a_data.at("projectile").is_object()) {
				const auto& body = a_data.at("projectile");
				slot.effectSeconds += body.value("reach", 60.0f) / std::max(5.0f, body.value("speed", 5.0f)) +
					0.2f + std::clamp(body.value("orbit",0),0,20) * .1f;
			}
			if (SFCF::DynamicForms::InEarlyRestore()) {
				return true;  // only the id has to exist this early; no engine allocation
			}

			const bool fresh = a_data.value("factorySpell", false);
			json resolved;
			const bool chain = fresh && a_data.contains("projectile") && a_data.at("projectile").is_object();
			if (chain) {
				resolved = a_data;
				if (!PrepareRecords(resolved)) return false;
			}
			const auto tmplID = a_data.value("template", std::string{});
			auto*      base = tmplID.empty() ? nullptr : SFCF::Forms::ByEditorID<RE::SpellItem>(tmplID);
			if (!fresh && !base) {
				REX::WARN("[SpellForms] {}: template SPEL '{}' not found.", key, tmplID);
				return false;
			}
			if (!fresh && a_copy && !SFCF::DynamicForms::Engine::CopyInto(a_spell, base)) {
				REX::WARN("[SpellForms] {}: engine copy from {:08X} refused.", key, base->GetFormID());
				return false;
			}
			// The catalog spell this copy stands for: modules see it (StaticOf) and
			// EditorID lookups on the copy answer with its EditorID.
			auto srcID = a_data.value("source", tmplID);
			if (fresh && (a_data.contains("behaviorRune") || (a_copy && key.starts_with("craft:v2:")))) {
				// Rebuild the effective keywords from the recipe, including any
				// switches, before accepting a restored dynamic record.
				constexpr std::string_view prefix = "craft:v2:";
				const auto scale = key.rfind(':');
				if (!key.starts_with(prefix) || scale == std::string::npos) return false;
				const auto power = key.rfind(':', scale - 1);
				if (power == std::string::npos || power <= prefix.size()) return false;
				const auto recipe = std::string_view(key).substr(prefix.size(), power - prefix.size());
				const auto decoded = SpellCraft::Decode(recipe, 0);
				if (!decoded || decoded->spec.behaviorRune != a_data.value("behaviorRune", std::string{}) ||
				    a_data.value("keywords", json::array()) != json(decoded->spec.keywords)) return false;
				// A standalone shape restores its delivery from the recipe alone.
				// Only authored profiles need an alias for identity-based handlers.
				if (!decoded->spec.behaviorRune.empty()) {
					const auto* profile = SpellDB::Form(decoded->spec.behaviorRune);
					if (!profile) return false;
					srcID = profile->spellEditorID;
				}
				slot.recipe = decoded->encoded;
				slot.recipeIndex = 0;
				slot.traits = decoded->traits;
			}
			auto*      source = srcID == tmplID ? base : SFCF::Forms::ByEditorID<RE::SpellItem>(srcID);
			slot.behaviorID = fresh ? srcID : std::string{};
			slot.base = fresh ? nullptr : (source ? source : base);
			// A catalog profile can exist without a static SPEL. Its stable
			// identity is still available to handlers via BehaviorID.
			const auto* alias = fresh ? source : slot.base;
			SFCF::EditorIDIndex::SetAlias(static_cast<std::uint32_t>(a_spell->GetFormID()),
				alias ? static_cast<std::uint32_t>(alias->GetFormID()) : 0u);
			if (fresh) {
				static_cast<RE::BGSKeywordForm&>(*a_spell).keywords.clear();
				const int delivery = DeliveryCode(a_data.value("delivery", std::string{}));
				if (delivery < 0) return false;
				Field<std::uint8_t>(a_spell, kSpellDelivery) = static_cast<std::uint8_t>(delivery);
			}
			if (fresh || base != slot.base || key.starts_with("craft:v1:")) {
				ApplyKeywords(a_spell, base, a_data, key);
			}
			// After the copy (which resets keywords to the template's), so a
			// recycled slot is marked again or left plain by its new rune.
			if (WantsStarbornPower(a_data)) {
				MarkStarbornPower(a_spell, base, key);
			} else {
				UnmarkStarbornPower(a_spell, base);
			}

			if (const auto name = a_data.value("name", std::string{}); !name.empty()) {
				static_cast<RE::TESFullName&>(*a_spell).fullName = std::string_view{ name };
			}

			const auto  it = a_data.find("effects");
			const auto& fx = (it != a_data.end() && it->is_array()) ? *it : json::array();
			auto&       list = a_spell->listOfEffects;
			if (fresh) {
				if ((fx.empty() && !a_data.value("materialOnly", false)) || fx.size() > SpellLimits::effectsPerStage || list.size() > fx.size()) return false;
				while (list.size() < fx.size()) {
					const auto n = list.size();
					const auto& row = fx[n];
					if (!row.is_array() || row.size() != 4 || !row[0].is_string()) return false;
					RE::EffectItem seed{};
					seed.effectSetting = SFCF::Forms::ByEditorID<RE::EffectSetting>(row[0].get<std::string>());
					if (!seed.effectSetting || !AppendEffect(a_spell, &seed) || list.size() != n + 1) return false;
				}
			} else {
				while (fx.size() > list.size() && list.size() > 0 && AppendEffect(a_spell, list[0])) {}
			}
			if (fx.size() > list.size()) {
				REX::WARN("[SpellForms] {}: {} effect(s) in the DB, the copy holds {}; extra ones dropped.",
					key, fx.size(), list.size());
			}
			for (std::uint32_t i = 0; i < list.size() && i < fx.size(); ++i) {
				RE::EffectItem* e = list[i];
				const auto&     row = fx[i];
				if (!e || !row.is_array() || row.size() < 4) {
					if (fresh) return false;
					continue;
				}
				if (auto* mgef = SFCF::Forms::ByEditorID<RE::EffectSetting>(row[0].get<std::string>())) {
					e->effectSetting = WantsDelivery(a_data) ? MgefVariant(mgef, chain ? resolved : a_data) : mgef;
					if (chain && (!e->effectSetting || e->effectSetting == mgef ||
						Field<RE::TESForm*>(e->effectSetting, kMgefProjectile) != RefForm(resolved.at("projectile"), {RE::FormType::kPROJ}))) return false;
				} else {
					if (fresh) return false;
					REX::WARN("[SpellForms] {}: no MGEF '{}'; effect {} keeps the template's.", key, row[0].get<std::string>(), i);
				}
				e->magGlobal = nullptr;
				e->areaGlobal = nullptr;
				e->durationGlobal = nullptr;
				e->data.magnitude = row[1].get<float>();
				// Engine area stays 0, as on every static catalog SPEL in the ESM.
				// The DB row's area is the catalog's module radius in legacy units
				// (280, 300 ...); written here it made the engine apply the effect
				// to everything within that radius of the target -- the caster
				// included (2026-12-15: a Fearpulse test cast frenzied the player
				// and the game died). Modules read their own radius.
				e->data.area = 0.0f;
				e->data.duration = row[3].get<std::int32_t>();
			}
			// Spell-level delivery to match the effects' (the engine reads both).
			if (const auto d = DeliveryCode(a_data.value("delivery", std::string{})); d >= 0) {
				Field<std::uint8_t>(a_spell, kSpellDelivery) = static_cast<std::uint8_t>(d);
			}
			if (const auto c = CastTypeCode(a_data.value("castType", std::string{})); c >= 0) {
				Field<std::uint8_t>(a_spell, kSpellCastType) = static_cast<std::uint8_t>(c);
			}
			if (const auto range = a_data.find("range"); range != a_data.end() && range->is_number()) {
				Field<float>(a_spell, kSpellRange) = range->get<float>();
			}

			if (a_copy && key.starts_with("craft:v1:")) {
				// Existing sidecars store the recipe in the key. Strip the power
				// and scale suffixes from the right because recipe JSON uses colons.
				constexpr auto recipeStart = std::string_view{ "craft:v1:" }.size();
				const auto scaleSeparator = key.rfind(':');
				if (scaleSeparator > recipeStart && scaleSeparator != std::string::npos) {
					const auto powerSeparator = key.rfind(':', scaleSeparator - 1);
					if (powerSeparator > recipeStart && powerSeparator != std::string::npos) {
						const auto recipe = std::string_view{ key }.substr(recipeStart, powerSeparator - recipeStart);
						// Resolve legacy presets by EditorID after a catalog reorder.
						const auto& forms = Config::Get().Forms();
						const auto form = std::find_if(forms.begin(), forms.end(),
							[&](const FormDef& candidate) { return candidate.spellEditorID == srcID; });
						if (form != forms.end()) {
							const auto index = static_cast<std::size_t>(form - forms.begin());
							if (auto decoded = SpellCraft::Decode(recipe, index)) {
								slot.recipe = std::move(decoded->encoded);
								slot.recipeIndex = index;
								slot.traits = decoded->traits;
							}
						}
					}
				}
			}
			return true;
		}

		void Hold(Slot& a_slot, bool used = true)
		{
			if (used) SFCF::DynamicForms::Touch(a_slot.form);
			a_slot.lastUse = g_clock;
			a_slot.holdUntil = g_clock + a_slot.effectSeconds + g_settings.reuseMargin;
		}

        // DynamicForms restores the loaded save's own records and parks
        // entries from a different save. Census may also park old records.
        // Reconcile by owner+key instead of dereferencing a stale form pointer
        // or accidentally recognizing a form now owned by another subsystem.
        void PruneSlots()
        {
            std::erase_if(g_slots, [](const Slot& s) {
                return !s.form || s.key.empty() || SFCF::DynamicForms::Find(kOwner, s.key) != s.form;
            });
            g_byForm.clear();
            g_byKey.clear();
            for (std::size_t i = 0; i < g_slots.size(); ++i) {
                g_byForm[g_slots[i].form] = i;
                g_byKey[g_slots[i].key] = i;
            }
        }

		[[nodiscard]] bool InFlight(const RE::SpellItem* spell)
		{
			const auto id = spell->GetFormID();
			return Mortar::UsesSpell(id) || Portal::UsesSpell(id);
		}

		// Least recently used slot whose hold has run out.
		[[nodiscard]] Slot* Evictable()
		{
			Slot* best = nullptr;
			for (auto& s : g_slots) {
				if (s.form && !s.key.starts_with("craft:v2:") && g_clock >= s.holdUntil &&
				    (!best || s.lastUse < best->lastUse) && !InFlight(s.form)) {
					best = &s;
				}
			}
			return best;
		}

		// key -> slot: hit, new form while the pool has room, else recycle.
		[[nodiscard]] RE::SpellItem* Acquire(const std::string& a_key, const SpellDB::FormSpec& a_spec, bool a_power, float a_scale = 1.0f)
		{
			if (const auto it = g_byKey.find(a_key); it != g_byKey.end()) {
				auto& s = g_slots[it->second];
				if (s.form && SFCF::DynamicForms::Find(kOwner, a_key) == s.form) {
					s.lastUse = g_clock;
					return s.form;
				}
			}
			if (!SFCF::DynamicForms::Available()) {
				return nullptr;
			}
			PruneSlots();
			auto payload = Payload(a_key, a_spec, a_power, a_scale);
			if (a_key.starts_with("craft:v2:")) {
                if (g_settings.hardCap != 0 && !SFCF::DynamicForms::Find(kOwner, a_key)) {
                    const auto owned = SFCF::DynamicForms::Owned(kOwner);
                    const auto count = std::ranges::count_if(owned, [](auto* f) {
                        return f && f->GetFormType() == RE::FormType::kSPEL;
                    });
                    if (static_cast<std::size_t>(count) >= g_settings.hardCap) {
                        REX::WARN("[SpellForms] pool hard cap reached; refusing new crafted spell instead of replacing an active effect.");
                        return nullptr;
                    }
                }
				payload["factorySpell"] = true;
				payload.erase("template");
				payload.erase("source");
				auto* form = SFCF::DynamicForms::CreateNew(kOwner, RE::FormType::kSPEL, payload, a_key);
				auto* spell = form ? form->As<RE::SpellItem>() : nullptr;
				if (!spell || !Write(spell, payload, false)) {
					if (form) (void)SFCF::DynamicForms::Dispose(form);
					PruneSlots();
					return nullptr;
				}
				SlotFor(spell).lastUse = g_clock;
				return spell;
			}

			// New slot: below the target size, or past it when every slot is still
			// held (the pool grows like a plugin gets new records; created ids are
			// plentiful). iPoolHardCap > 0 stops the growth.
			auto create = [&](const char* a_why) -> RE::SpellItem* {
				auto* tmpl = SFCF::Forms::ByEditorID<RE::SpellItem>(a_spec.spellEditorID);
				if (!tmpl) {
					REX::WARN("[SpellForms] '{}': template SPEL '{}' not found.", a_key, a_spec.spellEditorID);
					return nullptr;
				}
				auto* form = SFCF::DynamicForms::Create(kOwner, tmpl, payload, a_key);
				auto* spell = form ? form->As<RE::SpellItem>() : nullptr;
				if (!spell) {
					if (form) {
						(void)SFCF::DynamicForms::Dispose(form);
					}
					REX::WARN("[SpellForms] '{}': the engine refused the runtime copy.", a_key);
					return nullptr;
				}
				// Create may hand back a parked form of another template: copy again.
				if (!Write(spell, payload, true)) {
					return nullptr;
				}
				SlotFor(spell).lastUse = g_clock;
				REX::INFO("[SpellForms] {} {:08X} for '{}' from template {:08X} (pool {}, target {}).", a_why,
					spell->GetFormID(), a_key, tmpl->GetFormID(), g_slots.size(), g_settings.poolSize);
				return spell;
			};

			if (g_slots.size() < g_settings.poolSize) {
				return create("built");
			}

			if (auto* slot = Evictable()) {
				const auto old = slot->key;
				if (!Write(slot->form, payload, true)) {
					return nullptr;
				}
				SFCF::DynamicForms::SetData(slot->form, payload);
				(void)SFCF::DynamicForms::SetKey(slot->form, a_key);
				slot->lastUse = g_clock;
				REX::INFO("[SpellForms] recycled {:08X}: '{}' -> '{}'.", slot->form->GetFormID(), old, a_key);
				return slot->form;
			}

			if (g_settings.hardCap != 0 && g_slots.size() >= g_settings.hardCap) {
				REX::WARN("[SpellForms] pool at its hard cap ({} slots, all held); '{}' casts its static SPEL.",
					g_slots.size(), a_key);
				return nullptr;
			}
			return create("grew the pool with");
		}

		// After a load every slot may still have effects in the save: hold them all.
		void HoldAllAfterLoad()
		{
			PruneSlots();
			for (auto& s : g_slots) {
				Hold(s, false);  // protect restored effects without recording a cast
			}
		}

		// One copier test: clone a PROJ/EXPL/HAZD by EditorID and compare.
		void RunCopyTest(std::string_view a_editorID)
		{
			auto* form = SFCF::Forms::ByEditorID(std::string{ a_editorID });
			const auto type = form ? form->GetFormType() : RE::FormType::kNONE;
			const char* label = type == RE::FormType::kPROJ ? "projectile" :
			                    type == RE::FormType::kEXPL ? "explosion" :
			                    type == RE::FormType::kHAZD ? "hazard" :
			                                                  nullptr;
			if (!label) {
				REX::WARN("[SpellForms] copy test: '{}' is not a PROJ, EXPL or HAZD.", a_editorID);
				return;
			}
			// "proj:test" stays the projectile key so older sidecars still match.
			const auto key = type == RE::FormType::kPROJ ? std::string{ "proj:test" } : std::format("copy:{}", a_editorID);
			auto* copy = SFCF::DynamicForms::Create(kOwner, form, json{ { "test", label } }, key);
			if (!copy) {
				REX::WARN("[SpellForms] {} test: copy of {:08X} refused (see the DynamicForms lines).", label, form->GetFormID());
				return;
			}
			const auto a = SFCF::DynamicForms::Copiers::Describe(form);
			const auto b = SFCF::DynamicForms::Copiers::Describe(copy);
			REX::INFO("[SpellForms] {} test: '{}' {:08X} [{}] -> copy {:08X} [{}]: {}.", label, a_editorID,
				form->GetFormID(), a, copy->GetFormID(), b, (!a.empty() && a == b) ? "same" : "DIFFERENT");
		}

		// [SpellDB] sTestProjectile: comma-separated EditorIDs of PROJ/EXPL/HAZD forms.
		void RunProjectileTest()
		{
			std::string_view rest{ g_testProjectile };
			while (!rest.empty()) {
				const auto comma = rest.find(',');
				auto       item = rest.substr(0, comma);
				rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
				while (!item.empty() && item.front() == ' ') item.remove_prefix(1);
				while (!item.empty() && item.back() == ' ') item.remove_suffix(1);
				if (!item.empty()) {
					RunCopyTest(item);
				}
			}
		}

		// [SpellDB] sTestPerk: give the player that perk, then run the engine's
		// spell entry points (as the active-effect setup does) on the plain and
		// the Starborn-power variant of the test rune. A perk keyed on
		// Artifact_Power must change only the power variant. Also checks the
		// StarPower actor value a Conduit power cast would draw on (§31.2).
		void RunPerkTest()
		{
			if (g_testRune.empty()) {
				return;
			}
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			if (const auto* av = RE::ActorValue::GetSingleton(); av && av->starPower) {
				REX::INFO("[SpellForms] test: StarPower AV {:08X} '{}', player at {:.0f}%.", av->starPower->GetFormID(),
					SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>(av->starPower->GetFormID())),
					SFCF::StarPower::GetPercent(player) * 100.0f);
			} else {
				REX::WARN("[SpellForms] test: StarPower actor value not found.");
			}
			if (g_testPerk.empty()) {
				return;
			}
			// "<perk>" compares the test rune's plain/power variants;
			// "<perk>@<SPEL>" compares that spell with a runtime copy of it.
			const auto  at = g_testPerk.find('@');
			const auto  perkID = g_testPerk.substr(0, at);
			const auto  spellID = at == std::string::npos ? std::string{} : g_testPerk.substr(at + 1);
			auto*       perkForm = SFCF::Forms::ByEditorID(perkID);
			auto*       perk = perkForm && perkForm->GetFormType() == RE::FormType::kPERK ? static_cast<RE::BGSPerk*>(perkForm) : nullptr;
			if (!perk) {
				REX::WARN("[SpellForms] perk test: '{}' is not a PERK (is its plugin loaded?).", perkID);
				return;
			}
			if (!ARC::NativePerks::AddPerk(player, perk)) {
				REX::WARN("[SpellForms] perk test: native perk calls unavailable.");
				return;
			}
			// A perk added this frame is not active yet (first run: x1): read
			// the entry points a little later from the clock task.
			g_perkTestPerk = perk;
			g_perkTestDue = g_clock + kPerkTestDelay;
		}

		void EvaluatePerkTest()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* perk = g_perkTestPerk;
			g_perkTestPerk = nullptr;
			if (!player || !perk) {
				return;
			}
			const auto  at = g_testPerk.find('@');
			const auto  perkID = g_testPerk.substr(0, at);
			const auto  spellID = at == std::string::npos ? std::string{} : g_testPerk.substr(at + 1);
			using ARC::NativePerks::SpellEntryPoint;
			if (!spellID.empty()) {
				auto* orig = SFCF::Forms::ByEditorID<RE::SpellItem>(spellID);
				auto* copyForm = orig ? SFCF::DynamicForms::Create(kOwner, orig, json{ { "test", "spell" } }, "copy:" + spellID) : nullptr;
				auto* copy = copyForm ? copyForm->As<RE::SpellItem>() : nullptr;
				if (!copy) {
					REX::WARN("[SpellForms] perk test: no spell '{}' or its copy was refused.", spellID);
					return;
				}
				const auto dO = SpellEntryPoint(ARC::NativePerks::kModSpellDuration, player, orig, player, 1.0f);
				const auto dC = SpellEntryPoint(ARC::NativePerks::kModSpellDuration, player, copy, player, 1.0f);
				const auto mO = SpellEntryPoint(ARC::NativePerks::kModSpellMagnitude, player, orig, player, 1.0f);
				const auto mC = SpellEntryPoint(ARC::NativePerks::kModSpellMagnitude, player, copy, player, 1.0f);
				const bool applies = dO != 1.0f || mO != 1.0f;
				REX::INFO("[SpellForms] perk test: '{}' {:08X} on '{}' {:08X} / copy {:08X}: duration x{} / x{}, magnitude x{} / x{}: {}.",
					perkID, perk->GetFormID(), spellID, orig->GetFormID(), copy->GetFormID(), dO, dC, mO, mC,
					!applies ? "perk does not apply" : (dO == dC && mO == mC) ? "copy scaled the same" : "COPY DIFFERS");
				return;
			}
			auto* plain = Get(g_testRune, false);
			auto* power = Get(g_testRune, true);
			if (!plain || !power) {
				REX::WARN("[SpellForms] perk test: no runtime spell for '{}'.", g_testRune);
				return;
			}
			const auto durPlain = SpellEntryPoint(ARC::NativePerks::kModSpellDuration, player, plain, player, 1.0f);
			const auto durPower = SpellEntryPoint(ARC::NativePerks::kModSpellDuration, player, power, player, 1.0f);
			const auto magPlain = SpellEntryPoint(ARC::NativePerks::kModSpellMagnitude, player, plain, player, 1.0f);
			const auto magPower = SpellEntryPoint(ARC::NativePerks::kModSpellMagnitude, player, power, player, 1.0f);
			const bool scaled = (durPower != durPlain) || (magPower != magPlain);
			REX::INFO("[SpellForms] perk test: '{}' {:08X} on plain {:08X} / power {:08X}: duration x{} / x{}, magnitude x{} / x{}: {}.",
				perkID, perk->GetFormID(), plain->GetFormID(), power->GetFormID(), durPlain, durPower, magPlain, magPower,
				scaled ? "power variant scaled" : "NOT SCALED");
		}

		// [SpellDB] sTestDelivery = "<delivery>[:<PROJ>[:<EXPL>]]": build the test
		// rune with that delivery chain (key "<rune>#delivery"), log the spell
		// and MGEF fields and cast it natively at the picked target.
		void RunDeliveryTest()
		{
			if (g_testDelivery.empty() || g_testRune.empty()) {
				return;
			}
			const auto* spec = SpellDB::Form(g_testRune);
			if (!spec) {
				return;
			}
			std::vector<std::string> parts;
			for (std::string_view rest{ g_testDelivery }; !rest.empty();) {
				const auto c = rest.find(':');
				parts.emplace_back(rest.substr(0, c));
				rest = c == std::string_view::npos ? std::string_view{} : rest.substr(c + 1);
			}
			auto data = Payload(g_testRune + "#delivery", *spec, false);
			data["delivery"] = parts[0];
			if (parts.size() > 1 && !parts[1].empty()) data["projectile"] = parts[1];
			if (parts.size() > 2 && !parts[2].empty()) data["explosion"] = parts[2];
			// "...:<EXPL>:<spawn PROJ>:<count>": a cluster explosion variant.
			if (parts.size() > 4 && !parts[2].empty() && !parts[3].empty()) {
				data["explosion"] = json{ { "base", parts[2] }, { "spawnProjectile", parts[3] },
					{ "spawnCount", std::atoi(parts[4].c_str()) }, { "spawnSpread", 45.0f } };
			}
			data["range"] = 4000.0f;
			const std::string key = g_testRune + "#delivery";
			RE::SpellItem* spell = nullptr;
			if (auto* have = SFCF::DynamicForms::Find(kOwner, key)) {
				spell = have->As<RE::SpellItem>();
				if (spell) {
					(void)Write(spell, data, true);
				}
			} else if (auto* tmpl = SFCF::Forms::ByEditorID<RE::SpellItem>(data.value("template", std::string{}))) {
				auto* made = SFCF::DynamicForms::Create(kOwner, tmpl, data, key);
				spell = made ? made->As<RE::SpellItem>() : nullptr;
				// Create hands back a plain copy of the template: the DB row
				// (delivery, projectile, explosion, range) still has to be written.
				if (spell && !Write(spell, data, true)) {
					REX::WARN("[SpellForms] delivery test: writing '{}' failed.", key);
				}
			}
			if (!spell) {
				REX::WARN("[SpellForms] delivery test: no spell built for '{}'.", key);
				return;
			}
			auto* e = spell->listOfEffects.size() ? spell->listOfEffects[0] : nullptr;
			auto* m = e ? static_cast<RE::TESForm*>(e->effectSetting) : nullptr;
			auto* p = m ? Field<RE::TESForm*>(m, kMgefProjectile) : nullptr;
			auto* x = m ? Field<RE::TESForm*>(m, kMgefExplosion) : nullptr;
			if (x && x->GetFormType() == RE::FormType::kEXPL && SFCF::DynamicForms::IsDynamic(x)) {
				auto* sp = Field<RE::TESForm*>(x, kExplSpawnProjectile);
				REX::INFO("[SpellForms] delivery test: explosion variant {:08X} spawns {:08X} x{} at {} deg.", x->GetFormID(),
					sp ? sp->GetFormID() : 0, Field<std::uint32_t>(x, kExplSpawnCount), Field<float>(x, kExplSpawnSpread));
			}
			REX::INFO("[SpellForms] delivery test: {:08X} delivery {} cast {} range {}; MGEF {:08X} delivery {} cast {} projectile {:08X} explosion {:08X}.",
				spell->GetFormID(), Field<std::uint8_t>(spell, kSpellDelivery), Field<std::uint8_t>(spell, kSpellCastType),
				Field<float>(spell, kSpellRange), m ? m->GetFormID() : 0, m ? Field<std::uint8_t>(m, kMgefDelivery) : 0,
				m ? Field<std::uint8_t>(m, kMgefCastType) : 0, p ? p->GetFormID() : 0, x ? x->GetFormID() : 0);
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* target = player ? Targeting::PickSpellTarget(player, spell) : nullptr;
			if (!target) {
				REX::INFO("[SpellForms] delivery test: no target in range.");
				return;
			}
			const bool ok = NativeCast::Apply(player, spell, target);
			REX::INFO("[SpellForms] delivery test: native cast of {:08X} on {:08X}: {}.", spell->GetFormID(), target->GetFormID(),
				ok ? "dispatched" : "native cast unavailable");
		}

		void RunTest()
		{
			RunDeliveryTest();
			RunProjectileTest();
			if (g_testRune.empty()) {
				return;
			}
			auto* spell = Get(g_testRune);
			if (!spell) {
				REX::WARN("[SpellForms] test: no runtime spell for '{}'.", g_testRune);
				return;
			}
			const auto& list = spell->listOfEffects;
			const auto* e = list.size() ? list[0] : nullptr;
			REX::INFO("[SpellForms] test: '{}' is runtime spell {:08X} '{}', {} effect(s), first magnitude {} area {} duration {}.",
				g_testRune, spell->GetFormID(), spell->GetFullName(), list.size(),
				e ? e->data.magnitude : 0.0f, e ? e->data.area : 0.0f, e ? e->data.duration : 0);
			// Modules find a spell's data by its EditorID: the copy must answer with
			// the catalog spell's (EditorIDIndex alias).
			REX::INFO("[SpellForms] test: copy {:08X} answers EditorID '{}'.", spell->GetFormID(),
				SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>(spell->GetFormID())));
			// 272 call sites test spell keywords: a copy must carry its template's.
			if (auto* base = StaticOf(spell)) {
				auto&       kwMine = static_cast<RE::BGSKeywordForm&>(*spell);
				const auto& kwBase = static_cast<const RE::BGSKeywordForm&>(*base);
				// Power marks this copy has and its template does not.
				std::uint32_t marks = 0;
				std::string   marked;
				for (const auto [id, name] : { std::pair{ kArtifactPower, "Artifact_Power" }, std::pair{ kStarPowerSelf, "StarPower_Self" },
						 std::pair{ kStarPowerAimed, "StarPower_Aimed" } }) {
					if (auto* kw = Keyword(id); kw && kwMine.HasKeyword(kw) && !kwBase.HasKeyword(kw)) {
						++marks;
						marked += std::format(" {}", name);
					}
				}
				const auto mine = kwMine.keywords.size() - marks;
				const auto theirs = kwBase.keywords.size();
				REX::INFO("[SpellForms] test: keywords on the copy {}, on template {:08X} {}{}.", mine,
					base->GetFormID(), theirs, mine == theirs ? "" : " (MISMATCH: Copy does not carry keywords)");
				REX::INFO("[SpellForms] test: Starborn power marks:{} (option {}).", marks ? marked : " none",
					g_settings.starbornPower ? "on" : "off");
			}
			RunPerkTest();
			if (!g_settings.testCast) {
				return;
			}
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* target = player ? Targeting::PickSpellTarget(player, spell) : nullptr;
			if (!target) {
				REX::INFO("[SpellForms] test: no target in range for the cast.");
				return;
			}
			const bool ok = NativeCast::Apply(player, spell, target);
			NoteCast(spell);
			REX::INFO("[SpellForms] test: native cast of {:08X} on {:08X}: {}.", spell->GetFormID(), target->GetFormID(),
				ok ? "dispatched" : "native cast unavailable");
		}

		class LoadGameSink final : public RE::BSTEventSink<RE::TESLoadGameEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESLoadGameEvent&, RE::BSTEventSource<RE::TESLoadGameEvent>*) override
			{
				SFCF::MainThread::Post([] {
					HoldAllAfterLoad();
					if (!g_testRune.empty() || !g_testProjectile.empty()) {
						g_testDue = g_clock + kAfterLoadDelay;
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class PauseBeginSink final : public RE::BSTEventSink<RE::BIUIMenuVisiblePausedBeginEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::BIUIMenuVisiblePausedBeginEvent&,
				RE::BSTEventSource<RE::BIUIMenuVisiblePausedBeginEvent>*) override
			{
				++g_pauseDepth;
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class PauseEndSink final : public RE::BSTEventSink<RE::BIUIMenuVisiblePausedEndEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::BIUIMenuVisiblePausedEndEvent&,
				RE::BSTEventSource<RE::BIUIMenuVisiblePausedEndEvent>*) override
			{
				if (g_pauseDepth.load() > 0) {
					--g_pauseDepth;
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		LoadGameSink   g_loadSink;
		PauseBeginSink g_pauseBegin;
		PauseEndSink   g_pauseEnd;
	}

	void Install(const Settings& a_settings)
	{
		g_settings = a_settings;
		g_settings.poolSize = (std::max)(g_settings.poolSize, std::size_t{ 8 });
		g_testRune.assign(a_settings.testRune);
		g_testProjectile.assign(a_settings.testProjectile);
		g_testPerk.assign(a_settings.testPerk);
		g_settings.testRune = {};
		g_settings.testProjectile = {};
		g_settings.testPerk = {};
		g_genericTemplate.assign(a_settings.genericTemplate);
		g_testDelivery.assign(a_settings.testDelivery);
		g_settings.testDelivery = {};
		g_settings.genericTemplate = {};
		if (g_installed) {
			return;
		}
		g_installed = true;

		SFCF::DynamicForms::Install();  // idempotent
		SFCF::DynamicForms::RegisterLifetime(kOwner, {}, PruneSlots, [](RE::TESForm* form, const json& data, std::vector<std::uint32_t>& children) {
			// Write builds effect variants at runtime, after storing the recipe.
			if (auto* spell = form->As<RE::SpellItem>()) {
				const auto& list = spell->listOfEffects;
				for (std::uint32_t i = 0; i < list.size(); ++i) {
					auto* e = list[i];
					if (!e || !e->effectSetting) continue;
					const auto id = static_cast<std::uint32_t>(e->effectSetting->GetFormID());
					if ((id >> 24) == 0xFF) children.push_back(id);
				}
			}
			// Each variant records the exact keys used by Apply*Variant.
			for (const char* name : { "mgefVariant", "projVariant", "explVariant", "hazdVariant" }) {
				const auto v = data.find(name);
				if (v == data.end()) continue;
				if (!v->is_object()) return false;
				for (const auto& field : *v) {
					if (!field.is_string()) continue;
					const auto& key = field.get_ref<const std::string&>();
					if (key.find(':') == std::string::npos) continue;
					if (auto* child = SFCF::DynamicForms::Find(kOwner, key)) {
						children.push_back(static_cast<std::uint32_t>(child->GetFormID()));
					}
				}
			}
			return true;
		}, [](RE::TESForm* form, std::string_view) {
			auto* spell = form->As<RE::SpellItem>();
			if (!spell) return false;
			const auto it = g_byForm.find(spell);
			return (it != g_byForm.end() && g_slots[it->second].holdUntil > g_clock) || InFlight(spell);
		});
		SFCF::DynamicForms::RegisterOwner(kOwner, [](RE::TESForm* a_form, const json& a_data) {
			if (!a_data.value("test", std::string{}).empty()) {
				return true;  // copier test record: the engine copy is the whole content
			}
			if (const auto it = a_data.find("mgefVariant"); it != a_data.end()) {
				return ApplyMgefVariant(a_form, *it);
			}
			if (const auto it = a_data.find("projVariant"); it != a_data.end()) {
				return ApplyProjVariant(a_form, *it);
			}
			if (const auto it = a_data.find("explVariant"); it != a_data.end()) {
				return ApplyExplVariant(a_form, *it);
			}
			if (const auto it = a_data.find("hazdVariant"); it != a_data.end()) {
				return ApplyHazdVariant(a_form, *it);
			}
			auto* spell = a_form ? a_form->As<RE::SpellItem>() : nullptr;
			return spell && Write(spell, a_data, true);
		});
		if (auto* load = RE::TESLoadGameEvent::GetEventSource()) {
			load->RegisterSink(&g_loadSink);
		}
		if (auto* ui = RE::UI::GetSingleton()) {
			static_cast<RE::BSTEventSource<RE::BIUIMenuVisiblePausedBeginEvent>*>(ui)->RegisterSink(&g_pauseBegin);
			static_cast<RE::BSTEventSource<RE::BIUIMenuVisiblePausedEndEvent>*>(ui)->RegisterSink(&g_pauseEnd);
		} else {
			REX::WARN("[SpellForms] no UI singleton: the pool clock also runs while the game is paused.");
		}
		if (SFCF::MainThread::Available()) {
			SFCF::MainThread::PostPermanent([] {
				using clock = std::chrono::steady_clock;
				static auto last = clock::now();
				const auto  now = clock::now();
				const auto  dt = std::chrono::duration<double>(now - last).count();
				last = now;
				if (g_pauseDepth.load() == 0 && dt > 0.0 && dt < 0.5) {
					g_clock += dt;
				}
				if (g_testDue >= 0.0 && g_clock >= g_testDue) {
					g_testDue = -1.0;
					RunTest();
				}
				if (g_perkTestDue >= 0.0 && g_clock >= g_perkTestDue) {
					g_perkTestDue = -1.0;
					EvaluatePerkTest();
				}
			},
				"SpellForms clock");
		}
		FusionLook::Init();
		TriggerPower::Init();
		VolatileCorpse::Init();
		CreatureFlight::Init();
		AnchorSwing::Init();
		PrimingResidue::Init();
		SurfaceRide::Init();
		REX::INFO("[SpellForms] owner '{}' registered: pool target {}, hard cap {}, reuse margin {:.0f}s, runtime spells {}{}.", kOwner,
			g_settings.poolSize, g_settings.hardCap == 0 ? std::string("none") : std::to_string(g_settings.hardCap), g_settings.reuseMargin, g_settings.runtimeSpells ? "on" : "off",
			g_testRune.empty() ? "" : std::format("; test rune '{}'{}", g_testRune, g_settings.testCast ? " with a native cast" : ""));
	}

	RE::SpellItem* Get(std::string_view a_rune)
	{
		return Get(a_rune, g_settings.starbornPower);
	}

	RE::SpellItem* Get(std::string_view a_rune, bool a_starbornPower)
	{
		return Get(a_rune, a_starbornPower, 1.0f);
	}

	float QuantizeScale(float a_scale)
	{
		if (!(a_scale > 0.0f)) {
			return 1.0f;
		}
		const float q = std::round(std::clamp(a_scale, 0.05f, 3.0f) * 20.0f) / 20.0f;
		return std::abs(q - 1.0f) < 0.001f ? 1.0f : q;
	}

	RE::SpellItem* Get(std::string_view a_rune, bool a_starbornPower, float a_scale)
	{
		// The power-marked variant of a rune is its own pooled spell, so plain
		// and staff casts of the same rune never share keywords. A scaled
		// variant (trigger share of the parent's energy) is one too, its key
		// carrying the 5 % step: "<rune>[#power]#x<percent>".
		const float       scale = QuantizeScale(a_scale);
		const std::string rune(a_rune);
		std::string       key = a_starbornPower ? rune + std::string{ kPowerSuffix } : rune;
		if (scale != 1.0f) {
			key += std::format("#x{}", static_cast<int>(std::lround(scale * 100.0f)));
		}
		if (const auto it = g_byKey.find(key); it != g_byKey.end() && g_slots[it->second].form &&
		                                        SFCF::DynamicForms::Find(kOwner, key) == g_slots[it->second].form) {
			g_slots[it->second].lastUse = g_clock;
			return g_slots[it->second].form;
		}
		const auto* spec = SpellDB::Form(rune);
		if (!spec) {
			REX::WARN("[SpellForms] '{}' is not in the spell DB.", rune);
			return nullptr;
		}
		return Acquire(key, *spec, a_starbornPower, scale);
	}

	bool CraftAvailable()
    {
        return g_settings.runtimeSpells && SpellDB::Active() && SFCF::DynamicForms::Available();
    }

    RE::SpellItem* Craft(std::string_view recipe, std::size_t index, RE::Actor* caster, float scale)
    {
        if (!CraftAvailable()) return nullptr;
        auto built = SpellCraft::Decode(recipe, index);
        if (!built) return nullptr;
        const bool power = CastsAsStarbornPower(caster);
        scale = QuantizeScale(scale);
        auto key = std::format("craft:v{}:{}:{}:{}", built->spec.spellEditorID.empty() ? 2 : 1, built->encoded, power, std::lround(scale * 100));
        if (built->spec.delivery=="aimed") {
            if (!built->traits.cosmicBody.empty()) {
                using namespace Passive;
                auto& t=built->traits;
                t.cosmicRecipe=built->encoded;
                t.recordDamage=int(t.recordDamage*scale);
                auto rank=[&](int i){ return Rank(caster,t.passives,i); };
                auto body=json::parse(built->spec.projectile);
                int inflation=rank(CosmicInflationAmp), reach=rank(CosmicStarReachAmp);
                t.cosmicReach=std::min(60,t.cosmicReach+2*inflation+reach);
                // Replace only the matching Cosmic family. Preserve custom EXPL and fragment donors.
                if (t.cosmicBody.starts_with("meteor_")) {
                    std::string skin;
                    if (rank(CosmicMoltenDescentAmp)) skin="molten";
                    else if (rank(CosmicVoidfallAmp) || rank(CosmicCryoCometAmp)) skin="void";
                    else if (rank(CosmicThunderstrikeAmp)) skin="storm";
                    else if (rank(CosmicAstralInfusionAmp)) skin="stone";
                    if (!skin.empty()) {
                        t.cosmicBody="meteor_"+skin;
                        body["base"]="Arc_Proj_Imported_d2_fx_cm_"+t.cosmicBody;
                        if (!built->spec.explosion.empty()) {
                            auto blast=json::parse(built->spec.explosion);
                            for (auto field:{"base","fragment"}) {
                                std::string prefix=std::string_view(field)=="base" ?
                                    "Arc_Expl_Imported_d2_fx_cm_crater_rim_" : "Arc_Proj_Imported_d2_fx_cm_chunk_";
                                if (blast.value(field,std::string{}).starts_with(prefix)) blast[field]=prefix+skin;
                            }
                            built->spec.explosion=blast.dump();
                        }
                        key+="#skin"+skin;
                    }
                }
                body["reach"]=t.cosmicReach;
                built->spec.range=static_cast<float>(t.cosmicReach);
                if (t.recordRadius) t.recordRadius+=std::min(8,2*inflation);
                auto charge=AV::Find("ArcCosmicCharge");
                float stacks=caster && charge ? AV::Get(caster,charge) : 0.f;
                float bonus=.02f*stacks+.10f*rank(CosmicMastery)+.05f*rank(CosmicKineticHarvest)+
                    .08f*rank(CosmicFallingSky)+.03f*(reach+rank(CosmicQuickFallAmp));
                for (auto& e:built->spec.effects)
                    if (e.mgef=="Arc_MGEF_Contact" || e.mgef=="Arc_MGEF_Arc" || e.mgef=="Arc_MGEF_EM") {
                        e.magnitude*=1.f+bonus;
                        if (rank(CosmicThunderstrikeAmp) && &e==&built->spec.effects.front()) e.mgef="Arc_MGEF_Arc";
                    }
                t.recordDamage=int(t.recordDamage*(1.f+bonus));
                built->spec.projectile=body.dump();
                key+=std::format("#cosmic{}:{}:{}:{}",t.cosmicReach,t.recordRadius,bonus,rank(CosmicThunderstrikeAmp));
            }
            if (built->traits.passives) {
                using namespace Passive;
                auto active=[&](int id){return Rank(caster,built->traits.passives,id)>0;};
                if (active(ChmSoul)) built->traits.motion.homing=100;
                if (active(ChmLong) || active(ChmQuick)) {
                    auto body=json::parse(built->spec.projectile);
                    int reach=std::min(60,body.at("reach").get<int>()+2*active(ChmLong));
                    int speed=std::min(75,body.at("speed").get<int>()+10*active(ChmQuick));
                    body["reach"]=reach; body["speed"]=speed;
                    built->spec.range=float(reach);
                    built->spec.projectile=body.dump();
                    key+=std::format("#links{}:{}",reach,speed);
                }
                // Limit conversions to direct damage. Preserve timed effects and custom utility payloads.
                const bool spectral=active(ChmSpectral), forged=active(ChmForged);
                const float factor=(active(ChmLock)?.8f:1.f)*(active(ChmLattice)?1.1f:1.f)*(active(ChmForge)?.5f:1.f);
                if (factor!=1.f || spectral || forged) {
                    for (auto& e:built->spec.effects)
                        if (!e.duration && (e.mgef=="Arc_MGEF_Contact" || e.mgef=="Arc_MGEF_Arc")) {
                            if (spectral!=forged) e.mgef=spectral?"Arc_MGEF_Arc":"Arc_MGEF_Contact";
                            e.magnitude*=factor;
                        }
                    key+=std::format("#linkdmg{}:{}:{}",factor,spectral,forged);
                }
            }
            if (int rank=Passive::Rank(caster,built->traits.passives,Passive::KnifeJuggler)) {
                auto body=json::parse(built->spec.projectile);
                body["speed"]=std::min(75.f,body.at("speed").get<float>()*Passive::Speed(rank));
                built->spec.projectile=body.dump();
                key+=std::format("#juggle{}",rank);
            }
        }
        auto* result = Acquire(key, built->spec, power, scale);
        if (!result || result->listOfEffects.size() != built->spec.effects.size()) return nullptr;
        auto& slot = SlotFor(result);
        slot.recipe = built->encoded;
        slot.recipeIndex = index;
        slot.traits = built->traits;
        Hold(slot);
        return result;
    }

    static thread_local const ImpactScope* activeImpact{};
    ImpactScope::ImpactScope(const RE::SpellItem* s, const SpellCraft::Traits& t)
        : spell(s), traits(t), previous(activeImpact) { activeImpact=this; }
    ImpactScope::~ImpactScope() { activeImpact=previous; }

    void FieldContact::Bind(RE::SpellItem* spell)
    {
        auto it = g_byForm.find(spell);
        if (it == g_byForm.end()) return;
        const auto& slot = g_slots[it->second];
        const auto& view = activeImpact && activeImpact->spell==spell ? activeImpact->traits : slot.traits;
        const auto& tuning = view.paired.tuning.mode == 'v' ? view.paired.tuning : view.tuning;
        if (tuning.mode != 'v' || slot.key.empty()) return;
        // A missile field may reuse only the actor effects. Its original recipe
        // also contains projectile motion, explosions and independent follow-ups.
        projectile = tuning.projectileImpact;
        recipe = projectile ? view.piercePayload : slot.recipe;
        radius = tuning.extent;
        duration = tuning.secondary;
    }

    void FieldContact::Apply(RE::Actor* caster, RE::Actor* target)
    {
        if (!Bound() || !caster || !target || (!selfPayload && target == caster) || target->IsDead()) return;
        const auto tick = ticks.Next(target->GetFormID());
        if (!tick) return;
        const auto deliver = [&](Cached& cached,const std::string& text) {
            if (text.empty()) return;
            const auto vulnerability=Passive::Vulnerability(target);
            if (elemental || vulnerability>1.f) {
                auto guard=Passive::guards.find(target->GetFormID());
                const auto factor=vulnerability*(elemental && guard!=Passive::guards.end() ? 1.f-guard->second.discount : 1.f);
                if (factor!=1.f) {
                    auto reduced=nlohmann::json::parse(text);
                    for (auto& e:reduced[2]["effects"])
                        if (e[0]=="Arc_MGEF_Contact" || e[0]=="Arc_MGEF_Arc")
                            e[1]=std::clamp(e[1].get<double>()*factor,.01,SpellLimits::magnitude);
                    if (auto* form=Craft(reduced.dump(),0,caster)) {
                        (void)VmBridge::CastSpell(caster,form,target);
                        return;
                    }
                }
            }
            auto it = g_byForm.find(cached.form);
            if (it == g_byForm.end() || g_slots[it->second].key != cached.key) {
                cached.form = Craft(text,0,caster);
                if (!cached.form) return;
                cached.key = SlotFor(cached.form).key;
            }
            (void)VmBridge::CastSpell(caster,cached.form,target);
        };
        if (tick == 1) deliver(timed,ticks.timed);
        deliver(instant,ticks.instant);
    }

    SpellCraft::DeliveryTuning TuningFor(const RE::SpellItem* spell, char mode)
    {
        if (activeImpact && activeImpact->spell==spell) {
            const auto& tuning=activeImpact->traits.tuning;
            return tuning.mode==mode ? tuning : SpellCraft::DeliveryTuning{};
        }
        if (auto it = g_byForm.find(spell); it != g_byForm.end()) {
            const auto& t = g_slots[it->second].traits.tuning;
            if (t.mode == mode) return t;
        }
        return {};
    }

    SpellCraft::Traits TraitsFor(const RE::SpellItem* spell)
    {
        if (activeImpact && activeImpact->spell==spell) return activeImpact->traits;
        const auto it = g_byForm.find(spell);
        return it == g_byForm.end() ? SpellCraft::Traits{} : g_slots[it->second].traits;
    }

    std::string_view ProjectileRecipe(RE::SpellItem* spell, const RE::TESForm* body)
    {
        const auto it = g_byForm.find(spell);
        if (it == g_byForm.end() || !body || spell->listOfEffects.empty()) return {};
        const auto& slot = g_slots[it->second];
        if (slot.recipe.empty()) return {};
        // A fragment can inherit the SPEL. Only the original PROJ owns the impact.
        auto* effect = spell->listOfEffects[0];
        if (!effect || !effect->effectSetting || Field<std::uint8_t>(effect->effectSetting, kMgefDelivery) != 2 ||
            Field<RE::TESForm*>(effect->effectSetting, kMgefProjectile) != body) return {};
        return slot.recipe;
    }

    void SetPowerRule(PowerRule a_rule)
	{
		g_powerRule = std::move(a_rule);
	}

	bool CastsAsStarbornPower(RE::Actor* a_caster)
	{
		if (g_powerRule && a_caster) {
			if (const auto r = g_powerRule(a_caster)) {
				return *r;
			}
		}
		return g_settings.starbornPower;
	}

	RE::SpellItem* ForCast(RE::SpellItem* a_static, RE::Actor* a_caster)
	{
		return ForCast(a_static, a_caster, 1.0f);
	}

	RE::SpellItem* ForCast(RE::SpellItem* a_static, RE::Actor* a_caster, float a_scale)
	{
		if (a_static && QuantizeScale(a_scale) != 1.0f) {
            if (const auto it = g_byForm.find(a_static); it != g_byForm.end()) {
                const auto& slot = g_slots[it->second];
                if (!slot.recipe.empty()) {
                    if (auto* scaled = Craft(slot.recipe, slot.recipeIndex, a_caster, a_scale)) return scaled;
                }
            }
        }
        if (!g_settings.runtimeSpells || !a_static || g_byForm.contains(a_static)) {
			return a_static;
		}
		const auto edid = SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>(a_static->GetFormID()));
		if (edid.empty() || !SpellDB::Form(SpellDB::FormRune(edid))) {
			return a_static;  // not a catalog rune (vanilla payloads, Flux spells ...)
		}
		auto* runtime = Get(SpellDB::FormRune(edid), CastsAsStarbornPower(a_caster), a_scale);
		return runtime ? runtime : a_static;
	}

	bool EngineDelivered(const RE::SpellItem* a_spell)
	{
		if (!a_spell) {
			return false;
		}
		const auto* src = StaticOf(a_spell);
		const auto  edid = SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>((src ? src : a_spell)->GetFormID()));
		const auto* spec = edid.empty() ? nullptr : SpellDB::Form(SpellDB::FormRune(edid));
		if (!spec || !g_settings.runtimeSpells) {
			return false;
		}
		const auto d = DeliveryCode(spec->delivery);
		return d == 2 || d == 4;
	}

	void NoteCast(const RE::SpellItem* a_spell)
	{
		if (const auto it = g_byForm.find(a_spell); it != g_byForm.end()) {
			Hold(g_slots[it->second]);
		}
	}

	RE::TESForm* ShipMissile(std::string_view art,float speed,float range)
	{
		if (!SFCF::DynamicForms::Available() || SFCF::DynamicForms::InEarlyRestore()) return nullptr;
		auto* base = RefForm(json("Arc_Proj_MyconidraThorn"), {RE::FormType::kPROJ});
		if (!base) return nullptr;
		json payload{{"shipBattery",true},{"art",std::string(art)},{"speed",speed},{"reach",range},{"gravity",0}};
		const auto key=Variant(base,"proj",payload);
		auto* result=key.empty()?nullptr:SFCF::DynamicForms::Find(kOwner,key);
		if (result) SFCF::DynamicForms::Touch(result);
		return result;
	}

	RE::TESForm* HazardVariant(RE::TESForm* a_base, float a_scale)
	{
		if (!a_base || a_base->GetFormType() != RE::FormType::kHAZD) {
			return nullptr;
		}
		const float s = std::round(std::clamp(a_scale, 0.05f, 4.0f) * 20.0f) / 20.0f;  // 5 % steps
		const auto  key = Variant(a_base, "hazd", json{ { "scale", s } });
		auto* result = key.empty() ? nullptr : SFCF::DynamicForms::Find(kOwner, key);
		SFCF::DynamicForms::Touch(result);
		return result;
	}

	std::uint32_t ProfileHazard(const RE::SpellItem* spell)
	{
		if (!spell) return 0;
		// Recycled runtime IDs are not stable hazard keys. Resolve a crafted
		// profile by EditorID, and cache only the underlying static records.
		const auto id = BehaviorID(spell);
		if (const auto* base = StaticOf(spell)) spell = base;
		const auto key = static_cast<std::uint32_t>(spell->GetFormID());
		static std::unordered_map<std::uint32_t, std::uint32_t> cache;
		const bool fixed = id.empty() && (key >> 24) != 0xff;
		if (fixed) {
			if (auto it = cache.find(key); it != cache.end()) return it->second;
		}
		std::uint32_t result = 0;
		for (const auto& form : Config::Get().Forms()) {
			if (form.hazardEditorID.empty()) continue;
			if (!id.empty()) {
				if (form.spellEditorID != id) continue;
			} else if (SFCF::Forms::ByEditorID(form.spellEditorID) != spell) continue;
			if (auto* hazard = SFCF::Forms::ByEditorID(form.hazardEditorID))
				result = static_cast<std::uint32_t>(hazard->GetFormID());
			break;
		}
		if (fixed) cache.emplace(key, result);
		return result;
	}

	const char* ProfileEditorID(const RE::SpellItem* a_spell)
	{
		if (!a_spell) return nullptr;
		if (const auto it = g_byForm.find(a_spell); it != g_byForm.end()) {
			const auto& slot = g_slots[it->second];
			if (!slot.behaviorID.empty()) return slot.behaviorID.c_str();
			if (slot.base) return slot.base->GetFormEditorID();
		}
		return a_spell->GetFormEditorID();
	}

	std::string_view BehaviorID(const RE::SpellItem* a_spell)
	{
		const auto it = g_byForm.find(a_spell);
		if (it == g_byForm.end()) return {};
		return g_slots[it->second].behaviorID;
	}

	RE::SpellItem* StaticOf(const RE::SpellItem* a_spell)
	{
		const auto it = g_byForm.find(a_spell);
		return it == g_byForm.end() ? nullptr : g_slots[it->second].base;
	}

	std::size_t Count()
	{
		return g_slots.size();
	}

	std::size_t Capacity()
	{
		return g_settings.poolSize;
	}
}
