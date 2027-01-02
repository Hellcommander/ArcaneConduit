#include "RE/T/TESObjectCELL.h"
#include "ElectricCharge.h"
#include "Muzzle.h"

#include "ArcPath.h"
#include "AstralRuntime.h"
#include "WeaveGrowth.h"
#include "Audio.h"
#include "BurgeoningGrowth.h"
#include "Config.h"
#include "FieldImpact.h"
#include "Construct.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "HostOfChains.h"
#include "EnergyLeach.h"
#include "Essence.h"
#include "PendingEssence.h"
#include "Havok.h"
#include "Input.h"
#include "MouthInput.h"
#include "ConduitVisuals.h"
#include "Kinetics.h"
#include "LobbingGrenade.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "Piercing.h"
#include "PlanetContext.h"
#include "ShadowVortex.h"
#include "Targeting.h"
#include "Triggers.h"
#include "Twining.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "Wildmagic.h"

#include "EmitQueue.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace ARC::ElectricCharge
{
	namespace
	{
		constexpr float kTwoPi = 6.28318530718f;
		constexpr float kChest = 1.15f;  // metres
		constexpr std::uint32_t kPlasma = 20;

		enum class Mode : std::uint8_t
		{
			kBolt,
			kField,
			kSeed
		};

		enum class Phase : std::uint8_t
		{
			kCharging,
			kArmed,
			kLive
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

		struct Packet
		{
			PendingEssence::Receipt refundable;
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Mode                       mode{ Mode::kBolt };
			Phase                      phase{ Phase::kCharging };
			RE::NiPoint3               pos;
			RE::NiPoint3               center;
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			float                      chargeLevel{ 1.0f };
			float                      holdTime{ 0.0f };
			float                      delayLeft{ 0.0f };
			float                      radius{ 4.0f };  // metres
			float                      chainRange{ 8.0f };  // metres
			float                      damage{ 60.0f };
			float                      life{ 8.0f };
			float                      age{ 0.0f };
			float                      tickAcc{ 0.0f };
			float                      coronaAcc{ 0.0f };
			float                      phaseAngle{ 0.0f };
			float                      orbitR{ 3.0f };  // metres
			float                      potential{ 0.0f };
			std::uint32_t              emitters{ 1 };
			std::uint32_t              hops{ 3 };
			std::uint32_t              loopSound{ 0 };
			std::uint32_t              material{ kPlasma };
			bool                       twin{ false };
			bool                       chaos{ false };
			bool                       orbit{ false };
			bool                       growth{ false };
			bool                       pierce{ false };
			bool                       capacitor{ false };
			bool                       collapsed{ false };
			Construct::Charge          charge{};
			std::vector<Immune>        immune;
		};

		std::vector<Packet>      g_packets;
		std::vector<PendingHang> g_hangs;
		RE::NiPoint3             g_lastImpact{};
		bool                     g_haveImpact{ false };

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			auto fold = [](unsigned char a_c) {
				return static_cast<char>(std::tolower(a_c));
			};
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool hit = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					if (fold(static_cast<unsigned char>(a_hay[i + j])) !=
					    fold(static_cast<unsigned char>(a_needle[j]))) {
						hit = false;
						break;
					}
				}
				if (hit) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().ElectricChargeEnabled();
		}

		[[nodiscard]] bool AttackHeld()
		{
			if (!Input::Live()) {
				return false;
			}
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		[[nodiscard]] RE::NiPoint3 Facing(RE::Actor* a_caster)
		{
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
			p.z += Config::Get().ElectricChargeLaunchHeight();
			p = Muzzle::From(a_caster, p);
			return p;
		}

		[[nodiscard]] RE::NiPoint3 AimPoint(RE::Actor* a_caster, const RE::NiPoint3& a_from, float a_reach)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = ChestOf(target);
				if (aim.GetDistance(a_from) <= a_reach * 1.35f) {
					return aim;
				}
			}
			if (auto* near = Targeting::NearestHostile(a_caster, a_reach)) {
				return ChestOf(near);
			}
			return a_from + (Facing(a_caster) * a_reach);
		}

		[[nodiscard]] Mode ParseMode(std::string_view a_text, std::string_view a_hint)
		{
			if (ContainsI(a_hint, "seed") || ContainsI(a_hint, "capacitor") ||
			    ContainsI(a_hint, "mine") || ContainsI(a_hint, "orb")) {
				return Mode::kSeed;
			}
			if (ContainsI(a_hint, "field") || ContainsI(a_hint, "pulse") ||
			    ContainsI(a_hint, "area")) {
				return Mode::kField;
			}
			if (ContainsI(a_hint, "bolt") || ContainsI(a_hint, "lance") ||
			    ContainsI(a_hint, "arc")) {
				return Mode::kBolt;
			}
			std::string mode{ a_text };
			for (auto& c : mode) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			if (mode == "seed" || mode == "capacitor") {
				return Mode::kSeed;
			}
			if (mode == "field" || mode == "pulse") {
				return Mode::kField;
			}
			return Mode::kBolt;
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
		}

		void StopLoop(Packet& a_p)
		{
			if (a_p.loopSound) {
				Audio::Release(a_p.loopSound);
				a_p.loopSound = 0;
			}
		}

		[[nodiscard]] bool IsImmune(const Packet& a_p, RE::TESFormID a_id)
		{
			for (const auto& entry : a_p.immune) {
				if (entry.id == a_id && entry.remaining > 0.0f) {
					return true;
				}
			}
			return false;
		}

		void MakeImmune(Packet& a_p, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_p.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_p.immune.push_back({ a_id, a_seconds });
		}

		void TickImmune(Packet& a_p, float a_dt)
		{
			for (auto& entry : a_p.immune) {
				entry.remaining -= a_dt;
			}
			std::erase_if(a_p.immune, [](const Immune& a_e) { return a_e.remaining <= 0.0f; });
		}

		void TagPayloads(Packet& a_p, const std::vector<RE::SpellItem*>* a_payloads)
		{
			// Read independent motion and contact components without adding another payload.
			if (auto* core = RE::TESForm::LookupByID<RE::SpellItem>(a_p.spell)) {
				a_p.orbit = core->HasKeywordString(Targeting::kOrbitKeyword);
				a_p.twin = core->HasKeywordString(Targeting::kTwiningKeyword);
				a_p.pierce = core->HasKeywordString(Targeting::kPierceKeyword);
				if (core->HasKeywordString(Targeting::kEnergyLeachKeyword)) a_p.charge.energyLeach = true;
			}
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (!payload) {
					continue;
				}
				a_p.payloads.push_back(payload->GetFormID());
				if (payload->HasKeywordString(Targeting::kOrbitKeyword)) {
					a_p.orbit = true;
				}
				if (payload->HasKeywordString(Targeting::kDevouringChaosKeyword) ||
				    payload->HasKeywordString(Targeting::kWildmagicKeyword)) {
					a_p.chaos = true;
				}
				if (payload->HasKeywordString(Targeting::kTwiningKeyword)) {
					a_p.twin = true;
				}
				if (payload->HasKeywordString(Targeting::kPierceKeyword) ||
				    payload->HasKeywordString(Targeting::kPiercingKeyword)) {
					a_p.pierce = true;
				}
				if (payload->HasKeywordString(Targeting::kEnergyLeachKeyword)) {
					a_p.charge.energyLeach = true;
				}
				if (payload->HasKeywordString(Targeting::kGroundburstKeyword)) {
					a_p.charge.groundburst = true;
				}
				if (Targeting::IsBurgeoningGrowthSpell(payload)) {
					a_p.growth = true;
				}
				if (Targeting::IsElectricOrbSpell(payload)) {
					a_p.capacitor = true;
				}
			}
		}

		void ApplyPayloads(RE::Actor* a_caster, const Packet& a_p, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (auto* spell = a_p.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_p.spell) :
					nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_p.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		[[nodiscard]] float EssenceCap(RE::Actor* a_caster, float a_max)
		{
			const float pct = a_caster ?
				std::clamp(Essence::Percent(a_caster), 0.0f, 1.0f) :
				0.35f;
			const float floor = Config::Get().ElectricChargeMinCast();
			return std::clamp(floor + (a_max - floor) * pct, floor, a_max);
		}

		[[nodiscard]] ArcPath::Spec FocusedSpec(
			const Packet&       a_p,
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_to,
			float               a_intensity,
			std::uint32_t       a_seed)
		{
			const auto& cfg = Config::Get();
			const float over =
				std::max(0.0f, a_p.chargeLevel - cfg.ElectricChargeOvercharge());
			ArcPath::Spec spec;
			spec.from = a_from;
			spec.to = a_to;
			spec.material = a_p.material;
			spec.intensity = a_intensity;
			spec.instability = Overheat::Fraction() + (over * 0.35f) + (a_p.chaos ? 0.25f : 0.0f);
			spec.seed = a_seed;
			// Focused packet: tight polyline at low charge, more current (not
			// more spray) as ChargeLevel climbs. Overcharge / Chaos loosen it.
			const float focus = std::clamp(1.0f - (over * 0.45f), 0.35f, 1.0f);
			spec.segments = static_cast<std::uint32_t>(std::clamp(
				8.0f + (a_p.chargeLevel * 3.0f), 6.0f, 18.0f));
			spec.noiseAmp = cfg.ElectricChargeNoiseAmp() * (1.15f - focus * 0.55f) *
				(a_p.chaos ? 1.45f : 1.0f);
			if (a_p.chaos || over > 0.05f) {
				spec.branchDepth = static_cast<std::uint32_t>(
					std::clamp(1.0f + over * 2.0f + (a_p.chaos ? 1.0f : 0.0f), 1.0f, 4.0f));
			} else {
				spec.branchDepth = a_p.chargeLevel >= 2.0f ? 1u : 0u;
			}
			return spec;
		}

		struct Stroke {
			Packet payload{};
			WeaveGrowth::Leader leader{};
			RE::NiPoint3 from{};
			unsigned cell{},target{},relay{},left{},hop{};
			float damage{},intensity{},range{};
			std::vector<std::uint32_t> ignore;
		};
		std::vector<Stroke> strokes;

		void Deliver(Packet& a_p,RE::Actor* a_caster,RE::Actor* a_victim,float a_damage)
		{
			const auto& cfg = Config::Get();
			const float inst = Overheat::Fraction();
			float wound = a_damage * ArcPath::DamageMul(a_p.material, inst);
			if (a_p.pierce || Piercing::Active()) {
				wound = Piercing::ScaleDamage(a_caster, a_victim, wound);
			}
			wound = std::min(wound, cfg.ElectricChargeMaxDamage() * a_p.chargeLevel);
			MaterialFx::Wound(a_victim, wound, a_p.material);
			ApplyPayloads(a_caster, a_p, a_victim);
			Kinetics::Track(a_victim, a_caster);
			if (EnergyLeach::Live()) {
				(void)EnergyLeach::OnHit(
					a_caster, a_victim, a_victim->GetPosition(), a_p.damage, nullptr);
			}
			const float shove = std::clamp(
				wound * cfg.ElectricChargeEnergyToShove() * ArcPath::ShoveMul(a_p.material),
				1.0f,
				22.0f);
			(void)Havok::Shove(a_caster, a_victim, shove, true);
			Audio::Play("lightning_arc", a_victim->GetPosition(), false);
			MakeImmune(a_p, a_victim->GetFormID(), cfg.ElectricChargeHitCooldown());
			Remember(a_victim->GetPosition());
			Triggers::ReportImpact();
			Triggers::RememberHit(a_victim->GetPosition());
		}

		bool StrikeVictim(Packet& p,RE::Actor* caster,RE::Actor* victim,const RE::NiPoint3& from,
			float damage,float intensity,std::uint32_t,bool radial=false)
		{
			if(!caster || !caster->parentCell || !victim || damage<=.5f || strokes.size()>=32) return false;
			const auto& cfg=Config::Get();
			auto& s=strokes.emplace_back();
			auto& snap=s.payload;
			snap.caster=caster->GetFormID();
			snap.spell=p.spell;snap.payloads=p.payloads;snap.material=p.material;
			snap.damage=p.damage;snap.pierce=p.pierce;snap.chargeLevel=p.chargeLevel;
			snap.chainRange=PlanetContext::Range(p.chainRange);
			snap.immune=p.immune;
			s.cell=caster->parentCell->GetFormID();s.from=from;s.target=victim->GetFormID();
			s.damage=damage;s.intensity=intensity;
			s.range=radial || p.mode==Mode::kField ? snap.chainRange :
				std::max(snap.chainRange,PlanetContext::Range(cfg.ElectricChargeBoltReach()*p.chargeLevel)*1.35f);
			s.left=p.hops+(p.chaos ? (radial ? 2u:1u):0u);
			if(!radial && HostOfChains::Count()>0) ++s.left;
			if(!radial && ShadowVortex::Encloses(victim->GetPosition())) ++s.left;
			s.left=std::min(32u,s.left);
			s.ignore.push_back(s.target);
			// Reserve a field tick so the same emitter cannot send duplicate
			// leaders to one target while the first leader is in flight.
			MakeImmune(p,s.target,cfg.ElectricChargeHitCooldown());
			return true;
		}

		void AdvanceStrokes(float dt)
		{
			auto pending=std::move(strokes);
			strokes.clear();
			const auto& cfg=Config::Get();
			for(auto& s:pending) {
				auto* caster=RE::TESForm::LookupByID<RE::Actor>(s.payload.caster);
				auto* target=RE::TESForm::LookupByID<RE::Actor>(s.target);
				if(!caster || caster->IsDead() || !caster->parentCell || caster->parentCell->GetFormID()!=s.cell ||
					!target || target->IsDead() || (caster==target ? !cfg.ElectricChargeHurtsCaster() :
					!cfg.ElectricChargeHurtsFriendly() && !target->IsHostileToActor(caster))) continue;
				if(s.relay) {
					auto* prev=RE::TESForm::LookupByID<RE::Actor>(s.relay);
					if(!prev || prev->parentCell!=caster->parentCell) continue;
					s.from=ChestOf(prev);
				}
				if(AstralFire::GrowOrb(s.leader,caster,target,s.from,s.range,dt,s.payload.material,s.intensity,
					std::max(24.f,2.f*s.range))) {
					Deliver(s.payload,caster,target,s.damage);
					if(!s.hop && ShadowVortex::Encloses(target->GetPosition()))
						ArcPath::Flash(target->GetPosition(),s.payload.material,.70f);
					if(!s.left) continue;
					s.damage*=cfg.ElectricChargeHopFalloff();
					if(s.damage<=.5f) continue;
					s.range=s.payload.chainRange;
					auto* next=ArcPath::SelectTarget(caster,ChestOf(target),s.range,
						cfg.ElectricChargeHurtsCaster() ? nullptr:caster,&s.ignore);
					if(!next || IsImmune(s.payload,next->GetFormID())) continue;
					s.relay=s.target;s.target=next->GetFormID();s.ignore.push_back(s.target);
					s.intensity=std::max(.45f,.9f-float(s.hop++)*.12f);
					--s.left;
				} else if(!s.leader.tip.target) continue;
				if(strokes.size()<32) strokes.push_back(std::move(s));
			}
		}

		void DumpBolt(Packet& a_p, RE::Actor* a_caster, const RE::NiPoint3& a_from)
		{
			const auto& cfg = Config::Get();
			const float reach = PlanetContext::Range(
				cfg.ElectricChargeBoltReach() * a_p.chargeLevel);
			const auto aim = AimPoint(a_caster, a_from, reach);
			RE::Actor* primary = Targeting::CombatTarget(a_caster);
			if (primary && primary->GetPosition().GetDistance(a_from) > reach * 1.35f) {
				primary = nullptr;
			}
			if (!primary) {
				primary = Targeting::NearestHostile(a_caster, reach);
			}
			if (!primary && !cfg.ElectricChargeHurtsFriendly()) {
				(void)ArcPath::DrawBolt(FocusedSpec(
					a_p, a_from, aim, 0.85f + a_p.chargeLevel * 0.15f, a_p.caster ^ 17u));
				Audio::Play("lightning_spawn", a_from, false);
				Remember(aim);
				return;
			}
			const float dmg = a_p.damage * a_p.chargeLevel;
			if (primary) {
				if (!StrikeVictim(
					a_p,
					a_caster,
					primary,
					a_from,
					dmg,
					1.05f + a_p.chargeLevel * 0.12f,
					a_p.caster ^ primary->GetFormID())) return;
			} else {
				(void)ArcPath::DrawBolt(FocusedSpec(
					a_p, a_from, aim, 1.0f, a_p.caster ^ 31u));
				Remember(aim);
			}
			if (a_p.twin || Twining::Active() || Twining::Armed()) {
				std::vector<RE::Actor*> skip;
				if (primary) {
					skip.push_back(primary);
				}
				if (auto* twin = Targeting::NearestHostile(a_caster, reach, &skip)) {
					if (!StrikeVictim(
						a_p,
						a_caster,
						twin,
						a_from,
						dmg * 0.85f,
						0.95f,
						a_p.caster ^ twin->GetFormID() ^ 0x9E3779B9u)) return;

				}
			}
		}

		void DumpRadial(Packet& a_p, RE::Actor* a_caster, const RE::NiPoint3& a_from)
		{
			const auto& cfg = Config::Get();
			RE::Actor*  exclude = cfg.ElectricChargeHurtsCaster() ? nullptr : a_caster;
			const float reach = PlanetContext::Range(a_p.chainRange);
			const auto  around = Targeting::ActorsNearPoint(a_caster, a_from, reach, exclude);
			unsigned n=0;
			for(auto* victim:around) {
				if(!victim || victim->IsDead() || IsImmune(a_p,victim->GetFormID())) continue;
				if(!cfg.ElectricChargeHurtsFriendly() && !victim->IsHostileToActor(a_caster)) continue;
				if(StrikeVictim(a_p,a_caster,victim,a_from,a_p.damage*a_p.chargeLevel,1.f,a_p.caster,true)) {
					++n;break;
				}
			}
			if (n == 0) {
				(void)ArcPath::DrawBolt(FocusedSpec(
					a_p,
					a_from,
					a_from + RE::NiPoint3{ 0.0f, 0.0f, 1.3f },
					0.70f,
					a_p.caster ^ 41u));
			}
			Audio::Play("lightning_collapse", a_from, false);
			ArcPath::Flash(a_from, a_p.material, 0.55f + a_p.chargeLevel * 0.12f);
			Remember(a_from);
		}

		void PaintCorona(Packet& a_p, RE::Actor* a_caster, float a_dt)
		{
			if (!a_caster) {
				return;
			}
			a_p.pos = MuzzleOf(a_caster);
			a_p.dir = Facing(a_caster);
			Audio::Move(a_p.loopSound, a_p.pos);
			a_p.coronaAcc += a_dt;
			if (a_p.coronaAcc < 0.10f) {
				return;
			}
			a_p.coronaAcc = 0.0f;
			// Knot at the hand, not a lance. Overcharge only fattens the
			// ball; it does not grow a beam.
			const float ball = 0.22f + a_p.chargeLevel * 0.08f;  // metres
			const auto  tip = a_p.pos + (a_p.dir * ball);
			(void)ArcPath::DrawBolt(FocusedSpec(
				a_p,
				a_p.pos,
				tip,
				0.40f + a_p.chargeLevel * 0.12f,
				a_p.caster ^ static_cast<std::uint32_t>(a_p.holdTime * 7919.0f)));
			VisualFx::OverlayBurst(a_p.pos, a_p.material, 0.18f + a_p.chargeLevel * 0.08f);
		}

		void OnCollapse(Packet& a_p, RE::Actor* a_caster)
		{
			if (a_p.collapsed) {
				return;
			}
			a_p.collapsed = true;
			StopLoop(a_p);
			if (a_p.mode == Mode::kSeed || a_p.mode == Mode::kField) {
				DumpRadial(a_p, a_caster, a_p.pos);
			}
			if (a_caster && (a_p.chaos || DevouringChaos::Active() || DevouringChaos::Armed())) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_p.pos,
					a_p.charge.arcane,
					a_p.potential,
					DevouringChaos::Condition::Break,
					a_p.material,
					false);
			}
			Construct::Dump(a_caster, a_p.pos, a_p.charge.arcane, a_p.potential);
			a_p.life = 0.0f;
			a_p.potential = 0.0f;
		}

		void Release(Packet& a_p, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			if (a_p.chargeLevel < cfg.ElectricChargeMinCast()) {
				Audio::Play("lightning_collapse", a_p.pos, false);
				a_p.collapsed = true;
				a_p.life = 0.0f;
				StopLoop(a_p);
				return;
			}
			a_p.pos = a_caster ? MuzzleOf(a_caster) : a_p.pos;
			if (a_p.mode == Mode::kBolt) {
				DumpBolt(a_p, a_caster, a_p.pos);
				StopLoop(a_p);
				a_p.collapsed = true;
				a_p.life = 0.0f;
				return;
			}
			a_p.phase = Phase::kLive;
			a_p.center = a_p.pos;
			if (a_p.mode == Mode::kSeed && a_p.capacitor) {
				a_p.life *= cfg.ElectricChargeCapacitorLife();
				a_p.damage *= cfg.ElectricChargeCapacitorDamage();
			}
			if (!a_p.loopSound) {
				a_p.loopSound = Audio::Play("lightning_loop", a_p.pos, true);
			}
			Audio::Play("lightning_spawn", a_p.pos, false);
			VisualFx::OverlayBurst(a_p.pos, a_p.material, 0.45f + a_p.chargeLevel * 0.08f);
			Remember(a_p.pos);
		}

		void TickLive(Packet& a_p, RE::Actor* a_caster, float a_dt)
		{
			const auto& cfg = Config::Get();
			TickImmune(a_p, a_dt);
			if (a_p.orbit) {
				auto* host = a_caster;
				if (host) {
					a_p.center = ChestOf(host);
					a_p.phaseAngle += a_dt * cfg.ElectricChargeOrbitSpeed();
					if (a_p.phaseAngle > kTwoPi) {
						a_p.phaseAngle -= kTwoPi;
					}
					const float r = a_p.orbitR * (a_p.growth ? (1.0f + a_p.age * 0.08f) : 1.0f);
					a_p.pos = a_p.center + RE::NiPoint3{
						std::cos(a_p.phaseAngle) * r,
						std::sin(a_p.phaseAngle) * r,
						0.57f
					};
				}
			} else if (a_p.growth) {
				a_p.chainRange = std::min(
					a_p.chainRange + cfg.ElectricChargeGrowth() * a_dt,
					cfg.ElectricChargeChainRange() * 2.2f * a_p.chargeLevel);
				a_p.radius = std::min(
					a_p.radius + cfg.ElectricChargeGrowth() * a_dt * 0.5f,
					a_p.orbitR * 2.4f);
			}
			Audio::Move(a_p.loopSound, a_p.pos);
			a_p.tickAcc += a_dt;
			const float interval = std::max(0.12f, cfg.ElectricChargeTickInterval());
			if (a_p.tickAcc < interval) {
				VisualFx::OverlayBurst(a_p.pos, a_p.material, 0.18f);
				return;
			}
			a_p.tickAcc = 0.0f;
			if (a_p.mode == Mode::kField) {
				RE::Actor* exclude = cfg.ElectricChargeHurtsCaster() ? nullptr : a_caster;
				const float reach = PlanetContext::Range(a_p.chainRange);
				auto* prey = ArcPath::SelectTarget(a_caster, a_p.pos, reach, exclude, nullptr);
				if (prey && !IsImmune(a_p, prey->GetFormID())) {
					const float dmg = a_p.damage * a_p.chargeLevel * interval;
					if (!StrikeVictim(
						a_p,
						a_caster,
						prey,
						a_p.pos,
						dmg,
						0.80f,
						a_p.caster ^ prey->GetFormID() ^
							static_cast<std::uint32_t>(a_p.age * 1000.0f))) return;

				} else {
					(void)ArcPath::DrawBolt(FocusedSpec(
						a_p,
						a_p.pos,
						a_p.pos + RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
						0.40f,
						a_p.caster ^ 53u));
				}
			} else {
				VisualFx::OverlayBurst(a_p.pos, a_p.material, 0.28f);
			}
		}

		void TickCharge(Packet& a_p, RE::Actor* a_caster, float a_dt)
		{
			if (!a_caster) {
				a_p.collapsed = true;
				StopLoop(a_p);
				return;
			}
			const auto& cfg = Config::Get();
			const float maxC = EssenceCap(a_caster, cfg.ElectricChargeMax());
			const float chargeTime = std::clamp(
				cfg.ElectricChargeTime(),
				cfg.ElectricChargeTimeMin(),
				cfg.ElectricChargeTimeMax());
			if (a_caster && (a_caster->IsPlayerRef() || Mouth::Ship(a_caster)) && Mouth::Held(a_caster->GetFormID(),AttackHeld())) {
				a_p.holdTime += a_dt;
				if(a_caster->IsPlayerRef()) ConduitVisuals::ReportCharge(a_p.holdTime / std::max(.05f, chargeTime));
				const float span = std::max(0.05f, maxC - 1.0f);
				a_p.chargeLevel = std::clamp(1.0f + (a_p.holdTime / chargeTime) * span, 1.0f, maxC);
				const float heat = cfg.ElectricChargeInstabilityPerSecond() * a_p.chargeLevel * a_dt;
				if (a_caster->IsPlayerRef()) (void)Overheat::Add(heat, 1.0f, false);
				if (a_caster->IsPlayerRef() && a_p.chargeLevel > cfg.ElectricChargeOvercharge()) {
					const float over = a_p.chargeLevel - cfg.ElectricChargeOvercharge();
					(void)Overheat::Add(
						cfg.ElectricChargeOverchargePenalty() * over * a_dt, 1.0f, false);
				}
				const float o2 = cfg.ElectricChargeOxygenCost() * a_p.chargeLevel * a_dt;
				if (Mouth::Ship(a_caster)) {
                    if(!Essence::Spend(a_caster,cfg.ChannelEssencePerSecond()*a_dt)){
                        Release(a_p,a_caster);
                        return;
                    }
                } else if (o2 > 0.0f) {
					Essence::DrainOxygen(a_caster, o2);
				}
				PaintCorona(a_p, a_caster, a_dt);
				if (a_p.chargeLevel >= maxC - 0.001f &&
				    a_p.holdTime >= chargeTime + 0.45f) {
					a_p.phase = Phase::kArmed;
					a_p.delayLeft = cfg.ElectricChargeDischargeDelay();
					Audio::Play("lightning_spawn", a_p.pos, false);
				}
				return;
			}
			a_p.phase = Phase::kArmed;
			a_p.delayLeft = cfg.ElectricChargeDischargeDelay();
			Audio::Play("lightning_spawn", a_p.pos, false);
		}

		[[nodiscard]] bool SpawnOne(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			std::uint32_t                      a_projectiles,
			const std::vector<RE::SpellItem*>* a_payloads,
			std::string_view                   a_hint,
			const RE::NiPoint3*                a_origin,
			float                              a_phase,
			bool                               a_immediate)
		{
			const auto& cfg = Config::Get();
			const auto  emitters = std::max<std::uint32_t>(1, a_projectiles);
			const float fatten = std::sqrt(static_cast<float>(emitters)) *
				LobbingGrenade::EnvPayloadMul();

			while (g_packets.size() >= cfg.ElectricChargeMaxLive()) {
				auto* oldest = g_packets.front().caster ?
					RE::TESForm::LookupByID<RE::Actor>(g_packets.front().caster) :
					nullptr;
				OnCollapse(g_packets.front(), oldest);
				g_packets.erase(g_packets.begin());
			}

			Packet p;
			p.caster = a_caster->GetFormID();
			p.spell = a_spell->GetFormID();
			p.emitters = emitters;
			p.chargeLevel = std::clamp(cfg.ElectricChargeLevel() * fatten, 1.0f, cfg.ElectricChargeMax());
			p.mode = ParseMode(cfg.ElectricChargeMode(), a_hint);
			p.dir = Facing(a_caster);
			p.phaseAngle = a_phase;
			p.radius = cfg.ElectricChargeFieldRadius() * fatten;
			p.chainRange = cfg.ElectricChargeChainRange() * fatten;
			p.hops = static_cast<std::uint32_t>(std::clamp(
				static_cast<float>(cfg.ElectricChargeChainCount()) * fatten + 0.01f,
				1.0f,
				8.0f));
			p.damage = cfg.ElectricChargeBaseDamage() * fatten;
			p.life = std::clamp(
				cfg.ElectricChargeDuration() * (ContainsI(a_hint, "seed") ? 1.15f : 1.0f),
				cfg.ElectricChargeDurationMin(),
				cfg.ElectricChargeDurationMax());
			p.life = std::max(p.life, cfg.FormLifeSeconds(a_spell));
			p.orbitR = std::max(1.7f, p.radius * 0.55f);  // metres
			p.charge = Construct::Make(Construct::LastCost(), 6.0f * fatten);
			p.potential = Construct::LastCost() * 0.28f * p.chargeLevel;
			p.material = p.charge.material ? p.charge.material : kPlasma;
			TagPayloads(p, a_payloads);
			if (Twining::Active() || Twining::Armed()) {
				p.twin = true;
			}
			if (Wildmagic::Active() || ContainsI(a_hint, "chaos")) {
				p.chaos = true;
			}
			if (ContainsI(a_hint, "orbit")) {
				p.orbit = true;
			}
			if (ContainsI(a_hint, "pierce")) {
				p.pierce = true;
			}
			if (ContainsI(a_hint, "growth") || BurgeoningGrowth::Count() > 0) {
				p.growth = true;
			}
			if (ContainsI(a_hint, "capacitor")) {
				p.capacitor = true;
			}
			if (HostOfChains::Count() > 0) {
				p.hops += 1u;
			}
			if (a_origin) {
				p.pos = *a_origin;
				p.pos.z += 0.17f;  // metres
			} else {
				p.pos = MuzzleOf(a_caster);
			}
			p.center = p.pos;
			if (GravityMatrix::Encloses(p.pos)) {
				p.chainRange *= 1.12f;
				p.radius *= 1.10f;
			}

			if (a_immediate) {
				p.phase = Phase::kArmed;
				p.delayLeft = 0.0f;
			} else {
				p.phase = Phase::kCharging;
				if (a_caster->IsPlayerRef()) p.refundable.Record(PendingEssence::Claim());
				p.loopSound = Audio::Play("lightning_loop", p.pos, true);
				Audio::Play("lightning_spawn", p.pos, false);
			}

			g_packets.push_back(std::move(p));
			return true;
		}
	}

	void Init()
	{
		Input::Watch(Input::kMouseLeft);
		Input::Watch(Input::kGamepadRT);
	}

	// Start at the collision even when the shooter has changed targets.
	void ImpactAt(RE::Actor* caster, RE::Actor* struck, const FieldDelivery::Impact& impact)
	{
		if (!caster || !Enabled()) return;
		const auto& cfg = Config::Get();
		const auto& tuning = impact.traits.tuning;
		Packet packet{};
		packet.caster = caster->GetFormID();
		packet.pos = impact.point;
		packet.material = impact.material ? impact.material : kPlasma;
		packet.chargeLevel = std::clamp(cfg.ElectricChargeLevel()*tuning.secondary,.5f,cfg.ElectricChargeMax());
		packet.chainRange = cfg.ElectricChargeChainRange()*tuning.extent;
		packet.hops = cfg.ElectricChargeChainCount();
		packet.damage = cfg.ElectricChargeBaseDamage()*packet.chargeLevel;
		// Leave the spell slot empty. The missile already delivers the direct MGEFs.
		if (!struck || struck==caster || struck->IsDead() || !struck->IsHostileToActor(caster))
			struck = ArcPath::SelectTarget(caster,impact.point,packet.chainRange,caster);
		if (!struck) {
			VisualFx::OverlayBurst(impact.point,packet.material,.4f);
			return;
		}
		if (!StrikeVictim(packet,caster,struck,impact.point,packet.damage,1.f,packet.caster ^ struck->GetFormID())) return;

	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint,
		const RE::NiPoint3*                a_origin)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		if (!Enabled()) {
			return false;
		}

		const bool immediate = a_origin != nullptr || !(a_caster->IsPlayerRef() || Mouth::Ship(a_caster));
		if (!immediate) {
			for (auto& live : g_packets) {
				if (live.phase == Phase::kCharging && live.caster == a_caster->GetFormID()) {
				if (a_caster->IsPlayerRef()) live.refundable.Record(PendingEssence::Claim());
					live.spell = a_spell->GetFormID();
					live.emitters = std::max<std::uint32_t>(1, a_projectiles);
					return true;
				}
			}
		}

		const auto before = g_packets.size();
		const bool ok = SpawnOne(
			a_caster, a_spell, a_projectiles, a_payloads, a_hint, a_origin, 0.0f, immediate);
		if (!ok || g_packets.size() <= before) {
			return false;
		}
		if (g_packets.back().twin && g_packets.back().mode != Mode::kBolt) {
			(void)SpawnOne(
				a_caster,
				a_spell,
				a_projectiles,
				a_payloads,
				a_hint,
				a_origin,
				kTwoPi * 0.5f,
				immediate);
		}

		const auto& cfg = Config::Get();
		if(!Mouth::Ship(a_caster)) (void)Overheat::Add(
			std::max(1.0f, Construct::LastCost() * 0.05f * g_packets.back().chargeLevel),
			1.0f + cfg.ElectricChargeInstabilityGain(),
			false);

		if (immediate) {
			for (std::size_t i = before; i < g_packets.size(); ++i) {
				Release(g_packets[i], a_caster);
			}
			std::erase_if(g_packets, [](const Packet& a_p) { return a_p.collapsed; });
		}

		if (cfg.Verbose() && !g_packets.empty()) {
			const auto& spawned = g_packets.back();
			REX::DEBUG(
				"[ElectricCharge] '{}' mode={} charge={:.2f} {}.",
				a_spell->GetFullName(),
				spawned.mode == Mode::kSeed ? "seed" :
					(spawned.mode == Mode::kField ? "field" : "bolt"),
				spawned.chargeLevel,
				immediate ? "dump" : "hold");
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
			if (!spell || !Targeting::IsElectricChargeSpell(spell)) {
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
					"[ElectricCharge] hung '{}' on the live delivery (trigger Fire at impact).",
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
		if(!strokes.empty()) AdvanceStrokes(a_seconds);
		for (auto& hang : g_hangs) {
			hang.life -= a_seconds;
		}
		std::erase_if(g_hangs, [](const PendingHang& a_h) { return a_h.life <= 0.0f; });
		if (g_packets.empty()) {
			return;
		}
		for (auto it = g_packets.begin(); it != g_packets.end();) {
			if (it->collapsed) {
				it = g_packets.erase(it);
				continue;
			}
			auto* caster = it->caster ?
				RE::TESForm::LookupByID<RE::Actor>(it->caster) :
				nullptr;
			it->age += a_seconds;
			if (it->phase == Phase::kCharging) {
				if (Input::ReloadThisFrame() && caster && caster->IsPlayerRef()) {
					const float paid = it->refundable.Take();
					if (paid > 0.f) Essence::Set(caster, Essence::Get(caster) + paid);
					StopLoop(*it);
					it = g_packets.erase(it);
					continue;
				}
				TickCharge(*it, caster, a_seconds);
				if (it->collapsed) {
					it = g_packets.erase(it);
					continue;
				}
				++it;
				continue;
			}
			if (it->phase == Phase::kArmed) {
				it->delayLeft -= a_seconds;
				if (it->delayLeft <= 0.0f) {
					Release(*it, caster);
				}
				if (it->collapsed) {
					it = g_packets.erase(it);
					continue;
				}
				++it;
				continue;
			}
			it->life -= a_seconds;
			TickLive(*it, caster, a_seconds);
			if (it->life <= 0.0f) {
				OnCollapse(*it, caster);
				it = g_packets.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_packets.size();
	}

	bool Encloses(const RE::NiPoint3& a_pos)
	{
		for (const auto& p : g_packets) {
			if (p.phase != Phase::kLive) {
				continue;
			}
			const float r = std::max(p.radius, p.chainRange * 0.45f);
			const auto  d = a_pos - p.pos;
			if (d.SqrLength() <= r * r) {
				return true;
			}
		}
		return false;
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& p : g_packets) {
			total += p.potential + p.charge.potential;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		if (a_fraction <= 0.0f) {
			return 0.0f;
		}
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& p : g_packets) {
			taken += Construct::TakePotential(p.charge, frac);
			taken += p.potential * frac;
			p.potential *= (1.0f - frac);
		}
		return taken;
	}

	float ExtraInstability()
	{
		if (g_packets.empty()) {
			return 0.0f;
		}
		const float gain = std::max(0.0f, Config::Get().ElectricChargeInstabilityGain());
		float       extra = gain * (1.0f + static_cast<float>(g_packets.size()) * 0.18f);
		for (const auto& p : g_packets) {
			if (p.chargeLevel > Config::Get().ElectricChargeOvercharge()) {
				extra += 0.08f * (p.chargeLevel - Config::Get().ElectricChargeOvercharge());
			}
		}
		return extra;
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (Targeting::IsElectricChargeSpell(spell)) {
				return std::max(0.0f, Config::Get().ElectricChargeInstabilityGain());
			}
		}
		return 0.0f;
	}

	void Collapse()
	{
		for (auto& p : g_packets) {
			auto* caster = p.caster ? RE::TESForm::LookupByID<RE::Actor>(p.caster) : nullptr;
			OnCollapse(p, caster);
		}
		g_packets.clear();
		g_hangs.clear();
	}

	void Clear()
	{
		strokes.clear();
		for (auto& p : g_packets) {
			StopLoop(p);
		}
		g_packets.clear();
		g_hangs.clear();
		g_haveImpact = false;
	}
}
