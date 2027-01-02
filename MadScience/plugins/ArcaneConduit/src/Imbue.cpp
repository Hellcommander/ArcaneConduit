#include "WeaponRunes.h"
#include "Imbue.h"
#include "ChainDynamics.h"
#include "SpellForms.h"
#include "SpellCraft.h"

#include "Config.h"
#include "Construct.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSContainer.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/EffectItem.h"
#include "RE/E/Events.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"

#include <algorithm>
#include <unordered_map>
#include <vector>

namespace ARC::Imbue
{
	namespace
	{
		struct Coat
		{
			std::string recipe;
			bool arming{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Construct::Charge          charge{};
			float                      remaining{ 0.0f };
			std::uint32_t              hitsLeft{ 0 };
			float                      hitRate{ 1.f };
			std::uint32_t              hitsMax{ 1 };
		};

		Coat                                     g_coat;
		bool                                     g_live{ false };
		bool                                     g_installed{ false };
		std::unordered_map<RE::TESFormID, float> g_cool;

		[[nodiscard]] RE::TESForm* ConduitWeapon()
		{
			return SFCF::Forms::ByEditorID(Config::Get().ConduitWeapon());
		}

		[[nodiscard]] bool HoldsForm(RE::Actor* a_actor, RE::TESForm* a_form)
		{
			if (!a_actor || !a_form) {
				return false;
			}

			bool held = false;
			const auto id = a_form->GetFormID();
			a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
				if (a_item.object && a_item.object->GetFormID() == id && a_item.IsEquipped()) {
					held = true;
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return held;
		}

		[[nodiscard]] bool HoldsConduit(RE::Actor* a_actor)
		{
			return HoldsForm(a_actor, ConduitWeapon());
		}

		[[nodiscard]] bool HoldsKeyword(RE::Actor* a_actor, const char* a_kw)
		{
			if (!a_actor || !a_kw || !*a_kw) {
				return false;
			}

			bool held = false;
			a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
				auto* weap = a_item.object ? a_item.object->As<RE::TESObjectWEAP>() : nullptr;
				if (weap && a_item.IsEquipped() && weap->HasKeywordString(a_kw)) {
					held = true;
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return held;
		}

		[[nodiscard]] RE::TESObjectWEAP* HitWeapon(const RE::TESHitEvent& a_event)
		{
			if (a_event.usesHitData) {
				if (auto* form = a_event.hitData.weapon.object) {
					if (auto* weap = form->As<RE::TESObjectWEAP>()) {
						return weap;
					}
				}
			}
			if (a_event.sourceFormID != 0) {
				return RE::TESForm::LookupByID<RE::TESObjectWEAP>(a_event.sourceFormID);
			}
			return nullptr;
		}

		enum class CoatHit
		{
			None,
			Melee,
			Launcher
		};

		[[nodiscard]] bool IsConduitForm(RE::TESForm* a_form)
		{
			auto* conduit = ConduitWeapon();
			if (a_form && conduit && a_form->GetFormID() == conduit->GetFormID()) {
				return true;
			}
			auto* weap = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr;
			return WeaponRunes::IsCaster(weap);
		}

		[[nodiscard]] CoatHit ClassifyHit(const RE::TESHitEvent& a_event, RE::Actor* a_caster)
		{
			auto* weap = HitWeapon(a_event);
			const bool magMelee = weap && weap->HasKeywordString(Targeting::kMagitechMeleeKeyword);
			const bool magGun = weap && weap->HasKeywordString(Targeting::kMagitechLauncherKeyword);

			if (a_event.projectileFormID != 0) {
				if (magGun) {
					return CoatHit::Launcher;
				}
				if (!weap && HoldsKeyword(a_caster, Targeting::kMagitechLauncherKeyword)) {
					return CoatHit::Launcher;
				}
				return CoatHit::None;
			}

			if (magMelee) {
				return CoatHit::Melee;
			}
			if (IsConduitForm(weap) && HoldsConduit(a_caster)) {
				return CoatHit::Melee;
			}
			if (!weap && HoldsKeyword(a_caster, Targeting::kMagitechMeleeKeyword)) {
				return CoatHit::Melee;
			}
			if (!weap && HoldsConduit(a_caster)) {
				return CoatHit::Melee;
			}
			return CoatHit::None;
		}

		[[nodiscard]] float SpellDuration(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return 0.0f;
			}
			return std::max(0.0f, static_cast<float>(a_spell->listOfEffects.front()->data.duration));
		}

		void Strike(RE::Actor* a_caster, RE::Actor* a_target)
		{
			if (!a_caster || !a_target || g_coat.hitsLeft == 0) {
				return;
			}

			if (!g_coat.recipe.empty()) {
				// Spend before casting so synchronous hit callbacks cannot reapply it.
				g_coat.hitsLeft = 0;
				g_coat.charge.arcane = 0.f;
				if (auto* effect = SpellForms::Craft(g_coat.recipe, 0, a_caster, g_coat.hitRate))
					(void)VmBridge::CastSpell(a_caster, effect, a_target);
				return;
			}
			if (auto* brand = RE::TESForm::LookupByID<RE::SpellItem>(g_coat.spell)) {
				(void)VmBridge::CastSpell(a_caster, brand, a_target);
			}
			for (const auto id : g_coat.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_target);
				}
			}

