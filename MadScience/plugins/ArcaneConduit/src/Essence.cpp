#include "Essence.h"
#include "MouthInput.h"
#include "../../CreatureMount/src/LivingHull.h"
#include "../../ShipWeaponPowers/src/LivingVitals.h"
#include "EssencePool.h"
#include "DynamicAV.h"
#include "ModAssembly.h"
#include "RoboKitten.h"

#include "Anchorage.h"
#include "Brewing.h"
#include "Config.h"
#include "Conduit.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSContainer.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::Essence
{
	namespace
	{
		RE::ActorValueInfo* g_info{ nullptr };
		bool                g_warnedMissing{ false };
        SFCF::DynamicAV::Handle g_capacityBonusAV = 0;
        SFCF::DynamicAV::Handle g_regenMultiplierAV = 0;

        // Gear is evaluated from currently worn armor on this character, not
        // saved as an extra pool or added to the persistent capacity modifier.
        constexpr auto kGearCapacity = "Arc_DAV_EssenceGearCapacity";
        constexpr auto kGearRegen = "Arc_DAV_EssenceGearRegenBonus";
        constexpr auto kGearDelay = "Arc_DAV_EssenceGearDelayReduction";
        constexpr auto kGearCost = "Arc_DAV_EssenceGearCostReduction";

        float Gear(RE::Actor* actor, const char* key, float cap)
        {
            return actor ? Pool::GearBonus(SFCF::ModAssembly::EquippedDerivedValue(actor, key), cap) : 0.f;
        }

        float CharacterBonus(RE::Actor* actor)
        {
            const float personal = actor && g_capacityBonusAV ?
                SFCF::DynamicAV::Get(actor, g_capacityBonusAV) : 0.0f;
            return personal + Gear(actor, kGearCapacity, Pool::kGearCapacityMax);
        }

        float CharacterRegenMultiplier(RE::Actor* actor)
        {
            const float value = actor && g_regenMultiplierAV ?
                SFCF::DynamicAV::Get(actor, g_regenMultiplierAV) : 1.0f;
            return Pool::GearRegen(value, Gear(actor, kGearRegen, Pool::kGearRegenMax));
        }

        void RegisterDynamicValues()
        {
            namespace DAV = SFCF::DynamicAV;
            static bool registered = false;
            if (registered) return;
            registered = true;
            auto asActor = [](RE::TESObjectREFR* ref) -> RE::Actor* {
                return ref ? ref->As<RE::Actor>() : nullptr;
            };
            DAV::RegisterEvaluator("ArcaneEssenceCurrent", [asActor](RE::TESObjectREFR* ref, std::span<const float>) {
                return Get(asActor(ref));
            });
            DAV::RegisterEvaluator("ArcaneEssenceMaximum", [asActor](RE::TESObjectREFR* ref, std::span<const float>) {
                auto* actor = asActor(ref);
                return actor ? Max(actor) : 0.0f;
            });
            auto declare = [](const char* name, DAV::Kind kind, float initial, float low, float high, const char* evaluator) {
                DAV::Declaration d;
                d.name = name;
                d.kind = kind;
                d.defaultValue = initial;
                d.minValue = low;
                d.maxValue = high;
                d.evaluator = evaluator;
                d.persist = kind == DAV::Kind::kStored;
                d.source = "ArcaneConduit";
                std::string error;
                if (!DAV::Declare(d, &error)) {
                    REX::WARN("[Essence] DynamicAV declaration: {}", error);
                    return DAV::kNone;
                }
                return DAV::Find(name);
            };
            auto gearValue = [&](const char* key, float cap) {
                DAV::RegisterEvaluator(key, [asActor, key, cap](RE::TESObjectREFR* ref, std::span<const float>) {
                    return Gear(asActor(ref), key, cap);
                });
                declare(key, DAV::Kind::kFunctional, 0.f, 0.f, cap, key);
            };
            gearValue(kGearCapacity, Pool::kGearCapacityMax);
            gearValue(kGearRegen, Pool::kGearRegenMax);
            gearValue(kGearDelay, Pool::kGearDelayMax);
            gearValue(kGearCost, Pool::kGearCostReductionMax);
            g_capacityBonusAV = declare("Arc_DAV_EssenceCapacityBonus", DAV::Kind::kStored,
                0.0f, -100000.0f, 100000.0f, "");
            g_regenMultiplierAV = declare("Arc_DAV_EssenceRegenMultiplier", DAV::Kind::kStored,
                1.0f, 0.0f, 10.0f, "");
            declare("Arc_DAV_EssenceMax", DAV::Kind::kFunctional, 0.0f, 0.0f, DAV::kUnset, "ArcaneEssenceMaximum");
            const auto current = declare("Arc_DAV_Essence", DAV::Kind::kFunctional, 0.0f,
                0.0f, DAV::kUnset, "ArcaneEssenceCurrent");
            if (current) {
                // The existing saved AVIF is authoritative. A writable alias
                // accesses it; no migration or duplicate reserve is created.
                DAV::SetSetter("Arc_DAV_Essence", [asActor](RE::TESObjectREFR* ref, float value) {
                    auto* actor = asActor(ref);
                    if (!actor || !Resolve() || !std::isfinite(value)) return false;
                    const auto old = Get(actor);
                    if (value < old) Drain(actor, old - std::max(0.0f, value));
                    else Set(actor, value);
                    return true;
                });
            }
        }

		bool                g_selfTicking{ false };
		float               g_exhaustion{ 0.0f };

		float g_rCharacter{ 0.0f };
		float g_rConsumable{ 0.0f };
		float g_rEnv{ 0.0f };
		float g_oxygenFactor{ 1.0f };
		float g_sampleAge{ 1.0f };
		bool  g_hasConsumable{ false };
		std::uint32_t g_cellShots{ 0 };
		float g_regenDelay{ 0.0f };
		bool  g_inCombat{ false };

		[[nodiscard]] bool IsPlayer(const RE::Actor* a_actor)
		{
			return a_actor && a_actor == RE::PlayerCharacter::GetSingleton();
		}

		// Mana model: any spend by the player pauses refill for fRegenDelay.
		void PauseRegen(const RE::Actor* a_actor)
		{
			const auto& cfg = Config::Get();
			if (cfg.ManaModel() && IsPlayer(a_actor)) {
				g_regenDelay = cfg.RegenDelay() * Brewing::RegenDelayMult() *
                (1.f - Gear(const_cast<RE::Actor*>(a_actor), kGearDelay, Pool::kGearDelayMax));
			}
		}

		constexpr float kSampleInterval = 0.5f;

		[[nodiscard]] float Smoothstep(float a_edge0, float a_edge1, float a_x)
		{
			if (a_edge1 <= a_edge0) {
				return a_x >= a_edge1 ? 1.0f : 0.0f;
			}
			const float t = std::clamp((a_x - a_edge0) / (a_edge1 - a_edge0), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		[[nodiscard]] std::int32_t CountForm(RE::Actor* a_actor, const RE::TESForm* a_form)
		{
			if (!a_actor || !a_form) {
				return 0;
			}
			std::int32_t count = 0;
			const auto   id = a_form->GetFormID();
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object || a_item.object->GetFormID() != id) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				for (const auto& stack : a_item.stacks) {
					count += static_cast<std::int32_t>(stack.count);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return count;
		}

		[[nodiscard]] float ReadOxygenBar(RE::Actor* a_actor)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->oxygen) {
				return 1.0f;
			}

			const float current = a_actor->GetActorValue(*av->oxygen);
			float       ceiling = a_actor->GetBaseActorValue(*av->oxygen);
			if (ceiling <= 0.0f) {
				ceiling = a_actor->GetPermanentActorValue(*av->oxygen);
			}
			if (ceiling <= 0.0f) {
				return current > 0.0f ? 1.0f : 0.0f;
			}
			return std::clamp(current / ceiling, 0.0f, 1.0f);
		}

		[[nodiscard]] float OxygenCeiling(RE::Actor* a_actor)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->oxygen) {
				return 0.0f;
			}
			float ceiling = a_actor->GetBaseActorValue(*av->oxygen);
			if (ceiling <= 0.0f) {
				ceiling = a_actor->GetPermanentActorValue(*av->oxygen);
			}
			return std::max(0.0f, ceiling);
		}

		[[nodiscard]] float ComputeOxygenFactor(RE::Actor* a_actor)
		{
			const auto& cfg = Config::Get();
			const float frac = ReadOxygenBar(a_actor);

			float level = 1.0f;
			switch (cfg.O2FactorMode()) {
			case OxygenFactorMode::kGate:
				level = frac >= cfg.OxygenGate() ? 1.0f : 0.0f;
				break;
			case OxygenFactorMode::kLinear:
				level = frac;
				break;
			case OxygenFactorMode::kSoft:
			default:
				level = Smoothstep(cfg.OxygenLow(), cfg.OxygenHigh(), frac);
				break;
			}

			// Suit / life-support production. A ref of 0 skips this so f(O2)
			// is purely the bar, matching the HUD ring.
			const float rateRef = cfg.OxygenRateRef();
			if (rateRef <= 0.0f) {
				return level;
			}

			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->oxygenRate) {
				return level;
			}
			float making = a_actor->GetActorValue(*av->oxygenRate);
			if (av->oxygenRateMult) {
				making *= std::max(0.0f, a_actor->GetActorValue(*av->oxygenRateMult));
			}
			const float prod = std::clamp(making / rateRef, 0.0f, cfg.OxygenProdMax());
			return level * prod;
		}

		void DrainOxygenForRefill(RE::Actor* a_actor, float a_essenceGained)
		{
			const auto& cfg = Config::Get();
			if (!a_actor || a_essenceGained <= 0.0f || cfg.OxygenDrainPerEssence() <= 0.0f) {
				return;
			}

			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->oxygen) {
				return;
			}

			const float drain = a_essenceGained * cfg.OxygenDrainPerEssence();
			if (drain <= 0.0f) {
				return;
			}
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->oxygen, -drain);
		}

        // Legacy grid recharge settings now define one intrinsic recharge
        // contribution per character. No weapon, bank, relay or rune editing can
        // add another reservoir or accelerate refill by changing hardware.
        [[nodiscard]] float CharacterRecharge(RE::Actor* a_actor)
        {
            const auto& cfg = Config::Get();
            const auto rank = Conduit::CharacterRank(a_actor);
            return std::max(0.0f, cfg.GridRecharge() +
                cfg.GridRechargePerRank() * static_cast<float>(rank - 1u));
        }

		[[nodiscard]] float ConsumableRecharge(RE::Actor* a_actor, bool& a_hasAny)
		{
			a_hasAny = false;
			float total = 0.0f;
			for (const auto& src : Config::Get().EssenceConsumables()) {
				auto* form = SFCF::Forms::ByEditorID(src.editorID);
				if (!form) {
					continue;
				}
				if (CountForm(a_actor, form) <= 0) {
					continue;
				}
				a_hasAny = true;
				total += src.recharge;
			}
			return total;
		}

		[[nodiscard]] float EnvRecharge(RE::Actor* a_actor)
		{
			const auto& cfg = Config::Get();
			const auto& nodes = cfg.EssenceReactors();
			if (nodes.empty() || cfg.EnvRange() <= 0.0f || !a_actor || !a_actor->parentCell) {
				return 0.0f;
			}

			std::unordered_map<std::string_view, float> byID;
			byID.reserve(nodes.size());
			for (const auto& src : nodes) {
				byID.emplace(src.editorID, src.recharge);
			}

			float total = 0.0f;
			const auto origin = a_actor->GetPosition();
			a_actor->parentCell->ForEachReferenceInRange(
				RE::NiPoint3A(origin.x, origin.y, origin.z),
				cfg.EnvRange(),
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (!a_ref) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const auto base = a_ref->GetBaseObject();
					if (!base) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const char* id = base->GetFormEditorID();
					if (!id || id[0] == '\0') {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (const auto it = byID.find(std::string_view{ id }); it != byID.end()) {
						total += it->second;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			return total;
		}

		[[nodiscard]] float Diminish(float a_grid, float a_cons, float a_env)
		{
			const float raw = a_grid + a_cons + a_env;
			std::uint32_t n = 0;
			if (a_grid > 0.0f) {
				++n;
			}
			if (a_cons > 0.0f) {
				++n;
			}
			if (a_env > 0.0f) {
				++n;
			}
			if (n <= 1) {
				return raw;
			}
			return raw / (1.0f + Config::Get().RechargeDiminish() * static_cast<float>(n - 1u));
		}

		void Sample(RE::Actor* a_actor, float a_seconds)
		{
			g_sampleAge += a_seconds;
			if (g_sampleAge < kSampleInterval && g_sampleAge > a_seconds) {
				return;
			}
			g_sampleAge = 0.0f;

			g_rCharacter = CharacterRecharge(a_actor);
			g_rConsumable = ConsumableRecharge(a_actor, g_hasConsumable);
			g_rEnv = EnvRecharge(a_actor);
			if (Config::Get().ManaModel()) {
				g_oxygenFactor = 1.0f;
				g_inCombat = a_actor && a_actor->IsInCombat();
			} else {
				g_oxygenFactor = ComputeOxygenFactor(a_actor);
				g_inCombat = false;
			}
		}

		// Skyrim-style: a percent of max per second plus small bonuses from
		// character progression, carried consumables, and nearby reactors. No oxygen factor.
		[[nodiscard]] float ManaRate()
		{
			const auto& cfg = Config::Get();
			const float base = cfg.RegenPctOfMax() * Max() + cfg.RegenPerSecond();
			const float bonus = Diminish(cfg.GridRegenShare() * g_rCharacter, g_rConsumable, g_rEnv);
			float       rate = (base + bonus) * Anchorage::RegenBonus() * Brewing::RegenMult();
			if (g_inCombat) {
				rate *= cfg.CombatRegenMult();
			}
			if (g_exhaustion > 0.0f) {
				rate *= cfg.ExhaustionMult();
			}
			return std::max(0.0f, rate);
		}

		[[nodiscard]] float EffectiveRate()
		{
			const auto& cfg = Config::Get();
			if (cfg.RechargeNeedsConsumable() && !g_hasConsumable) {
				return 0.0f;
			}
			if (cfg.ManaModel()) {
				return ManaRate();
			}

			float rate = Diminish(g_rCharacter + Config::Get().RegenPerSecond(), g_rConsumable, g_rEnv);
			rate *= Anchorage::RegenBonus();
			rate *= g_oxygenFactor;
			if (g_exhaustion > 0.0f) {
				rate *= cfg.ExhaustionMult();
			}
			return std::max(0.0f, rate);
		}

		[[nodiscard]] bool CanPassiveRefill(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return false;
			}
			return ReadOxygenBar(a_actor) >= Config::Get().OxygenMinRefill();
		}

		void MarkExhaustion(RE::Actor* a_actor, float a_before, float a_after)
		{
			if (IsPlayer(a_actor) && a_before > 0.0f && a_after <= 0.0f) {
				g_exhaustion = Config::Get().ExhaustionSeconds();
			}
		}
	}

	bool Resolve()
	{
		if (g_info) {
			return true;
		}

		const auto& cfg = Config::Get();
		g_info = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(cfg.EssenceAV());
		if (!g_info) {
			if (!g_warnedMissing) {
				g_warnedMissing = true;
				REX::WARN(
					"[Essence] actor value '{}' not found. Is ArcaneConduit.esm enabled?",
					cfg.EssenceAV());
			}
			return false;
		}

		REX::INFO("[Essence] resolved '{}' -> {:08X}", cfg.EssenceAV(), g_info->formID);
        RegisterDynamicValues();
		return true;
	}

	RE::ActorValueInfo* Info()
	{
		return g_info;
	}

	RE::Actor* PlayerActor()
	{
		return RE::PlayerCharacter::GetSingleton();
	}

    float Max(RE::Actor* a_actor)
    {
        const auto& cfg = Config::Get();
        const float bonus = CharacterBonus(a_actor) +
            (cfg.ManaModel() && IsPlayer(a_actor) ? Brewing::MaxBonus() : 0.0f);
        return Pool::Ceiling(cfg.MaxEssence(), cfg.MaxPerRank(),
            Conduit::CharacterRank(a_actor), bonus, cfg.ManaModel());
    }

    float Max()
    {
        return Max(PlayerActor());
    }

    float Get(RE::Actor* a_actor)
    {
        if (!a_actor || !Resolve()) return 0.0f;
        const float current = a_actor->GetActorValue(*g_info);
        return Pool::Bound(current, Max(a_actor));
    }

    float Percent(RE::Actor* a_actor)
    {
        if(a_actor && !a_actor->IsPlayerRef()){
            if(auto id=CMT::Living::VesselFor(a_actor->GetFormID())){
                auto* ship=RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
                namespace dav=SFCF::DynamicAV;
                return ship ? dav::Get(ship,dav::Find(SWP::Animal::essenceName))/SWP::Animal::essenceMax : 0.f;
            }
        }
        const float ceiling = Max(a_actor);
        return ceiling > 0.0f ? std::clamp(Get(a_actor) / ceiling, 0.0f, 1.0f) : 0.0f;
    }

    void Set(RE::Actor* a_actor, float a_value)
    {
        if (!a_actor || !Resolve()) return;
        a_actor->SetActorValue(*g_info, Pool::Bound(a_value, Max(a_actor)));
    }

	float Tick(RE::Actor* a_actor, float a_seconds)
	{
		if (!a_actor || !Resolve() || a_seconds <= 0.0f) {
			return Get(a_actor);
		}

		if (g_exhaustion > 0.0f) {
			g_exhaustion = std::max(0.0f, g_exhaustion - a_seconds);
		}

		Sample(a_actor, a_seconds);

		const auto& cfg = Config::Get();
		const float ceiling = Max(a_actor);
        const float raw = a_actor->GetActorValue(*g_info);
        const float current = Pool::Bound(raw, ceiling);
        if (raw != current) a_actor->SetActorValue(*g_info, current);
		const float cap = ceiling * std::clamp(cfg.PassiveCap(), 0.0f, 1.0f);
		const bool mana = cfg.ManaModel();
		float      refillSeconds = a_seconds;
		if (mana && g_regenDelay > 0.0f) {
			// Refill resumes partway through this tick once the delay runs out.
			refillSeconds = std::max(0.0f, a_seconds - g_regenDelay);
			g_regenDelay = std::max(0.0f, g_regenDelay - a_seconds);
		}

		if (current >= cap || refillSeconds <= 0.0f) {
			return current;
		}

		if (!mana && !CanPassiveRefill(a_actor)) {
			return current;
		}

		const float rate = EffectiveRate() * CharacterRegenMultiplier(a_actor);
		if (rate <= 0.0f) {
			return current;
		}

		const float updated = std::min(current + rate * refillSeconds, cap);
		const float gained = updated - current;
		if (gained > 0.0f && !mana) {
			DrainOxygenForRefill(a_actor, gained);
		}
		a_actor->SetActorValue(*g_info, updated);
		return updated;
	}

    float SpellCost(RE::Actor* a_actor, float a_nominal)
    {
        return Pool::SpellCost(a_nominal, Gear(a_actor, kGearCost, Pool::kGearCostReductionMax));
    }

    bool SpendSpell(RE::Actor* a_actor, float a_nominal)
    {
        return Spend(a_actor, SpellCost(a_actor, a_nominal));
    }

	float ApplyCellAssist(float a_cost)
	{
		const float assist = Config::Get().CellCastAssist();
		if (a_cost <= 0.0f || assist <= 0.0f) {
			return a_cost;
		}
		return a_cost * std::clamp(1.0f - assist, 0.0f, 1.0f);
	}

	void RebateEnergyCell(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return;
		}

		const auto& cfg = Config::Get();
		const auto  interval = std::max<std::uint32_t>(1, cfg.CellShotsPerConsume());
		++g_cellShots;
		if ((g_cellShots % interval) == 0) {
			return;
		}

		auto* ammo = SFCF::Forms::ByEditorID<RE::TESBoundObject>(cfg.EssenceAmmo());
		if (!ammo) {
			return;
		}

		a_actor->AddObjectToContainer(
			ammo,
			RE::BSTSmartPointer<RE::ExtraDataList>{},
			1,
			nullptr,
			RE::ITEM_TRANSFER_REASON::kNone);
	}

	std::uint32_t CellCount(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return 0;
		}
		auto* ammo = SFCF::Forms::ByEditorID<RE::TESBoundObject>(Config::Get().EssenceAmmo());
		if (!ammo) {
			return 0;
		}
		std::uint32_t total = 0;
		a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
			if (a_item.object == ammo) {
				for (const auto& stack : a_item.stacks) {
					total += stack.count;
				}
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return total;
	}

	bool SpendCells(RE::Actor* a_actor, std::uint32_t a_count)
	{
		if (a_count == 0) {
			return true;
		}
		if (!a_actor || CellCount(a_actor) < a_count) {
			return false;
		}
		auto* ammo = SFCF::Forms::ByEditorID<RE::TESBoundObject>(Config::Get().EssenceAmmo());
		if (!ammo) {
			return false;
		}
		std::uint32_t         handle = 0;
		RE::RemoveItemRequest req;
		req.object = ammo;
		req.count = static_cast<std::int32_t>(a_count);
		req.reason = RE::ITEM_TRANSFER_REASON::kScriptRemoveItem;
		a_actor->RemoveItem(handle, req);
		return true;
	}

	bool Spend(RE::Actor* a_actor, float a_amount)
	{
        if (!std::isfinite(a_amount)) return false;
        // Channel ticks arrive after the root dispatch, from the animated body.
        if(a_actor && !a_actor->IsPlayerRef()){
            if(auto id=CMT::Living::VesselFor(a_actor->GetFormID())){
                namespace dav=SFCF::DynamicAV;
                auto* ship=RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
                const auto av=dav::Find(SWP::Animal::essenceName);
                return ship && !ship->IsDeleted() && av && Mouth::sustain(dav::Get(ship,av),a_amount,
                    [&](float cost){return dav::Damage(ship,av,cost);});
            }
        }
		// A Robo-Kitten casting (its flamer tail is Dragon Breath) pays from its tail reserve, not Essence.
		if (a_actor && !a_actor->IsPlayerRef() && RoboKitten::IsKittenActor(a_actor)) {
			return RoboKitten::SpendReserve(a_actor, a_amount);
		}
		if (!a_actor || !Resolve()) {
			return false;
		}
		if (a_amount <= 0.0f) {
			return true;
		}

		const float current = Get(a_actor);
        float updated = current;
        if (!Pool::TryDebit(current, a_amount, updated)) return false;
		a_actor->SetActorValue(*g_info, updated);
		MarkExhaustion(a_actor, current, updated);
		PauseRegen(a_actor);
		return true;
	}

	namespace
	{
		// Oxygen (fraction of max) the overcast would take for the shortfall.
		// Negative when overcast is not allowed for this actor or amount.
		[[nodiscard]] float OvercastO2(RE::Actor* a_actor, float a_amount)
		{
			const auto& cfg = Config::Get();
			if (!cfg.ManaModel() || !cfg.Overcast() || !IsPlayer(a_actor) || !Resolve()) {
				return -1.0f;
			}
			const float shortfall = a_amount - Get(a_actor);
			if (shortfall <= 0.0f) {
				return 0.0f;
			}
			const float o2 = shortfall * cfg.OvercastO2PerEssence() * Brewing::OvercastMult();
			if (o2 <= 0.0f || ReadOxygenBar(a_actor) - o2 < cfg.OvercastMinO2()) {
				return -1.0f;
			}
			return o2;
		}
	}

	bool CanAfford(RE::Actor* a_actor, float a_amount)
	{
		if (!std::isfinite(a_amount)) return false;
        if (Get(a_actor) >= a_amount) {
			return true;
		}
		return OvercastO2(a_actor, a_amount) >= 0.0f;
	}

	bool SpendOrOvercast(RE::Actor* a_actor, float a_amount)
	{
		if (!std::isfinite(a_amount)) return false;
        if (Spend(a_actor, a_amount)) {
			return true;
		}
		const float o2 = OvercastO2(a_actor, a_amount);
		if (o2 <= 0.0f) {
			return false;
		}
		const float current = Get(a_actor);
		a_actor->SetActorValue(*g_info, 0.0f);
		DrainOxygen(a_actor, o2);
		MarkExhaustion(a_actor, current > 0.0f ? current : 1.0f, 0.0f);
		PauseRegen(a_actor);
		if (Config::Get().Verbose()) {
			REX::DEBUG("[Essence] overcast: {:.1f} short, paid {:.1f}% O2", a_amount - current, o2 * 100.0f);
		}
		return true;
	}

	void Drain(RE::Actor* a_actor, float a_amount)
	{
		if (!a_actor || !Resolve() || !std::isfinite(a_amount) || a_amount <= 0.0f) {
			return;
		}
		const float current = Get(a_actor);
		const float updated = std::max(0.0f, current - a_amount);
		a_actor->SetActorValue(*g_info, updated);
		MarkExhaustion(a_actor, current, updated);
		PauseRegen(a_actor);
	}

	void ApplyCastStrain(RE::Actor* a_actor)
	{
		Drain(a_actor, Config::Get().CastStrain());
	}

	void Refill(RE::Actor* a_actor)
	{
		Set(a_actor, Max(a_actor));
        if (IsPlayer(a_actor)) {
            g_exhaustion = 0.0f;
            g_regenDelay = 0.0f;
        }
	}

	void RefillActive(RE::Actor* a_actor, float a_amount)
	{
		if (!a_actor || !Resolve() || !std::isfinite(a_amount) || a_amount <= 0.0f) {
			return;
		}
		Set(a_actor, Get(a_actor) + a_amount);
	}

	float RegenMultiplier(RE::Actor* actor)
    {
        return CharacterRegenMultiplier(actor);
    }

    float RechargeRate()
	{
		return EffectiveRate() * CharacterRegenMultiplier(PlayerActor());
	}

	float OxygenFactor()
	{
		return g_oxygenFactor;
	}

	float OxygenFraction(RE::Actor* a_actor)
	{
		return ReadOxygenBar(a_actor);
	}

	float OxygenFraction()
	{
		return ReadOxygenBar(PlayerActor());
	}

	void DrainOxygen(RE::Actor* a_actor, float a_fracOfMax)
	{
		if (!a_actor || a_fracOfMax <= 0.0f) {
			return;
		}
		const auto av = RE::ActorValue::GetSingleton();
		if (!av || !av->oxygen) {
			return;
		}
		const float ceiling = OxygenCeiling(a_actor);
		if (ceiling <= 0.0f) {
			return;
		}
		const float drain = a_fracOfMax * ceiling;
		if (drain <= 0.0f) {
			return;
		}
		a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->oxygen, -drain);
	}

	bool Exhausted()
	{
		return g_exhaustion > 0.0f;
	}

	void SetSelfTicking(bool a_self)
	{
		g_selfTicking = a_self;
	}

	bool SelfTicking()
	{
		return g_selfTicking;
	}
}
