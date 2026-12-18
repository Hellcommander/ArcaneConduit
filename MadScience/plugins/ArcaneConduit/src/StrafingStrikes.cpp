#include "StrafingStrikes.h"

#include "Audio.h"
#include "Config.h"
#include "FrameBudget.h"
#include "Input.h"
#include "VisualFx.h"

#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "SFSE/InputMap.h"

#include <algorithm>
#include <cstdint>

namespace ARC::StrafingStrikes
{
	namespace
	{
		HasFn         g_hasFn{ nullptr };
		FireFn        g_fire{ nullptr };
		bool          g_has{ false };
		bool          g_watched{ false };
		RE::TESFormID g_shipId{ 0 };
		float         g_timer{ 0.0f };

		constexpr std::uint32_t kKeyA = 0x1E;
		constexpr std::uint32_t kKeyD = 0x20;

		[[nodiscard]] RE::TESObjectREFR* PlayerShip()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			return player ? player->GetSpaceship() : nullptr;
		}

		void WatchKeys()
		{
			if (g_watched) {
				return;
			}
			g_watched = true;
			Input::Watch(kKeyA);
			Input::Watch(kKeyD);
			Input::Watch(SFSE::InputMap::kGamepadButtonOffset_DPAD_LEFT);
			Input::Watch(SFSE::InputMap::kGamepadButtonOffset_DPAD_RIGHT);
		}

		[[nodiscard]] bool Strafing()
		{
			if (!Input::Live()) {
				return false;
			}
			return Input::Held(kKeyA) || Input::Held(kKeyD) ||
				Input::Held(SFSE::InputMap::kGamepadButtonOffset_DPAD_LEFT) ||
				Input::Held(SFSE::InputMap::kGamepadButtonOffset_DPAD_RIGHT);
		}

		[[nodiscard]] bool InSpace(RE::TESObjectREFR* a_ship)
		{
			if (!a_ship || !a_ship->IsInSpace(true)) {
				return false;
			}
			if (auto* cell = a_ship->parentCell; cell && cell->IsInterior()) {
				return false;
			}
			return true;
		}
	}

	void SetHas(HasFn a_fn)
	{
		g_hasFn = a_fn;
	}

	void SetFire(FireFn a_fn)
	{
		g_fire = a_fn;
	}

	bool Equipped() noexcept
	{
		return g_has;
	}

	bool BlocksManual(RE::TESObjectREFR* a_ship)
	{
		return g_has && a_ship && a_ship->GetFormID() == g_shipId;
	}

	Knobs Settings()
	{
		const auto& cfg = Config::Get();
		Knobs       k{};
		k.added = cfg.StrafingStrikesAdded();
		k.cap = cfg.StrafingStrikesMaxProjectiles();
		k.broadside = cfg.StrafingStrikesBroadside();
		k.spread = cfg.StrafingStrikesSpread();
		k.rofAuto = cfg.StrafingStrikesRofAuto();
		k.rofCharged = cfg.StrafingStrikesRofCharged();
		k.autoPeriod = cfg.StrafingStrikesAutoPeriod();
		k.chargedPeriod = cfg.StrafingStrikesChargedPeriod();
		k.range = cfg.StrafingStrikesRange();
		return k;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		const auto& cfg = Config::Get();
		auto*       ship = PlayerShip();
		g_has = cfg.StrafingStrikesEnabled() && ship && g_hasFn && g_hasFn(ship);
		g_shipId = (g_has && ship) ? ship->GetFormID() : 0;
		if (!g_has || !ship || !InSpace(ship)) {
			g_timer = 0.0f;
			return;
		}

		WatchKeys();
		if (!Strafing()) {
			g_timer = 0.0f;
			return;
		}

		g_timer += a_seconds;
		if (!g_fire || g_timer < 0.12f) {
			return;
		}
		const float wait = g_fire(ship);
		if (wait <= 0.0f) {
			g_timer = (std::min)(g_timer, 0.20f);
			return;
		}
		g_timer = (std::max)(0.0f, g_timer - wait);
		if (!FrameBudget::SkipCosmetic()) {
			VisualFx::OverlayBurst(ship->GetPosition(), 7u, 0.28f);
			Audio::Play("biometal_pulse", ship->GetPosition(), false);
		}
	}

	void Clear()
	{
		g_has = false;
		g_shipId = 0;
		g_timer = 0.0f;
	}
}
