#include "MagitechShell.h"
#include "WeaponPosePass.h"
#include "RE/P/PlayerCamera.h"
#include "RE/N/NiUpdateData.h"
#include "ChainSpan.h"
#include "ChainMoves.h"
#include "AdaptiveWhip.h"
#include "RE/T/TESObjectCELL.h"
#include "AstralRuntime.h"
#include "WeaveGrowth.h"
#include "PassiveStats.h"
#include "Motion.h"
#include <random>
#include "LiveProjectile.h"
#include "../../CreatureMount/src/Emitter.h"
#include "KnifeInventory.h"
#include "BoltThermalCore.h"
#include "BoltGravity.h"
#include "Air.h"
#include "Gravity.h"
#include "Arc7Motion.h"
#include "WeaponRunes.h"
#include "Arc7Shots.h"
#include "Arc7Fuse.h"
#include "Util/WorldGate.h"
#include "RE/T/TESObjectWEAP.h"
#include "RE/B/BGSProjectile.h"
#include "../../CombatShields/Hitscan.h"
#include "../../CombatShields/ReturnEnergy.h"
#include <cstring>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "Arc7Crystal.h"
#include "Brewing.h"
#include "MaterialHeat.h"
#include "MaterialCatalog.h"
#include "KineticDelivery.h"
#include "ProjectileModifiers.h"
#include "ModifierImpact.h"
#include "Repair.h"
#include "Cloak.h"
#include "Ward.h"
#include "Host.h"
#include "ArcPath.h"
#include "WeaveMesh.h"
#include "NativeCast.h"
#include "Field.h"
#include "Imbue.h"
#include "Boost.h"
#include "SlowTime.h"
#include "Liquid.h"
#include "PlanetContext.h"
#include "FusionLook.h"
#include "ChargeMode.h"
#include "ConduitClone.h"
#include "Muzzle.h"
#include "MouthInput.h"
#include "SpellForms.h"
#include "SpellCraft.h"
#include "VoidMagic.h"
#include "ImportedSpellRuntime.h"
#include "DimRift.h"
#include "Hydro.h"
#include "Portal.h"
#include "RatSwarm.h"
#include "Telekinesis.h"
#include "Horror.h"
#include "Wave.h"
#include "Device.h"
#include "DeviceDelivery.h"
#include "Sway.h"
#include "FieldImpact.h"
#include "Angel.h"
#include "AngelDelivery.h"
#include "HostOfChains.h"
#include "CatchProjectile.h"
#include "BurgeoningGrowth.h"
#include "Flora.h"
#include "Amalgam.h"
#include "MaterialFx.h"
#include "Audio.h"
#include "ImpactUnitRuntime.h"
#include "WorldRay.h"
#include "SpellArt.h"
#include "Triggers.h"
#include <memory>

#include "ChargedRunes.h"
#include "HollowBurst.h"
#include "Casters.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Piercing.h"
#include "Forking.h"
#include "Splitter.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Kinetics.h"
#include "Storm.h"
#include "MiniTwister.h"
#include "MagneticTwister.h"
#include "ShadowVortex.h"
#include "Groundburst.h"
#include "VineOrb.h"
#include "Shadowphase.h"
#include "Seeking.h"
#include "Spirally.h"
#include "LobbingGrenade.h"
#include "Chamber.h"
#include "WarpStrike.h"
#include "Havok.h"

#include "Config.h"
#include "Construct.h"
#include "Parts.h"
#include "DualCast.h"
#include "Essence.h"
#include "NonLethal.h"
#include "ChainTether.h"
#include "Flail.h"
#include "Tether.h"
#include <nlohmann/json.hpp>
#include "ElectricCharge.h"
#include "ElectricOrb.h"
#include "ReflectEnergy.h"
#include "Rad.h"
#include "Ricochet.h"
#include "SpellGrid.h"
#include "Spells.h"
#include "Targeting.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "Shrinkwarp.h"
#include "MagiTechRuntime.h"
#include "MorphDrive.h"
#include "SegmentRegistry.h"
#include "ChainDynamics.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiNode.h"

#include "Util/EditorIDIndex.h"
#include "ProjectileHooks.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/RefrSidecar.h"
#include "Util/SigScan.h"
#include "Util/TickProfile.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/B/BGSCollisionLayer.h"
#include "RE/B/BGSMaterialType.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/C/CollisionLayers.h"
#include "RE/E/EffectSetting.h"
#include "RE/F/FormTypes.h"
#include "RE/IDs_VTABLE.h"
#include "RE/M/MagicItem.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESAmmo.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/N/NiPoint.h"

