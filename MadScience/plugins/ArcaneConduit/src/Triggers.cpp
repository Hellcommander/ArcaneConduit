#include "Triggers.h"
#include "WeaponRunes.h"
#include "Arc7Motion.h"
#include "Arc7Shots.h"
#include "LiveProjectile.h"
#include "RE/T/TESObjectWEAP.h"
#include "Conduit.h"

#include "ChargeMode.h"
#include "Input.h"
#include "ConduitVisuals.h"
#include "PlaceAim.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "HostOfChains.h"
#include "ShadowVortex.h"
#include "ElectricCharge.h"
#include "NeedleShower.h"
#include "MagneticTwister.h"
#include "Shrinkwarp.h"
#include "Overheat.h"
#include "Spells.h"
#include "Targeting.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSContainer.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <unordered_set>

namespace ARC::Triggers
{
	namespace
	{
		std::uint32_t                  g_frame{ 0 };
		std::uint32_t                  g_impactFrame{ 0 };
		std::uint32_t                  g_damagedFrame{ 0 };
		std::uint32_t                  g_killFrame{ 0 };
		std::uint32_t                  g_brokenFrame{ 0 };
		float                          g_peakTension{ 0.0f };
		float                          g_peakSpeed{ 0.0f };
		float                          g_peakMass{ 0.0f };
		float                          g_peakPotential{ 0.0f };
		float                          g_lastHealth{ 0.0f };
		bool                           g_healthSampled{ false };
		bool                           g_deferredPull{ false };
		float                          g_cancelWindow{ 0.f };
		std::int32_t                   g_lastAmmo{ -1 };
		std::unordered_set<RE::TESFormID> g_alive;
		bool                              g_gunFired{ false };
		RE::NiPoint3                      g_lastHit{};
		bool                              g_haveHit{ false };

		[[nodiscard]] RE::TESForm* ConduitWeapon()
		{
			return SFCF::Forms::ByEditorID(Config::Get().ConduitWeapon());
		}

		[[nodiscard]] RE::TESForm* EssenceAmmo()
		{
			return SFCF::Forms::ByEditorID(Config::Get().EssenceAmmo());
		}

		[[nodiscard]] bool HoldsConduit(RE::Actor* a_actor)
		{
			auto* weapon = ConduitWeapon();
			if (!a_actor || !weapon) {
				return false;
			}

			bool held = false;
			const auto id = weapon->GetFormID();
			a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
				if (a_item.object && a_item.object->GetFormID() == id && a_item.IsEquipped()) {
					held = true;
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return held;
		}

		[[nodiscard]] std::int32_t AmmoCount(RE::Actor* a_actor)
		{
			auto* ammo = EssenceAmmo();
			if (!a_actor || !ammo) {
				return 0;
			}

			std::int32_t count = 0;
			const auto   id = ammo->GetFormID();
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object || a_item.object->GetFormID() != id) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				for (const auto& stack : a_item.stacks) {
					count += static_cast<std::int32_t>(stack.count);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return count;
		}

		[[nodiscard]] float HealthOf(RE::Actor* a_actor)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->health) {
				return 0.0f;
			}
			return a_actor->GetActorValue(*av->health);
		}

		void Raise(TriggerKind a_kind, std::uint32_t& a_once)
		{
			if (a_once == g_frame) {
				return;
			}
			a_once = g_frame;
			Spells::Notify(a_kind);
			Construct::Wound(Config::Get().ConstructTriggerStress());
		}

		void PollFire(RE::Actor* a_player, float seconds)
		{
			const bool reload = Input::ConsumeReload();
			if (!Conduit::Equipped(a_player)) {
            WeaponRunes::ClearShots();
				if (g_deferredPull) PlaceAim::RefundCell(a_player);
				g_deferredPull = false;
				g_cancelWindow = 0.f;
				ChargeMode::CancelPull();
				g_lastAmmo = AmmoCount(a_player);
				return;
			}

			const auto ammo = AmmoCount(a_player);
			{
				// 2026-12-15 diagnostic: Conduit rounds fire but no trigger pull reaches
				// Spells::Cast on the 23:10 build. Log every fuse-cell change with the
				// state that decides whether it counts as a pull.
				static bool s_held = false;
				const bool  heldNow = Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
				if (ammo != g_lastAmmo || heldNow != s_held) {
					REX::INFO("[Triggers] pull state: cells {} -> {}, trigger {}, gathering {}, pending {}, reload {}, blocked {}, cancel {:.2f}, deferred {}",
						g_lastAmmo, ammo, heldNow, ChargeMode::Gathering(), ChargeMode::PendingPull(), reload,
						Input::AttackBlocked(), g_cancelWindow, g_deferredPull);
					s_held = heldNow;
				}
			}
			// A charge may be paid on press or on release. Return only observed
			// debits, never an estimated cost or a cell for the placement marker.
			const bool spent = g_lastAmmo >= 0 && ammo < g_lastAmmo;
			if (reload) {
				const bool pending = ChargeMode::PendingPull() || g_deferredPull || g_cancelWindow > 0.f;
				if (g_deferredPull) PlaceAim::RefundCell(a_player);
				g_deferredPull = false;
				g_cancelWindow = pending ? Config::Get().ChargeReleaseWindow() : 0.f;
				Input::CancelAttack();
				ChargeMode::CancelPull();
				PlaceAim::Cancel("reload");
				ConduitVisuals::CancelCast();
			}
			const bool blocked = Input::AttackBlocked();
			if (g_cancelWindow > 0.f && !blocked &&
				(Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT))) g_cancelWindow = 0.f;
			if (reload || blocked || g_cancelWindow > 0.f) {
            WeaponRunes::ClearShots();
			if (spent) {
					PlaceAim::RefundCell(a_player);
					g_cancelWindow = 0.f;
				}
				if (!blocked && seconds > 0.f) g_cancelWindow -= seconds;
				g_lastAmmo = AmmoCount(a_player);
				return;
			}
			if (g_lastAmmo < 0) {
            WeaponRunes::ClearShots();
			g_lastAmmo = ammo;
				return;
			}

