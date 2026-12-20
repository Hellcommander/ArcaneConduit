#include "LiveProjectile.h"
#include "KnifeInventory.h"
#include "BoltThermalCore.h"
#include "BoltGravity.h"
#include "MaterialHeat.h"
#include "MaterialCatalog.h"
#include "KineticDelivery.h"
#include "Host.h"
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
#include "SpellForms.h"
#include "SpellCraft.h"
#include "ImportedSpellRuntime.h"
#include "DimRift.h"
#include "Hydro.h"
#include "Portal.h"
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
#include "Groundburst.h"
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

#include "Util/EditorIDIndex.h"
#include "Util/PrimaryVtable.h"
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
		// Projectile adds from 0x130. UpdateImpl is 0x139 -- do not hook it.
		// IsGrenadeProjectile is the bounce gate grenades already use.
		constexpr std::size_t kIsGrenadeProjectileIndex = 0x131;
		constexpr std::size_t kInitializeImplIndex = 0x154;
		constexpr std::size_t kProcessImpactsIndex = 0x13A;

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
				return id ? std::string_view{ id } : std::string_view{};
			};
			if (a_proj->spell && SpellForms::TraitsFor(a_proj->spell->As<RE::SpellItem>()).recordRadius) return false;
			if (edidOf(a_proj->GetBaseObject().get()) == "Arc_Proj_MagitechShell") {
				return true;
			}
			return edidOf(a_proj->ammoSource) == "Arc_Ammo_MagitechShell";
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
		std::optional<Bolt>                       g_pending;  // cast done, round not seen yet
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
		std::optional<WaitingRound> g_waiting;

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
			const auto compiled = Grid::Compile();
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
			return a_form == WeaponForm::Launcher || a_form == WeaponForm::Bow;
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
					for (auto* target : weaponTargets) (void)VmBridge::CastSpell(caster, spell, target);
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
						ApplyImpactBurst(caster, reduced, at, victim, WeaponForm::Standard, p.material, p.blastScale);
					} else {
						ApplyImpactBurst(caster, p.spells, at, victim, WeaponForm::Standard, p.material, p.blastScale);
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
				if ((HasImpactBurst(it->second.form) || CustomImpact(it->second.spells)) && std::ranges::all_of(a_proj->impacts, [&](const auto& impact) {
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
				bolt = std::move(it->second);
				g_bolts.erase(it);
			}
			if (bolt.stage == 1) {
				std::scoped_lock lock(g_burstLock);
				g_bursts.push_back({ RE::NiPointer<RE::TESObjectREFR>(a_proj), bolt.heading });
			}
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
			float radius{}, dps{}, remaining{}, visualDelay{};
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
			const float search = length * .5f + effect.radius + 1.f;
			effect.visualDelay -= dt;
			for (auto* actor : Targeting::HostilesNearPoint(caster, center, search)) {
				auto rel = actor->GetPosition() - from;
				rel.z += .85f;
				const float along = rel.Dot(dir);
				const float fraction = Device::Delivery::Exposure(length, along, (rel - dir * along).SqrLength(), effect.radius);
				const float damage = effect.dps * dt * fraction;
				if (!(damage > 0.f)) continue;
				Kinetics::ApplyDamage(actor, damage);
				Kinetics::Track(actor, caster);
				(void)Havok::Impulse(actor, dir * (damage * .35f));
				if (effect.visualDelay <= 0.f) {
					MaterialFx::EmitDebris(actor->GetPosition(), effect.material, .18f);
					Audio::Play(effect.kind == Device::Delivery::Kind::Cograil ? "cograil_hit" : "starspike_hit", actor->GetPosition(), false);
					effect.visualDelay = .15f;
				}
			}
		}

		struct GuidedRecord
		{
			RE::Projectile* instance{}; // identity only, resolve by ID on every tick
			RecordMotion::Settings settings;
			RecordMotion::Contacts contacts;
			RecordMotion::Helix<RE::NiPoint3> spiral;
			float radius{}, turns{};
			FlightEffect effect;
			Seeking::Guidance guidance;
			RE::NiPoint3 launch{};
			float orbitLeft{}, life{15.f};
		};
		std::unordered_map<RE::TESFormID,GuidedRecord> g_guidedRecords;

		void TrackRecord(RE::Projectile* proj)
		{
			if (!proj || !proj->spell || !proj->GetFormID() || proj->GetFormType()!=RE::FormType::kPMIS) return;
			auto* spell = proj->spell->As<RE::SpellItem>();
			if (!spell || SpellForms::ProjectileRecipe(spell,proj->GetBaseObject().get()).empty()) return;
			const auto traits = SpellForms::TraitsFor(spell);
			const auto& motion = traits.motion;
			const auto kind = Device::Delivery::Resolve(traits.tuning.variant);
			const auto& cfg = Config::Get();
			const bool rail = kind == Device::Delivery::Kind::Cograil;
			bool trail = traits.tuning.projectileImpact && Device::Delivery::InFlight(kind) &&
				(rail ? cfg.CograilEnabled() : cfg.StarSpikeEnabled());
			if (trail) {
				const auto cap = rail ? cfg.CograilMaxLive() : cfg.StarSpikeMaxLive();
				const auto count = std::count_if(g_guidedRecords.begin(), g_guidedRecords.end(), [kind](const auto& item) {
					return item.second.effect.kind == kind && item.second.effect.remaining > 0.f;
				});
				trail = static_cast<std::size_t>(count) < cap;
			}
			const bool spiral = traits.tuning.projectileImpact && traits.tuning.variant == "Spirally" && cfg.SpirallyEnabled();
			if (!motion.Active() && !trail && !spiral) return;
			auto& state = g_guidedRecords[proj->GetFormID()];
			state = {};
			state.instance = proj;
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
		}

		void TickRecords(float dt)
		{
			for (auto it=g_guidedRecords.begin(); it!=g_guidedRecords.end();) {
				auto* proj=RE::TESForm::LookupByID<RE::Projectile>(it->first);
				auto& s=it->second;
				if (!proj || proj!=s.instance || (s.life-=dt)<=0.f) {
					it=g_guidedRecords.erase(it);
					continue;
				}
				++it;
				if (s.effect.remaining > 0.f) SweepFlight(s.effect, proj, proj->GetPosition(), dt);
				if (!s.settings.homing && s.orbitLeft<=0.f && !s.turns) continue;
				auto* ref=ResolveRefrHandle(proj->shooterHandle);
				auto* caster=ref ? ref->As<RE::Actor>() : nullptr;
				if (!caster) continue;
				auto velocity=proj->velocity - s.spiral.lateral;
				auto dir=velocity;
				const float speed=dir.Unitize();
				if (!(speed>.01f) || !std::isfinite(speed)) continue;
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
						(std::min)(dt,.1f),s.guidance,nullptr) && !s.turns) continue;
					velocity=dir*speed;
					if (s.turns) {
						velocity += s.spiral.Step(dir, speed, s.radius, s.turns, dt);
						dir = velocity;
						dir.Unitize();
					}
				}
				proj->velocity=velocity;
				proj->movementDirection=dir;
				(void)Havok::Drive(proj,velocity);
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
				Seeking::Relock(s.guidance);
				auto dir=velocity;
				if (!(dir.Unitize()>.01f)) return false;
				proj->velocity=velocity;
				proj->movementDirection=dir;
				proj->data.location=center+dir*(actor ? .35f : .05f);
				(void)Havok::Drive(proj,velocity);
				for (auto& impact:proj->impacts) impact.processed=true;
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
			const auto traits = SpellForms::TraitsFor(spell);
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
				const std::string source(recipe);
				if (traits.tuning.projectileImpact) {
					const auto device = Device::Delivery::Resolve(traits.tuning.variant);
					if (device != Device::Delivery::Kind::None) {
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
						const Telekinesis::Impact impact{center,proj->velocity,target ? target->As<RE::Actor>() : nullptr};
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
				recordHits.erase(a_self->GetFormID());
				g_guidedRecords.erase(a_self->GetFormID());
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
			if (a_self && g_guidedRecords.contains(a_self->GetFormID())) {
				const auto id = a_self->GetFormID();
				auto& state = g_guidedRecords.at(id);
				if (state.instance == a_self && state.effect.remaining > 0.f) {
					for (const auto& hit : a_self->impacts) {
						if (hit.processed || (hit.collidee && hit.collidee == a_self->shooterHandle)) continue;
						SweepFlight(state.effect, a_self, hit.location.position, 0.f);
						break;
					}
				}
				RecordImpact(a_self);
				if (ContinueRecord(a_self)) {
					// Skip the engine separation offset after a pierce or bounce.
					if (auto it = g_guidedRecords.find(id); it != g_guidedRecords.end() && it->second.instance == a_self)
						it->second.effect.previous = a_self->GetPosition();
					return false;
				}
				if (auto it = g_guidedRecords.find(id); it != g_guidedRecords.end() && it->second.instance == a_self)
					it->second.effect.remaining = 0.f;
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

			const bool result = call ? call(a_self) : false;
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
				REL::Relocation<std::uintptr_t> vtable{ addr };

				Originals orig;
				orig.init = reinterpret_cast<InitFn>(
					vtable.write_vfunc(kInitializeImplIndex, &HookedInitializeImpl));
				orig.impacts = reinterpret_cast<ImpactsFn>(
					vtable.write_vfunc(kProcessImpactsIndex, &HookedProcessImpacts));
				orig.grenade = reinterpret_cast<GrenadeFn>(
					vtable.write_vfunc(kIsGrenadeProjectileIndex, &HookedIsGrenadeProjectile));

				if (!orig.init && !orig.impacts && !orig.grenade) {
					REX::WARN(
						"[LiveProjectile] {} slots {:#x}/{:#x}/{:#x} were empty.",
						a_name,
						kIsGrenadeProjectileIndex,
						kProcessImpactsIndex,
						kInitializeImplIndex);
					return false;
				}

				g_orig[addr] = orig;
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

	void Clear()
	{
		g_armed = {};
		g_queue.clear();
		g_live.clear();
		recordHits.clear();
		g_guidedRecords.clear();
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
			g_pending.reset();
			g_waiting.reset();
			g_roles.clear();
		}
	}

    std::optional<bool> CastWithTraits(RE::Actor* caster, RE::SpellItem* spell)
    {
        const auto traits = SpellForms::TraitsFor(spell);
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
		if (!traits.knife && !traits.fill && traits.volley <= 1 && !traits.spiral && !traits.ricochets && traits.spread == 100) return std::nullopt;
		if (!caster || !caster->parentCell || !WorldRay::Ready()) return false;
		const auto profile = SpellCraft::Volley(static_cast<int>(std::min(emitters, 6u)), traits.volley);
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
		if (!(speed > 0 && mass > 0)) return false;
		payload->mass = mass * payload->size * payload->size * payload->size;
		payload->damageLimit = cfg.FlightMaxDamage() / traits.volley;
		payload->restitution = std::clamp(cfg.FlightRestitution(), 0.0f, 1.0f);
		payload->bounceRange = cfg.FlightBounceRange() / kFlightUnitsPerMetre;
		payload->speed = speed / kFlightUnitsPerMetre * (shot.speedMult > 0.0f ? std::clamp(shot.speedMult, 0.25f, 2.5f) : 1.0f);
		payload->homing = std::clamp(shot.homingBlend, 0.0f, 1.0f);
		for (auto* spell : spells) {
			if (!spell || Targeting::IsSelfSpell(spell)) continue;
			if (traits.fill && spell == spells.front() && spell->listOfEffects.empty()) continue;
			auto* scaled = traits.volley > 1 ? SpellForms::ForCast(spell, caster, profile.magnitude) : spell;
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
		return true;
	}

	bool CarryOnBolt(const std::vector<RE::SpellItem*>& a_spells, RE::Actor* a_caster)
	{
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
			const float speed = BoltSpeed() * look.speed;
			SetRoundFlight(speed, speed * static_cast<float>(kBoltLife.count()) * 0.5f * look.reach *
				(bolt.rangePercent / 100.0f));
		}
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
		const auto compiled = Grid::Compile();
		if (!compiled.valid || compiled.branches.empty() || compiled.branches[0].spells.empty()) {
			return;
		}
		auto*          primary = compiled.branches[0].spells.front();
		RE::SpellItem* fusedDelivery = nullptr;
		RE::SpellItem* donor = nullptr;
		const auto*    found = FusionLook::Pending(fusedDelivery, donor) ? FusedLookFor(fusedDelivery, donor) :
		                                                                    LookFor(primary);
		found = LookForWeaponForm(ConduitClone::EquippedForm(Essence::PlayerActor()), found);
		const BoltLook plain{};
		const auto&    look = found ? *found : plain;
		const float    speed = BoltSpeed() * look.speed;
		SetRoundModel(found ? found->mesh : std::string{});
		SetRoundFlight(speed, speed * static_cast<float>(kBoltLife.count()) * 0.5f * look.reach);
	}

	namespace
	{
		// A parked bolt no round picked up (a pull without a round, or the round
		// came first and was already decided): apply it the old way, on a picked
		// target, so a paid-for spell is never lost silently.
		void ExpirePendingBolt()
		{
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
			if (HasImpactBurst(late->form) || CustomImpact(late->spells) || late->rangePercent != 100) return;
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
					const float drop = nativeDrop ? 0.f : BoltGravity::Acceleration(localG, tuning.gravityScale, launcher);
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
		ExpirePendingBolt();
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
