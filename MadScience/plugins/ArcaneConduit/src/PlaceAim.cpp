#include "PlaceAim.h"

#include "Behaviour.h"
#include "ChargeMode.h"
#include "Conduit.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "VisualFx.h"
#include "WorldRay.h"

#include "EmitQueue.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/E/ExtraDataList.h"
#include "RE/T/TESBoundObject.h"

#include "REX/LOG.h"

#include <cmath>
#include <format>
#include <string>

namespace ARC::PlaceAim
{
	namespace
	{
		bool         g_aiming{ false };
		bool         g_valid{ false };
		bool         g_confirming{ false };
		RE::NiPoint3 g_point{};
		float        g_age{ 0.0f };
		float        g_sinceMarker{ 0.0f };

		void RestorePaidCell(RE::Actor* a_player)
		{
			auto* ammo = SFCF::Forms::ByEditorID<RE::TESBoundObject>(Config::Get().EssenceAmmo());
			if (a_player && ammo) {
				a_player->AddObjectToContainer(ammo, RE::BSTSmartPointer<RE::ExtraDataList>{}, 1, nullptr,
					RE::ITEM_TRANSFER_REASON::kNone);
			}
		}

		// Aim origin and direction the same way WorldRay::AimPoint picks them.
		[[nodiscard]] bool AimRay(RE::Actor* a_player, RE::NiPoint3& a_origin, RE::NiPoint3& a_dir)
		{
			if (!a_player) {
				return false;
			}
			if (FLP::Emit::AimLook(a_player, a_origin, a_dir) && a_dir.Unitize() > 0.0f) {
				return true;
			}
			const float yaw = a_player->GetAngleZ();
			const float pitch = a_player->GetAngleX();
			const float flat = std::cos(pitch);
			a_dir = RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			a_origin = a_player->GetPosition();
			a_origin.z += 1.6f;
			return a_dir.Unitize() > 0.0f;
		}

		// The marker sits on the floor: the aimed surface (or the point at full range when
		// nothing is in reach), then straight down to the first floor below it.
		void Track(RE::Actor* a_player)
		{
			const float  range = Config::Get().PlaceAimRange();
			RE::NiPoint3 target;
			if (!WorldRay::AimPoint(a_player, range, target)) {
				RE::NiPoint3 origin;
				RE::NiPoint3 dir;
				if (!AimRay(a_player, origin, dir)) {
					return;
				}
				target = origin + dir * range;
			}
			const RE::NiPoint3 top{ target.x, target.y, target.z + 0.3f };
			const RE::NiPoint3 bottom{ target.x, target.y, target.z - 50.0f };
			const auto floor = WorldRay::Cast(top, bottom);
			if (floor.hit) {
				g_point = floor.point;
				g_valid = true;
			}
		}
	}

	bool Aiming()
	{
		return g_aiming;
	}

	void RefundCell(RE::Actor* a_player)
	{
		RestorePaidCell(a_player);
	}

	void Cancel(const char* a_why)
	{
		if (g_aiming) {
			REX::INFO("[PlaceAim] marker cancelled ({}).", a_why);
		}
		g_aiming = false;
		g_valid = false;
		g_confirming = false;
	}

	void Update(float a_seconds)
	{
		if (!g_aiming) {
			return;
		}
		const auto& cfg = Config::Get();
		if (!cfg.PlaceAimEnabled()) {
			Cancel("disabled");
			return;
		}
		if (!Conduit::Equipped()) {
			Cancel("Conduit put away");
			return;
		}
		if (ChargeMode::CurrentKind() != static_cast<int>(Behaviour::Kind::Place)) {
			Cancel("docked spell is not a place spell");
			return;
		}
		g_age += a_seconds;
		if (g_age > cfg.PlaceAimTimeout()) {
			Cancel("timed out");
			return;
		}
		Track(Essence::PlayerActor());
		g_sinceMarker += a_seconds;
		if (g_valid && g_sinceMarker >= cfg.PlaceAimMarkerInterval()) {
			g_sinceMarker = 0.0f;
			RE::NiPoint3 at = g_point;
			at.z += 0.05f;
			VisualFx::OverlayBurst(at, Construct::LastMaterial(), cfg.PlaceAimMarkerScale());
		}
	}

	bool OnPull(RE::Actor* a_player)
	{
		const auto& cfg = Config::Get();
		if (!cfg.PlaceAimEnabled() || ChargeMode::CurrentKind() != static_cast<int>(Behaviour::Kind::Place)) {
			Cancel("not a place spell");
			return false;
		}
		if (!g_aiming) {
			g_aiming = true;
			g_valid = false;
			g_age = 0.0f;
			g_sinceMarker = cfg.PlaceAimMarkerInterval();
			Track(a_player);
			RefundCell(a_player);
			REX::INFO("[PlaceAim] marker up{}; pull again to cast there.",
				g_valid ? std::format(" at ({:.2f}, {:.2f}, {:.2f})", g_point.x, g_point.y, g_point.z) : std::string(" (no surface in range yet)"));
			return true;
		}
		// Second pull: cast at the marker.
		Track(a_player);
		g_confirming = g_valid;
		REX::INFO("[PlaceAim] casting {}.",
			g_valid ? std::format("at the marker ({:.2f}, {:.2f}, {:.2f})", g_point.x, g_point.y, g_point.z) : std::string("without a marker point (nothing in range)"));
		return false;
	}

	void AfterCast(bool a_cast)
	{
		if (!g_aiming) {
			return;
		}
		g_aiming = false;
		g_valid = false;
		g_confirming = false;
		if (!a_cast) {
			REX::INFO("[PlaceAim] the cast was refused; marker cleared.");
		}
	}

	bool TakePoint(RE::NiPoint3& a_out)
	{
        if(mouthPoint){a_out=*mouthPoint;return true;}
		if (!g_confirming) {
			return false;
		}
		static int logged = 0;
		if (logged < 40) {
			++logged;
			REX::INFO("[PlaceAim] marker point taken for placement ({:.2f}, {:.2f}, {:.2f}).", g_point.x, g_point.y, g_point.z);
		}
		a_out = g_point;
		return true;
	}
}