			// The engine spends a charge when the Conduit fires. Catching that
			// drop here is the trigger pull -- same frame as the shot, no VM.
			// Some instance variants report the shot on press. Keep exactly one
			// paid pull until release. The normal engine release needs no extra event.
			// Attribute confirmed native off-hand debits before the right hand's
        // charge/placement path. A successful shot never mutates the editor grid.
        while (ammo < g_lastAmmo) {
            auto* left = WeaponRunes::TakePaidLeft();
            if (!left) break;
            --g_lastAmmo;
            WeaponRunes::LeftScope scope(left);
            g_gunFired = true;
            (void)Spells::Cast();
            Essence::RebateEnergyCell(a_player);
        }
        // Discard unmatched native observations (e.g. a cell count changed back).
        WeaponRunes::ClearShots();
        auto* rightWeapon=WeaponRunes::Weapon(false);
        if (ammo < g_lastAmmo && (!WeaponRunes::IsCaster(rightWeapon) || rightWeapon->HasKeywordString("ma_ARC7"))) {
            g_lastAmmo = AmmoCount(a_player);
            return;
        }
        if (ammo < g_lastAmmo && ChargeMode::Gathering()) {
				if (g_deferredPull) PlaceAim::RefundCell(a_player);
				g_deferredPull = true;
				g_lastAmmo = AmmoCount(a_player);
				return;
			}
			if (ammo < g_lastAmmo || (g_deferredPull && !ChargeMode::Gathering())) {
				if (g_deferredPull && ammo < g_lastAmmo) PlaceAim::RefundCell(a_player);
				g_deferredPull = false;
				g_gunFired = true;
				if (PlaceAim::OnPull(a_player)) {
					// Only raised the aim marker; the cell was refunded.
					g_lastAmmo = AmmoCount(a_player);
					return;
				}
				ChargeMode::LatchShot();
				const bool cast = Spells::Cast();
				// Sling recoil is issued only by a confirmed missile.
				ChargeMode::EndShot();
				ChargeMode::AfterCast(cast);
				PlaceAim::AfterCast(cast);
				Essence::RebateEnergyCell(a_player);
				g_lastAmmo = AmmoCount(a_player);
				return;
			}

