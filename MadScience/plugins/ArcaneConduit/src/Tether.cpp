#include "ChainUnits.h"
#include "ChainSpan.h"
#include "SpellArt.h"
#include "Tether.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "Motion.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCamera.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <string>

namespace ARC::Tether
{
	namespace
	{
		struct Link
		{
			RE::TESFormID id{ 0 };
			// An animated actor largely ignores Havok, so the first reel tick
			// ragdolls it. Once is enough; it stays limp while it flies.
			bool ragdolled{ false };
			// Which shaders are currently playing on this body, so each one is
			// stopped exactly once. A shader left playing on a body that
			// survives the chain never goes away on its own.
			bool hookedFx{ false };
			bool reelFx{ false };
			SpellArt::Ticket visualTicket{};
            ChainDynamics::Span cable{};
            float slack{};
		};

		std::vector<Link> g_links;
		float             g_life{ 0.0f };
		float             g_accum{ 0.0f };
		bool              g_reelHeld{ false };
		std::uint32_t     g_chains{ 1 };
		bool              g_selfTicking{ false };
		// Reeling is a state, not an event; the shader is played on the edge.
		bool g_wasReeling{ false };

		// Resolved once, on first use rather than at load, because the shaders
		// live in ArcaneConduit.esm and cannot be looked up before it is loaded.
		// A missing record disables the visual and says so once.
		[[nodiscard]] RE::TESFormID ShaderID(const std::string& a_editorID, bool& a_tried, RE::TESFormID& a_cache)
		{
			if (a_tried) {
				return a_cache;
			}
			a_tried = true;
			if (a_editorID.empty()) {
				return 0;
			}
			if (auto* form = SFCF::Forms::ByEditorID(a_editorID)) {
				a_cache = form->GetFormID();
			} else {
				REX::WARN("[Tether] effect shader '{}' not found; tether will be invisible.", a_editorID);
			}
			return a_cache;
		}

		[[nodiscard]] RE::TESFormID HookedShader()
		{
			static bool          tried = false;
			static RE::TESFormID id = 0;
			return ShaderID(Config::Get().HookedShader(), tried, id);
		}

		[[nodiscard]] RE::TESFormID ReelShader()
		{
			static bool          tried = false;
			static RE::TESFormID id = 0;
			return ShaderID(Config::Get().ReelShader(), tried, id);
		}

		// Shaders are played for the tether's remaining life rather than
		// indefinitely, so a body that somehow escapes bookkeeping -- a cell
		// change mid-reel, a save loaded while hooked -- stops glowing anyway.
		void PlayFx(RE::TESFormID a_shader, RE::Actor* a_actor, bool& a_flag, float a_duration)
		{
			if (a_flag || !a_shader || !a_actor || !Config::Get().TetherShaders()) {
				return;
			}
			a_flag = VmBridge::PlayShader(a_shader, a_actor, std::max(a_duration, 1.0f));
		}

		void StopFx(RE::TESFormID a_shader, RE::Actor* a_actor, bool& a_flag)
		{
			if (!a_flag) {
				return;
			}
			a_flag = false;
			if (a_shader && a_actor) {
				(void)VmBridge::StopShader(a_shader, a_actor);
			}
		}

		// Clears every shader on a link. Called when the link leaves the chain
		// for any reason, including the body dying under us.
		void ClearFx(Link& a_link)
		{
			SpellArt::Hide(a_link.visualTicket);
            if (!a_link.hookedFx && !a_link.reelFx) {
				return;
			}
			auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_link.id);
			StopFx(ReelShader(), actor, a_link.reelFx);
			StopFx(HookedShader(), actor, a_link.hookedFx);
		}

