#include "SpellArt.h"
#include "ArcingBolt.h"
#include "WeaveGrowth.h"
#include "AstralRuntime.h"
#include "WorldRay.h"
#include <array>
#include "WeaveSpatial.h"
#include "ArcingBoltCore.h"
#include "Muzzle.h"

#include "ArcPath.h"
#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "EnergyLeach.h"
#include "Essence.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "NonLethal.h"
#include "Overheat.h"
#include "PlanetContext.h"
#include "StaticMark.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "Util/Ini.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::ArcingBolt
{
	namespace
	{
		constexpr float kChestZ = 1.0f; // metres
		constexpr float kDegToRad = 0.01745329252f;

		enum class State : std::uint8_t
		{
			Projecting,
			Overloaded,
			Expired
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Bolt
		{
			std::uint32_t              id{ 0 };
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 pos;
			RE::NiPoint3 dir;
			float        speed{ 40.0f }; // m/s
			float        spawnZ{ 0.0f };

			float Q{ 30.0f };
			float C{ 1.0f };
			float Qcap{ 40.0f };

			float         age{ 0.0f };
			float         lifetime{ 6.0f };
			std::uint32_t seed{ 1 };
			std::uint32_t tick{ 0 };
			State         state{ State::Projecting };

			float         harvestFxCooldown{ 0.0f };
			std::uint32_t loop{ 0 };

			std::vector<Immune>               immune;
			std::unordered_set<RE::TESFormID> paid; // payloads land once per victim
			SpellArt::Ticket visualTicket{};
			std::array<WeaveGrowth::Branch,4> branches{};
		};

		struct Residue
		{
			RE::NiPoint3 pos;
			float        q{ 0.0f };
			float        remaining{ 0.0f };
			float        pulse{ 0.0f };
		};

		std::vector<Bolt>    g_bolts;
		std::vector<Bolt>    g_pending;
		std::vector<Residue> g_residue;
		std::uint32_t        g_nextId{ 1 };
		std::uint32_t        g_arcsThisFrame{ 0 };
		std::uint32_t        g_playerBolt{ 0 };

		// Per-victim EM disable cooldown, shared by every bolt so a stack of
		// casts cannot chain-lock one robot.
		std::unordered_map<RE::TESFormID, float> g_deviceCooldown;
		std::unordered_map<RE::TESFormID, float> g_sapCooldown;
		std::unordered_map<RE::TESFormID, float> g_nerveCooldown;

		struct DischargeSettings
		{
			bool sap{ true };
			bool nerve{ true };
			float radius{ 3.0f };       // metres
			float maxSap{ 12.0f };      // total Essence debited per discharge
			float perTarget{ 6.0f };
			float share{ 0.25f };       // debit -> bolt charge
			float sapCooldown{ 2.0f };
			float nerveCooldown{ 3.0f };
			float nerveEM{ 0.5f };      // extra EM wound relative to arc damage
		};

		[[nodiscard]] const DischargeSettings& DischargeCfg()
		{
			static const DischargeSettings s = [] {
				const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
				DischargeSettings x;
				x.sap = ini.GetBool("ArcingBolt", "bSapEssence", x.sap);
				x.nerve = ini.GetBool("ArcingBolt", "bNerveEffects", x.nerve);
				const auto bounded = [&](const char* key, float fallback, float lo, float hi) {
					const float v = ini.GetFloat("ArcingBolt", key, fallback);
					return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
				};
				x.radius = bounded("fSapRadiusM", x.radius, 0.0f, 10.0f);
				x.maxSap = bounded("fSapMax", x.maxSap, 0.0f, 100.0f);
				x.perTarget = bounded("fSapPerTarget", x.perTarget, 0.0f, 100.0f);
				x.share = bounded("fSapChargeShare", x.share, 0.0f, 1.0f);
				x.sapCooldown = bounded("fSapCooldown", x.sapCooldown, 0.25f, 30.0f);
				x.nerveCooldown = bounded("fNerveCooldown", x.nerveCooldown, 0.25f, 30.0f);
				x.nerveEM = bounded("fNerveEMMul", x.nerveEM, 0.0f, 2.0f);
				return x;
			}();
			return s;
		}

		// --- deterministic rolls ---------------------------------------------

		[[nodiscard]] constexpr std::uint32_t Mix(std::uint32_t a_x) noexcept
		{
			a_x ^= a_x >> 16;
			a_x *= 0x7feb352dU;
			a_x ^= a_x >> 15;
			a_x *= 0x846ca68bU;
			a_x ^= a_x >> 16;
			return a_x;
		}

		[[nodiscard]] constexpr std::uint32_t Hash(
			std::uint32_t a_a, std::uint32_t a_b, std::uint32_t a_c = 0) noexcept
		{
			return Mix(a_a ^ Mix(a_b + 0x9e3779b9U + (a_c * 0x85ebca6bU)));
		}

		// seedFor(bolt, cand) folded with the bolt's tick so a candidate that
		// lost one roll is not locked out for the bolt's whole life.
		[[nodiscard]] float Roll(const Bolt& a_bolt, std::uint32_t a_cand)
		{
			return static_cast<float>(Hash(a_bolt.seed, a_cand, a_bolt.tick) >> 8) /
			       static_cast<float>(1u << 24);
		}

		// --- physics ---------------------------------------------------------

		[[nodiscard]] float VoltageRatio(const Bolt& a_bolt)
		{
			// V / Vth with V = Q / C. Vth 0 = auto (Qcap / C), so the ratio is
			// Q / Qcap and C only matters once Vth is authored on its own.
			const auto& cfg = Config::Get();
			const float V = a_bolt.Q / std::max(0.01f, a_bolt.C);
			const float Vth = cfg.ArcingBoltVth() > 0.0f ?
			                      cfg.ArcingBoltVth() :
			                      a_bolt.Qcap / std::max(0.01f, a_bolt.C);
			return V / std::max(0.01f, Vth);
		}

		[[nodiscard]] float ArcProbability(const Bolt& a_bolt, float a_rMeters)
		{
			const auto& cfg = Config::Get();
			const float rMeters = a_rMeters;
			return cfg.ArcingBoltP0() * std::exp(-cfg.ArcingBoltBeta() * rMeters) *
			       std::min(1.0f, cfg.ArcingBoltGamma() * VoltageRatio(a_bolt));
		}

		[[nodiscard]] float DamageFor(float a_dQ, float a_Qcap)
		{
			const auto& cfg = Config::Get();
			const float x = std::max(0.0f, a_dQ) / std::max(0.01f, a_Qcap);
			return cfg.ArcingBoltBaseDamage() * (1.0f + cfg.ArcingBoltDamageAlpha() * std::sqrt(x)) *
			       cfg.ArcingBoltDamageMul();
		}

		// --- target classification ------------------------------------------

		[[nodiscard]] bool HasKeyword(RE::Actor* a_actor, std::string_view a_keyword)
		{
			if (!a_actor || a_keyword.empty()) {
				return false;
			}
			if (auto* npc = a_actor->GetNPC(); npc && npc->HasKeyword(a_keyword)) {
				return true;
			}
			return a_actor->race && a_actor->race->HasKeywordString(a_keyword);
		}

		[[nodiscard]] bool IsInsulated(RE::Actor* a_actor)
		{
			for (const auto& kw : Config::Get().ArcingBoltInsulatedKeywords()) {
				if (HasKeyword(a_actor, kw)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool IsDevice(RE::Actor* a_actor)
		{
			return HasKeyword(a_actor, "ActorTypeRobot") || HasKeyword(a_actor, "ActorTypeTurret");
		}

		[[nodiscard]] bool IsNonBio(RE::Actor* a_actor)
		{
			return IsDevice(a_actor) || HasKeyword(a_actor, "NonBio") ||
			       HasKeyword(a_actor, "ActorTypeNonBio") || HasKeyword(a_actor, "Arc_NonBio");
		}

		[[nodiscard]] bool HostileLiving(RE::Actor* caster, RE::Actor* victim)
		{
			// Explicit real hostility: the trigger frenzy targeting exception
			// must not let a sap pulse take Essence from allies.
			return caster && victim && caster != victim && !victim->IsDead() &&
			       !NonLethal::IsDown(victim) && victim->IsHostileToActor(caster) &&
			       !IsInsulated(victim);
		}

		// A discharge can debit nearby hostiles; the total is bounded even
		// with many targets and cooldown is shared across all live bolts.
		void Sap(Bolt& bolt, RE::Actor* caster, const RE::NiPoint3& center, float discharged)
		{
			const auto& s = DischargeCfg();
			if (!s.sap || s.share <= 0.0f || s.radius <= 0.0f || s.perTarget <= 0.0f ||
			    discharged <= 0.0f || !caster) {
				return;
			}
			float remaining = std::min(s.maxSap, discharged * 2.0f);
			if (remaining <= 0.0f) {
				return;
			}
			for (auto* victim : Targeting::HostilesNearPoint(caster, center, PlanetContext::Range(s.radius))) {
				if (!HostileLiving(caster, victim) || g_sapCooldown.contains(victim->GetFormID())) {
					continue;
				}
				const float before = Essence::Get(victim);
				const float request = std::min({ before, s.perTarget, remaining });
				if (!std::isfinite(request) || request <= 0.0f) {
					continue;
				}
				Essence::Drain(victim, request);
				const float debit = Core::Debited(before, Essence::Get(victim), request);
				if (debit <= 0.0f) {
					continue;
				}
				g_sapCooldown[victim->GetFormID()] = s.sapCooldown;
				remaining -= debit;
				const float gained = Core::SapCharge(debit, s.share);
				bolt.Q += gained;
				if (Config::Get().Verbose()) {
					REX::DEBUG("[ArcingBolt] #{} sap {:08X}: Essence {:.2f}, charge +{:.2f}.",
						bolt.id, victim->GetFormID(), debit, gained);
				}
				if (remaining <= 0.001f) {
					break;
				}
			}
		}

		void MaybeDestabilize(const Bolt& bolt, RE::Actor* caster, RE::Actor* victim,
			float preDischargeQ, float damage)
		{
			const auto& s = DischargeCfg();
			if (!s.nerve || s.nerveEM <= 0.0f || !HostileLiving(caster, victim) ||
			    victim->IsPlayerRef() || IsNonBio(victim)) {
				return;
			}
			const auto id = victim->GetFormID();
			if (g_nerveCooldown.contains(id)) {
				return;
			}
			// Cooldown on the attempt, not just a successful roll. Independent
			// salt prevents the arc selection roll biasing the nerve roll.
			g_nerveCooldown[id] = s.nerveCooldown;
			const float chance = Core::NerveChance(preDischargeQ, bolt.Qcap);
			if (Roll(bolt, id ^ 0x4E455256u) < chance) {
				NonLethal::Stun(victim, damage * s.nerveEM);
				if (Config::Get().Verbose()) {
					REX::DEBUG("[ArcingBolt] #{} nerve destabilization {:08X} (P={:.2f}).",
						bolt.id, id, chance);
				}
			}
		}

		[[nodiscard]] bool IsImmune(const Bolt& a_bolt, RE::TESFormID a_id)
		{
			return std::any_of(a_bolt.immune.begin(), a_bolt.immune.end(), [a_id](const Immune& e) {
				return e.id == a_id && e.remaining > 0.0f;
			});
		}

		void MakeImmune(Bolt& a_bolt, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& e : a_bolt.immune) {
				if (e.id == a_id) {
					e.remaining = std::max(e.remaining, a_seconds);
					return;
				}
			}
			a_bolt.immune.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			// The player aims with the camera; NPC casters lead their target.
			if (!a_caster->IsPlayerRef()) {
				if (auto* target = Targeting::CombatTarget(a_caster)) {
					auto aim = target->GetPosition();
					aim.z += kChestZ;
					auto dir = aim - a_origin;
					if (dir.Unitize() > 0.0f) {
						return dir;
					}
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}

		// --- residue ---------------------------------------------------------

		void Deposit(const RE::NiPoint3& a_pos, float a_q)
		{
			const auto& cfg = Config::Get();
			if (a_q < cfg.ArcingBoltMinQ() * 0.5f) {
				return;
			}
			// Merge into a near residue instead of minting a new node.
			const float mergeSq = 0.85f * 0.85f; // metres
			for (auto& r : g_residue) {
				if (r.pos.GetSquaredDistance(a_pos) <= mergeSq) {
					r.q += a_q;
					r.remaining = std::max(r.remaining, cfg.ArcingBoltResidueLife());
					return;
				}
			}
			if (g_residue.size() >= cfg.ArcingBoltMaxResidues()) {
				// Drop the weakest: it would have faded first anyway.
				auto weakest = std::min_element(g_residue.begin(), g_residue.end(),
					[](const Residue& a, const Residue& b) { return a.q < b.q; });
				if (weakest == g_residue.end() || weakest->q >= a_q) {
					return;
				}
				g_residue.erase(weakest);
			}
			g_residue.push_back({ a_pos, a_q, cfg.ArcingBoltResidueLife(), 0.0f });
		}

		void TickResidue(float a_seconds)
		{
			const auto& cfg = Config::Get();
			const float keep = std::exp(-cfg.ArcingBoltResidueDecay() * a_seconds);
			const std::uint32_t mat = ArcPath::ActiveMaterial();
			for (auto& r : g_residue) {
				r.q *= keep;
				r.remaining -= a_seconds;
				r.pulse -= a_seconds;
				if (r.pulse <= 0.0f && r.q > 0.0f) {
					// Faint glow that breathes with how much charge is left.
					const float s = std::clamp(r.q / std::max(1.0f, cfg.ArcingBoltQcap()), 0.04f, 0.18f);
					VisualFx::OverlayBurst(r.pos, mat, s);
					r.pulse = 0.55f;
				}
			}
			std::erase_if(g_residue, [&](const Residue& r) {
				return r.remaining <= 0.0f || r.q < cfg.ArcingBoltMinQ() * 0.25f;
			});
		}

		// --- effects ---------------------------------------------------------

		void ApplyPayloads(RE::Actor* a_caster, Bolt& a_bolt, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (!a_bolt.paid.insert(a_victim->GetFormID()).second) {
				return;
			}
			if (auto* spell = a_bolt.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_bolt.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_bolt.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void MaybeDisableDevice(RE::Actor* a_victim, float a_dQ, float a_damage)
		{
			const auto& cfg = Config::Get();
			if (a_dQ < cfg.ArcingBoltDeviceBurstQ() || !IsDevice(a_victim)) {
				return;
			}
			auto& cd = g_deviceCooldown[a_victim->GetFormID()];
			if (cd > 0.0f) {
				return;
			}
			cd = cfg.ArcingBoltDeviceCooldown();
			NonLethal::Stun(a_victim, a_damage * cfg.ArcingBoltDeviceEmMul());
		}

		[[nodiscard]] bool SpendArc()
		{
			if (g_arcsThisFrame >= Config::Get().ArcingBoltMaxArcsPerFrame()) {
				return false;
			}
			++g_arcsThisFrame;
			return true;
		}

		// Moves dQ out of the bolt into a_victim: wound, mark, residue at feet.
		bool Discharge(
			Bolt&               a_bolt,
			RE::Actor*          a_caster,
			RE::Actor*          a_victim,
			float               a_dQ,
			const RE::NiPoint3& a_from,
			bool                a_direct)
		{
			const auto&         cfg = Config::Get();
			const std::uint32_t mat = ArcPath::ActiveMaterial();
			const float         instability = Overheat::Fraction();
			const float         damage = DamageFor(a_dQ, a_bolt.Qcap) * ArcPath::DamageMul(mat, instability);

			auto to = a_victim->GetPosition();
			to.z += kChestZ;
			ArcPath::Spec spec;
			spec.from = a_from;
			spec.to = to;
			spec.material = mat;
			// Arc thickness follows the charge it carried.
			spec.intensity = std::clamp(0.55f + 1.1f * (a_dQ / std::max(0.01f, a_bolt.Qcap)), 0.4f, 1.4f);
			spec.instability = instability;
			spec.seed = Hash(a_bolt.seed, a_victim->GetFormID(), a_bolt.tick);
			if (a_direct) (void)ArcPath::DrawBolt(spec);
			// A branch was already submitted along its actual reached segment.
			if(!(a_dQ>0 && a_dQ<=a_bolt.Q)) return false;

			const float preDischargeQ = a_bolt.Q;
			a_bolt.Q = std::max(0.0f, a_bolt.Q - a_dQ);
			Sap(a_bolt, a_caster, a_victim->GetPosition(), a_dQ);

			MaterialFx::Wound(a_victim, damage, mat);
			StaticMark::Mark(a_victim);
			MaybeDisableDevice(a_victim, a_dQ, damage);
			MaybeDestabilize(a_bolt, a_caster, a_victim, preDischargeQ, damage);
			ApplyPayloads(a_caster, a_bolt, a_victim);
			Kinetics::Track(a_victim, a_caster);
			if (a_direct && EnergyLeach::Live()) {
				(void)EnergyLeach::OnHit(a_caster, a_victim, a_victim->GetPosition(), a_bolt.speed, nullptr);
			}

			VisualFx::OverlayBurst(to, mat, 0.12f); // scorch flash
			Audio::Play(a_direct ? "lightning_hit" : "lightning_arc", to, false);
			Triggers::ReportImpact();

			// What the body did not absorb grounds out at its feet.
			// (Puddle sharing rides MaterialFx::Wound's EM path.)
			Deposit(a_victim->GetPosition(), a_dQ * std::clamp(cfg.ArcingBoltResidueShare(),0.f,1.f));
			return true;
		}

		void Expire(Bolt& a_bolt)
		{
			if (a_bolt.state == State::Expired) {
				return;
			}
			const auto&         cfg = Config::Get();
			const std::uint32_t mat = ArcPath::ActiveMaterial();
			const float         frac = a_bolt.Q / std::max(0.01f, a_bolt.Qcap);
			VisualFx::OverlayBurst(a_bolt.pos, mat, 0.15f + 0.25f * std::clamp(frac, 0.0f, 1.0f));
			VisualFx::Overlay(a_bolt.pos, a_bolt.dir, mat, 6u, 1.8f, 0.12f); // small forward cone
			Audio::Play("lightning_hit", a_bolt.pos, false);
			Deposit(a_bolt.pos, a_bolt.Q * cfg.ArcingBoltResidueShare());
			a_bolt.Q = 0.0f;
			a_bolt.state = State::Expired;
		}

		void Overload(Bolt& a_bolt, RE::Actor* a_caster)
		{
			const auto&         cfg = Config::Get();
			const std::uint32_t mat = ArcPath::ActiveMaterial();
			const float         instability = Overheat::Fraction();
			const float         radius = PlanetContext::Range(cfg.ArcingBoltOverloadRadius());

			a_bolt.state = State::Overloaded;
			VisualFx::OverlayBurst(a_bolt.pos, mat, 0.65f);
			Audio::Play("lightning_collapse", a_bolt.pos, false);

			auto around = Targeting::ActorsNearPoint(
				a_caster, a_bolt.pos, radius, cfg.ArcingBoltHurtsCaster() ? nullptr : a_caster);
			std::sort(around.begin(), around.end(), [&](RE::Actor* a, RE::Actor* b) {
				return a->GetPosition().GetSquaredDistance(a_bolt.pos) <
				       b->GetPosition().GetSquaredDistance(a_bolt.pos);
			});

			// The whole store dumps at once, split across what is in reach.
			std::uint32_t struck = 0;
			const std::uint32_t maxStruck = 6;
			std::vector<RE::Actor*> victims;
			for (auto* actor : around) {
				if (!actor || actor->IsDead() || IsInsulated(actor)) {
					continue;
				}
				victims.push_back(actor);
				if (++struck >= maxStruck) {
					break;
				}
			}
			if (!victims.empty()) {
				// One sap pulse for the entire overload, not one per victim.
				const float preDischargeQ = a_bolt.Q;
				Sap(a_bolt, a_caster, a_bolt.pos, preDischargeQ);
				const float share = a_bolt.Q / static_cast<float>(victims.size());
				for (auto* victim : victims) {
					const float dist = victim->GetPosition().GetDistance(a_bolt.pos);
					const float fall = std::clamp(1.0f - (dist / std::max(1.0f, radius)), 0.25f, 1.0f);
					const float dQ = share * fall;
					const float damage = DamageFor(dQ, a_bolt.Qcap) * cfg.ArcingBoltOverloadMul() *
					                     ArcPath::DamageMul(mat, instability);
					MaterialFx::Wound(victim, damage, mat);
					StaticMark::Mark(victim);
					MaybeDisableDevice(victim, dQ, damage);
					MaybeDestabilize(a_bolt, a_caster, victim, preDischargeQ, damage);
					ApplyPayloads(a_caster, a_bolt, victim);
					Kinetics::Track(victim, a_caster);
					if (SpendArc()) {
						ArcPath::Spec spec;
						spec.from = a_bolt.pos;
						spec.to = victim->GetPosition();
						spec.to.z += kChestZ;
						spec.material = mat;
						spec.intensity = 1.25f;
						spec.instability = instability;
						spec.seed = Hash(a_bolt.seed, victim->GetFormID(), 0xB00Bu);
						(void)ArcPath::DrawBolt(spec);
					}
					a_bolt.Q -= dQ;
				}
				Triggers::ReportImpact();
			}
			Deposit(a_bolt.pos, std::max(0.0f, a_bolt.Q) * cfg.ArcingBoltResidueShare());
			a_bolt.Q = 0.0f;
			a_bolt.state = State::Expired;
			if (cfg.Verbose()) {
				REX::DEBUG("[ArcingBolt] #{} overloaded, {} struck.", a_bolt.id, victims.size());
			}
		}

		// G_in: pull from residue the bolt is passing through.
		void Harvest(Bolt& a_bolt, float a_seconds)
		{
			const auto& cfg = Config::Get();
			const float radius = PlanetContext::Range(cfg.ArcingBoltHarvestRadius());
			const float radiusSq = radius * radius;
			const float take = std::clamp(cfg.ArcingBoltHarvestRate() * a_seconds, 0.0f, 1.0f);
			a_bolt.harvestFxCooldown -= a_seconds;
			for (auto& r : g_residue) {
				if (r.q <= 0.0f || r.pos.GetSquaredDistance(a_bolt.pos) > radiusSq) {
					continue;
				}
				const float gained = r.q * take;
				r.q -= gained;
				a_bolt.Q += gained;
				if (a_bolt.harvestFxCooldown <= 0.0f && gained > 0.2f && SpendArc()) {
					ArcPath::Spec spec;
					spec.from = r.pos;
					spec.to = a_bolt.pos;
					spec.material = ArcPath::ActiveMaterial();
					spec.intensity = 0.45f;
					spec.seed = Hash(a_bolt.seed, static_cast<std::uint32_t>(r.pos.x), a_bolt.tick);
					(void)ArcPath::DrawBolt(spec);
					a_bolt.harvestFxCooldown = 0.15f;
				}
			}
		}

		struct Candidate
		{
			RE::Actor* actor{ nullptr };
			float      r{ 0.0f };
			double enter{},leave{};
		};

		// Forward cone sample. The apex sweeps the whole step so a fast bolt
		// does not skip past a target between ticks (predictive sampling).
		[[nodiscard]] std::vector<Candidate> ConeCandidates(
			const Bolt& a_bolt, RE::Actor* a_caster, const RE::NiPoint3& a_stepFrom)
		{
			const auto& cfg = Config::Get();
			const float range = PlanetContext::Range(cfg.ArcingBoltConeRange());
			const float cosHalf = std::cos(cfg.ArcingBoltConeAngle() * kDegToRad);
			const auto  mid = (a_stepFrom + a_bolt.pos) * 0.5f;
			const float reach = range + a_stepFrom.GetDistance(a_bolt.pos);

			std::vector<Candidate> out;
			for (auto* actor : Targeting::ActorsNearPoint(a_caster, mid, reach, a_caster)) {
				if (!actor || actor->IsDead() || IsImmune(a_bolt, actor->GetFormID())) {
					continue;
				}
				if (!actor->IsHostileToActor(a_caster) || IsInsulated(actor)) {
					continue; // insulated bodies do not draw an arc
				}
				auto to = actor->GetPosition();
				to.z += kChestZ;
				const auto w = WeaveSpatial::Cone(to, a_stepFrom, a_bolt.pos, a_bolt.dir, range, cosHalf);
				if (!w.Hit()) continue;
				const auto origin = a_stepFrom + (a_bolt.pos-a_stepFrom)*static_cast<float>((w.enter+w.leave)*0.5);
				const float r = to.GetDistance(origin);
				if (r > 0) out.push_back({ actor, r, w.enter,w.leave });
			}
			std::sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) {
				return a.r == b.r ? a.actor->GetFormID() < b.actor->GetFormID() : a.r < b.r;
			});
			return out;
		}

		void DirectHits(Bolt& a_bolt, RE::Actor* a_caster, const RE::NiPoint3& a_from,double finish)
		{
			const auto& cfg = Config::Get();
			const float radius = cfg.ArcingBoltRadius();
			const auto  span = a_bolt.pos - a_from;
			const float lenSq = std::max(0.0001f, span.SqrLength());
			const auto  near = Targeting::ActorsNearPoint(
				a_caster, a_bolt.pos, std::sqrt(lenSq) + radius + 1.15f,
				cfg.ArcingBoltHurtsCaster() ? nullptr : a_caster);
			std::vector<WeaveSpatial::Contact> contacts;
			for (auto* actor : near) {
				if (!actor || actor->IsDead() || IsImmune(a_bolt, actor->GetFormID())) {
					continue;
				}
				const auto t=AstralFire::TipContact(actor,a_from,a_bolt.pos,radius,0,finish);
				if(t>=0) contacts.push_back({t,actor->GetFormID()});
			}
			std::sort(contacts.begin(), contacts.end());
			for (const auto& hit : contacts) {
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(hit.id);
				if (!actor || actor->IsDead() || IsImmune(a_bolt, hit.id)) continue;
				const auto contact = a_from + span * static_cast<float>(hit.time);
				MakeImmune(a_bolt, actor->GetFormID(), a_bolt.lifetime);
				if (IsInsulated(actor)) {
					// Shielded: the filament splashes off and bleeds a little.
					VisualFx::OverlayBurst(contact, ArcPath::ActiveMaterial(), 0.10f);
					Audio::Play("lightning_arc", contact, false);
				} else {
					const float dQ = a_bolt.Q * cfg.ArcingBoltTransferFraction();
					Discharge(a_bolt, a_caster, actor, dQ, contact, true);
				}
				a_bolt.Q -= cfg.ArcingBoltPostArcDrain();
				if (a_bolt.Q <= cfg.ArcingBoltMinQ() || a_bolt.Q > a_bolt.Qcap) {
					return;
				}
			}
		}

		void TickBolt(Bolt& a_bolt, float a_seconds)
		{
			auto* caster = a_bolt.caster ? RE::TESForm::LookupByID<RE::Actor>(a_bolt.caster) : nullptr;
			if (!caster) {
				a_bolt.state = State::Expired;
				return;
			}
			const auto& cfg = Config::Get();
			++a_bolt.tick;
			a_bolt.age += a_seconds;
			for (auto& e : a_bolt.immune) {
				e.remaining -= a_seconds;
			}

			// Integrate motion, then dQ/dt = G_in - I_out - eta Q.
			const auto from = a_bolt.pos;
			a_bolt.pos = a_bolt.pos + (a_bolt.dir * (a_bolt.speed * a_seconds));
			double finish=1;
			bool blocked=false;
			if(from.GetDistance(a_bolt.pos)>.0001f) {
				const auto ray=WorldRay::CastFor(caster,from,a_bolt.pos);
				if(!ray.queried) {a_bolt.state=State::Expired;return;}
				if(ray.hit) {
					finish=std::clamp(from.GetDistance(ray.point)/from.GetDistance(a_bolt.pos),0.f,1.f);
					a_bolt.pos=ray.point;
					blocked=true;
				}
				const auto stop=AstralFire::ShieldStop(caster,from,a_bolt.pos,cfg.ArcingBoltRadius(),0,finish);
				if(stop<=1) {
					finish*=stop;
					a_bolt.pos=from+(a_bolt.pos-from)*float(stop);
					VisualFx::OverlayBurst(a_bolt.pos,ArcPath::ActiveMaterial(),.10f);
					blocked=true;
				}
			}
			const auto travelSeconds=a_seconds*float(finish);
			a_bolt.Q -= a_bolt.Q * cfg.ArcingBoltLeakRate() * travelSeconds;
			if(travelSeconds>0) Harvest(a_bolt, travelSeconds);

			const std::uint32_t mat = ArcPath::ActiveMaterial();
			const float         frac = std::clamp(a_bolt.Q / std::max(0.01f, a_bolt.Qcap), 0.0f, 1.5f);
			VisualFx::Trail(from, a_bolt.dir, mat);
			VisualFx::Overlay(from, a_bolt.dir, mat, 2u + static_cast<std::uint32_t>(frac * 3.0f), 1.2f, 0.06f);
			if (a_bolt.loop) {
				Audio::Move(a_bolt.loop, a_bolt.pos);
			}

			if (a_bolt.Q > a_bolt.Qcap) {
				Overload(a_bolt, caster);
				return;
			}

			DirectHits(a_bolt, caster, from,finish);
			if(blocked) {Expire(a_bolt);return;}
			if (a_bolt.Q > a_bolt.Qcap) {
				Overload(a_bolt, caster);
				return;
			}
			if (a_bolt.Q <= cfg.ArcingBoltMinQ()) {
				Expire(a_bolt);
				return;
			}

			// LOD: far bolts are just a trail, no arc sampling.
			bool sample = true;
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				const float lod = cfg.ArcingBoltLodDistance();
				sample = lod <= 0.0f || player->GetPosition().GetSquaredDistance(a_bolt.pos) <= lod * lod;
			}
			if (!sample) a_bolt.branches={};
			else {
				using WeaveSpatial::Point;
				auto read=[](auto p)->Point{return {p.x,p.y,p.z};};
				auto write=[](Point p){return RE::NiPoint3{float(p.x),float(p.y),float(p.z)};};
				auto& branches=a_bolt.branches;
				const auto range=PlanetContext::Range(cfg.ArcingBoltConeRange());
				for(const auto& cand:ConeCandidates(a_bolt,caster,from)) {
					auto slot=std::find_if(branches.begin(),branches.end(),[](auto& x){return !x.target;});
					if(slot==branches.end()) break;
					const auto id=cand.actor->GetFormID();
					if(std::any_of(branches.begin(),branches.end(),[&](auto& x){return x.target==id;})) continue;
					const float p=std::clamp(ArcProbability(a_bolt,cand.r),0.f,.999f);
					const auto birth=WeaveGrowth::Acquire(p,Roll(a_bolt,id),a_seconds,cand.enter,cand.leave);
					if(birth>=1) continue;
					auto aim=cand.actor->GetPosition();
					aim.z+=kChestZ;
					if(!AstralFire::SurfacePoint(cand.actor,a_bolt.pos,aim)) continue;
					const auto ray=WorldRay::CastFor(caster,a_bolt.pos,aim);
					if(!ray.queried || (ray.hit && ray.point.GetDistance(aim)>.001f)) continue;
					*slot={id,{},read(aim)};
					slot->acquired=birth;
				}
				unsigned arcs=0;
				for(auto& branch:branches) {
					if(!branch.target) continue;
					auto* actor=RE::TESForm::LookupByID<RE::Actor>(branch.target);
					bool valid=actor && !actor->IsDead() && actor->parentCell==caster->parentCell &&
						actor->IsHostileToActor(caster) && !IsImmune(a_bolt,branch.target) && !IsInsulated(actor);
					auto aim=valid ? actor->GetPosition():write(branch.previous);
					if(valid) {
						aim.z+=kChestZ;
						valid=AstralFire::SurfacePoint(actor,a_bolt.pos,aim);
					}
					const auto begin=branch.StartFraction();
					const auto root=from+(a_bolt.pos-from)*float(begin);
					const auto oldTip=read(root)+branch.offset;
					branch.Step(read(root),read(a_bolt.pos),read(aim),a_seconds*(1-begin),range,valid);
					if(!branch.target) continue;
					const auto tip=read(a_bolt.pos)+branch.offset;
					const double contact=valid && !branch.retract ?
						AstralFire::TipContact(actor,write(oldTip),write(tip),.035f,begin):-1;
					const auto shield=AstralFire::ShieldStop(caster,write(oldTip),write(tip),.035f,begin);
					if(shield<=1 && (contact<0 || shield<=contact)) {branch.retract=true;continue;}
					const double t=contact>=0 ? contact:1.;
					ArcPath::Spec stroke;
					stroke.from=root+(a_bolt.pos-root)*float(t);
					stroke.to=write(oldTip+(tip-oldTip)*t);
					stroke.material=mat;
					stroke.intensity=.45f+.4f*frac;
					if(write(oldTip).GetDistance(stroke.to)>.0001f) {
						const auto ray=WorldRay::CastFor(caster,write(oldTip),stroke.to);
						if(!ray.queried || (ray.hit && ray.point.GetDistance(stroke.to)>.001f)) {
							branch.retract=true;continue;
						}
					}
					if(AstralFire::ShieldStop(caster,stroke.from,stroke.to,0,0,begin+(1-begin)*t)<=1 ||
						!ArcPath::Filament(caster,stroke)) {branch.retract=true;continue;}
					if(!valid || contact<0 || branch.retract) continue;
					branch.retract=true;
					if(arcs>=cfg.ArcingBoltMaxArcsPerTick() || !SpendArc()) continue;
					const float accept=cfg.ArcingBoltActorAcceptQ()*(1.f+ArcPath::ActorConduct(actor));
					const float dQ=std::min({a_bolt.Q,a_bolt.Q*cfg.ArcingBoltTransferFraction(),accept});
					if(!Discharge(a_bolt,caster,actor,dQ,stroke.from,false)) continue;
					MakeImmune(a_bolt,branch.target,cfg.ArcingBoltHitCooldown());
					++arcs;
					if(a_bolt.Q>a_bolt.Qcap) {Overload(a_bolt,caster);return;}
					if(a_bolt.Q<=cfg.ArcingBoltMinQ()) {Expire(a_bolt);return;}
				}
			}

			if (a_bolt.age >= a_bolt.lifetime ||
				a_bolt.pos.z < a_bolt.spawnZ - PlanetContext::Range(13.0f)) {
				Expire(a_bolt);
			}
		}

		void ReleaseLoop(Bolt& a_bolt)
		{
			if (a_bolt.loop) {
				Audio::Release(a_bolt.loop);
				a_bolt.loop = 0;
			}
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.ArcingBoltEnabled()) {
			return false;
		}

		const std::uint32_t want = std::max(1u, a_projectiles);
		if (g_bolts.size() + g_pending.size() + want > cfg.ArcingBoltMaxLive()) {
			if (cfg.Verbose()) {
				REX::DEBUG("[ArcingBolt] {} bolt(s) live; cast refused.", g_bolts.size());
			}
			return false;
		}

		RE::NiPoint3 origin = a_caster->GetPosition();
		origin.z += cfg.ArcingBoltLaunchHeight();
		origin = Muzzle::From(a_caster, origin);
		const auto aim = AimFrom(a_caster, origin);

		const float formLife = cfg.FormLifeSeconds(a_spell);
		const float life = cfg.ArcingBoltMaxLifetime() > 0.0f ?
		                       std::min(cfg.ArcingBoltMaxLifetime(), formLife > 0.0f ? formLife : 1e9f) :
		                       formLife;

		// Extra emitters fan a little and split nothing: each is a full bolt,
		// so the cone overlap is what makes multi-cast chain harder.
		for (std::uint32_t i = 0; i < want; ++i) {
			Bolt bolt;
			bolt.id = g_nextId++;
			bolt.caster = a_caster->GetFormID();
			bolt.spell = a_spell->GetFormID();
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						bolt.payloads.push_back(payload->GetFormID());
					}
				}
			}
			bolt.pos = origin;
			bolt.dir = aim;
			if (want > 1) {
				const float spread = 0.05f * static_cast<float>(i) - 0.025f * static_cast<float>(want - 1);
				bolt.dir.x += spread * aim.y;
				bolt.dir.y -= spread * aim.x;
				if (bolt.dir.Unitize() <= 0.0f) {
					bolt.dir = aim;
				}
			}
			bolt.spawnZ = origin.z;
			bolt.speed = cfg.ArcingBoltSpeed();
			bolt.Q = cfg.ArcingBoltInitialQ();
			bolt.C = cfg.ArcingBoltCapacitance();
			bolt.Qcap = cfg.ArcingBoltQcap();
			bolt.lifetime = std::max(0.1f, life);
			bolt.seed = Hash(bolt.id, a_spell->GetFormID(), a_caster->GetFormID());
			bolt.loop = (i == 0) ? Audio::Play("lightning_loop", origin, true) : 0;
			if (a_caster->IsPlayerRef()) {
				g_playerBolt = bolt.id;
			}
			g_pending.push_back(std::move(bolt));
		}

		Construct::Spawn(a_caster, life);
		Audio::Play("lightning_spawn", origin, false);
		if (cfg.Verbose()) {
			REX::DEBUG("[ArcingBolt] fired {} bolt(s), Q={} / {}.", want, cfg.ArcingBoltInitialQ(), cfg.ArcingBoltQcap());
		}
		return true;
	}

	void Update(float a_seconds)
	{
		g_arcsThisFrame = 0;

		for (auto* cooldown : { &g_deviceCooldown, &g_sapCooldown, &g_nerveCooldown }) {
			for (auto it = cooldown->begin(); it != cooldown->end();) {
				it->second -= a_seconds;
				it = it->second <= 0.0f ? cooldown->erase(it) : std::next(it);
			}
		}

		for (auto& bolt : g_pending) {
			if (g_bolts.size() >= Config::Get().ArcingBoltMaxLive()) {
				ReleaseLoop(bolt);
				continue;
			}
			g_bolts.push_back(std::move(bolt));
		}
		g_pending.clear();

		for (auto it = g_bolts.begin(); it != g_bolts.end();) {
			TickBolt(*it, a_seconds);
			if (it->state != State::Projecting) {
				ReleaseLoop(*it);
				it = g_bolts.erase(it);
			} else {
				SpellArt::Show(it->visualTicket, SpellArt::Kind::Bolt, it->caster, it->pos, {0,1,0}, it->dir);
				++it;
			}
		}

		TickResidue(a_seconds);
	}

	std::size_t Count()
	{
		return g_bolts.size() + g_pending.size();
	}

	float PlayerChargeFraction()
	{
		for (auto it = g_bolts.rbegin(); it != g_bolts.rend(); ++it) {
			if (it->id == g_playerBolt) {
				return it->Q / std::max(0.01f, it->Qcap);
			}
		}
		return 0.0f;
	}

	float TotalResidue()
	{
		float total = 0.0f;
		for (const auto& r : g_residue) {
			total += r.q;
		}
		return total;
	}

	float HarvestResidue(const RE::NiPoint3& a_pos, float a_radius, float a_fraction)
	{
		const float radiusSq = a_radius * a_radius;
		const float take = std::clamp(a_fraction, 0.0f, 1.0f);
		float       got = 0.0f;
		for (auto& r : g_residue) {
			if (r.pos.GetSquaredDistance(a_pos) <= radiusSq) {
				const float q = r.q * take;
				r.q -= q;
				got += q;
			}
		}
		return got;
	}

	void Clear()
	{
		for (auto& bolt : g_bolts) {
			ReleaseLoop(bolt);
		}
		for (auto& bolt : g_pending) {
			ReleaseLoop(bolt);
		}
		g_bolts.clear();
		g_pending.clear();
		g_residue.clear();
		g_deviceCooldown.clear();
		g_sapCooldown.clear();
		g_nerveCooldown.clear();
		g_playerBolt = 0;
		g_arcsThisFrame = 0;
	}

	void Collapse()
	{
		// Live bolts ground out where they are; residue stays to be harvested.
		for (auto& bolt : g_bolts) {
			Expire(bolt);
			ReleaseLoop(bolt);
		}
		for (auto& bolt : g_pending) {
			ReleaseLoop(bolt);
		}
		g_bolts.clear();
		g_pending.clear();
	}
}