#include "REL/Relocation.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <optional>
#include <span>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::LiveProjectile
{
	namespace
	{
		// Projectile::InitializeImpl / ProcessImpacts, counting from the start
		// of the primary vtable. TESObjectREFR's virtuals end at 0x12F and
		// 1.16.244 calls the float update at +0x9D0, bool impact at +0x9D8
        // and one-argument init at +0xAA8. +0xAA0 writes to an output pointer.
        // Leave update to EchoIntercept and never hook the output helper.
		// IsGrenadeProjectile is the bounce gate grenades already use.
		constexpr std::size_t kIsGrenadeProjectileIndex = ProjectileHooks::grenade;
		constexpr std::size_t kInitializeImplIndex = ProjectileHooks::init;
		constexpr std::size_t kProcessImpactsIndex = ProjectileHooks::impacts;

		// Sidecars for in-flight shots. FormIDs recycle, so the list is bounded
		// and the oldest entry is dropped when a new one arrives.
		constexpr std::size_t kMaxLive = 64;

		using InitFn = void (*)(RE::Projectile*);
		using ImpactsFn = bool (*)(RE::Projectile*);
		using GrenadeFn = bool (*)(RE::Projectile*);

		struct Originals
		{
			InitFn    init{ nullptr };
			ImpactsFn impacts{ nullptr };
			GrenadeFn grenade{ nullptr };
		};

		struct Queued
		{
			ShotPatchDef  spec;
			std::uint32_t left{ 0 };
		};

		struct Grow
		{
			float        startScale{ 1.0f };
			float        fullScale{ 1.0f };
			float        growDistance{ 220.0f };
			float        lifeScale{ 1.0f };     // 1 = no lifetime swell
			float        lifeSeconds{ 0.0f };   // form body lifetime for swell
			float        age{ 0.0f };
			float        speed{ 0.0f };
			bool         steer{ false };
			RE::NiPoint3 packedDir{};
			RE::NiPoint3 exitDir{};
		};

		struct WrapShot
		{
			RE::NiPoint3 origin{};
			bool         wrapped{ false };
		};

		std::unordered_map<std::uintptr_t, Originals>           g_orig;
		std::unordered_map<RE::TESFormID, ShotPatchDef>         g_live;
		std::unordered_map<RE::TESFormID, std::unordered_set<std::uint32_t>> g_billed;
		std::unordered_map<RE::TESFormID, Grow>                 g_grow;
		std::unordered_map<RE::TESFormID, WrapShot>             g_wrap;
		std::deque<RE::TESFormID>                               g_order;
		std::deque<Queued>                                      g_queue;
		ShotPatchDef                                            g_armed;
		std::unordered_set<std::string>                         g_missing;
		bool                                                    g_installed{ false };
		thread_local bool                                       t_inInit{ false };
		thread_local float                                      t_tuneSpeed{ 1.0f };
		thread_local float                                      t_tuneDamage{ 1.0f };
		thread_local float                                      t_tuneLife{ 1.0f };
		thread_local float                                      t_tuneBounce{ -1.0f };
		thread_local float                                      t_tuneKnock{ 0.0f };
		thread_local float                                      t_tuneHoming{ 0.0f };
		thread_local float                                      t_tuneCond{ -1.0f };
		thread_local float                                      t_tuneHollow{ -1.0f };
		thread_local std::uint32_t                              t_tuneDepth{ 0 };
		ImpactsFn                                               g_baseProcessImpacts{ nullptr };
		std::uint32_t                                           g_volleyCount{ 1 };
		std::uint32_t                                           g_volleyIndex{ 0 };
		bool                                                    g_muzzleSet{ false };
		RE::NiPoint3                                            g_muzzle{};
		RE::NiPoint3                                            g_axis{};

		[[nodiscard]] std::uintptr_t VTableOf(const void* a_obj)
		{
			return *reinterpret_cast<const std::uintptr_t*>(a_obj);
		}

		[[nodiscard]] RE::TESObjectREFR* ResolveRefrHandle(std::uint32_t a_raw)
		{
			// Live engine struct only (Projectile::shooterHandle / collidee).
			// Do not persist this uint32 â€” 4M/8M handle layouts change the split.
			// Disk identity is Util/RefrSidecar FormID hex.
			if (a_raw == 0) {
				return nullptr;
			}
			RE::BSPointerHandle<RE::TESObjectREFR> handle{};
			static_assert(sizeof(handle) == sizeof(RE::BSUntypedPointerHandle<>));
			reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle) =
				RE::BSUntypedPointerHandle<>{ a_raw };
			return RE::BSPointerHandleManagerInterface<RE::TESObjectREFR>::GetSmartPointer(handle).get();
		}

		[[nodiscard]] bool Prefixed(const RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}
			// The engine keeps no EditorID for projectiles, ammo or spells on
			// 1.16.244, so GetFormEditorID() is empty for them and no Conduit
			// shot was ever recognised. The plugin index knows the name.
			const char*      raw = a_form->GetFormEditorID();
			std::string_view id = raw ? std::string_view{ raw } : std::string_view{};
			if (id.empty()) {
				id = SFCF::EditorIDIndex::EditorIDOf(a_form->GetFormID());
			}
			if (id.empty()) {
				return false;
			}
			const auto& prefix = Config::Get().RecordsPrefix();
			if (prefix.empty()) {
				return false;
			}
			return id.starts_with(prefix);
		}

		void WarnMissing(std::string_view a_kind, std::string_view a_editorID)
		{
			std::string key;
			key.reserve(a_kind.size() + a_editorID.size() + 1);
			key.append(a_kind);
			key.push_back(':');
			key.append(a_editorID);
			if (!g_missing.insert(std::move(key)).second) {
				return;
			}
			REX::WARN("[LiveProjectile] {} '{}' was not found; that field is skipped.", a_kind, a_editorID);
		}

		// Prefix on the base PROJ, the ammo, or the spell -- the same rail
		// Records.cpp uses, so a sticky patch cannot retag a vanilla gun the
		// player happens to be holding. Shooter is the player or an NPC
		// Casters::IsCaster (companion gun / xeno interval).
		[[nodiscard]] bool IsOurShot(RE::Projectile* a_proj)
		{
			if (!a_proj) {
				return false;
			}

			const auto base = a_proj->GetBaseObject();
			if (!Prefixed(base.get()) && !Prefixed(a_proj->ammoSource) && !Prefixed(a_proj->spell)) {
				return false;
			}

			auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
			if (!shooter) {
				return Essence::PlayerActor() == nullptr;
			}
			if (shooter == Essence::PlayerActor()) {
				return true;
			}
			auto* actor = shooter->As<RE::Actor>();
			return actor && Casters::IsCaster(actor);
		}

		// Physical Magi-Tech launcher lob. Prefix-gated IsOurShot would otherwise
		// stamp sticky Conduit Arm onto Arc_Proj_MagitechShell.
		[[nodiscard]] bool IsMagitechShell(RE::Projectile* a_proj)
		{
			if (!a_proj) {
				return false;
			}
			const auto edidOf = [](const RE::TESForm* a_form) -> std::string_view {
				if (!a_form) {
					return {};
				}
				const char* id = a_form->GetFormEditorID();
                if(id && *id) return id;
                return SFCF::EditorIDIndex::EditorIDOf(a_form->GetFormID());
            };
            if (a_proj->spell && SpellForms::TraitsFor(a_proj->spell->As<RE::SpellItem>()).recordRadius) return false;
            return ShellIdentity::matches(edidOf(a_proj->GetBaseObject().get()),edidOf(a_proj->ammoSource));
		}

		[[nodiscard]] bool IsPlayerShipShot(RE::Projectile* a_proj)
		{
			if (!a_proj) {
				return false;
			}
			const auto base = a_proj->GetBaseObject();
			if (!Prefixed(base.get()) && !Prefixed(a_proj->ammoSource) && !Prefixed(a_proj->spell)) {
				return false;
			}
			auto* player = Essence::PlayerActor();
			if (!player) {
				return false;
			}
			auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
			if (!shooter) {
				return false;
			}
			if (shooter == player) {
				return true;
			}
			return player->GetSpaceship() == shooter;
		}

		void Forget(RE::TESFormID a_id)
		{
			g_live.erase(a_id);
			g_billed.erase(a_id);
			g_grow.erase(a_id);
			g_wrap.erase(a_id);
			Ricochet::Forget(a_id);
			LobbingGrenade::Forget(a_id);
			MagiTechRuntime::Forget(a_id);
		}

		void Remember(RE::TESFormID a_id)
		{
			for (auto it = g_order.begin(); it != g_order.end(); ++it) {
				if (*it == a_id) {
					g_order.erase(it);
					break;
				}
			}
			g_order.push_back(a_id);
			while (g_order.size() > kMaxLive) {
				Forget(g_order.front());
				g_order.pop_front();
			}
		}

		[[nodiscard]] float VecLen(const RE::NiPoint3& a_v) noexcept
		{
			return std::sqrt(a_v.SqrLength());
		}

		[[nodiscard]] float LifeScaleOf(RE::TESFormID a_id) noexcept
		{
			if (auto it = g_live.find(a_id); it != g_live.end() && it->second.lifeScale >= 0.0f) {
				return it->second.lifeScale;
			}
			if (g_armed.lifeScale >= 0.0f) {
				return g_armed.lifeScale;
			}
			const float tune = TuneLifeScale();
			return tune > 0.0f ? tune : 1.0f;
		}

		[[nodiscard]] float FormLifeOf(RE::Projectile* a_proj) noexcept
		{
			if (!a_proj) {
				return Config::Get().DefaultFormLife();
			}
			auto* spell = a_proj->spell ? a_proj->spell->As<RE::SpellItem>() : nullptr;
			return Config::Get().FormLifeSeconds(spell) + Spirally::ExtraLife();
		}

		void ApplyGrowFrame(RE::Projectile* a_proj, Grow& a_g)
		{
			const float t = a_g.growDistance > 1.0f ?
				Chamber::Grow01(a_proj->distanceMoved, a_g.growDistance) :
				1.0f;
			float scale = Chamber::Lerp(a_g.startScale, a_g.fullScale, t);
			if (a_g.lifeScale > 1.001f && a_g.lifeSeconds > 0.01f) {
				const float lifeT = Chamber::Grow01(a_g.age, a_g.lifeSeconds);
				scale *= Chamber::Lerp(1.0f, a_g.lifeScale, lifeT);
			}
			scale *= VisualFx::MeshScale();
			a_proj->scale = scale;
			a_proj->SetScale(scale);
			if (a_g.steer && t < 1.0f) {
				auto dir = a_g.packedDir + ((a_g.exitDir - a_g.packedDir) * t);
				if (dir.Unitize() > 0.0f) {
					const float spd = a_g.speed > 1.0f ? a_g.speed : VecLen(a_proj->velocity);
					a_proj->movementDirection = dir;
					if (spd > 1.0f) {
						a_proj->velocity = dir * spd;
					}
				}
			}
		}

		void BeginOrRefreshGrow(RE::Projectile* a_proj)
		{
			if (!a_proj) {
				return;
			}

			const auto id = a_proj->GetFormID();
			if (!id) {
				return;
			}

			const float lifeScale = LifeScaleOf(id);
			const bool  swell = lifeScale > 1.001f;
			const float sizeM = Parts::SizeMult();
			const auto  count = std::max<std::uint32_t>(1, g_volleyCount);
			const bool  chamber = Config::Get().ChamberEnabled() && Chamber::Needed(count, sizeM);

			if (!chamber && !swell) {
				g_grow.erase(id);
				return;
			}

			if (auto it = g_grow.find(id); it != g_grow.end()) {
				if (!swell) {
					it->second.fullScale = a_proj->scale;
				}
				ApplyGrowFrame(a_proj, it->second);
				return;
			}

			Grow grow;
			grow.fullScale = a_proj->scale;
			grow.startScale = a_proj->scale;
			grow.growDistance = 0.0f;
			grow.lifeScale = swell ? lifeScale : 1.0f;
			grow.lifeSeconds = swell ? FormLifeOf(a_proj) : 0.0f;
			grow.age = 0.0f;

			if (chamber) {
				const auto plan = Chamber::Make(count, sizeM, Config::Get().ChamberProxyRadius());
				const float ratio = plan.fullScale > 1e-4f ?
					(plan.startScale / plan.fullScale) :
					1.0f;
				grow.startScale = std::clamp(
					grow.fullScale * ratio,
					Config::Get().ChamberMinScale(),
					grow.fullScale);
				grow.growDistance = plan.growDistance;
				grow.speed = VecLen(a_proj->velocity);
				if (grow.speed <= 1.0f) {
					grow.speed = VecLen(a_proj->movementDirection);
				}

				auto exit = a_proj->movementDirection;
				if (exit.Unitize() <= 0.0f && grow.speed > 1.0f) {
					exit = a_proj->velocity;
					(void)exit.Unitize();
				}

				if (g_volleyIndex >= count) {
					g_volleyIndex = 0;
					g_muzzleSet = false;
				}

				if (!g_muzzleSet) {
					g_muzzle = a_proj->GetPosition();
					g_axis = exit;
					if (g_axis.Unitize() <= 0.0f) {
						g_axis = RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
					}
					g_muzzleSet = true;
				}

				grow.packedDir = g_axis;
				grow.exitDir = exit.SqrLength() > 1e-8f ? exit : g_axis;
				grow.steer = count > 1 && grow.exitDir.SqrLength() > 1e-8f;

				if (count > 1) {
					RE::NiPoint3 u;
					RE::NiPoint3 v;
					Chamber::Axes(g_axis, u, v);
					a_proj->data.location = g_muzzle + Chamber::PackOffset(
						g_volleyIndex, count, plan.packRing, u, v);
					a_proj->movementDirection = g_axis;
					if (grow.speed > 1.0f) {
						a_proj->velocity = g_axis * grow.speed;
					}
				}

				++g_volleyIndex;
				a_proj->scale = grow.startScale;
				a_proj->SetScale(grow.startScale);
			}

			g_grow[id] = grow;
			if (swell && !chamber) {
				ApplyGrowFrame(a_proj, g_grow[id]);
			}
		}

		void StampInstance(RE::Projectile* a_proj, const ShotPatchDef& a_patch)
		{
			if (a_patch.speedMult >= 0.0f) {
				a_proj->speedMult = a_patch.speedMult;
			}
			if (a_patch.range >= 0.0f) {
				a_proj->range = a_patch.range;
			}
			if (a_patch.damage >= 0.0f) {
				a_proj->damage = a_patch.damage;
			}
			if (a_patch.damageMult >= 0.0f && a_patch.damageMult != 1.0f) {
				a_proj->damage *= a_patch.damageMult;
			}
			if (a_patch.scale >= 0.0f) {
				a_proj->scale = a_patch.scale;
			}
			if (!a_patch.effect.empty()) {
				if (auto* mgef = SFCF::Forms::ByEditorID<RE::EffectSetting>(a_patch.effect)) {
					a_proj->avEffect = mgef;
				} else {
					WarnMissing("EffectSetting", a_patch.effect);
				}
			}

			// Gun-side [PartMods] multipliers on whatever the grid already stamped.
			const float dmgM = Parts::DamageMult();
			if (dmgM != 1.0f) {
				a_proj->damage *= dmgM;
			}
			const float rangeM = Parts::RangeMult();
			if (rangeM != 1.0f) {
				a_proj->range *= rangeM;
			}
			const float sizeM = Parts::SizeMult();
			if (sizeM != 1.0f) {
				a_proj->scale *= sizeM;
			}
			if (auto* shooter = ResolveRefrHandle(a_proj->shooterHandle)) {
				if (auto* caster = shooter->As<RE::Actor>()) {
					const auto id = caster->GetFormID();
					float sz = Shrinkwarp::OutgoingSizeFor(id);
					float dmg = Shrinkwarp::OutgoingDamageFor(id);
					float mom = Shrinkwarp::OutgoingMomentumFor(id);
					Shrinkwarp::ConsumeCapacitor(id, sz, dmg, mom);
					if (sz != 1.0f) {
						a_proj->scale *= sz;
					}
					if (dmg != 1.0f) {
						a_proj->damage *= dmg;
					}
					if (mom != 1.0f) {
						a_proj->speedMult = (a_proj->speedMult > 0.01f ? a_proj->speedMult : 1.0f) * mom;
						a_proj->velocity = a_proj->velocity * mom;
					}
				}
			}
			BeginOrRefreshGrow(a_proj);
			(void)Parts::HealthMult(); // reserved until instance HP is exposed
			(void)a_patch.pierceMult;
			(void)a_patch.healthMult;
		}

		void ApplyMeterHit(RE::Projectile* a_proj, RE::Projectile::ImpactData& a_impact, const ShotPatchDef& a_patch)
		{
			if (!NonLethal::Active() && !Rad::Active()) {
				return;
			}

			const auto id = a_proj->GetFormID();
			auto& billed = g_billed[id];
			if (!billed.insert(a_impact.collidee).second) {
				return;
			}

			auto* refr = ResolveRefrHandle(a_impact.collidee);
			auto* actor = refr ? refr->As<RE::Actor>() : nullptr;
			if (!actor) {
				return;
			}

			const float amount = a_patch.damage >= 0.0f ? a_patch.damage : a_proj->damage;
			if (amount <= 0.0f) {
				return;
			}
			if (NonLethal::Active()) {
				NonLethal::Stun(actor, amount);
			} else {
				Rad::Irradiate(actor, amount);
			}
		}

		void ApplyExtraAV(RE::Projectile* a_proj, RE::Projectile::ImpactData& a_impact, const ShotPatchDef& a_patch)
		{
			if (a_patch.damageAV.empty()) {
				return;
			}

			const auto id = a_proj->GetFormID();
			auto& billed = g_billed[id];
			if (!billed.insert(a_impact.collidee).second) {
				return;
			}

			auto* av = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(a_patch.damageAV);
			if (!av) {
				WarnMissing("ActorValueInfo", a_patch.damageAV);
				return;
			}

			auto* refr = ResolveRefrHandle(a_impact.collidee);
			auto* actor = refr ? refr->As<RE::Actor>() : nullptr;
			if (!actor) {
				return;
			}

			const float amount = a_patch.damage >= 0.0f ? a_patch.damage : a_proj->damage;
			if (amount <= 0.0f) {
				return;
			}
			// kDamage is the incoming-damage modifier; a negative delta wounds.
			actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av, -amount);
		}

		void StampImpacts(RE::Projectile* a_proj, const ShotPatchDef& a_patch)
		{
			RE::BGSMaterialType* material = nullptr;
			if (!a_patch.material.empty()) {
				material = SFCF::Forms::ByEditorID<RE::BGSMaterialType>(a_patch.material);
				if (!material) {
					WarnMissing("BGSMaterialType", a_patch.material);
				}
			}

			RE::BGSCollisionLayer* layer = nullptr;
			if (!a_patch.collisionLayer.empty()) {
				layer = SFCF::Forms::ByEditorID<RE::BGSCollisionLayer>(a_patch.collisionLayer);
				if (!layer) {
					WarnMissing("BGSCollisionLayer", a_patch.collisionLayer);
				}
			}

			for (auto& impact : a_proj->impacts) {
				if (material) {
					impact.materialType = material;
				}
				if (layer) {
					impact.collisionLayer = static_cast<RE::COL_LAYER>(layer->collisionIdx);
				}
				ApplyExtraAV(a_proj, impact, a_patch);
				ApplyMeterHit(a_proj, impact, a_patch);
			}
		}

		[[nodiscard]] ShotPatchDef TakePatch()
		{
			if (!g_queue.empty()) {
				auto& front = g_queue.front();
				ShotPatchDef spec = front.spec;
				if (front.left <= 1) {
					g_queue.pop_front();
				} else {
					--front.left;
				}
				return spec;
			}
			return g_armed;
		}

		void TickWrap()
		{
			if (g_wrap.empty()) {
				return;
			}
			std::vector<RE::TESFormID> dead;
			dead.reserve(g_wrap.size());
			for (auto& [id, wrap] : g_wrap) {
				auto* proj = RE::TESForm::LookupByID<RE::Projectile>(id);
				if (!proj) {
					dead.push_back(id);
					continue;
				}
				if (wrap.wrapped) {
					continue;
				}
				RE::TESObjectREFR* hint = ResolveRefrHandle(proj->desiredTargetHandle);
				auto* shooter = ResolveRefrHandle(proj->shooterHandle);
				RE::Actor* caster = shooter ? shooter->As<RE::Actor>() : Essence::PlayerActor();
				if (!caster && shooter) {
					caster = shooter->GetSpaceshipPilot();
				}
				const auto from = proj->GetPosition();
				auto vel = proj->velocity;
				if (vel.SqrLength() < 1.0f) {
					vel = proj->movementDirection;
				}
				const float travelled = (std::max)(proj->distanceMoved, wrap.origin.GetDistance(from));
				const auto out = WarpStrike::Evaluate(caster, hint, from, vel, travelled, wrap.wrapped);
				if (out.kind == WarpStrike::Kind::None) {
					continue;
				}
				if (out.kind == WarpStrike::Kind::Detonate) {
					wrap.wrapped = true;
					proj->TurnOff(caster ? caster : Essence::PlayerActor(), true);
					continue;
				}
				const float speed = (std::max)(40.0f, VecLen(proj->velocity));
				proj->data.location = out.exit;
				proj->velocity = out.dir * speed;
				proj->movementDirection = out.dir;
				(void)Havok::Drive(proj, out.dir * speed);
				for (auto& impact : proj->impacts) {
					impact.processed = true;
				}
				wrap.wrapped = true;
				WarpStrike::Commit(WarpStrike::OwnerOf(caster), from, out.exit);
			}
			for (const auto id : dead) {
				Forget(id);
			}
		}

		// The Conduit is a spell focus on a gun record (the Big Bang, chosen for
		// its wide bore): pulling the trigger casts the docked spell, the way a
		// spell is cast in Skyrim. The weapon's own particle shot is not part of
		// the spell, so once a spell is docked it is either the spell's bolt or
		// it is not there at all:
		//   nothing docked                -> left alone (it is still a gun)
		//   docked spell delivers itself  -> removed (lances, orbs, fields, summons ...)
		//   the cast cannot go out        -> removed (no essence, overheated: a fizzle fires nothing)
		//   plain targeted spell          -> kept as that spell's one bolt
		// [Conduit] bSpellReplacesShot=0 gives the old behaviour (shot plus spell).
		enum class GunShot
		{
			kLeave,
			kBolt,
			kRemove,
			kWait  // round seen before its cast: flies harmless until the cast binds it or the window ends
		};

		[[nodiscard]] bool SpellReplacesShot()
		{
			static const bool on =
				SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetBool("Conduit", "bSpellReplacesShot", true);
			return on;
		}

		// The Conduit's round record was a Beam (traced its whole range on the first frame);
		// RoundForm makes it a Missile. A bolt flies at this base speed (m/s; world units are metres) times the spell's
		// own multiplier, moved by the plugin ([Conduit] fBoltSpeed).
		[[nodiscard]] float BoltSpeed()
		{
			static const float v = std::clamp(
				SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetFloat("Conduit", "fBoltSpeed", 30.0f),
				2.0f, 400.0f);
			return v;
		}

		// Plain spells carried by a Conduit round (CarryOnBolt). The trigger
		// pull's cast runs ~30 ms BEFORE the engine spawns the round (seen
		// 2026-12-05), so the cast parks its spells here and the next player
		// Conduit round takes them. The first impact on an actor applies them.
		// How one spell's bolt looks and flies. One row per spell in
		// ArcaneConduit_BoltLooks.ini, generated from spells/catalog.json by
		// ArcaneConduit/tools/bolt_looks.py: every spell has its own mesh and
		// its own motion (archetype, reach, size, homing, pierce, bounce, weave).
		struct BoltLook
		{
			std::string mesh;  // under Meshes\, empty = the record's own model
			float       speed{ 1.0f };
			float       scale{ 1.0f };
			float       reach{ 1.0f };
			float       homing{ 0.0f };
			bool        pierce{ false };
			bool        bounce{ false };
			float       wobble{ 0.0f };
		};

		[[nodiscard]] const std::unordered_map<std::string, BoltLook>& BoltLooks()
		{
			static const auto table = [] {
				std::unordered_map<std::string, BoltLook> out;
				const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit_BoltLooks.ini");
				for (const auto& [key, value] : ini.GetSectionPairs("Bolts")) {
					std::vector<std::string> col;
					std::size_t              start = 0;
					while (true) {
						const auto bar = value.find('|', start);
						col.push_back(value.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
						if (bar == std::string::npos) {
							break;
						}
						start = bar + 1;
					}
					const auto num = [&](std::size_t i, float d) {
						return i < col.size() && !col[i].empty() ? std::strtof(col[i].c_str(), nullptr) : d;
					};
					BoltLook look;
					look.mesh = col.empty() ? std::string{} : col[0];
					look.speed = std::clamp(num(1, 1.0f), 0.2f, 4.0f);
					look.scale = std::clamp(num(2, 1.0f), 0.2f, 4.0f);
					look.reach = std::clamp(num(3, 1.0f), 0.2f, 4.0f);
					look.homing = std::clamp(num(4, 0.0f), 0.0f, 2.0f);
					look.pierce = num(5, 0.0f) > 0.5f;
					look.bounce = num(6, 0.0f) > 0.5f;
					look.wobble = std::clamp(num(7, 0.0f), 0.0f, 1.0f);
					std::string k = key;
					std::ranges::transform(k, k.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
					out.emplace(std::move(k), std::move(look));
				}
				REX::INFO("[LiveProjectile] {} per-spell bolt looks from {}.", out.size(), ini.Path());
				return out;
			}();
			return table;
		}

		[[nodiscard]] const BoltLook* LookFor(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return nullptr;
			}
			std::string edid = a_spell->GetFormEditorID() ? a_spell->GetFormEditorID() : "";
			if (edid.empty()) {
				edid = std::string(SFCF::EditorIDIndex::EditorIDOf(a_spell->GetFormID()));
			}
			std::ranges::transform(edid, edid.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			const auto& table = BoltLooks();
			const auto  it = table.find(edid);
			return it == table.end() ? nullptr : &it->second;
		}

		// A dual-cast mutation flies as its delivery but wears its element
		// (FusionLook): the delivery's motion with the donor spell's mesh. Kept
		// in a node map so the pointer a bolt holds stays valid.
		[[nodiscard]] const BoltLook* FusedLookFor(RE::SpellItem* a_delivery, RE::SpellItem* a_donor)
		{
			const auto* donor = LookFor(a_donor);
			if (!donor || donor->mesh.empty()) {
				return LookFor(a_delivery);
			}
			static std::mutex                                       lock;
			static std::unordered_map<std::uint64_t, BoltLook>      fused;
			const std::uint64_t key = (static_cast<std::uint64_t>(a_delivery ? a_delivery->GetFormID() : 0u) << 32) |
			                          a_donor->GetFormID();
			std::scoped_lock guard(lock);
			auto [it, added] = fused.try_emplace(key);
			if (added) {
				const auto* shape = LookFor(a_delivery);
				it->second = shape ? *shape : BoltLook{};
				it->second.mesh = donor->mesh;
				it->second.scale = std::max(it->second.scale, donor->scale);
				REX::INFO("[LiveProjectile] fused bolt: {:08X} flies with {:08X}'s mesh {}.",
					a_delivery ? a_delivery->GetFormID() : 0u, a_donor->GetFormID(), donor->mesh);
			}
			return &it->second;
		}

		// The Conduit's round record. Its model is swapped to the docked plain
		// spell's mesh at the trigger pull, before the engine spawns the round
		// (~30 ms later), so the round loads with that spell's look.
		RE::BGSProjectile* g_roundForm{ nullptr };
		std::string        g_roundModel;     // the record's own model, restored when no plain spell rides
		RE::TESFormID primedChain{};
        std::string        g_roundModelNow;  // what it is set to right now
		float              g_roundSpeed{ 0.0f };  // the record's own speed and range, restored with the model
		float              g_roundRange{ 0.0f };
		float              g_roundRadius{ 0.0f };  // the record's collision radius and lifetime (Beam values)
		float              g_roundLife{ 0.0f };
		bool               g_roundFlightOK{ false };  // DATA layout read back sane (speed/range as authored)

		[[nodiscard]] RE::BGSProjectile* RoundForm()
		{
			if (!g_roundForm) {
				auto* form = SFCF::EditorIDIndex::Find("Arc_Proj_Fireburst");
				g_roundForm = form ? form->As<RE::BGSProjectile>() : nullptr;
				if (g_roundForm) {
					const RE::TESModel* model = g_roundForm;
					g_roundModel = model->model.c_str() ? model->model.c_str() : "";
					g_roundModelNow = g_roundModel;
					// Layout probe: the record's authored PROD values (speed 2600, range 4000,
					// 0.1, 1.0, 7.0, 10.0, 0.7, 0.25) located in memory, to check BGSProjectileData.
					{
						const auto* base = reinterpret_cast<const std::uint8_t*>(g_roundForm);
						std::string found;
						for (std::size_t off = 0x100; off + 4 <= 0x2A0; off += 4) {
							float v;
							std::memcpy(&v, base + off, 4);
							for (float want : { 2600.0f, 4000.0f, 0.1f, 7.0f, 10.0f, 0.7f, 0.25f }) {
								if (std::fabs(v - want) < 1e-4f * (std::max)(1.0f, want)) {
									found += std::format(" {:#x}={}", off, v);
								}
							}
						}
						REX::INFO("[LiveProjectile] layout probe (offsets in BGSProjectile; header has data at 0x128, speed 0x178, range 0x17C):{}",
							found);
					}
					const auto& d = g_roundForm->data;
					g_roundSpeed = d.speed;
					g_roundRange = d.range;
					g_roundRadius = d.collisionRadius;
					g_roundLife = d.lifetime;
					// The authored record says speed 2600, range 4000: only write the flight
					// when the struct layout reads values like those back on this version.
					g_roundFlightOK = d.speed > 100.0f && d.speed < 100000.0f && d.range > 1.0f && d.range < 1.0e6f;
					if (g_roundFlightOK) {
						// The round is only a carrier: the spell is the look. Its record (cloned
						// from the Inflictor pistol's particle round) brings a muzzle flash, a
						// light and the Fireburst blast; cleared in memory, not in the plugin.
						auto& data = g_roundForm->data;
						data.flags.reset(RE::BGSProjectileData::BGSProjectileFlags::kMuzzleFlash,
							RE::BGSProjectileData::BGSProjectileFlags::kExplosion,
							RE::BGSProjectileData::BGSProjectileFlags::kExplosionAltTrigger);
						data.explosionType = nullptr;
						data.muzzleFlashLight = nullptr;
						data.light = nullptr;
						data.muzzleFlashDuration = 0.0f;
						g_roundForm->muzzleFlashModel.model = RE::BSFixedString{ "" };
						// 2026-12-15: the record is a byte copy of ParticleProjectilePistol, whose Type is
						// Beam. On Starfield Type is an enum (xEdit wbDefinitionsSF1 PROD: 0 Missile,
						// 1 Lobber, 2 Beam, 3 Flame, ...; CommonLibSF's bit values are Skyrim's). A
						// Beam traces its whole range on the first frame: every vanilla gun round is
						// one, which is why bolts "hit a wall after 0.0 m" within 8 ms. A Missile
						// flies at the record speed and collides on the way (HornetNest_Projectile).
						// User 12-15: no spell bolt may be instant ("even light takes time to move").
						if (const auto was = data.type.underlying(); was == 2) {
							data.type = static_cast<RE::BGSProjectileData::Type>(0);
							REX::INFO("[LiveProjectile] Conduit round record: type Beam -> Missile (flies instead of tracing).");
						}
						REX::INFO("[LiveProjectile] Conduit round record: muzzle flash, light and explosion cleared.");
					}
					REX::INFO(
						"[LiveProjectile] Conduit round record {:08X}, own model '{}', speed {:.0f}, range {:.0f}, flags {:#x}, type {:#x}, gravity {:.2f}{}.",
						g_roundForm->GetFormID(), g_roundModel, d.speed, d.range, d.flags.underlying(),
						static_cast<unsigned>(d.type.underlying()), d.gravity, g_roundFlightOK ? "" : " -- layout looks wrong, flight left alone");
				}
			}
			return g_roundForm;
		}

		void SetRoundModel(const std::string& a_path)
		{
			auto* form = RoundForm();
			const auto& want = a_path.empty() ? g_roundModel : a_path;
			if (!form || want == g_roundModelNow) {
				return;
			}
			RE::TESModel* model = form;
			model->model = RE::BSFixedString{ want.c_str() };
			g_roundModelNow = want;
		}

		// The round flies as a Missile (RoundForm switches the record off Beam, which traced
		// its whole range on the first frame). Before the engine spawns it the
		// record gets the docked spell's speed and range, so the engine launches a real,
		// visible missile and handles its flight and collisions. a_speed <= 0 restores.
		void SetRoundFlight(float a_speed, float a_range)
		{
			auto* form = RoundForm();
			if (!form || !g_roundFlightOK) {
				return;
			}
			form->data.speed = a_speed > 0.0f ? a_speed : g_roundSpeed;
			form->data.range = a_speed > 0.0f ? a_range : g_roundRange;
			// As a Missile the Beam record's own values end the flight at once: a 10 m
			// collision radius (vanilla missiles use 0.01-0.2) and a 0.7 s lifetime. A bolt
			// lives as long as its range takes to fly, plus a margin.
			form->data.collisionRadius = a_speed > 0.0f ? 0.1f : g_roundRadius;
			form->data.lifetime = a_speed > 0.0f ? (std::max)(1.0f, a_range / a_speed + 0.5f) : g_roundLife;
		}

		// Staged parts on a plain spell's bolt (2026-12-06). A bolt model with
		// parts (Meshes\ArcaneConduit\proj_<x>.nif + SFSE\Plugins\MadScience\
		// Segments\proj_<x>.flp.json: hp, crack, break=detach|hide, reveal,
		// chain, swell) is worn through its stages by the plugin, never by
		// Papyrus: part HP is spent over the bolt's flight (so thin plates
		// go first, the core cracks later), the swell parts grow with age,
		// and impact or the end of its reach bursts what is left (detach
		// pieces fly on as debris, reveal= shows the inside). Design: Cursor
		// canvas flp-spell-bomb-cookbook; "stages advance damage, lifetime
		// scaled to the stages" (Cursor session 67ba5ff8, 2026-08-30).
		// Before this no plain bolt ever touched its model's parts.
		struct StagePlan
		{
			float wear{ 0.6f };   // share of kStageHP spent over the flight
			float swell{ 0.35f }; // fill reached at the end of the flight
		};

		struct StageTuning
		{
			bool  enabled{ true };
			bool  frictionHeat{ true };
			float gravityScale{ BoltGravity::kDefault };
			BoltThermal::Tuning thermal;
			float hp{ 24.0f };      // damage dealt to every part over a full flight at wear 1
			float wear{ 0.6f };
			// 0 since 2026-12-07: each swell step runs a full MorphDrive pass (collision
			// rebind, node walk, world update, split check) costing up to 105 ms, and a
			// tracked round is re-applied every Morph tick. Parts still crack, break and
			// reveal through wear and the burst.
			float swell{ 0.0f };
			float burst{ 999.0f };  // damage at impact / end of reach
			bool  spill{ false };   // broken parts spill their authored liquid (froze Wetness, 2026-12-07)
		};

		[[nodiscard]] const StageTuning& Stages()
		{
			static const StageTuning t = [] {
				StageTuning s;
				const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
				s.enabled = ini.GetBool("BoltStages", "bEnabled", s.enabled);
				// Flight is independent of whether this bolt has detachable parts.
				s.gravityScale = BoltGravity::Scale(ini.GetFloat("Conduit", "fSpellBoltGravity", BoltGravity::kDefault));
				REX::INFO("[LiveProjectile] spell gravity: {:.3f} x local g (launcher uses its own arc).", s.gravityScale);
				s.frictionHeat = ini.GetBool("BoltStages", "bFrictionHeat", s.frictionHeat);
				const auto tune = [&](const char* key, float fallback, float lo, float hi) {
					const float v = ini.GetFloat("BoltStages", key, fallback);
					return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
				};
				s.thermal.drag = tune("fDragCoefficient", s.thermal.drag, 0.f, 4.f);
				s.thermal.radius = tune("fThermalRadiusM", s.thermal.radius, 0.001f, 2.f);
				s.thermal.retention = tune("fHeatRetention", s.thermal.retention, 0.f, 1.f);
				s.thermal.capacity = tune("fHeatCapacityJPerC", s.thermal.capacity, 0.1f, 10000.f);
				s.thermal.cooling = tune("fCoolingPerSecond", s.thermal.cooling, 0.f, 10.f);
				s.thermal.hpPerKJ = tune("fFrictionHPPerKJ", s.thermal.hpPerKJ, 0.f, 1000.f);
				s.hp = std::clamp(ini.GetFloat("BoltStages", "fStageHP", s.hp), 0.0f, 1000.0f);
				s.wear = std::clamp(ini.GetFloat("BoltStages", "fFlightWear", s.wear), 0.0f, 2.0f);
				s.swell = std::clamp(ini.GetFloat("BoltStages", "fFlightSwell", s.swell), 0.0f, 1.0f);
				s.burst = std::clamp(ini.GetFloat("BoltStages", "fBurstDamage", s.burst), 0.0f, 10000.0f);
				s.spill = ini.GetBool("BoltStages", "bSpill", s.spill);
				REX::INFO("[LiveProjectile] bolt stages {}: part HP {:.0f} per flight, wear {:.2f}, swell {:.2f}, burst {:.0f}, spill {}.",
					s.enabled ? "on" : "off", s.hp, s.wear, s.swell, s.burst, s.spill);
				return s;
			}();
			return t;
		}

		// The spell's behaviours pick how its parts go: payloads that split on
		// arrival hold together in flight; growers swell all the way.
		[[nodiscard]] StagePlan PlanFor(const std::vector<RE::SpellItem*>& a_spells)
		{
			const auto& t = Stages();
			StagePlan   plan{ t.wear, t.swell };
			const auto  has = [&](const char* a_kw) {
				return std::ranges::any_of(a_spells, [&](RE::SpellItem* s) { return s && s->HasKeywordString(a_kw); });
			};
			if (has(Targeting::kClusterKeyword) || has(Targeting::kClusterBombKeyword) || has(Targeting::kSplitterKeyword) ||
				has(Targeting::kScatterKeyword) || has(Targeting::kForkingKeyword)) {
				plan.wear = 0.0f;
			}
			if (t.swell > 0.0f && (has(Targeting::kBloomKeyword) || has(Targeting::kSeedKeyword) ||
				has(Targeting::kWellKeyword) || has(Targeting::kFieldKeyword))) {
				plan.swell = 1.0f;
			}
			return plan;
		}

		// The bolt model's own sidecar text, or empty when it has no real parts
		// (841 sidecars are a single whole-mesh "node": "*" row). Cached per model.
		[[nodiscard]] const std::string& StageSidecar(const std::string& a_mesh)
		{
			static std::mutex                                   lock;
			static std::unordered_map<std::string, std::string> cache;
			static const std::string                            none;
			if (a_mesh.empty()) {
				return none;
			}
			std::string stem = std::filesystem::path(a_mesh).stem().string();
			std::ranges::transform(stem, stem.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			std::scoped_lock guard(lock);
			if (const auto it = cache.find(stem); it != cache.end()) {
				return it->second;
			}
			std::string text;
			const auto  dir = std::filesystem::path(SFCF::Ini::FromPluginModule("ArcaneConduit_BoltLooks.ini").Path()).parent_path();
			if (std::ifstream in{ dir / "MadScience" / "Segments" / (stem + ".flp.json") }) {
				text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
			}
			bool parts = false;
			for (std::size_t at = text.find("\"node\""); at != std::string::npos; at = text.find("\"node\"", at + 6)) {
				const auto q1 = text.find('"', text.find(':', at) + 1);
				const auto q2 = q1 == std::string::npos ? q1 : text.find('"', q1 + 1);
				if (q2 != std::string::npos && text.substr(q1 + 1, q2 - q1 - 1) != "*") {
					parts = true;
					break;
				}
			}
			if (!parts) {
				text.clear();
			}
			return cache.emplace(std::move(stem), std::move(text)).first->second;
		}

		[[nodiscard]] bool Has3D(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return false;
			}
			const auto lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			return data && data->data3D.get() != nullptr;
		}

		using WeaponForm = ConduitClone::WeaponForm;

		const BoltLook* LookForWeaponForm(WeaponForm a_form, const BoltLook* a_spellLook)
		{
			static const BoltLook grenade{ .mesh = R"(ArcaneConduit\proj_lobbinggrenade.nif)", .speed = 0.65f };
			static const BoltLook arrow{ .mesh = R"(ArcaneConduit\proj_ion_lance.nif)", .speed = 1.3f };
			static const BoltLook sling{ .mesh = R"(ArcaneConduit\proj_lobbinggrenade.nif)", .scale = .42f };
			if (a_form == WeaponForm::Sling) return &sling;
			if (a_form == WeaponForm::Launcher) return &grenade;
			if (a_form == WeaponForm::Bow) return &arrow;
			return a_spellLook;
		}

		struct Bolt
		{
			std::vector<RE::SpellItem*>           spells;
			RE::Actor*                            caster{ nullptr };
			std::chrono::steady_clock::time_point at{};
			const BoltLook*                       look{ nullptr };
			float                                 age{ 0.0f };   // seconds in flight, for the weave
			RE::NiPoint3                          heading{};      // launch direction the weave swings around
			RE::NiPoint3                          from{};         // where the round left the muzzle
			std::chrono::steady_clock::time_point launched{};
			// The engine flies the round (a slow missile now, see SetRoundFlight). Held by
			// reference: TESForm::LookupByID does not find a live round.
			RE::NiPointer<RE::TESObjectREFR>      round;
			RE::NiPoint3                          last{};         // its position last frame (the proximity sweep)
			float                                 speed{ 0.0f };  // m/s
			RE::TESFormID                         target{ 0 };    // homing bolts turn toward it
			std::vector<RE::TESFormID>            struck;         // actors already hit (a piercing bolt goes on)
			int                                   stage{ 0 };     // its model's parts: 0 not looked at yet, 1 driven, -1 none
			StagePlan                             plan{};
			float                                 life{ 5.0f };   // seconds to the end of its reach
			float                                 power{ 1.0f };
			WeaponForm                            form{ WeaponForm::Standard };
			std::uint32_t                         material{ 0 };
			float                                 trailAt{ 0.0f };
			std::vector<RE::TESFormID>            trailHits;
			int                                   containment{};
			int                                   rangePercent{100};
			float                                 shownFill{ -1.0f };  // last swell sent to MorphDrive
			float                                 wearBank{ 0.0f };    // wear damage not applied yet
			unsigned chainEmitters{};
            BoltThermal::State                    thermal;
			float                                 wearClock{ 0.0f };   // seconds since wear was last applied
		};

		// A bolt whose parts are driven, ended by the engine's impact hook: burst
		// on the next tick (scene edits stay on the plugin tick, like the other
		// modules), then its part state is dropped.
		struct Burst
		{
			RE::NiPointer<RE::TESObjectREFR> round;
			RE::NiPoint3                     heading;
		};
		std::mutex         g_burstLock;
		std::vector<Burst> g_bursts;
        struct ChainImpact {
            std::vector<RE::SpellItem*> spells;
            RE::NiPoint3 point;
            RE::TESFormID victim, cell;
            unsigned count, round;
        };
        std::vector<ChainImpact> chainImpacts; // g_boltLock, consumed on gameplay tick
        void ApplyChainImpact(const ChainImpact& hit) {
            auto* caster=Essence::PlayerActor();
            if(!caster || caster->IsDead() || !caster->parentCell ||
               caster->parentCell->GetFormID()!=hit.cell || hit.spells.empty()) return;
            auto* victim=hit.victim?RE::TESForm::LookupByID<RE::Actor>(hit.victim):nullptr;
            auto* spell=hit.spells.front();
            std::vector<RE::SpellItem*> payload(hit.spells.begin()+1,hit.spells.end());
            const auto traits=SpellForms::TraitsFor(spell);
            const FieldDelivery::Impact impact{hit.point,traits,FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u)};
            bool ok=false;
            if(Targeting::IsChainSpell(spell))
                ok=ChainTether::Fire(caster,spell,hit.count,&payload,&impact,victim);
            else if(Targeting::IsHostOfChainsSpell(spell))
                ok=HostOfChains::Fire(caster,spell,hit.count,&payload,{},&hit.point,&impact);
            else if(Targeting::IsFlailSpell(spell))
                ok=Flail::Fire(caster,spell,hit.count,&payload,&hit.point);
            REX::INFO("[ChainImpact] missile={:08X} spell={:08X} delivered={} payloads={}",
                hit.round,spell->GetFormID(),ok,payload.size());
        }

		void BurstNow(RE::TESObjectREFR* a_round, const RE::NiPoint3& a_heading, std::string_view a_why)
		{
			if (!a_round) {
				return;
			}
			int broke = 0;
			if (Has3D(a_round)) {
				// Every part takes the burst; each then breaks the way its sidecar says
				// (detach flies on as debris with its authored impulse, hide vanishes,
				// reveal shows the inside, chain passes it on).
				(void)a_heading;
				SFCF_TICK(broke = FLP::Morph::DamageAll(a_round, Stages().burst));
			}
			REX::INFO("[LiveProjectile] bolt {:08X} burst ({}): {} part(s) broke or flew off.", a_round->GetFormID(), a_why, broke);
			FLP::Morph::ForgetRef(a_round);
		}
		constexpr auto                            kBoltWindow = std::chrono::milliseconds(500);
		constexpr auto                            kBoltLife = std::chrono::seconds(10);
		std::mutex                                g_boltLock;
		struct NativeThermal
		{
			const RE::Projectile* identity{}; // comparison only; never dereferenced
			float temperatureC{ 15.f };
			float scale{ 1.f };
			float speedMS{ 0.f };
			float age{};
		};
		NativeSplit::Ledger g_nativeSplitGate;
		float g_nativeSplitSweep{};
		std::mutex g_nativeThermalLock;
		std::unordered_map<std::uint32_t, NativeThermal> g_nativeThermal;
		constexpr float kFlightUnitsPerMetre = 70.f; // consistent with Flight's 8-50 m/s twine band

		void TrackNativeThermal(RE::Projectile* proj)
		{
			if (!proj || !proj->GetFormID()) return;
			std::scoped_lock lock(g_nativeThermalLock);
			const auto id = proj->GetFormID();
			if (!g_nativeThermal.contains(id) && g_nativeThermal.size() >= 512) return;
			auto [it, born] = g_nativeThermal.try_emplace(id);
			auto& state = it->second;
			if (born || state.identity != proj) {
				state = {};
				state.identity = proj;
				const auto materialId = Construct::LastMaterial();
				state.temperatureC = MaterialThermal::LaunchTemperature(materialId, FLP::Catalog::Get(materialId), PlanetContext::TemperatureC());
				state.scale = std::isfinite(proj->scale) && proj->scale > 0.f ? std::clamp(proj->scale, 0.1f, 4.f) : 1.f;
			}
			const float speed = VecLen(proj->velocity);
			if (std::isfinite(speed) && speed > 0.f) state.speedMS = speed;
		}

		void TickNativeThermal(float dt)
		{
			std::scoped_lock lock(g_nativeThermalLock);
			const auto& tuning = Stages();
			for (auto it = g_nativeThermal.begin(); it != g_nativeThermal.end();) {
				auto& state = it->second;
				state.age += dt;
				auto* proj = RE::TESForm::LookupByID<RE::Projectile>(it->first);
				if (state.age > 30.f || (proj && (proj != state.identity || proj->IsDeleted() || proj->IsDisabled()))) {
					it = g_nativeThermal.erase(it);
					continue;
				}
				if (proj) {
					const float speed = VecLen(proj->velocity);
					if (std::isfinite(speed) && speed > 0.f) state.speedMS = speed;
					if (tuning.frictionHeat) {
						const auto& thermal = tuning.thermal;
						MaterialThermal::Profile profile;
						profile.capacity = std::max(0.1f, thermal.capacity * state.scale * state.scale * state.scale);
						const float power = MaterialThermal::DragHeatPower(PlanetContext::AirDensity(), thermal.radius * state.scale,
							speed, thermal.drag, thermal.retention);
						state.temperatureC = std::clamp(MaterialThermal::Step({ state.temperatureC, 0.f },
							profile, power, PlanetContext::TemperatureC(), dt, thermal.cooling).temperatureC, -273.15f, 10000.f);
					}
				}
				++it;
			}
		}
		std::unordered_map<std::uint32_t, Bolt>   g_bolts;    // round's form ID -> spells
		std::optional<Bolt>                       g_pendingByHand[2];  // cast done, round not seen yet
		std::unordered_map<std::uint32_t, int>    g_roles;    // round's form ID -> GunShot, decided once

		// 2026-12-10: as a charge weapon the Conduit spawns its round ~55 ms BEFORE the tick
		// sees the trigger pull, so the round waits here for its cast (CarryOnBolt) instead
		// of being removed at first sight. PrimeRound gives the record the spell's model and
		// flight when the charge starts, so the waiting round already looks right.
		struct WaitingRound
		{
			std::uint32_t                         id{ 0 };
			RE::NiPointer<RE::TESObjectREFR>      ref;
			RE::Projectile*                       proj{ nullptr };
			std::chrono::steady_clock::time_point at{};
		};
		std::optional<WaitingRound> g_waitingByHand[2];

		void SetRoundModel(const std::string& a_path);
		void SetRoundFlight(float a_speed, float a_range);

		// g_boltLock held. The round becomes this cast's bolt.
		void BindBolt(Bolt&& a_bolt, RE::Projectile* a_proj, std::uint32_t id);

		// The role of a player Conduit round, decided the first time it is seen
		// (Claim runs again on every impact frame):
		//   nothing docked           -> removed (the Conduit never fires a plain bullet)
		//   a plain spell was cast   -> carries it (the spell's bolt)
		//   anything else            -> removed: a self-delivering spell is its
		//                               own visual, and a refused cast fires nothing
		[[nodiscard]] GunShot GunShotRole(RE::Projectile* a_proj, bool initializing)
		{
			if (!SpellReplacesShot() || a_proj->spell || IsMagitechShell(a_proj)) {
				return GunShot::kLeave;  // a spell's own projectile, or a launcher shell
			}
			auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
			if (!shooter || shooter != Essence::PlayerActor()) {
				return GunShot::kLeave;  // caster NPCs keep their shot
			}
			(void)RoundForm();  // first player shot: the record's flash and blast are cleared
			const auto id = a_proj->GetFormID();
			{
				std::scoped_lock lock(g_boltLock);
				if (const auto it = g_roles.find(id); it != g_roles.end()) {
					return static_cast<GunShot>(it->second);
				}
			}
			// Only the initial round is seated. Impact callbacks must never rewind
			// a moving bolt, including a round waiting for its cast to arrive.
			if (initializing && a_proj->distanceMoved <= 0.0f) {
				auto* player = Essence::PlayerActor();
				const auto native = a_proj->GetPosition();
				const auto tip = Muzzle::From(player, native);
				if ((tip - native).SqrLength() > 1e-8f) {
					a_proj->data.location = tip;
					auto dir = a_proj->velocity;
					const float speed = dir.Unitize();
					if (speed <= 0.0f) {
						dir = a_proj->movementDirection;
						(void)dir.Unitize();
					}
					dir = Muzzle::Converge(player, tip, dir);
					if (dir.SqrLength() > 1e-8f) {
						a_proj->movementDirection = dir;
						if (speed > 0.0f) {
							a_proj->velocity = dir * speed;
						}
					}
				}
			}
			const auto compiled = WeaponRunes::Compile();
			const unsigned hand = WeaponRunes::IsLeft();
			auto& g_pending = g_pendingByHand[hand];
			auto& g_waiting = g_waitingByHand[hand];
			GunShot    role = GunShot::kRemove;
			if (!compiled.valid || compiled.branches.empty() || compiled.branches[0].spells.empty()) {
				// The Conduit always fires a spell: with nothing docked a pull fires nothing
				// (it never falls back to a plain bullet). The record goes back to its own
				// look and flight for NPC casters, who keep their shot.
				SetRoundModel({});
				SetRoundFlight(0.0f, 0.0f);
			}
			std::scoped_lock lock(g_boltLock);
			if (role != GunShot::kLeave && g_pending &&
				std::chrono::steady_clock::now() - g_pending->at <= kBoltWindow) {
				BindBolt(std::move(*g_pending), a_proj, id);
				g_pending.reset();
				role = GunShot::kBolt;
			} else if (role == GunShot::kRemove && compiled.valid && !compiled.branches.empty() &&
					   !compiled.branches[0].spells.empty()) {
				role = GunShot::kWait;
				g_waiting = WaitingRound{ id, RE::NiPointer<RE::TESObjectREFR>(a_proj), a_proj,
					std::chrono::steady_clock::now() };
			}
			if (g_roles.size() > 512) {
				g_roles.clear();
			}
			g_roles[id] = static_cast<int>(role);
			if (role != GunShot::kLeave) {
				REX::INFO(
					"[LiveProjectile] Conduit round {:08X}: {}", id,
					role == GunShot::kBolt ? "carries the plain spell" :
					role == GunShot::kWait ? "waits for its cast" : "removed");
			}
			return role;
		}

		// No damage, no detonation, no size, no reach: the shot ends where it began.
		void BindBolt(Bolt&& a_bolt, RE::Projectile* a_proj, std::uint32_t id)
		{
			auto& bolt = g_bolts[id] = std::move(a_bolt);
			// This spell's own flight on this one round: the record already had its speed
			// and range (CarryOnBolt); here its size, homing, pierce and bounce.
			const BoltLook plain{};
			const auto&    look = bolt.look ? *bolt.look : plain;
			auto           dir = a_proj->velocity;
			const float    was = dir.Unitize();
			bolt.heading = was > 0.0f ? dir : a_proj->movementDirection;
			bolt.heading.Unitize();
			bolt.from = a_proj->GetPosition();
			bolt.last = bolt.from;
			bolt.launched = std::chrono::steady_clock::now();
			bolt.round = RE::NiPointer<RE::TESObjectREFR>(a_proj);
			bolt.speed = was;
			if (bolt.form == WeaponForm::Sling && bolt.heading.SqrLength() > .5f) {
				bolt.speed = Arc7::speed;
				a_proj->velocity = bolt.heading * bolt.speed;
				a_proj->movementDirection = bolt.heading;
			}
			if (bolt.form == WeaponForm::Launcher && PlanetContext::LocalGravity() > 0.f) {
				bolt.heading.z += 0.42f;
				bolt.heading.Unitize();
				a_proj->velocity = bolt.heading * was;
				a_proj->movementDirection = bolt.heading;
			}
			bolt.plan = PlanFor(bolt.spells);
			// Contained material stays in the projectile until its impact.
			if (bolt.containment) {
				bolt.plan.wear = 0.0f;
				bolt.plan.swell = 0.0f;
			}
			// Range is speed x half the bolt window x reach (CarryOnBolt): the flight lasts that long.
			bolt.life = (std::max)(0.5f, 0.5f * static_cast<float>(kBoltLife.count()) * look.reach * (bolt.rangePercent / 100.0f));
			// Save power on each bolt. Later release events cannot change this flight.
			const float reach = 0.55f + 0.45f * bolt.power;
			bolt.life *= reach;
			a_proj->scale *= look.scale * std::sqrt(reach);
			if (bolt.form == WeaponForm::SMG) a_proj->scale *= 0.6f;
			if (look.homing > 0.0f && !bolt.spells.empty()) {
				if (auto* target = Targeting::PickSpellTarget(bolt.caster, bolt.spells.front());
					target && target != bolt.caster) {
					bolt.target = target->GetFormID();
				}
			}
			if (look.pierce) {
				Piercing::Attach(id);
			}
			if (look.bounce) {
				ShotPatchDef hop;
				hop.ricochet = true;
				Ricochet::Register(id, hop);
			}
			REX::INFO(
				"[LiveProjectile] bolt {:08X}: launched at {:.0f} m/s, scale {:.2f}, homing {:.2f}{}, pierce {}, bounce {}, weave {:.2f}",
				id, was, a_proj->scale, look.homing, bolt.target ? std::format(" on {:08X}", bolt.target) : std::string{},
				look.pierce, look.bounce, look.wobble);
		}

		void RemoveShot(RE::Projectile* a_proj)
		{
			a_proj->damage = 0.0f;
			a_proj->explosion = nullptr;
			a_proj->avEffect = nullptr;
			a_proj->scale = 0.001f;
			a_proj->range = 0.01f;
		}

		// A bolt's missile reached an impact. The first actor in it (not the shooter)
		// takes the spell; a wall just ends the bolt. Either way the engine then ends the
		// round as usual: nothing here keeps it alive (that froze the game before).
		bool HasImpactBurst(WeaponForm a_form)
		{
			return a_form == WeaponForm::Sling || a_form == WeaponForm::Launcher || a_form == WeaponForm::Bow;
		}

		bool CustomImpact(const std::vector<RE::SpellItem*>& spells)
		{
			return std::ranges::any_of(spells, [](const auto* spell) {
				const auto traits = SpellForms::TraitsFor(spell);
				return traits.blastRadius || traits.containment;
			});
		}

		bool BurstSpell(RE::Actor* caster, RE::SpellItem* spell, const RE::NiPoint3& center,
			float radius, std::size_t limit, std::uint32_t material)
		{
			if (!caster || caster->IsDead() || !spell || Targeting::IsSelfSpell(spell)) return false;
			VisualFx::OverlayBurst(center, material, radius / 4.0f);
			auto targets = Targeting::HostilesNearPoint(caster, center, radius);
			if (targets.size() > limit) targets.resize(limit);
			for (auto* target : targets) (void)VmBridge::CastSpell(caster, spell, target);
			// A blast on scenery still discharged, even with no actors in range.
			return true;
		}

		void ApplyImpactBurst(RE::Actor* caster, const std::vector<RE::SpellItem*>& spells,
			const RE::NiPoint3& center, RE::Actor* victim, WeaponForm form, std::uint32_t material,
			float blastRadiusScale = 1.0f)
		{
			if (!caster || caster->IsDead()) return;
			const bool weaponBlast = HasImpactBurst(form);
			std::vector<RE::Actor*> weaponTargets;
			if (weaponBlast && std::ranges::any_of(spells, [](auto* spell) {
				return spell && !Targeting::IsSelfSpell(spell) && !SpellForms::TraitsFor(spell).blastRadius;
			})) {
				const float radius = form == WeaponForm::Launcher ? 4.0f : 2.5f;
				VisualFx::OverlayBurst(center, material, 1.0f);
				weaponTargets = Targeting::HostilesNearPoint(caster, center, radius);
				if(form==WeaponForm::Sling && victim && victim!=caster && !victim->IsDead() &&
                   victim->IsHostileToActor(caster) && std::ranges::find(weaponTargets,victim)==weaponTargets.end())
                    weaponTargets.insert(weaponTargets.begin(),victim);
                if (weaponTargets.size() > 8) weaponTargets.resize(8);
			}
			for (auto* spell : spells) {
				if (!spell || Targeting::IsSelfSpell(spell)) continue;
				const auto traits = SpellForms::TraitsFor(spell);
				if (traits.containment && !traits.blastRadius) {
					VisualFx::OverlayBurst(center, material, (traits.containment / 100.0f) * blastRadiusScale);
				}
				if (traits.blastRadius) {
					(void)BurstSpell(caster, spell, center, traits.blastRadius * blastRadiusScale, traits.blastTargets, material);
				} else if (weaponBlast) {
					unsigned applied=0;
                    for(auto* target:weaponTargets)if(VmBridge::CastSpell(caster,spell,target))++applied;
                    if(form==WeaponForm::Sling){
                        static std::atomic_uint samples{};
                        if(samples++<32)REX::INFO("[ARC7] impact spell={:08X} hostiles={} accepted={}",
                            spell->GetFormID(),weaponTargets.size(),applied);
                    }
				} else if (victim && spell && !Targeting::IsSelfSpell(spell)) {
					(void)VmBridge::CastSpell(caster, spell, victim);
				}
			}
		}

		struct VolleyPayload
		{
			std::vector<RE::SpellItem*> spells;
			RE::TESFormID caster{};
			const RE::TESObjectCELL* cell{};
			std::uint32_t material{};
			float blastScale{1.0f}, size{1.0f}, speed{}, homing{}, spiral{}, power{};
			float mass{}, damageLimit{}, restitution{}, bounceRange{};
			int ricochets{};
			SpellArt::Kind art{SpellArt::Kind::VolleyShard};
			std::string school;
			float spillRadius{};
			bool explosive{};
			bool sling{};
		};

		struct VolleyShard
		{
			std::shared_ptr<const VolleyPayload> payload;
			RE::NiPoint3 position, direction;
			float remaining{}, trailCooldown{};
			int bounces{};
			SpellArt::Ticket visual{};
			float phase{}, speedScale{1.0f}, power{};
			int redirects{};
			int cargoUnits{};
			std::vector<RE::TESFormID> visited;
			bool Seen(RE::Actor* actor) const {
				return std::ranges::find(visited, actor->GetFormID()) != visited.end();
			}
			bool Rebound() {
				speedScale *= payload->restitution;
				power = SpellCraft::ReboundPower(power, payload->restitution);
				return power > 0.0f && remaining > 0.0f;
			}
		};

		constexpr std::size_t kVolleyBudget = 32;
		std::vector<VolleyShard> g_volleyShards;

		// Swept shards stop at geometry. They use the same impact payload code
		// as the Conduit missile, with the blast radius scaled per shard.
		void TickVolley(float seconds)
		{
			if (g_volleyShards.empty()) return;
			std::erase_if(g_volleyShards, [&](VolleyShard& shard) {
				const auto& p = *shard.payload;
				auto* caster = RE::TESForm::LookupByID<RE::Actor>(p.caster);
				const auto finish = [&] { SpellArt::Hide(shard.visual); return true; };
				if (!caster || caster->IsDead() || (!caster->parentCell || caster->parentCell != p.cell) || !WorldRay::Ready()) return finish();
				for (auto* spell : p.spells) SpellForms::NoteCast(spell);
				if (p.homing > 0.0f && shard.visited.empty()) {
					const auto candidates = Targeting::HostilesNearPoint(caster, shard.position + shard.direction * 4.0f, 3.0f);
					if (!candidates.empty()) {
						auto toward = candidates.front()->GetPosition() + RE::NiPoint3{0,0,0.9f} - shard.position;
						if (toward.Unitize() > 0.0f && toward.Dot(shard.direction) > 0.5f) {
							shard.direction += (toward - shard.direction) * std::min(1.0f, p.homing * seconds * 5.0f);
							shard.direction.Unitize();
						}
					}
				}
				const float step = std::min(shard.remaining, p.speed * seconds * shard.speedScale);
				auto travel = shard.direction;
				if (p.spiral > 0.0f) {
					auto side = travel.Cross({0,0,1});
					if (side.Unitize() < 0.001f) side = {1,0,0};
					const auto up = side.Cross(travel);
					const float mid = shard.phase + step * 0.39269908f;
					travel += (side * std::cos(mid) + up * std::sin(mid)) * p.spiral;
					travel.Unitize();
					shard.phase += step * 0.78539816f;
				}
				if (p.sling && step > 0.f) {
					const float speed = p.speed * shard.speedScale;
					const float dv = BoltGravity::Acceleration(PlanetContext::LocalGravity(),1.f,false) * step / speed;
					auto velocity = travel * speed;
					velocity.z -= .5f * dv;
					travel = velocity;
					travel.Unitize();
					velocity.z -= .5f * dv;
					shard.speedScale = velocity.Unitize() / p.speed;
					shard.direction = velocity;
				}
				const auto end = shard.position + travel * step;
				const auto hit = WorldRay::CastFor(caster, shard.position, end);
				const float contact = hit.hit ? std::clamp((hit.point - shard.position).Dot(travel), 0.0f, step) : step;
				const float radius = 0.42f * p.size;
				RE::Actor* victim = nullptr;
				float nearest = contact + radius;
				for (auto* actor : Targeting::HostilesNearPoint(caster, shard.position + travel * (contact * 0.5f),
					contact * 0.5f + 1.9f)) {
					if (shard.Seen(actor)) continue;
					const auto center = actor->GetPosition() + RE::NiPoint3{0,0,0.9f};
					const auto delta = center - shard.position;
					const float along = delta.Dot(travel);
					if (along < -radius || along >= nearest) continue;
					if ((delta - travel * along).SqrLength() > radius * radius) continue;
					nearest = along;
					victim = actor;
				}
				if (victim || hit.hit) {
					const auto at = victim ? shard.position + travel * std::clamp(nearest, 0.0f, contact) : hit.point;
					// Search reachable fresh targets first. A used actor is eligible
					// only after a separate contact, never at its own hit point.
					auto redirect = [&](bool allowReturn) {
						float best = std::min(p.bounceRange, shard.remaining);
						if (best <= 0.05f) return false;
						bool found = false, returning = false;
						RE::TESFormID selected{};
						for (auto* actor : Targeting::HostilesNearPoint(caster, at, best)) {
							const bool seen = shard.Seen(actor);
							if (seen && (!allowReturn || (found && !returning))) continue;
							const auto center = actor->GetPosition() + RE::NiPoint3{0,0,0.9f};
							auto toward = center - at;
							const float dist = toward.Unitize();
							if (dist < (seen ? 0.75f : 0.1f) || dist > ((returning && !seen) ? std::min(p.bounceRange, shard.remaining) : best)) continue;
							const auto block = WorldRay::CastFor(caster, shard.position, center);
							if (block.hit && (block.point - center).SqrLength() > 0.25f) continue;
							best = dist;
							shard.direction = toward;
							found = true;
							selected = actor->GetFormID();
							returning = seen;
						}
						if (returning) std::erase(shard.visited, selected);
						return found;
					};
					if (!victim && !p.explosive && hit.normal.SqrLength() > 0.5f &&
						(shard.bounces > 0 || (!shard.visited.empty() && shard.redirects > 0))) {
						auto normal = hit.normal;
						normal.Unitize();
						shard.direction = travel - normal * (2.0f * travel.Dot(normal));
						shard.direction.Unitize();
						shard.remaining -= std::max(contact, 0.05f);
						shard.position = at + shard.direction * 0.035f;
						if (!shard.Rebound()) return finish();
						if (!shard.visited.empty() && shard.redirects > 0 && redirect(true)) {
							--shard.redirects;
						} else if (shard.bounces > 0) --shard.bounces;
						else return finish();
						return false;
					}
					const bool continuing = victim && !p.explosive && shard.redirects > 0 &&
						shard.remaining > std::max(0.05f, nearest) && SpellCraft::ReboundPower(shard.power, p.restitution) > 0;
					if (continuing) shard.visited.push_back(victim->GetFormID());
					if (shard.cargoUnits > 0) {
						// Consume before calling any effect code. A miss discards the share.
						const float mass = std::exchange(shard.cargoUnits, 0) / 10000.0f;
						const float speed = p.speed * shard.speedScale;
						const float energy = SpellCraft::KineticEnergy(mass, speed) * 0.10f;
						Liquid::Spill(caster, at, p.material, p.school, mass, energy, p.spillRadius);
					} else if (victim) {
						// Same velocity units and damage authority as Flight::Strike.
						// Scale the cap too, so saturated impacts still weaken on every hop.
						const float speed = p.speed * kFlightUnitsPerMetre * shard.speedScale;
						const float energy = SpellCraft::KineticEnergy(p.mass, speed);
						const float damage = std::min(energy * Config::Get().FlightEnergyToDamage(),
							p.damageLimit * shard.speedScale * shard.speedScale);
						// Only the energy lost at contact is available to transfer.
						const float transfer = continuing ? 1.0f - p.restitution * p.restitution : 1.0f;
						Kinetics::ApplyDamage(victim, damage * transfer);
					}
					if (shard.power < p.power) {
						std::vector<RE::SpellItem*> reduced;
						for (auto* spell : p.spells) {
							auto* copy = SpellForms::ForCast(spell, caster, shard.power);
							if (!copy || copy == spell) return finish();
							reduced.push_back(copy);
						}
						ApplyImpactBurst(caster, reduced, at, victim, p.sling ? WeaponForm::Sling : WeaponForm::Standard, p.material, p.blastScale);
					} else {
						ApplyImpactBurst(caster, p.spells, at, victim, p.sling ? WeaponForm::Sling : WeaponForm::Standard, p.material, p.blastScale);
					}
					Triggers::RememberHit(at);
					Triggers::ReportImpact();
					if (continuing) {
						shard.remaining -= std::max(0.05f, std::clamp(nearest, 0.0f, contact));
						shard.position = at;
						// A miss here means the shard must physically reach a surface
						// before it can return. That surface costs energy too.
						if (redirect(false)) --shard.redirects;
						return shard.Rebound() ? false : finish();
					}
					return finish();
				}
				shard.position = end;
				shard.remaining -= step;
				if (shard.remaining <= 0.0f) return finish();
				SpellArt::Show(shard.visual, p.art, p.caster, shard.position,
					{0,1,0}, shard.direction, p.size, shard.cargoUnits / 10000.0f);
				shard.trailCooldown -= seconds;
				if (shard.trailCooldown <= 0.0f && p.material) {
					VisualFx::Overlay(shard.position, shard.direction, p.material, 2u, 0.6f, 0.10f);
					shard.trailCooldown = 0.07f;
				}
				return false;
			});
		}

        // A contact can precede the frame that compiles the hand grid. Match
        // both events by missile ID and expire misses without selecting a target.
        struct SlingPayload {
            Arc7::Fuse fuse;
            Arc7::Pulse pulse;
            Arc7::Crystal crystal;
            float elapsed{},lastAge{};
            std::vector<RE::SpellItem*> spells;
            RE::NiPoint3 position{};
            std::uint32_t material{}, victim{}, id{};
            bool delivered{},contact{},filamentsReleased{};
        };
        std::unordered_map<std::uint32_t,SlingPayload> slingPayloads;
        std::optional<Arc7::Dust> CrystalTint(std::string_view id) {
            std::string key(id);
            for(char& c:key)if(c>='A' && c<='Z')c=char(c-'A'+'a');
            return Arc7::Tint(key);
        }
        void TickSlingHits(float dt) {
            std::vector<SlingPayload> ready;
            struct Spark { RE::NiPoint3 pos,dir; unsigned mat,accent; float speed; bool flash; };
            std::vector<Spark> sparks;
            {
                std::scoped_lock guard(g_boltLock);
                std::erase_if(slingPayloads,[&](auto& pair) {
                    auto& p=pair.second;
                    p.elapsed+=std::max(dt,0.f);
                    if(!p.fuse.released && dt>0.f){
                        auto* proj=RE::TESForm::LookupByID<RE::Projectile>(pair.first);
                        if(proj){
                            auto delta=proj->GetPosition()-p.position;
                            p.position=proj->GetPosition();
                            p.lastAge=proj->age;
                            if(delta.Unitize()>0.f && p.pulse.Trail(p.lastAge,p.fuse.delay)){
                                RE::NiPoint3 u{-delta.y,delta.x,0.f};
                                if(u.Unitize()<.001f)u={1.f,0.f,0.f};
                                const RE::NiPoint3 v{delta.y*u.z-delta.z*u.y,delta.z*u.x-delta.x*u.z,delta.x*u.y-delta.y*u.x};
                                float angle=p.crystal.Spin(p.lastAge,p.fuse.delay);
                                auto dir=u*std::cos(angle)+v*std::sin(angle);
                                if(sparks.size()<64)sparks.push_back({p.position,dir,p.crystal.core,p.crystal.Accent(),p.crystal.Spread(),false});
                            }
                            p.fuse.Release(false,p.lastAge);
                        }else if(p.lastAge+dt>=p.fuse.delay){
                            // Timed explosions may have already removed the missile this frame.
                            p.lastAge+=dt;
                            p.fuse.Release(false,p.lastAge);
                        }
                    }
                    if(p.fuse.released && p.pulse.Flash())sparks.push_back({p.position,{},p.crystal.core,p.crystal.Accent(),0.f,true});
                    if(p.fuse.released && !p.delivered && !p.spells.empty()){
                        p.id=pair.first;
                        p.delivered=true;
                        ready.push_back(p);
                        p.spells.clear();
                    }
                    return p.elapsed>p.fuse.delay+1.f;
                });
            }
            for(const auto& spark:sparks){
                if(spark.flash){
                    VisualFx::OverlayBurst(spark.pos,spark.mat,.38f);
                    if(spark.accent!=spark.mat)VisualFx::Overlay(spark.pos,{0,0,1},spark.accent,4u,1.f,.12f);
                }else for(float side:{-1.f,1.f})
                    VisualFx::Overlay(spark.pos+spark.dir*(side*.024f),spark.dir*side,
                        side>0?spark.mat:spark.accent,1u,spark.speed,.085f);
            }
            for (auto& p:ready) {
                auto* victim=p.victim ? RE::TESForm::LookupByID<RE::Actor>(p.victim) : nullptr;
                Triggers::RememberHit(p.position);
                ApplyImpactBurst(Essence::PlayerActor(),p.spells,p.position,victim,WeaponForm::Sling,p.material);
                Triggers::ReportImpact();
                static std::atomic_uint releases[2]{};
                if(releases[p.crystal.left]++<16)REX::INFO("[ARC7] dispatch id={:08X} left={} age={} spells={} primary={:08X} core={} mat={} victim={:08X} contact={}",
                    p.id,p.crystal.left,p.lastAge,p.spells.size(),p.spells.front()->GetFormID(),p.crystal.core,p.material,p.victim,p.contact);
            }
        }

		bool BoltImpact(RE::Projectile* a_proj)
		{
			if (!a_proj) {
				return false;
			}
			Bolt       bolt;
			RE::Actor* victim = nullptr;
			std::string what;  // 2026-12-14: bolts end ~6 ms out of the muzzle; name what they hit
			{
				std::scoped_lock lock(g_boltLock);
				const auto it = g_bolts.find(a_proj->GetFormID());
				if (it == g_bolts.end()) {
					return false;
				}
				// 2026-12-15: as a Missile the round calls ProcessImpacts with an empty list
				// (seen 9 ms after launch); that is not a hit, and ending the bolt there
				// stopped it dead. Only a real impact ends it.
				if (a_proj->impacts.empty()) {
					static std::atomic<int> logged{ 0 };
					if (logged.fetch_add(1) < 5) {
						REX::INFO("[LiveProjectile] bolt {:08X}: ProcessImpacts with no impact ignored (flying {:.1f} m from launch).",
							a_proj->GetFormID(), a_proj->GetPosition().GetDistance(it->second.from));
					}
					return false;
				}
				if ((it->second.chainEmitters || HasImpactBurst(it->second.form) || CustomImpact(it->second.spells)) && std::ranges::all_of(a_proj->impacts, [&](const auto& impact) {
					return impact.collidee == a_proj->shooterHandle;
				})) {
					return false;
				}
				for (const auto& impact : a_proj->impacts) {
					if (what.size() < 400) {
						auto*       hit = ResolveRefrHandle(impact.collidee);
						auto        base = hit ? hit->GetBaseObject() : RE::NiPointer<RE::TESBoundObject>{};
						const char* edid = base ? base->GetFormEditorID() : nullptr;
						what += std::format(" [{}{:08X} '{}' layer {} at ({:.2f}, {:.2f}, {:.2f})]",
							impact.collidee == a_proj->shooterHandle ? "shooter " : "",
							hit ? hit->GetFormID() : 0u, edid ? edid : "", static_cast<int>(impact.collisionLayer.get()),
							impact.location.position.x, impact.location.position.y, impact.location.position.z);
					}
					if (impact.collidee == a_proj->shooterHandle) {
						continue;
					}
					auto* refr = ResolveRefrHandle(impact.collidee);
					auto* actor = refr ? refr->As<RE::Actor>() : nullptr;
					if (actor && actor != it->second.caster && !actor->IsDead() &&
						std::ranges::find(it->second.struck, actor->GetFormID()) == it->second.struck.end()) {
						victim = actor;
						break;
					}
				}
				if(it->second.chainEmitters) {
                    for(const auto& item:a_proj->impacts) {
                        if(item.collidee==a_proj->shooterHandle) continue;
                        auto* ref=ResolveRefrHandle(item.collidee);
                        auto* actor=ref?ref->As<RE::Actor>():nullptr;
                        const auto pt=item.location.position;
                        auto* cell=it->second.caster->parentCell;
                        if(cell && std::isfinite(pt.Dot(pt)))
                            chainImpacts.push_back({it->second.spells,pt,actor?actor->GetFormID():0u,
                                cell->GetFormID(),it->second.chainEmitters,a_proj->GetFormID()});
                        break;
                    }
                }
                bolt = std::move(it->second);
				g_bolts.erase(it);
			}
			if (bolt.stage == 1) {
				std::scoped_lock lock(g_burstLock);
				g_bursts.push_back({ RE::NiPointer<RE::TESObjectREFR>(a_proj), bolt.heading });
			}
			if(bolt.chainEmitters) return true;
            const auto flown = a_proj->GetPosition().GetDistance(bolt.from);
			if (HasImpactBurst(bolt.form) || CustomImpact(bolt.spells)) {
				ApplyImpactBurst(bolt.caster, bolt.spells, victim ? victim->GetPosition() : a_proj->GetPosition(),
					victim, bolt.form, bolt.material);
			} else if (victim) {
				for (auto* spell : bolt.spells) {
					(void)VmBridge::CastSpell(bolt.caster, spell, victim);
				}
				REX::INFO("[LiveProjectile] bolt {:08X} hit {:08X} after {:.1f} m.", a_proj->GetFormID(), victim->GetFormID(), flown);
			} else {
				REX::INFO("[LiveProjectile] bolt {:08X} hit a wall after {:.1f} m{}; impacts:{}", a_proj->GetFormID(), flown,
					bolt.struck.empty() ? " (missed)" : "", what.empty() ? " none" : what);
			}
			return true;
		}

		void Claim(RE::Projectile* a_proj, bool initializing = false)
		{
			if (!a_proj) {
				return;
			}
			if (Brewing::RoundBlast(a_proj->ammoSource)) return;
			if (!IsOurShot(a_proj) && !(WarpStrike::Armed() && IsPlayerShipShot(a_proj))) {
				return;
			}
			g_nativeSplitGate.Observe(a_proj->GetFormID(), reinterpret_cast<std::uintptr_t>(a_proj), initializing);
			if (g_nativeSplitGate.Consumed(a_proj->GetFormID())) {
				RemoveShot(a_proj);
				return;
			}
			const auto role = GunShotRole(a_proj, initializing);
			if (role == GunShot::kRemove) {
				RemoveShot(a_proj);
				return;  // nothing rides on a shot that is not there
			}
			if (role == GunShot::kBolt || role == GunShot::kWait) {
				// The round is the spell's missile: it keeps its look and flight but carries no
				// damage, explosion or effect of its own. The spell lands only on the actor it
				// reaches (BoltImpact / FlyBolts), never where the round happens to end.
				a_proj->damage = 0.0f;
				a_proj->explosion = nullptr;
				a_proj->avEffect = nullptr;
				return;
			}
			const bool magitechShell = IsMagitechShell(a_proj);
			const bool magitechMix = magitechShell && !MagiTechRuntime::LoadoutPatch().Empty();
			const bool runes = ChargedRunes::Active();
			const bool hydra = Hydra::Active();
			const bool clusterBomb = ClusterBomb::Active();
			const bool piercing = Piercing::Active();
			const bool forking = Forking::Active();
			const bool splitter = Splitter::Active();
			const bool devouringChaos = DevouringChaos::Active();
			const bool gravityMatrix = GravityMatrix::Active();
			const bool energyLeach = EnergyLeach::Active();
			const bool groundburst = Groundburst::Active();
			const bool shadowphase = Shadowphase::Active();
			const bool seeking = Seeking::Active();
			const bool grenade = LobbingGrenade::Active();
			if (!Config::Get().LiveProjectileEnabled() && !Config::Get().RicochetEnabled() &&
			    !runes && !hydra && !clusterBomb && !piercing && !forking && !splitter &&
			    !devouringChaos && !gravityMatrix && !energyLeach && !groundburst && !shadowphase && !seeking && !grenade &&
			    g_armed.Empty() && g_queue.empty() && !WarpStrike::Armed() && !magitechMix &&
			    !magitechShell) {
				return;
			}

			const auto id = a_proj->GetFormID();
			if (!id) {
				return;
			}

			if (magitechShell) {
				MagiTechRuntime::BindShell(id);
			}

			if (WarpStrike::Armed() && g_wrap.find(id) == g_wrap.end()) {
				g_wrap[id] = WrapShot{ a_proj->GetPosition(), false };
				Remember(id);
			}

			if (runes && !ChargedRunes::Has(id)) {
				ChargedRunes::Attach(id, a_proj->GetPosition());
			}
			if (hydra && !Hydra::Has(id)) {
				Hydra::Attach(id, 1);
			}
			if (clusterBomb || forking || splitter || ClusterBomb::Has(id) || Forking::Has(id) || Splitter::Has(id)) {
				TrackNativeThermal(a_proj);
			}
			if (clusterBomb && !ClusterBomb::Has(id)) {
				ClusterBomb::Attach(id, 1);
			}
			if (piercing && !Piercing::Has(id)) {
				Piercing::Attach(id);
			}
			if (forking && !Forking::Has(id)) {
				Forking::Attach(id, 1);
			}
			if (splitter && !Splitter::Has(id)) {
				Splitter::Attach(id, 1, a_proj->GetPosition());
			}
			if (devouringChaos && !DevouringChaos::Has(id)) {
				DevouringChaos::Attach(id);
			}
			if (gravityMatrix && !GravityMatrix::Has(id)) {
				GravityMatrix::Attach(id);
			}
			if (energyLeach && !EnergyLeach::Has(id)) {
				EnergyLeach::Attach(id);
			}
			if (groundburst && !Groundburst::Has(id)) {
				Groundburst::Attach(id);
			}
			if (shadowphase && !Shadowphase::Has(id)) {
				Shadowphase::Attach(id);
			}
			if (seeking && !Seeking::Has(id)) {
				Seeking::Attach(id, 1.0f);
			}
			if (grenade && !LobbingGrenade::Has(id)) {
				auto dir = a_proj->velocity;
				float speed = dir.Unitize();
				if (speed <= 0.0f) {
					dir = a_proj->movementDirection;
					speed = dir.Unitize();
					if (speed <= 0.0f) {
						dir = { 0.0f, 1.0f, 0.0f };
						speed = 800.0f;
					}
				}
				if (LobbingGrenade::SteerLaunch(id, dir, speed)) {
					a_proj->velocity = dir * speed;
					a_proj->movementDirection = dir;
				}
				if (Config::Get().LobbingGrenadeBounce()) {
					ShotPatchDef arm;
					arm.ricochet = true;
					Ricochet::Register(id, arm);
				}
			}

			if (auto it = g_live.find(id); it != g_live.end()) {
				if (NonLethal::Active() || Rad::Active()) {
					if (it->second.damage < 0.0f) {
						it->second.damage = a_proj->damage;
					}
					a_proj->damage = 0.0f;
				}
				StampInstance(a_proj, it->second);
				return;
			}

			auto spec = magitechShell ? MagiTechRuntime::LoadoutPatch() : TakePatch();
			if (spec.Empty() && !NonLethal::Active() && !Rad::Active() && !runes && !hydra &&
			    !magitechShell) {
				return;
			}

			if (NonLethal::Active() || Rad::Active()) {
				if (spec.damage < 0.0f) {
					spec.damage = a_proj->damage;
				}
				a_proj->damage = 0.0f;
			}

			g_live[id] = spec;
			Remember(id);
			StampInstance(a_proj, spec);
			Ricochet::Register(id, spec);
			if (!Seeking::Has(id) && spec.homingBlend > 0.01f) {
				Seeking::Attach(id, spec.homingBlend);
			}

			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[LiveProjectile] claimed {:08X} mat='{}' layer='{}' av='{}' mgef='{}' dmg={} speed={} range={} ricochet={}",
					id,
					spec.material,
					spec.collisionLayer,
					spec.damageAV,
					spec.effect,
					spec.damage,
					spec.speedMult,
					spec.range,
					spec.ricochet);
			}
		}

		struct FlightEffect
		{
			RE::NiPoint3 previous{};
			float radius{}, dps{}, remaining{}, visualDelay{}, spread{}, maxRadius{};
			bool flame{};
			float outlineDelay{};
			std::uint32_t material{};
			Device::Delivery::Kind kind{Device::Delivery::Kind::None};
		};

		// Integrate the original flying unit's damage rate along the engine
		// missile path. No extra flying body or delayed touch cast.
		void SweepFlight(FlightEffect& effect, RE::Projectile* proj, const RE::NiPoint3& end, float dt)
		{
			if (effect.remaining <= 0.f) return;
			const auto from = effect.previous;
			auto dir = end - from;
			const float length = dir.Unitize();
			if (!std::isfinite(length)) return;
			effect.previous = end;
			if (dt <= 0.f) dt = length / std::max(.01f, VecLen(proj->velocity));
			dt = std::min({dt, effect.remaining, .1f});
			effect.remaining -= dt;
			if (!(length > .001f) || length > 200.f || !(dt > 0.f)) return;
			auto* ref = ResolveRefrHandle(proj->shooterHandle);
			auto* caster = ref ? ref->As<RE::Actor>() : nullptr;
			if (!caster) return;
			const auto center = (from + end) * .5f;
			const float startRadius=effect.radius;
			if (effect.spread>0.f) effect.radius=std::min(effect.maxRadius,startRadius+length*effect.spread);
			const float search = length * .5f + (effect.flame ? 2.5f : 1.f) * effect.radius + 1.f;
			auto point = [](const RE::NiPoint3& p) -> WeaveSpatial::Point { return {p.x,p.y,p.z}; };
			WeaveMesh::Basis axes{};
			if (effect.flame) {
				if (!Has3D(proj)) return;
				const auto f = point(dir);
				auto r = WeaveMesh::Cross(f,std::abs(f.z)<.95 ? WeaveSpatial::Point{0,0,1} : WeaveSpatial::Point{0,1,0});
				r = r*(1/std::sqrt(r.Dot(r)));
				axes = {f,r,WeaveMesh::Cross(r,f)};
				if ((effect.outlineDelay-=dt)<=0.f) {
					effect.outlineDelay=.033f;
					for (const auto& p : axes.Evaluate({point(end),effect.radius}).vertices)
						VisualFx::Overlay({float(p.x),float(p.y),float(p.z)},dir,effect.material,1u,.1f,.045f);
				}
			}
			effect.visualDelay -= dt;
			for (auto* actor : Targeting::HostilesNearPoint(caster, center, search)) {
				auto rel = actor->GetPosition() - from;
				rel.z += .85f;
				const float along = rel.Dot(dir);
				const float width=std::min(effect.radius,startRadius+effect.spread*std::clamp(along,0.f,length));
				const float fraction = effect.flame ?
					float(WeaveMesh::Exposure(axes,{},point(end-from),point(rel),startRadius,
						length*std::max(effect.spread,0.f),effect.maxRadius)) :
					Device::Delivery::Exposure(length, along, (rel - dir * along).SqrLength(), width);
				const float damage = effect.dps * dt * fraction;
				if (!(damage > 0.f)) continue;
				Kinetics::ApplyDamage(actor, damage);
				Kinetics::Track(actor, caster);
				(void)Havok::Impulse(actor, dir * (damage * .35f));
				if (effect.visualDelay <= 0.f) {
					MaterialFx::EmitDebris(actor->GetPosition(), effect.material, .18f);
					if (effect.kind != Device::Delivery::Kind::None) Audio::Play(effect.kind == Device::Delivery::Kind::Cograil ? "cograil_hit" : "starspike_hit", actor->GetPosition(), false);
					effect.visualDelay = .15f;
				}
			}
		}

		// Split siblings share the parent's first-contact payload. Keep no
		// pointer to a pooled spell, since its slot can be reused in flight.
		struct SplitContact {
			std::string source, summon, school, material;
			RE::TESFormID cellSpell{};
			SpellCraft::ContactEffect paired;
			std::vector<SpellCraft::ContactEffect> contacts;
			int radius{}, damage{};
			bool delivered{}, launched{};
		};
		struct GuidedRecord
		{
			std::vector<GuidedRecord> layers;
			SpellCraft::ContactEffect component;
			GuidedRecord* findLayer(ProjectileModifiers::Kind k) {
				if (modifier==k) return this;
				for (auto& layer:layers) if (layer.modifier==k) return &layer;
				return nullptr;
			}
			WeaveGrowth::Leader filament{};
			ProjectileModifiers::Kind modifier{ProjectileModifiers::Kind::None};
			RE::Projectile* instance{}; // identity only, resolve by ID on every tick
			RecordMotion::Settings settings;
			RecordMotion::Contacts contacts;
			RecordMotion::Helix<RE::NiPoint3> spiral;
			float radius{}, turns{};
			FlightEffect effect;
			Seeking::Guidance guidance;
			RE::NiPoint3 launch{};
			float orbitLeft{}, life{15.f};
			float extent{1.f}, secondary{1.f}, age{}, cooldown{}, charge{1.f};
			bool split{}, cracked{}, spent{}, phased{};
			bool trace{}, homed{}, orbited{}, released{};
			RE::NiPoint3 start{};
			RE::TESFormID latch{};
			RecordMotion::Loft loft;
			RecordMotion::SplitTravel travel;
			RE::NiPoint3 previous{};
			std::shared_ptr<SplitContact> family;
		};
		std::unordered_map<RE::TESFormID,GuidedRecord> g_guidedRecords;

		using OrbKind = ProjectileModifiers::Kind;
		struct BranchShot
		{
            RE::TESObjectCELL* cell{};
            RE::TESFormID destination{};
			RE::TESFormID owner{}, spell{};
			RE::NiPoint3 origin{}, dir{};
			std::string recipe;
			float delay{}, range{}, scale{}, divergence{}, launchSpeed{};
            std::uint64_t ticket{};
			int index{};
			bool hydra{}, chainEcho{};
			OrbKind kind{OrbKind::None};
			RE::TESFormID parent{};
			RE::Projectile* instance{}; // identity only
			std::shared_ptr<SplitContact> family;
		};
		std::vector<BranchShot> g_branches, g_launches;
        std::mutex launchMutex;
        std::size_t LaunchCount() {
            std::scoped_lock lock(launchMutex);
            return g_launches.size();
        }


		struct Embedded {
			RE::TESFormID owner{}, host{};
			RE::NiPoint3 anchor{};
			float radius{}, life{}, next{};
			std::uint32_t material{};
		};
		std::vector<Embedded> g_embedded;

		// Engine casts are queued. Match the child's SPEL and shooter at PMIS
		// initialization, then move the real body to the split point.
		bool PlaceBranch(RE::Projectile* proj, RE::SpellItem* spell, BranchShot& placed)
		{
			if (!LaunchCount()) return false;
			auto* ref = ResolveRefrHandle(proj->shooterHandle);
			if (!ref) return false;
			std::unique_lock lock(launchMutex);
            for (auto it=g_launches.begin(); it!=g_launches.end(); ++it) {
				if (it->owner!=ref->GetFormID() || it->spell!=spell->GetFormID()) continue;
				if (it->kind==OrbKind::Twining) {
					auto parent=g_guidedRecords.find(it->parent);
					auto* lead=RE::TESForm::LookupByID<RE::Projectile>(it->parent);
					if (parent!=g_guidedRecords.end() && lead && lead==it->instance && parent->second.instance==lead) {
						it->origin=lead->GetPosition();
						auto axis=lead->velocity;
						if (axis.Unitize()>.001f) it->dir=axis;
					}
				}
				const float retention=it->kind==OrbKind::Splitter ? Config::Get().SplitterVelocityRetention() : 1.f;
				// PMIS initialization precedes the engine's first velocity update.
                float speed=it->launchSpeed>0 ? it->launchSpeed : VecLen(proj->velocity);
                if (!(speed>.01f)) {
                    const auto base=proj->GetBaseObject();
                    const auto* record=base ? base->As<RE::BGSProjectile>() : nullptr;
                    if (!record || !(record->data.speed>.01f) || !std::isfinite(record->data.speed)) continue;
                    speed=record->data.speed;
                }
                const auto velocity=it->dir*(speed*retention);
				proj->data.location=it->chainEcho ? it->origin : it->origin+it->dir*.18f;
				proj->velocity=velocity;
				proj->movementDirection=it->dir;
				if (it->cell && !it->chainEcho) REX::INFO("[Cosmic] PMIS {:08X} launch z={:.2f} vz={:.2f}",proj->GetFormID(),proj->GetPosition().z,velocity.z);
                placed=std::move(*it);
				g_launches.erase(it);
                lock.unlock();
				if (placed.family) placed.family->launched=true;
				if (auto lead=g_guidedRecords.find(placed.parent); lead!=g_guidedRecords.end() && lead->second.trace)
					REX::INFO("[Mix] child PMIS {:08X} parent={:08X} speed={:.2f}",proj->GetFormID(),placed.parent,VecLen(velocity));
				(void)Havok::Drive(proj,velocity);
				return true;
			}
			return false;
		}

		void LaunchGroup(RE::Actor* caster, RE::Projectile* proj, GuidedRecord& state,
			const RE::NiPoint3& point, RE::NiPoint3 axis, const SpellCraft::Traits& traits)
		{
			if (state.split || traits.branchPayload.empty() || !(axis.Unitize()>.001f)) return;
			const auto& cfg=Config::Get();
			const bool cluster = traits.paired.tuning.variant=="Cluster";
			const auto kind=cluster ? OrbKind::Cluster : state.modifier;
			const auto& tune=cluster ? traits.paired.tuning : traits.tuning;
			unsigned requested=1;
			float spread=0.f;
			switch (kind) {
			case OrbKind::Splitter:
				if (!cfg.SplitterEnabled()) return;
				requested=cfg.SplitterSplitCount();
				spread=cfg.SplitterSpreadAngle()*.008726646f;
				break;
			case OrbKind::Twining:
				if (!cfg.TwiningEnabled()) return;
				break;
			case OrbKind::ChaosBalls:
				if (!cfg.ChaosBallEnabled()) return;
				requested=cfg.ChaosBallPerEmitter();
				spread=cfg.ChaosBallConeSpread();
				break;
			case OrbKind::NeedleShower:
				if (!cfg.NeedleShowerEnabled()) return;
				requested=cfg.NeedleShowerInterruptBurst();
				spread=cfg.NeedleShowerConeSpread();
				break;
			case OrbKind::Cluster:
				requested=cfg.FlightClusterCount();
				spread=cfg.FlightClusterSpread();
				break;
			default: return;
			}
			const int count=ProjectileModifiers::Children(kind,requested,tune.secondary);
			if (g_branches.size()+LaunchCount()+count>64) return;
			state.split=true;
			const auto id=proj->GetFormID();
			// A mixed carrier keeps flying after a split so its other behaviors
			// still get their own timers and exactly one parent collision.
			if (kind==OrbKind::Splitter && traits.mix.empty()) {
				auto* spell=proj->spell->As<RE::SpellItem>();
				const auto source=SpellForms::ProjectileRecipe(spell,proj->GetBaseObject().get());
				if (source.empty()) return;
				state.family=std::make_shared<SplitContact>();
				state.family->source=source;
				state.family->paired=traits.paired;
				state.family->contacts=traits.contacts;
				state.family->school=traits.impactSchool;
				state.family->material=traits.impactMaterial;
				if (traits.cellImpact) state.family->cellSpell=spell->GetFormID();
				state.family->summon=traits.summon;
				state.family->radius=traits.recordRadius;
				state.family->damage=traits.recordDamage;
			}
			for (int i=0;i<count;++i) {
				BranchShot shot;
				shot.kind=kind;
				shot.parent=id;
				shot.instance=proj;
				shot.family=state.family;
				shot.owner=caster->GetFormID();
				shot.origin=point;
				shot.recipe=traits.branchPayload;
				shot.range=FromLegacyUnits(cfg.SplitterSeekRange());
				shot.index=i;
				shot.scale=RecordMotion::Share(count,kind==OrbKind::Splitter ? cfg.SplitterEnergyShare() :
					kind==OrbKind::Twining ? cfg.TwiningShare() : 1.f);
				const bool ring=kind==OrbKind::Splitter || kind==OrbKind::Cluster;
				const float phase=ring ? 6.2831853f*i/count : RecordMotion::StrandPhase(id,i);
				const float angle=std::clamp(spread*tune.extent,0.f,1.48f);
				shot.dir=RecordMotion::Cone(axis,ring ? angle : RecordMotion::StrandAngle(i,count,angle),phase);
				if (kind==OrbKind::NeedleShower) {
					shot.delay=.055f*i;
					shot.origin+=axis*.25f;
					shot.divergence=angle;
				}
				g_branches.push_back(std::move(shot));
			}
		}

		void Branch(RE::Actor* caster, GuidedRecord& s, const RE::NiPoint3& point,
			RE::NiPoint3 dir, const SpellCraft::Traits& traits)
		{
			const auto& cfg=Config::Get();
			const bool hydra=s.modifier==OrbKind::Hydra;
			const bool fork=s.modifier==OrbKind::Forking;
			const bool ice=s.modifier==OrbKind::ColdSpiral;
			const bool meteor=s.modifier==OrbKind::Meteorite;
			if (s.split || traits.branchPayload.empty() || !(dir.Unitize()>.001f) ||
				!(ice ? cfg.SpiralEnabled() : meteor ? cfg.MeteorEnabled() : hydra ? cfg.HydraEnabled() : fork ? cfg.ForkingEnabled() : cfg.ClusterBombEnabled())) return;
			s.split=true;
			const auto n=ice ? 3u : meteor ? cfg.MeteorShards() : hydra ? cfg.HydraHeadCount() : fork ? cfg.ForkingHeadCount() : cfg.ClusterBombSubCount();
			const int count=std::clamp(int(std::lround(n*(ice ? 1.f : s.secondary))),1,8);
			const float angle=ice || meteor ? 1.6f : (fork ? cfg.ForkingSpreadAngle() : cfg.ClusterBombSpreadAngle())*s.extent*.017453293f;
			const float range=FromLegacyUnits(hydra ? cfg.HydraSeekRange()*s.extent :
				fork ? cfg.ForkingSeekRange() : cfg.ClusterBombSeekRange());
			const float share=std::floor(20.f/count)*.05f;
			for (int i=0; i<count && g_branches.size()<64; ++i) {
				BranchShot shot;
				shot.owner=caster->GetFormID();
				shot.origin=point;
				if (hydra) {
					const float azimuth=6.2831853f*i/count;
					shot.origin+=dir*.45f+RE::NiPoint3{.35f*std::cos(azimuth),.35f*std::sin(azimuth),.6f};
				}
				shot.recipe=traits.branchPayload;
				shot.range=range;
				shot.hydra=hydra;
				shot.index=i;
				shot.delay=hydra ? i*cfg.HydraCascadeDelay() : 0.f;
				shot.scale=hydra ? cfg.HydraHeadStrength() : fork ? std::min(share,cfg.ForkingHeadStrength()) : share;
				if (ice || meteor) {
					// Scatter around the surface normal, even on floors and ceilings.
					const float azimuth=6.2831853f*i/count;
					auto side=RecordMotion::Fan(dir,1.57079633f);
					const RE::NiPoint3 cross{dir.y*side.z-dir.z*side.y,dir.z*side.x-dir.x*side.z,dir.x*side.y-dir.y*side.x};
					shot.dir=dir*.55f+side*std::cos(azimuth)+cross*std::sin(azimuth);
					shot.dir.Unitize();
					shot.scale=std::max(.05f,std::floor(20.f*(ice ? .6f : cfg.MeteorShardShare())/count)*.05f);
				} else shot.dir=RecordMotion::Fan(dir,count==1 ? 0.f : angle*(float(i)/(count-1)-.5f));
				g_branches.push_back(std::move(shot));
			}
		}

		struct LavaPool {
			RE::TESFormID owner;
			RE::NiPoint3 point;
			float radius, life, next;
			std::uint32_t material;
            RE::TESObjectCELL* cell{};
            float damage{4.f};
        };
        std::vector<LavaPool> g_lava;

		void PulseAt(RE::Actor* caster, const RE::NiPoint3& point, float radius, float damage, std::uint32_t mat)
		{
			VisualFx::OverlayBurst(point,mat,std::clamp(radius*.2f,.15f,1.5f));
			for (auto* actor : Targeting::HostilesNearPoint(caster,point,radius)) {
				const float distance=VecLen(actor->GetPosition()-point);
				const float amount=damage*std::clamp(1.f-.75f*distance/radius,0.f,1.f);
				Kinetics::ApplyDamage(actor,amount);
				Kinetics::Track(actor,caster);
			}
		}

