#include "Groundburst.h"

#include "Audio.h"
#include "ClusterBomb.h"
#include "Config.h"
#include "Construct.h"
#include "EnergyLeach.h"
#include "Essence.h"
#include "Hydra.h"
#include "Kinetics.h"
#include "Liquid.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "Overheat.h"
#include "Parts.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "Wildmagic.h"

#include "RE/A/Actor.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/C/CollisionLayers.h"
#include "RE/N/NiPoint.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace ARC::Groundburst
{
	namespace
	{
		int           g_depth{ 0 };
		int           g_tagDepth{ 0 };
		bool          g_inited{ false };
		bool          g_armed{ false };
		float         g_lockLeft{ 0.0f };

		std::unordered_set<RE::TESFormID> g_live;

		struct Puddle
		{
			RE::NiPoint3  pos{};
			float         radius{ 3.5f };  // metres
			float         remaining{ 4.0f };
			std::uint32_t material{ 14 };
		};
		std::vector<Puddle> g_puddles;

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().GroundburstEnabled();
		}

		[[nodiscard]] float ClampMetres(float a_metres)
		{
			return std::clamp(a_metres, 0.50f, 12.0f);
		}

		[[nodiscard]] float BaseRadius()
		{
			const float fatten = std::sqrt(1.0f + static_cast<float>(Parts::Get().extraPellets));
			return ClampMetres(Config::Get().GroundburstRadius()) * fatten;
		}

		[[nodiscard]] bool ExponentialFalloff()
		{
			const auto& mode = Config::Get().GroundburstFalloff();
			return mode == "exponential" || mode == "exp";
		}

		[[nodiscard]] float FalloffAt(float a_dist, float a_radius)
		{
			if (a_radius <= 0.015f) {  // metres
				return 1.0f;
			}
			if (ExponentialFalloff()) {
				return std::clamp(std::exp(-a_dist / (a_radius * 0.45f)), 0.0f, 1.0f);
			}
			return std::clamp(1.0f - (a_dist / a_radius), 0.0f, 1.0f);
		}

		[[nodiscard]] bool HostileTo(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor || a_actor == a_caster) {
				return false;
			}
			return a_actor->IsHostileToActor(a_caster);
		}

		[[nodiscard]] bool MayAffect(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor) {
				return false;
			}
			if (a_actor == a_caster) {
				return Config::Get().GroundburstHurtsCaster();
			}
			if (HostileTo(a_caster, a_actor)) {
				return true;
			}
			return Config::Get().GroundburstRiskMode();
		}

		[[nodiscard]] bool TerrainLayer(RE::COL_LAYER a_layer)
		{
			using L = RE::COL_LAYER;
			return a_layer == L::kStatic ||
				a_layer == L::kAnimStatic ||
				a_layer == L::kTrees ||
				a_layer == L::kProps ||
				a_layer == L::kTerrain ||
				a_layer == L::kGround ||
				a_layer == L::kTransparentWall ||
				a_layer == L::kInvisibleWall ||
				a_layer == L::kWater;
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

		void SeedResidue(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			std::uint32_t       a_mat,
			float               a_radius)
		{
			const float life = std::clamp(Config::Get().GroundburstResidueSeconds(), 3.0f, 6.0f);
			const auto  cap = std::max<std::size_t>(1, Config::Get().GroundburstMaxLive());
			while (g_puddles.size() >= cap) {
				g_puddles.erase(g_puddles.begin());
			}
			Puddle puddle;
			puddle.pos = a_pos;
			puddle.radius = a_radius;
			puddle.remaining = life;
			puddle.material = a_mat ? a_mat : Construct::LastMaterial();
			g_puddles.push_back(puddle);
			SurfaceFlow::Seed(a_caster, a_pos, puddle.material, 0.85f);
			Liquid::Stir(a_pos, a_radius * 0.55f, { 0.0f, 0.0f, 0.69f }, 90.0f);  // m/s
		}

		void BurstAt(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			float               a_energy,
			std::uint32_t       a_mat,
			float               a_radius,
			float               a_frac,
			bool                a_parasitic)
		{
			if (!a_caster || a_energy <= 0.05f || a_radius <= 0.11f) {
				return;
			}

			const float mul = std::clamp(Config::Get().GroundburstDamageMul(), 0.25f, 2.50f);
			const float raw = a_energy * Config::Get().ChainEnergyToDamage() * mul * a_frac;
			if (raw <= 0.05f) {
				return;
			}

			Triggers::RememberHit(a_pos);
			VisualFx::OverlayBurst(a_pos, a_mat, 0.55f + a_frac * 0.40f);
			Audio::Play("field_burst", a_pos, false);
			MaterialFx::HitWorld(a_pos, a_mat, a_radius, a_energy * a_frac);
			MaterialFx::AfterBreak(a_caster, a_pos, a_mat, a_energy * a_frac, Overheat::Fraction());
			MaterialFx::ArcChain(a_caster, a_pos, a_mat, a_energy * a_frac * 0.45f);
			MaterialFx::EmitDebris(a_pos, a_mat, 0.55f + a_frac * 0.35f);
			Liquid::Stir(a_pos, a_radius * 0.70f, { 0.0f, 0.0f, 1.3f }, 140.0f * a_frac);  // m/s

			const auto nearby = Targeting::ActorsNearPoint(
				static_cast<RE::TESObjectREFR*>(a_caster),
				a_pos,
				a_radius,
				Config::Get().GroundburstHurtsCaster() ? nullptr : a_caster);

			float siphoned = 0.0f;
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead() || !MayAffect(a_caster, victim)) {
					continue;
				}
				const float dist = victim->GetPosition().GetDistance(a_pos);
				const float fall = FalloffAt(dist, a_radius);
				const float hit = raw * fall;
				if (hit <= 0.05f) {
					continue;
				}
				Kinetics::ApplyDamage(victim, hit);
				MaterialFx::Wound(victim, hit, a_mat);
				const float shove = 18.0f * fall * a_frac * MaterialFx::ShoveMul(a_mat);
				(void)Motion::Shove(a_caster, victim, shove);
				if (a_parasitic) {
					siphoned += hit * 0.08f;
				}
			}

			if (a_parasitic && siphoned > 0.05f) {
				Essence::RefillActive(a_caster, siphoned);
			}
		}

		[[nodiscard]] int SatelliteCount()
		{
			if (!Hydra::Active() && !ClusterBomb::Active()) {
				return 0;
			}
			const float heat = Overheat::Fraction();
			int         n = 2 + static_cast<int>(heat * 2.0f + 0.5f);
			return std::clamp(n, 2, 4);
		}

		[[nodiscard]] float JitterRadius(float a_radius)
		{
			if (!Wildmagic::Active()) {
				return a_radius;
			}
			const float jitter = 0.12f + Overheat::Fraction() * 0.18f;
			const float spin = std::fmod(a_radius * 0.91f + Overheat::Fraction() * 7.1f, 1.0f);
			const float signedJitter = (spin * 2.0f - 1.0f) * jitter;
			return std::max(0.57f, a_radius * (1.0f + signedJitter));  // metres
		}
	}

	void Init()
	{
		g_inited = true;
		(void)g_inited;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		if (g_lockLeft > 0.0f) {
			g_lockLeft = std::max(0.0f, g_lockLeft - a_seconds);
		}
		for (auto it = g_puddles.begin(); it != g_puddles.end();) {
			it->remaining -= a_seconds;
			if (it->remaining <= 0.0f) {
				it = g_puddles.erase(it);
			} else {
				Liquid::Stir(it->pos, it->radius * 0.40f, { 0.086f, -0.057f, 0.17f }, 22.0f);  // m/s
				++it;
			}
		}
	}

	bool SpellHasGroundburst(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kGroundburstKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasGroundburst(spell)) {
					_tag = true;
					break;
				}
			}
		}
		++g_depth;
		if (_tag) {
			++g_tagDepth;
			g_armed = true;
		} else if (g_tagDepth == 0) {
			g_armed = false;
		}
	}

	CastScope::~CastScope()
	{
		if (_tag && g_tagDepth > 0) {
			--g_tagDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_tagDepth > 0;
	}

	bool Armed()
	{
		return Enabled() && g_armed;
	}

	bool Live()
	{
		return Active() || Armed();
	}

	float ExtraInstability()
	{
		if (!Live()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().GroundburstInstabilityGain());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasGroundburst(spell)) {
				return std::max(0.0f, Config::Get().GroundburstInstabilityGain());
			}
		}
		return 0.0f;
	}

	void Attach(RE::TESFormID a_id)
	{
		if (a_id) {
			g_live.insert(a_id);
		}
	}

	bool Has(RE::TESFormID a_id)
	{
		return a_id && g_live.contains(a_id);
	}

	bool ImpactIsTerrain(RE::Projectile* a_proj)
	{
		if (!a_proj) {
			return false;
		}
		for (auto& impact : a_proj->impacts) {
			auto* refr = ResolveRefrHandle(impact.collidee);
			if (refr && refr->As<RE::Actor>()) {
				return false;
			}
		}
		for (auto& impact : a_proj->impacts) {
			if (TerrainLayer(impact.collisionLayer.get())) {
				return true;
			}
			auto* refr = ResolveRefrHandle(impact.collidee);
			if (!refr && impact.normal.z > 0.35f) {
				return true;
			}
			if (refr && !refr->As<RE::Actor>() && impact.normal.z > 0.35f) {
				return true;
			}
		}
		return false;
	}

	// A pierce can precede the first terrain contact. Check the individual
	// unprocessed contact and use the missile's material and tuning.
	bool RecordContact(RE::Actor* caster, RE::Projectile* proj, std::uint32_t material, float extent, float energyScale)
	{
		if (!caster || !proj || !Enabled()) return false;
		const auto& cfg = Config::Get();
		for (const auto& hit : proj->impacts) {
			if (hit.processed || (hit.collidee && hit.collidee==proj->shooterHandle)) continue;
			auto* ref = ResolveRefrHandle(hit.collidee);
			if (ref && ref->As<RE::Actor>()) continue;
			if (!TerrainLayer(hit.collisionLayer.get()) && !(hit.normal.z>.35f)) continue;
			const auto point=hit.location.position;
			if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) continue;
			const float radius=ClampMetres(cfg.GroundburstRadius()*extent);
			const float energy=std::clamp(proj->damage,18.f,80.f)*energyScale/std::max(1e-6f,cfg.ChainEnergyToDamage());
			BurstAt(caster,point,energy,material,radius,1.f,false);
			SeedResidue(caster,point,material,radius);
			return true;
		}
		return false;
	}

	bool TryBurst(
		RE::Actor*               a_caster,
		const RE::NiPoint3&      a_pos,
		Construct::Charge*       a_charge,
		float                    a_energy,
		bool                     a_terrain)
	{
		if (!Enabled() || !a_terrain) {
			return false;
		}
		if (!Live() && !(a_charge && a_charge->groundburst)) {
			return false;
		}
		if (!a_caster) {
			a_caster = Essence::PlayerActor();
		}
		if (!a_caster || a_energy <= 0.05f || g_lockLeft > 0.0f) {
			return false;
		}

		float radius = JitterRadius(BaseRadius());
		if (Overheat::Searing()) {
			radius *= 1.50f;
		}

		const auto mat = (a_charge && a_charge->material) ?
			a_charge->material :
			Construct::LastMaterial();
		const bool parasitic =
			EnergyLeach::Live() || (a_charge && a_charge->energyLeach);

		BurstAt(a_caster, a_pos, a_energy, mat, radius, 1.0f, parasitic);

		const int sats = SatelliteCount();
		if (sats > 0) {
			const float slice = 0.40f / static_cast<float>(sats);
			for (int i = 0; i < sats; ++i) {
				const float ang = (6.2831853f * static_cast<float>(i)) / static_cast<float>(sats);
				RE::NiPoint3 off = a_pos;
				off.x += std::cos(ang) * radius * 0.45f;
				off.y += std::sin(ang) * radius * 0.45f;
				BurstAt(a_caster, off, a_energy, mat, radius * 0.55f, slice, parasitic);
			}
		}

		SeedResidue(a_caster, a_pos, mat, radius);
		(void)Overheat::Add(std::max(2.0f, a_energy * 0.004f), 1.0f, false);
		g_lockLeft = 0.08f;
		if (a_charge) {
			a_charge->arcane = 0.0f;
			a_charge->potential = 0.0f;
			a_charge->groundburst = false;
		}
		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[Groundburst] terrain dump r={:.2f}m E={:.0f} sat={} nova={}",
				radius,
				a_energy,
				sats,
				Overheat::Searing() ? 1 : 0);
		}
		return true;
	}

	bool OnProjectileImpact(
		RE::TESFormID   a_id,
		RE::Actor*      a_caster,
		RE::Projectile* a_proj)
	{
		if (!Enabled() || (!Has(a_id) && !Live()) || !a_proj) {
			return false;
		}
		if (!ImpactIsTerrain(a_proj)) {
			return false;
		}
		auto dir = a_proj->velocity;
		float speed = dir.Unitize();
		if (speed <= 0.0f) {
			dir = a_proj->movementDirection;
			speed = dir.Unitize();
		}
		const float kinetic = 0.5f * 8.0f * speed * speed;
		const float toDmg = std::max(1e-6f, Config::Get().ChainEnergyToDamage());
		const float energy = std::max(kinetic, a_proj->damage / toDmg);
		Construct::Charge charge;
		charge.groundburst = true;
		charge.material = Construct::LastMaterial();
		charge.energyLeach = EnergyLeach::Live();
		charge.wild = Wildmagic::Active();
		charge.hydra = Hydra::Active();
		charge.clusterBomb = ClusterBomb::Active();
		if (!TryBurst(a_caster, a_proj->GetPosition(), &charge, energy, true)) {
			return false;
		}
		(void)a_proj->TurnOff(a_caster, true);
		if (a_id) {
			g_live.erase(a_id);
		}
		return true;
	}

	void Clear()
	{
		g_live.clear();
		g_puddles.clear();
		g_armed = false;
		g_tagDepth = 0;
		g_depth = 0;
		g_lockLeft = 0.0f;
	}
}
