#include "GameRefs.h"

#include <algorithm>
#include <cctype>
#include <limits>

#include "Util/RefrSidecar.h"

#include "RE/A/Actor.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/M/MissileProjectile.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/P/Projectile.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

namespace EI::GameRefs
{
	namespace
	{
		// BSPointerHandle has no public constructor from a raw handle value, but
		// it is a single BSUntypedPointerHandle member, so the two are layout
		// compatible. Kept in one place so the cast is auditable.
		[[nodiscard]] RE::BSPointerHandle<RE::TESObjectREFR> WrapHandle(std::uint32_t a_raw)
		{
			RE::BSPointerHandle<RE::TESObjectREFR> handle{};
			static_assert(sizeof(handle) == sizeof(RE::BSUntypedPointerHandle<>));
			reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle) = RE::BSUntypedPointerHandle<>{ a_raw };
			return handle;
		}

		[[nodiscard]] std::string ToLower(std::string a_value)
		{
			std::ranges::transform(a_value, a_value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_value;
		}
	}

	RE::Actor* GetPlayerActor()
	{
		return RE::PlayerCharacter::GetSingleton();
	}

	RE::TESObjectREFR* GetPlayerShip()
	{
		auto* player = GetPlayerActor();
		return player ? player->GetSpaceship() : nullptr;
	}

	RE::TESObjectREFR* ResolveHandle(const std::uint32_t a_handle)
	{
		if (a_handle == 0) {
			return nullptr;
		}
		return RE::BSPointerHandleManagerInterface<RE::TESObjectREFR>::GetSmartPointer(WrapHandle(a_handle)).get();
	}

	RE::TESObjectREFR* ResolveFormID(const std::uint32_t a_formID)
	{
		return SFCF::RefrSidecar::Lookup(a_formID);
	}

	RE::MissileProjectile* AsMissile(RE::TESObjectREFR* a_ref)
	{
		return a_ref ? a_ref->As<RE::MissileProjectile>() : nullptr;
	}

	RE::TESObjectREFR* ShipOf(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return nullptr;
		}
		if (auto* ship = a_ref->GetSpaceship()) {
			return ship;
		}
		return a_ref;
	}

	bool IsHostileTo(RE::TESObjectREFR* a_shooter, RE::Actor* a_player)
	{
		if (!a_shooter || !a_player) {
			return false;
		}
		if (auto* actor = a_shooter->As<RE::Actor>()) {
			return actor->IsHostileToActor(a_player);
		}
		if (auto* pilot = a_shooter->GetSpaceshipPilot()) {
			return pilot->IsHostileToActor(a_player);
		}
		// An unmanned launcher with no resolvable pilot cannot be proven hostile.
		// Treating it as friendly keeps us from intercepting the player's own fire.
		return false;
	}

	bool BaseEditorIDMatches(RE::Projectile* a_projectile, const std::vector<std::string>& a_lowerKeywords)
	{
		if (a_lowerKeywords.empty()) {
			return true;
		}
		if (!a_projectile) {
			return false;
		}
		const auto  base = a_projectile->GetBaseObject();
		const auto* editorID = base ? base->GetFormEditorID() : nullptr;
		if (!editorID) {
			return false;
		}
		const auto lower = ToLower(editorID);
		return std::ranges::any_of(a_lowerKeywords, [&](const std::string& kw) { return lower.find(kw) != std::string::npos; });
	}

	float DistanceBetween(RE::TESObjectREFR* a_lhs, RE::TESObjectREFR* a_rhs)
	{
		if (!a_lhs || !a_rhs) {
			return std::numeric_limits<float>::max();
		}
		return a_lhs->GetPosition().GetDistance(a_rhs->GetPosition());
	}
}
