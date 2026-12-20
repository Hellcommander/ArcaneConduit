#pragma once

#include "ImpactUnits.h"
#include "Audio.h"
#include "Config.h"
#include "MaterialFx.h"
#include "VmBridge.h"
#include "Util/FormLookup.h"
#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"
#include <cstdint>
#include <vector>

namespace ARC::ImpactUnits
{
	struct Hit
	{
		const Profile& profile;
		RE::Actor* caster;
		RE::NiPoint3 point, velocity;
		std::uint32_t material;
		float extent, secondary;
	};

	// Place into the owning module's pool, sharing its live cap, tick,
	// collapse and cleanup paths. Never dock or recast the incoming SPEL.
	template <class Unit, class Dump, class Tick>
	void Place(const Hit& hit, Settings settings, std::vector<Unit>& live,
		Dump dump, Tick tick, const char* spawn, const char* loop, const char* contact)
	{
		const auto s = Tune(settings, hit.profile.instant, hit.extent, hit.secondary);
		if (!hit.caster || (!hit.profile.instant && !s.limit)) return;
		Unit unit{};
		unit.impact = true;
		unit.caster = hit.caster->GetFormID();
		unit.material = hit.material;
		unit.pos = hit.point;
		unit.dir = hit.velocity;
		if (!(unit.dir.Unitize() > 0.f)) {
			unit.dir = hit.point - hit.caster->GetPosition();
			if (!(unit.dir.Unitize() > 0.f)) unit.dir = {0.f,0.f,1.f};
		}
		unit.radius = s.radius;
		unit.damage = s.damage;
		unit.remaining = s.duration;
		unit.armLeft = s.armTime;
		unit.tickAcc = std::max(0.f, s.interval - s.duration);
		for (const auto& form : Config::Get().Forms()) {
			if (form.spellEditorID != hit.profile.art || form.hazardEditorID.empty()) continue;
			if (auto* hazard = SFCF::Forms::ByEditorID(form.hazardEditorID))
				(void)VmBridge::PlaceHazardAt(hazard->GetFormID(), hit.caster, unit.pos);
			break;
		}
		MaterialFx::EmitDebris(unit.pos, unit.material, 0.55f);
		if (hit.profile.instant) {
			Audio::Play(contact, unit.pos, false);
			tick(unit, hit.caster, unit.damage);
			return;
		}
		while (live.size() >= s.limit) {
			auto& oldest = live.front();
			dump(oldest, RE::TESForm::LookupByID<RE::Actor>(oldest.caster));
			live.erase(live.begin());
		}
		Audio::Play(spawn, unit.pos, false);
		unit.loopSound = Audio::Play(loop, unit.pos, true);
		live.push_back(std::move(unit));
	}
}

namespace ARC::BreachMark { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::CryoCrust { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::Glyph { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::GravTether { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::Horology { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::Lattice { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::PilotSeal { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::Prism { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::Ratchet { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::Stake { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::SteamCone { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::TracerNet { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::Umbra { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::WatchRune { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::TacticsDash { void ImpactAt(const ImpactUnits::Hit&); }
namespace ARC::Lane { void ImpactAt(const ImpactUnits::Hit&); }

namespace ARC::ImpactUnits
{
	inline void Dispatch(const Hit& hit)
	{
		if (hit.profile.key == "BreachMark") return BreachMark::ImpactAt(hit);
		if (hit.profile.key == "CryoCrust") return CryoCrust::ImpactAt(hit);
		if (hit.profile.key == "Glyph") return Glyph::ImpactAt(hit);
		if (hit.profile.key == "GravTether") return GravTether::ImpactAt(hit);
		if (hit.profile.key == "Horology") return Horology::ImpactAt(hit);
		if (hit.profile.key == "Lattice") return Lattice::ImpactAt(hit);
		if (hit.profile.key == "PilotSeal") return PilotSeal::ImpactAt(hit);
		if (hit.profile.key == "Prism") return Prism::ImpactAt(hit);
		if (hit.profile.key == "Ratchet") return Ratchet::ImpactAt(hit);
		if (hit.profile.key == "Stake") return Stake::ImpactAt(hit);
		if (hit.profile.key == "SteamCone") return SteamCone::ImpactAt(hit);
		if (hit.profile.key == "TracerNet") return TracerNet::ImpactAt(hit);
		if (hit.profile.key == "Umbra") return Umbra::ImpactAt(hit);
		if (hit.profile.key == "WatchRune") return WatchRune::ImpactAt(hit);
		if (hit.profile.key == "TacticsDash") return TacticsDash::ImpactAt(hit);
		if (hit.profile.key == "Lane") return Lane::ImpactAt(hit);
	}
}
