#include "Parts.h"
#include "WeaponRunes.h"
#include "../../DualWield/src/DualWield.h"

#include "Config.h"
#include "Conduit.h"
#include "Essence.h"
#include "SpellGrid.h"
#include "Targeting.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSKeywordForm.h"
#include "RE/B/BGSMod.h"
#include "RE/B/BSContainer.h"
#include "RE/B/BSExtraData.h"
#include "RE/E/ExtraDataList.h"
#include "RE/E/ExtraDataTypes.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Parts
{
	namespace
	{
		Profile g_profile{};
		float   g_sinceRefresh{ 10.0f };

		[[nodiscard]] std::string Fold(std::string_view a_text)
		{
			std::string out;
			out.reserve(a_text.size());
			for (unsigned char c : a_text) {
				if (std::isspace(c) != 0 || c == '_' || c == '-') {
					continue;
				}
				out.push_back(static_cast<char>(std::tolower(c)));
			}
			return out;
		}

		[[nodiscard]] std::string SlotOf(std::string_view a_text)
		{
			const auto t = Fold(a_text);
			if (t.find("barrel") != std::string::npos) {
				return "barrel";
			}
			if (t.find("muzzle") != std::string::npos || t.find("suppress") != std::string::npos) {
				return "muzzle";
			}
			if (t.find("receiver") != std::string::npos || t.find("internal") != std::string::npos) {
				return "receiver";
			}
			if (t.find("grip") != std::string::npos) {
				return "grip";
			}
			if (t.find("stock") != std::string::npos) {
				return "stock";
			}
			if (t.find("optic") != std::string::npos || t.find("sight") != std::string::npos ||
			    t.find("scope") != std::string::npos || t.find("laser") != std::string::npos) {
				return "sight";
			}
			if (t.find("mag") != std::string::npos || t.find("battery") != std::string::npos ||
			    t.find("cell") != std::string::npos) {
				return "cell";
			}
			if (t.find("vent") != std::string::npos || t.find("cool") != std::string::npos) {
				return "vent";
			}
			if (t.find("rail") != std::string::npos || t.find("spine") != std::string::npos) {
				return "rail";
			}
			if (t.find("emitter") != std::string::npos || t.find("multi") != std::string::npos) {
				return "emitter";
			}
			return {};
		}

		[[nodiscard]] bool SlotCosmetic(std::string_view a_slot)
		{
			return a_slot == "sight";
		}

		[[nodiscard]] float Ratio(float a_value, float a_ref, float a_lo, float a_hi)
		{
			if (a_ref <= 0.0f) {
				return 1.0f;
			}
			return std::clamp(a_value / a_ref, a_lo, a_hi);
		}

		[[nodiscard]] RE::BGSInventoryItem* EquippedConduit(RE::Actor* a_player)
		{
			auto* weapon = WeaponRunes::Weapon(WeaponRunes::IsLeft());
			if (!a_player || !WeaponRunes::IsCaster(weapon)) {
				return nullptr;
			}
			RE::BGSInventoryItem* found = nullptr;
			const auto            id = weapon->GetFormID();
			a_player->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
				if (a_item.object && a_item.object->GetFormID() == id && a_item.IsEquipped() &&
                    (DW::Native::HandOf(a_item.flags.underlying()) == 1) == WeaponRunes::IsLeft()) {
					found = const_cast<RE::BGSInventoryItem*>(&a_item);
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return found;
		}

		void HarvestFormID(std::uint32_t a_id, std::vector<RE::TESFormID>& a_out)
		{
			if (a_id == 0 || a_id == 0xFFFFFFFFu) {
				return;
			}
			auto* form = RE::TESForm::LookupByID(a_id);
			if (!form || form->GetFormType() != RE::FormType::kOMOD) {
				return;
			}
			if (std::ranges::find(a_out, a_id) == a_out.end()) {
				a_out.push_back(a_id);
			}
		}

		struct InstanceMods
		{
			std::uint32_t       count;
			std::uint32_t       capacity;
			const std::uint8_t* entries;
		};
		constexpr std::size_t kInstanceModStride = 16;

		// Structured exception handling only (no C++ objects in these two):
		// a wrong guess about engine memory must not end the game.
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

		void HarvestExtraMods(RE::ExtraDataList* a_extra, std::vector<RE::TESFormID>& a_out)
		{
			if (!a_extra || !a_extra->HasType(RE::ExtraDataType::kObjectInstance)) {
				return;
			}
			auto* extra = a_extra->GetByType(RE::ExtraDataType::kObjectInstance);
			if (!extra) {
				return;
			}
			// Starfield's ExtraObjectInstance is not in this CommonLibSF. Layout
			// read from a live Conduit on 1.16.244 (cdb, 2026-12-05):
			//   +0x18 u32 count, +0x1C u32 capacity, +0x20 entries
			//   entry (16 bytes): +0x00 the attached mod's form, +0x08 index / rank bytes
			// The old code took +0x18 for a pointer to a FormID list, so it
			// dereferenced the two counts (0x1100000011) and took the game down
			// on the first cast. Every read is guarded: the layout is not ours.
			const auto* raw = reinterpret_cast<const std::uint8_t*>(extra);
			InstanceMods header{};
			if (!GuardedCopy(&header, raw + sizeof(RE::BSExtraData), sizeof(header))) {
				return;
			}
			if (header.count == 0 || header.count > 64 || header.count > header.capacity || !header.entries) {
				return;
			}
			for (std::uint32_t i = 0; i < header.count; ++i) {
				const void* mod = nullptr;
				if (!GuardedCopy(&mod, header.entries + static_cast<std::size_t>(i) * kInstanceModStride, sizeof(mod)) || !mod) {
					continue;
				}
				std::uint32_t id = 0;
				if (!GuardedFormID(mod, id) || RE::TESForm::LookupByID(id) != mod) {
					continue;  // not a form after all
				}
				HarvestFormID(id, a_out);
			}
		}

		void ApplyRow(Profile& a_p, const PartModDef& a_row)
		{
			if (a_row.cosmetic || SlotCosmetic(a_row.slot)) {
				a_p.fitted.push_back(Fitted{ a_row.slot.empty() ? "sight" : a_row.slot, a_row.editorID, true, false });
				return;
			}
			a_p.spreadDeg += a_row.spreadDeg;
			a_p.throughput += a_row.throughput;
			a_p.compile += a_row.compile;
			a_p.transfer += a_row.transfer;
			a_p.oxygenDrain += a_row.oxygen;
			a_p.recoil += a_row.recoil;
			a_p.vent += a_row.vent;
			a_p.overcharge += a_row.overcharge;
			a_p.instability += a_row.instability;
			if (a_row.pellets > 0.0f) {
				a_p.extraPellets += static_cast<std::uint32_t>(a_row.pellets + 0.5f);
			}
			if (a_row.complexity > 0.0f) {
				a_p.maxMods += static_cast<std::uint32_t>(a_row.complexity + 0.5f);
			}
			if (a_row.damage > 0.0f) {
				a_p.damageMult *= a_row.damage;
			}
			if (a_row.range > 0.0f) {
				a_p.rangeMult *= a_row.range;
			}
			if (a_row.pierce > 0.0f) {
				a_p.pierceMult *= a_row.pierce;
			}
			if (a_row.size > 0.0f) {
				a_p.sizeMult *= a_row.size;
			}
			if (a_row.health > 0.0f) {
				a_p.healthMult *= a_row.health;
			}
			if (a_row.heat > 0.0f) {
				a_p.heat *= a_row.heat;
			}
			if (a_row.heatTicks > 0.0f) {
				a_p.extraHeatTicks += static_cast<std::uint32_t>(a_row.heatTicks + 0.5f);
			}
			a_p.fitted.push_back(Fitted{ a_row.slot, a_row.editorID, false, true });
		}

		void MapInstance(Profile& a_p, RE::TESObjectWEAPInstanceData* a_inst, const Config& a_cfg)
		{
			if (!a_inst) {
				return;
			}
			if (a_inst->WeaponDamage) {
				const float range = std::max(a_inst->WeaponDamage->rangeMax, a_inst->WeaponDamage->rangeMin);
				const float focus = Ratio(range, a_cfg.PartsRangeRef(), 0.70f, a_cfg.PartsMaxThroughput());
				a_p.throughput *= focus;
				a_p.spreadDeg += (1.0f - std::clamp(focus, 0.70f, 1.40f)) * a_cfg.PartsMaxConeDegrees() * 0.35f;
				const float dmg = Ratio(a_inst->WeaponDamage->attackDamage, a_cfg.PartsDamageRef(), 0.80f, 1.25f);
				a_p.throughput *= std::sqrt(dmg);
			}
			if (a_inst->WeaponFiringData) {
				const float rof = Ratio(
					a_inst->WeaponFiringData->shotsPerSecond,
					a_cfg.PartsRoFRef(),
					0.70f,
					1.60f);
				a_p.compile *= rof;
				if (rof > 1.05f) {
					a_p.maxMods += static_cast<std::uint32_t>((rof - 1.0f) * 4.0f + 0.5f);
				}
			}
			if (a_inst->WeaponAmmoData) {
				const float mag = Ratio(
					static_cast<float>(a_inst->WeaponAmmoData->ammoCapacity),
					a_cfg.PartsMagRef(),
					0.70f,
					a_cfg.PartsMaxOvercharge());
				a_p.overcharge *= mag;
			}
			if (a_inst->WeapDataGeneral) {
				const float o2 = Ratio(
					a_inst->WeapDataGeneral->attackOxygenCost,
					a_cfg.PartsOxygenRef(),
					0.50f,
					1.80f);
				a_p.oxygenDrain *= o2;
				a_p.transfer *= Ratio(a_inst->WeapDataGeneral->baseSpeed, 1.0f, 0.80f, a_cfg.PartsMaxTransfer());
			}
			if (a_inst->WeapDataReload) {
				a_p.vent *= Ratio(a_inst->WeapDataReload->Reloadspeed, a_cfg.PartsReloadRef(), 0.60f, a_cfg.PartsMaxVent());
			}
			if (a_inst->WeaponDataAim) {
				const float acc = 1.0f + (static_cast<float>(a_inst->WeaponDataAim->accuracyBonus) / 50.0f);
				a_p.recoil /= std::max(0.50f, acc);
			}
		}

		void Clamp(Profile& a_p, const Config& a_cfg)
		{
			a_p.spreadDeg = std::clamp(a_p.spreadDeg, -a_cfg.PartsMaxConeDegrees(), a_cfg.PartsMaxConeDegrees());
			a_p.throughput = std::clamp(a_p.throughput, 0.50f, a_cfg.PartsMaxThroughput());
			a_p.compile = std::clamp(a_p.compile, 0.50f, 2.0f);
			a_p.transfer = std::clamp(a_p.transfer, 0.50f, a_cfg.PartsMaxTransfer());
			a_p.oxygenDrain = std::clamp(a_p.oxygenDrain, 0.50f, 2.0f);
			a_p.recoil = std::clamp(a_p.recoil, 0.40f, a_cfg.PartsMaxRecoil());
			a_p.vent = std::clamp(a_p.vent, 0.50f, a_cfg.PartsMaxVent());
			a_p.overcharge = std::clamp(a_p.overcharge, 0.70f, a_cfg.PartsMaxOvercharge());
			a_p.heat = std::clamp(a_p.heat * (2.0f - std::min(a_p.vent, 1.50f)), 0.50f, a_cfg.PartsMaxHeatMult());
			a_p.instability = std::clamp(a_p.instability, 0.0f, 0.60f);
			a_p.extraPellets = std::min(a_p.extraPellets, a_cfg.PartsMaxProjectiles());
			a_p.maxMods = std::clamp(a_p.maxMods, 1u, a_cfg.PartsMaxCompiledMods() + 4u);
			a_p.liveCap = a_cfg.PartsMaxLiveProjectiles();
		}

		void BuildLine(Profile& a_p)
		{
			a_p.line = std::format(
				"throughput x{:.2f}  cone {:+.0f}deg  compile x{:.2f}  O2 x{:.2f}  vent x{:.2f}  "
				"overcharge x{:.2f}  pellets +{}  instability {:+.0f}%",
				a_p.throughput,
				a_p.spreadDeg,
				a_p.compile,
				a_p.oxygenDrain,
				a_p.vent,
				a_p.overcharge,
				a_p.extraPellets,
				a_p.instability * 100.0f);
			if (!a_p.warning.empty()) {
				a_p.line += " | ";
				a_p.line += a_p.warning;
			}
		}
	}

	void Refresh()
	{
		Profile next;
		const auto& cfg = Config::Get();
		next.maxMods = cfg.PartsMaxCompiledMods();
		next.liveCap = cfg.PartsMaxLiveProjectiles();
		if (!cfg.PartsEnabled() || !Conduit::Equipped()) {
			BuildLine(next);
			g_profile = std::move(next);
			return;
		}

		auto* player = Essence::PlayerActor();
		auto* item = EquippedConduit(player);
		RE::TESObjectWEAPInstanceData* inst = nullptr;
		if (item && item->instanceData) {
			inst = reinterpret_cast<RE::TESObjectWEAPInstanceData*>(item->instanceData.get());
		} else if (auto* weap = WeaponRunes::Weapon(WeaponRunes::IsLeft()); WeaponRunes::IsCaster(weap)) {
			inst = weap->weaponData.get();
		}
		MapInstance(next, inst, cfg);

		std::vector<RE::TESFormID> mods;
		if (item) {
			for (const auto& stack : item->stacks) {
				HarvestExtraMods(stack.extra.get(), mods);
			}
		}

		if (inst) {
			if (auto* keys = reinterpret_cast<RE::TBO_InstanceData*>(inst)->GetKeywordData()) {
				keys->ForEachKeyword([&](RE::BGSKeyword* a_kw) {
					if (!a_kw) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const char* edid = a_kw->GetFormEditorID();
					if (!edid || !edid[0]) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (const auto* row = cfg.FindPartMod(edid)) {
						ApplyRow(next, *row);
					} else {
						const auto slot = SlotOf(edid);
						if (!slot.empty()) {
							next.fitted.push_back(Fitted{ slot, edid, SlotCosmetic(slot), !SlotCosmetic(slot) });
						}
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
		}

		for (const auto id : mods) {
			auto* form = RE::TESForm::LookupByID(id);
			if (!form) {
				continue;
			}
			const char* edid = form->GetFormEditorID();
			if (!edid || !edid[0]) {
				continue;
			}
			if (const auto* row = cfg.FindPartMod(edid)) {
				ApplyRow(next, *row);
				continue;
			}
			std::string slot;
			if (auto* omod = static_cast<RE::BGSMod::Attachment::Mod*>(form)) {
				if (omod->attachPoint) {
					const char* ap = omod->attachPoint->GetFormEditorID();
					slot = SlotOf(ap ? ap : "");
				}
			}
			if (slot.empty()) {
				slot = SlotOf(edid);
			}
			if (!slot.empty()) {
				next.fitted.push_back(Fitted{ slot, edid, SlotCosmetic(slot), !SlotCosmetic(slot) });
			}
		}

		for (const auto& row : cfg.PartMods()) {
			bool already = false;
			for (const auto& fit : next.fitted) {
				if (fit.name == row.editorID) {
					already = true;
					break;
				}
			}
			if (already) {
				continue;
			}
			if (auto* form = SFCF::Forms::ByEditorID(row.editorID)) {
				if (inst) {
					if (auto* keys = reinterpret_cast<RE::TBO_InstanceData*>(inst)->GetKeywordData()) {
						if (keys->HasKeywordString(row.editorID)) {
							ApplyRow(next, row);
						}
					}
				}
				(void)form;
			}
		}

		Clamp(next, cfg);
		BuildLine(next);
		g_profile = std::move(next);
	}

	const Profile& Get()
	{
		if (g_sinceRefresh > 0.45f) {
			g_sinceRefresh = 0.0f;
			Refresh();
		}
		return g_profile;
	}

	void Adapt(Grid::CompiledSpell& a_spell)
	{
		Refresh();
		const auto& cfg = Config::Get();
		auto&       p = g_profile;
		p.warning.clear();
		p.overComplex = false;
		p.blacklisted = false;

		if (!cfg.PartsEnabled() || !a_spell.valid) {
			return;
		}

		std::uint32_t mods = 0;
		std::string   primaryID;
		bool          heavy = false;
		for (auto& branch : a_spell.branches) {
			mods += static_cast<std::uint32_t>(std::max<std::size_t>(1, branch.spells.size()) - 1);
			branch.projectiles = std::min(
				branch.projectiles + p.extraPellets,
				cfg.PartsMaxProjectiles());
			if (!branch.spells.empty() && branch.spells.front()) {
				if (primaryID.empty()) {
					if (const char* edid = branch.spells.front()->GetFormEditorID()) {
						primaryID = edid;
					}
				}
				heavy = heavy ||
				        Targeting::IsDimRiftSpell(branch.spells.front()) ||
				        Targeting::IsPortalSpell(branch.spells.front());
			}
		}

		if (mods > p.maxMods) {
			p.overComplex = true;
			if (cfg.PartsRefuseOverComplex()) {
				a_spell.valid = false;
				a_spell.error = "chamber cannot compile this many modifiers; strip runes or fit a denser receiver";
				p.warning = a_spell.error;
				BuildLine(p);
				return;
			}
			a_spell.instability += 0.08f * static_cast<float>(mods - p.maxMods);
			a_spell.essenceMultiplier *= 1.12f;
			p.warning = "chamber overloaded; compile degraded";
		}

		for (const auto& fit : p.fitted) {
			if (const auto* row = cfg.FindPartMod(fit.name)) {
				if (!row->blacklist.empty() && !primaryID.empty() &&
				    row->blacklist.find(primaryID) != std::string::npos) {
					p.blacklisted = true;
					p.throughput = std::min(p.throughput, 0.70f);
					a_spell.instability += 0.10f;
					p.warning = "part incompatible with this form; power reduced";
				}
			}
		}

		if (heavy && p.throughput > 1.25f) {
			a_spell.instability += 0.08f;
			a_spell.heatMultiplier *= 1.20f;
			if (p.warning.empty()) {
				p.warning = "rift projector + high-throughput barrel: heat tax";
			}
		}

		a_spell.essenceMultiplier *= p.throughput;
		a_spell.essenceMultiplier = std::min(a_spell.essenceMultiplier, cfg.PartsFeedbackCap());
		a_spell.heatMultiplier *= p.heat;
		a_spell.instability = std::clamp(a_spell.instability + p.instability, 0.0f, 1.0f);

		// Projectile damage/range/size/pierce/health multipliers stay on the
		// Profile and are applied in LiveProjectile::StampInstance / Flight
		// against the live instance values (never as absolute replacements).
		BuildLine(p);
	}

	float SpreadScale()
	{
		const auto& p = Get();
		const float cone = Config::Get().PartsMaxConeDegrees();
		if (cone <= 0.0f) {
			return 1.0f;
		}
		return std::clamp(1.0f + (p.spreadDeg / cone), 0.35f, 2.0f);
	}

	float Throughput()
	{
		return Get().throughput;
	}

	float OxygenDrain()
	{
		return Get().oxygenDrain;
	}

	float MinOxygenFactor()
	{
		return Config::Get().PartsMinOxygenFactor();
	}

	float VentSpeed()
	{
		return Get().vent;
	}

	float HeatMult()
	{
		return Get().heat;
	}

	float Instability()
	{
		return Get().instability;
	}

	float DamageMult()
	{
		return Get().damageMult;
	}

	float RangeMult()
	{
		return Get().rangeMult;
	}

	float PierceMult()
	{
		return Get().pierceMult;
	}

	float SizeMult()
	{
		return Get().sizeMult;
	}

	float HealthMult()
	{
		return Get().healthMult;
	}

	std::uint32_t ExtraHeatTicks()
	{
		return Get().extraHeatTicks;
	}

	float FeedbackCap()
	{
		return Config::Get().PartsFeedbackCap();
	}

	std::uint32_t MaxProjectiles()
	{
		return Config::Get().PartsMaxProjectiles();
	}

	std::uint32_t MaxLive()
	{
		return Get().liveCap;
	}

	const char* Describe()
	{
		return Get().line.c_str();
	}

	std::vector<std::uint32_t> AttachmentIDs(RE::ExtraDataList* extra)
	{
		std::vector<RE::TESFormID> mods;
		HarvestExtraMods(extra,mods);
		return {mods.begin(),mods.end()};
	}

	void ForEachAttachment(RE::ExtraDataList* extra, void* context, void (*visit)(void*, const char*))
	{
		for (auto id:AttachmentIDs(extra)) {
			auto* form=RE::TESForm::LookupByID(id);
			if (form) {
				const char* name=form->GetFormEditorID();
				if (name && *name) visit(context,name);
			}
		}
	}

	const char* Warning()
	{
		return Get().warning.c_str();
	}
}