			g_lastAmmo = AmmoCount(a_player);
		}

		void PollDamaged(RE::Actor* a_player)
		{
			const float health = HealthOf(a_player);
			if (!g_healthSampled) {
				g_lastHealth = health;
				g_healthSampled = true;
				return;
			}

			const float drop = g_lastHealth - health;
			g_lastHealth = health;
			if (drop <= 0.05f || Overheat::Searing()) {
				return;
			}
			Raise(TriggerKind::kOnDamaged, g_damagedFrame);
		}

		void PollKills(RE::Actor* a_player)
		{
			const auto living = Targeting::HostilesInRange(a_player, Config::Get().HostileRange());
			std::unordered_set<RE::TESFormID> now;
			now.reserve(living.size());
			for (auto* actor : living) {
				if (actor) {
					now.insert(actor->GetFormID());
				}
			}

			for (const auto id : g_alive) {
				if (now.contains(id)) {
					continue;
				}
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
				if (actor && actor->IsDead()) {
					Raise(TriggerKind::kOnKill, g_killFrame);
					Hydra::NotifyKill(a_player, actor);
					ClusterBomb::NotifyKill(a_player, actor);
					DevouringChaos::NotifyKill(a_player, actor);
					GravityMatrix::NotifyKill(a_player, actor);
					GravityMatrix::NotifyKill(a_player, actor);
					break;
				}
			}
			g_alive = std::move(now);
		}
	}

	void Install()
	{
		g_frame = 1;
		g_impactFrame = 0;
		g_damagedFrame = 0;
		g_killFrame = 0;
		g_brokenFrame = 0;
		g_peakTension = 0.0f;
		g_peakSpeed = 0.0f;
		g_peakMass = 0.0f;
		g_peakPotential = 0.0f;
		g_healthSampled = false;
		g_deferredPull = false;
		g_cancelWindow = 0.f;
		ChargeMode::CancelPull();
		g_lastAmmo = -1;
		g_gunFired = false;
		g_haveHit = false;
		g_alive.clear();
		REX::INFO("[Triggers] spellgun trigger pull and trigger runes are native.");
	}

	void BeginFrame()
	{
		++g_frame;
		if (g_frame == 0) {
			g_frame = 1;
		}
		g_peakTension = 0.0f;
		g_peakSpeed = 0.0f;
		g_peakMass = 0.0f;
		g_peakPotential = 0.0f;
		g_gunFired = false;
	}

	void Update(float seconds)
	{
		auto* player = Essence::PlayerActor();
		if (!player) {
			return;
		}
		// Papyrus still owns the trigger pull and OnHit/OnKill when the SFSE
		// frame tick is missing. Running both would double every cast.
		if (!Spells::SelfTicking()) {
			return;
		}
        for (unsigned hand=0; hand<2; ++hand) {
            auto ids=Arc7::Take(hand!=0);
            if (ids.empty()) continue;
            auto* weapon=WeaponRunes::Weapon(hand!=0);
            if (!weapon || !weapon->HasKeywordString("ma_ARC7")) continue;
            auto fire=[&] {
                // The missile init ticket already started both visual clocks.
                // A bare sling fires its bomb alone. An assigned hand grid is optional.
                if (WeaponRunes::Profile()) (void)Spells::Cast();
            };
            for (auto [id,gun]:ids) {
                if(gun && weapon->GetFormID()!=gun)continue;
                Arc7::Scope round(id);
                if (hand) { WeaponRunes::LeftScope left(weapon); fire(); }
                else fire();
                // Compile first so even rapid alternating shots use their own layers.
                LiveProjectile::ReleaseFilaments(player,id,hand!=0);
            }
        }
		PollFire(player, seconds);
		PollDamaged(player);
		PollKills(player);
	}

	void ReportImpact()
	{
		Raise(TriggerKind::kImpact, g_impactFrame);
	}

	void RememberHit(const RE::NiPoint3& a_pos)
	{
		g_lastHit = a_pos;
		g_haveHit = true;
		HostOfChains::TryProc(a_pos, "OnImpact");
		ShadowVortex::TryProc(a_pos, "OnImpact");
		ElectricCharge::TryProc(a_pos, "OnImpact");
		NeedleShower::TryProc(a_pos, "OnImpact");
		MagneticTwister::TryProc(a_pos, "OnImpact");
		Shrinkwarp::TryProc(a_pos, "OnImpact");
	}

	bool LastHit(RE::NiPoint3& a_out)
	{
		if (!g_haveHit) {
			return false;
		}
		a_out = g_lastHit;
		return true;
	}

	void SampleTension(float a_speed)
	{
		if (a_speed > g_peakTension) {
			g_peakTension = a_speed;
		}
	}

	float PeakTension()
	{
		return g_peakTension;
	}

	void SampleSpeed(float a_speed)
	{
		if (a_speed > g_peakSpeed) {
			g_peakSpeed = a_speed;
		}
	}

	float PeakSpeed()
	{
		return g_peakSpeed;
	}

	void SampleMass(float a_mass)
	{
		if (a_mass > g_peakMass) {
			g_peakMass = a_mass;
		}
	}

	float PeakMass()
	{
		return g_peakMass;
	}

	void SamplePotential(float a_energy)
	{
		if (a_energy > g_peakPotential) {
			g_peakPotential = a_energy;
		}
	}

	float PeakPotential()
	{
		return g_peakPotential;
	}

	void ReportBroken()
	{
		Raise(TriggerKind::kOnBroken, g_brokenFrame);
		if (g_haveHit) {
			HostOfChains::TryProc(g_lastHit, "OnBreak");
			ShadowVortex::TryProc(g_lastHit, "OnBreak");
			ElectricCharge::TryProc(g_lastHit, "OnBreak");
			NeedleShower::TryProc(g_lastHit, "OnBreak");
			MagneticTwister::TryProc(g_lastHit, "OnBreak");
			Shrinkwarp::TryProc(g_lastHit, "OnBreak");
		}
	}

	bool GunFiredThisFrame()
	{
		return g_gunFired;
	}

	void Clear()
	{
        Arc7::ClearPending();
        WeaponRunes::ClearShots();
		g_healthSampled = false;
		g_deferredPull = false;
		g_cancelWindow = 0.f;
		ChargeMode::CancelPull();
		g_lastAmmo = -1;
		g_alive.clear();
		g_peakTension = 0.0f;
		g_peakSpeed = 0.0f;
		g_peakMass = 0.0f;
		g_peakPotential = 0.0f;
		g_gunFired = false;
		g_haveHit = false;
	}
}
