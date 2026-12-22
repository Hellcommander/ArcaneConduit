#include "NeedleShower.h"
#include "Muzzle.h"

#include "Audio.h"
#include "BurgeoningGrowth.h"
#include "Config.h"
#include "Construct.h"
#include "ElectricOrb.h"
#include "EnergyLeach.h"
#include "Essence.h"
#include "Havok.h"
#include "HostOfChains.h"
#include "Input.h"
#include "MouthInput.h"
#include "Kinetics.h"
#include "Liquid.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "Overheat.h"
#include "Piercing.h"
#include "Targeting.h"
#include "Travel.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::NeedleShower
{
	namespace
	{
		constexpr float kChest = 1.15f;  // metres
		constexpr std::uint32_t kIce = 8;
		constexpr int kParts = 4;

		enum class Mode : std::uint8_t
		{
			kShower,
			kField,
			kSeed
		};

		enum class State : std::uint8_t
		{
			kNeedle,
			kGas
		};

		enum class HitFaction : std::uint8_t
		{
			kEnemy,
			kFriendly,
			kCaster,
			kNeutral
		};

		enum class Part : std::uint8_t
		{
			kHead,
			kTorso,
			kArms,
			kLegs
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct PendingHang
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> extras;
			std::uint32_t              projectiles{ 1 };
			std::string                hint;
			float                      life{ 8.0f };
		};

		struct Shard
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			State                      state{ State::kNeedle };
			RE::NiPoint3               pos;
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			RE::NiPoint3               center;
			float                      speed{ 45.0f };  // m/s
			float                      radius{ 0.17f };  // metres
			float                      gasRadius{ 1.2f };
			float                      damage{ 18.0f };
			float                      chill{ 1.0f };
			float                      life{ 1.6f };
			float                      gasLeft{ 0.0f };
			float                      age{ 0.0f };
			float                      phaseAngle{ 0.0f };
			float                      stored{ 0.0f };
			std::uint32_t              material{ kIce };
			std::uint32_t              pierceLeft{ 0 };
			bool                       growth{ false };
			bool                       chaos{ false };
			bool                       orbit{ false };
			bool                       twin{ false };
			bool                       capacitor{ false };
			bool                       phased{ false };
			std::vector<Immune>        immune;
		};

		struct Channel
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Mode                       mode{ Mode::kShower };
			RE::NiPoint3               origin;
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			float                      elapsed{ 0.0f };
			float                      remaining{ 6.0f };
			float                      spawnAcc{ 0.0f };
			float                      rate{ 6.0f };
			float                      fatten{ 1.0f };
			std::uint32_t              stack{ 1 };
			std::uint32_t              loopSound{ 0 };
			bool                       channel{ true };
			bool                       growth{ false };
			bool                       chaos{ false };
			bool                       orbit{ false };
			bool                       twin{ false };
			bool                       capacitor{ false };
			bool                       pierce{ false };
		};

		struct PartFrost
		{
			float chill{ 0.0f };
			bool  frozen{ false };
			float freezeLeft{ 0.0f };
			float fractureCd{ 0.0f };
			float bleed{ 0.0f };
			float bleedLeft{ 0.0f };
		};

		struct HostFrost
		{
			PartFrost parts[kParts]{};
		};

		std::vector<Channel>                         g_channels;
		std::vector<Shard>                           g_shards;
		std::vector<PendingHang>                     g_hangs;
		std::unordered_map<RE::TESFormID, HostFrost> g_frost;
		RE::NiPoint3                                 g_lastImpact{};
		bool                                         g_haveImpact{ false };
		float                                        g_spawnSfx{ 0.0f };

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().NeedleShowerEnabled();
		}

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			const auto lower = [](unsigned char a_c) {
				return static_cast<char>(std::tolower(a_c));
			};
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool ok = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					if (lower(static_cast<unsigned char>(a_hay[i + j])) !=
					    lower(static_cast<unsigned char>(a_needle[j]))) {
						ok = false;
						break;
					}
				}
				if (ok) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] std::uint32_t IceMat()
		{
			if (const auto id = FLP::Catalog::Lookup("ice")) {
				return *id;
			}
			return static_cast<std::uint32_t>(FLP::Emit::Material::Ice);
		}

		[[nodiscard]] RE::NiPoint3 Facing(RE::Actor* a_caster)
		{
            RE::NiPoint3 mouth,axis;
            if(Muzzle::Mouth(a_caster,mouth,axis)) return axis;
			if (!a_caster) {
				return { 0.0f, 1.0f, 0.0f };
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			RE::NiPoint3 dir{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			if (dir.Unitize() <= 0.0f) {
				return { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] RE::NiPoint3 ChestOf(RE::Actor* a_actor)
		{
			auto p = a_actor->GetPosition();
			p.z += kChest;
			return p;
		}

		[[nodiscard]] RE::NiPoint3 MuzzleOf(RE::Actor* a_caster)
		{
			auto p = a_caster->GetPosition();
			p.z += Config::Get().NeedleShowerLaunchHeight();
			p = Muzzle::From(a_caster, p);
			return p;
		}

		[[nodiscard]] bool ChannelHeld()
		{
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		[[nodiscard]] Mode ParseMode(std::string_view a_text, std::string_view a_hint)
		{
			if (ContainsI(a_hint, "seed") || ContainsI(a_hint, "node") ||
			    ContainsI(a_hint, "mine") || ContainsI(a_hint, "capacitor")) {
				return Mode::kSeed;
			}
			if (ContainsI(a_hint, "field") || ContainsI(a_hint, "storm") ||
			    ContainsI(a_hint, "cloud")) {
				return Mode::kField;
			}
			if (ContainsI(a_text, "seed")) {
				return Mode::kSeed;
			}
			if (ContainsI(a_text, "field")) {
				return Mode::kField;
			}
			return Mode::kShower;
		}

		[[nodiscard]] HitFaction FactionOf(RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_victim) {
				return HitFaction::kNeutral;
			}
			if (a_caster && a_victim == a_caster) {
				return HitFaction::kCaster;
			}
			if (a_caster && a_victim->IsHostileToActor(a_caster)) {
				return HitFaction::kEnemy;
			}
			if (a_caster && a_caster->IsPlayerRef()) {
				if (a_victim->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor)) {
					return HitFaction::kFriendly;
				}
			}
			return HitFaction::kNeutral;
		}

		[[nodiscard]] bool HitsAllowed(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			if (a_faction == HitFaction::kCaster) {
				return cfg.NeedleShowerHurtsCaster();
			}
			if (a_faction == HitFaction::kFriendly) {
				return cfg.NeedleShowerHurtsFriendly();
			}
			return true;
		}

		[[nodiscard]] float Hash01(std::uint32_t a_seed)
		{
			a_seed ^= a_seed << 13;
			a_seed ^= a_seed >> 17;
			a_seed ^= a_seed << 5;
			return static_cast<float>(a_seed & 0xFFFFu) / 65535.0f;
		}

		[[nodiscard]] RE::NiPoint3 Cone(const RE::NiPoint3& a_dir, float a_spread, std::uint32_t a_seed)
		{
			auto dir = a_dir;
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
			}
			const float yaw = (Hash01(a_seed) - 0.5f) * a_spread * 2.0f;
			const float pitch = (Hash01(a_seed * 3u) - 0.5f) * a_spread * 2.0f;
			RE::NiPoint3 right{ -dir.y, dir.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			auto up = dir.Cross(right);
			if (up.Unitize() <= 0.0f) {
				up = { 0.0f, 0.0f, 1.0f };
			}
			auto out = dir + (right * yaw) + (up * pitch);
			if (out.Unitize() <= 0.0f) {
				return dir;
			}
			return out;
		}

		[[nodiscard]] Part PickPart(RE::Actor* a_victim, const RE::NiPoint3& a_hit, std::uint32_t a_seed)
		{
			const float dz = a_hit.z - a_victim->GetPosition().z;
			if (dz > 1.35f) {  // metres above feet
				return Part::kHead;
			}
			if (dz > 0.6f) {
				return Part::kTorso;
			}
			return ((a_victim->GetFormID() ^ a_seed) & 1u) ? Part::kArms : Part::kLegs;
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
			Triggers::RememberHit(a_pos);
		}

		void StopLoop(Channel& a_ch)
		{
			if (a_ch.loopSound) {
				Audio::Stop(a_ch.loopSound);
				a_ch.loopSound = 0;
			}
		}

		[[nodiscard]] bool IsImmune(const Shard& a_s, RE::TESFormID a_id)
		{
			for (const auto& e : a_s.immune) {
				if (e.id == a_id && e.remaining > 0.0f) {
					return true;
				}
			}
			return false;
		}

		void MakeImmune(Shard& a_s, RE::TESFormID a_id, float a_seconds)
		{
			if (!a_id) {
				return;
			}
			for (auto& e : a_s.immune) {
				if (e.id == a_id) {
					e.remaining = std::max(e.remaining, a_seconds);
					return;
				}
			}
			a_s.immune.push_back({ a_id, a_seconds });
		}

		void TagPayloads(Channel& a_ch, const std::vector<RE::SpellItem*>* a_payloads)
		{
			// Read independent motion and contact components without adding another payload.
			if (auto* core = RE::TESForm::LookupByID<RE::SpellItem>(a_ch.spell)) {
				a_ch.orbit = core->HasKeywordString(Targeting::kOrbitKeyword);
				a_ch.twin = core->HasKeywordString(Targeting::kTwiningKeyword);
				a_ch.pierce = core->HasKeywordString(Targeting::kPierceKeyword);
				a_ch.payloads.clear();
				a_ch.chaos = a_ch.growth = a_ch.capacitor = false;
			}
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (!payload) {
					continue;
				}
				a_ch.payloads.push_back(payload->GetFormID());
				if (payload->HasKeywordString(Targeting::kOrbitKeyword)) {
					a_ch.orbit = true;
				}
				if (payload->HasKeywordString(Targeting::kDevouringChaosKeyword) ||
				    payload->HasKeywordString(Targeting::kWildmagicKeyword)) {
					a_ch.chaos = true;
				}
				if (payload->HasKeywordString(Targeting::kTwiningKeyword)) {
					a_ch.twin = true;
				}
				if (payload->HasKeywordString(Targeting::kPierceKeyword) ||
				    payload->HasKeywordString(Targeting::kPiercingKeyword)) {
					a_ch.pierce = true;
				}
				if (Targeting::IsBurgeoningGrowthSpell(payload)) {
					a_ch.growth = true;
				}
				if (Targeting::IsElectricOrbSpell(payload)) {
					a_ch.capacitor = true;
				}
			}
		}

		void ApplyPayloads(RE::Actor* a_caster, const Shard& a_s, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (auto* spell = a_s.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_s.spell) :
					nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_s.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void TickFrost(float a_dt)
		{
			const auto& cfg = Config::Get();
			for (auto it = g_frost.begin(); it != g_frost.end();) {
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(it->first);
				if (!actor || actor->IsDead()) {
					it = g_frost.erase(it);
					continue;
				}
				bool live = false;
				for (int i = 0; i < kParts; ++i) {
					auto& p = it->second.parts[i];
					p.fractureCd = std::max(0.0f, p.fractureCd - a_dt);
					if (p.frozen) {
						p.freezeLeft -= a_dt;
						if (p.freezeLeft <= 0.0f) {
							p.frozen = false;
							p.chill *= 0.35f;
						}
						live = true;
					} else if (p.chill > 0.0f) {
						p.chill = std::max(0.0f, p.chill - cfg.NeedleShowerChillDecay() * a_dt);
						live = p.chill > 0.05f || live;
					}
					if (p.bleedLeft > 0.0f && p.bleed > 0.05f) {
						p.bleedLeft -= a_dt;
						Kinetics::ApplyDamage(actor, p.bleed * cfg.NeedleShowerBleedDps() * a_dt);
						live = true;
						if (p.bleedLeft <= 0.0f) {
							p.bleed = 0.0f;
						}
					}
				}
				if (!live) {
					it = g_frost.erase(it);
				} else {
					++it;
				}
			}
		}

		void AddChill(RE::Actor* a_victim, Part a_part, float a_stacks, const RE::NiPoint3& a_pos)
		{
			if (!a_victim || a_stacks <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			auto& host = g_frost[a_victim->GetFormID()];
			auto& part = host.parts[static_cast<int>(a_part)];
			part.chill += a_stacks;
			MaterialFx::Soak(
				a_victim,
				IceMat(),
				a_stacks * cfg.NeedleShowerChillSoak(),
				false);
			if (!part.frozen && part.chill >= cfg.NeedleShowerStacksToFreeze()) {
				part.frozen = true;
				part.freezeLeft = cfg.NeedleShowerFreezeDuration();
				VisualFx::OverlayBurst(a_pos, IceMat(), 0.55f);
				Audio::Play("spiral_crack", a_pos, false);
				if (HostOfChains::Count() > 0) {
					Remember(a_pos);
				}
			}
		}

		void AddBleed(RE::Actor* a_victim, Part a_part)
		{
			if (!a_victim) {
				return;
			}
			const auto& cfg = Config::Get();
			auto& part = g_frost[a_victim->GetFormID()].parts[static_cast<int>(a_part)];
			part.bleed += 1.0f;
			part.bleedLeft = std::max(part.bleedLeft, cfg.NeedleShowerBleedDuration());
		}

		[[nodiscard]] float FrozenMul(RE::Actor* a_victim, Part a_part)
		{
			if (!a_victim) {
				return 1.0f;
			}
			auto it = g_frost.find(a_victim->GetFormID());
			if (it == g_frost.end()) {
				return 1.0f;
			}
			const auto& part = it->second.parts[static_cast<int>(a_part)];
			if (!part.frozen) {
				return 1.0f;
			}
			return Config::Get().NeedleShowerFreezeVuln();
		}

		bool TryFracture(
			RE::Actor*          a_caster,
			RE::Actor*          a_victim,
			Part                a_part,
			float               a_damage,
			const RE::NiPoint3& a_pos,
			bool                a_chaos)
		{
			if (!a_victim) {
				return false;
			}
			auto it = g_frost.find(a_victim->GetFormID());
			if (it == g_frost.end()) {
				return false;
			}
			auto& part = it->second.parts[static_cast<int>(a_part)];
			if (!part.frozen || part.fractureCd > 0.0f) {
				return false;
			}
			const auto& cfg = Config::Get();
			float chance = cfg.NeedleShowerFractureChance();
			if (a_chaos) {
				chance = std::min(1.0f, chance + 0.18f);
			}
			chance += Overheat::Fraction() * 0.22f;
			const float thresh = cfg.NeedleShowerFractureThreshold() *
				(0.65f + (part.chill / std::max(cfg.NeedleShowerStacksToFreeze(), 1.0f)) * 0.35f);
			if (a_damage < thresh && Hash01(a_victim->GetFormID() ^ static_cast<std::uint32_t>(a_damage * 17.0f)) > chance) {
				return false;
			}
			part.fractureCd = cfg.NeedleShowerFractureCooldown();
			part.frozen = false;
			part.chill = 0.0f;
			const float burst = a_damage * cfg.NeedleShowerFractureMul();
			Kinetics::ApplyDamage(a_victim, burst);
			MaterialFx::Soak(a_victim, IceMat(), burst, true);
			MaterialFx::EmitDebris(a_pos, IceMat(), 0.85f);
			(void)Motion::Limp(a_victim);
			Audio::Play("spiral_break", a_pos, false);
			Audio::Play("shardball_shatter", a_pos, false);
			VisualFx::OverlayBurst(a_pos, IceMat(), 0.95f);
			if (a_caster) {
				Kinetics::Track(a_victim, a_caster);
			}
			Remember(a_pos);
			return true;
		}

		void CopyFlags(Shard& a_s, const Channel& a_ch)
		{
			a_s.payloads = a_ch.payloads;
			a_s.growth = a_ch.growth;
			a_s.chaos = a_ch.chaos;
			a_s.orbit = a_ch.orbit;
			a_s.twin = a_ch.twin;
			a_s.capacitor = a_ch.capacitor;
			a_s.pierceLeft = a_ch.pierce ? 1u : 0u;
		}

		void PaintNeedle(const Shard& a_s)
		{
			VisualFx::Overlay(
				a_s.pos,
				a_s.dir,
				a_s.material,
				a_s.growth ? 4u : 2u,
				std::max(18.0f, a_s.speed * 0.04f),
				0.08f);
			VisualFx::Trail(a_s.pos, a_s.dir, a_s.material);
		}

		void PaintGas(const Shard& a_s)
		{
			auto up = a_s.dir;
			if (up.Unitize() <= 0.0f) {
				up = { 0.0f, 0.0f, 1.0f };
			}
			VisualFx::Overlay(
				a_s.pos,
				up,
				a_s.material,
				5u,
				std::max(12.0f, a_s.gasRadius * 0.12f),
				0.16f);
			Liquid::Stir(a_s.pos, a_s.gasRadius * 0.55f, up * 0.11f, 6.0f + a_s.stored);  // m/s
		}

		void ToGas(Shard& a_s, float a_duration)
		{
			a_s.state = State::kGas;
			a_s.gasLeft = a_duration;
			a_s.phased = true;
			a_s.center = a_s.pos;
			Audio::Play("spiral_vortex", a_s.pos, false);
			VisualFx::OverlayBurst(a_s.pos, a_s.material, 0.28f);
		}

		void ToNeedle(Shard& a_s, const RE::NiPoint3& a_dir)
		{
			a_s.state = State::kNeedle;
			a_s.dir = a_dir;
			if (a_s.dir.Unitize() <= 0.0f) {
				a_s.dir = { 0.0f, 1.0f, 0.0f };
			}
			a_s.gasLeft = 0.0f;
			if (a_s.capacitor && a_s.stored > 0.5f) {
				VisualFx::OverlayBurst(a_s.pos, a_s.material, 0.45f + a_s.stored * 0.02f);
				a_s.damage += a_s.stored * Config::Get().NeedleShowerCapacitorDamage();
				a_s.stored = 0.0f;
			}
			Audio::Play("spiral_icicle", a_s.pos, false);
		}

		void HitNeedle(Shard& a_s, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_victim) {
				return;
			}
			const auto faction = FactionOf(a_caster, a_victim);
			if (!HitsAllowed(faction)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  part = PickPart(a_victim, a_s.pos, a_victim->GetFormID() ^ static_cast<std::uint32_t>(a_s.age * 1000.0f));
			float damage = a_s.damage * FrozenMul(a_victim, part);
			if (a_s.pierceLeft > 0 || Piercing::Active()) {
				damage = Piercing::ScaleDamage(a_caster, a_victim, damage);
			}
			damage = std::min(damage, cfg.NeedleShowerMaxDamage());
			if (damage > 0.35f) {
				Kinetics::ApplyDamage(a_victim, damage);
				MaterialFx::Wound(a_victim, damage, a_s.material);
			}
			AddChill(a_victim, part, a_s.chill, a_s.pos);
			if (Hash01(a_victim->GetFormID() ^ static_cast<std::uint32_t>(a_s.age * 97.0f)) <
			    cfg.NeedleShowerBleedChance()) {
				AddBleed(a_victim, part);
			}
			(void)TryFracture(a_caster, a_victim, part, damage, a_s.pos, a_s.chaos);
			if (faction == HitFaction::kEnemy && a_caster) {
				Kinetics::Track(a_victim, a_caster);
				Triggers::ReportImpact();
				Remember(a_victim->GetPosition());
				ApplyPayloads(a_caster, a_s, a_victim);
				if (EnergyLeach::Live()) {
					(void)EnergyLeach::OnHit(
						a_caster, a_victim, a_victim->GetPosition(), a_s.damage, nullptr);
				}
			}
			const float shove = std::clamp(
				damage * cfg.NeedleShowerEnergyToShove(), 0.6f, 14.0f);
			(void)Havok::Shove(a_caster, a_victim, shove, true);
			MakeImmune(a_s, a_victim->GetFormID(), cfg.NeedleShowerHitCooldown());
			Audio::Play("spiral_hit", a_s.pos, false);
			VisualFx::OverlayBurst(a_s.pos, a_s.material, 0.22f);
		}

		void TickGas(Shard& a_s, RE::Actor* a_caster, float a_dt)
		{
			const auto& cfg = Config::Get();
			RE::Actor* exclude = cfg.NeedleShowerHurtsCaster() ? nullptr : a_caster;
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster, a_s.pos, a_s.gasRadius, exclude);
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				const auto faction = FactionOf(a_caster, victim);
				if (!HitsAllowed(faction)) {
					continue;
				}
				const auto part = PickPart(victim, a_s.pos, victim->GetFormID());
				AddChill(victim, part, cfg.NeedleShowerGasChillPerSecond() * a_dt, a_s.pos);
				auto pull = a_s.pos - victim->GetPosition();
				const float dist = pull.Unitize();
				if (dist > 0.015f) {
					(void)Motion::Push(
						victim,
						pull * (cfg.NeedleShowerGasSlow() * (1.0f - dist / a_s.gasRadius) * a_dt * 0.57f));  // m/s
				}
			}
			if (a_s.capacitor) {
				a_s.stored += cfg.NeedleShowerCapacitorGain() * a_dt;
			}
			if (a_s.orbit) {
				a_s.phaseAngle += a_dt * cfg.NeedleShowerOrbitSpeed();
				const float r = a_s.gasRadius * 0.45f;
				a_s.pos.x = a_s.center.x + std::cos(a_s.phaseAngle) * r;
				a_s.pos.y = a_s.center.y + std::sin(a_s.phaseAngle) * r;
			}
			PaintGas(a_s);
		}

		void ReformNeedle(Shard& a_s, RE::Actor* a_caster)
		{
			RE::NiPoint3 dir = a_s.dir;
			if (a_s.orbit) {
				dir = a_s.center - a_s.pos;
			} else if (a_caster) {
				if (auto* prey = Targeting::NearestHostile(a_caster, a_s.gasRadius * 4.0f)) {
					dir = ChestOf(prey) - a_s.pos;
				}
			}
			ToNeedle(a_s, dir);
		}

		void TickShard(Shard& a_s, float a_dt)
		{
			auto* caster = a_s.caster ? RE::TESForm::LookupByID<RE::Actor>(a_s.caster) : nullptr;
			a_s.age += a_dt;
			a_s.life -= a_dt;
			for (auto& e : a_s.immune) {
				e.remaining -= a_dt;
			}
			if (a_s.state == State::kGas) {
				TickGas(a_s, caster, a_dt);
				a_s.gasLeft -= a_dt;
				if (a_s.gasLeft <= 0.0f) {
					ReformNeedle(a_s, caster);
				}
				return;
			}

			Travel::Step(a_s.pos, a_s.dir, a_s.speed, a_dt);
			PaintNeedle(a_s);

			const auto& cfg = Config::Get();
			if (!a_s.phased) {
				float chance = cfg.NeedleShowerPhaseChance();
				if (a_s.chaos) {
					chance = std::min(0.92f, chance * 1.45f);
				}
				if (a_s.age > 0.08f &&
				    Hash01(static_cast<std::uint32_t>(a_s.age * 1000.0f) ^ a_s.caster) < chance * a_dt * 8.0f) {
					float gas = cfg.NeedleShowerGasDuration();
					if (a_s.chaos) {
						gas *= 0.55f + Hash01(a_s.caster ^ 17u) * 0.90f;
					}
					ToGas(a_s, gas);
					return;
				}
			}

			if (!caster) {
				return;
			}
			RE::Actor* exclude = cfg.NeedleShowerHurtsCaster() ? nullptr : caster;
			const auto nearby = Targeting::ActorsNearPoint(caster, a_s.pos, a_s.radius, exclude);
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead() || IsImmune(a_s, victim->GetFormID())) {
					continue;
				}
				HitNeedle(a_s, caster, victim);
				if (a_s.pierceLeft > 0) {
					--a_s.pierceLeft;
					continue;
				}
				a_s.life = 0.0f;
				return;
			}
		}

		void SpawnNeedle(
			Channel&            a_ch,
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_dir,
			bool                a_startGas)
		{
			const auto& cfg = Config::Get();
			if (g_shards.size() >= cfg.NeedleShowerMaxNeedles()) {
				return;
			}
			std::uint32_t gasCount = 0;
			for (const auto& s : g_shards) {
				if (s.state == State::kGas) {
					++gasCount;
				}
			}
			if (a_startGas && gasCount >= cfg.NeedleShowerMaxGas()) {
				a_startGas = false;
			}

			Shard s;
			s.caster = a_ch.caster;
			s.spell = a_ch.spell;
			CopyFlags(s, a_ch);
			s.pos = a_from;
			s.dir = a_dir;
			s.center = a_from;
			s.material = IceMat();
			s.speed = cfg.NeedleShowerShardSpeed();
			s.radius = cfg.NeedleShowerShardRadius() * (a_ch.growth ? 1.25f : 1.0f);
			s.gasRadius = cfg.NeedleShowerGasRadius() * a_ch.fatten;
			s.damage = cfg.NeedleShowerShardDamage() * a_ch.fatten * (a_ch.growth ? 1.15f : 1.0f);
			s.chill = cfg.NeedleShowerChillPerHit() * (a_ch.growth ? 1.35f : 1.0f);
			s.life = cfg.NeedleShowerNeedleLife();
			if (a_startGas) {
				float gas = cfg.NeedleShowerGasDuration();
				if (a_ch.chaos) {
					gas *= 0.55f + Hash01(static_cast<std::uint32_t>(a_ch.elapsed * 1000.0f)) * 0.90f;
				}
				ToGas(s, gas);
			}
			g_shards.push_back(std::move(s));
			if (g_spawnSfx <= 0.0f) {
				Audio::Play("spiral_icicle", a_from, false);
				g_spawnSfx = 0.12f;
			}
			(void)a_caster;
		}

		void BurstNeedles(
			Channel&            a_ch,
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_from,
			std::uint32_t       a_count)
		{
			const auto aim = a_ch.dir;
			for (std::uint32_t i = 0; i < a_count; ++i) {
				const auto dir = Cone(
					aim,
					Config::Get().NeedleShowerConeSpread(),
					a_ch.caster ^ (i * 2654435761u) ^ static_cast<std::uint32_t>(a_ch.elapsed * 1000.0f));
				const bool gas = Hash01(a_ch.caster ^ i) < Config::Get().NeedleShowerPhaseChance();
				SpawnNeedle(a_ch, a_caster, a_from, dir, gas);
				if (a_ch.twin) {
					SpawnNeedle(
						a_ch,
						a_caster,
						a_from,
						Cone(dir, 0.22f, i * 17u + 9u),
						gas);
				}
			}
		}

		void InterruptBurst(Channel& a_ch, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			std::uint32_t n = 0;
			for (auto& s : g_shards) {
				if (s.caster != a_ch.caster || s.state != State::kGas) {
					continue;
				}
				ReformNeedle(s, a_caster);
				++n;
			}
			BurstNeedles(a_ch, a_caster, a_ch.origin, cfg.NeedleShowerInterruptBurst());
			Audio::Play("shardball_shatter", a_ch.origin, false);
			VisualFx::OverlayBurst(a_ch.origin, IceMat(), 0.70f);
			if (cfg.Verbose()) {
				REX::DEBUG("[NeedleShower] interrupt burst reformed {} gas + radial needles.", n);
			}
		}

		void EndChannel(Channel& a_ch, RE::Actor* a_caster, bool a_interrupt)
		{
			StopLoop(a_ch);
			if (a_interrupt && a_caster) {
				InterruptBurst(a_ch, a_caster);
			} else {
				Audio::Play("spiral_spawn", a_ch.origin, false);
			}
		}

		void TickChannel(Channel& a_ch, RE::Actor* a_caster, float a_dt)
		{
			const auto& cfg = Config::Get();
			a_ch.elapsed += a_dt;
			a_ch.origin = MuzzleOf(a_caster);
			a_ch.dir = Facing(a_caster);
			Audio::Move(a_ch.loopSound, a_ch.origin);

			const float tax = cfg.NeedleShowerEssencePerSecond() * a_dt;
			if (tax > 0.0f && !Essence::SpendSpell(a_caster, tax)) {
				EndChannel(a_ch, a_caster, true);
				a_ch.remaining = 0.0f;
				a_ch.channel = false;
				return;
			}
			if(!Mouth::Ship(a_caster)) (void)Overheat::Add(
				cfg.NeedleShowerInstabilityPerSecond() * a_dt,
				1.0f + cfg.NeedleShowerInstabilityGain(),
				false);

			if (a_ch.mode == Mode::kField) {
				a_ch.spawnAcc += a_dt;
				if (a_ch.spawnAcc >= cfg.NeedleShowerTickInterval()) {
					a_ch.spawnAcc = 0.0f;
					auto aim = a_ch.origin + (a_ch.dir * (cfg.NeedleShowerFieldRange()));
					if (auto* prey = Targeting::CombatTarget(a_caster)) {
						aim = ChestOf(prey);
					}
					Shard node;
					node.caster = a_ch.caster;
					node.spell = a_ch.spell;
					CopyFlags(node, a_ch);
					node.pos = aim;
					node.center = aim;
					node.material = IceMat();
					node.gasRadius = cfg.NeedleShowerFieldRadius() * a_ch.fatten;
					node.radius = cfg.NeedleShowerShardRadius();
					node.speed = cfg.NeedleShowerShardSpeed();
					node.damage = cfg.NeedleShowerShardDamage() * a_ch.fatten;
					node.chill = cfg.NeedleShowerChillPerHit();
					node.life = cfg.NeedleShowerTickInterval() + 0.35f;
					ToGas(node, cfg.NeedleShowerGasDuration());
					if (g_shards.size() < cfg.NeedleShowerMaxNeedles()) {
						g_shards.push_back(std::move(node));
					}
				}
				return;
			}

			a_ch.spawnAcc += a_dt;
			const float interval = 1.0f / std::max(1.0f, a_ch.rate);
			while (a_ch.spawnAcc >= interval) {
				a_ch.spawnAcc -= interval;
				const auto dir = Cone(
					a_ch.dir,
					cfg.NeedleShowerConeSpread(),
					a_ch.caster ^ static_cast<std::uint32_t>(a_ch.elapsed * 1000.0f));
				const bool gas = Hash01(static_cast<std::uint32_t>(a_ch.elapsed * 7919.0f)) <
					(a_ch.chaos ? cfg.NeedleShowerPhaseChance() * 1.45f : cfg.NeedleShowerPhaseChance());
				SpawnNeedle(a_ch, a_caster, a_ch.origin, dir, gas);
				if (a_ch.twin) {
					SpawnNeedle(
						a_ch,
						a_caster,
						a_ch.origin,
						Cone(dir, 0.18f, 11u),
						gas);
				}
			}
		}

		void PlantSeed(Channel& a_ch, RE::Actor* a_caster, const RE::NiPoint3& a_at)
		{
			const auto& cfg = Config::Get();
			Shard seed;
			seed.caster = a_ch.caster;
			seed.spell = a_ch.spell;
			CopyFlags(seed, a_ch);
			seed.pos = a_at;
			seed.center = a_at;
			seed.material = IceMat();
			seed.gasRadius = cfg.NeedleShowerFieldRadius() * a_ch.fatten;
			seed.radius = cfg.NeedleShowerShardRadius();
			seed.speed = cfg.NeedleShowerShardSpeed();
			seed.damage = cfg.NeedleShowerShardDamage() * a_ch.fatten;
			seed.chill = cfg.NeedleShowerChillPerHit();
			seed.life = cfg.NeedleShowerSeedLife();
			seed.capacitor = true;
			ToGas(seed, cfg.NeedleShowerSeedLife());
			if (g_shards.size() < cfg.NeedleShowerMaxNeedles()) {
				g_shards.push_back(std::move(seed));
			}
			Audio::Play("spiral_spawn", a_at, false);
			VisualFx::OverlayBurst(a_at, IceMat(), 0.50f);
			(void)a_caster;
		}

		[[nodiscard]] Channel* FindChannel(RE::TESFormID a_caster)
		{
			for (auto& ch : g_channels) {
				if (ch.caster == a_caster) {
					return &ch;
				}
			}
			return nullptr;
		}
	}

	void Init()
	{
		Input::Watch(Input::kMouseLeft);
		Input::Watch(Input::kGamepadRT);
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint,
		const RE::NiPoint3*                a_origin)
	{
		if (!a_caster || !a_spell || !Enabled()) {
			return false;
		}
		const auto& cfg = Config::Get();
		const float fatten = std::sqrt(static_cast<float>(std::max(1u, a_projectiles)));
		const auto  mode = ParseMode(cfg.NeedleShowerMode(), a_hint);
		const bool  dump = a_origin != nullptr || ContainsI(a_hint, "OnImpact") ||
			ContainsI(a_hint, "OnBreak") || ContainsI(a_hint, "OnTimer") ||
			!(a_caster->IsPlayerRef() || Mouth::Ship(a_caster));
		const bool hold = cfg.NeedleShowerHoldToChannel() && (a_caster->IsPlayerRef() || Mouth::Ship(a_caster)) && !dump;

		if (hold && mode == Mode::kShower) {
			if (auto* live = FindChannel(a_caster->GetFormID())) {
				live->spell = a_spell->GetFormID();
				live->stack = std::max(1u, a_projectiles);
				live->fatten = fatten;
				live->rate = cfg.NeedleShowerShardRate() * fatten;
				TagPayloads(*live, a_payloads);
				return true;
			}
		}

		if (g_channels.size() >= cfg.NeedleShowerMaxLive() &&
		    (mode == Mode::kShower || mode == Mode::kField) && hold) {
			if (cfg.Verbose()) {
				REX::DEBUG("[NeedleShower] {} channel(s) already live; cast refused.", g_channels.size());
			}
			return false;
		}

		Channel ch;
		ch.caster = a_caster->GetFormID();
		ch.spell = a_spell->GetFormID();
		ch.mode = mode;
		ch.stack = std::max(1u, a_projectiles);
		ch.fatten = fatten;
		ch.rate = cfg.NeedleShowerShardRate() * fatten;
		ch.origin = a_origin ? *a_origin : MuzzleOf(a_caster);
		ch.dir = Facing(a_caster);
		ch.remaining = cfg.NeedleShowerChannelTime();
		ch.channel = hold && mode == Mode::kShower;
		TagPayloads(ch, a_payloads);

		if (mode == Mode::kSeed) {
			PlantSeed(ch, a_caster, ch.origin);
			Construct::Spawn(a_caster, cfg.NeedleShowerSeedLife());
			if (cfg.Verbose()) {
				REX::DEBUG("[NeedleShower] seed at impact.");
			}
			return true;
		}

		if (dump && mode == Mode::kShower) {
			BurstNeedles(ch, a_caster, ch.origin, cfg.NeedleShowerInterruptBurst());
			Audio::Play("spiral_spawn", ch.origin, false);
			Construct::Spawn(a_caster, 1.2f);
			return true;
		}

		if (mode == Mode::kField && dump) {
			PlantSeed(ch, a_caster, ch.origin);
			return true;
		}

		ch.loopSound = Audio::Play("spiral_loop", ch.origin, true);
		Audio::Play("spiral_spawn", ch.origin, false);
		Construct::Spawn(a_caster, ch.remaining);
		g_channels.push_back(std::move(ch));
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[NeedleShower] '{}' mode={} {} x{:.2f}.",
				a_spell->GetFullName(),
				mode == Mode::kField ? "field" : "shower",
				hold ? "hold" : "timed",
				fatten);
		}
		return true;
	}

	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint)
	{
		if (!a_caster || !a_payloads || !Enabled()) {
			return;
		}
		for (auto* spell : *a_payloads) {
			if (!spell || !Targeting::IsNeedleShowerSpell(spell)) {
				continue;
			}
			PendingHang hang;
			hang.caster = a_caster->GetFormID();
			hang.spell = spell->GetFormID();
			hang.projectiles = std::max<std::uint32_t>(1, a_projectiles);
			hang.hint = a_hint.empty() ? std::string{ "OnImpact" } : std::string{ a_hint };
			for (auto* extra : *a_payloads) {
				if (extra && extra != spell) {
					hang.extras.push_back(extra->GetFormID());
				}
			}
			g_hangs.push_back(std::move(hang));
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[NeedleShower] hung '{}' on the live delivery (burst Fire at impact).",
					spell->GetFullName());
			}
		}
	}

	void TryProc(const RE::NiPoint3& a_pos, std::string_view a_hint)
	{
		if (g_hangs.empty()) {
			return;
		}
		auto pending = std::move(g_hangs);
		g_hangs.clear();
		for (auto& hang : pending) {
			auto* caster = hang.caster ? RE::TESForm::LookupByID<RE::Actor>(hang.caster) : nullptr;
			auto* spell = hang.spell ? RE::TESForm::LookupByID<RE::SpellItem>(hang.spell) : nullptr;
			if (!caster || !spell) {
				continue;
			}
			std::vector<RE::SpellItem*> extras;
			extras.reserve(hang.extras.size());
			for (const auto id : hang.extras) {
				if (auto* extra = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					extras.push_back(extra);
				}
			}
			std::string hint = hang.hint;
			if (!a_hint.empty()) {
				if (!hint.empty()) {
					hint.push_back(' ');
				}
				hint.append(a_hint);
			}
			(void)Fire(
				caster,
				spell,
				hang.projectiles,
				extras.empty() ? nullptr : &extras,
				hint,
				&a_pos);
		}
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
		g_spawnSfx = std::max(0.0f, g_spawnSfx - a_seconds);
		TickFrost(a_seconds);
		for (auto& hang : g_hangs) {
			hang.life -= a_seconds;
		}
		std::erase_if(g_hangs, [](const PendingHang& a_h) { return a_h.life <= 0.0f; });

		const auto& cfg = Config::Get();
		for (auto it = g_channels.begin(); it != g_channels.end();) {
			auto* caster = it->caster ? RE::TESForm::LookupByID<RE::Actor>(it->caster) : nullptr;
			if (!caster) {
				StopLoop(*it);
				it = g_channels.erase(it);
				continue;
			}
			if (it->channel) {
				const bool held = Mouth::Held(it->caster,ChannelHeld());
				if ((!held && it->elapsed >= cfg.NeedleShowerMinDuration()) ||
				    it->elapsed >= cfg.NeedleShowerChannelTime()) {
					EndChannel(*it, caster, !held && it->elapsed < cfg.NeedleShowerChannelTime());
					it = g_channels.erase(it);
					continue;
				}
			} else {
				it->remaining -= a_seconds;
				if (it->remaining <= 0.0f) {
					EndChannel(*it, caster, false);
					it = g_channels.erase(it);
					continue;
				}
			}
			TickChannel(*it, caster, a_seconds);
			if (!it->channel && it->remaining <= 0.0f) {
				it = g_channels.erase(it);
				continue;
			}
			++it;
		}

		for (auto it = g_shards.begin(); it != g_shards.end();) {
			if (it->life <= 0.0f) {
				if (it->state == State::kGas) {
					auto* caster = it->caster ?
						RE::TESForm::LookupByID<RE::Actor>(it->caster) :
						nullptr;
					ReformNeedle(*it, caster);
					it->life = cfg.NeedleShowerNeedleLife() * 0.55f;
					++it;
					continue;
				}
				it = g_shards.erase(it);
				continue;
			}
			TickShard(*it, a_seconds);
			if (it->life <= 0.0f) {
				it = g_shards.erase(it);
			} else {
				++it;
			}
		}
	}

	std::size_t Count()
	{
		return g_channels.size() + g_shards.size();
	}

	bool Encloses(const RE::NiPoint3& a_pos)
	{
		for (const auto& s : g_shards) {
			if (s.state != State::kGas) {
				continue;
			}
			if (s.pos.GetDistance(a_pos) <= s.gasRadius) {
				return true;
			}
		}
		return false;
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& s : g_shards) {
			total += s.damage + s.stored;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& s : g_shards) {
			const float bite = (s.damage + s.stored) * frac;
			s.damage *= (1.0f - frac);
			s.stored *= (1.0f - frac);
			taken += bite;
		}
		return taken;
	}

	float ExtraInstability()
	{
		if (g_channels.empty()) {
			return 0.0f;
		}
		return Config::Get().NeedleShowerInstabilityGain() *
			static_cast<float>(g_channels.size());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		for (auto* spell : a_spells) {
			if (Targeting::IsNeedleShowerSpell(spell)) {
				return std::max(0.0f, Config::Get().NeedleShowerInstabilityGain());
			}
		}
		return 0.0f;
	}

	void Collapse()
	{
		for (auto& ch : g_channels) {
			auto* caster = ch.caster ? RE::TESForm::LookupByID<RE::Actor>(ch.caster) : nullptr;
			EndChannel(ch, caster, true);
		}
		g_channels.clear();
		g_shards.clear();
	}

	void Clear()
	{
		for (auto& ch : g_channels) {
			StopLoop(ch);
		}
		g_channels.clear();
		g_shards.clear();
		g_hangs.clear();
		g_frost.clear();
		g_haveImpact = false;
	}
}