		[[nodiscard]] bool IronSights()
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) {
				return false;
			}
			// A null currentState would compare equal to an unpopulated slot, so
			// the check above is what keeps this from reading as "always aiming".
			return camera->QCameraEquals(RE::CameraState::kIronSights);
		}

		void Drop(const char* a_why)
		{
			if (g_links.empty()) {
				return;
			}
			if (Config::Get().Verbose()) {
				REX::DEBUG("[Tether] released {} link(s): {}.", g_links.size(), a_why);
			}
			Release();
		}

		// Removes links that died, unloaded, or were left behind.
		void Prune(RE::Actor* a_anchor,float dt)
		{
			const float configured = Config::Get().TetherBreakRange();
			const float breakRange = ChainUnits::metres(configured, configured);
			const auto  anchorPos = a_anchor->GetPosition();

			std::erase_if(g_links, [&](Link& a_link) {
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_link.id);
				if (!actor || actor->IsDead()) {
					// A dead or unloaded body cannot be un-shaded, but clearing
					// the flags keeps Release from trying again later.
					ClearFx(a_link);
					return true;
				}
				if (anchorPos.GetDistance(actor->GetPosition()) > breakRange) {
					ClearFx(a_link);
					return true;
				}
				auto at = actor->GetPosition();
				at.z += 0.95f;
				const auto origin=anchorPos+RE::NiPoint3{0,0,1.12f};
                if(!a_link.slack) a_link.slack=origin.GetDistance(at);
                if(actor->parentCell!=a_anchor->parentCell ||
                   !LiveProjectile::AdvanceSpan(a_link.cable,a_anchor,origin,at,dt,a_link.slack,0)) {
                    ClearFx(a_link);
                    return true;
                }
                SpellArt::Show(a_link.visualTicket, SpellArt::Kind::Hook, a_link.id, at, anchorPos - at);
				return false;
			});
		}

		// One winch pulse on every link.
		void Reel(RE::Actor* a_anchor, float a_step)
		{
			const auto& cfg = Config::Get();

			// Reeling is continuous work, so it is paid for continuously. An
			// empty reservoir snaps the chain rather than reeling for free.
			if (!Essence::Spend(a_anchor, cfg.ReelEssencePerSecond() * a_step)) {
				Drop("reservoir empty");
				return;
			}

			const auto anchorPos = a_anchor->GetPosition();

			for (auto& link : g_links) {
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(link.id);
				if (!actor) {
					continue;
				}

				const float distance = anchorPos.GetDistance(actor->GetPosition());
				// Stop short: a body pulled all the way to the anchor would
				// grind into the camera instead of landing at the player's feet.
				if (!link.cable.ready() || distance <= cfg.ReelStopRange()) {
					continue;
				}

				if (cfg.ReelRagdoll() && !link.ragdolled) {
					link.ragdolled = Motion::Limp(actor);
				}

				const auto yank = Kinetics::Solve(
					Kinetics::MassOf(actor),
					distance,
					cfg.ReelStiffness()*(1.f+.1f*link.cable.load),
					cfg.ReelMaxSpeed(),
					g_chains);
				if (yank.impulse <= 0.0f) {
					continue;
				}

				(void)Motion::Yank(actor, a_anchor, yank.impulse);
				Triggers::SampleTension(yank.speed);
				Construct::StoreEnergy(yank.energy);
				Construct::Wound(yank.energy * cfg.ConstructTensionStress());

				// The pull itself does no damage. What the body hits does, and
				// that is measured rather than assumed -- which is the whole
				// point of reeling something into a crowd.
				Kinetics::Track(actor, a_anchor);
			}
		}
	}

	void Attach(RE::Actor* a_caster, const std::vector<RE::Actor*>& a_links, std::uint32_t a_chains)
	{
		if (!Config::Get().TetherEnabled() || !a_caster || a_links.empty()) {
			return;
		}

		// Firing again re-hooks from scratch, so the previous chain's shaders
		// have to come off before the list is thrown away.
		Release();

		g_links.reserve(a_links.size());
		for (auto* actor : a_links) {
			if (actor) {
				g_links.push_back(Link{ actor->GetFormID() });
			}
		}

		g_chains = std::max<std::uint32_t>(1, a_chains);
		g_life = Config::Get().TetherDuration();
		g_accum = 0.0f;

		// Marks every hooked body for as long as the hook holds. This is the
		// only thing that tells the player which targets are on the chain.
		// Resolved from the link rather than a_links, which may have had nulls
		// in it and so no longer lines up index for index.
		for (auto& link : g_links) {
			PlayFx(
				HookedShader(),
				RE::TESForm::LookupByID<RE::Actor>(link.id),
				link.hookedFx,
				g_life);
		}

		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[Tether] {} link(s) on {} chain(s), attached for {:.1f}s. Aim to reel.",
				g_links.size(),
				g_chains,
				g_life);
		}

		Construct::Spawn(a_caster, Config::Get().TetherDuration());
	}

	void Update(float a_seconds)
	{
		if (g_links.empty() || a_seconds <= 0.0f) {
			return;
		}

		auto* anchor = Essence::PlayerActor();
		if (!anchor) {
			Release();
			return;
		}

		g_life -= a_seconds;
		if (g_life <= 0.0f) {
			Drop("hooks expired");
			return;
		}

		Prune(anchor,a_seconds);
		if (g_links.empty()) {
			return;
		}

		// The reel shader is played on the edge of the state, not per pulse: it
		// runs for as long as the winch is engaged and comes off the moment the
		// player stops aiming, which is what distinguishes "hooked" from
		// "being dragged".
		const bool reeling = Reeling();
		if (reeling != g_wasReeling) {
			g_wasReeling = reeling;
			for (auto& link : g_links) {
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(link.id);
				if (reeling) {
					PlayFx(ReelShader(), actor, link.reelFx, g_life);
				} else {
					StopFx(ReelShader(), actor, link.reelFx);
				}
			}
		}

		if (!reeling) {
			// Let go of the accumulator so releasing and re-aiming gives a
			// fresh pulse rather than an immediate one from stored time.
			g_accum = 0.0f;
			return;
		}

		g_accum += a_seconds;
		if (g_accum < Config::Get().ReelInterval()) {
			return;
		}

		const float step = g_accum;
		g_accum = 0.0f;
		Reel(anchor, step);
	}

	std::size_t Count()
	{
		return g_links.size();
	}

	std::uint32_t Chains()
	{
		return g_links.empty() ? 0 : g_chains;
	}

	bool Reeling()
	{
		if (g_links.empty()) {
			return false;
		}
		return g_reelHeld || (Config::Get().ReelOnIronSights() && IronSights());
	}

	void SetReelHeld(bool a_held)
	{
		g_reelHeld = a_held;
	}

	void Release()
	{
		// Shaders first: an effect shader plays until something stops it, so a
		// body that walks away from a dropped chain would glow indefinitely.
		for (auto& link : g_links) {
			ClearFx(link);
		}
		g_links.clear();
		g_life = 0.0f;
		g_accum = 0.0f;
		g_chains = 1;
		g_wasReeling = false;
	}

	void Collapse()
	{
		Release();
	}

	void SetSelfTicking(bool a_ticking)
	{
		g_selfTicking = a_ticking;
	}

	bool SelfTicking()
	{
		return g_selfTicking;
	}
}
