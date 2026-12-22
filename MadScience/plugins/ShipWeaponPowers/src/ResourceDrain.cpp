#include "ResourceDrain.h"
#include "LivingVitals.h"
#include "SurfaceBattery.h"
#include "../../CreatureMount/src/LivingDesigner.h"
#include "DynamicAV.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESObjectWEAP.h"
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "ActorBridge.h"
#include "Config.h"

#include "Magitech/Conduit.h"

#include "REX/LOG.h"

namespace SWP::ResourceDrain
{
    namespace DAV = SFCF::DynamicAV;
    namespace
    {
        constexpr auto power = "Arc_DAV_ShipPower";
        std::mutex powerLock;
        std::mutex partsLock;
        // Lookup keys only. Never dereference cached addresses.
        struct Part { std::uint32_t ship, ref; };
        std::unordered_map<const void*, Part> parts;
        std::unordered_set<std::uint32_t> bonded;
    }

    void InstallShipPower()
    {
        DAV::Declaration d;
        d.name = power;
        d.source = "ShipWeaponPowers";
        d.defaultValue = d.maxValue = Battery::capacity;
        d.minValue = 0.f;
        d.regenRate = 16.f;
        d.regenDelay = .75f;
        std::string error;
        if (!DAV::Declare(d, &error)) REX::WARN("[ShipPower] {}", error);
        d.name=Animal::essenceName;
        d.defaultValue=d.maxValue=Animal::essenceMax;
        d.regenRate=d.regenDelay=0.f;
        if (!DAV::Declare(d,&error)) REX::WARN("[LivingShipEssence] {}",error);
    }

    bool SpendShipPower(RE::TESObjectREFR* ship, float cost)
    {
        if (!ship || !std::isfinite(cost) || cost <= 0.f) return false;
        std::scoped_lock guard(powerLock);
        const auto av = DAV::Find(power);
        cost *= 1.f - .1f*CMT::Designer::Bonus(ship,1);
        return av && DAV::Get(ship,av) >= cost && DAV::Damage(ship,av,cost);
    }

    void RefundShipPower(RE::TESObjectREFR* ship, float cost)
    {
        std::scoped_lock guard(powerLock);
        DAV::Restore(ship,DAV::Find(power),cost*(1.f-.1f*CMT::Designer::Bonus(ship,1)));
    }

    void ClearParts()
    {
        std::scoped_lock guard(partsLock);
        parts.clear();
        bonded.clear();
    }

    bool RegisterPart(RE::TESObjectREFR* ship, RE::TESObjectREFR* part)
    {
        if (!ship) return false;
        const auto id = ship->GetFormID();
        if (!part) {
            CMT::Designer::ResetMounts(ship);
            std::scoped_lock guard(partsLock);
            std::erase_if(parts,[&](const auto& item){return item.second.ship==id;});
            bonded.erase(id);
            return false;
        }
        {
            std::scoped_lock guard(partsLock);
            parts[part]={id,part->GetFormID()};
            bonded.insert(id);
        }
        const auto base=part->GetBaseObject();
        if (!base) return false;
        const auto* name=base->GetFormEditorID();
        return base->GetFormType()==RE::FormType::kWEAP ||
            Config::Get().BindingFor(base->GetFormID()).has_value() ||
            (name && std::string_view(name).find("Weapon_")!=std::string_view::npos);
    }

    MountMatch MatchPart(RE::TESObjectREFR* ship, const void* module,std::uint32_t& reference)
    {
        reference=0;
        if (!ship || !module) return MountMatch::Unregistered;
        std::uint32_t id;
        {
            std::scoped_lock guard(partsLock);
            const auto it=parts.find(module);
            if (!bonded.contains(ship->GetFormID())) return MountMatch::Unregistered;
            if (it==parts.end() || it->second.ship!=ship->GetFormID()) return MountMatch::Other;
            id=it->second.ref;
        }
        auto* form=RE::TESForm::LookupByID(id);
        if(!form || form->As<RE::TESObjectREFR>()!=module) return MountMatch::Other;
        reference=id;
        return MountMatch::Owned;
    }

