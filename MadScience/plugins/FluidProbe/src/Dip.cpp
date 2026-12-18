#include "Dip.h"

#include "Magic.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"
#include "Util/Ini.h"

#include "RE/A/Actor.h"
#include "RE/A/AlchemyItem.h"
#include "RE/B/BGSProjectile.h"
#include "RE/E/Events.h"
#include "RE/T/TESAmmo.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace FLP::Dip
{
	namespace
	{
		constexpr auto kIniName = "FluidProbe.ini"sv;
		constexpr std::uint32_t kFlesh = 29;

		struct CoatState
		{
			std::string   recipe;
			std::uint32_t charges{ 0 };
		};

		std::mutex                                  g_mutex;
		std::unordered_map<std::uint32_t, CoatState> g_coats;
		bool                                        g_enabled{ true };
		bool                                        g_started{ false };
		bool                                        g_cookOffGuns{ true };
		float                                       g_dose{ 0.12f };
		std::int32_t                                g_defaultCharges{ 8 };
		std::string                                 g_defaultRecipe{ "acid" };
		std::vector<std::string>                    g_bowKeys;
		std::vector<std::string>                    g_ammoKeys;
		std::vector<std::string>                    g_gunKeys;
		std::vector<std::string>                    g_weaponEdids;
		std::vector<std::string>                    g_ammoEdids;
		std::vector<std::string>                    g_hotProjEdids;
		std::unordered_map<std::string, std::string> g_alchMap;

		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string out{ a_text };
			for (auto& c : out) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return out;
		}

		[[nodiscard]] std::string Trim(std::string_view a_text)
		{
			std::size_t a = 0;
			std::size_t b = a_text.size();
			while (a < b && std::isspace(static_cast<unsigned char>(a_text[a]))) {
				++a;
			}
			while (b > a && std::isspace(static_cast<unsigned char>(a_text[b - 1]))) {
				--b;
			}
			return std::string{ a_text.substr(a, b - a) };
		}

		void SplitComma(std::string_view a_text, std::vector<std::string>& a_out)
		{
			a_out.clear();
			std::size_t start = 0;
			while (start <= a_text.size()) {
				const auto comma = a_text.find(',', start);
				const auto piece = Trim(a_text.substr(
					start, comma == std::string_view::npos ? std::string_view::npos : comma - start));
				if (!piece.empty()) {
					a_out.push_back(piece);
				}
				if (comma == std::string_view::npos) {
					break;
				}
				start = comma + 1;
			}
		}

		[[nodiscard]] bool KeywordOn(RE::BGSKeywordForm* a_form, const std::vector<std::string>& a_names)
		{
			if (!a_form) {
				return false;
			}
			for (const auto& name : a_names) {
				if (a_form->HasKeywordString(name)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] const char* FormEdid(const RE::TESForm* a_form)
		{
			return a_form ? a_form->GetFormEditorID() : nullptr;
		}

		[[nodiscard]] bool EdidEquals(const RE::TESForm* a_form, std::string_view a_want)
		{
			const char* edid = FormEdid(a_form);
			if (!edid || !*edid || a_want.empty()) {
				return false;
			}
			return Lower(edid) == Lower(a_want);
		}

		[[nodiscard]] bool EdidIn(const RE::TESForm* a_form, const std::vector<std::string>& a_names)
		{
			const char* edid = FormEdid(a_form);
			if (!edid || !*edid) {
				return false;
			}
			const auto key = Lower(edid);
			for (const auto& name : a_names) {
				if (key == Lower(name)) {
					return true;
				}
			}
			return false;
		}

		// Bub200 Mantis Ballista (bubmantisbow.esm). Rifle keywords, physical
		// bolts. Exact WEAP BubMantis — not BubMantisKnife. Laser bolt cooks.
		[[nodiscard]] bool IsBubMantisBolt(RE::BGSProjectile* a_proj)
		{
			const char* edid = FormEdid(a_proj);
			if (!edid || !*edid) {
				return false;
			}
			const auto key = Lower(edid);
			return key.rfind("bubmantisprojectile", 0) == 0;
		}

		[[nodiscard]] bool IsBubMantisLaser(RE::BGSProjectile* a_proj)
		{
			return EdidEquals(a_proj, "BubMantisLaserProjectile");
		}

		[[nodiscard]] RE::TESObjectWEAP* WeaponOf(const RE::TESHitEvent& a_event)
		{
			if (a_event.usesHitData) {
				if (auto* form = a_event.hitData.weapon.object) {
					if (auto* weap = form->As<RE::TESObjectWEAP>()) {
						return weap;
					}
				}
			}
			if (!a_event.sourceFormID) {
				return nullptr;
			}
			return RE::TESForm::LookupByID<RE::TESObjectWEAP>(a_event.sourceFormID);
		}

		[[nodiscard]] RE::BGSProjectile* ProjectileOf(const RE::TESHitEvent& a_event)
		{
			if (!a_event.projectileFormID) {
				return nullptr;
			}
			if (auto* proj = RE::TESForm::LookupByID<RE::BGSProjectile>(a_event.projectileFormID)) {
				return proj;
			}
			return nullptr;
		}

		[[nodiscard]] const RE::TESAmmo* AmmoOf(const RE::TESHitEvent& a_event)
		{
			if (a_event.usesHitData) {
				return a_event.hitData.ammo;
			}
			return nullptr;
		}

		[[nodiscard]] bool IsGrenadeLaunch(RE::BGSProjectile* a_proj, RE::TESObjectWEAP* a_weap)
		{
			if (a_proj && a_proj->data.type.any(RE::BGSProjectileData::Type::kGrenade)) {
				return true;
			}
			if (a_weap && a_weap->weaponData && a_weap->weaponData->WeapDataGeneral) {
				if (a_weap->weaponData->WeapDataGeneral->Type == 10) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool IsHotProjectile(RE::BGSProjectile* a_proj)
		{
			if (!a_proj) {
				return false;
			}
			if (a_proj->data.flags.any(RE::BGSProjectileData::BGSProjectileFlags::kHitScan)) {
				return true;
			}
			if (a_proj->data.type.any(
					RE::BGSProjectileData::Type::kBeam,
					RE::BGSProjectileData::Type::kFlamethrower,
					RE::BGSProjectileData::Type::kCone)) {
				return true;
			}
			if (EdidIn(a_proj, g_hotProjEdids) || IsBubMantisLaser(a_proj)) {
				return true;
			}
			return false;
		}

		[[nodiscard]] bool IsColdLaunch(const RE::TESHitEvent& a_event)
		{
			if (!a_event.projectileFormID) {
				return false;
			}
			auto* proj = ProjectileOf(a_event);
			auto* weap = WeaponOf(a_event);
			auto* ammo = AmmoOf(a_event);
			if (IsGrenadeLaunch(proj, weap)) {
				return false;
			}
			if (IsHotProjectile(proj)) {
				return false;
			}
			if (proj && proj->data.type.any(RE::BGSProjectileData::Type::kArrow)) {
				return true;
			}
			if (KeywordOn(weap, g_bowKeys) || KeywordOn(const_cast<RE::TESAmmo*>(ammo), g_ammoKeys)) {
				return true;
			}
			if (EdidIn(weap, g_weaponEdids) || EdidIn(ammo, g_ammoEdids)) {
				return true;
			}
			if (EdidEquals(weap, "BubMantis") || EdidEquals(ammo, "AmmoBubMantisBolt") ||
				IsBubMantisBolt(proj)) {
				return true;
			}
			if (KeywordOn(weap, g_gunKeys)) {
				return false;
			}
			return false;
		}

		[[nodiscard]] std::string RecipeFromAlchemy(RE::TESForm* a_alch)
		{
			if (!a_alch) {
				return {};
			}
			const char* edid = a_alch->GetFormEditorID();
			const auto key = Lower(edid ? edid : "");
			if (key.empty()) {
				return g_defaultRecipe;
			}
			if (const auto it = g_alchMap.find(key); it != g_alchMap.end()) {
				return it->second;
			}
			if (Catalog::Lookup(key)) {
				return key;
			}
			std::size_t start = 0;
			while (start < key.size()) {
				auto end = key.find_first_of("_- ", start);
				if (end == std::string::npos) {
					end = key.size();
				}
				const auto tok = key.substr(start, end - start);
				if (tok.size() >= 3 && Catalog::Lookup(tok)) {
					return std::string{ tok };
				}
				if (tok == "venom" || tok == "toxin" || tok == "poison") {
					return g_defaultRecipe;
				}
				if (end == key.size()) {
					break;
				}
				start = end + 1;
			}
			return g_defaultRecipe;
		}

		void ImpactPoint(const RE::TESHitEvent& a_event, float& a_x, float& a_y, float& a_z)
		{
			if (a_event.usesHitData) {
				const auto& loc = a_event.hitData.impactData.location;
				a_x = loc.x;
				a_y = loc.y;
				a_z = loc.z;
				return;
			}
			if (auto* target = a_event.target.get()) {
				const auto p = target->GetPosition();
				a_x = p.x;
				a_y = p.y;
				a_z = p.z;
				return;
			}
			if (auto* cause = a_event.cause.get()) {
				const auto p = cause->GetPosition();
				a_x = p.x;
				a_y = p.y;
				a_z = p.z;
			}
		}

		void Deliver(const RE::TESHitEvent& a_event, const CoatState& a_coat, bool a_cook)
		{
			float x = 0.0f;
			float y = 0.0f;
			float z = 0.0f;
			if (a_cook) {
				if (auto* cause = a_event.cause.get()) {
					const auto p = cause->GetPosition();
					x = p.x;
					y = p.y;
					z = p.z;
				} else {
					ImpactPoint(a_event, x, y, z);
				}
			} else {
				ImpactPoint(a_event, x, y, z);
			}
			(void)Magic::CoatAt(x, y, z, a_coat.recipe, a_cook ? std::min(1.0f, g_dose * 4.0f) : g_dose);
			if (a_cook) {
				return;
			}
			std::uint32_t mat = 0;
			std::uint32_t second = ~0u;
			if (!Magic::RecipeMaterials(a_coat.recipe, mat, second)) {
				return;
			}
			auto* target = a_event.target.get();
			if (!target) {
				return;
			}
			const auto pair = second != ~0u ? second : kFlesh;
			(void)Morph::React(target, mat, pair);
			Morph::MorphTo(target, Morph::GetFill(target), 0.35f);
		}
	}

	void Start()
	{
		if (g_started) {
			return;
		}
		const auto ini = SFCF::Ini::FromPluginModule(kIniName);
		g_enabled = ini.GetBool("Dip", "Enabled", true);
		g_cookOffGuns = ini.GetBool("Dip", "CookOffGuns", true);
		g_dose = std::clamp(ini.GetFloat("Dip", "Dose", 0.12f), 0.02f, 1.0f);
		g_defaultCharges = static_cast<std::int32_t>((std::max)(
			std::int64_t{ 1 }, ini.GetInt("Dip", "Charges", 8)));
		auto def = Lower(Trim(ini.GetString("Dip", "DefaultRecipe", "acid")));
		if (!def.empty()) {
			g_defaultRecipe = std::move(def);
		}
		SplitComma(
			ini.GetString("Dip", "Keywords", "WeaponTypeBow,WeaponTypeCrossbow,ma_BubMantis"),
			g_bowKeys);
		SplitComma(ini.GetString("Dip", "AmmoKeywords", "AmmoTypeArrow,AmmoTypeBolt"), g_ammoKeys);
		SplitComma(
			ini.GetString("Dip", "GunKeywords", "WeaponTypeBallistic,WeaponTypeLaser,WeaponTypeParticleBeam,WeaponTypeEM"),
			g_gunKeys);
		SplitComma(ini.GetString("Dip", "WeaponEditorIDs", "BubMantis"), g_weaponEdids);
		SplitComma(ini.GetString("Dip", "AmmoEditorIDs", "AmmoBubMantisBolt"), g_ammoEdids);
		SplitComma(ini.GetString("Dip", "HotProjectiles", "BubMantisLaserProjectile"), g_hotProjEdids);
		g_alchMap.clear();
		for (const auto& [edid, recipe] : ini.GetSectionPairs("Dip.Map")) {
			auto key = Lower(Trim(edid));
			auto rec = Lower(Trim(recipe));
			if (!key.empty() && !rec.empty()) {
				g_alchMap.emplace(std::move(key), std::move(rec));
			}
		}
		g_started = true;
		if (g_enabled) {
			REX::INFO(
				"[Dip] bows/crossbows smear GPU liquid ({} charges, dose {:.2f}). guns cook-off={}.",
				g_defaultCharges,
				g_dose,
				g_cookOffGuns ? 1 : 0);
		}
	}

	void OnHit(const RE::TESHitEvent& a_event)
	{
		if (!g_enabled || !g_started) {
			return;
		}
		if (!a_event.projectileFormID) {
			return;
		}
		auto* cause = a_event.cause.get();
		auto* actor = cause ? cause->As<RE::Actor>() : nullptr;
		if (!actor) {
			return;
		}
		CoatState coat;
		{
			const std::scoped_lock lock{ g_mutex };
			const auto it = g_coats.find(actor->GetFormID());
			if (it == g_coats.end() || it->second.charges == 0 || it->second.recipe.empty()) {
				return;
			}
			coat = it->second;
		}
		auto* weap = WeaponOf(a_event);
		auto* proj = ProjectileOf(a_event);
		if (IsGrenadeLaunch(proj, weap)) {
			return;
		}
		const bool cold = IsColdLaunch(a_event);
		if (cold) {
			Deliver(a_event, coat, false);
			const std::scoped_lock lock{ g_mutex };
			auto it = g_coats.find(actor->GetFormID());
			if (it != g_coats.end() && it->second.charges > 0) {
				--it->second.charges;
				if (it->second.charges == 0) {
					g_coats.erase(it);
				}
			}
			return;
		}
		if (!g_cookOffGuns) {
			return;
		}
		Deliver(a_event, coat, true);
		{
			const std::scoped_lock lock{ g_mutex };
			g_coats.erase(actor->GetFormID());
		}
		REX::INFO("[Dip] gun heat cooked off '{}'.", coat.recipe);
	}

	bool Coat(RE::Actor* a_actor, std::string_view a_recipe, std::int32_t a_charges)
	{
		if (!g_enabled || !a_actor) {
			return false;
		}
		auto key = Lower(Trim(a_recipe));
		if (key.empty()) {
			key = g_defaultRecipe;
		}
		std::uint32_t mat = 0;
		std::uint32_t second = ~0u;
		if (!Magic::RecipeMaterials(key, mat, second)) {
			return false;
		}
		CoatState row;
		row.recipe = std::move(key);
		row.charges = static_cast<std::uint32_t>(a_charges > 0 ? a_charges : g_defaultCharges);
		const std::scoped_lock lock{ g_mutex };
		g_coats[a_actor->GetFormID()] = std::move(row);
		return true;
	}

	bool CoatAlchemy(RE::Actor* a_actor, RE::TESForm* a_alch, std::int32_t a_charges)
	{
		return Coat(a_actor, RecipeFromAlchemy(a_alch), a_charges);
	}

	void Clear(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		g_coats.erase(a_actor->GetFormID());
	}

	std::int32_t Charges(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return 0;
		}
		const std::scoped_lock lock{ g_mutex };
		const auto it = g_coats.find(a_actor->GetFormID());
		return it == g_coats.end() ? 0 : static_cast<std::int32_t>(it->second.charges);
	}

	std::string Recipe(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return {};
		}
		const std::scoped_lock lock{ g_mutex };
		const auto it = g_coats.find(a_actor->GetFormID());
		return it == g_coats.end() ? std::string{} : it->second.recipe;
	}
}