			const float share = g_coat.hitsMax > 0 ?
				(Construct::LastCost() / static_cast<float>(g_coat.hitsMax)) :
				0.0f;
			g_coat.charge.arcane = std::max(0.0f, g_coat.charge.arcane - share);
			--g_coat.hitsLeft;
			Triggers::ReportImpact();

			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[Imbue] struck '{}' ({}/{} charges left, arcane {:.0f}).",
					a_target->GetDisplayFullName(),
					g_coat.hitsLeft,
					g_coat.hitsMax,
					g_coat.charge.arcane);
			}
		}

		void Drop(const char* a_why)
		{
			if (!g_live) {
				return;
			}
			auto* caster = g_coat.caster ? RE::TESForm::LookupByID<RE::Actor>(g_coat.caster) : nullptr;
			const float leftover = g_coat.charge.arcane;
			if (g_coat.recipe.empty() && leftover > 0.0f) {
				const auto pos = caster ? caster->GetPosition() : RE::NiPoint3{};
				Construct::Dump(caster, pos, leftover, 0.0f);
			}
			if (Config::Get().Verbose()) {
				REX::DEBUG("[Imbue] closed ({}); arcane {:.0f} left.", a_why, leftover);
			}
			g_live = false;
			g_coat = {};
			g_cool.clear();
		}

		void Silence()
		{
			g_live = false;
			g_coat = {};
			g_cool.clear();
		}

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESHitEvent& a_event,
				RE::BSTEventSource<RE::TESHitEvent>* /*a_source*/) override
			{
				if (!g_live || g_coat.arming || g_coat.hitsLeft == 0) {
					return RE::BSEventNotifyControl::kContinue;
				}

				auto* cause = a_event.cause.get();
				auto* target = a_event.target.get();
				auto* caster = cause ? cause->As<RE::Actor>() : nullptr;
				auto* victim = target ? target->As<RE::Actor>() : nullptr;
				if (!caster || !victim || caster->GetFormID() != g_coat.caster) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (victim == caster || victim->IsDead()) {
					return RE::BSEventNotifyControl::kContinue;
				}

				const auto kind = ClassifyHit(a_event, caster);
				if (kind == CoatHit::None) {
					return RE::BSEventNotifyControl::kContinue;
				}

				const auto& cfg = Config::Get();
				if (kind == CoatHit::Melee) {
					const float range = g_coat.recipe.empty() ? cfg.ImbueMeleeRange() : FromLegacyUnits(cfg.ImbueMeleeRange());
					if (range > 0.0f) {
						const float distSq = caster->GetPosition().GetSquaredDistance(victim->GetPosition());
						if (distSq > range * range) {
							return RE::BSEventNotifyControl::kContinue;
						}
					}
				}

				const auto id = victim->GetFormID();
				if (g_cool.contains(id)) {
					return RE::BSEventNotifyControl::kContinue;
				}

				if(caster->GetFormID()==0x14) {
                    auto* w=HitWeapon(a_event);
                    if(!w) w=WeaponRunes::Weapon(false);
                    if(w && !LiveProjectile::ChainDelivery(w->GetFormID()))
                        return RE::BSEventNotifyControl::kContinue;
                }
				Strike(caster, victim);
				g_cool[id] = cfg.ImbueHitCooldown() / g_coat.hitRate;
				if (g_coat.hitsLeft == 0) {
					Drop("spent");
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		HitSink g_sink{};
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell || !Config::Get().ImbueEnabled()) {
			return false;
		}

		const auto& cfg = Config::Get();
		if (g_live) {
			Drop("replaced");
		}

		const std::uint32_t hits = std::max<std::uint32_t>(1, a_projectiles);
		const auto traits = SpellForms::TraitsFor(a_spell);
		const bool paired = traits.paired.tuning.variant == "Imbue";
		const bool impact = paired || (traits.tuning.projectileImpact && traits.tuning.variant == "Imbue");
		if (impact && traits.piercePayload.empty()) return false;
		float window = impact ? cfg.ImbueDuration() : SpellDuration(a_spell);
		if (window <= 0.0f) {
			window = cfg.ImbueDuration();
		}
		const auto tuning = paired ? traits.paired.tuning : SpellForms::TuningFor(a_spell, 'I');
		window = std::max(0.25f, window * tuning.secondary);

		g_coat = {};
		g_coat.caster = a_caster->GetFormID();
		if (impact) g_coat.recipe = traits.piercePayload;
		g_coat.arming = impact;
		g_coat.spell = impact ? 0u : a_spell->GetFormID();
		g_coat.hitRate = tuning.extent;
		g_coat.hitsMax = hits;
		g_coat.hitsLeft = hits;
		g_coat.remaining = window;
		g_coat.charge.arcane = impact ? (paired ? traits.paired.cost : traits.impactCost) : Construct::LastCost();
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					g_coat.payloads.push_back(payload->GetFormID());
				}
			}
		}

        ++ChainDynamics::coating;
        ChainDynamics::owner=a_caster->GetFormID();
        ChainDynamics::medium=traits.impactMaterial;
		g_live = true;
		g_cool.clear();

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Imbue] coated '{}' for {:.1f}s, {} charge(s), arcane {:.0f}.",
				a_spell->GetFullName(),
				window,
				hits,
				g_coat.charge.arcane);
		}
		return true;
	}

	void Install()
	{
		if (g_installed) {
			return;
		}

		auto* source = RE::TESHitEvent::GetEventSource();
		if (!source) {
			REX::WARN("[Imbue] TESHitEvent source missing.");
			return;
		}

		source->RegisterSink(&g_sink);
		g_installed = true;
		REX::INFO("[Imbue] TESHitEvent sink registered.");
	}

	void Update(float a_seconds)
	{
		if (!g_live || a_seconds <= 0.0f) {
			return;
		}

		auto* caster = g_coat.caster ? RE::TESForm::LookupByID<RE::Actor>(g_coat.caster) : nullptr;
		if (!caster || caster->IsDead()) {
			Drop("caster gone");
			return;
		}

		g_coat.arming = false;
		g_coat.remaining -= a_seconds;
		Construct::TickLife(g_coat.charge, a_seconds, std::max(g_coat.remaining, 0.0f));
		if (g_coat.remaining <= 0.0f || g_coat.hitsLeft == 0) {
			Drop(g_coat.hitsLeft == 0 ? "spent" : "window closed");
			return;
		}

		for (auto it = g_cool.begin(); it != g_cool.end();) {
			it->second -= a_seconds;
			if (it->second <= 0.0f) {
				it = g_cool.erase(it);
			} else {
				++it;
			}
		}
	}

	std::size_t Count()
	{
		return g_live ? 1 : 0;
	}

	void Collapse()
	{
		Drop("swap");
	}

	void Clear()
	{
		Silence();
	}
}
