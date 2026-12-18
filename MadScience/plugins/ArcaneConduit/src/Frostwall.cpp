#include "Frostwall.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Havok.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "PlanetContext.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"

#include "RE/A/Actor.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiPoint.h"
#include "RE/N/NiTransform.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::Frostwall
{
	namespace
	{
		constexpr std::uint32_t kSlush = static_cast<std::uint32_t>(FLP::Emit::Material::Slush);
		constexpr std::uint32_t kIce = static_cast<std::uint32_t>(FLP::Emit::Material::Ice);

		struct Seed
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               vel;
			float                      radius{ 0.4f };  // metres
			float                      remaining{ 2.5f };
			float                      spawnZ{ 0.0f };
			std::uint32_t              mat{ kSlush };
			float                      power{ 1.0f };
		};

		struct Shard
		{
			RE::TESFormID caster{ 0 };
			RE::TESFormID spell{ 0 };
			RE::NiPoint3  pos;
			RE::NiPoint3  dir;
			float         speed{ 23.0f };  // m/s
			float         radius{ 0.26f };  // metres
			float         remaining{ 1.2f };
			float         damage{ 14.0f };
			std::uint32_t mat{ kSlush };
		};

		struct Wall
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               normal; // flat aim, unit
			RE::NiPoint3               right;  // unit
			float                      halfW{ 2.0f };  // metres
			float                      halfH{ 1.5f };
			float                      halfT{ 0.2f };
			float                      hp{ 220.0f };
			float                      hpMax{ 220.0f };
			float                      life{ 9.0f };
			float                      life0{ 9.0f };
			float                      tickAcc{ 0.0f };
			std::uint32_t              mat{ kSlush };
			float                      power{ 1.0f };
			float                      instability{ 0.0f };
			RE::TESFormID              meshRef{ 0 };
			std::uint32_t              loopSound{ 0 };
			std::unordered_set<RE::TESFormID> recentlyHit;
		};

		std::vector<Seed>  g_seeds;
		std::vector<Wall>  g_walls;
		std::vector<Shard> g_shards;
		RE::NiPoint3       g_lastImpact;
		bool               g_haveImpact{ false };
		bool               g_warnedCollider{ false };

		constexpr float kRadToDeg = 57.2957795f;

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
		}

		[[nodiscard]] std::uint32_t ActiveMat() noexcept
		{
			const auto mat = Construct::LastMaterial();
			if (mat == 0 || mat == 14) {
				return kSlush;
			}
			return mat;
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			static std::unordered_map<RE::TESFormID, RE::TESFormID> cache;
			if (!a_spell) {
				return 0;
			}
			const auto key = a_spell->GetFormID();
			if (const auto it = cache.find(key); it != cache.end()) {
				return it->second;
			}
			RE::TESFormID resolved = 0;
			for (const auto& form : Config::Get().Forms()) {
				if (form.hazardEditorID.empty()) {
					continue;
				}
				auto* candidate = SFCF::Forms::ByEditorID(form.spellEditorID);
				if (!candidate || candidate->GetFormID() != key) {
					continue;
				}
				if (auto* haz = SFCF::Forms::ByEditorID(form.hazardEditorID)) {
					resolved = haz->GetFormID();
				}
				break;
			}
			cache[key] = resolved;
			return resolved;
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += 0.29f;  // metres
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}

		[[nodiscard]] RE::NiPoint3 FlatNormal(const RE::NiPoint3& a_dir)
		{
			RE::NiPoint3 n{ a_dir.x, a_dir.y, 0.0f };
			if (n.Unitize() <= 0.0f) {
				return RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
			return n;
		}

		[[nodiscard]] RE::NiPoint3 RightOf(const RE::NiPoint3& a_normal)
		{
			RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
			auto         r = up.Cross(a_normal);
			if (r.Unitize() <= 0.0f) {
				return RE::NiPoint3{ 1.0f, 0.0f, 0.0f };
			}
			return r;
		}

		struct Closest
		{
			float distance{ 0.0f };
		};

		[[nodiscard]] Closest ClosestOnSegment(
			const RE::NiPoint3& a_point,
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_to)
		{
			const auto  span = a_to - a_from;
			const float lenSq = span.SqrLength();
			if (lenSq <= 0.0001f) {
				return { a_point.GetDistance(a_from) };
			}
			const float t = std::clamp((a_point - a_from).Dot(span) / lenSq, 0.0f, 1.0f);
			return { a_point.GetDistance(a_from + (span * t)) };
		}

		[[nodiscard]] bool InsideWall(const Wall& a_wall, const RE::NiPoint3& a_point)
		{
			const auto  d = a_point - a_wall.pos;
			const float alongN = d.Dot(a_wall.normal);
			const float alongR = d.Dot(a_wall.right);
			const float alongU = d.z;
			return std::abs(alongN) <= a_wall.halfT &&
			       std::abs(alongR) <= a_wall.halfW &&
			       alongU >= -0.29f &&
			       alongU <= (a_wall.halfH * 2.0f);
		}

		void ApplyPayloads(
			RE::Actor*                     a_caster,
			const std::vector<RE::TESFormID>& a_payloads,
			RE::TESFormID                  a_spell,
			RE::Actor*                     a_victim)
		{
			if (!a_caster || !a_victim || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (auto* spell = a_spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void FreezePulse(Wall& a_wall, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const float radius = PlanetContext::Range(cfg.FrostwallFreezeRadius());
			Audio::Play("shardball_react", a_wall.pos, false);
			VisualFx::OverlayBurst(a_wall.pos, a_wall.mat, 0.55f);
			MaterialFx::HitWorld(a_wall.pos, a_wall.mat, radius, 40.0f * a_wall.power);
			(void)FLP::Emit::SplashAt(
				a_wall.pos.x, a_wall.pos.y, a_wall.pos.z, a_wall.mat, 28u, 1.2f, 0.35f);

			const auto around = Targeting::ActorsNearPoint(
				a_caster, a_wall.pos, radius, cfg.FrostwallHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : around) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (!cfg.FrostwallHurtsCaster() && victim == a_caster) {
					continue;
				}
				MaterialFx::Soak(victim, a_wall.mat, cfg.FrostwallFreezeChill() * a_wall.power, true);
				(void)Havok::Lift(victim, 1.15f * a_wall.power);  // m/s
				if (victim->IsHostileToActor(a_caster)) {
					const float dmg = std::min(
						cfg.FrostwallFreezeDamage() * a_wall.power,
						cfg.FrostwallMaxDamage());
					MaterialFx::Wound(victim, dmg, a_wall.mat);
					ApplyPayloads(a_caster, a_wall.payloads, a_wall.spell, victim);
					Kinetics::Track(victim, a_caster);
				}
			}
		}

		void PaintWall(const Wall& a_wall)
		{
			const float life = 0.18f;
			const std::uint32_t count = 4u;
			for (std::int32_t i = -2; i <= 2; ++i) {
				const float t = static_cast<float>(i) / 2.0f;
				const auto  p = a_wall.pos + (a_wall.right * (t * a_wall.halfW)) +
				               RE::NiPoint3{ 0.0f, 0.0f, a_wall.halfH };
				(void)FLP::Emit::EmitAt(
					p.x, p.y, p.z,
					a_wall.normal.x, a_wall.normal.y, a_wall.normal.z,
					a_wall.mat, count, 0.85f, life);
				(void)FLP::Emit::EmitAt(
					p.x, p.y, p.z,
					-a_wall.normal.x, -a_wall.normal.y, -a_wall.normal.z,
					a_wall.mat, count, 0.85f, life);
			}
		}

		[[nodiscard]] float WallYawDegrees(const RE::NiPoint3& a_normal)
		{
			return std::atan2(a_normal.x, a_normal.y) * kRadToDeg;
		}

		[[nodiscard]] RE::NiAVObject* MeshRoot3D(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			const auto  lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}

		void MoveMesh(Wall& a_wall)
		{
			if (!a_wall.meshRef) {
				return;
			}
			auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_wall.meshRef);
			if (!ref) {
				return;
			}
			const auto mid = a_wall.pos + RE::NiPoint3{ 0.0f, 0.0f, a_wall.halfH };
			ref->data.location = mid;
			ref->data.angle = RE::NiPoint3{ 0.0f, 0.0f, std::atan2(a_wall.normal.x, a_wall.normal.y) };
			if (auto* root = MeshRoot3D(ref)) {
				if (auto* parent = root->parent) {
					RE::NiTransform world = root->world;
					world.translate = mid;
					root->local = parent->world.Inverse() * world;
				} else {
					root->local.translate = mid;
				}
				root->world.translate = mid;
				ref->Set3DUpdateFlag(1u);
			}
			ref->SetScale(a_wall.power);
			(void)VmBridge::PoseBarrier(ref, mid, WallYawDegrees(a_wall.normal), a_wall.power);
		}

		void PlaceCollider(RE::Actor* a_caster)
		{
			if (!a_caster) {
				return;
			}
			const auto& id = Config::Get().FrostwallCollisionObject();
			if (id.empty()) {
				return;
			}
			auto* form = SFCF::Forms::ByEditorID(id);
			if (!form) {
				if (!g_warnedCollider) {
					g_warnedCollider = true;
					REX::WARN(
						"[Frostwall] '{}' not found — PlaceAtMe STAT with box collision "
						"(STATIC layer, no rigidbody). Soft OBB + impulse until the form exists.",
						id);
				}
				return;
			}
			(void)VmBridge::PlaceBarrier(form->GetFormID(), a_caster);
		}

		void EndWallMesh(Wall& a_wall)
		{
			Audio::Release(a_wall.loopSound);
			a_wall.loopSound = 0;
			if (a_wall.meshRef) {
				if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_wall.meshRef)) {
					(void)VmBridge::DeleteConstruct(ref);
				}
				a_wall.meshRef = 0;
			}
		}

		void SpawnShards(Wall& a_wall, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const float frac = std::clamp(a_wall.hp / std::max(1.0f, a_wall.hpMax), 0.15f, 1.0f);
			const std::uint32_t lo = cfg.FrostwallShardMin();
			const std::uint32_t hi = std::max(lo, cfg.FrostwallShardMax());
			const std::uint32_t n = lo + (hi > lo ? (static_cast<std::uint32_t>(
				frac * static_cast<float>(hi - lo))) : 0u);
			const float baseDmg = cfg.FrostwallShardDamage() * frac * a_wall.power;
			const auto  origin = a_wall.pos + RE::NiPoint3{ 0.0f, 0.0f, a_wall.halfH };

			Audio::Play("shardball_shatter", origin, false);
			VisualFx::OverlayBurst(origin, a_wall.mat, 0.85f);
			MaterialFx::AfterBreak(a_caster, origin, a_wall.mat, 80.0f * a_wall.power, a_wall.instability);

			for (std::uint32_t i = 0; i < n; ++i) {
				const float ang = (static_cast<float>(i) / static_cast<float>(std::max(1u, n))) *
				                  6.2831853f;
				const float spread = 0.35f;
				RE::NiPoint3 dir =
					(a_wall.normal * std::cos(ang) * 0.55f) +
					(a_wall.right * std::sin(ang)) +
					RE::NiPoint3{ 0.0f, 0.0f, 0.25f + (spread * (static_cast<float>(i % 3) * 0.15f)) };
				if (dir.Unitize() <= 0.0f) {
					dir = a_wall.normal;
				}
				Shard s;
				s.caster = a_wall.caster;
				s.spell = a_wall.spell;
				s.pos = origin + (dir * 0.34f);  // metres
				s.dir = dir;
				s.speed = PlanetContext::Range(cfg.FrostwallShardSpeed());
				s.radius = cfg.FrostwallShardRadius();
				s.remaining = cfg.FrostwallShardLife();
				s.damage = std::min(baseDmg, cfg.FrostwallMaxDamage());
				s.mat = a_wall.mat;
				g_shards.push_back(std::move(s));
			}
		}

		void ShatterWall(Wall& a_wall, RE::Actor* a_caster)
		{
			SpawnShards(a_wall, a_caster);
			EndWallMesh(a_wall);
			Triggers::ReportImpact();
		}

		void FabricateWall(Seed& a_seed, RE::Actor* a_caster, const RE::NiPoint3& a_at)
		{
			const auto& cfg = Config::Get();
			while (g_walls.size() >= cfg.FrostwallMaxLive()) {
				auto& oldest = g_walls.front();
				auto* owner = oldest.caster ?
					RE::TESForm::LookupByID<RE::Actor>(oldest.caster) :
					nullptr;
				ShatterWall(oldest, owner);
				g_walls.erase(g_walls.begin());
			}

			auto aim = a_seed.vel;
			if (aim.Unitize() <= 0.0f) {
				aim = AimFrom(a_caster, a_at);
			}
			const auto normal = FlatNormal(aim);
			const float power = std::clamp(a_seed.power, 0.35f, 2.0f);
			const float width = cfg.FrostwallWidth() * power;
			const float height = cfg.FrostwallHeight() * power;
			const float thick = cfg.FrostwallThickness();

			Wall w;
			w.caster = a_seed.caster;
			w.spell = a_seed.spell;
			w.payloads = a_seed.payloads;
			w.pos = a_at;
			w.pos.z = a_at.z;
			w.normal = normal;
			w.right = RightOf(normal);
			w.halfW = width * 0.5f;
			w.halfH = height * 0.5f;
			w.halfT = std::max(0.11f, thick * 0.5f);  // metres
			w.hpMax = cfg.FrostwallHpBase() + (cfg.FrostwallHpPerThickness() * thick);  // thick is metres
			w.hp = w.hpMax;
			w.life = cfg.FrostwallDuration();
			w.life0 = w.life;
			w.mat = a_seed.mat ? a_seed.mat : ActiveMat();
			w.power = power;
			w.instability = Overheat::Fraction();

			Remember(w.pos);
			Audio::Play("shardball_spawn", w.pos, false);
			w.loopSound = Audio::Play("burgeoning_loop", w.pos, true);

			if (auto* spell = a_seed.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_seed.spell) :
					nullptr) {
				if (const auto hazard = HazardFor(spell)) {
					(void)VmBridge::PlaceTrackedHazardAt(hazard, a_caster, w.pos);
				}
			}

			g_walls.push_back(std::move(w));
			auto& live = g_walls.back();
			FreezePulse(live, a_caster);
			PaintWall(live);
			PlaceCollider(a_caster);

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Frostwall] fabricate mat={} hp={:.0f} w={:.2f}m h={:.2f}m life={:.1f}",
					live.mat,
					live.hpMax,
					live.halfW * 2.0f,
					live.halfH * 2.0f,
					live.life);
			}
		}

		void TickSeed(Seed& a_seed, float a_seconds)
		{
			auto* caster = a_seed.caster ? RE::TESForm::LookupByID<RE::Actor>(a_seed.caster) : nullptr;
			if (!caster) {
				a_seed.remaining = 0.0f;
				return;
			}
			const auto& cfg = Config::Get();
			const float g = cfg.FrostwallGravity();
			a_seed.vel.z -= g * a_seconds;
			const auto  from = a_seed.pos;
			const float speed = a_seed.vel.Length();
			a_seed.pos = a_seed.pos + (a_seed.vel * a_seconds);
			a_seed.remaining -= a_seconds;

			RE::NiPoint3 trailDir = a_seed.vel;
			if (trailDir.Unitize() > 0.0f) {
				VisualFx::Trail(from, trailDir, a_seed.mat);
				VisualFx::Overlay(from, trailDir, a_seed.mat, 3u, 1.2f, 0.10f);
			}

			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				a_seed.pos,
				std::max(a_seed.radius * 4.0f, speed * a_seconds + a_seed.radius),
				cfg.FrostwallHurtsCaster() ? nullptr : caster);
			for (auto* actor : nearby) {
				if (!actor || actor->IsDead()) {
					continue;
				}
				const auto hit = ClosestOnSegment(actor->GetPosition(), from, a_seed.pos);
				if (hit.distance > a_seed.radius + 0.57f) {  // metres
					continue;
				}
				auto at = actor->GetPosition();
				at.z -= 0.14f;
				FabricateWall(a_seed, caster, at);
				a_seed.remaining = 0.0f;
				return;
			}

			const float drop = Config::Get().FrostwallGroundDrop();
			if (a_seed.pos.z <= a_seed.spawnZ - drop || a_seed.remaining <= 0.0f) {
				auto at = a_seed.pos;
				if (a_seed.pos.z <= a_seed.spawnZ - drop) {
					at.z = a_seed.spawnZ - drop + 0.09f;
				}
				FabricateWall(a_seed, caster, at);
				a_seed.remaining = 0.0f;
			}
		}

		void TickWall(Wall& a_wall, float a_seconds)
		{
			auto* caster = a_wall.caster ? RE::TESForm::LookupByID<RE::Actor>(a_wall.caster) : nullptr;
			const auto& cfg = Config::Get();
			a_wall.life -= a_seconds;
			a_wall.tickAcc += a_seconds;
			a_wall.recentlyHit.clear();
			MoveMesh(a_wall);
			Audio::Move(a_wall.loopSound, a_wall.pos + RE::NiPoint3{ 0.0f, 0.0f, a_wall.halfH });

			if (a_wall.tickAcc >= cfg.FrostwallContactInterval()) {
				a_wall.tickAcc = 0.0f;
				PaintWall(a_wall);
				const float reach = a_wall.halfW + a_wall.halfT + 1.15f;  // metres
				const auto around = Targeting::ActorsNearPoint(
					caster ? caster : nullptr,
					a_wall.pos + RE::NiPoint3{ 0.0f, 0.0f, a_wall.halfH },
					reach,
					cfg.FrostwallHurtsCaster() ? nullptr : caster);
				for (auto* victim : around) {
					if (!victim || victim->IsDead() || !InsideWall(a_wall, victim->GetPosition())) {
						continue;
					}
					const auto id = victim->GetFormID();
					if (a_wall.recentlyHit.contains(id)) {
						continue;
					}
					a_wall.recentlyHit.insert(id);
					MaterialFx::Soak(victim, a_wall.mat, cfg.FrostwallContactChill(), false);
					auto away = victim->GetPosition() - a_wall.pos;
					const float side = away.Dot(a_wall.normal);
					RE::NiPoint3 push = a_wall.normal * (side >= 0.0f ? 1.0f : -1.0f);
					const float speed = cfg.FrostwallContactShove();
					if (!Havok::Impulse(victim, push * speed, true) && caster) {
						(void)Havok::Shove(caster, victim, cfg.FrostwallContactShove() * 8.0f, true);
					}
					a_wall.hp -= cfg.FrostwallContactHpDrain();
					if (caster && victim->IsHostileToActor(caster)) {
						MaterialFx::Wound(victim, cfg.FrostwallContactDamage() * a_wall.power, a_wall.mat);
						Kinetics::Track(victim, caster);
					}
				}
			}

			// Instability accelerates collapse.
			if (a_wall.instability > 0.75f) {
				a_wall.hp -= a_seconds * (18.0f + a_wall.instability * 40.0f);
			}
			if (a_wall.life <= 0.0f) {
				a_wall.hp = 0.0f;
			}
		}

		void TickShard(Shard& a_shard, float a_seconds)
		{
			auto* caster = a_shard.caster ? RE::TESForm::LookupByID<RE::Actor>(a_shard.caster) : nullptr;
			if (!caster) {
				a_shard.remaining = 0.0f;
				return;
			}
			const auto& cfg = Config::Get();
			const auto  from = a_shard.pos;
			const float step = a_shard.speed * a_seconds;
			a_shard.pos = a_shard.pos + (a_shard.dir * step);
			a_shard.remaining -= a_seconds;
			VisualFx::Trail(from, a_shard.dir, a_shard.mat);
			VisualFx::Overlay(from, a_shard.dir, a_shard.mat, 2u, 1.5f, 0.08f);

			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				a_shard.pos,
				std::max(a_shard.radius * 4.0f, step + a_shard.radius),
				cfg.FrostwallHurtsCaster() ? nullptr : caster);
			for (auto* actor : nearby) {
				if (!actor || actor->IsDead() || !actor->IsHostileToActor(caster)) {
					continue;
				}
				const auto hit = ClosestOnSegment(actor->GetPosition(), from, a_shard.pos);
				if (hit.distance > a_shard.radius + 0.51f) {  // metres
					continue;
				}
				MaterialFx::Wound(actor, a_shard.damage, a_shard.mat);
				MaterialFx::Soak(actor, a_shard.mat, cfg.FrostwallShardChill(), true);
				Kinetics::Track(actor, caster);
				(void)Havok::Shove(caster, actor, cfg.FrostwallShardShove(), true);
				VisualFx::OverlayBurst(actor->GetPosition(), a_shard.mat, 0.28f);
				Audio::Play("shardball_shard", actor->GetPosition(), false);
				a_shard.remaining = 0.0f;
				return;
			}
		}
	}

	void BindMesh(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		for (auto it = g_walls.rbegin(); it != g_walls.rend(); ++it) {
			if (it->meshRef != 0) {
				continue;
			}
			it->meshRef = a_ref->GetFormID();
			MoveMesh(*it);
			if (Config::Get().Verbose()) {
				REX::DEBUG("[Frostwall] bound wall mesh {:08X}.", it->meshRef);
			}
			return;
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		const RE::NiPoint3*                a_origin)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.FrostwallEnabled()) {
			return false;
		}

		const std::uint32_t want = std::max(1u, a_projectiles);
		if (g_seeds.size() + g_walls.size() + want > cfg.FrostwallMaxLive() + cfg.FrostwallMaxSeeds()) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Frostwall] capacity full; cast refused.");
			}
			return false;
		}

		// Instant fabricate when a trigger hands an impact point.
		if (a_origin) {
			Seed seed;
			seed.caster = a_caster->GetFormID();
			seed.spell = a_spell->GetFormID();
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						seed.payloads.push_back(payload->GetFormID());
					}
				}
			}
			seed.pos = *a_origin;
			seed.vel = AimFrom(a_caster, *a_origin);
			seed.mat = ActiveMat();
			seed.power = 1.0f + (Construct::LastCost() / std::max(1.0f, cfg.FrostwallChargeRef()));
			seed.power = std::clamp(seed.power, 0.5f, 1.8f);
			FabricateWall(seed, a_caster, *a_origin);
			return true;
		}

		RE::NiPoint3 origin = a_caster->GetPosition();
		origin.z += cfg.FrostwallLaunchHeight();
		origin = Muzzle::From(a_caster, origin);
		RE::NiPoint3 hit;
		if (Triggers::LastHit(hit)) {
			// Prefer recent hit as aim assist without skipping flight.
			(void)hit;
		}
		const auto aim = AimFrom(a_caster, origin);
		const float speed = PlanetContext::Range(cfg.FrostwallSeedSpeed());

		for (std::uint32_t i = 0; i < want; ++i) {
			Seed seed;
			seed.caster = a_caster->GetFormID();
			seed.spell = a_spell->GetFormID();
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						seed.payloads.push_back(payload->GetFormID());
					}
				}
			}
			seed.pos = origin;
			seed.vel = aim * speed;
			if (want > 1) {
				const float spread = 0.08f * static_cast<float>(i) -
				                     0.04f * static_cast<float>(want - 1);
				seed.vel.x += spread * speed;
				seed.vel.y -= spread * 0.5f * speed;
			}
			seed.radius = cfg.FrostwallSeedRadius();
			seed.remaining = cfg.FrostwallSeedLife();
			seed.spawnZ = origin.z;
			seed.mat = ActiveMat();
			seed.power = 1.0f + (Construct::LastCost() / std::max(1.0f, cfg.FrostwallChargeRef()));
			seed.power = std::clamp(seed.power, 0.5f, 1.8f);
			g_seeds.push_back(std::move(seed));
		}

		Construct::Spawn(a_caster, cfg.FrostwallSeedLife());
		Audio::Play("shardball_spawn", origin, false);
		if (cfg.Verbose()) {
			REX::DEBUG("[Frostwall] lobbed {} seed(s) mat={}.", want, ActiveMat());
		}
		return true;
	}

	bool LastImpact(RE::NiPoint3& a_out)
	{
		if (!g_haveImpact) {
			return false;
		}
		a_out = g_lastImpact;
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		for (auto& seed : g_seeds) {
			TickSeed(seed, a_seconds);
		}
		g_seeds.erase(
			std::remove_if(g_seeds.begin(), g_seeds.end(), [](const Seed& s) {
				return s.remaining <= 0.0f;
			}),
			g_seeds.end());

		for (auto it = g_walls.begin(); it != g_walls.end();) {
			TickWall(*it, a_seconds);
			if (it->hp <= 0.0f) {
				auto* caster = it->caster ?
					RE::TESForm::LookupByID<RE::Actor>(it->caster) :
					nullptr;
				ShatterWall(*it, caster);
				it = g_walls.erase(it);
				continue;
			}
			++it;
		}

		for (auto& shard : g_shards) {
			TickShard(shard, a_seconds);
		}
		g_shards.erase(
			std::remove_if(g_shards.begin(), g_shards.end(), [](const Shard& s) {
				return s.remaining <= 0.0f;
			}),
			g_shards.end());
	}

	std::size_t Count()
	{
		return g_seeds.size() + g_walls.size() + g_shards.size();
	}

	void Clear()
	{
		for (auto& wall : g_walls) {
			EndWallMesh(wall);
		}
		g_seeds.clear();
		g_walls.clear();
		g_shards.clear();
		g_haveImpact = false;
	}

	void Collapse()
	{
		for (auto& wall : g_walls) {
			auto* caster = wall.caster ?
				RE::TESForm::LookupByID<RE::Actor>(wall.caster) :
				nullptr;
			ShatterWall(wall, caster);
		}
		g_seeds.clear();
		g_walls.clear();
		g_shards.clear();
		g_haveImpact = false;
	}
}
