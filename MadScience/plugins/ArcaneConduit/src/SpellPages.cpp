#include "SpellPages.h"

#include "Audio.h"
#include "ClusterBomb.h"
#include "Conduit.h"
#include "Config.h"
#include "Construct.h"
#include "DevouringChaos.h"
#include "DualCast.h"
#include "Essence.h"
#include "Flight.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Storm.h"
#include "Groundburst.h"
#include "Shadowphase.h"
#include "CatchProjectile.h"
#include "ReflectEnergy.h"
#include "ShadowVortex.h"
#include "ElectricCharge.h"
#include "NeedleShower.h"
#include "MagneticTwister.h"
#include "Shrinkwarp.h"
#include "Hydra.h"
#include "Input.h"
#include "MagmaOrb.h"
#include "Overheat.h"
#include "Repair.h"
#include "Seeking.h"
#include "LobbingGrenade.h"
#include "Spirally.h"
#include "Twining.h"
#include "SpellGrid.h"
#include "Spells.h"
#include "Splitter.h"
#include "VisualFx.h"
#include "ConductorStream.h"
#include "Frostwall.h"
#include "Voltspike.h"
#include "ArcingBolt.h"
#include "Wave.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BSFixedString.h"
#include "RE/U/UI.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace ARC::SpellPages
{
	namespace
	{
		bool g_suppressFusion{ false };
		bool g_lockout{ false };
		bool g_speedOn{ false };
		bool g_didCriticalCollapse{ false };
		float g_cueAcc{ 0.0f };
		float g_blackout{ 0.0f };
		float g_swapAge{ 99.0f };
		std::chrono::steady_clock::time_point g_lastSwap{};
		bool g_haveSwap{ false };

		[[nodiscard]] bool BlockingMenu()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui) {
				return false;
			}
			static constexpr const char* kMenus[] = {
				"PauseMenu",
				"DialogueMenu",
				"ContainerMenu",
				"DataMenu",
				"LoadingMenu",
				"MessageBoxMenu",
				"WorkshopMenu",
				"MainMenu",
				"SpaceshipEditorMenu",
				"PhotoModeMenu"
			};
			for (const auto* name : kMenus) {
				if (ui->IsMenuOpen(RE::BSFixedString{ name })) {
					return true;
				}
			}
			return false;
		}

		void ChordDir(std::uint32_t a_mod, std::uint32_t a_code)
		{
			if (a_code == Input::kInvalid) {
				return;
			}
			Input::Watch(a_code);
			Input::Chord(a_mod, a_code);
		}

		[[nodiscard]] std::size_t BankOf(std::size_t a_page)
		{
			const auto& cfg = Config::Get();
			switch (a_page) {
			case 0:
				return cfg.PageBankOffense();
			case 1:
				return cfg.PageBankUtility();
			case 2:
				return cfg.PageBankChaos();
			default:
				return cfg.PageBankOffense();
			}
		}

		[[nodiscard]] int PageOfLive()
		{
			const auto live = DualCast::Live();
			const auto& cfg = Config::Get();
			if (live == cfg.PageBankOffense()) {
				return 0;
			}
			if (live == cfg.PageBankUtility()) {
				return 1;
			}
			if (live == cfg.PageBankChaos()) {
				return 2;
			}
			return -1;
		}

		[[nodiscard]] bool MidCast()
		{
			return Spells::TriggerBranch() || Spells::PendingCount() > 0 ||
				MagmaOrb::Count() > 0 || Flight::Count() > 0 || Wave::Count() > 0 ||
				ConductorStream::Count() > 0 || Voltspike::Count() > 0 || ArcingBolt::Count() > 0 ||
				Frostwall::Count() > 0 ||
				DevouringChaos::Armed() || GravityMatrix::Armed() || EnergyLeach::Armed() || Shadowphase::Armed() || Spirally::Armed() ||
				Twining::Armed() || CatchProjectile::Count() > 0 || ReflectEnergy::Count() > 0 || ShadowVortex::Count() > 0 ||
				ElectricCharge::Count() > 0 ||
				NeedleShower::Count() > 0 ||
				MagneticTwister::Count() > 0 ||
				Shrinkwarp::Count() > 0;
		}

		[[nodiscard]] RE::NiPoint3 PlayerPos()
		{
			if (auto* player = Essence::PlayerActor()) {
				return player->GetPosition();
			}
			return {};
		}

		void Cue(const char* a_event, float a_scale)
		{
			const auto pos = PlayerPos();
			Audio::Play(a_event, pos, false);
			VisualFx::OverlayBurst(pos, 24, a_scale);
		}

		void SetSpeedDebuff(bool a_on)
		{
			if (a_on == g_speedOn) {
				return;
			}
			auto* player = Essence::PlayerActor();
			auto* av = RE::ActorValue::GetSingleton();
			if (!player || !av || !av->speedMult) {
				g_speedOn = a_on;
				return;
			}
			const float target = a_on ? (100.0f * Config::Get().PageCriticalSpeed()) : 100.0f;
			player->SetActorValue(*av->speedMult, target);
			g_speedOn = a_on;
		}

		void EnterCritical(RE::Actor* a_player)
		{
			if (g_didCriticalCollapse) {
				return;
			}
			if (!Conduit::Equipped() || g_swapAge > 8.0f) {
				return;
			}
			g_didCriticalCollapse = true;
			g_lockout = true;
			g_blackout = Config::Get().PageBlackoutSeconds();
			SetSpeedDebuff(true);
			if (a_player) {
				Construct::CollapseWorld(a_player);
				Repair::Collapse();
			}
			Spells::ClearPending();
			Cue("rift_collapse", 1.35f);
			REX::INFO("[SpellPages] critical O2 — collapse and swap lockout.");
		}

		float ComputeSwapCost(bool a_address)
		{
			const auto& cfg = Config::Get();
			if (!cfg.PageOxygenTax()) {
				return 0.0f;
			}
			float cost = cfg.PageSwapO2();
			if (a_address && g_haveSwap) {
				const float dt = std::chrono::duration<float>(
					std::chrono::steady_clock::now() - g_lastSwap).count();
				if (dt < cfg.PageRapidWindow()) {
					cost += cfg.PageRapidSwapO2();
				}
			}
			if (MidCast()) {
				cost += cfg.PageMidCastSwapO2();
			}
			cost += cfg.PageInstabilitySwapO2() * Overheat::Fraction();
			cost += cfg.PageLoadSwapO2() * (1.0f - Essence::Percent(Essence::PlayerActor()));
			if (DevouringChaos::Armed()) {
				cost += cfg.PageChaosSwapO2();
			}
			if (GravityMatrix::Armed() || GravityMatrix::Encloses(PlayerPos())) {
				cost += cfg.PageGravityMatrixSwapO2();
			}
			if (EnergyLeach::Armed() || EnergyLeach::FieldCount() > 0) {
				cost += cfg.PageEnergyLeachSwapO2();
			}
			if (Storm::Count() > 0) {
				cost += cfg.PageEnergyLeachSwapO2();
			}
			if (Groundburst::Armed()) {
				cost += cfg.PageEnergyLeachSwapO2();
			}
			if (Shadowphase::Armed() || Shadowphase::Count() > 0) {
				cost += cfg.PageShadowphaseSwapO2() * Config::Get().ShadowphaseAetherCost();
			}
			if (Hydra::Active() || Hydra::Armed()) {
				cost += cfg.PageHydraSwapO2() * static_cast<float>(std::max(1u, Hydra::HeadCount()));
			}
			if (ClusterBomb::Active() || ClusterBomb::Armed()) {
				cost += cfg.PageClusterSwapO2();
			}
			if (Seeking::Active() || Seeking::Armed()) {
				cost += cfg.PageSeekingSwapO2();
			}
			if (LobbingGrenade::Active() || LobbingGrenade::Armed()) {
				cost += cfg.PageGrenadeSwapO2();
			}
			if (Spirally::Active() || Spirally::Armed()) {
				cost += cfg.PageSpirallySwapO2();
			}
			if (Twining::Active() || Twining::Armed()) {
				cost += cfg.PageTwiningSwapO2();
			}
			if (Splitter::Active() || Splitter::Armed()) {
				cost += cfg.PageSplitterSwapO2();
			}
			if (MagmaOrb::Count() > 0) {
				cost += cfg.PageMagmaSwapO2() *
					static_cast<float>(MagmaOrb::Count()) *
					(0.50f + Overheat::Fraction());
			}
			return std::clamp(cost, 0.0f, 0.20f);
		}

		bool AddressPage(std::size_t a_page, const char* a_name)
		{
			if (SwapLocked()) {
				g_suppressFusion = true;
				if (g_cueAcc <= 0.0f) {
					Cue("rift_warn", 0.70f);
					g_cueAcc = Config::Get().PageCueSeconds() * 0.45f;
				}
				return false;
			}

			const auto before = DualCast::Live();
			const auto now = DualCast::Address(BankOf(a_page));
			g_suppressFusion = true;
			if (now != before) {
				NotifySwap(true);
				REX::INFO(
					"[SpellPages] {} -> loadout {} (stored {}): {}",
					a_name,
					now + 1,
					DualCast::Stored() + 1,
					Grid::DescribeBank(now));
			}
			return true;
		}
	}

	void Init()
	{
		const auto& cfg = Config::Get();
		if (!cfg.SpellPagesEnabled()) {
			return;
		}

		Input::Watch(cfg.ModifierKey());
		Input::Watch(cfg.PageKeyUp());
		Input::Watch(cfg.PageKeyLeft());
		Input::Watch(cfg.PageKeyDown());
		Input::Watch(cfg.PageKeyRight());
		if (cfg.SuppressPageKeys()) {
			const auto mod = cfg.ModifierKey();
			ChordDir(mod, cfg.PageKeyUp());
			ChordDir(mod, cfg.PageKeyLeft());
			ChordDir(mod, cfg.PageKeyDown());
			ChordDir(mod, cfg.PageKeyRight());
		}
	}

	void Update(float a_seconds)
	{
		const auto& cfg = Config::Get();
		const bool  modifier = Input::Held(cfg.ModifierKey());
		if (!modifier) {
			g_suppressFusion = false;
		}

		if (g_blackout > 0.0f) {
			g_blackout = std::max(0.0f, g_blackout - a_seconds);
		}
		if (g_cueAcc > 0.0f) {
			g_cueAcc = std::max(0.0f, g_cueAcc - a_seconds);
		}
		g_swapAge = std::min(99.0f, g_swapAge + a_seconds);

		auto* player = Essence::PlayerActor();
		const float o2 = Essence::OxygenFraction(player);
		if (o2 <= cfg.PageCriticalO2()) {
			EnterCritical(player);
		} else {
			g_didCriticalCollapse = false;
			if (g_lockout && o2 >= cfg.PageLockoutRelease()) {
				g_lockout = false;
			}
			if (o2 > cfg.PageCriticalO2() || !Conduit::Equipped()) {
				SetSpeedDebuff(false);
			}
		}

		const auto band = Band();
		if (player && Conduit::Equipped() && cfg.PageOxygenTax() && g_cueAcc <= 0.0f &&
			g_swapAge < 12.0f) {
			if (band == Breath::Strained) {
				Cue("rift_warn", 0.45f);
				g_cueAcc = cfg.PageCueSeconds();
			} else if (band == Breath::Hypoxic) {
				Cue("rift_warn", 0.85f);
				g_cueAcc = cfg.PageCueSeconds() * 0.55f;
			} else if (band == Breath::Critical) {
				Cue("rift_warn", 1.10f);
				g_cueAcc = cfg.PageCueSeconds() * 0.35f;
			}
		}

		if (!cfg.SpellPagesEnabled() || !cfg.DualCastEnabled()) {
			return;
		}
		if (!Conduit::Equipped() || BlockingMenu()) {
			return;
		}
		if (!modifier) {
			return;
		}

		const float tap = cfg.TapSeconds();
		if (Input::ConsumeTap(cfg.PageKeyUp(), tap)) {
			AddressPage(0, "offense");
			return;
		}
		if (Input::ConsumeTap(cfg.PageKeyLeft(), tap)) {
			AddressPage(1, "utility");
			return;
		}
		if (Input::ConsumeTap(cfg.PageKeyRight(), tap)) {
			AddressPage(2, "chaos");
			return;
		}
		if (Input::ConsumeTap(cfg.PageKeyDown(), tap)) {
			const int here = PageOfLive();
			const std::size_t next = here < 0 ? 0 : (static_cast<std::size_t>(here) + 1) % 3;
			static constexpr const char* kNames[] = { "offense", "utility", "chaos" };
			AddressPage(next, kNames[next]);
		}
	}

	void Reset()
	{
		g_suppressFusion = false;
		g_lockout = false;
		g_didCriticalCollapse = false;
		g_cueAcc = 0.0f;
		g_blackout = 0.0f;
		g_haveSwap = false;
		g_swapAge = 99.0f;
		SetSpeedDebuff(false);
	}

	bool SuppressFusion()
	{
		return g_suppressFusion;
	}

	bool SwapLocked()
	{
		return g_lockout;
	}

	bool CastBlocked()
	{
		return g_blackout > 0.0f;
	}

	Breath Band()
	{
		const auto& cfg = Config::Get();
		const float o2 = Essence::OxygenFraction();
		if (o2 <= cfg.PageCriticalO2()) {
			return Breath::Critical;
		}
		if (o2 <= cfg.PageHypoxicO2()) {
			return Breath::Hypoxic;
		}
		if (o2 <= cfg.PageStrainedO2()) {
			return Breath::Strained;
		}
		return Breath::Optimal;
	}

	float ExtraInstability()
	{
		if (g_swapAge > 12.0f && !g_lockout) {
			return 0.0f;
		}
		const auto& cfg = Config::Get();
		switch (Band()) {
		case Breath::Strained:
			return cfg.PageStrainedInstability();
		case Breath::Hypoxic:
			return cfg.PageHypoxicInstability();
		case Breath::Critical:
			return cfg.PageCriticalInstability();
		default:
			return 0.0f;
		}
	}

	float ExtraCastDelay()
	{
		if (g_swapAge > 12.0f && !g_lockout) {
			return 0.0f;
		}
		const auto& cfg = Config::Get();
		switch (Band()) {
		case Breath::Strained:
			return cfg.PageStrainedDelay();
		case Breath::Hypoxic:
			return cfg.PageHypoxicDelay();
		case Breath::Critical:
			return cfg.PageHypoxicDelay() * 1.4f;
		default:
			return 0.0f;
		}
	}

	float EssenceMul()
	{
		if (g_swapAge > 12.0f && !g_lockout) {
			return 1.0f;
		}
		const auto& cfg = Config::Get();
		switch (Band()) {
		case Breath::Hypoxic:
			return cfg.PageHypoxicEssenceMul();
		case Breath::Critical:
			return cfg.PageCriticalEssenceMul();
		default:
			return 1.0f;
		}
	}

	void NotifySwap(bool a_address)
	{
		const float cost = ComputeSwapCost(a_address);
		g_lastSwap = std::chrono::steady_clock::now();
		g_haveSwap = true;
		g_swapAge = 0.0f;
		if (cost <= 0.0f) {
			return;
		}
		Essence::DrainOxygen(Essence::PlayerActor(), cost);
		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[SpellPages] O2 tax {:.2f}% (bar now {:.0f}%).",
				cost * 100.0f,
				Essence::OxygenFraction() * 100.0f);
		}
	}
}
