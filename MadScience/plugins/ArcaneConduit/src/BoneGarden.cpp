#include "BoneGarden.h"

#include "Targeting.h"
#include "VmBridge.h"
#include "XenoMaster.h"

#include "Config.h"

#include "Util/BusPlan.h"
#include "Util/FormLookup.h"
#include "Util/ProcessActors.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSKeyword.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::BoneGarden
{
	namespace
	{
		bool            g_injected{ false };
		bool            g_enabled{ true };
		float           g_claimRange{ FromLegacyUnits(700.0f) };  // m (was 700 legacy units read as metres)
		float           g_claimSeconds{ 8.0f };
		float           g_scanCool{ 0.0f };
		constexpr float g_scanInterval{ 0.5f };
		std::string     g_xmList{ "Arc_FLST_XM_BoneGarden" };
		std::string     g_speciesEditorID{ "KW_BoneGardenSpecies" };
		std::string     g_npcEditorID{ "Arc_NPC_BoneGardenReclaimer" };
		std::string     g_residueEditorID{ "Arc_Misc_BoneGardenClaimResidue" };
		RE::BGSKeyword* g_species{ nullptr };
		RE::TESForm*    g_residue{ nullptr };

		// corpse formID -> seconds spent claiming
		std::unordered_map<std::uint32_t, float> g_claims;
		std::unordered_set<std::uint32_t>        g_claimed;

		[[nodiscard]] bool IsReclaimer(RE::Actor* a_actor)
		{
			return a_actor && g_species && a_actor->HasKeyword(g_species);
		}

		// --- Claim planning on the event bus (SFCF::BusPlan) -------------------
		// main tick: reclaimers and the corpses around them, as plain data;
		// worker: which reclaimer works which corpse this round;
		// main tick: claim progress, residue, Creature.Xeno.BoneGarden.Claimed.
		struct Point
		{
			std::uint32_t id;
			float         x, y, z;
		};

		struct Batch : SFCF::BusPlan::BatchBase
		{
			std::vector<Point>                                    reclaimers;
			std::vector<Point>                                    corpses;
			float                                                 range{ 0.0f };
			std::vector<std::pair<std::uint32_t, std::uint32_t>> out;  // corpse, reclaimer
		};

		void Work(Batch& a_batch)
		{
			const float r2 = a_batch.range * a_batch.range;
			for (const auto& c : a_batch.corpses) {
				std::uint32_t best = 0;
				float         bestD = r2;
				for (const auto& r : a_batch.reclaimers) {
					const float dx = r.x - c.x, dy = r.y - c.y, dz = r.z - c.z;
					const float d = dx * dx + dy * dy + dz * dz;
					if (d <= bestD) {
						bestD = d;
						best = r.id;
					}
				}
				if (best) {
					a_batch.out.emplace_back(c.id, best);
				}
			}
		}

		void Apply(Batch& a_batch)
		{
			for (const auto& [corpseId, reclaimerId] : a_batch.out) {
				if (g_claimed.contains(corpseId)) {
					continue;
				}
				auto& elapsed = g_claims[corpseId];
				elapsed += g_scanInterval;
				if (elapsed < g_claimSeconds) {
					continue;
				}
				auto* corpse = RE::TESForm::LookupByID<RE::Actor>(corpseId);
				auto* reclaimer = RE::TESForm::LookupByID<RE::Actor>(reclaimerId);
				if (!corpse || !corpse->IsDead() || !IsReclaimer(reclaimer) || reclaimer->IsDead() ||
					corpse->parentCell != reclaimer->parentCell ||
					corpse->GetPosition().GetDistance(reclaimer->GetPosition()) > a_batch.range) {
					g_claims.erase(corpseId);
					continue;
				}
				g_claimed.insert(corpseId);
				g_claims.erase(corpseId);
				if (g_residue) {
					(void)VmBridge::PlaceForm(g_residue->GetFormID(), corpse);
				}
				SFCF::Bus::Event e;
				e.topic = "Creature.Xeno.BoneGarden.Claimed";
				e.form = reclaimerId;
				e.other = corpseId;
				(void)SFCF::Bus::Publish(std::move(e));
				REX::INFO("[BoneGarden] {:08X} claimed corpse {:08X}", reclaimerId, corpseId);
			}
		}

		SFCF::BusPlan::Planner<Batch> g_planner{ "AI.Xeno.BoneGarden.Plan.Result", &Work, &Apply };
	}

	void Load()
	{
		g_species = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_speciesEditorID);
		g_residue = SFCF::Forms::ByEditorID(g_residueEditorID);
		if (!g_species) {
			REX::WARN("[BoneGarden] species keyword '{}' missing.", g_speciesEditorID);
		}
		if (!g_residue) {
			REX::WARN("[BoneGarden] residue misc '{}' missing.", g_residueEditorID);
		}
	}

	void Init()
	{
		XenoMaster::Inject("BoneGarden", g_xmList, g_speciesEditorID, g_npcEditorID, g_injected);
	}

	void Update(float a_seconds)
	{
		static std::uint64_t claimEra = 0;
		if (const auto era = SFCF::Bus::Era(); claimEra != era) {
			claimEra = era;
			g_claims.clear();
			g_claimed.clear();
		}
		if (!g_enabled || !g_species) {
			return;
		}
		g_scanCool -= a_seconds;
		if (g_scanCool > 0.0f) {
			return;
		}
		g_scanCool = g_scanInterval;

		auto snap = std::make_shared<Batch>();
		snap->range = g_claimRange;
		std::unordered_set<std::uint32_t> seen;
		SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kHighAndMiddleHigh, [&](RE::Actor* actor) {
			if (!IsReclaimer(actor) || actor->IsDead()) {
				return;
			}
			const auto p = actor->GetPosition();
			snap->reclaimers.push_back({ static_cast<std::uint32_t>(actor->GetFormID()), p.x, p.y, p.z });
			for (auto* body : Targeting::CorpsesNearPoint(actor, p, g_claimRange)) {
				if (!body || !body->IsDead() || body->IsPlayerRef() || IsReclaimer(body)) {
					continue;
				}
				const auto id = static_cast<std::uint32_t>(body->GetFormID());
				if (g_claimed.contains(id) || !seen.insert(id).second) {
					continue;
				}
				const auto b = body->GetPosition();
				snap->corpses.push_back({ id, b.x, b.y, b.z });
			}
		});
		if (!snap->reclaimers.empty() && !snap->corpses.empty()) {
			g_planner.Run(std::move(snap));
		}
	}
}
