#include "ChargedRunes.h"
#include "ModifierImpact.h"

#include "ArcPath.h"
#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "Input.h"
#include "VmBridge.h"

#include "MaterialCatalog.h"

#include "Util/FormLookup.h"
#include "Util/Ini.h"

#include "RE/A/Actor.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::ChargedRunes
{
	namespace
	{
		int  g_depth{ 0 };
		int  g_runeDepth{ 0 };
		bool g_inited{ false };

		RE::TESFormID g_hazard{ 0 };
		RE::TESFormID g_nextSynthetic{ 0xC4000001 };

		enum class Discharge : std::uint8_t
		{
			kBurst,
			kShunt,
			kAnchor,
			kImprint
		};

		struct Rune
		{
			bool record{};
			std::uint32_t owner{};
			float radiusScale{1.f}, rateScale{1.f};
			RE::TESFormID id{ 0 };
			float         charge{ 0.0f };
			float         share{ 1.0f };
			RE::NiPoint3  pos{};
			std::uint32_t material{ 0 };
			Discharge      discharge{ Discharge::kBurst };
			bool          bursting{ false };
			// Anchor: the glyph stays planted and pulses its charge out.
			bool          anchored{ false };
			std::uint32_t pulsesLeft{ 0 };
			float         pulseWait{ 0.0f };
			float         pulseCharge{ 0.0f };
		};

		// Imprint: the glyph's charge is written onto the bodies it touched
		// and goes off on each of them a moment later, wherever they ran.
		struct Imprint
		{
			RE::TESFormID victim{ 0 };
			RE::TESFormID rune{ 0 };
			float         damage{ 0.0f };
			float         left{ 0.0f };
			std::uint32_t material{ 0 };
			std::uint32_t owner{};
		};
		std::vector<Imprint> g_imprints;

		constexpr std::uint32_t kAnchorPulses = 4;
		constexpr float         kAnchorEvery = 0.75f;  // s
		constexpr float         kImprintDelay = 1.5f;  // s
		constexpr float         kShuntMul = 1.6f;      // one body takes the whole glyph

		std::vector<Rune> g_runes;

		struct SplitPlan
		{
			std::size_t count;
			float fraction;
		};

		[[nodiscard]] constexpr SplitPlan PlanSplit(std::uint32_t a_requested, std::size_t a_live, std::size_t a_cap)
		{
			if (a_requested < 2) return { 0, 0.0f };
			const auto free = a_cap > a_live ? a_cap - a_live : 0;
			return { std::min<std::size_t>(a_requested, free), 1.0f / static_cast<float>(a_requested) };
		}
		static_assert(PlanSplit(4, 0, 8).count == 4 && PlanSplit(4, 0, 8).fraction == 0.25f);
		static_assert(PlanSplit(4, 7, 8).count == 1 && PlanSplit(4, 7, 8).fraction == 0.25f);
		static_assert(PlanSplit(4, 8, 8).count == 0 && PlanSplit(0, 0, 8).count == 0);

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().ChargedRunesEnabled();
		}

		[[nodiscard]] Discharge ParseDischarge(std::string_view a_raw)
		{
			std::string lower(a_raw);
			for (char& ch : lower) {
				ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			}
			if (lower == "shunt") {
				return Discharge::kShunt;
			}
			if (lower == "anchor") {
				return Discharge::kAnchor;
			}
			if (lower == "imprint") {
				return Discharge::kImprint;
			}
			return Discharge::kBurst;
		}

		[[nodiscard]] float ConductivityMul(std::uint32_t a_mat)
		{
			const auto& cfg = Config::Get();
			if (!a_mat) {
				return 1.0f;
			}
			const float cond = std::clamp(FLP::Catalog::Conductivity(a_mat), 0.0f, 1.0f);
			const float hi = std::max(1.0f, cfg.ChargedRunesConductivityChargeMul());
			return 1.0f + (cond * (hi - 1.0f));
		}

		[[nodiscard]] Rune* Find(RE::TESFormID a_id)
		{
			if (!a_id) {
				return nullptr;
			}
			for (auto& rune : g_runes) {
				if (rune.id == a_id) {
					return &rune;
				}
			}
			return nullptr;
		}

		void EvictOldest()
		{
			if (g_runes.empty()) {
				return;
			}
			const auto id = g_runes.front().id;
			const auto pos = g_runes.front().pos;
			g_runes.erase(g_runes.begin());
			if (Config::Get().Verbose()) {
				REX::DEBUG("[ChargedRunes] evicted {:08X} (uMaxLive).", id);
			}
			(void)pos;
		}

		constexpr float kChest = 1.1f;  // metres (was 80, a legacy-unit leftover)

		[[nodiscard]] RE::NiPoint3 ChestOf(RE::Actor* a_actor)
		{
			auto p = a_actor->GetPosition();
			p.z += kChest;
			return p;
		}

		[[nodiscard]] float HopRoll(RE::TESFormID a_id, std::uint32_t a_hop, float a_charge)
		{
			const std::uint32_t h =
				a_id ^ (a_hop * 2654435761u) ^ static_cast<std::uint32_t>(a_charge * 17.0f);
			return static_cast<float>(h & 0xFFFFu) / 65535.0f;
		}

		void Bolt(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to, std::uint32_t a_mat, float a_intensity, float a_inst,
			std::uint32_t a_seed)
		{
			ArcPath::Spec spec;
			spec.from = a_from;
			spec.to = a_to;
			spec.material = a_mat;
			spec.intensity = a_intensity;
			spec.instability = a_inst;
			spec.seed = a_seed;
			(void)ArcPath::DrawBolt(spec);
		}

		// Leftover hops past the radius (uChainCap / fChainChance). Returns nothing.
		void Hops(const Rune& a_rune, RE::Actor* a_caster, RE::NiPoint3 a_from, std::vector<std::uint32_t>& a_ignore,
			float a_damage, float a_charge, std::uint32_t a_mat, float a_inst, float a_radius, float a_intensity)
		{
			const auto& cfg = Config::Get();
			const auto  chainCap = std::max(1u, cfg.ChargedRunesChainCap());
			const float chainChance = cfg.ChargedRunesChainChance();
			for (std::uint32_t extra = 0; extra < chainCap; ++extra) {
				if (HopRoll(a_rune.id, extra, a_charge) > chainChance) {
					break;
				}
				auto* next = ArcPath::SelectTarget(a_caster, a_from, a_radius * ArcPath::HopMul(a_mat), a_caster, &a_ignore);
				if (!next) {
					break;
				}
				const float hopDmg = a_damage * 0.55f;
				Kinetics::ApplyDamage(next, hopDmg);
				MaterialFx::Wound(next, hopDmg, a_mat);
				Bolt(a_from, ChestOf(next), a_mat, a_intensity * 0.85f, a_inst, a_rune.id ^ next->GetFormID() ^ extra);
				Audio::Play("lightning_arc", next->GetPosition(), false);
				a_ignore.push_back(next->GetFormID());
				a_from = ChestOf(next);
			}
		}

		// Burst (and each Anchor pulse): every body in the radius, then hops.
		void Radial(const Rune& a_rune, const RE::NiPoint3& a_pos, RE::Actor* a_caster, float a_wound, float a_charge,
			std::uint32_t a_mat, float a_inst, float a_radius, bool a_hops)
		{
			const float                intensity = 0.65f + a_charge * 0.004f;
			std::vector<std::uint32_t> ignore;
			RE::NiPoint3               from = a_pos;
			for (auto* victim : Targeting::ActorsNearPoint(static_cast<RE::TESObjectREFR*>(a_caster), a_pos, a_radius, a_caster)) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				Kinetics::ApplyDamage(victim, a_wound);
				MaterialFx::Wound(victim, a_wound, a_mat);
				Bolt(a_pos, ChestOf(victim), a_mat, intensity, a_inst, a_rune.id ^ victim->GetFormID());
				ignore.push_back(victim->GetFormID());
				from = ChestOf(victim);
			}
			if (a_hops) {
				Hops(a_rune, a_caster, from, ignore, a_wound, a_charge, a_mat, a_inst, a_radius, intensity);
			}
		}

		// Shunt: the whole glyph into the nearest hostile (2x radius), one heavy
		// bolt, then the usual hops from that body.
		void Shunt(const Rune& a_rune, const RE::NiPoint3& a_pos, RE::Actor* a_caster, float a_wound, float a_charge,
			std::uint32_t a_mat, float a_inst, float a_radius)
		{
			auto* target = ArcPath::SelectTarget(a_caster, a_pos, a_radius * 2.0f, a_caster, nullptr);
			if (!target) {
				Radial(a_rune, a_pos, a_caster, a_wound, a_charge, a_mat, a_inst, a_radius, true);  // nothing to shunt into
				return;
			}
			const float hit = a_wound * kShuntMul;
			Kinetics::ApplyDamage(target, hit);
			MaterialFx::Wound(target, hit, a_mat);
			Kinetics::Track(target, a_caster);
			const float intensity = 0.9f + a_charge * 0.006f;
			Bolt(a_pos, ChestOf(target), a_mat, intensity, a_inst, a_rune.id ^ target->GetFormID());
			std::vector<std::uint32_t> ignore{ target->GetFormID() };
			Hops(a_rune, a_caster, ChestOf(target), ignore, a_wound, a_charge, a_mat, a_inst, a_radius, intensity);
		}

		// Imprint: every body in the radius carries a share that goes off later.
		void ImprintAll(const Rune& a_rune, const RE::NiPoint3& a_pos, RE::Actor* a_caster, float a_wound, std::uint32_t a_mat,
			float a_radius)
		{
			for (auto* victim : Targeting::ActorsNearPoint(static_cast<RE::TESObjectREFR*>(a_caster), a_pos, a_radius, a_caster)) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				std::erase_if(g_imprints, [&](const Imprint& i) { return i.victim == victim->GetFormID(); });
				g_imprints.push_back({ victim->GetFormID(), a_rune.id, a_wound * 1.4f, kImprintDelay, a_mat, a_rune.owner });
				VisualFx::OverlayBurst(ChestOf(victim), a_mat, 0.35f);
			}
		}

		void TickImprints(float a_dt)
		{
			for (auto it = g_imprints.begin(); it != g_imprints.end();) {
				it->left -= a_dt;
				auto* victim = RE::TESForm::LookupByID<RE::Actor>(it->victim);
				if (!victim || victim->IsDead()) {
					it = g_imprints.erase(it);
					continue;
				}
				if (it->left > 0.0f) {
					++it;
					continue;
				}
				const auto chest = ChestOf(victim);
				Kinetics::ApplyDamage(victim, it->damage);
				MaterialFx::Wound(victim, it->damage, it->material);
				if (auto* caster = it->owner ? RE::TESForm::LookupByID<RE::Actor>(it->owner) : Essence::PlayerActor()) {
					Kinetics::Track(victim, caster);
				}
				Bolt(chest + RE::NiPoint3{ 0.0f, 0.0f, 2.5f }, chest, it->material, 0.9f, Overheat::Fraction(), it->rune ^ it->victim);
				ArcPath::Flash(chest, it->material, 0.6f);
				Audio::Play("lightning_hit", chest, false);
				it = g_imprints.erase(it);
			}
		}

		void Burst(Rune& a_rune, const RE::NiPoint3& a_pos)
		{
			if (a_rune.bursting || a_rune.anchored) {
				return;
			}
			a_rune.bursting = true;
			a_rune.pos = a_pos;

			const auto& cfg = Config::Get();
			const float charge = std::max(0.0f, a_rune.charge);
			a_rune.charge = 0.0f;

			const float radius = std::max(0.5f, cfg.ChargedRunesBurstRadius()) * std::sqrt(a_rune.share) * a_rune.radiusScale;  // metres
			const float damage = (charge / 100.0f) * cfg.ChargedRunesBurstDamageScale();
			const std::uint32_t mat = a_rune.material ? a_rune.material : ArcPath::ActiveMaterial();
			const float inst = Overheat::Fraction();
			const float dmgMul = ArcPath::DamageMul(mat, inst);

			auto* caster = a_rune.owner ? RE::TESForm::LookupByID<RE::Actor>(a_rune.owner) : Essence::PlayerActor();
			if (!a_rune.record) {
				Triggers::RememberHit(a_pos);
				Triggers::ReportImpact();
			}
			MaterialFx::HitWorld(a_pos, mat, radius, charge);
			VisualFx::OverlayBurst(a_pos, mat, 0.55f + charge * 0.004f);
			ArcPath::Flash(a_pos, mat, 0.50f + charge * 0.004f);
			Audio::Play("lightning_hit", a_pos, false);

			// Full-size hazard is not replicated on micro-runes. Their smaller
			// discharge uses the scaled radial damage and ArcPath visual above.
			if (g_hazard && caster && a_rune.share >= 1.0f) {
				(void)VmBridge::PlaceHazardAt(g_hazard, caster, a_pos);
			}

			if (damage > 0.05f && caster) {
				switch (a_rune.discharge) {
				case Discharge::kShunt:
					Shunt(a_rune, a_pos, caster, damage * dmgMul, charge, mat, inst, radius);
					break;
				case Discharge::kAnchor:
					// First pulse now; the glyph stays planted for the rest.
					Radial(a_rune, a_pos, caster, damage * dmgMul / static_cast<float>(kAnchorPulses), charge, mat, inst, radius, false);
					a_rune.anchored = true;
					a_rune.pulsesLeft = kAnchorPulses - 1;
					a_rune.pulseWait = kAnchorEvery;
					a_rune.pulseCharge = charge;
					a_rune.bursting = false;
					a_rune.pos = a_pos;
					if (cfg.Verbose()) {
						REX::DEBUG("[ChargedRunes] Anchor {:08X} planted, {} pulses left.", a_rune.id, a_rune.pulsesLeft);
					}
					return;  // stays in g_runes
				case Discharge::kImprint:
					ImprintAll(a_rune, a_pos, caster, damage * dmgMul, mat, radius);
					break;
				case Discharge::kBurst:
				default:
					Radial(a_rune, a_pos, caster, damage * dmgMul, charge, mat, inst, radius, true);
					break;
				}
			}

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[ChargedRunes] {} {:08X} charge={:.1f} r={:.1f} dmg={:.1f}",
					a_rune.discharge == Discharge::kShunt ? "Shunt" : (a_rune.discharge == Discharge::kImprint ? "Imprint" : "Burst"),
					a_rune.id,
					charge,
					radius,
					damage);
			}

			const auto id = a_rune.id;
			std::erase_if(g_runes, [id](const Rune& r) { return r.id == id; });
		}
	}

	void Init()
	{
		g_inited = true;
		g_hazard = 0;
		if (auto* haz = SFCF::Forms::ByEditorID("Arc_Hazd_ChargedRunes")) {
			g_hazard = haz->GetFormID();
			if (Config::Get().Verbose()) {
				REX::DEBUG("[ChargedRunes] HAZD Arc_Hazd_ChargedRunes={:08X}", g_hazard);
			}
		} else if (Config::Get().Verbose()) {
			REX::DEBUG("[ChargedRunes] Arc_Hazd_ChargedRunes not resolved yet.");
		}
	}

	bool SpellHasRunes(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kChargedRunesKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasRunes(spell)) {
					_runes = true;
					break;
				}
			}
		}
		++g_depth;
		if (_runes) {
			++g_runeDepth;
		}
	}

	CastScope::~CastScope()
	{
		if (_runes && g_runeDepth > 0) {
			--g_runeDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_runeDepth > 0;
	}

	RE::TESFormID AllocId()
	{
		const auto id = g_nextSynthetic++;
		if (g_nextSynthetic < 0xC4000001 || g_nextSynthetic > 0xC4FFFFFF) {
			g_nextSynthetic = 0xC4000001;
		}
		return id;
	}

	bool Has(RE::TESFormID a_id)
	{
		return Find(a_id) != nullptr;
	}

	void Attach(RE::TESFormID a_id, const RE::NiPoint3& a_origin, float a_seedCharge)
	{
		if (!Enabled() || !a_id) {
			return;
		}
		if (Find(a_id)) {
			return;
		}

		const auto& cfg = Config::Get();
		while (g_runes.size() >= cfg.ChargedRunesMaxLive()) {
			EvictOldest();
		}

		Rune rune;
		rune.id = a_id;
		rune.pos = a_origin;
		rune.charge = std::clamp(a_seedCharge, 0.0f, cfg.ChargedRunesMaxCharge());
		rune.material = Construct::LastMaterial();
		rune.discharge = ParseDischarge(cfg.ChargedRunesDischargeType());
		g_runes.push_back(rune);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[ChargedRunes] Attach {:08X} seed={:.1f} mat={} live={}",
				a_id,
				rune.charge,
				rune.material,
				g_runes.size());
		}
	}

	void AttachRecord(std::uint32_t id, std::uint32_t owner, const FieldDelivery::Impact& hit)
	{
		Attach(id, hit.point, hit.traits.impactCost);
		if (auto* rune = Find(id); rune && !rune->anchored) {
			rune->record = true;
			rune->owner = owner;
			rune->material = hit.material;
			rune->radiusScale = hit.traits.tuning.extent;
			rune->rateScale = hit.traits.tuning.secondary;
		}
	}

	void SetPosition(RE::TESFormID a_id, const RE::NiPoint3& a_pos)
	{
		if (auto* rune = Find(a_id); rune && !rune->anchored) {
			rune->pos = a_pos;
		}
	}

	namespace
	{
		// [ChargedRunes] uDetonateKey (0 = off): a tap detonates every live
		// rune where it is now (the remote detonate). Read here, not in Config,
		// so an older ini without the key still loads.
		std::uint32_t DetonateKey()
		{
			static const std::uint32_t key = static_cast<std::uint32_t>(
				SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetUInt("ChargedRunes", "uDetonateKey", 0));
			return key;
		}

		void TickAnchors(float a_dt)
		{
			const auto& cfg = Config::Get();
			std::vector<RE::TESFormID> done;
			for (auto& rune : g_runes) {
				if (!rune.anchored) {
					continue;
				}
				rune.pulseWait -= a_dt;
				if (rune.pulseWait > 0.0f) {
					continue;
				}
				rune.pulseWait = kAnchorEvery;
				const std::uint32_t mat = rune.material ? rune.material : ArcPath::ActiveMaterial();
				const float inst = Overheat::Fraction();
				const float radius = std::max(0.5f, cfg.ChargedRunesBurstRadius()) * std::sqrt(rune.share) * rune.radiusScale;
				const float wound = (rune.pulseCharge / 100.0f) * cfg.ChargedRunesBurstDamageScale() *
				                    ArcPath::DamageMul(mat, inst) / static_cast<float>(kAnchorPulses);
				ArcPath::Flash(rune.pos, mat, 0.4f);
				VisualFx::OverlayBurst(rune.pos, mat, 0.35f);
				Audio::Play("lightning_arc", rune.pos, false);
				auto* caster = rune.owner ? RE::TESForm::LookupByID<RE::Actor>(rune.owner) : Essence::PlayerActor();
				if (caster && wound > 0.05f) {
					Radial(rune, rune.pos, caster, wound, rune.pulseCharge, mat, inst, radius, false);
				}
				if (rune.pulsesLeft <= 1) {
					done.push_back(rune.id);
				} else {
					--rune.pulsesLeft;
				}
			}
			for (const auto id : done) {
				std::erase_if(g_runes, [id](const Rune& r) { return r.id == id; });
			}
		}
	}

	void Update(float a_dt)
	{
		if (Enabled() && a_dt > 0.0f) {
			TickImprints(a_dt);
			if (const auto key = DetonateKey()) {
				static bool watching = false;
				if (!watching) {
					Input::Watch(key);
					watching = true;
				}
				if (Input::Live() && Input::ConsumeTap(key, 0.35f) && !g_runes.empty()) {
					std::vector<RE::TESFormID> ids;
					for (const auto& rune : g_runes) {
						if (!rune.anchored) {
							ids.push_back(rune.id);
						}
					}
					for (const auto id : ids) {
						RemoteDetonate(id);
					}
				}
			}
			TickAnchors(a_dt);
		}
		if (!Enabled() || a_dt <= 0.0f || g_runes.empty()) {
			return;
		}

		const auto& cfg = Config::Get();
		auto*       player = Essence::PlayerActor();
		float activeShares = 0.0f;
		for (const auto& rune : g_runes) {
			if (rune.anchored) continue;
			if (rune.owner && (!player || rune.owner != player->GetFormID())) {
				if (auto* owner = RE::TESForm::LookupByID<RE::Actor>(rune.owner))
					Essence::Drain(owner, cfg.ChargedRunesUpkeepPerSecond() * rune.share * a_dt);
			} else activeShares += rune.share;
		}
		const float upkeep = cfg.ChargedRunesUpkeepPerSecond() * activeShares * a_dt;
		if (upkeep > 0.0f && player) {
			Essence::Drain(player, upkeep);
		}

		const float failAt = cfg.ChargedRunesMaxCharge() *
			std::clamp(cfg.ChargedRunesAutoFailThreshold(), 0.5f, 1.2f);

		std::vector<RE::TESFormID> autofail;
		autofail.reserve(g_runes.size());

		for (auto& rune : g_runes) {
			if (rune.anchored) {
				continue;  // planted: pulses on its own clock, no more charging
			}
			if (auto* proj = RE::TESForm::LookupByID<RE::Projectile>(rune.id)) {
				rune.pos = proj->GetPosition();
			}

			const float rate = rune.rateScale * cfg.ChargedRunesChargeRate() * ConductivityMul(rune.material) * rune.share;
			rune.charge = std::min(cfg.ChargedRunesMaxCharge() * rune.share, rune.charge + rate * a_dt);
			if (rune.charge >= failAt * rune.share) {
				autofail.push_back(rune.id);
			}
		}

		for (const auto id : autofail) {
			if (auto* rune = Find(id)) {
				if (Config::Get().Verbose()) {
					REX::DEBUG("[ChargedRunes] AutoFail {:08X} at {:.1f}", id, rune->charge);
				}
				Burst(*rune, rune->pos);
			}
		}
	}

	void OnImpact(RE::TESFormID a_id, const RE::NiPoint3& a_pos)
	{
		if (auto* rune = Find(a_id)) {
			Burst(*rune, a_pos);
		}
	}

	void FeedStorm(const RE::NiPoint3& a_pos, float a_radius, float a_dt)
	{
		if (!Enabled() || a_dt <= 0.0f || a_radius <= 1.0f || g_runes.empty()) {
			return;
		}
		const auto& cfg = Config::Get();
		const float cap = std::max(1.0f, cfg.ChargedRunesMaxCharge());
		for (auto& rune : g_runes) {
			if (rune.anchored || rune.bursting) continue;
			const float dist = rune.pos.GetDistance(a_pos);
			if (dist > a_radius) {
				continue;
			}
			const float lin = std::clamp(1.0f - (dist / a_radius), 0.20f, 1.0f);
			const float extra = cfg.ChargedRunesChargeRate() * 2.40f *
				ConductivityMul(rune.material) * lin * a_dt * rune.share;
			rune.charge = std::min(cap * rune.share, rune.charge + extra);
		}
	}

	void RemoteDetonate(RE::TESFormID a_id)
	{
		// The uDetonateKey tap (Update) lands here for every live rune.
		if (auto* rune = Find(a_id); rune && !rune->anchored) {
			OnImpact(a_id, rune->pos);
		}
	}

	std::vector<RE::TESFormID> OnSplit(RE::TESFormID a_parent, std::uint32_t a_count, const RE::NiPoint3& a_pos)
	{
		auto* parent = Find(a_parent);
		if (!Enabled() || !parent || parent->anchored || parent->bursting || a_count < 2) return {};
		Rune child = *parent;
		Discard(a_parent);
		const auto plan = PlanSplit(a_count, g_runes.size(), Config::Get().ChargedRunesMaxLive());
		child.charge *= plan.fraction;
		child.share *= plan.fraction;
		child.pos = a_pos;
		const auto count = plan.count;
		std::vector<RE::TESFormID> ids;
		ids.reserve(count);
		for (std::size_t i = 0; i < count; ++i) {
			child.id = AllocId();
			g_runes.push_back(child);
			ids.push_back(child.id);
		}
		if (Config::Get().Verbose()) {
			REX::DEBUG("[ChargedRunes] split {:08X} into {}/{} micro-runes; charge {:.3f} each, share {:.3f}",
				a_parent, count, a_count, child.charge, child.share);
		}
		return ids;
	}

	void Discard(RE::TESFormID a_id)
	{
		if (a_id) std::erase_if(g_runes, [a_id](const Rune& r) { return r.id == a_id && !r.anchored && !r.bursting; });
	}

	void OnPulse(RE::TESFormID a_id, const RE::NiPoint3& a_pos)
	{
		auto* rune = Find(a_id);
		if (!rune || rune->anchored || rune->bursting) {
			return;
		}
		rune->pos = a_pos;
		const auto& cfg = Config::Get();
		const float cap = std::max(1.0f, cfg.ChargedRunesMaxCharge());
		const float bump = cfg.ChargedRunesChargeRate() * 0.35f * ConductivityMul(rune->material) * rune->share;
		rune->charge = std::min(cap * rune->share, rune->charge + bump);
	}

	void Clear()
	{
		g_runes.clear();
		g_imprints.clear();
		g_depth = 0;
		g_runeDepth = 0;
	}

	std::size_t Count()
	{
		return g_runes.size();
	}

	float ChargeNorm()
	{
		if (g_runes.empty()) {
			return 0.0f;
		}
		const float cap = std::max(1.0f, Config::Get().ChargedRunesMaxCharge());
		float hottest = 0.0f;
		for (const auto& rune : g_runes) {
			hottest = std::max(hottest, rune.charge);
		}
		return std::clamp(hottest / cap, 0.0f, 1.0f);
	}
}