#include "Cosmic.inl"
#include "ChainMagic.inl"
#include "ChainDrive.inl"

		void TickBranches(float dt)
		{
			{ std::scoped_lock lock(launchMutex); std::erase_if(g_launches,[dt](BranchShot& shot){return (shot.delay-=dt)<=0.f;}); }
			std::erase_if(g_embedded,[dt](Embedded& pin) {
				auto* owner=RE::TESForm::LookupByID<RE::Actor>(pin.owner);
				if (!owner || (pin.life-=dt)<=0.f) return true;
				if ((pin.next-=dt)>0.f) return false;
				pin.next=.35f;
				if (pin.host) {
					auto* host=RE::TESForm::LookupByID<RE::Actor>(pin.host);
					if (!host || host->IsDead()) return true;
					PulseAt(owner,host->GetPosition()+pin.anchor,pin.radius,4.f,pin.material);
				} else PulseAt(owner,pin.anchor,pin.radius,4.f,pin.material);
				return false;
			});
			std::erase_if(g_lava,[dt](LavaPool& pool){
				auto* caster=RE::TESForm::LookupByID<RE::Actor>(pool.owner);
				if (!caster || (pool.cell && pool.cell!=caster->parentCell) || (pool.life-=dt)<=0.f) return true;
				if ((pool.next-=dt)<=0.f) {
					pool.next=.5f;
					PulseAt(caster,pool.point,pool.radius,pool.damage,pool.material);
				}
				return false;
			});
			// Dispatch outside the missile map walk. Initialization may reenter.
			std::vector<BranchShot> jobs;
			jobs.swap(g_branches);
			for (auto& shot : jobs) {
				if ((shot.delay-=dt)>0.f) {
					g_branches.push_back(std::move(shot));
					continue;
				}
				auto* caster=RE::TESForm::LookupByID<RE::Actor>(shot.owner);
				if (!caster || LaunchCount()>=64 || (shot.cell && (caster->parentCell!=shot.cell || caster->IsDead()))) continue;
				auto targets=shot.cell ? std::vector<RE::Actor*>{} : Targeting::HostilesNearPoint(caster,shot.origin,shot.range);
				if (targets.empty() && shot.hydra) continue;
				auto* spell=SpellForms::Craft(shot.recipe,0,caster,shot.scale);
				if (!spell) continue;
				RE::TESObjectREFR* target=targets.empty() ? Targeting::PickSpellTarget(caster,spell) :
					targets[shot.index%targets.size()];
				if (shot.cell) {
                    auto* anchor=RE::TESForm::LookupByID<RE::Actor>(shot.destination);
                    if (shot.chainEcho && !ChainMagic::valid(caster,anchor)) continue;
                    if (anchor && anchor->parentCell==shot.cell && !anchor->IsDead()) target=anchor;
                }
                if (!target || target==caster) continue;
				if (shot.kind==OrbKind::NeedleShower) {
					auto aim=target->GetPosition()+RE::NiPoint3{0,0,.85f}-shot.origin;
					if (aim.Unitize()>.1f)
						shot.dir=RecordMotion::Cone(aim,shot.divergence*.6f,RecordMotion::StrandPhase(shot.parent,shot.index));
					Audio::Play("spiral_icicle",shot.origin,false);
				}
				if (shot.hydra) {
					shot.dir=target->GetPosition()+RE::NiPoint3{0,0,.8f}-shot.origin;
					if (!(shot.dir.Unitize()>.001f)) continue;
					VisualFx::OverlayBurst(shot.origin,0,.4f);
				}
				shot.spell=spell->GetFormID();
				shot.delay=1.f;
				static std::atomic_uint64_t serial{};
                const auto ticket=shot.ticket=++serial;
                { std::scoped_lock lock(launchMutex); g_launches.push_back(std::move(shot)); }
				SpellForms::NoteCast(spell);
				if (!NativeCast::Apply(caster,spell,target) && !VmBridge::CastSpell(caster,spell,target) ) {
                    std::scoped_lock lock(launchMutex);
                    std::erase_if(g_launches,[ticket](const auto& value){ return value.ticket==ticket; });
                }
			}
		}

		void OrbFlight(GuidedRecord& s, RE::Projectile* proj, RE::Actor* caster, float dt)
		{
			const auto& cfg=Config::Get();
			const auto point=proj->GetPosition();
			const auto branchTraits=[&] {
				auto t=SpellForms::TraitsFor(proj->spell->As<RE::SpellItem>());
				if (s.component.tuning.projectileImpact) {
					t.tuning=s.component.tuning;
					t.impactCost=s.component.cost;
					t.paired={};
				}
				return t;
			};
			s.age+=dt;
			if ((s.modifier==OrbKind::Splitter || s.modifier==OrbKind::ChaosBalls || s.modifier==OrbKind::Twining) &&
				!s.split && proj->spell) {
				const auto step=VecLen(point-s.previous);
				s.previous=point;
				if (s.orbitLeft>0.f) return;
				if (s.modifier!=OrbKind::Splitter ||
					s.travel.Advance(step,FromLegacyUnits(cfg.SplitterSplitDistance())*s.secondary))
					LaunchGroup(caster,proj,s,point,proj->velocity,branchTraits());
			} else if (s.modifier==OrbKind::VineOrb && cfg.VineOrbEnabled() && !s.spent && !s.latch && (s.cooldown-=dt)<=0.f) {
				s.cooldown=.08f;
				const auto nearby=Targeting::HostilesNearPoint(caster,point,FromLegacyUnits(cfg.VineOrbVineLatch())*s.extent);
				if (!nearby.empty()) {
					s.latch=nearby.front()->GetFormID();
					VineOrb::Latch(caster,nearby.front(),s.secondary);
				}
			} else if (s.modifier==OrbKind::ColdSpiral && cfg.SpiralEnabled() && (s.cooldown-=dt)<=0.f) {
				s.cooldown=.15f;
				const float radius=FromLegacyUnits(cfg.SpiralVortexRadius())*s.extent;
				for (auto* actor : Targeting::HostilesNearPoint(caster,point,radius)) {
					auto pull=point-actor->GetPosition();
					if (pull.Unitize()>.05f) (void)Havok::Impulse(actor,pull*cfg.SpiralVortexPull());
				}
			} else if (s.modifier==OrbKind::ElectricOrb && cfg.ElectricEnabled() && s.charge>0.f) {
				s.charge=std::max(0.f,s.charge-dt*cfg.ElectricLeakRate()/std::max(1.f,cfg.ElectricChargeCapacity()));
				if ((s.cooldown-=dt)<=0.f) {
					s.cooldown=std::max(.1f,cfg.ElectricPulsePeriod()/s.secondary);
					ElectricOrb::PulseAt(caster,point,s.extent,s.charge,false);
				}
			} else if (s.modifier==OrbKind::Saw && s.effect.remaining>0.f) {
				s.effect.dps*=std::exp(-cfg.SawSpinDrag()*dt);
			} else if (s.modifier==OrbKind::Forking && !s.split && cfg.ForkingEnabled() && proj->spell) {
				if (s.age>=cfg.ForkingSplitDelay() ||
					!Targeting::HostilesNearPoint(caster,point,FromLegacyUnits(cfg.ForkingProximityRange())).empty())
					Branch(caster,s,point,proj->velocity,branchTraits());
			} else if (s.modifier==OrbKind::LightningOrb && cfg.LightningEnabled() &&
				s.charge>0.f && (s.filament.tip.target || (s.cooldown-=dt)<=0.f)) {
				s.cooldown=.08f;
				const float range=FromLegacyUnits(cfg.LightningArcRange())*s.extent;
				const auto targets=Targeting::HostilesNearPoint(caster,point,range);
				const auto target=std::find_if(targets.begin(),targets.end(),[&](RE::Actor* a){
					return a && (!s.filament.tip.target || a->GetFormID()==s.filament.tip.target);
				});
				if(target==targets.end()) {s.filament={};return;}
				auto* actor=*target;
				const float transfer=std::min(s.charge,std::clamp(cfg.LightningArcTransfer(),0.f,1.f));
				if (!(transfer>0.f) || !AstralFire::GrowOrb(s.filament,caster,actor,point,range,dt,s.effect.material,transfer)) return;
				s.charge-=transfer;
				Kinetics::ApplyDamage(actor,12.f*transfer*cfg.LightningArcDamage());
				Kinetics::Track(actor,caster);
				Audio::Play("lightning_arc",point,false);
				s.cooldown=std::max(.08f,cfg.LightningArcCooldown()/s.secondary);
			} else if (s.modifier==OrbKind::MagmaOrb && cfg.MagmaEnabled() && !s.cracked &&
				s.age>=cfg.MagmaLifetime()*(1.f-cfg.MagmaCrackFraction())) {
				s.cracked=true;
				s.effect.dps*=2.f;
				Audio::Play("magmaorb_crack",point,false);
				MaterialFx::EmitDebris(point,s.effect.material,.6f);
			}
		}

		void OrbHit(OrbKind kind, GuidedRecord& s, RE::Actor* caster, RE::Projectile* proj, const FieldDelivery::Impact& hit,
			const RE::NiPoint3& normal)
		{
			const auto& cfg=Config::Get();
			const auto point=hit.point;
			switch (kind) {
			case OrbKind::DragonBreath:
				if (cfg.DragonBreathEnabled()) {
					PulseAt(caster,point,FromLegacyUnits(cfg.DragonBreathLingerRadius())*s.extent,14.f*s.secondary,hit.material);
					Audio::Play("dragonbreath_collapse",point,false);
				}
				break;
			case OrbKind::FlameLance:
				if (cfg.FlameLanceEnabled()) {
					const float speed=std::clamp(VecLen(proj->velocity)/40.f,.25f,1.5f);
					PulseAt(caster,point,FromLegacyUnits(cfg.FlameLanceImpactRadius())*s.extent,
						(10.f+16.f*speed*speed)*s.secondary,hit.material);
					Audio::Play("flamelance_collapse",point,false);
				}
				break;
			case OrbKind::VineOrb:
				if (cfg.VineOrbEnabled()) {
					const float radius=FromLegacyUnits(cfg.VineOrbVineLatch())*s.extent;
					const auto acid=FLP::Catalog::Lookup("acid").value_or(hit.material);
					for (auto* actor : Targeting::HostilesNearPoint(caster,point,radius)) {
						if (!s.latch) {
							s.latch=actor->GetFormID();
							VineOrb::Latch(caster,actor,s.secondary);
						}
						MaterialFx::Soak(actor,acid,80.f,false);
					}
					PulseAt(caster,point,radius,18.f,acid);
					s.spent=true;
				}
				break;
			case OrbKind::Mortar:
				if (cfg.MortarEnabled())
					PulseAt(caster,point,FromLegacyUnits(cfg.MortarSplashRadius())*s.secondary,30.f,hit.material);
				break;
			case OrbKind::LobbingGrenade:
				if (cfg.LobbingGrenadeEnabled() && !s.spent) {
					PulseAt(caster,point,FromLegacyUnits(cfg.LobbingGrenadeProximityRange()),25.f,hit.material);
					s.spent=true;
				}
				break;
			case OrbKind::ColdSpiral:
			case OrbKind::Meteorite: {
				const bool ice=s.modifier==OrbKind::ColdSpiral;
				if (!(ice ? cfg.SpiralEnabled() : cfg.MeteorEnabled())) break;
				const float radius=FromLegacyUnits(ice ? cfg.SpiralVortexRadius() : cfg.MeteorPullRange())*s.extent;
				PulseAt(caster,point,radius,ice ? 15.f : 26.f,hit.material);
				Audio::Play(ice ? "spiral_break" : "meteor_crater",point,false);
				if (!ice && g_lava.size()<32)
					g_lava.push_back({caster->GetFormID(),point,radius*.6f,cfg.MeteorCraterDuration(),.5f,hit.material});
				auto axis=normal;
				if (!(axis.Unitize()>.001f)) axis=proj->velocity*(-1.f);
				Branch(caster,s,point,axis,hit.traits);
				break;
			}
			case OrbKind::Bloom:
				if (cfg.BloomEnabled()) {
					const float fuel=RecordMotion::Fuel(s.age,cfg.BloomDecayTime()*hit.traits.tuning.secondary);
					if (fuel>=cfg.BloomFizzleFraction())
						PulseAt(caster,point,FromLegacyUnits(cfg.BloomRadius())*hit.traits.tuning.extent*std::cbrt(fuel),36.f*fuel,hit.material);
				}
				break;
			case OrbKind::MagmaOrb:
				if (cfg.MagmaEnabled()) {
					const float radius=FromLegacyUnits(cfg.MagmaNovaRadius())*s.extent;
					PulseAt(caster,point,radius,24.f,hit.material);
					Audio::Play("magmaorb_rupture",point,false);
					if (g_lava.size()<32)
						g_lava.push_back({caster->GetFormID(),point,radius*.5f,cfg.MagmaLavaDuration()*s.secondary,.5f,hit.material});
					s.effect.remaining=0.f;
				}
				break;
			case OrbKind::LightningOrb:
				if (cfg.LightningEnabled() && s.charge>0.f) {
					PulseAt(caster,point,FromLegacyUnits(cfg.LightningArcRange())*.4f*s.extent,16.f*s.charge,hit.material);
					s.charge=0.f;
				}
				break;
			case OrbKind::ClusterBomb:
			case OrbKind::Hydra:
			case OrbKind::Forking: {
				auto axis=normal;
				if (!(axis.Unitize()>.001f)) axis=proj->velocity*(-1.f);
				Branch(caster,s,point,axis,hit.traits);
				break;
			}
			default: break;
			}
		}

		void ReleaseModifier(RE::TESFormID id, GuidedRecord& state)
		{
			using Kind = ProjectileModifiers::Kind;
			for (auto& layer:state.layers) ReleaseModifier(id,layer);
			state.layers.clear();
			if (state.modifier == Kind::Rune) ChargedRunes::Discard(id);
			if (state.phased) Shadowphase::ForgetRecord(id);
			state.phased = false;
			state.modifier = Kind::None;
		}

		void TrackRecord(RE::Projectile* proj)
		{
			if (!proj || !proj->spell || !proj->GetFormID() || proj->GetFormType()!=RE::FormType::kPMIS) return;
			auto* spell = proj->spell->As<RE::SpellItem>();
			if (!spell) return;
            const auto bodyRecipe=SpellForms::ProjectileRecipe(spell,proj->GetBaseObject().get());
            if(bodyRecipe.empty()) return;
            ChainDrive::track(proj,spell,bodyRecipe);
			BranchShot placed;
			const bool branch=PlaceBranch(proj,spell,placed);
            const auto traits = SpellForms::TraitsFor(spell);
            if (!branch && traits.passives)
                if (auto* shooter=ResolveRefrHandle(proj->shooterHandle))
                    ChainMagic::launch(shooter->As<RE::Actor>(),traits.passives);
			const auto configure=[&](GuidedRecord& state,const SpellCraft::Traits& traits,bool extra) {
				const auto& motion = traits.motion;
				const auto kind = Device::Delivery::Resolve(traits.tuning.variant);
				const auto& cfg = Config::Get();
				const bool rail = kind == Device::Delivery::Kind::Cograil;
				bool trail = traits.tuning.projectileImpact && Device::Delivery::InFlight(kind) &&
					(rail ? cfg.CograilEnabled() : cfg.StarSpikeEnabled());
				if (trail) {
					const auto cap = rail ? cfg.CograilMaxLive() : cfg.StarSpikeMaxLive();
					const auto count = std::count_if(g_guidedRecords.begin(), g_guidedRecords.end(), [kind](const auto& item) {
						const auto active=[kind](const auto& s){return s.effect.kind==kind && s.effect.remaining>0.f;};
						return active(item.second) || std::ranges::any_of(item.second.layers,active);
					});
					trail = static_cast<std::size_t>(count) < cap;
				}
				const bool spiral = traits.tuning.projectileImpact && traits.tuning.variant == "Spirally" && cfg.SpirallyEnabled();
				const auto* modifier = traits.tuning.projectileImpact && (extra || !Cosmic::swarm(traits)) &&
	                !(!extra && Cosmic::meteor(traits) && traits.tuning.variant=="Meteorite") ? ProjectileModifiers::Find(traits.tuning.variant) : nullptr;
				if (!trail && !spiral && !modifier && (extra || (traits.mix.empty() &&
					(!branch || placed.launchSpeed>0) && !motion.Active()))) return false;
				state.instance = proj;
				state.previous=proj->GetPosition();
				if (modifier) {
					state.modifier = modifier->kind;
					state.extent=traits.tuning.extent;
					state.secondary=traits.tuning.secondary;
					auto& sweep=state.effect;
					sweep.previous=proj->GetPosition();
					sweep.material=FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u);
					if (modifier->kind==OrbKind::ElectricOrb)
						state.cooldown=std::min(.15f,cfg.ElectricPulsePeriod()/state.secondary);
					if (modifier->kind==OrbKind::DragonBreath && cfg.DragonBreathEnabled()) {
						sweep.flame=true;
						sweep.radius=FromLegacyUnits(cfg.DragonBreathRadius())*state.extent;
						sweep.spread=cfg.DragonBreathConeSpread()*state.extent;
						sweep.maxRadius=std::max(sweep.radius,FromLegacyUnits(cfg.DragonBreathLingerRadius())*state.extent);
						sweep.dps=58.f*state.secondary;
						sweep.remaining=state.life;
					} else if (modifier->kind==OrbKind::FlameLance && cfg.FlameLanceEnabled()) {
						sweep.flame=true;
						sweep.radius=FromLegacyUnits(cfg.FlameLanceHitRadius())*state.extent;
						sweep.dps=75.f*state.secondary;
						sweep.remaining=state.life;
					} else if (modifier->kind==OrbKind::ColdSpiral && cfg.SpiralEnabled()) {
						state.radius=FromLegacyUnits(cfg.SpiralRadius())*state.extent;
						state.turns=cfg.SpiralOmega()*.15915494f*state.secondary;
						sweep.radius=FromLegacyUnits(cfg.SpiralIcicleRadius())*state.extent;
						sweep.dps=55.f;
						sweep.remaining=cfg.SpiralLifetime();
					} else if (modifier->kind==OrbKind::Meteorite && cfg.MeteorEnabled()) {
						sweep.radius=FromLegacyUnits(cfg.MeteorRadius())*state.extent;
						sweep.dps=42.f;
						sweep.remaining=cfg.MeteorLifetime();
					} else if (modifier->kind==OrbKind::Saw && cfg.SawEnabled()) {
						sweep.radius=FromLegacyUnits(cfg.SawRadius())*state.extent;
						sweep.dps=96.f*state.secondary;
						sweep.remaining=cfg.SawLifetime();
					} else if (modifier->kind==OrbKind::Flail) {
						sweep.radius=FromLegacyUnits(cfg.FlailRadius())*state.extent;
						sweep.dps=65.f*state.secondary;
						sweep.remaining=cfg.FlailDuration();
					} else if (modifier->kind==OrbKind::MagmaOrb && cfg.MagmaEnabled()) {
						sweep.radius=FromLegacyUnits(cfg.MagmaHeatFieldRadius())*state.extent;
						sweep.dps=12.f;
						sweep.remaining=cfg.MagmaLifetime();
					}
					state.phased = state.modifier == OrbKind::Phase || traits.paired.tuning.variant=="Shadowphase";
					if (state.modifier == OrbKind::Rune || state.phased) {
						auto* shooter = ResolveRefrHandle(proj->shooterHandle);
						const auto owner = shooter ? shooter->GetFormID() : 0u;
						auto launchTraits = traits;
						if (traits.paired.tuning.variant=="Shadowphase") {
							launchTraits.tuning=traits.paired.tuning;
							launchTraits.impactCost=traits.paired.cost;
						}
						const FieldDelivery::Impact launch{proj->GetPosition(), launchTraits,
							FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u)};
						if (state.modifier == ProjectileModifiers::Kind::Rune)
							ChargedRunes::AttachRecord(proj->GetFormID(), owner, launch);
						else Shadowphase::AttachRecord(proj->GetFormID(), owner, launch);
					}
				}
				if (spiral) {
					state.radius = cfg.SpirallyRadius() * traits.tuning.extent;
					state.turns = cfg.SpirallySpinRate() * traits.tuning.secondary;
				}
				state.settings = motion;
				if (trail) {
					auto& effect = state.effect;
					effect.previous = proj->GetPosition();
					effect.kind = kind;
					effect.radius = (rail ? cfg.CograilRadius() : cfg.StarSpikeRadius()) * traits.tuning.extent;
					effect.dps = 2.f * (rail ? cfg.CograilDamage() : cfg.StarSpikeDamage());
					effect.remaining = (rail ? cfg.CograilDuration() : cfg.StarSpikeDuration()) * traits.tuning.secondary;
					effect.material = FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u);
					state.life = std::max(state.life, effect.remaining);
				}
				state.orbitLeft = motion.orbit*.1f;
				state.guidance.turnMul = motion.homing*.01f;
				return true;
			};
			GuidedRecord fresh;
			if (!configure(fresh,traits,false)) return;
			auto& state = g_guidedRecords[proj->GetFormID()];
			state=std::move(fresh);
			state.family=placed.family;
			state.trace=bodyRecipe.find("QA Mix ")!=std::string_view::npos;
			state.start=proj->GetPosition();
			if (state.trace) REX::INFO("[Mix] PMIS {:08X} {} mix={} speed={:.2f} pos={:.2f},{:.2f},{:.2f}",proj->GetFormID(),traits.tuning.variant,traits.mix.size(),VecLen(proj->velocity),state.start.x,state.start.y,state.start.z);
			if (placed.kind==OrbKind::Twining) {
				const auto& cfg=Config::Get();
				auto parent=g_guidedRecords.find(placed.parent);
				auto* leadBody=RE::TESForm::LookupByID<RE::Projectile>(placed.parent);
				if (leadBody && leadBody==placed.instance && parent!=g_guidedRecords.end() && parent->second.instance==leadBody &&
					parent->second.findLayer(OrbKind::Twining)) {
					auto& lead=*parent->second.findLayer(OrbKind::Twining);
					state.radius=lead.radius=cfg.TwiningRadius()*lead.extent;
					state.turns=lead.turns=cfg.TwiningRate()*lead.secondary*.15915494f;
					const auto side=RecordMotion::Cone(placed.dir,1.57079633f,0.f);
					lead.spiral.radial=side;
					state.spiral.radial=side*(-1.f);
					proj->data.location=placed.origin-side*state.radius;
					leadBody->data.location=placed.origin+side*state.radius;
				}
			}
			if (!traits.mix.empty()) {
				auto view=traits;
				view.motion={};
				view.paired={};
				view.mix.clear();
				for (const auto& effect:traits.mix) {
					view.tuning=effect.tuning;
					view.impactCost=effect.cost;
					GuidedRecord layer;
					if (!configure(layer,view,true)) continue;
					layer.component=effect;
					state.life=std::max(state.life,layer.life);
					state.layers.push_back(std::move(layer));
				}
			}
		}

		void TickRecords(float dt)
		{
			Cosmic::tick(dt);
            ChainMagic::tick(dt);
            ChainDrive::tick(dt);
            ChainDrive::weapons(dt);
            TickBranches(dt);
			for (auto it=g_guidedRecords.begin(); it!=g_guidedRecords.end();) {
				auto* proj=RE::TESForm::LookupByID<RE::Projectile>(it->first);
				auto& s=it->second;
				if (!proj || proj!=s.instance || (s.life-=dt)<=0.f) {
					ReleaseModifier(it->first, s);
					it=g_guidedRecords.erase(it);
					continue;
				}
				if (s.modifier==OrbKind::Splitter && s.family && s.family->launched) {
					// Retire only after the engine initialized a real replacement.
					auto* owner=ResolveRefrHandle(proj->shooterHandle);
					it=g_guidedRecords.erase(it);
					if (auto* actor=owner ? owner->As<RE::Actor>() : nullptr) (void)proj->TurnOff(actor,true);
					continue;
				}
				++it;
				auto* ref=ResolveRefrHandle(proj->shooterHandle);
				auto* caster=ref ? ref->As<RE::Actor>() : nullptr;
				if (!caster) continue;
				auto combined=proj->velocity;
				auto direction=proj->movementDirection;
				bool changed=false;
				const auto advance=[&](GuidedRecord& s) {
					if (s.effect.remaining > 0.f) SweepFlight(s.effect, proj, proj->GetPosition(), dt);
					if (s.modifier==OrbKind::None && !s.settings.homing && s.orbitLeft<=0.f && !s.turns) return;
					if (s.modifier!=OrbKind::None && proj->spell) OrbFlight(s,proj,caster,dt);
					// Orbit belongs to the carrier. Never advance it once per layer.
					if (s.component.tuning.projectileImpact && s.orbitLeft>0.f) return;
					const bool flail=s.modifier==OrbKind::Flail && s.effect.remaining>0.f;
					const auto& cfg=Config::Get();
					const bool lob=s.modifier==OrbKind::LobbingGrenade && cfg.LobbingGrenadeEnabled();
					const bool mortar=s.modifier==OrbKind::Mortar && cfg.MortarEnabled();
					if (!s.settings.homing && s.orbitLeft<=0.f && !s.turns && !flail && !lob && !mortar) return;
					auto velocity=combined - s.spiral.lateral;
					velocity.z-=s.loft.lift;
					auto dir=velocity;
					const float speed=dir.Unitize();
					if (!(speed>.01f) || !std::isfinite(speed)) return;
					if (s.orbitLeft>0.f) {
						if (VecLen(s.launch)<.01f) s.launch=velocity;
						s.orbitLeft-=dt;
						const auto center=caster->GetPosition()+RE::NiPoint3{0.f,0.f,1.25f};
						velocity=s.orbitLeft<=0.f ? s.launch :
							RecordMotion::OrbitVelocity(proj->GetPosition()-center,VecLen(s.launch));
						dir=velocity;
						dir.Unitize();
					} else {
						if (s.settings.homing && !Seeking::Tick(caster,proj->GetPosition(),dir,speed,
							(std::min)(dt,.1f),s.guidance,nullptr) && !s.turns && !flail && !lob && !mortar) return;
						velocity=dir*speed;
						if ((lob || mortar) && !s.contacts.reflected && !s.contacts.count) {
							if (s.loft.span<=0.f) {
								float distance=std::min(60.f,speed*1.4f);
								if (auto* target=Targeting::PickSpellTarget(caster,proj->spell->As<RE::SpellItem>()))
									distance=std::clamp(VecLen(target->GetPosition()-proj->GetPosition()),1.f,60.f);
								const float angle=std::clamp(cfg.LobbingGrenadeLaunchAngle()*s.extent,10.f,70.f);
								const float apex=mortar ? FromLegacyUnits(cfg.MortarBaseApex())*s.extent : 15.f;
								s.loft.Begin(distance,speed,apex,mortar ? 2.f : std::tan(angle*.017453293f));
							}
							velocity.z+=s.loft.Step(dt);
							dir=velocity;
							dir.Unitize();
						}
						if (lob && !s.spent && (s.cooldown+=dt)>=cfg.LobbingGrenadeFuseTime()*s.secondary) {
							s.spent=true;
							PulseAt(caster,proj->GetPosition(),FromLegacyUnits(cfg.LobbingGrenadeProximityRange()),25.f,s.effect.material);
						}
						if (flail) {
							const auto offset=proj->GetPosition()-caster->GetPosition()-RE::NiPoint3{0,0,1.25f};
							velocity=RecordMotion::Tether(offset,velocity,FromLegacyUnits(Config::Get().FlailLength())*s.extent,dt,1.5f*s.secondary);
							dir=velocity;
							const float swingSpeed=dir.Unitize();
							if (!(swingSpeed>.01f)) return;
							if (swingSpeed>75.f) velocity=dir*75.f;
						}
						if (s.turns) {
							velocity += s.spiral.Step(dir, speed, s.radius, s.turns, dt);
							dir = velocity;
							dir.Unitize();
						}
					}
					combined=velocity;
					direction=dir; changed=true;
				};
				advance(s);
				for (auto& layer:s.layers) {
					layer.contacts=s.contacts;
					layer.orbitLeft=s.orbitLeft;
					advance(layer);
				}
				if (s.trace) {
					const auto travel=VecLen(proj->GetPosition()-s.start);
					if (s.orbitLeft>0 && travel>.3f && !s.orbited) {
						s.orbited=true;
						REX::INFO("[Mix] orbit {:08X} travel={:.2f} remaining={:.2f}",proj->GetFormID(),travel,s.orbitLeft);
					}
					if (s.orbited && !s.released && s.orbitLeft<=0) {
						s.released=true;
						REX::INFO("[Mix] release {:08X} travel={:.2f}",proj->GetFormID(),travel);
					}
					if (s.guidance.lock && !s.homed && changed && VecLen(combined-proj->velocity)>.001f) {
						s.homed=true;
						REX::INFO("[Mix] home {:08X} lock={:08X} delta={:.3f}",proj->GetFormID(),s.guidance.lock,VecLen(combined-proj->velocity));
					}
				}
				if (changed) {
					proj->velocity=combined;
					proj->movementDirection=direction;
					(void)Havok::Drive(proj,combined);
				}
			}
		}

		// Keep the same missile alive across intermediate contacts. Only the
		// terminal collision reaches the engine's destruction/explosion path.
		bool ContinueRecord(RE::Projectile* proj)
		{
			if (!proj || !proj->spell) return false;
			const auto it=g_guidedRecords.find(proj->GetFormID());
			if (it==g_guidedRecords.end() || it->second.instance!=proj) return false;
			auto& s=it->second;
			auto* ref=ResolveRefrHandle(proj->shooterHandle);
			auto* caster=ref ? ref->As<RE::Actor>() : nullptr;
			if (!caster) return false;
			for (auto& hit:proj->impacts) {
				if (hit.processed || (hit.collidee && hit.collidee==proj->shooterHandle)) continue;
				const auto center=hit.location.position;
				if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z)) return false;
				auto* target=ResolveRefrHandle(hit.collidee);
				auto* actor=target ? target->As<RE::Actor>() : nullptr;
				auto velocity=proj->velocity;
				RE::SpellItem* payload=nullptr;
				if (actor) {
					if (actor==caster) continue;
					if (!s.contacts.Seen(actor->GetFormID())) {
						if (s.contacts.count>=s.settings.pierces) return false;
						const auto traits=SpellForms::TraitsFor(proj->spell->As<RE::SpellItem>());
						payload=SpellForms::Craft(traits.piercePayload,0,caster);
						if (!payload || !s.contacts.Pierce(actor->GetFormID(),s.settings.pierces)) return false;
						s.guidance.immune.push_back(actor->GetFormID());
					}
				} else {
					if (s.contacts.reflected>=s.settings.bounces || !RecordMotion::Reflect(velocity,hit.normal)) return false;
					++s.contacts.reflected;
					s.spiral = {};
				}
				s.orbitLeft=0.f;
				s.loft={};
				for (auto& layer:s.layers) {
					layer.loft={};
					layer.spiral={};
				}
				Seeking::Relock(s.guidance);
				auto dir=velocity;
				if (!(dir.Unitize()>.01f)) return false;
				proj->velocity=velocity;
				proj->movementDirection=dir;
				proj->data.location=center+dir*(actor ? .35f : .05f);
				(void)Havok::Drive(proj,velocity);
				for (auto& impact:proj->impacts) impact.processed=true;
				if (s.trace) REX::INFO("[Mix] {} {:08X} hit={:08X} speed={:.2f} pierces={} reflections={}",actor ? (payload ? "pierce" : "pass") : "bounce",proj->GetFormID(),target ? target->GetFormID() : 0u,VecLen(velocity),s.contacts.count,s.contacts.reflected);
				if (payload) (void)VmBridge::CastSpell(caster,payload,actor);
				return true;
			}
			return false;
		}

		// Record-driven impacts use a visual EXPL. Apply the priced blast exactly
		// once, separately from the engine's direct-hit MGEFs.
		std::unordered_map<RE::TESFormID, RE::TESFormID> recordHits;
		void RecordImpact(RE::Projectile* proj)
		{
			if (!proj || !proj->spell || proj->impacts.empty()) return;
			auto* spell = proj->spell->As<RE::SpellItem>();
			if (!spell) return;
			const auto base = proj->GetBaseObject();
			const auto recipe = SpellForms::ProjectileRecipe(spell, base.get());
			if (recipe.empty()) return;
			auto traits = SpellForms::TraitsFor(spell);
			const auto id = proj->GetFormID();
			if (!id || recordHits.contains(id)) return;
			auto* ref = ResolveRefrHandle(proj->shooterHandle);
			auto* caster = ref ? ref->As<RE::Actor>() : nullptr;
			if (!caster) return;
			for (const auto& hit : proj->impacts) {
				if (hit.processed || (hit.collidee && hit.collidee == proj->shooterHandle)) continue;
				const auto center = hit.location.position;
				if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z)) continue;
				if (recordHits.size() >= 4096) recordHits.erase(recordHits.begin());
				recordHits.emplace(id, spell->GetFormID());
                if (!traits.cosmicBody.empty()) {
                    auto* contact=ResolveRefrHandle(hit.collidee);
                    Cosmic::impact(caster,contact ? contact->As<RE::Actor>() : nullptr,center,traits);
                }
				std::string source(recipe);
				auto* cellSpell = traits.cellImpact ? spell : nullptr;
				if (auto tracked=g_guidedRecords.find(id); tracked!=g_guidedRecords.end() && tracked->second.instance==proj) {
					if (const auto family=tracked->second.family) {
						if (family->delivered) return;
						family->delivered=true;
						source=family->source;
						traits.paired=family->paired;
						traits.contacts=family->contacts;
						traits.impactSchool=family->school;
						traits.impactMaterial=family->material;
						if (family->cellSpell) cellSpell=RE::TESForm::LookupByID<RE::SpellItem>(family->cellSpell);
						traits.summon=family->summon;
						traits.recordDamage=family->damage;
						traits.recordRadius=family->radius;
					}
				}
				if (caster->parentCell && caster->parentCell==proj->parentCell && (recipe.find("Arc_Proj_Imported_d2_fx_chm_")!=recipe.npos ||
                    Passive::ChainPartFor(traits.tuning.variant) ||
                    std::ranges::any_of(traits.mix,[](const auto& e){return Passive::ChainPartFor(e.tuning.variant)!=nullptr;}))) {
                    auto* contact=ResolveRefrHandle(hit.collidee);
                    ChainDrive::deliver(proj,caster,contact ? contact->As<RE::Actor>() : nullptr,center,recipe);
                }
                if (cellSpell && caster->parentCell && caster->parentCell == proj->parentCell) {
					const auto cell = SpellForms::TraitsFor(cellSpell);
					if (cell.air.seconds) (void)Air::Fire(caster,cellSpell);
					if (cell.gravity.seconds) (void)Gravity::Fire(caster,cellSpell);
				}
				const auto dispatch = [&](bool mixed=false) {
					const auto device = Device::Delivery::Resolve(traits.tuning.variant);
					if (const auto* modifier = ProjectileModifiers::Find(traits.tuning.variant)) {
						using Kind = ProjectileModifiers::Kind;
						GuidedRecord* flight=nullptr;
						if (auto it=g_guidedRecords.find(id); it!=g_guidedRecords.end() && it->second.instance==proj)
							flight=mixed ? it->second.findLayer(modifier->kind) : &it->second;
						const FieldDelivery::Impact impact{center, traits,
							FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u)};
						switch (modifier->kind) {
						case Kind::Portal:
							(void)Portal::Fire(caster,spell,1,nullptr,&center);
							break;
						case Kind::RatSwarm:
							(void)RatSwarm::Fire(caster,spell,1,nullptr,&impact);
							break;
						case Kind::Embed: {
							auto* refHit=ResolveRefrHandle(hit.collidee);
							auto* host=refHit ? refHit->As<RE::Actor>() : nullptr;
							if (g_embedded.size()>=32) g_embedded.erase(g_embedded.begin());
							g_embedded.push_back({caster->GetFormID(),host ? host->GetFormID() : 0u,
								host ? center-host->GetPosition() : center,2.f*traits.tuning.extent,
								3.f*traits.tuning.secondary,.1f,impact.material});
							MaterialFx::EmitDebris(center,impact.material,.35f);
							break;
						}
						case Kind::NeedleShower:
						case Kind::Cluster: {
							if (flight) {
								auto axis=hit.normal;
								if (!(axis.Unitize()>.001f)) axis=proj->velocity*(-1.f);
								LaunchGroup(caster,proj,*flight,center,axis,traits);
							}
							break;
						}
						case Kind::Splitter:
						case Kind::ChaosBalls:
						case Kind::Twining: break; // Spawn from the live missile in OrbFlight.
						case Kind::Groundburst: break; // Terrain can follow a pierced actor.
						case Kind::DragonBreath:
						case Kind::FlameLance:
						case Kind::VineOrb:
						case Kind::ColdSpiral:
						case Kind::Mortar:
						case Kind::Meteorite:
						case Kind::LobbingGrenade:
						case Kind::Bloom:
						case Kind::ClusterBomb:
						case Kind::Hydra:
						case Kind::Forking:
						case Kind::LightningOrb:
						case Kind::MagmaOrb:
							if (flight) OrbHit(modifier->kind,*flight,caster,proj,impact,hit.normal);
							break;
						case Kind::Saw:
						case Kind::Flail: break; // Swept along the live path.
						case Kind::ElectricOrb:
							if (flight) ElectricOrb::PulseAt(caster,center,traits.tuning.extent,flight->charge,true);
							break;
						case Kind::ReflectEnergy:
							(void)ReflectEnergy::Fire(caster,spell,1,nullptr,{},&center,&impact);
							break;
						case Kind::ElectricCharge:
						case Kind::Chain:
						case Kind::Stun:
						case Kind::Irradiate: {
							auto* target=ResolveRefrHandle(hit.collidee);
							auto* struck=target ? target->As<RE::Actor>() : nullptr;
							if (modifier->kind==Kind::ElectricCharge) {
								ElectricCharge::ImpactAt(caster,struck,impact);
							} else if (modifier->kind==Kind::Chain) {
								auto* link=SpellForms::Craft(traits.piercePayload,0,caster);
								if (link) (void)ChainTether::Fire(caster,link,1,nullptr,&impact,struck);
							} else {
								const bool stun=modifier->kind==Kind::Stun;
								const float radius=2.f*traits.tuning.extent;
								const float dose=(stun ? 35.f : 18.f)*traits.tuning.secondary;
								const auto apply=[&](RE::Actor* actor,float amount) {
									if (stun) NonLethal::Stun(actor,amount);
									else Rad::Irradiate(actor,amount);
								};
								if (struck && struck!=caster && struck->IsHostileToActor(caster)) apply(struck,dose);
								for (auto* actor : Targeting::HostilesNearPoint(caster,center,radius)) {
									if (actor!=struck) apply(actor,SpellCraft::BlastDamage(VecLen(actor->GetPosition()-center),radius,dose));
								}
							}
							break;
						}
						case Kind::Matrix: GravityMatrix::ImpactAt(caster, impact); break;
						case Kind::Chaos: DevouringChaos::ImpactAt(caster, impact); break;
						case Kind::Wild: Wildmagic::ImpactAt(caster, impact); break;
						case Kind::Rune: ChargedRunes::OnImpact(id, center); break;
						case Kind::Warp: (void)Shrinkwarp::Fire(caster, spell, 1, nullptr, {}, &center); break;
						case Kind::Leach: {
							auto* target = ResolveRefrHandle(hit.collidee);
							EnergyLeach::ImpactAt(caster, target ? target->As<RE::Actor>() : nullptr,
								VecLen(proj->velocity), impact);
							break;
						}
						case Kind::None:
						case Kind::Phase: break;
						}
					} else if (device != Device::Delivery::Kind::None) {
						if (!Device::Delivery::InFlight(device))
							(void)Device::ImpactAt(caster, traits, center, proj->velocity);
					} else if (const auto* unit = ImpactUnits::Find(traits.tuning.variant)) {
						ImpactUnits::Dispatch({*unit, caster, center, proj->velocity,
							FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u),
							traits.tuning.extent, traits.tuning.secondary});
					} else if (traits.tuning.mode == 'b' || traits.tuning.mode == 'p') {
						(void)Wave::ImpactAt(caster,traits,center,proj->velocity);
					} else if (traits.tuning.mode == 'Y') {
						auto* target = ResolveRefrHandle(hit.collidee);
						(void)Hydro::Fire(caster,spell,1,nullptr,{},&center,false,&proj->velocity,
							target ? target->As<RE::Actor>() : nullptr);
					} else if (traits.tuning.mode == 'U') {
						const Horror::Impact impact{center,proj->velocity};
						(void)Horror::Fire(caster,spell,1,nullptr,&impact);
					} else if (traits.tuning.mode == 'Q') {
						auto* target = ResolveRefrHandle(hit.collidee);
						const Telekinesis::Impact impact{center,proj->velocity,target ? target->As<RE::Actor>() : nullptr,&traits.tuning};
						(void)Telekinesis::Fire(caster,spell,1,nullptr,&impact);
					} else if (traits.tuning.mode == 'P') {
						(void)Portal::Fire(caster,spell,1,nullptr,&center);
					} else if (const char mode = KineticDelivery::Mode(traits.tuning.variant)) {
						const FieldDelivery::Impact impact{center, traits,
							FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u)};
						const auto& cfg = Config::Get();
						switch (mode) {
						case 'N': (void)Host::Fire(caster, spell, 1, nullptr, &impact); break;
						case 'K': (void)Boost::Fire(caster, spell, 1, nullptr, &impact); break;
						case 'T': (void)SlowTime::Fire(caster, spell, 1, nullptr, &impact); break;
						case 'I': (void)Imbue::Fire(caster, spell, 1, nullptr); break;
						case 'v':
							if (VoidMagic::IsField(traits.tuning.variant))
                                (void)Field::AtPoint(caster, spell, center);
                            else if (traits.tuning.variant == "MiniTwister")
								(void)MiniTwister::Fire(caster, spell, 1, nullptr, {}, &center);
							else if (traits.tuning.variant == "MagneticTwister")
								(void)MagneticTwister::Fire(caster, spell, 1, nullptr, {}, &center);
							else if (traits.tuning.variant == "ShadowVortex")
								(void)ShadowVortex::Fire(caster, spell, 1, nullptr, {}, &center);
							else
								(void)Storm::Fire(caster, spell, 1, nullptr, {}, &center);
							break;
						case 'R': (void)Repair::Fire(caster, spell, 1, nullptr, &center); break;
						case 'W': (void)Ward::Fire(caster, spell, 1, nullptr); break;
						case 'C': (void)Cloak::Fire(caster, spell, 1, nullptr); break;
						case 'F': (void)Field::AtPoint(caster, spell, center); break;
						case 'J':
							if (cfg.LiquidEnabled())
								Liquid::Spill(caster, center, impact.material, traits.impactSchool, 1.f,
									traits.impactCost, FromLegacyUnits(cfg.LiquidHitRadius()) * traits.tuning.secondary,
									traits.tuning.extent);
							break;
						case 'G': break; // Spirally steers the missile in TickRecords.
						}
					} else if (Angel::Delivery::Resolve(traits.tuning.variant) != Angel::Delivery::Kind::kNone) {
						const FieldDelivery::Impact impact{center, traits,
							FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u)};
						(void)Angel::Fire(caster, spell, 1, nullptr, &impact);
					} else if (const auto field = FieldDelivery::Resolve(traits.tuning.variant);
						field != FieldDelivery::Kind::None) {
						using Kind = FieldDelivery::Kind;
						const FieldDelivery::Impact impact{center, traits,
							FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u)};
						switch (field) {
						case Kind::Chains: (void)HostOfChains::Fire(caster, spell, 1, nullptr, {}, &center, &impact); break;
						case Kind::Catch: (void)CatchProjectile::Fire(caster, spell, 1, nullptr, {}, &center, &impact); break;
						case Kind::Growth: (void)BurgeoningGrowth::Fire(caster, spell, 1, nullptr, {}, &center, &impact); break;
						case Kind::Extract:
						case Kind::Regrow: (void)Flora::ImpactAt(caster, impact, field == Kind::Extract); break;
						case Kind::Amalgam: (void)Amalgam::Fire(caster, spell, 1, nullptr, &impact); break;
						default: break;
						}
					} else if (const auto sway = Sway::Delivery::Resolve(traits.tuning.variant);
						sway != Sway::Delivery::Kind::None) {
						(void)Sway::ImpactAt(caster, center, sway, traits.tuning.extent, traits.tuning.secondary);
					} else if (traits.tuning.mode == 'Z')
						(void)DimRift::Fire(caster,spell,1,nullptr,{},&center);
				};
				if (traits.tuning.projectileImpact) dispatch();
				// Only Shadowphase attaches at launch. All other companions share
				// this parent's guarded first contact, never the branch payload.
				if (traits.paired.tuning.projectileImpact && traits.paired.tuning.variant!="Shadowphase") {
					traits.tuning=traits.paired.tuning;
					traits.impactCost=traits.paired.cost;
					dispatch();
				}
				for (const auto& extra : traits.contacts) {
					traits.tuning = extra.tuning;
					traits.impactCost = extra.cost;
					dispatch();
				}
				// Each component sees its own tuning, including handlers that look
				// up the original SPEL. The engine still applies direct hits once.
				traits.paired={};
				for (const auto& extra:traits.mix) {
					traits.tuning=extra.tuning;
					traits.impactCost=extra.cost;
					SpellForms::ImpactScope scope(spell,traits);
					dispatch(true);
					if (source.find("QA Mix ")!=std::string::npos) REX::INFO("[Mix] impact {:08X} {}",id,extra.tuning.variant);
				}
				if (!traits.summon.empty()) (void)FluxRuntime::SummonAt(caster,traits.summon,center);
				if (traits.recordDamage > 0) {
					const float radius = static_cast<float>(traits.recordRadius);
					for (auto* actor : Targeting::HostilesNearPoint(caster, center, radius)) {
						const auto dist = actor->GetPosition().GetDistance(center);
						const float damage = SpellCraft::BlastDamage(dist, radius, static_cast<float>(traits.recordDamage));
						if (damage > 0) Kinetics::ApplyDamage(actor, damage);
					}
				}
				Triggers::RememberHit(center);
				Spells::NotifyProjectile(source, caster);
				Triggers::ReportImpact();
				return;
			}
		}

		void ClaimImpacts(RE::Projectile* a_proj)
		{
			Claim(a_proj);
			if (!a_proj || g_nativeSplitGate.Consumed(a_proj->GetFormID())) {
				return;
			}
			if (IsMagitechShell(a_proj)) {
				auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
				auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
				MagiTechRuntime::BurstShell(
					a_proj->GetFormID(),
					caster,
					a_proj->GetPosition(),
					(std::max)(0.0f, a_proj->damage));
			}
			if (Shadowphase::SuppressTriggers(a_proj)) {
				return;
			}
			const auto id = a_proj->GetFormID();
			{
				float hollowFrac = -1.0f;
				if (const auto it = g_live.find(id); it != g_live.end()) {
					hollowFrac = it->second.hollowBurstFrac;
				}
				if (hollowFrac < 0.0f && !IsMagitechShell(a_proj)) {
					hollowFrac = g_armed.hollowBurstFrac;
				}
				if (hollowFrac >= 0.0f && HollowBurst::TryConsume(id)) {
					auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
					auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
					const float parent = std::max(0.0f, a_proj->damage);
					HollowBurst::Pop(
						caster,
						a_proj->GetPosition(),
						parent,
						Construct::LastMaterial(),
						hollowFrac);
				}
			}
			if (Groundburst::Has(id) || Groundburst::Active()) {
				auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
				auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
				if (Groundburst::OnProjectileImpact(id, caster, a_proj)) {
					ChargedRunes::OnImpact(id, a_proj->GetPosition());
					return;
				}
			}
			if (Hydra::Has(id) || Hydra::Active()) {
				auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
				auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
				auto* spell = a_proj->spell ? a_proj->spell->As<RE::SpellItem>() : nullptr;
				auto dir = a_proj->velocity;
				if (dir.Unitize() <= 0.0f) {
					dir = a_proj->movementDirection;
					if (dir.Unitize() <= 0.0f) {
						dir = { 0.0f, 1.0f, 0.0f };
					}
				}
				Hydra::OnProjectileImpact(id, caster, spell, a_proj->GetPosition(), dir);
			}
			if (ClusterBomb::Has(id) || ClusterBomb::Active()) {
				auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
				auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
				auto* spell = a_proj->spell ? a_proj->spell->As<RE::SpellItem>() : nullptr;
				auto dir = a_proj->velocity;
				if (dir.Unitize() <= 0.0f) {
					dir = a_proj->movementDirection;
					if (dir.Unitize() <= 0.0f) {
						dir = { 0.0f, 1.0f, 0.0f };
					}
				}
				ClusterBomb::OnProjectileImpact(id, caster, spell, a_proj->GetPosition(), dir);
			}
			if (Piercing::Has(id) || Piercing::Active()) {
				auto dir = a_proj->velocity;
				if (dir.Unitize() <= 0.0f) {
					dir = a_proj->movementDirection;
					if (dir.Unitize() <= 0.0f) {
						dir = { 0.0f, 1.0f, 0.0f };
					}
				}
				Piercing::OnProjectileImpact(id, a_proj->GetPosition(), dir);
			}
			if (Forking::Has(id) || Forking::Active()) {
				auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
				auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
				auto* spell = a_proj->spell ? a_proj->spell->As<RE::SpellItem>() : nullptr;
				auto dir = a_proj->velocity;
				if (dir.Unitize() <= 0.0f) {
					dir = a_proj->movementDirection;
					if (dir.Unitize() <= 0.0f) {
						dir = { 0.0f, 1.0f, 0.0f };
					}
				}
				Forking::OnProjectileImpact(id, caster, spell, a_proj->GetPosition(), dir);
			}
			if (Splitter::Has(id) || Splitter::Active()) {
				auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
				auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
				auto* spell = a_proj->spell ? a_proj->spell->As<RE::SpellItem>() : nullptr;
				auto dir = a_proj->velocity;
				if (dir.Unitize() <= 0.0f) {
					dir = a_proj->movementDirection;
					if (dir.Unitize() <= 0.0f) {
						dir = { 0.0f, 1.0f, 0.0f };
					}
				}
				Splitter::OnProjectileImpact(id, caster, spell, a_proj->GetPosition(), dir);
			}
			// Consuming split hooks get first refusal. If one succeeds its
			// children already own the charge; only a surviving glyph bursts.
			if (ChargedRunes::Has(id)) {
				ChargedRunes::OnImpact(id, a_proj->GetPosition());
			}
			if (DevouringChaos::Has(id) || DevouringChaos::Active()) {
				auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
				auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
				auto* spell = a_proj->spell ? a_proj->spell->As<RE::SpellItem>() : nullptr;
				DevouringChaos::OnProjectileImpact(id, caster, spell, a_proj->GetPosition());
			}
			if (GravityMatrix::Has(id) || GravityMatrix::Active()) {
				auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
				auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
				auto* spell = a_proj->spell ? a_proj->spell->As<RE::SpellItem>() : nullptr;
				GravityMatrix::OnProjectileImpact(id, caster, spell, a_proj->GetPosition());
			}
			if (EnergyLeach::Has(id) || EnergyLeach::Active()) {
				auto* shooter = ResolveRefrHandle(a_proj->shooterHandle);
				auto* caster = shooter ? shooter->As<RE::Actor>() : nullptr;
				RE::Actor* victim = nullptr;
				for (auto& impact : a_proj->impacts) {
					auto* refr = ResolveRefrHandle(impact.collidee);
					victim = refr ? refr->As<RE::Actor>() : nullptr;
					if (victim) {
						break;
					}
				}
				auto dir = a_proj->velocity;
				float speed = dir.Unitize();
				if (speed <= 0.0f) {
					dir = a_proj->movementDirection;
					speed = dir.Unitize();
				}
				EnergyLeach::OnProjectileImpact(id, caster, victim, a_proj->GetPosition(), speed);
			}
			if (Seeking::Has(id) || Seeking::Active()) {
				RE::Actor* victim = nullptr;
				for (auto& impact : a_proj->impacts) {
					auto* refr = ResolveRefrHandle(impact.collidee);
					victim = refr ? refr->As<RE::Actor>() : nullptr;
					if (victim) {
						break;
					}
				}
				Seeking::OnProjectileImpact(id, victim);
			}
			if (LobbingGrenade::Has(id) || LobbingGrenade::Active()) {
				auto dir = a_proj->velocity;
				float speed = dir.Unitize();
				if (speed <= 0.0f) {
					dir = a_proj->movementDirection;
					speed = dir.Unitize();
					if (speed <= 0.0f) {
						dir = { 0.0f, 1.0f, 0.0f };
						speed = 1.0f;
					}
				}
				if (LobbingGrenade::OnProjectileImpact(id, dir, speed)) {
					LobbingGrenade::Burst(a_proj->GetPosition());
				} else {
					a_proj->velocity = dir * speed;
					a_proj->movementDirection = dir;
				}
			}
			auto it = g_live.find(id);
			if (it == g_live.end()) {
				return;
			}
			StampImpacts(a_proj, it->second);
		}

		void HookedInitializeImpl(RE::Projectile* a_self)
		{
			InitFn orig = nullptr;
			if (a_self) {
				if (auto it = g_orig.find(VTableOf(a_self)); it != g_orig.end()) {
					orig = it->second.init;
				}
			}

			if (orig) {
				if (t_inInit) {
					orig(a_self);
					return;
				}
				t_inInit = true;
				orig(a_self);
				t_inInit = false;
			}

			if (a_self) {
                // Ammo identity survives a compatible workbench projectile override.
                auto* blast = Brewing::RoundBlast(a_self->ammoSource);
                if (!blast && !a_self->spell) blast = Brewing::RoundBlast(a_self->GetBaseObject().get());
                if (blast && !a_self->spell) {
                    a_self->explosion = blast;
                    auto* shooter=ResolveRefrHandle(a_self->shooterHandle);
                    const bool playerShot=shooter && shooter==Essence::PlayerActor();
                    const bool left=a_self->equipIndex.index==1 || WeaponRunes::IsLeft();
                    const float delay=Arc7::Seconds(playerShot ?
                        ConduitClone::ShotFuse(a_self->weaponSource.object,left) :
                        Brewing::FuseMs(a_self->weaponSource.object));
                    a_self->explosionTimer=delay;
                    if (playerShot)
                    {
                        const auto id=a_self->GetFormID();
                        auto tint=a_self->ammoSource ? CrystalTint(SFCF::EditorIDIndex::EditorIDOf(a_self->ammoSource->GetFormID())) : std::nullopt;
                        if(!tint)tint=CrystalTint(SFCF::EditorIDIndex::EditorIDOf(blast->GetFormID()));
                        std::scoped_lock guard(g_boltLock);
                        if(id && slingPayloads.size()<256) {
                            auto [entry,fresh]=slingPayloads.try_emplace(id);
                            if(fresh){
                                entry->second.fuse.delay=delay;
                                entry->second.position=a_self->GetPosition();
                                entry->second.crystal.left=left;
                                entry->second.crystal.core=unsigned(tint.value_or(Arc7::Dust::Alloy));
                                Arc7::Fire(left);
                                auto* gun=a_self->weaponSource.object;
                                Arc7::Queue(left,id,gun?gun->GetFormID():0);
                                static std::atomic_uint launches[2]{};
                                if(launches[left]++<16)REX::INFO("[ARC7] launch id={:08X} left={} ammo={:08X} base={:08X} blast={:08X} core={} fuse={}",
                                    id,left,a_self->ammoSource?a_self->ammoSource->GetFormID():0,a_self->GetBaseObject()->GetFormID(),
                                    blast->GetFormID(),entry->second.crystal.core,delay);
                            }
                        }
                    }
                    return;
                }
				CMT::Designer::Emit::Initialize(a_self);
				recordHits.erase(a_self->GetFormID());
				if (auto old = g_guidedRecords.find(a_self->GetFormID()); old != g_guidedRecords.end()) {
					ReleaseModifier(old->first, old->second);
					g_guidedRecords.erase(old);
				}
                if (LaunchCount() && a_self->GetFormType()==RE::FormType::kPMIS) {
                    static std::atomic_uint samples{};
                    if (samples++<16) REX::INFO("[LiveProjectile] pending launch PMIS {:08X} spell={} shooter={:08X}",
                        a_self->GetFormID(),a_self->spell!=nullptr,a_self->shooterHandle);
                }
				TrackRecord(a_self);
				if (g_guidedRecords.contains(a_self->GetFormID())) return;
			}
			Claim(a_self, true);
		}

		bool HookedIsGrenadeProjectile(RE::Projectile* a_self)
		{
			GrenadeFn orig = nullptr;
			if (a_self) {
				if (auto it = g_orig.find(VTableOf(a_self)); it != g_orig.end()) {
					orig = it->second.grenade;
				}
			}
			if (orig && orig(a_self)) {
				return true;
			}
			return Ricochet::ShouldBounce(a_self);
		}

		bool HookedProcessImpacts(RE::Projectile* a_self)
		{
            if (a_self && (Brewing::RoundBlast(a_self->ammoSource) ||
                           Brewing::RoundBlast(a_self->GetBaseObject().get()))) {
                {
                    std::scoped_lock guard(g_boltLock);
                    auto it=slingPayloads.find(a_self->GetFormID());
                    if (it!=slingPayloads.end() && !it->second.fuse.released) {
                        for (const auto& impact:a_self->impacts) {
                            if (impact.collidee && impact.collidee==a_self->shooterHandle) continue;
                            auto& p=it->second;
                            p.position=impact.location.position;
                            if (auto* ref=ResolveRefrHandle(impact.collidee)) p.victim=ref->GetFormID();
                            p.contact=true;
                            p.lastAge=a_self->age;
                            p.fuse.Release(true,a_self->age);
                            a_self->explosionTimer=0.f;
                            break;
                        }
                    }
                }
                const auto it=g_orig.find(VTableOf(a_self));
                return it!=g_orig.end() && it->second.impacts ? it->second.impacts(a_self) : false;
            }
			if (a_self && CMT::Designer::Emit::ProcessImpact(a_self)) {
				const auto it=g_orig.find(VTableOf(a_self));
				return it!=g_orig.end() && it->second.impacts ? it->second.impacts(a_self) : false;
			}
			if (a_self && g_guidedRecords.contains(a_self->GetFormID())) {
				const auto id = a_self->GetFormID();
				auto& state = g_guidedRecords.at(id);
				// Out-of-phase contacts spend no pierces, bounces or first-hit effects.
				if (state.instance == a_self && (state.phased || state.findLayer(OrbKind::Phase)) &&
					Shadowphase::PassImpact(a_self)) return false;
				const auto finishSweep=[&](GuidedRecord& state) {
					if (state.instance==a_self && state.modifier==OrbKind::Groundburst && !state.spent) {
						auto* ref=ResolveRefrHandle(a_self->shooterHandle);
						if (ref) state.spent=Groundburst::RecordContact(ref->As<RE::Actor>(),a_self,
							state.effect.material,state.extent,state.secondary);
					}
					if (state.instance == a_self && state.effect.remaining > 0.f) {
						for (const auto& hit : a_self->impacts) {
							if (hit.processed || (hit.collidee && hit.collidee == a_self->shooterHandle)) continue;
							SweepFlight(state.effect, a_self, hit.location.position, 0.f);
							break;
						}
					}
				};
				finishSweep(state);
				for (auto& layer:state.layers) finishSweep(layer);
				RecordImpact(a_self);
				if (ContinueRecord(a_self)) {
					// Skip the engine separation offset after a pierce or bounce.
					if (auto it = g_guidedRecords.find(id); it != g_guidedRecords.end() && it->second.instance == a_self)
						{
							it->second.effect.previous = a_self->GetPosition();
							for (auto& layer:it->second.layers) layer.effect.previous=a_self->GetPosition();
						}
					return false;
				}
				if (auto it = g_guidedRecords.find(id); it != g_guidedRecords.end() && it->second.instance == a_self) {
					it->second.effect.remaining = 0.f;
					ChainDrive::end(a_self);
                    ReleaseModifier(id, it->second);
				}
				const auto it=g_orig.find(VTableOf(a_self));
				return it!=g_orig.end() && it->second.impacts ? it->second.impacts(a_self) : false;
			}
			if (BoltImpact(a_self)) {
				// A bolt's missile: its spell is applied, let the engine end it as usual.
				ImpactsFn orig = nullptr;
				if (auto it = g_orig.find(VTableOf(a_self)); it != g_orig.end()) {
					orig = it->second.impacts;
				}
				return orig ? orig(a_self) : false;
			}
			ClaimImpacts(a_self);
			if (a_self && g_nativeSplitGate.Consumed(a_self->GetFormID())) {
				// The native body now belongs to its fragments. Do not allow a
				// piercing or ricochet path to keep a second copy alive.
				RemoveShot(a_self);
				Ricochet::Forget(a_self->GetFormID());
				const auto it = g_orig.find(VTableOf(a_self));
				return it != g_orig.end() && it->second.impacts ? it->second.impacts(a_self) : false;
			}
			if (Shadowphase::PassImpact(a_self)) {
				return false;
			}

			RecordImpact(a_self);
			const bool bounce = Ricochet::Prepare(a_self) || Shadowphase::PrepareWall(a_self);
            if (!bounce && a_self && !a_self->impacts.empty()) ChainDrive::end(a_self);

			ImpactsFn orig = nullptr;
			if (a_self) {
				if (auto it = g_orig.find(VTableOf(a_self)); it != g_orig.end()) {
					orig = it->second.impacts;
				}
			}

			// Missiles override ProcessImpacts to destroy. Grenades bounce
			// because they go through base Projectile::ProcessImpacts with
			// IsGrenadeProjectile true. A ricochet missile takes that same
			// function, not the grenade override (different instance layout).
			ImpactsFn call = orig;
			if (bounce && g_baseProcessImpacts && a_self &&
				a_self->GetFormType() == RE::FormType::kPMIS) {
				call = g_baseProcessImpacts;
			}

            // Instant impacts can run outside the missile movement callback.
            std::optional<CombatShields::MissileScope> instant;
            if(CombatShields::isHitscan(a_self))
                instant.emplace(a_self->shooterHandle,a_self->damage,CombatShields::Bash::V{},
                    CombatShields::Bash::V{},a_self->distanceMoved,true,a_self->range);
			const bool result = call ? call(a_self) : false;
            instant.reset();
			if (bounce) {
				Ricochet::After(a_self);
			}
			return result;
		}

		bool HookVtable(std::span<const REL::ID> a_ids, const char* a_name)
		{
			try {
				// VTABLE::X[0] is not the class's own vtable on 1.16.244 (9 of
				// these 10 classes), and these slots lie past the end of the
				// sub-vtable it is: pick the one RTTI names as the class's.
				const auto addr = SFCF::PrimaryVtable::Find(a_ids, a_name);
				if (!addr) {
					REX::WARN("[LiveProjectile] no primary {} vtable among its {} IDs; not hooked.", a_name, a_ids.size());
					return false;
				}
                auto& orig=g_orig[addr];
                const bool initialized=ProjectileHooks::install(addr,kInitializeImplIndex,&HookedInitializeImpl,orig.init);
                const bool impacts=ProjectileHooks::install(addr,kProcessImpactsIndex,&HookedProcessImpacts,orig.impacts);
                const bool grenade=ProjectileHooks::install(addr,kIsGrenadeProjectileIndex,&HookedIsGrenadeProjectile,orig.grenade);
                if (!initialized || !impacts || !grenade)
                    REX::WARN("[LiveProjectile] {} hook chain init={} impact={} grenade={}",a_name,initialized,impacts,grenade);
                if (!initialized && !impacts && !grenade) { g_orig.erase(addr); return false; }
				if (orig.init && orig.impacts && std::string_view{a_name}=="MissileProjectile")
					CMT::Designer::Emit::EnableMissiles();
				if (std::string_view{ a_name } == "Projectile") {
					g_baseProcessImpacts = orig.impacts;
				}
				return true;
			} catch (const std::exception& e) {
				REX::WARN(
					"[LiveProjectile] could not resolve {} vtable: {}. Is the Address Library installed for this game version?",
					a_name,
					e.what());
				return false;
			}
		}
	}

	void Install()
	{
		if (g_installed) {
			return;
		}

		static bool sidecarHooked{ false };
		if (!sidecarHooked) {
			sidecarHooked = true;
			SFCF::RefrSidecar::RegisterInvalidate(&Clear);
			SFCF::RefrSidecar::RegisterRebind(&Clear);
		}

		if (!Config::Get().LiveProjectileEnabled() && !Config::Get().RicochetEnabled()) {
			REX::INFO("[LiveProjectile] disabled in config; instance patches and ricochet will not apply.");
			return;
		}

		if (!SFCF::Sig::AddressLibraryPresent()) {
			REX::WARN("[LiveProjectile] Address Library not present for this game version; vtable hooks skipped.");
			return;
		}

		// Derived vtables copy base pointers; hooking only Projectile[0] does
		// not update Missile/Beam/etc. Each primary vtable is patched on its
		// own so a class that overrides still reaches us, and a class that
		// does not still has its copied slot replaced.
		struct Target
		{
			std::span<const REL::ID> ids;
			const char*              name;
		};
		const Target targets[] = {
			{ RE::VTABLE::Projectile,         "Projectile" },
			{ RE::VTABLE::MissileProjectile,  "MissileProjectile" },
			{ RE::VTABLE::ArrowProjectile,    "ArrowProjectile" },
			{ RE::VTABLE::GrenadeProjectile,  "GrenadeProjectile" },
			{ RE::VTABLE::BeamProjectile,     "BeamProjectile" },
			{ RE::VTABLE::FlameProjectile,    "FlameProjectile" },
			{ RE::VTABLE::ConeProjectile,     "ConeProjectile" },
			{ RE::VTABLE::PlasmaProjectile,   "PlasmaProjectile" },
			{ RE::VTABLE::EmitterProjectile,  "EmitterProjectile" },
			{ RE::VTABLE::BarrierProjectile,  "BarrierProjectile" },
		};

		std::size_t hooked = 0;
		for (const auto& t : targets) {
			if (HookVtable(t.ids, t.name)) {
				++hooked;
			}
		}

		g_installed = hooked > 0;
		REX::INFO(
			"[LiveProjectile] hooked IsGrenadeProjectile {:#x}, ProcessImpacts {:#x}, InitializeImpl {:#x} on {}/{} projectile vtables.",
			kIsGrenadeProjectileIndex,
			kProcessImpactsIndex,
			kInitializeImplIndex,
			hooked,
			sizeof(targets) / sizeof(targets[0]));
	}

	void Arm(const ShotPatchDef& a_patch)
	{
		g_armed = a_patch;
	}

	TuneScope::TuneScope(const ShotPatchDef& a_patch)
	{
		++t_tuneDepth;
		if (t_tuneDepth == 1) {
			t_tuneSpeed = a_patch.speedMult >= 0.0f ? a_patch.speedMult : 1.0f;
			t_tuneDamage = a_patch.damageMult >= 0.0f ? a_patch.damageMult : 1.0f;
			t_tuneLife = a_patch.lifeScale >= 0.0f ? a_patch.lifeScale : 1.0f;
			t_tuneBounce = a_patch.bounceAdd;
			t_tuneKnock = a_patch.knockBounce >= 0.0f ? a_patch.knockBounce : 0.0f;
			t_tuneHoming = a_patch.homingBlend >= 0.0f ? a_patch.homingBlend : 0.0f;
			t_tuneCond = a_patch.condBounce;
			t_tuneHollow = a_patch.hollowBurstFrac;
		} else {
			if (a_patch.speedMult >= 0.0f) {
				t_tuneSpeed *= a_patch.speedMult;
			}
			if (a_patch.damageMult >= 0.0f) {
				t_tuneDamage *= a_patch.damageMult;
			}
			if (a_patch.lifeScale >= 0.0f) {
				t_tuneLife *= a_patch.lifeScale;
			}
			if (a_patch.bounceAdd >= 0.0f) {
				t_tuneBounce = (t_tuneBounce >= 0.0f ? t_tuneBounce : 0.0f) + a_patch.bounceAdd;
			}
			if (a_patch.knockBounce >= 0.0f) {
				t_tuneKnock = std::max(t_tuneKnock, a_patch.knockBounce);
			}
			if (a_patch.homingBlend >= 0.0f) {
				t_tuneHoming = std::max(t_tuneHoming, a_patch.homingBlend);
			}
			if (a_patch.condBounce >= 0.0f) {
				t_tuneCond = (t_tuneCond >= 0.0f ? t_tuneCond : 0.0f) + a_patch.condBounce;
			}
			if (a_patch.hollowBurstFrac >= 0.0f) {
				t_tuneHollow = std::max(t_tuneHollow, a_patch.hollowBurstFrac);
			}
		}
	}

	TuneScope::~TuneScope()
	{
		if (t_tuneDepth > 0) {
			--t_tuneDepth;
		}
		if (t_tuneDepth == 0) {
			t_tuneSpeed = 1.0f;
			t_tuneDamage = 1.0f;
			t_tuneLife = 1.0f;
			t_tuneBounce = -1.0f;
			t_tuneKnock = 0.0f;
			t_tuneHoming = 0.0f;
			t_tuneCond = -1.0f;
			t_tuneHollow = -1.0f;
		}
	}

	float TuneSpeedMult()
	{
		return t_tuneDepth > 0 ? t_tuneSpeed : 1.0f;
	}

	float TuneDamageMult()
	{
		return t_tuneDepth > 0 ? t_tuneDamage : 1.0f;
	}

	float TuneLifeScale()
	{
		float life = t_tuneDepth > 0 ? t_tuneLife : 1.0f;
		if (Spirally::Armed()) {
			life = std::max(life, Config::Get().SpirallyLifeScale());
		}
		return life;
	}

	std::int32_t TuneBounceAdd()
	{
		if (t_tuneDepth == 0 || t_tuneBounce < 0.0f) {
			return -1;
		}
		return static_cast<std::int32_t>(t_tuneBounce + 0.5f);
	}

	float TuneKnockBounce()
	{
		return t_tuneDepth > 0 ? t_tuneKnock : 0.0f;
	}

	float TuneHomingBlend()
	{
		return t_tuneDepth > 0 ? t_tuneHoming : 0.0f;
	}

	std::int32_t TuneCondBounce()
	{
		if (t_tuneDepth == 0 || t_tuneCond < 0.0f) {
			return 0;
		}
		return static_cast<std::int32_t>(t_tuneCond + 0.5f);
	}

	float TuneHollowBurstFrac()
	{
		if (t_tuneDepth > 0 && t_tuneHollow >= 0.0f) {
			return t_tuneHollow;
		}
		return g_armed.hollowBurstFrac;
	}

	float ArmedHomingBlend()
	{
		if (t_tuneDepth > 0 && t_tuneHoming > 0.01f) {
			return t_tuneHoming;
		}
		return g_armed.homingBlend >= 0.0f ? g_armed.homingBlend : 0.0f;
	}

	void ApplyKineticTune(float& a_speed, float& a_mass)
	{
		const float sm = TuneSpeedMult();
		const float dm = TuneDamageMult();
		if (sm != 1.0f && sm > 0.01f) {
			a_speed *= sm;
		}
		if (dm != 1.0f && dm > 0.0f) {
			// Keep Â½mvÂ² rising by damageMult after the speed change so a
			// slower slug still delivers the authored hit power.
			const float speedFactor = (sm > 0.01f && sm != 1.0f) ? (sm * sm) : 1.0f;
			a_mass *= dm / speedFactor;
		}
	}

	void Queue(const ShotPatchDef& a_patch, std::uint32_t a_shots)
	{
		if (a_patch.Empty() || a_shots == 0) {
			return;
		}
		Queued item;
		item.spec = a_patch;
		item.left = a_shots;
		g_queue.push_back(std::move(item));
	}

	void Apply(RE::Projectile* a_proj, const ShotPatchDef& a_patch)
	{
		if (!a_proj || a_patch.Empty()) {
			return;
		}
		const auto id = a_proj->GetFormID();
		if (id) {
			g_live[id] = a_patch;
			Remember(id);
			Ricochet::Register(id, a_patch);
			if (!Seeking::Has(id) && a_patch.homingBlend > 0.01f) {
				Seeking::Attach(id, a_patch.homingBlend);
			}
		}
		StampInstance(a_proj, a_patch);
		StampImpacts(a_proj, a_patch);
	}

