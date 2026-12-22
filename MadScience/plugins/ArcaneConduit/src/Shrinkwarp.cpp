#include "Shrinkwarp.h"
#include "SpellForms.h"
#include "SpellCraft.h"
#include "WorldRay.h"
#include "MaterialCatalog.h"

#include "Audio.h"
#include "BurgeoningGrowth.h"
#include "Cloak.h"
#include "Config.h"
#include "Construct.h"
#include "DimRift.h"
#include "DualCast.h"
#include "Essence.h"
#include "HostOfChains.h"
#include "Input.h"
#include "MouthInput.h"
#include "Muzzle.h"
#include "Kinetics.h"
#include "Overheat.h"
#include "Shadowphase.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "Wildmagic.h"

#include "EmitQueue.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Shrinkwarp
{
	namespace
	{
		constexpr float kChest = 1.15f;  // metres

		enum class Mode : std::uint8_t
		{
			kTunnel,
			kShrink,
			kDash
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

		struct Tunnel
		{
			bool record{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Mode                       mode{ Mode::kTunnel };
			RE::NiPoint3               origin;
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			RE::NiPoint3               exit;
			float                      length{ 10.0f };  // metres
			float                      radius{ 1.2f };  // metres
			float                      speed{ 20.0f };  // m/s
			float                      shrink{ 0.35f };
			float                      projScale{ 0.50f };
			float                      momScale{ 0.60f };
			float                      remaining{ 6.0f };
			float                      elapsed{ 0.0f };
			float                      traveled{ 0.0f };
			float                      stored{ 0.0f };
			float                      originalScale{ 1.0f };
			float                      health0{ 0.0f };
			float                      fatten{ 1.0f };
			float                      burstCd{ 0.0f };
			float                      hostCd{ 0.0f };
			float                      potential{ 0.0f };
			std::uint32_t              material{ 0 };
			std::uint32_t              loopSound{ 0 };
			bool                       channel{ true };
			bool                       fused{ false };
			bool                       growth{ false };
			bool                       phase{ false };
			bool                       host{ false };
			bool                       chaos{ false };
			bool                       capacitor{ false };
			bool                       scaled{ false };
			bool                       dashed{ false };
			bool                       arrived{ false };
		};

		struct CapacitorAmp
		{
			RE::TESFormID caster{ 0 };
			float         size{ 1.0f };
			float         damage{ 1.0f };
			float         momentum{ 1.0f };
			float         life{ 0.0f };
		};

		std::vector<Tunnel>      g_live;
		std::vector<PendingHang> g_hangs;
		CapacitorAmp             g_amp;
		RE::NiPoint3             g_lastImpact;
		bool                     g_haveImpact{ false };
		float                    g_windowAge{ 0.0f };
		float                    g_windowWarp{ 0.0f };

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			auto ieq = [](char a, char b) {
				return (a | 32) == (b | 32);
			};
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool hit = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					if (!ieq(a_hay[i + j], a_needle[j])) {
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
			return Config::Get().ShrinkwarpEnabled();
		}

		[[nodiscard]] bool ChannelHeld()
		{
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		[[nodiscard]] RE::NiPoint3 Facing(RE::Actor* a_caster)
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

		[[nodiscard]] RE::NiPoint3 ChestOf(RE::Actor* a_caster)
		{
			auto pos = a_caster->GetPosition();
			pos.z += kChest;
			return pos;
		}

		[[nodiscard]] float HealthOf(RE::Actor* a_actor)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->health) {
				return 0.0f;
			}
			return a_actor->GetActorValue(*av->health);
		}

		[[nodiscard]] Mode ParseMode(std::string_view a_ini, std::string_view a_hint)
		{
			if (ContainsI(a_hint, "dash") || ContainsI(a_ini, "dash")) {
				return Mode::kDash;
			}
			if (ContainsI(a_hint, "shrink") || ContainsI(a_ini, "shrink")) {
				return Mode::kShrink;
			}
			return Mode::kTunnel;
		}

		[[nodiscard]] Tunnel* FindLive(RE::TESFormID a_caster)
		{
			for (auto& t : g_live) {
				if (t.caster == a_caster) {
					return &t;
				}
			}
			return nullptr;
		}

		[[nodiscard]] float DistPointSeg(
			const RE::NiPoint3& a_p,
			const RE::NiPoint3& a_a,
			const RE::NiPoint3& a_b)
		{
			const auto  span = a_b - a_a;
			const float lenSq = span.SqrLength();
			float       t = 0.0f;
			if (lenSq > 0.0001f) {
				t = std::clamp((a_p - a_a).Dot(span) / lenSq, 0.0f, 1.0f);
			}
			return a_p.GetDistance(a_a + span * t);
		}

		void TagPayloads(Tunnel& a_t, const std::vector<RE::SpellItem*>* a_payloads)
		{
			a_t.payloads.clear();
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (!payload) {
					continue;
				}
				a_t.payloads.push_back(payload->GetFormID());
				if (Targeting::IsBurgeoningGrowthSpell(payload)) {
					a_t.growth = true;
				}
				if (Shadowphase::SpellHasShadowphase(payload)) {
					a_t.phase = true;
				}
				if (Targeting::IsHostOfChainsSpell(payload)) {
					a_t.host = true;
				}
				if (Wildmagic::SpellHasWildmagic(payload)) {
					a_t.chaos = true;
				}
				if (Targeting::IsElectricChargeSpell(payload)) {
					a_t.capacitor = true;
				}
			}
		}

		void ApplyScale(RE::Actor* a_caster, Tunnel& a_t)
		{
			if (!a_caster || a_t.scaled) {
				return;
			}
			a_t.originalScale = a_caster->GetScale();
			if (a_t.originalScale <= 0.01f) {
				a_t.originalScale = 1.0f;
			}
			a_caster->SetScale(a_t.originalScale * a_t.shrink);
			a_t.scaled = true;
		}

		void RestoreScale(RE::Actor* a_caster, Tunnel& a_t)
		{
			if (!a_caster || !a_t.scaled) {
				a_t.scaled = false;
				return;
			}
			a_caster->SetScale(a_t.originalScale > 0.01f ? a_t.originalScale : 1.0f);
			a_t.scaled = false;
		}

		void StopLoop(Tunnel& a_t)
		{
			if (a_t.loopSound) {
				Audio::Release(a_t.loopSound);
				a_t.loopSound = 0;
			}
		}

		void StopMotion(RE::Actor* a_caster, Tunnel& a_t)
		{
			if (a_caster && a_t.dashed) {
				VmBridge::StopDash(a_caster);
				a_t.dashed = false;
			}
		}

		bool ReserveWarp(float a_metres)
		{
			const auto& cfg = Config::Get();
			const float cap = cfg.ShrinkwarpMaxWarpPerWindow();
			if (cap <= 0.015f) {
				return true;
			}
			if (g_windowWarp + a_metres > cap) {
				return false;
			}
			g_windowWarp += a_metres;
			return true;
		}

		void ExitBurst(RE::Actor* a_caster, Tunnel& a_t, bool a_force)
		{
			const auto& cfg = Config::Get();
			if (!a_caster) {
				return;
			}
			if (a_t.burstCd > 0.0f) {
				return;
			}
			const float roll = a_force ? 0.0f : (static_cast<float>(a_caster->GetFormID() % 1000) * 0.001f);
			if (!a_force && roll > cfg.ShrinkwarpExitBurstChance()) {
				return;
			}
			a_t.burstCd = cfg.ShrinkwarpBurstCooldown();
			const auto pos = a_caster->GetPosition();
			g_lastImpact = pos;
			g_haveImpact = true;
			if (!a_t.record) Triggers::ReportImpact();
			VisualFx::OverlayBurst(pos, a_t.material, 0.70f);
			Audio::Play("portal_snap", pos, false);
			const float radius = cfg.ShrinkwarpExitBurstRadius() * a_t.fatten;
			const float damage = std::min(
				cfg.ShrinkwarpExitBurstDamage() * a_t.fatten,
				cfg.ShrinkwarpMaxDamage());
			const auto hostiles = Targeting::HostilesInRange(a_caster, radius);
			for (auto* victim : hostiles) {
				if (!victim || victim->IsDead() || victim == a_caster) {
					continue;
				}
				if (damage > 0.0f) {
					Kinetics::ApplyDamage(victim, damage);
				}
			}
			if (!a_t.record) Construct::Dump(a_caster, pos, 0.0f, a_t.potential);
			a_t.potential = 0.0f;
		}

		void BankCapacitor(Tunnel& a_t)
		{
			if (!a_t.capacitor || a_t.stored <= 0.01f) {
				a_t.stored = 0.0f;
				return;
			}
			const auto& cfg = Config::Get();
			g_amp.caster = a_t.caster;
			g_amp.size = 1.0f + std::min(0.50f, a_t.stored * 0.02f);
			g_amp.damage = 1.0f + std::min(1.20f, a_t.stored * cfg.ShrinkwarpCapacitorDamage());
			g_amp.momentum = 1.0f + std::min(0.40f, a_t.stored * 0.015f);
			g_amp.life = 4.0f;
			a_t.stored = 0.0f;
		}

		void RefundEarly(RE::Actor* a_caster, const Tunnel& a_t)
		{
			if (!a_caster || a_t.length <= 0.11f) {
				return;
			}
			if (a_t.traveled > a_t.length * 0.10f || a_t.elapsed > 0.45f) {
				return;
			}
			const auto& cfg = Config::Get();
			const float dualE = a_t.fused ? cfg.ShrinkwarpDualCastEssence() : 1.0f;
			const float give = cfg.ShrinkwarpEssencePerSecond() * dualE * a_t.elapsed * 0.40f;
			if (give <= 0.05f) {
				return;
			}
            if(Mouth::Ship(a_caster)) Mouth::Refund(a_caster,give);
			else Essence::Set(a_caster, std::min(Essence::Max(), Essence::Get(a_caster) + give));
		}

		void EndTunnel(Tunnel& a_t, RE::Actor* a_caster, bool a_burst, bool a_interrupt)
		{
			StopLoop(a_t);
			StopMotion(a_caster, a_t);
			RestoreScale(a_caster, a_t);
			BankCapacitor(a_t);
			if (a_interrupt) {
				RefundEarly(a_caster, a_t);
			}
			if (a_caster) {
				ExitBurst(a_caster, a_t, a_burst);
			}
		}

		void LaunchAlong(RE::Actor* a_caster, Tunnel& a_t, const RE::NiPoint3& a_dest)
		{
			if (!a_caster) {
				return;
			}
			const auto  here = a_caster->GetPosition();
			const float span = here.GetDistance(a_dest);
			if (span < 0.11f) {  // metres
				a_t.arrived = true;
				StopMotion(a_caster, a_t);
				return;
			}
			if (!ReserveWarp(span)) {
				a_t.arrived = true;
				StopMotion(a_caster, a_t);
				if (Config::Get().Verbose()) {
					REX::DEBUG("[Shrinkwarp] warp window cap; corridor truncated.");
				}
				return;
			}
			if (VmBridge::DashCaster(a_caster, a_dest, a_t.speed)) {
				a_t.dashed = true;
			}
		}

		void HostAnchors(RE::Actor* a_caster, Tunnel& a_t, float a_dt)
		{
			if (!a_t.host || !a_caster) {
				return;
			}
			a_t.hostCd -= a_dt;
			if (a_t.hostCd > 0.0f) {
				return;
			}
			a_t.hostCd = 0.40f;
			HostOfChains::TryProc(a_caster->GetPosition(), "OnMagnetized");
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
		const auto tuning = SpellForms::TuningFor(a_spell, 'j');
		const bool record = tuning.projectileImpact && tuning.variant == "Shrinkwarp";
		if (record && !a_origin) return false;
		const auto mode = record ? Mode::kDash : ParseMode(cfg.ShrinkwarpMode(), a_hint);
		const bool  dump = a_origin != nullptr || ContainsI(a_hint, "OnImpact") ||
			ContainsI(a_hint, "OnBreak") || ContainsI(a_hint, "OnTimer") ||
			!(a_caster->IsPlayerRef() || Mouth::Ship(a_caster));
		const bool hold = cfg.ShrinkwarpHoldToChannel() && (a_caster->IsPlayerRef() || Mouth::Ship(a_caster)) && !dump;
		const bool fused = !record && (DualCast::FusionRequested() || ContainsI(a_hint, "dual"));

		if (hold && mode != Mode::kDash) {
			if (auto* live = FindLive(a_caster->GetFormID())) {
				live->spell = a_spell->GetFormID();
				live->fatten = fatten;
				TagPayloads(*live, a_payloads);
				return true;
			}
		}

		if (g_live.size() >= cfg.ShrinkwarpMaxLive()) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Shrinkwarp] {} tunnel(s) already live; cast refused.", g_live.size());
			}
			return false;
		}

		Tunnel t;
		t.caster = a_caster->GetFormID();
		t.record = record;
		t.spell = record ? 0u : a_spell->GetFormID();
		t.mode = dump && mode == Mode::kTunnel ? Mode::kDash : mode;
		t.fatten = fatten;
		t.origin = a_caster->GetPosition();
		t.dir = Facing(a_caster);
        if(Mouth::Ship(a_caster)){
            RE::NiPoint3 muzzle;
            if(!Muzzle::Mouth(a_caster,muzzle,t.dir)) return false;
        }
		if (t.dir.Unitize() <= 0.0f) {
			t.dir = RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
		}
		if (a_origin) {
			auto aim = *a_origin - t.origin;
			if (aim.Unitize() > 0.0f) {
				t.dir = aim;
			}
		}
		if (!record && (t.chaos || Wildmagic::Active() || ContainsI(a_hint, "chaos"))) {
			t.chaos = true;
			t.dir.x += ((static_cast<int>(a_caster->GetFormID()) % 7) - 3) * 0.04f;
			t.dir.y += ((static_cast<int>(a_spell->GetFormID()) % 5) - 2) * 0.04f;
			(void)t.dir.Unitize();
		}

		t.shrink = cfg.ShrinkwarpShrinkFactor();
		t.length = cfg.ShrinkwarpWarpLength() * fatten;
		t.radius = cfg.ShrinkwarpTunnelRadius() * fatten;
		t.speed = cfg.ShrinkwarpWarpSpeed() * fatten;
		t.projScale = cfg.ShrinkwarpProjectileScale();
		t.momScale = cfg.ShrinkwarpMomentumScale();
		t.remaining = cfg.ShrinkwarpChannelMax();
		t.channel = hold && t.mode != Mode::kDash;
		t.fused = fused;
		t.health0 = HealthOf(a_caster);
		TagPayloads(t, a_payloads);
		if (ContainsI(a_hint, "growth") || t.growth || BurgeoningGrowth::Count() > 0) {
			t.growth = true;
			t.length *= 1.25f;
			t.radius *= 1.20f;
			t.shrink = std::min(0.85f, t.shrink + 0.12f);
		}
		if (ContainsI(a_hint, "phase") || t.phase || Shadowphase::Live() || DimRift::Count() > 0) {
			t.phase = true;
		}
		if (ContainsI(a_hint, "capacitor") || t.capacitor) {
			t.capacitor = true;
		}
		if (Cloak::Count() > 0) {
			t.shrink = std::max(0.12f, t.shrink * 0.85f);
		}
		if (t.fused) {
			t.speed *= cfg.ShrinkwarpDualCastSpeed();
			t.projScale = std::min(1.0f, t.projScale * cfg.ShrinkwarpDualCastSpeed());
			t.momScale = std::min(1.15f, t.momScale * cfg.ShrinkwarpDualCastSpeed());
		}
		if (t.mode == Mode::kShrink) {
			t.length = 0.0f;
			t.speed = 0.0f;
		}
		if (record) {
			// Stop short of both the missile hit and obstructions on a curved shot.
			t.length = std::min(t.length * tuning.extent, t.origin.GetDistance(*a_origin) - .65f);
			if (!(t.length > .11f)) return false;
			const auto chest = ChestOf(a_caster);
			const auto wall = WorldRay::CastFor(a_caster, chest, chest + t.dir * t.length);
			if (wall.hit) t.length = std::min(t.length, wall.distance - .65f);
			if (!(t.length > .11f)) return false;
			t.speed *= tuning.secondary;
		}
		if (t.mode == Mode::kDash) {
			t.remaining = std::min(t.remaining, t.length / std::max(t.speed, 0.015f) + 0.35f);
			t.channel = false;
		}
		t.exit = t.origin + t.dir * t.length;
		t.potential = record ? 0.f : Construct::LastCost() * 0.20f * fatten;
		t.material = static_cast<std::uint32_t>(FLP::Emit::Material::Mist);

		if (record) t.material = FLP::Catalog::Lookup(SpellForms::TraitsFor(a_spell).impactMaterial).value_or(t.material);
		ApplyScale(a_caster, t);
		if (t.mode != Mode::kShrink && t.length > 0.11f) {
			LaunchAlong(a_caster, t, t.exit);
		}
		t.loopSound = Audio::Play("portal_loop", ChestOf(a_caster), true);
		Audio::Play("portal_open", ChestOf(a_caster), false);
		VisualFx::OverlayBurst(ChestOf(a_caster), t.material, 0.45f);
		if (!record) Construct::Spawn(a_caster, t.remaining);
		g_live.push_back(std::move(t));
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Shrinkwarp] '{}' mode={} shrink={:.2f} len={:.1f}m hold={}.",
				a_spell->GetFullName(),
				mode == Mode::kShrink ? "shrink" : (mode == Mode::kDash ? "dash" : "tunnel"),
				g_live.back().shrink,
				g_live.back().length,
				hold);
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
			if (!spell || !Targeting::IsShrinkwarpSpell(spell)) {
				continue;
			}
			PendingHang hang;
			hang.caster = a_caster->GetFormID();
			hang.spell = spell->GetFormID();
			hang.projectiles = std::max<std::uint32_t>(1, a_projectiles);
			hang.hint = a_hint.empty() ? std::string{ "OnImpact dash" } : std::string{ a_hint };
			if (DualCast::FusionRequested() && !ContainsI(hang.hint, "dual")) {
				hang.hint.append(" dual");
			}
			for (auto* extra : *a_payloads) {
				if (extra && extra != spell) {
					hang.extras.push_back(extra->GetFormID());
				}
			}
			g_hangs.push_back(std::move(hang));
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[Shrinkwarp] hung '{}' on the live delivery (trigger Fire at impact).",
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
		g_windowAge += a_seconds;
		const float window = Config::Get().ShrinkwarpWarpWindow();
		if (g_windowAge >= window) {
			g_windowAge = 0.0f;
			g_windowWarp = 0.0f;
		}
		if (g_amp.life > 0.0f) {
			g_amp.life -= a_seconds;
			if (g_amp.life <= 0.0f) {
				g_amp = {};
			}
		}
		for (auto& hang : g_hangs) {
			hang.life -= a_seconds;
		}
		std::erase_if(g_hangs, [](const PendingHang& a_h) { return a_h.life <= 0.0f; });

		const auto& cfg = Config::Get();
		for (auto it = g_live.begin(); it != g_live.end();) {
			auto* caster = it->caster ? RE::TESForm::LookupByID<RE::Actor>(it->caster) : nullptr;
			if (!caster) {
				StopLoop(*it);
				it = g_live.erase(it);
				continue;
			}

			it->elapsed += a_seconds;
			it->burstCd = std::max(0.0f, it->burstCd - a_seconds);
			const float dualE = it->fused ? cfg.ShrinkwarpDualCastEssence() : 1.0f;
			const float dualI = it->fused ? cfg.ShrinkwarpDualCastInstability() : 1.0f;
			const float tax = cfg.ShrinkwarpEssencePerSecond() * dualE * a_seconds;
			if (tax > 0.0f && !Essence::Spend(caster, tax)) {
				if (cfg.Verbose()) {
					REX::DEBUG("[Shrinkwarp] starved; collapsing.");
				}
				if (!it->record) Construct::Wound(cfg.ConstructTriggerStress());
				EndTunnel(*it, caster, false, true);
				it = g_live.erase(it);
				continue;
			}
			if (it->capacitor && tax > 0.0f) {
				it->stored += tax * 0.35f;
				it->potential += tax * 0.20f;
			}
			const float inst = cfg.ShrinkwarpInstabilityPerSecond() * dualI * a_seconds;
			if (inst > 0.0f && !Mouth::Ship(caster)) {
				(void)Overheat::Add(inst, 1.0f + cfg.ShrinkwarpInstabilityGain(), false);
			}
			const float o2 = cfg.ShrinkwarpOxygenCost() * a_seconds;
			if (o2 > 0.0f && !Mouth::Ship(caster)) {
				Essence::DrainOxygen(caster, o2);
			}

			const float health = HealthOf(caster);
			if (it->health0 > 1.0f &&
			    it->health0 - health >= cfg.ShrinkwarpHeavyDamage()) {
				if (cfg.Verbose()) {
					REX::DEBUG("[Shrinkwarp] heavy damage interrupt.");
				}
				EndTunnel(*it, caster, true, true);
				it = g_live.erase(it);
				continue;
			}

			const auto here = caster->GetPosition();
			if (it->mode != Mode::kShrink && !it->arrived) {
				it->traveled = it->origin.GetDistance(here);
				if (!it->phase && it->dashed && it->elapsed > 0.18f) {
					const float expected = it->speed * it->elapsed * 0.35f;
					if (it->traveled < expected * 0.12f && expected > 0.57f) {
						if (cfg.Verbose()) {
							REX::DEBUG("[Shrinkwarp] corridor blocked.");
						}
						EndTunnel(*it, caster, false, true);
						it = g_live.erase(it);
						continue;
					}
				}
				if (here.GetDistance(it->exit) < std::max(0.34f, it->radius * 0.35f)) {
					it->arrived = true;
					StopMotion(caster, *it);
					VisualFx::OverlayBurst(here, it->material, 0.35f);
					Audio::Play("portal_flux", here, false);
				} else if (it->channel) {
					auto steer = Facing(caster);
					if (steer.Unitize() > 0.0f) {
						float cap = cfg.ShrinkwarpSteer();
						if (it->chaos) {
							cap = std::min(0.45f, cap + 0.08f);
							steer.x += ((static_cast<int>(it->caster) % 5) - 2) * 0.03f;
							steer.z += ((static_cast<int>(it->spell) % 3) - 1) * 0.02f;
							(void)steer.Unitize();
						}
						it->dir = it->dir * (1.0f - cap) + steer * cap;
						(void)it->dir.Unitize();
						it->exit = it->origin + it->dir * it->length;
					}
				}
			}

			HostAnchors(caster, *it, a_seconds);
			if (it->loopSound) {
				Audio::Move(it->loopSound, ChestOf(caster));
			}
			if (std::fmod(it->elapsed, std::max(0.18f, cfg.ShrinkwarpTickInterval())) < a_seconds) {
				VisualFx::OverlayBurst(ChestOf(caster), it->material, 0.12f);
			}

			bool end = false;
			bool burst = false;
			if (it->channel) {
				const bool held = Mouth::Held(it->caster,ChannelHeld());
				if ((!held && it->elapsed >= cfg.ShrinkwarpMinDuration()) ||
				    it->elapsed >= it->remaining) {
					end = true;
					burst = held && it->arrived;
				}
			} else {
				it->remaining -= a_seconds;
				if (it->remaining <= 0.0f || it->arrived) {
					end = true;
					burst = it->mode == Mode::kDash;
				}
			}
			if (end) {
				EndTunnel(*it, caster, burst, false);
				it = g_live.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	bool Encloses(const RE::NiPoint3& a_pos)
	{
		for (const auto& t : g_live) {
			if (DistPointSeg(a_pos, t.origin, t.exit) <= t.radius) {
				return true;
			}
		}
		return false;
	}

	float TotalPotential()
	{
		float sum = 0.0f;
		for (const auto& t : g_live) {
			sum += t.potential + t.stored;
		}
		return sum;
	}

	float DrainPotential(float a_fraction)
	{
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& t : g_live) {
			const float slice = (t.potential + t.stored) * frac;
			taken += slice;
			t.potential *= (1.0f - frac);
			t.stored *= (1.0f - frac);
		}
		return taken;
	}

	float ExtraInstability()
	{
		if (g_live.empty()) {
			return 0.0f;
		}
		return std::max(0.0f, Config::Get().ShrinkwarpInstabilityGain()) *
			static_cast<float>(g_live.size());
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		const float gain = std::max(0.0f, Config::Get().ShrinkwarpInstabilityGain());
		if (gain <= 0.0f) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (Targeting::IsShrinkwarpSpell(spell)) {
				return gain;
			}
		}
		return 0.0f;
	}

	bool IsShrunk(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return false;
		}
		const auto id = a_actor->GetFormID();
		for (const auto& t : g_live) {
			if (t.caster == id && t.scaled) {
				return true;
			}
		}
		return false;
	}

	float OutgoingSizeFor(RE::TESFormID a_caster)
	{
		for (const auto& t : g_live) {
			if (t.caster == a_caster && t.scaled) {
				return t.projScale;
			}
		}
		return 1.0f;
	}

	float OutgoingDamageFor(RE::TESFormID a_caster)
	{
		return OutgoingSizeFor(a_caster);
	}

	float OutgoingMomentumFor(RE::TESFormID a_caster)
	{
		for (const auto& t : g_live) {
			if (t.caster == a_caster && t.scaled) {
				return t.momScale;
			}
		}
		return 1.0f;
	}

	float OutgoingSize()
	{
		if (auto* player = Essence::PlayerActor()) {
			return OutgoingSizeFor(player->GetFormID());
		}
		return 1.0f;
	}

	void ConsumeCapacitor(RE::TESFormID a_caster, float& a_size, float& a_damage, float& a_momentum)
	{
		if (!a_caster || g_amp.caster != a_caster || g_amp.life <= 0.0f) {
			return;
		}
		a_size *= g_amp.size;
		a_damage *= g_amp.damage;
		a_momentum *= g_amp.momentum;
		g_amp = {};
	}

	void Collapse()
	{
		for (auto& t : g_live) {
			auto* caster = t.caster ? RE::TESForm::LookupByID<RE::Actor>(t.caster) : nullptr;
			EndTunnel(t, caster, true, false);
		}
		g_live.clear();
		g_hangs.clear();
	}

	void Clear()
	{
		for (auto& t : g_live) {
			auto* caster = t.caster ? RE::TESForm::LookupByID<RE::Actor>(t.caster) : nullptr;
			StopLoop(t);
			StopMotion(caster, t);
			RestoreScale(caster, t);
		}
		g_live.clear();
		g_hangs.clear();
		g_haveImpact = false;
		g_windowAge = 0.0f;
		g_windowWarp = 0.0f;
		g_amp = {};
	}
}
