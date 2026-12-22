#include "Flora.h"
#include "FieldImpact.h"
#include "Util/FormLookup.h"
#include "SpellCraft.h"
#include "SpellForms.h"

#include "Audio.h"
#include "Config.h"
#include "Essence.h"
#include "Construct.h"
#include "Input.h"
#include "MouthInput.h"
#include "Muzzle.h"
#include "PlanetContext.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/B/BSContainer.h"
#include "RE/F/FormTypes.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ARC::Flora
{
	namespace
	{
		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Zone
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			float                      radius{ 0.0f };
			float                      remaining{ 0.0f };
			float                      sinceTick{ 0.0f };
			std::uint32_t              loopSound{ 0 };
			bool                       extract{ false };
			std::vector<Immune>        cool;
		};

		struct Beam
		{
			float maxLife{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			float                      range{ 0.0f };
			float                      radius{ 0.0f };
			float                      remaining{ 0.0f };
			float                      elapsed{ 0.0f };
			float                      sinceFire{ 0.0f };
			float                      sinceTick{ 0.0f };
			bool                       channel{ false };
			std::vector<Immune>        cool;
		};

		std::vector<Zone> g_zones;
		std::vector<Beam> g_beams;

		struct Closest
		{
			float distance{ 0.0f };
			float along{ 0.0f };
		};

		[[nodiscard]] Closest ClosestOnSegment(
			const RE::NiPoint3& a_point,
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_to)
		{
			const auto  span = a_to - a_from;
			const float lenSq = span.SqrLength();
			if (lenSq <= 0.0001f) {
				return { a_point.GetDistance(a_from), 0.0f };
			}
			const float t = std::clamp((a_point - a_from).Dot(span) / lenSq, 0.0f, 1.0f);
			return { a_point.GetDistance(a_from + (span * t)), t };
		}

		[[nodiscard]] RE::NiPoint3 Aim(RE::Actor* a_caster)
		{
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			RE::NiPoint3 dir{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			if (dir.Unitize() <= 0.0f) {
				return RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] bool IsFloraRef(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return false;
			}
			const auto base = a_ref->GetBaseObject();
			return base && base->GetFormType() == RE::FormType::kFLOR;
		}

		[[nodiscard]] bool Ready(std::vector<Immune>& a_cool, RE::TESFormID a_id)
		{
			return std::none_of(
				a_cool.begin(),
				a_cool.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void Mark(std::vector<Immune>& a_cool, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_cool) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_cool.push_back({ a_id, a_seconds });
		}

		void AgeCool(std::vector<Immune>& a_cool, float a_seconds)
		{
			for (auto& entry : a_cool) {
				entry.remaining -= a_seconds;
			}
			a_cool.erase(
				std::remove_if(
					a_cool.begin(),
					a_cool.end(),
					[](const Immune& a_entry) { return a_entry.remaining <= 0.0f; }),
				a_cool.end());
		}

		void CollectFlora(
			RE::TESObjectREFR*              a_anchor,
			const RE::NiPoint3&             a_origin,
			float                           a_radius,
			std::vector<RE::TESObjectREFR*>& a_out)
		{
			a_out.clear();
			if (!a_anchor || a_radius <= 0.0f) {
				return;
			}
			auto* cell = a_anchor->parentCell;
			if (!cell) {
				return;
			}
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_origin.x, a_origin.y, a_origin.z),
				a_radius,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (a_ref && IsFloraRef(a_ref.get())) {
						a_out.push_back(a_ref.get());
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			std::sort(a_out.begin(), a_out.end(), [&](RE::TESObjectREFR* a, RE::TESObjectREFR* b) {
				return a_origin.GetSquaredDistance(a->GetPosition()) <
				       a_origin.GetSquaredDistance(b->GetPosition());
			});
		}

		void CopyPayloads(
			std::vector<RE::TESFormID>&        a_dst,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads)
		{
			a_dst.clear();
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					a_dst.push_back(payload->GetFormID());
				}
			}
		}

		void ApplyPayloads(
			RE::Actor*                       a_caster,
			const std::vector<RE::TESFormID>& a_payloads,
			RE::Actor*                       a_victim)
		{
			if (!a_victim || a_victim->IsDead() || a_victim == a_caster) {
				return;
			}
			for (const auto id : a_payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void TouchFlora(
			RE::Actor*                       a_caster,
			RE::SpellItem*                   a_spell,
			RE::TESObjectREFR*               a_flora,
			bool                             a_regrow,
			std::vector<Immune>&             a_cool)
		{
			if (!a_flora) {
				return;
			}
			const auto id = a_flora->GetFormID();
			if (!Ready(a_cool, id)) {
				return;
			}
			if (a_spell) {
				(void)VmBridge::CastSpell(a_caster, a_spell, a_flora);
			}
			if (a_regrow) {
				(void)VmBridge::SetFloraHarvested(a_flora, false);
			}
			Mark(a_cool, id, Config::Get().FloraCooldown());
		}

		void TickZone(Zone& a_zone, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			auto*       spell = a_zone.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_zone.spell) : nullptr;

			std::vector<RE::TESObjectREFR*> flora;
			CollectFlora(a_caster, a_zone.pos, a_zone.radius, flora);

			const auto cap = cfg.FloraMaxPerTick();
			std::uint32_t n = 0;
			for (auto* plant : flora) {
				if (n >= cap) {
					break;
				}
				if (!Ready(a_zone.cool, plant->GetFormID())) {
					continue;
				}
				TouchFlora(a_caster, spell, plant, !a_zone.extract, a_zone.cool);
				++n;
			}

			const auto hostiles = Targeting::ActorsNearPoint(
				a_caster,
				a_zone.pos,
				a_zone.radius,
				cfg.FieldHurtsCaster() ? nullptr : a_caster);
			if (!hostiles.empty() && !a_zone.payloads.empty()) {
				Triggers::ReportImpact();
				for (auto* victim : hostiles) {
					ApplyPayloads(a_caster, a_zone.payloads, victim);
				}
			}

			if (cfg.Verbose() && n > 0) {
				REX::DEBUG(
					"[Flora] {} {} plant(s) in r={:.0f} ({} listed).",
					a_zone.extract ? "stripped" : "regrew",
					n,
					a_zone.radius,
					flora.size());
			}
		}

		void TickBeam(Beam& a_beam, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			auto origin = a_caster->GetPosition();
			auto dir = Aim(a_caster);
            if(Mouth::Ship(a_caster) && !Muzzle::Mouth(a_caster,origin,dir)) return;
			const auto  tip = origin + dir * a_beam.range;
			auto*       spell = a_beam.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_beam.spell) : nullptr;

			std::vector<RE::TESObjectREFR*> flora;
			CollectFlora(a_caster, origin, a_beam.range + a_beam.radius, flora);

			const auto cap = cfg.FloraMaxPerTick();
			std::uint32_t n = 0;
			for (auto* plant : flora) {
				if (n >= cap) {
					break;
				}
				const auto hit = ClosestOnSegment(plant->GetPosition(), origin, tip);
				if (hit.distance > a_beam.radius) {
					continue;
				}
				if (!Ready(a_beam.cool, plant->GetFormID())) {
					continue;
				}
				TouchFlora(a_caster, spell, plant, false, a_beam.cool);
				++n;
			}

			const auto hostiles = Targeting::HostilesInRange(
				a_caster,
				a_beam.range + a_beam.radius);
			if (!hostiles.empty() && !a_beam.payloads.empty()) {
				Triggers::ReportImpact();
				for (auto* victim : hostiles) {
					if (!victim) {
						continue;
					}
					const auto hit = ClosestOnSegment(victim->GetPosition(), origin, tip);
					if (hit.distance > a_beam.radius) {
						continue;
					}
					ApplyPayloads(a_caster, a_beam.payloads, victim);
				}
			}

			if (cfg.Verbose() && n > 0) {
				REX::DEBUG("[Flora] extracted {} plant(s) along beam.", n);
			}
		}

		[[nodiscard]] RE::NiPoint3 Placement(RE::Actor* a_caster)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				return target->GetPosition();
			}
			return a_caster->GetPosition();
		}

		[[nodiscard]] bool ChannelHeld()
		{
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		Beam* FindChannel(RE::TESFormID a_caster)
		{
			for (auto& beam : g_beams) {
				if (beam.channel && beam.caster == a_caster) {
					return &beam;
				}
			}
			return nullptr;
		}

		bool PlaceZone(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads,
			std::uint32_t                      a_projectiles,
			bool                               a_extract,
			const FieldDelivery::Impact* impact = nullptr)
		{
			const auto& cfg = Config::Get();
			if (g_zones.size() >= cfg.FloraMaxZones()) {
				auto& oldest = g_zones.front();
				Audio::Release(oldest.loopSound);
				g_zones.erase(g_zones.begin());
			}

			const float emitters = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
			const float scale = PlanetContext::FloraScale();

			Zone zone;
			zone.caster = a_caster->GetFormID();
			zone.spell = a_spell->GetFormID();
			zone.pos = impact ? impact->point : Placement(a_caster);
			const auto tune = impact ? impact->traits.tuning : SpellForms::TuningFor(a_spell, 'Z');
			zone.remaining = (a_extract ? cfg.FloraBeamDuration() : cfg.FloraFieldDuration()) * tune.secondary;
			const float radius = impact ? FromLegacyUnits(cfg.FloraFieldRadius()) : cfg.FloraFieldRadius();
			zone.radius = PlanetContext::Radius(radius * tune.extent * std::sqrt(emitters)) * scale;
			zone.extract = a_extract;
			CopyPayloads(zone.payloads, a_spell, a_payloads);

			TickZone(zone, a_caster);

			g_zones.push_back(std::move(zone));
			auto& live = g_zones.back();
			Audio::Play("field_open", live.pos, false);
			live.loopSound = Audio::Play("field_loop", live.pos, true);
			if (!impact) Construct::SpawnAt(a_caster, live.pos, live.remaining);

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Flora] {} field r={:.0f} for {:.1f}s scale={:.2f}.",
					a_extract ? "extract" : "regrow",
					live.radius,
					live.remaining,
					scale);
			}
			return true;
		}

		bool PlaceBeam(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads,
			std::uint32_t                      a_projectiles)
		{
			const auto& cfg = Config::Get();
			const bool  channel = cfg.FloraHoldToChannel() && (a_caster->IsPlayerRef() || Mouth::Ship(a_caster));
			const float emitters = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
			const float scale = PlanetContext::FloraScale();
			const float range = PlanetContext::Range(cfg.FloraBeamRange()) * scale;
			const float radius = cfg.FloraBeamRadius() * SpellForms::TuningFor(a_spell, 'Z').extent * std::sqrt(emitters);

			if (channel) {
				if (auto* live = FindChannel(a_caster->GetFormID())) {
					live->spell = a_spell->GetFormID();
					live->sinceFire = 0.0f;
					live->range = range;
					live->radius = radius;
					CopyPayloads(live->payloads, a_spell, a_payloads);
					return true;
				}
			}

			if (g_beams.size() >= cfg.FloraMaxZones()) {
				g_beams.erase(g_beams.begin());
			}

			Beam beam;
			beam.caster = a_caster->GetFormID();
			beam.spell = a_spell->GetFormID();
			beam.range = range;
			beam.radius = radius;
			beam.remaining = beam.maxLife = cfg.FloraBeamDuration() * SpellForms::TuningFor(a_spell, 'Z').secondary;
			beam.channel = channel;
			CopyPayloads(beam.payloads, a_spell, a_payloads);

			TickBeam(beam, a_caster);
			g_beams.push_back(std::move(beam));
			if (!channel) {
				Construct::Spawn(a_caster, cfg.FloraBeamDuration() * SpellForms::TuningFor(a_spell, 'Z').secondary);
			}
			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Flora] extract beam range={:.0f} r={:.0f}{} scale={:.2f}.",
					range,
					radius,
					channel ? " hold" : "",
					scale);
			}
			return true;
		}
	}

	void Init()
	{
		Input::Watch(Input::kMouseLeft);
		Input::Watch(Input::kGamepadRT);
	}

	bool ImpactAt(RE::Actor* caster, const FieldDelivery::Impact& impact, bool extract)
	{
		if (!caster || !Config::Get().FloraEnabled()) return false;
		// Tick only the native plant effect. Casting the aimed carrier here
		// would create more missiles with every plant and every tick.
		auto* effect = SpellForms::Get(extract ? "form:Veinlance" : "form:Harvestbloom", false);
		if (!effect) effect = SFCF::Forms::ByEditorID<RE::SpellItem>(
			extract ? "Arc_Spell_Veinlance" : "Arc_Spell_Harvestbloom");
		if (!effect || effect->GetDelivery() == RE::MagicSystem::Delivery::kAimed) return false;
		return PlaceZone(caster, effect, nullptr, 1, extract, &impact);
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
		if (!Config::Get().FloraEnabled()) {
			return false;
		}

		const bool extract = a_spell->HasKeywordString(Targeting::kExtractKeyword);
		if (extract) {
			return PlaceBeam(a_caster, a_spell, a_payloads, a_projectiles);
		}
		return PlaceZone(a_caster, a_spell, a_payloads, a_projectiles, false);
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		const float interval = std::max(0.05f, cfg.FloraTickInterval() / std::max(PlanetContext::FloraScale(), 0.55f));

		for (auto it = g_zones.begin(); it != g_zones.end();) {
			auto& zone = *it;
			zone.remaining -= a_seconds;
			if (zone.remaining <= 0.0f) {
				Audio::Release(zone.loopSound);
				it = g_zones.erase(it);
				continue;
			}
			auto* caster = zone.caster ? RE::TESForm::LookupByID<RE::Actor>(zone.caster) : nullptr;
			if (!caster) {
				Audio::Release(zone.loopSound);
				it = g_zones.erase(it);
				continue;
			}
			AgeCool(zone.cool, a_seconds);
			zone.sinceTick += a_seconds;
			if (zone.sinceTick >= interval) {
				zone.sinceTick -= interval;
				TickZone(zone, caster);
			}
			++it;
		}

		for (auto it = g_beams.begin(); it != g_beams.end();) {
			auto& beam = *it;
			if (beam.channel) {
				beam.elapsed += a_seconds;
				beam.sinceFire += a_seconds;
				const float maxLife = beam.maxLife;
				const bool  held = Mouth::Held(beam.caster,ChannelHeld());
				if ((!held && beam.elapsed >= cfg.FloraBeamMinDuration()) ||
				    (maxLife > 0.0f && beam.elapsed >= maxLife)) {
					it = g_beams.erase(it);
					continue;
				}
			} else {
				beam.remaining -= a_seconds;
				if (beam.remaining <= 0.0f) {
					it = g_beams.erase(it);
					continue;
				}
			}
			auto* caster = beam.caster ? RE::TESForm::LookupByID<RE::Actor>(beam.caster) : nullptr;
			if (!caster) {
				it = g_beams.erase(it);
				continue;
			}
			// A held channel costs essence per second like the other channel spells
			// (Conductor Stream, Wave beams); Flora had none ([ChargeMode] fChannelEssencePerSecond).
			if (beam.channel && (caster->IsPlayerRef() || Mouth::Ship(caster))) {
				const float tax = cfg.ChannelEssencePerSecond() * a_seconds;
				if (tax > 0.0f && !Essence::SpendSpell(caster, tax)) {
					it = g_beams.erase(it);
					continue;
				}
			}
			AgeCool(beam.cool, a_seconds);
			beam.sinceTick += a_seconds;
			if (beam.sinceTick >= interval) {
				beam.sinceTick = 0.0f;
				TickBeam(beam, caster);
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_zones.size() + g_beams.size();
	}

	void Collapse()
	{
		Clear();
	}

	void Clear()
	{
		for (auto& zone : g_zones) {
			Audio::Release(zone.loopSound);
		}
		g_zones.clear();
		g_beams.clear();
	}
}