bool AdvanceSpan(ChainDynamics::Span& span,RE::Actor* owner,RE::NiPoint3 from,
                 RE::NiPoint3 to,float dt,float slack,unsigned material) {
    using V=RE::NiPoint3;
    if(!Stages().enabled || !owner || !owner->parentCell || !ChainDrive::finite(from) || !ChainDrive::finite(to)) {span.native.reset();span.reel.retire();return true;}
    static const auto hp=[] {
        std::vector<float> out;
        const auto doc=nlohmann::json::parse(StageSidecar("fx_chain_span.nif"),nullptr,false);
        if(doc.contains("segments") && doc["segments"].is_array())
            for(const auto& row:doc["segments"])
                if(row.contains("hp") && row["hp"].is_number()) out.push_back(std::clamp(row["hp"].get<float>(),1.f,10000.f));
        return out;
    }();
    if(hp.size()!=8) return true;
    const float dist=from.GetDistance(to);
    auto& line=span.line;
    auto& js=line.joints;
    bool first=js.empty();
    if(first) {
        js.resize(hp.size());
        for(size_t i=0;i<js.size();++i) {
            js[i].p=js[i].last=js[i].rest=from+(to-from)*(float(i)/7.f);
            js[i].hp=hp[i];
        }
    }
    ChainDrive::FeedDrive batch;
    ChainDrive::feedLinks(batch,span.reel,line,span.contacts,owner,(dist-1.5f)/.45f,dt,hp[1]);
    const unsigned count=span.reel.feed.count;
    const float spacing=std::min(.12f,dist/float(7+count));
    const float lead=spacing*count;
    const V axis=dist>.0001f?(to-from)*(1.f/dist):V{};
    for(size_t i=0;i<js.size();++i) {
        auto& j=js[i];
        const float along=i<=count?spacing*float(i):lead+(dist-lead)*(float(i-count)/7.f);
        j.rest=i+1==js.size()?to:from+axis*along;
    }
    ChainDrive::spanBodies(batch,span,owner,dt,dist-lead);
    if(!batch.sent && span.reel.pool) batch.flush(span.reel,line,Havok::NPWorldOf(owner),dt);
    if((span.scan-=dt)<=0) {
        span.scan=.04f;
        ChainDrive::surfaces(line,span.contacts,owner,V{},true,nullptr,span.native.get(),&span.reel);
    }
    line.step(dt,{0,0,-5.f},span.contacts,1.f,true);
    span.load=std::clamp(line.tension+std::max(0.f,dist/std::max(.3f,slack)-1.f),0.f,3.f);
    line.pulse(dt,true,32.f);
    if(!material) material=FLP::Catalog::Lookup("iron").value_or(0u);
    for(size_t i=1;i<js.size();++i) {
        auto& j=js[i];
        if(j.contact) j.hp-=std::min(dt,.07f)*span.load*9;
        if(j.broken || j.hp<=0) {
            if(i>count) ChainDrive::cutSpan(span,owner,i);
            line.interrupt(i);
            span.native.reset();span.reel.retire();
            VisualFx::OverlayBurst(j.p,material,.24f);
            return false;
        }
    }
    if((span.spark-=dt)<=0) {
        span.spark=.08f;
        const float travel=line.wave();
        if(js.front().energy>0) VisualFx::Overlay(line.glow(travel),to-from,material,1u,
            .12f/(1.f+.25f*std::min(travel,line.distance)),.06f);
    }
    return true;
}

