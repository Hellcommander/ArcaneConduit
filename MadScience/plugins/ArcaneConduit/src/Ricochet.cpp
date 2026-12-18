#include "Ricochet.h"

#include "Config.h"
#include "LiveProjectile.h"
#include "Motion.h"
#include "StaticMark.h"

#include "RE/A/Actor.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/F/FormTypes.h"
#include "RE/I/ImpactResults.h"
#include "RE/M/MissileProjectile.h"
#include "RE/P/Projectile.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <unordered_map>

namespace ARC::Ricochet
{
	namespace
	{
		struct Side
		{
			std::uint32_t left{ 0 };
			std::uint32_t cond{ 0 };
			float         knock{ 0.0f };
		};

		std::unordered_map<RE::TESFormID, Side> g_side;

		[[nodiscard]] bool Missile(const RE::Projectile* a_proj)
		{
			return a_proj && a_proj->GetFormType() == RE::FormType::kPMIS;
		}

		[[nodiscard]] RE::TESObjectREFR* ResolveRefrHandle(std::uint32_t a_raw)
		{
			if (a_raw == 0) {
				return nullptr;
			}
			RE::BSPointerHandle<RE::TESObjectREFR> handle{};
			static_assert(sizeof(handle) == sizeof(RE::BSUntypedPointerHandle<>));
			reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle) =
				RE::BSUntypedPointerHandle<>{ a_raw };
			return RE::BSPointerHandleManagerInterface<RE::TESObjectREFR>::GetSmartPointer(handle).get();
		}

		[[nodiscard]] RE::Actor* ImpactActor(RE::Projectile* a_proj, const RE::Projectile::ImpactData& a_impact)
		{
			if (!a_proj || a_impact.collidee == 0 || a_impact.collidee == a_proj->shooterHandle) {
				return nullptr;
			}
			auto* hit = ResolveRefrHandle(a_impact.collidee);
			auto* victim = hit ? hit->As<RE::Actor>() : nullptr;
			if (!victim || victim->IsDead()) {
				return nullptr;
			}
			return victim;
		}

		[[nodiscard]] bool HasStaticCollidee(RE::Projectile* a_proj)
		{
			if (!a_proj) {
				return false;
			}
			for (auto& impact : a_proj->impacts) {
				if (auto* victim = ImpactActor(a_proj, impact)) {
					if (StaticMark::Has(victim)) {
						return true;
					}
				}
			}
			return false;
		}
	}

	void Register(RE::TESFormID a_id, const ShotPatchDef& a_patch)
	{
		if (!a_id || !Config::Get().RicochetEnabled()) {
			if (a_id) {
				g_side.erase(a_id);
			}
			return;
		}

		std::uint32_t n = 0;
		if (a_patch.bounceAdd >= 0.0f) {
			n = static_cast<std::uint32_t>(a_patch.bounceAdd + 0.5f);
		} else if (a_patch.ricochet) {
			n = Config::Get().RicochetBounces();
		}
		std::uint32_t cond = 0;
		if (a_patch.condBounce >= 0.5f) {
			cond = static_cast<std::uint32_t>(a_patch.condBounce + 0.5f);
		}
		if (n == 0 && cond == 0) {
			g_side.erase(a_id);
			return;
		}

		Side side;
		side.left = n;
		side.cond = cond;
		side.knock = a_patch.knockBounce >= 0.0f ? a_patch.knockBounce : 0.0f;
		g_side[a_id] = side;
	}

	bool ShouldBounce(RE::Projectile* a_proj)
	{
		if (!Config::Get().RicochetEnabled() || !Missile(a_proj) || !LiveProjectile::Ours(a_proj)) {
			return false;
		}
		const auto id = a_proj->GetFormID();
		const auto it = g_side.find(id);
		if (it == g_side.end()) {
			return false;
		}
		if (it->second.left > 0) {
			return true;
		}
		return it->second.cond > 0 && HasStaticCollidee(a_proj);
	}

	bool Prepare(RE::Projectile* a_proj)
	{
		if (!ShouldBounce(a_proj)) {
			return false;
		}
		const auto id = a_proj->GetFormID();
		const auto it = g_side.find(id);
		const bool uncond = it != g_side.end() && it->second.left > 0;
		const bool cond = it != g_side.end() && it->second.cond > 0;

		bool any = false;
		for (auto& impact : a_proj->impacts) {
			if (impact.processed) {
				continue;
			}
			// Do not bounce off the shooter; everything else is fair game,
			// the same way a grenade is.
			if (impact.collidee != 0 && impact.collidee == a_proj->shooterHandle) {
				continue;
			}
			if (!uncond) {
				auto* victim = ImpactActor(a_proj, impact);
				if (!victim || !cond || !StaticMark::Has(victim)) {
					continue;
				}
			}
			impact.resultOverride = RE::ImpactResult::kBounce;
			any = true;
		}

		if (any) {
			if (auto* missile = a_proj->As<RE::MissileProjectile>()) {
				missile->impactResult = RE::ImpactResult::kBounce;
			}
		}
		return any;
	}

	void After(RE::Projectile* a_proj)
	{
		if (!a_proj) {
			return;
		}
		const auto id = a_proj->GetFormID();
		const auto it = g_side.find(id);
		if (it == g_side.end()) {
			return;
		}
		const bool usedCond = it->second.cond > 0 && HasStaticCollidee(a_proj);
		if (usedCond) {
			--it->second.cond;
		} else if (it->second.left > 0) {
			--it->second.left;
		} else {
			return;
		}

		const float r = Config::Get().RicochetRestitution();
		a_proj->speedMult *= r;
		a_proj->damage *= r * r;

		if (it->second.knock > 0.0f) {
			RE::Actor* caster = nullptr;
			if (auto* refr = ResolveRefrHandle(a_proj->shooterHandle)) {
				caster = refr->As<RE::Actor>();
			}
			for (auto& impact : a_proj->impacts) {
				if (impact.collidee == 0 || impact.collidee == a_proj->shooterHandle) {
					continue;
				}
				auto* hit = ResolveRefrHandle(impact.collidee);
				auto* victim = hit ? hit->As<RE::Actor>() : nullptr;
				if (!victim || victim->IsDead()) {
					continue;
				}
				const float shove = std::clamp(8.0f * it->second.knock, 1.0f, 28.0f);
				(void)Motion::Shove(caster, victim, shove);
				break;
			}
		}

		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[Ricochet] {:08X} bounced, {} left, {} cond, speedMult={} damage={} knock={}",
				id,
				it->second.left,
				it->second.cond,
				a_proj->speedMult,
				a_proj->damage,
				it->second.knock);
		}

		if (it->second.left == 0 && it->second.cond == 0) {
			g_side.erase(it);
		}
	}

	void Forget(RE::TESFormID a_id)
	{
		g_side.erase(a_id);
	}

	void Clear()
	{
		g_side.clear();
	}
}
