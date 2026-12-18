#include "Planner.h"

#include "Config.h"
#include "Game.h"

#include "Util/BusPlan.h"
#include "Util/MainThread.h"
#include "Util/ProcessActors.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSExplosion.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSKeywordForm.h"
#include "RE/B/BGSProjectile.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESAmmo.h"
#include "RE/T/TESObjectWEAP.h"
#include "REX/LOG.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace FFR::Planner
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		// ---- danger profile of one weapon / actor (main thread only) -------

		struct Danger
		{
			float blast{ 0.0f };   // metres, 0 = no explosive
			bool  shotgun{ false };
		};

		[[nodiscard]] bool HasKeywordID(const RE::BGSKeywordForm* a_form, std::uint32_t a_id)
		{
			if (!a_form) {
				return false;
			}
			for (const auto* kw : a_form->keywords) {
				if (kw && kw->GetFormID() == a_id) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool IsType(const RE::TESForm* a_form, RE::FormType a_type)
		{
			return a_form && a_form->GetFormType() == a_type;
		}

		// Outer radius of the explosion the weapon's ammo projectile makes.
		// BGSExplosionData keeps the record's force, damage, inner, outer radius
		// first (same order as ENAM +100..+112): outer at data +0x0C. Not yet
		// confirmed in game; the value is sanity-checked and logged when verbose.
		[[nodiscard]] float ExplosionRadius(const RE::TESObjectWEAP* a_weapon)
		{
			const auto* inst = a_weapon->weaponData.get();
			if (!inst) {
				return 0.0f;
			}
			const auto ammoData = *reinterpret_cast<const std::uintptr_t*>(reinterpret_cast<std::uintptr_t>(inst) + 0x20);
			if (!ammoData) {
				return 0.0f;
			}
			const auto* ammo = *reinterpret_cast<RE::TESAmmo* const*>(ammoData + 0x18);
			if (!IsType(ammo, RE::FormType::kAMMO)) {
				return 0.0f;
			}
			const auto* proj = ammo->data.projectile;
			if (!IsType(proj, RE::FormType::kPROJ)) {
				return 0.0f;
			}
			const auto* expl = proj->data.explosionType;
			if (!IsType(expl, RE::FormType::kEXPL)) {
				return 0.0f;
			}
			float outer = 0.0f;
			std::memcpy(&outer, reinterpret_cast<const std::uint8_t*>(&expl->data) + 0x0C, sizeof(outer));
			if (!std::isfinite(outer) || outer <= 0.0f) {
				return 0.0f;
			}
			// A few legacy records are in game units (pulse grenade 500): treat
			// anything past 60 as units, 70 u = 1 m.
			return outer > 60.0f ? outer / 70.0f : outer;
		}

		[[nodiscard]] Danger WeaponDanger(const RE::TESObjectWEAP* a_weapon)
		{
			Danger d;
			const auto* kws = static_cast<const RE::BGSKeywordForm*>(a_weapon);
			const bool  explosive = HasKeywordID(kws, Game::kKwWeaponTypeExplosive) || HasKeywordID(kws, Game::kKwAnimGrenade);
			d.shotgun = HasKeywordID(kws, Game::kKwWeaponTypeShotgun);
			d.blast = ExplosionRadius(a_weapon);
			if (d.blast <= 0.0f && explosive) {
				d.blast = Cfg().defaultBlastRadius;
			}
			return d;
		}

		std::unordered_map<std::uint32_t, Danger> g_weaponCache;  // by weapon FormID

		[[nodiscard]] Danger CachedWeapon(const RE::TESObjectWEAP* a_weapon)
		{
			const auto id = a_weapon->GetFormID();
			if (const auto it = g_weaponCache.find(id); it != g_weaponCache.end()) {
				return it->second;
			}
			const auto d = WeaponDanger(a_weapon);
			if (Cfg().verbose && (d.blast > 0.0f || d.shotgun)) {
				REX::INFO("[FriendlyFire] weapon {:08X}: blast {:.2f} m{}", id, d.blast, d.shotgun ? ", shotgun" : "");
			}
			g_weaponCache.emplace(id, d);
			return d;
		}

		[[nodiscard]] Danger ActorDanger(RE::Actor* a_actor)
		{
			Danger out;
			auto   take = [&](const RE::BGSInventoryItem& a_item, bool a_equippedOnly) {
                if (!IsType(a_item.object, RE::FormType::kWEAP)) {
                    return;
                }
                const auto* weapon = static_cast<const RE::TESObjectWEAP*>(a_item.object);
                const auto  d = CachedWeapon(weapon);
                if (a_equippedOnly) {
                    out.shotgun = out.shotgun || d.shotgun;
                }
                out.blast = (std::max)(out.blast, d.blast);
			};
			a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
				take(a_item, true);
				return RE::BSContainer::ForEachResult::kContinue;
			});
			// Grenades are carried, not equipped: any explosive in the bag counts.
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (IsType(a_item.object, RE::FormType::kWEAP)) {
					const auto* kws = static_cast<const RE::BGSKeywordForm*>(static_cast<const RE::TESObjectWEAP*>(a_item.object));
					if (HasKeywordID(kws, Game::kKwAnimGrenade) || HasKeywordID(kws, Game::kKwWeaponTypeExplosive)) {
						take(a_item, false);
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return out;
		}

		struct ProfileEntry
		{
			Danger            danger;
			Clock::time_point at;
		};
		std::unordered_map<std::uint32_t, ProfileEntry> g_profiles;  // by actor FormID

		// ---- the batch -------------------------------------------------------

		struct ActorRow
		{
			std::uint32_t id{ 0 };
			Vec           pos;
			float         blast{ 0.0f };
			bool          shotgun{ false };
			bool          teammate{ false };
			bool          player{ false };
			std::int32_t  group{ -1 };   // index into groups, -1 none
		};

		struct Batch : SFCF::BusPlan::BatchBase
		{
			std::vector<ActorRow> actors;
			std::size_t           groups{ 0 };
			// targeted[g * actors.size() + i]: group g targets actor i.
			std::vector<std::uint8_t> targeted;

			// worker output
			float                                   cell{ 4.0f };
			std::unordered_map<std::int64_t, std::vector<std::uint32_t>> grid;  // cell key -> actor rows
			std::unordered_map<std::uint32_t, std::uint32_t>              row;   // FormID -> row
		};

		[[nodiscard]] std::int64_t CellKey(int a_x, int a_y, int a_z)
		{
			return (static_cast<std::int64_t>(a_x & 0x1FFFFF) << 42) | (static_cast<std::int64_t>(a_y & 0x1FFFFF) << 21) | static_cast<std::int64_t>(a_z & 0x1FFFFF);
		}

		void Work(Batch& a_b)
		{
			a_b.row.reserve(a_b.actors.size());
			for (std::uint32_t i = 0; i < a_b.actors.size(); ++i) {
				const auto& r = a_b.actors[i];
				a_b.row.emplace(r.id, i);
				const int cx = static_cast<int>(std::floor(r.pos.x / a_b.cell));
				const int cy = static_cast<int>(std::floor(r.pos.y / a_b.cell));
				const int cz = static_cast<int>(std::floor(r.pos.z / a_b.cell));
				a_b.grid[CellKey(cx, cy, cz)].push_back(i);
			}
		}

		std::atomic<std::shared_ptr<const Batch>> g_plan;
		std::atomic<std::uint64_t>                g_plans{ 0 }, g_refused{ 0 }, g_asked{ 0 };

		void Apply(Batch& a_b)
		{
			g_plan.store(std::make_shared<const Batch>(std::move(a_b)));
			++g_plans;
		}

		SFCF::BusPlan::Planner<Batch>& ThePlanner()
		{
			static SFCF::BusPlan::Planner<Batch> planner("FriendlyFire.Plan.Result", &Work, &Apply);
			return planner;
		}

		Clock::time_point g_nextPlan{};

		void Tick()
		{
			const auto& cfg = Cfg();
			if (!cfg.enabled || !cfg.carefulAim) {
				return;
			}
			const auto now = Clock::now();
			if (now < g_nextPlan) {
				return;
			}
			g_nextPlan = now + std::chrono::milliseconds(cfg.planIntervalMs);

			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			const auto ppos = player->GetPosition();
			const float range2 = cfg.planRange * cfg.planRange;

			auto batch = std::make_shared<Batch>();
			std::vector<RE::Actor*> live;
			std::vector<void*>      groupPtrs;
			bool                    anyCombat = false;

			auto add = [&](RE::Actor* a_actor) {
				if (!a_actor || a_actor->IsDead()) {
					return;
				}
				const auto pos = a_actor->GetPosition();
				const float dx = pos.x - ppos.x, dy = pos.y - ppos.y, dz = pos.z - ppos.z;
				const bool  isPlayer = a_actor == player;
				if (!isPlayer && dx * dx + dy * dy + dz * dz > range2) {
					return;
				}
				ActorRow r;
				r.id = a_actor->GetFormID();
				r.pos = { pos.x, pos.y, pos.z };
				r.player = isPlayer;
				r.teammate = Game::IsPlayerTeammate(a_actor);
				if (!isPlayer && Game::InCombat(a_actor)) {
					anyCombat = true;
					auto& prof = g_profiles[r.id];
					if (prof.at == Clock::time_point{} || now - prof.at > std::chrono::milliseconds(cfg.weaponRefreshMs)) {
						prof.danger = ActorDanger(a_actor);
						prof.at = now;
					}
					r.blast = prof.danger.blast;
					r.shotgun = prof.danger.shotgun;
					if (void* g = Game::CombatGroup(a_actor)) {
						const auto it = std::ranges::find(groupPtrs, g);
						r.group = static_cast<std::int32_t>(it - groupPtrs.begin());
						if (it == groupPtrs.end()) {
							groupPtrs.push_back(g);
						}
					}
				}
				batch->actors.push_back(r);
				live.push_back(a_actor);
			};

			add(player);
			SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kHighAndMiddleHigh, [&](RE::Actor* a_actor) {
				if (a_actor != player) {
					add(a_actor);
				}
			});
			if (!anyCombat) {
				g_plan.store(nullptr);
				return;
			}

			batch->groups = groupPtrs.size();
			batch->targeted.assign(groupPtrs.size() * live.size(), 0);
			for (std::size_t g = 0; g < groupPtrs.size(); ++g) {
				for (std::size_t i = 0; i < live.size(); ++i) {
					batch->targeted[g * live.size() + i] = Game::GroupIsTarget(groupPtrs[g], live[i]) ? 1 : 0;
				}
			}
			if (g_profiles.size() > 4096) {
				g_profiles.clear();
			}
			ThePlanner().Run(std::move(batch));
		}

		[[nodiscard]] float DistToSegment2(const Vec& p, const Vec& a, const Vec& b, float& t)
		{
			const float abx = b.x - a.x, aby = b.y - a.y, abz = b.z - a.z;
			const float apx = p.x - a.x, apy = p.y - a.y, apz = p.z - a.z;
			const float len2 = abx * abx + aby * aby + abz * abz;
			t = len2 > 1e-6f ? std::clamp((apx * abx + apy * aby + apz * abz) / len2, 0.0f, 1.0f) : 0.0f;
			const float cx = a.x + abx * t - p.x, cy = a.y + aby * t - p.y, cz = a.z + abz * t - p.z;
			return cx * cx + cy * cy + cz * cz;
		}
	}

	void Install()
	{
		SFCF::MainThread::PostPermanent([] { Tick(); }, "FriendlyFire.Plan");
	}

	void Reset()
	{
		g_plan.store(nullptr);
		g_profiles.clear();
		g_weaponCache.clear();
		ThePlanner().Reset();
	}

	bool WouldHitFriendlies(const RE::Actor* a_shooter, const RE::TESObjectREFR* a_target, const Vec& a_muzzle, const Vec& a_aim)
	{
		const auto plan = g_plan.load();
		if (!plan || !a_shooter || plan->era != SFCF::Bus::Era()) {
			return false;
		}
		++g_asked;
		const auto& cfg = Cfg();
		const auto  sit = plan->row.find(a_shooter->GetFormID());
		if (sit == plan->row.end()) {
			return false;
		}
		const auto& s = plan->actors[sit->second];
		if (s.teammate && !cfg.playerAllies) {
			return false;
		}
		if (s.blast <= 0.0f && !s.shotgun) {
			return false;
		}
		const std::uint32_t targetId = a_target ? a_target->GetFormID() : 0;
		const std::size_t   n = plan->actors.size();

		auto friendly = [&](std::uint32_t a_row) {
			const auto& c = plan->actors[a_row];
			if (c.id == targetId) {
				return false;
			}
			if (a_row == sit->second) {
				return cfg.selfSafety;
			}
			if (s.group < 0) {
				// No group: only the player's side counts as friends of a follower.
				return s.teammate && (c.player || c.teammate);
			}
			return plan->targeted[static_cast<std::size_t>(s.group) * n + a_row] == 0;
		};

		// Search box: blast sphere around the aim point, or the whole cone for shotguns.
		float blast = 0.0f;
		if (s.blast > 0.0f) {
			blast = std::clamp(s.blast + cfg.blastMargin, cfg.minBlastRadius, cfg.maxBlastRadius);
		}
		const float tanSpread = std::tan(cfg.shotgunSpreadDegrees * 0.01745329f);
		const float dx = a_aim.x - a_muzzle.x, dy = a_aim.y - a_muzzle.y, dz = a_aim.z - a_muzzle.z;
		const float shotLen = std::sqrt(dx * dx + dy * dy + dz * dz);
		const float coneEnd = s.shotgun ? shotLen * tanSpread + cfg.shotgunMargin : 0.0f;
		const float reach = (std::max)(blast, coneEnd);

		Vec lo{ (std::min)(a_aim.x, s.shotgun ? a_muzzle.x : a_aim.x) - reach, (std::min)(a_aim.y, s.shotgun ? a_muzzle.y : a_aim.y) - reach, (std::min)(a_aim.z, s.shotgun ? a_muzzle.z : a_aim.z) - reach };
		Vec hi{ (std::max)(a_aim.x, s.shotgun ? a_muzzle.x : a_aim.x) + reach, (std::max)(a_aim.y, s.shotgun ? a_muzzle.y : a_aim.y) + reach, (std::max)(a_aim.z, s.shotgun ? a_muzzle.z : a_aim.z) + reach };
		const float c = plan->cell;
		const int   x0 = static_cast<int>(std::floor(lo.x / c)), x1 = static_cast<int>(std::floor(hi.x / c));
		const int   y0 = static_cast<int>(std::floor(lo.y / c)), y1 = static_cast<int>(std::floor(hi.y / c));
		const int   z0 = static_cast<int>(std::floor(lo.z / c)), z1 = static_cast<int>(std::floor(hi.z / c));
		if ((x1 - x0 + 1) * (y1 - y0 + 1) * (z1 - z0 + 1) > 4096) {
			return false;  // absurd box (bad coordinates)
		}

		for (int x = x0; x <= x1; ++x) {
			for (int y = y0; y <= y1; ++y) {
				for (int z = z0; z <= z1; ++z) {
					const auto it = plan->grid.find(CellKey(x, y, z));
					if (it == plan->grid.end()) {
						continue;
					}
					for (const auto r : it->second) {
						if (!friendly(r)) {
							continue;
						}
						const auto& p = plan->actors[r].pos;
						bool        caught = false;
						if (blast > 0.0f) {
							const float ex = p.x - a_aim.x, ey = p.y - a_aim.y, ez = p.z - a_aim.z;
							caught = ex * ex + ey * ey + ez * ez <= blast * blast;
						}
						if (!caught && s.shotgun && r != sit->second) {
							float t = 0.0f;
							const float d2 = DistToSegment2(p, a_muzzle, a_aim, t);
							const float rad = t * shotLen * tanSpread + cfg.shotgunMargin;
							caught = d2 <= rad * rad;
						}
						if (caught) {
							++g_refused;
							return true;
						}
					}
				}
			}
		}
		return false;
	}

	Stats GetStats()
	{
		return { g_plans.load(), g_refused.load(), g_asked.load() };
	}
}