// Hit callbacks consult the active hand only. No additional hit is synthesized.
bool ChainDelivery(RE::TESFormID source) {
    for(auto& rig:ChainDrive::hands) {
        if(!rig.ready || rig.weapon!=source) continue;
        if(rig.coat!=ChainDynamics::coating || !rig.line.conducting) return false;
        auto& line=rig.line;
        if(line.joints.size()>1 && line.wrapped) {
            auto it=std::max_element(line.joints.begin()+1,line.joints.end(),
                [](const auto& a,const auto& b){return a.tension<b.tension;});
            it->hp-=std::min(6.f,line.tension*4);
            if(it->hp<=0) line.interrupt(size_t(it-line.joints.begin()));
        }
        return true;
    }
    return true;
}

    bool LaunchSpore(RE::Actor* owner,RE::Actor* target,const RE::NiPoint3& from,std::string_view recipe) {
        if (!owner || !owner->parentCell || !ChainMagic::valid(owner,target) ||
            recipe.empty() || recipe.size()>SpellLimits::recipeBytes || g_branches.size()+LaunchCount()>=64) return false;
        BranchShot shot;
        shot.dir=target->GetPosition()+RE::NiPoint3{0,0,.8f}-from;
        if (!(shot.dir.Unitize()>.2f)) return false;
        shot.owner=owner->GetFormID(); shot.destination=target->GetFormID();
        shot.cell=owner->parentCell; shot.origin=from+shot.dir*.25f;
        shot.recipe=recipe; shot.chainEcho=true; shot.scale=.65f; shot.launchSpeed=36.f;
        g_branches.push_back(std::move(shot));
        return true;
    }

	void Clear()
	{
		g_armed = {};
		g_queue.clear();
		g_live.clear();
		recordHits.clear();
		for (auto& [id, state] : g_guidedRecords) ReleaseModifier(id, state);
		g_guidedRecords.clear();
		for (auto& [id,st]:Cosmic::actors) Cosmic::restore(RE::TESForm::LookupByID<RE::Actor>(id),st);
        Cosmic::actors.clear();
        ChainDrive::clear();
        ChainMagic::clear();
        g_branches.clear();
		{ std::scoped_lock lock(launchMutex); g_launches.clear(); }
		g_lava.clear();
		g_embedded.clear();
		g_billed.clear();
		g_grow.clear();
		g_wrap.clear();
		g_order.clear();
		g_missing.clear();
		g_nativeSplitGate.Clear();
		g_nativeSplitSweep = 0.f;
		{ std::scoped_lock lock(g_nativeThermalLock); g_nativeThermal.clear(); }
		g_volleyCount = 1;
		g_volleyIndex = 0;
		g_muzzleSet = false;
		Ricochet::Clear();
		HollowBurst::Clear();
		for (auto& shard : g_volleyShards) SpellArt::Hide(shard.visual);
		g_volleyShards.clear();
		{
			std::scoped_lock lock(g_boltLock);
			for (auto& [id, bolt] : g_bolts) {
				if (bolt.stage == 1) {
					FLP::Morph::ForgetRef(bolt.round.get());
				}
			}
			g_bolts.clear();
            chainImpacts.clear();
            primedChain=0;
            slingPayloads.clear();
			for (auto& pending : g_pendingByHand) pending.reset();
			for (auto& waiting : g_waitingByHand) waiting.reset();
			g_roles.clear();
		}
	}

    void CosmicSelf(RE::Actor* caster,RE::SpellItem* spell) {
        if (caster && spell) Cosmic::self(caster,spell,SpellForms::TraitsFor(spell).passives);
    }

    std::optional<bool> CastWithTraits(RE::Actor* caster, RE::SpellItem* spell)
    {
        const auto traits = SpellForms::TraitsFor(spell);
        if (!traits.cosmicBody.empty()) return Cosmic::cast(caster,spell,traits);
        if (traits.fill || traits.knife) return false;  // never cast a material-only shell through the VM
        if (!traits.hitscanRange) {
            // These projectile traits need an actual round, including on a missed shot.
            if (traits.blastRadius || traits.containment || traits.rangePercent != 100) return false;
            return std::nullopt;
        }
        RE::NiPoint3 at{};
        if (!WorldRay::AimPoint(caster, static_cast<float>(traits.hitscanRange), at)) return false;
        if (traits.blastRadius) {
            return BurstSpell(caster, spell, at, static_cast<float>(traits.blastRadius),
                traits.blastTargets, Construct::LastMaterial());
        }
        auto targets = Targeting::HostilesNearPoint(caster, at, 1.4f);
        if (targets.empty()) return false;
        return VmBridge::CastSpell(caster, spell, targets.front());
    }

	std::optional<bool> FireVolley(const std::vector<RE::SpellItem*>& spells, RE::Actor* caster,
		std::uint32_t emitters, const ShotPatchDef& shot)
	{
		if (spells.empty()) return std::nullopt;
		const auto traits = SpellForms::TraitsFor(spells.front());
        RE::NiPoint3 mouth,axis;
        const bool fromShip=Muzzle::Mouth(caster,mouth,axis);
		if (!fromShip && !traits.knife && !traits.fill && traits.volley <= 1 && !traits.spiral && !traits.ricochets && traits.spread == 100) return std::nullopt;
		if (!caster || !caster->parentCell || !WorldRay::Ready()) return false;
		auto profile = SpellCraft::Volley(static_cast<int>(std::min(emitters, 6u)), traits.volley);
		const int juggle=Passive::Rank(caster,traits.passives,Passive::KnifeJuggler);
        auto* spare=juggle && Passive::physicalKnives && SFCF::DynamicAV::Get(caster,Passive::physicalKnives)>=1.f ?
            KnifeCarrier::Spare(caster,traits.knife) : nullptr;
        const bool retained=Passive::Catch(juggle);
        if (!spare && retained && g_volleyShards.size()+profile.count<kVolleyBudget) ++profile.count;
        if (g_volleyShards.size() + profile.count > kVolleyBudget) return false;

		auto payload = std::make_shared<VolleyPayload>();
		payload->caster = caster->GetFormID();
		payload->cell = caster->parentCell;
		payload->material = Construct::LastMaterial();
		if (traits.fill) {
			const auto id = FLP::Catalog::Lookup(traits.substance);
			if (!id || !FLP::Catalog::Get(*id).defined || !Config::Get().LiquidEnabled()) return false;
			payload->material = *id;
			payload->art = traits.carrierArt ? SpellArt::Kind::Bolt : SpellArt::Kind::VolleyShard;
			payload->school = traits.spillSchool;
			payload->spillRadius = traits.spillRadius * profile.blastRadius;
		}
		if (traits.knife) {
            const int model = KnifeCarrier::Resolve(traits.knife, KnifeCarrier::Carried(caster));
            payload->art = static_cast<SpellArt::Kind>(static_cast<int>(SpellArt::Kind::KnifeFirst) + model - 1);
        }
        payload->blastScale = profile.blastRadius;
		payload->spiral = traits.spiral * 0.004f;
		payload->power = profile.magnitude;
		payload->ricochets = traits.ricochets;
		payload->size = profile.size * (shot.scale > 0.0f ? std::clamp(shot.scale, 0.25f, 3.0f) : 1.0f);
		const auto& cfg = Config::Get();
		float mass = cfg.FlightMass(), speed = cfg.FlightSpeed();
		ApplyKineticTune(speed, mass);
        speed*=Passive::Speed(juggle);
		if (!(speed > 0 && mass > 0)) return false;
		payload->mass = mass * payload->size * payload->size * payload->size;
		payload->damageLimit = cfg.FlightMaxDamage() / traits.volley;
        if(fromShip) payload->damageLimit*=Mouth::Power();
		payload->restitution = std::clamp(cfg.FlightRestitution(), 0.0f, 1.0f);
		payload->bounceRange = cfg.FlightBounceRange() / kFlightUnitsPerMetre;
		payload->speed = speed / kFlightUnitsPerMetre * (shot.speedMult > 0.0f ? std::clamp(shot.speedMult, 0.25f, 2.5f) : 1.0f);
		payload->homing = std::clamp(shot.homingBlend, 0.0f, 1.0f);
		payload->sling = !fromShip && !traits.knife && ConduitClone::EquippedForm(caster) == WeaponForm::Sling;
		if (payload->sling) {
			payload->speed = Arc7::speed;
			payload->homing = payload->spiral = 0.f;
			payload->size *= .55f;
		}
		for (auto* spell : spells) {
			if (!spell || Targeting::IsSelfSpell(spell)) continue;
			if (traits.fill && spell == spells.front() && spell->listOfEffects.empty()) continue;
            const float strength=profile.magnitude*(fromShip?Mouth::Power():1.f);
			auto* scaled = traits.volley > 1 || strength!=1.f ? SpellForms::ForCast(spell, caster, strength) : spell;
			// A full-power fallback would multiply the unscaled payload.
			if (!scaled || (traits.volley > 1 && scaled == spell)) return false;
			payload->spells.push_back(scaled);
			payload->explosive |= SpellForms::TraitsFor(scaled).blastRadius > 0;
		}
		if (payload->spells.empty() && !traits.fill) return false;
		const auto muzzle = Muzzle::From(caster, caster->GetPosition() + RE::NiPoint3{0,0,1.4f});
		const float yaw = caster->GetAngleZ(), pitch = caster->GetAngleX();
		const float flat = std::cos(pitch);
		auto aim = Muzzle::Converge(caster, muzzle,
			{std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch)});
		if (aim.Unitize() <= 0.0f) return false;
		auto right = aim.Cross({0,0,1});
		if (right.Unitize() <= 0.001f) right = {1,0,0};
		const auto up = right.Cross(aim);
		const float reach = 30.0f * traits.rangePercent / 100.0f;
		const int bounces = static_cast<int>(std::clamp(shot.bounceAdd, 0.0f, 5.0f));
		for (int i = 0; i < profile.count; ++i) {
			const float spread = profile.count > 1 ? traits.spread * 0.01f : 0.0f;
			const float across = profile.count > 1 ? 2.0f * i / (profile.count - 1) - 1.0f : 0.0f;
			auto direction = aim + right * (across * 0.16f * spread) + up * ((i % 2 ? 1.0f : -1.0f) * 0.026f * spread);
			direction.Unitize();
			auto& shard = g_volleyShards.emplace_back(VolleyShard{payload, muzzle, direction, reach, 0.0f, bounces});
			shard.phase = 6.2831853f * i / profile.count;
			shard.power = payload->power;
			shard.redirects = payload->ricochets;
			shard.cargoUnits = SpellCraft::PayloadShare(traits.fill * 100, profile.count, i);
			SpellArt::Show(shard.visual, payload->art, payload->caster, muzzle,
				{0,1,0}, direction, payload->size, shard.cargoUnits / 10000.0f);
		}
        if (spare && !retained) {
            std::uint32_t handle{};
            RE::RemoveItemRequest req{};
            req.object=spare;
            req.count=1;
            req.reason=RE::ITEM_TRANSFER_REASON::kScriptRemoveItem;
            caster->RemoveItem(handle,req);
        }
		return true;
	}

	    namespace CrystalLaunch {
        // Same guarded 1.16.244 engine ABI used by CreatureMount/Emitter.
        using Data=RE::ProjectileLaunchData;
        static_assert(sizeof(Data)==0xf8 && offsetof(Data,projectileBase)==0x30 && offsetof(Data,useOrigin)==0xe4);
        constexpr std::uintptr_t setLocationCell=0xACC330;
        const auto base=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
        bool supported(){
            constexpr unsigned char ctor[]={0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x4c,0x24,8,0x57};
            constexpr unsigned char dtor[]={0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x10,0x57};
            constexpr unsigned char launch[]={0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x48,0x89,0x48,8,0x55};
            constexpr unsigned char location[]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x85,0xd2,0x74,0x45};
            return base && !std::memcmp(reinterpret_cast<void*>(base+0x5A3200),ctor,sizeof ctor) &&
                !std::memcmp(reinterpret_cast<void*>(base+0x5A3370),dtor,sizeof dtor) &&
                !std::memcmp(reinterpret_cast<void*>(base+setLocationCell),location,sizeof location) &&
                !std::memcmp(reinterpret_cast<void*>(base+0x1B3BD50),launch,sizeof launch);
        }
        struct LaunchData {
            alignas(Data) std::byte bytes[sizeof(Data)]{};
            Data* data=reinterpret_cast<Data*>(bytes);
            LaunchData(){reinterpret_cast<void(*)(Data*)>(base+0x5A3200)(data);}
            ~LaunchData(){reinterpret_cast<void(*)(Data*)>(base+0x5A3370)(data);}
        };
    }

    void FireLeftCrystal(std::uint32_t weaponID) {
        using namespace CrystalLaunch;
        if(SFCF::WorldGate::Paused() || !g_installed)return;
        auto* player=Essence::PlayerActor();
        auto* gun=WeaponRunes::Weapon(true);
        if(!player || !player->parentCell || player->IsDead() || !gun ||
           gun->GetFormID()!=weaponID || !gun->HasKeywordString("ma_ARC7"))return;
        auto* data=gun->weaponData.get();
        auto* ammo=data && data->WeaponAmmoData ? data->WeaponAmmoData->ammo : nullptr;
        auto* missile=ammo && Brewing::RoundBlast(ammo) ? ammo->data.projectile : nullptr;
        if(!missile || !Brewing::RoundBlast(missile) || Brewing::RoundBlast(ammo)!=Brewing::RoundBlast(missile) ||
           missile->data.flags.any(RE::BGSProjectileData::BGSProjectileFlags::kHitScan) || !supported()){
            REX::WARN("[ARC7] unsupported left missile or launch ABI for {:08X}",weaponID);
            return;
        }
        WeaponRunes::LeftScope left(gun);
        auto start=Muzzle::From(player,player->GetPosition());
        auto reach=start.GetDistance(player->GetPosition());
        auto aim=Muzzle::Converge(player,start,{});
        if(!(reach>.01f && reach<4.f && aim.Unitize()>.01f)){
            REX::WARN("[ARC7] left shot cancelled: missing barrel or aim");
            return;
        }
        LaunchData args;
        auto& shot=*args.data;
        shot.origin.position=start;
        using SetCell=void(*)(RE::Location*,RE::TESObjectCELL*);
        reinterpret_cast<SetCell>(CrystalLaunch::base+setLocationCell)(&shot.origin,player->parentCell);
        shot.parentCell=player->parentCell;
        shot.projectileBase=missile;
        shot.fromAmmo=ammo;
        shot.fromWeapon.object=gun;
        shot.shooter=player;
        shot.equipIndex.index=1;
        shot.destination={-std::atan2(aim.z,std::hypot(aim.x,aim.y)),std::atan2(aim.x,aim.y),0};
        shot.useOrigin=true;
        if(!Brewing::SpendRound(player,ammo)){
            REX::INFO("[ARC7] no left ammo {:08X}",ammo->GetFormID());
            return;
        }
        unsigned handle{};
        using Fire=unsigned*(*)(unsigned*,RE::ProjectileLaunchData*,unsigned);
        reinterpret_cast<Fire>(CrystalLaunch::base+0x1B3BD50)(&handle,&shot,0);
        auto* ref=ResolveRefrHandle(handle);
        auto* proj=ref && ref->GetFormType()==RE::FormType::kPMIS && ref->GetBaseObject().get()==missile ?
            ref->As<RE::Projectile>():nullptr;
        if(!proj){
            Brewing::RefundRound(player,ammo);
            REX::WARN("[ARC7] left PMIS unavailable, refunded {:08X} handle {:08X}",ammo->GetFormID(),handle);
            return;
        }
        proj->movementDirection=aim;
        proj->velocity=aim*missile->data.speed;
        proj->range=missile->data.range;
        proj->damage=0.f;
    }

    void ReleaseFilaments(RE::Actor* player,std::uint32_t id,bool left)
    {
        Arc7::Crystal crystal;
        {
            std::scoped_lock guard(g_boltLock);
            auto it=slingPayloads.find(id);
            if(it==slingPayloads.end() || it->second.filamentsReleased ||
               it->second.crystal.left!=left)return;
            it->second.filamentsReleased=true;
            crystal=it->second.crystal;
        }
        Muzzle::Fork fork;
        if(!Muzzle::SlingFork(player,left,fork))return;
        FLP::Emit::MagicScope magic;
        crystal.Release([&](unsigned arm,float t,float bend,unsigned mat,float speed,float life){
            const auto chord=fork.shoe[arm]-fork.nock;
            const auto pos=fork.nock+chord*t+fork.lateral*(bend*.0035f);
            const auto dir=fork.forward+fork.lateral*(bend*.30f)+chord*(10.f*t);
            (void)FLP::Emit::EmitAt(pos.x,pos.y,pos.z,dir.x,dir.y,dir.z,mat,1u,speed,life);
        });
    }

    void CrystalLayers(const std::vector<RE::SpellItem*>& spells,std::string_view material,std::string_view school)
    {
        if(!Arc7::current)return;
        Arc7::Crystal layers;
        auto add=[&](std::string_view key){
            if(key.empty())return;
            if(auto mat=FLP::Catalog::Lookup(key))layers.Add(*mat);
            else if(auto tint=CrystalTint(key))layers.Add(unsigned(*tint));
        };
        for(auto* spell:spells)if(spell){
            const auto t=SpellForms::TraitsFor(spell);
            add(t.impactMaterial);add(t.shapeMaterial);add(t.substance);add(t.impactSchool);
            add(t.tuning.variant);add(t.paired.tuning.variant);
            for(const auto& contact:t.contacts)add(contact.tuning.variant);
            for(const auto& layer:t.mix)add(layer.tuning.variant);
            add(SFCF::EditorIDIndex::EditorIDOf(spell->GetFormID()));
        }
        add(school);add(material);
        std::scoped_lock guard(g_boltLock);
        auto it=slingPayloads.find(Arc7::current);
        if(it==slingPayloads.end() || it->second.crystal.left!=WeaponRunes::IsLeft())return;
        for(unsigned i=0;i<layers.count;++i)it->second.crystal.Add(layers.layers[i]);
    }

    bool CarryOnBolt(const std::vector<RE::SpellItem*>& a_spells, RE::Actor* a_caster, unsigned chainEmitters)
	{
        if (Arc7::current && a_caster==Essence::PlayerActor()) {
            std::scoped_lock guard(g_boltLock);
            auto it=slingPayloads.find(Arc7::current);
            if(it==slingPayloads.end() || it->second.delivered || !it->second.spells.empty() ||
               it->second.crystal.left!=WeaponRunes::IsLeft())return false;
            for(auto* spell:a_spells)if(spell)it->second.spells.push_back(spell);
            it->second.material=Construct::LastMaterial();
            return !it->second.spells.empty();
        }
		if (!g_installed || !SpellReplacesShot() || a_spells.empty() || !a_caster ||
			a_caster != Essence::PlayerActor()) {
			return false;  // no hook sees the round: apply on a target as before
		}
		const auto       now = std::chrono::steady_clock::now();
		std::scoped_lock lock(g_boltLock);
		std::erase_if(g_bolts, [&](auto& a_kv) {
			if (now - a_kv.second.at <= kBoltLife) {
				return false;
			}
			if (a_kv.second.stage == 1) {
				FLP::Morph::ForgetRef(a_kv.second.round.get());
			}
			return true;
		});
		Bolt bolt{ a_spells, a_caster, now };
        bolt.chainEmitters=chainEmitters;
		bolt.form = ConduitClone::EquippedForm(a_caster);
		bolt.material = Construct::LastMaterial();
		const auto traits = SpellForms::TraitsFor(a_spells.front());
		bolt.rangePercent = traits.rangePercent;
		bolt.containment = traits.containment;
		bolt.power = ChargeMode::CastPower();
		if (auto* donor = FusionLook::DonorFor(a_spells.front())) {
			bolt.look = FusedLookFor(a_spells.front(), donor);
		} else {
			bolt.look = LookFor(a_spells.front());
		}
		bolt.look = LookForWeaponForm(bolt.form, bolt.look);
		SetRoundModel(bolt.look ? bolt.look->mesh : std::string{});
		{
			const BoltLook plain{};
			const auto&    look = bolt.look ? *bolt.look : plain;
			const float speed = bolt.form == WeaponForm::Sling ? Arc7::speed : BoltSpeed() * look.speed;
			SetRoundFlight(speed, speed * static_cast<float>(kBoltLife.count()) * 0.5f * look.reach *
				(bolt.rangePercent / 100.0f));
		}
		const unsigned hand = WeaponRunes::IsLeft();
		auto& g_pending = g_pendingByHand[hand];
		auto& g_waiting = g_waitingByHand[hand];
		if (g_waiting && now - g_waiting->at <= kBoltWindow) {
			const auto id = g_waiting->id;
			BindBolt(std::move(bolt), g_waiting->proj, id);
			g_roles[id] = static_cast<int>(GunShot::kBolt);
			g_waiting.reset();
			REX::INFO("[LiveProjectile] Conduit round {:08X}: carries the plain spell (cast came after the round)", id);
			return true;
		}
		g_pending = std::move(bolt);
		return true;
	}

	void PrimeRound()
	{
		if (!g_installed || !SpellReplacesShot()) {
			return;
		}
		const auto compiled = WeaponRunes::Compile();
		if (!compiled.valid || compiled.branches.empty() || compiled.branches[0].spells.empty()) {
			return;
		}
		auto*          primary = compiled.branches[0].spells.front();
		RE::SpellItem* fusedDelivery = nullptr;
		RE::SpellItem* donor = nullptr;
		const auto*    found = FusionLook::Pending(fusedDelivery, donor) ? FusedLookFor(fusedDelivery, donor) :
		                                                                    LookFor(primary);
		const auto form = ConduitClone::EquippedForm(Essence::PlayerActor());
		found = LookForWeaponForm(form, found);
		const BoltLook plain{};
		const auto&    look = found ? *found : plain;
		const float    speed = form == WeaponForm::Sling ? Arc7::speed : BoltSpeed() * look.speed;
		SetRoundModel(found ? found->mesh : std::string{});
		SetRoundFlight(speed, speed * static_cast<float>(kBoltLife.count()) * 0.5f * look.reach);
	}

	namespace
	{
		// A parked bolt no round picked up (a pull without a round, or the round
		// came first and was already decided): apply it the old way, on a picked
		// target, so a paid-for spell is never lost silently.
		void ExpirePendingBolt(unsigned hand)
		{
			auto& g_pending = g_pendingByHand[hand];
			auto& g_waiting = g_waitingByHand[hand];
			std::optional<Bolt> late;
			{
				std::scoped_lock lock(g_boltLock);
				if (g_waiting && std::chrono::steady_clock::now() - g_waiting->at > kBoltWindow) {
					// No cast came for this round (refused, fizzled): it fires nothing.
					RemoveShot(g_waiting->proj);
					g_roles[g_waiting->id] = static_cast<int>(GunShot::kRemove);
					REX::INFO("[LiveProjectile] Conduit round {:08X}: no cast came, removed", g_waiting->id);
					g_waiting.reset();
				}
				if (!g_pending || std::chrono::steady_clock::now() - g_pending->at <= kBoltWindow) {
					return;
				}
				late = std::move(g_pending);
				g_pending.reset();
			}
			// Impact-delivered forms require an actual round.
			if (late->chainEmitters || HasImpactBurst(late->form) || CustomImpact(late->spells) || late->rangePercent != 100) return;
			std::size_t applied = 0;
			for (auto* spell : late->spells) {
				if (auto* target = Targeting::PickSpellTarget(late->caster, spell)) {
					applied += VmBridge::CastSpell(late->caster, spell, target) ? 1 : 0;
				}
			}
			REX::INFO(
				"[LiveProjectile] no Conduit round took the plain spell; applied {} of {} on a picked target.",
				applied, late->spells.size());
		}

		// Each frame, for every live bolt missile: homing turns it toward its target,
		// weave swings it around its heading (speed unchanged), and a proximity sweep
		// over the stretch it just flew catches a body the engine's collision missed.
		// Engine writes and casts happen after the lock is let go.
		void FlyBolts(float a_seconds)
		{
			constexpr float kStep = 0.5f;       // sweep spacing (m)
			constexpr float kBody = 0.9f;       // how close to a body counts as a hit (m)
			constexpr float kChestDrop = 1.0f;  // missile at chest height, actor origin at the feet (m)

			struct Steer
			{
				RE::NiPointer<RE::TESObjectREFR> round;
				RE::NiPoint3                     velocity;
			};
			struct Hit
			{
				RE::Actor*                       caster;
				std::vector<RE::SpellItem*>      spells;
				RE::Actor*                       victim;
				RE::NiPointer<RE::TESObjectREFR> end;  // null: a piercing bolt goes on
				WeaponForm form{ WeaponForm::Standard };
				std::uint32_t material{ 0 };
				float scale{ 1.0f };
			};
			struct TrailPoint { RE::NiPoint3 position, heading; std::uint32_t material; };
			std::vector<TrailPoint> trails;
			std::vector<Steer>                            steers;
			std::vector<Hit>                              hits;
			std::vector<RE::NiPointer<RE::TESObjectREFR>> released;  // let go outside the lock
			{
				std::vector<ChainImpact> impacts;
                { std::scoped_lock lock(g_boltLock); impacts.swap(chainImpacts); }
                for(const auto& impact:impacts) ApplyChainImpact(impact);
                std::vector<Burst> bursts;
				{
					std::scoped_lock lock(g_burstLock);
					bursts.swap(g_bursts);
				}
				for (auto& b : bursts) {
					BurstNow(b.round.get(), b.heading, "impact");
				}
			}
			const bool stages = Stages().enabled;
			const float localG = PlanetContext::LocalGravity();
			// Do not stack simulated gravity on a carrier with native gravity.
			const bool nativeDrop = g_roundForm && g_roundFlightOK && g_roundForm->data.gravity != 0.f;
			{
				std::scoped_lock lock(g_boltLock);
				for (auto it = g_bolts.begin(); it != g_bolts.end();) {
					auto& [id, bolt] = *it;
					auto* proj = static_cast<RE::Projectile*>(bolt.round.get());
					if (!proj || proj->IsDeleted() || proj->IsDisabled()) {
						if (bolt.stage == 1 && proj) {
							FLP::Morph::ForgetRef(proj);
						}
						released.push_back(std::move(bolt.round));
						it = g_bolts.erase(it);
						continue;
					}
					bolt.age += a_seconds;
					const BoltLook plain{};
					const auto&    look = bolt.look ? *bolt.look : plain;
					const auto     now = proj->GetPosition();
					BoltThermal::Sample sample;
					const auto& tuning = Stages();
					if (tuning.frictionHeat) {
						sample = BoltThermal::Step(bolt.thermal, tuning.thermal, PlanetContext::AirDensity(),
							PlanetContext::TemperatureC(), VecLen(proj->velocity), a_seconds);
					}

					// Its model's parts: registered on the first frame the round has 3D
					// (the bolt's own sidecar, handed over directly: the round record's
					// model may already belong to the next pull), then worn through
					// their stages over the flight, burst at the end of its reach.
					if (stages && bolt.stage == 0 && Has3D(proj)) {
						const auto& sidecar = StageSidecar(bolt.look ? bolt.look->mesh : std::string{});
						std::int32_t parts = 0;
						if (!sidecar.empty()) {
							SFCF_TICK(parts = FLP::Morph::ApplySegmentJson(proj, sidecar));
						}
						bolt.stage = parts > 0 ? 1 : -1;
						if (bolt.stage == 1) {
							FLP::Morph::PinRef(proj);
							if (bolt.containment) {
								SFCF_TICK(FLP::Morph::SetFill(proj, bolt.containment / 100.0f));
							}
							if (!Stages().spill || bolt.containment) {
								FLP::Morph::SetQuiet(proj, true);
							}
							REX::INFO("[LiveProjectile] bolt {:08X}: {} part(s) of {} staged over {:.1f} s (wear {:.2f}, swell {:.2f}).",
								id, parts, bolt.look->mesh, bolt.life, bolt.plan.wear, bolt.plan.swell);
						}
					}
					if (bolt.stage == 1) {
						const float t = std::clamp(bolt.age / bolt.life, 0.0f, 1.0f);
						// Swell only when it changed visibly (each call is a full MorphDrive pass).
						const float fill = t * bolt.plan.swell;
						if (bolt.plan.swell > 0.0f && std::fabs(fill - bolt.shownFill) >= 0.05f) {
							bolt.shownFill = fill;
							SFCF_TICK(FLP::Morph::SetFill(proj, fill));
						}
						// Integrate heating every tick; apply stage wear at most four times a second.
						if (bolt.plan.wear > 0.0f) {
							if (tuning.frictionHeat) {
								bolt.wearBank += sample.damage * bolt.plan.wear * tuning.hp / 24.f;
							} else {
								bolt.wearBank += tuning.hp * bolt.plan.wear * a_seconds / bolt.life;
							}
							bolt.wearClock += a_seconds;
							if (bolt.wearClock >= 0.25f) {
								if (bolt.wearBank > 0.f) {
									if (tuning.frictionHeat) {
										SFCF_TICK((void)FLP::Morph::DamageAllThermal(proj, bolt.wearBank, sample.speed, sample.heatC));
									} else {
										SFCF_TICK((void)FLP::Morph::DamageAll(proj, bolt.wearBank));
									}
								}
								bolt.wearBank = 0.0f;
								bolt.wearClock = 0.0f;
							}
						}
						if (bolt.age >= bolt.life) {
							BurstNow(proj, bolt.heading, "end of reach");
							bolt.stage = -1;
						}
					}

					if (bolt.target && look.homing > 0.0f) {
						if (auto* target = RE::TESForm::LookupByID<RE::Actor>(bolt.target); target && !target->IsDead()) {
							auto want = target->GetPosition();
							want.z += kChestDrop;
							want -= now;
							if (want.Unitize() > 0.0f) {
								const float turn = std::clamp(look.homing * 4.0f * a_seconds, 0.0f, 1.0f);
								bolt.heading = bolt.heading + (want - bolt.heading) * turn;
								bolt.heading.Unitize();
							}
						}
					}
					const bool launcher = bolt.form == WeaponForm::Launcher;
					const float drop = nativeDrop ? 0.f : BoltGravity::Acceleration(localG, bolt.form == WeaponForm::Sling ? 1.f : tuning.gravityScale, launcher);
					const float weave = std::sin(bolt.age * 9.f) * look.wobble * .45f;
					const bool guided = (bolt.target && look.homing > 0.f) || look.wobble > 0.f;
					if (drop > 0.f || guided) {
						// Straight shots retain external redirects. Guided shots keep a
						// heading without the previous tick's cosmetic weave.
						auto current = proj->velocity;
						float speed = current.Unitize();
						if (!guided || VecLen(bolt.heading) < .001f) bolt.heading = current;
						RE::NiPoint3 velocity{};
						if (BoltGravity::Step(bolt.heading, speed, velocity, drop, a_seconds, weave)) {
							bolt.speed = speed;
							steers.push_back({ bolt.round, velocity });
						}
					}
					// Chain carriers require a native impact, never a proximity hit.
                    if(bolt.chainEmitters) { bolt.last=now; ++it; continue; }
                    if (bolt.form == WeaponForm::Bow && bolt.age >= bolt.trailAt) {
						bolt.trailAt = bolt.age + 0.10f;
						trails.push_back({ now, bolt.heading, bolt.material });
						auto center = now;
						center.z -= kChestDrop;
						for (auto* actor : Targeting::HostilesNearPoint(bolt.caster, center, 1.4f)) {
							if (bolt.trailHits.size() >= 6) break;
							if (std::ranges::find(bolt.trailHits, actor->GetFormID()) != bolt.trailHits.end()) continue;
							bolt.trailHits.push_back(actor->GetFormID());
							hits.push_back({ bolt.caster, bolt.spells, actor, {}, WeaponForm::Standard, 0, 0.25f });
						}
					}

					auto        span = now - bolt.last;
					const float len = span.Unitize();
					RE::Actor*  victim = nullptr;
					for (float s = 0.0f;; s = (std::min)(s + kStep, len)) {
						auto probe = bolt.last + span * s;
						probe.z -= kChestDrop;
						for (auto* actor : Targeting::ActorsNearPoint(bolt.caster, probe, kBody, bolt.caster)) {
							if (actor && !actor->IsDead() &&
								std::ranges::find(bolt.struck, actor->GetFormID()) == bolt.struck.end()) {
								victim = actor;
								break;
							}
						}
						if (victim || s >= len) {
							break;
						}
					}
					bolt.last = now;
					if (victim) {
						bolt.struck.push_back(victim->GetFormID());
						REX::INFO("[LiveProjectile] bolt {:08X} reached {:08X} after {:.1f} m / {:.2f} s.", id,
							victim->GetFormID(), now.GetDistance(bolt.from), bolt.age);
						if (look.pierce && !HasImpactBurst(bolt.form) && !CustomImpact(bolt.spells)) {
							hits.push_back({ bolt.caster, bolt.spells, victim, {} });
						} else {
							if (bolt.stage == 1) {
								BurstNow(proj, bolt.heading, "hit");
								bolt.stage = -1;
							}
							hits.push_back({ bolt.caster, bolt.spells, victim, bolt.round, bolt.form, bolt.material });
							released.push_back(std::move(bolt.round));
							it = g_bolts.erase(it);
							continue;
						}
					}
					++it;
				}
			}
			for (auto& st : steers) {
				auto*       proj = static_cast<RE::Projectile*>(st.round.get());
				if (proj->IsDeleted() || proj->IsDisabled()) continue;
				proj->velocity = st.velocity;
				proj->movementDirection = st.velocity;
				proj->movementDirection.Unitize();
			}
			for (const auto& trail : trails) VisualFx::Overlay(trail.position, trail.heading, trail.material, 4u, 0.7f, 0.35f);
			for (auto& hit : hits) {
				if (hit.scale >= 1.0f && (HasImpactBurst(hit.form) || CustomImpact(hit.spells))) {
					ApplyImpactBurst(hit.caster, hit.spells, hit.victim->GetPosition(), hit.victim, hit.form, hit.material);
				} else {
					for (auto* spell : hit.spells) {
						if (hit.scale < 1.0f) {
							if (!spell || Targeting::IsSelfSpell(spell)) continue;
							auto* scaled = SpellForms::ForCast(spell, hit.caster, hit.scale);
							if (scaled == spell) continue;  // no full-strength fallback for trail hits
							spell = scaled;
						}
						(void)VmBridge::CastSpell(hit.caster, spell, hit.victim);
					}
				}
				if (auto* proj = static_cast<RE::Projectile*>(hit.end.get())) {
					proj->scale = 0.001f;  // its spell is spent: the engine drops it past its range
					proj->range = 0.01f;
				}
			}
		}
	}

	void ClearQueue()
	{
		g_queue.clear();
	}

	void SyncLoadout()
	{
		const bool conduitLive =
			Config::Get().LiveProjectileEnabled() || Config::Get().RicochetEnabled();
		if (!conduitLive && !Config::Get().MagitechEnabled()) {
			Arm({});
			MagiTechRuntime::SyncLoadout({});
			return;
		}

		Grid::CompiledSpell compiled;
		if (DualCast::FusionRequested()) {
			compiled = DualCast::Mutate();
			if (!compiled.valid || compiled.branches.empty()) {
				compiled = Grid::Compile();
			}
		} else {
			compiled = Grid::Compile();
		}
		MagiTechRuntime::SyncLoadout(compiled);
        // A tap can create the missile before ChargeMode observes a held key.
        // Prime on a change of the docked root, before the first trigger pull.
        auto* root=compiled.valid && !compiled.branches.empty() && !compiled.branches.front().spells.empty() ?
            compiled.branches.front().spells.front() : nullptr;
        if(!root || root->GetFormID()!=primedChain) {
            if(primedChain) {
                primedChain=0;
                SetRoundModel({});
                SetRoundFlight(0,0);
            }
            if(root && g_installed && SpellReplacesShot() &&
               (Targeting::IsChainSpell(root) || Targeting::IsFlailSpell(root) || Targeting::IsHostOfChainsSpell(root)) &&
               !WeaponRunes::IsLeft()) {
                auto* current=WeaponRunes::Weapon(false);
                if(current && current==
                    SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(Config::Get().ConduitWeapon())) {
                    PrimeRound();
                if(g_roundForm) {
                    primedChain=root->GetFormID();
                    REX::INFO("[ChainImpact] prepared {:08X} mesh {}",primedChain,g_roundModelNow);
                }
                }
            }
        }

		if (!conduitLive) {
			Arm({});
			return;
		}

		if (compiled.valid && !compiled.branches.empty()) {
			// Echoes of Mystralia base (form + adjacent runes). Magi-Tech
			// spellshapes stack onto that shot at their strengths â€” they do
			// not replace the grid compile.
			ShotPatchDef shot = compiled.branches[0].shot;
			MagiTechRuntime::Patch(shot, compiled.branches[0].spells);
			Arm(shot);
			const auto extra = Parts::Get().extraPellets;
			auto       count = compiled.branches[0].projectiles + extra;
			count = std::clamp(count, 1u, Config::Get().PartsMaxProjectiles());
			SetVolley(count);
		} else {
			Arm({});
			SetVolley(1 + Parts::Get().extraPellets);
		}
	}

	void SetVolley(std::uint32_t a_count)
	{
		const auto n = std::max<std::uint32_t>(1, a_count);
		if (n != g_volleyCount) {
			g_volleyIndex = 0;
			g_muzzleSet = false;
		}
		g_volleyCount = n;
	}

	void Update(float a_seconds)
	{
		TickWrap();
        TickSlingHits(a_seconds);
		ExpirePendingBolt(0);
		ExpirePendingBolt(1);
		if (a_seconds > 0.0f) {
			TickRecords(a_seconds);
			FlyBolts((std::min)(a_seconds, 0.1f));
			TickVolley((std::min)(a_seconds, 0.1f));
			TickNativeThermal((std::min)(a_seconds, 0.1f));
			g_nativeSplitSweep += a_seconds;
			if (g_nativeSplitSweep >= 1.f) {
				g_nativeSplitGate.Advance(g_nativeSplitSweep, [](std::uint32_t id) {
					return RE::TESForm::LookupByID<RE::Projectile>(id) != nullptr;
				});
				g_nativeSplitSweep = 0.f;
			}
		}
		if (g_grow.empty()) {
			return;
		}

		std::vector<RE::TESFormID> dead;
		dead.reserve(g_grow.size());
		for (auto& [id, grow] : g_grow) {
			auto* proj = RE::TESForm::LookupByID<RE::Projectile>(id);
			if (!proj) {
				dead.push_back(id);
				continue;
			}
			grow.age += std::max(0.0f, a_seconds);
			ApplyGrowFrame(proj, grow);
		}
		for (const auto id : dead) {
			Forget(id);
		}
	}

	NativeSplit::Ledger::Reservation ReserveNativeSplit(std::uint32_t a_id, RE::Projectile* a_proj)
	{
		if (!a_proj) a_proj = RE::TESForm::LookupByID<RE::Projectile>(a_id);
		return g_nativeSplitGate.Acquire(a_id, reinterpret_cast<std::uintptr_t>(a_proj));
	}

	bool NativeSplitConsumed(std::uint32_t a_id)
	{
		return g_nativeSplitGate.Consumed(a_id);
	}

	NativeSplitState SplitState(std::uint32_t a_id)
	{
		const auto& cfg = Config::Get();
		NativeSplitState result{ cfg.FlightMass(), cfg.FlightSpeed(), cfg.FlightRadius(),
			PlanetContext::TemperatureC(), false };
		// Snapshot the current speed if this form is still discoverable; use the
		// last positive sample when the engine has stopped it on contact.
		if (auto* proj = RE::TESForm::LookupByID<RE::Projectile>(a_id)) TrackNativeThermal(proj);
		std::scoped_lock lock(g_nativeThermalLock);
		if (const auto it = g_nativeThermal.find(a_id); it != g_nativeThermal.end()) {
			const auto& state = it->second;
			result.mass *= state.scale * state.scale * state.scale;
			result.radius *= state.scale;
			if (state.speedMS > 0.f) result.speed = state.speedMS * kFlightUnitsPerMetre;
			result.temperatureC = state.temperatureC;
			result.tracked = true;
		}
		return result;
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	bool Ours(RE::Projectile* a_proj)
	{
		return IsOurShot(a_proj);
	}
}