    bool IsSurfaceBond(RE::TESObjectREFR* ship)
    {
        if (!ship) return false;
        {
            std::scoped_lock guard(partsLock);
            if (!bonded.contains(ship->GetFormID())) return false;
        }
        return !ship->IsInSpace(true);
    }

    float SurfaceShot(RE::TESObjectREFR* ship, RE::TESForm* weapon,int group,RE::TESObjectREFR* target)
    {
        auto* gun=weapon ? weapon->As<RE::TESObjectWEAP>() : nullptr;
        if (!ship || (!gun && !group)) return 0.f;
        auto binding=gun?Config::Get().BindingFor(gun->GetFormID()):std::nullopt;
        const float cost=Battery::cost(binding ? binding->shipPowerCost : 0.f,true);
        unsigned id=gun?static_cast<unsigned>(gun->GetFormID()):0;
        auto result=CMT::Designer::FireGun(ship,cost,0,id,group,target);
        if(result==CMT::Designer::FireResult::Launched) return -2.f;
        return -1.f; // No instant damage fallback, even on failed launch.
    }

	float ResolveCost(const WeaponBinding& a_binding, const RequirementsConfig& a_req)
	{
		return a_binding.starPowerCost > 0.0f ? a_binding.starPowerCost : a_req.defaultStarPowerCost;
	}

	float ResolveEssenceCost(const WeaponBinding& a_binding)
	{
		if (a_binding.essenceCost > 0.0f) {
			return a_binding.essenceCost;
		}
		if (!a_binding.powerEditorID.empty()) {
			if (const auto catalog = Magitech::Conduit::EssenceCost(a_binding.powerEditorID); catalog > 0.0f) {
				return catalog;
			}
		}
		return Config::Get().DefaultEssenceCost();
	}

	bool UsesArcaneResource(const WeaponBinding& a_binding)
	{
		if (!Config::Get().DrainEssence()) {
			return false;
		}
		if (a_binding.essenceCost > 0.0f) {
			return true;
		}
		if (!a_binding.powerEditorID.empty()) {
			if (Magitech::Conduit::EssenceCost(a_binding.powerEditorID) > 0.0f) {
				return true;
			}
		}
		return false;
	}

	bool CanAfford(const FireEvent& a_event, float a_cost, const RequirementsConfig& a_req)
	{
		const auto minPercent = a_req.minStarPowerPercent / 100.0f;
		if (a_event.pilotStarPowerPercent < minPercent) {
			return false;
		}
		return a_event.pilotStarPowerPercent * 100.0f >= a_cost;
	}

	bool CanAffordEssence(const FireEvent& a_event, const WeaponBinding& a_binding)
	{
		if (!Config::Get().DrainEssence()) {
			return true;
		}

		const auto cost = ResolveEssenceCost(a_binding);
		if (cost <= 0.0f) {
			return true;
		}
		if (!a_event.pilot) {
			return false;
		}
		return Magitech::Conduit::EssenceOf(a_event.pilot) >= cost;
	}

	bool Apply(const FireEvent& a_event, const WeaponBinding& a_binding, const RequirementsConfig& a_req)
	{
		const auto starCost = ResolveCost(a_binding, a_req);
		if (!CanAfford(a_event, starCost, a_req)) {
			return false;
		}
		if (!CanAffordEssence(a_event, a_binding)) {
			return false;
		}
		if (!a_event.pilot) {
			return false;
		}

		const auto essenceCost = Config::Get().DrainEssence() ? ResolveEssenceCost(a_binding) : 0.0f;

		if (!ActorBridge::DrainStarPower(a_event.pilot, starCost)) {
			return false;
		}

		if (essenceCost > 0.0f && !Magitech::Conduit::SpendEssence(a_event.pilot, essenceCost)) {
			REX::WARN("[ResourceDrain] essence spend failed after Star Power drain.");
			return false;
		}


		if (essenceCost > 0.0f) {
			REX::INFO(
				"[ResourceDrain] drained {:.1f}% Star Power and {:.1f} Essence from pilot.",
				starCost, essenceCost);
		} else {
			REX::INFO("[ResourceDrain] drained {:.1f}% Star Power from pilot.", starCost);
		}
		return true;
	}
}
