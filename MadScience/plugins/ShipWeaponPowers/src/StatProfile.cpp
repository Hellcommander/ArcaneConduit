#include "StatProfile.h"

#include "ActorBridge.h"
#include "Biometal.h"
#include "Config.h"

namespace SWP::Stats
{
	StatProfile Build(RE::Actor* a_pilot, RE::Actor* a_gunner, RE::TESObjectREFR* a_ship)
	{
		const auto& cfg = Config::Get();

		StatProfile profile{};
		if (a_pilot) {
			profile.pilotLevel = ActorBridge::GetActorLevel(a_pilot);
			profile.pilotStarbornRank = ActorBridge::GetStarbornRank(
				a_pilot, cfg.PerkIntegration().starbornKeywordFilter);
		}
		if (a_gunner) {
			profile.gunnerSkillRank = ActorBridge::GetSkillRank(a_gunner, cfg.GunnerSkillEditorID());
			profile.gunnerHasBonusPerk = ActorBridge::HasPerk(a_gunner, cfg.GunnerBonusPerkID());
		}
		if (a_ship) {
			profile.shipLevel = Biometal::ReadLevel(a_ship, cfg.Biometal());
			profile.shipRank = Biometal::ReadRank(a_ship, cfg.Biometal());
		}
		return profile;
	}
}
