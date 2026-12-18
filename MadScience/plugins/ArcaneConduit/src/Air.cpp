#include "Air.h"
#include "SpellCraft.h"
#include <cmath>
#include "SpellForms.h"
#include "ThermalWind.h"
#include "PlanetContext.h"
#include "RE/N/NiPoint.h"

#include "Config.h"

#include "RE/A/Actor.h"
#include "RE/E/ExtraHavok.h"
#include "RE/IDs_VTABLE.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"

#include "Util/SigScan.h"

#include "REX/LOG.h"

#include <algorithm>

namespace ARC::Air
{
	namespace
	{
		using SetFn = void (*)(void*, float);

		struct Hold
		{
			RE::TESFormID cell{ 0 };
			float         saved{ 0.0f };
			float         applied{ 0.0f };
			float         remaining{ 0.0f };
		};

		ThermalWind::Field g_wind;
		Hold  g_hold;
		bool  g_live{ false };
		SetFn g_set{ nullptr };

		// push rbx; sub rsp, 40h; mov rbx, rcx; movaps [rsp+30h], xmm6
		constexpr std::uint8_t kPrologue[] = {
			0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0xD9, 0x0F, 0x29, 0x74
		};
		constexpr std::uintptr_t kNPWorldFromBhk = 0x50;
		constexpr std::ptrdiff_t kAirDensityCache = 0xA28;

		[[nodiscard]] float EffectMagnitude(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return 0.0f;
			}
			return std::max(0.0f, a_spell->listOfEffects.front()->data.magnitude);
		}

		[[nodiscard]] float EffectDuration(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return 8.0f;
			}
			return std::max(0.1f, static_cast<float>(a_spell->listOfEffects.front()->data.duration));
		}

		[[nodiscard]] std::uintptr_t ResolveSetter()
		{
			const auto addr = SFCF::Sig::FindCode(
				"Air", SFCF::Sig::Pattern::kSetAirDensity, 160601);
			return addr.value_or(0);
		}

		[[nodiscard]] bool WorldVtableOk(const void* a_world)
		{
			if (!a_world) {
				return false;
			}
			const auto got = *reinterpret_cast<const std::uintptr_t*>(a_world);
			if (!SFCF::Sig::AddressLibraryPresent()) {
				return false;
			}
			const std::uintptr_t known[] = {
				RE::VTABLE::hknpWorld[0].address(),
				RE::VTABLE::hknpWorld[1].address(),
				RE::VTABLE::hknpWorld[2].address(),
				RE::VTABLE::hknpBSWorld[0].address(),
				RE::VTABLE::hknpBSWorld[1].address(),
				RE::VTABLE::hknpBSWorld[2].address(),
			};
			for (const auto id : known) {
				if (got == id) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] void* NPWorld(RE::TESObjectCELL* a_cell)
		{
			if (!a_cell) {
				return nullptr;
			}
			const auto& list = a_cell->extraDataList;
			if (!list) {
				return nullptr;
			}
			auto* extra = list->GetByType<RE::ExtraHavok>();
			if (!extra || !extra->world) {
				return nullptr;
			}
			auto* np = *reinterpret_cast<void**>(
				reinterpret_cast<std::byte*>(extra->world) + kNPWorldFromBhk);
			if (!WorldVtableOk(np)) {
				return nullptr;
			}
			return np;
		}

		[[nodiscard]] float ReadDensity(void* a_world)
		{
			return *reinterpret_cast<float*>(
				reinterpret_cast<std::byte*>(a_world) + kAirDensityCache);
		}

		bool ApplyDensity(RE::TESObjectCELL* a_cell, float a_density)
		{
			if (!g_set) {
				return false;
			}
			auto* world = NPWorld(a_cell);
			if (!world) {
				return false;
			}
			g_set(world, a_density);
			return true;
		}

		void Restore()
		{
			if (!g_live) {
				return;
			}
			if (auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(g_hold.cell)) {
				(void)ApplyDensity(cell, g_hold.saved);
			}
			g_live = false;
			g_hold = {};
		}
	}

	void Init()
	{
		const auto addr = ResolveSetter();
		if (SFCF::Sig::BytesMatch(addr, kPrologue, "Air")) {
			g_set = reinterpret_cast<SetFn>(addr);
			REX::INFO("[Air] hknpWorld::SetAirDensity bound at {:#x}.", addr);
			return;
		}

		g_set = nullptr;
		REX::WARN("[Air] setter unresolved; Stillair no-ops.");
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		(void)a_projectiles;
		(void)a_payloads;

		if (!a_caster || !a_spell) {
			return false;
		}
		if (!g_set) {
			REX::WARN("[Air] '{}' skipped: SetAirDensity not bound.", a_spell->GetFullName());
			return false;
		}

		auto* cell = a_caster->parentCell;
		if (!cell) {
			REX::WARN("[Air] '{}' has no parent cell.", a_spell->GetFullName());
			return false;
		}

		auto* world = NPWorld(cell);
		if (!world) {
			REX::WARN(
				"[Air] '{}' has no hknpWorld on cell {:08X} (ExtraHavok missing or vtable mismatch).",
				a_spell->GetFullName(),
				cell->GetFormID());
			return false;
		}

		if (g_live) {
			Restore();
			world = NPWorld(cell);
			if (!world) {
				return false;
			}
		}

		const auto tuning = SpellForms::TuningFor(a_spell, 'V');
		g_hold.cell = cell->GetFormID();
		g_hold.saved = ReadDensity(world);
		const auto reduction = SpellForms::TraitsFor(a_spell).air;
		const float density = reduction.seconds ? reduction.Apply(g_hold.saved) :
			tuning.extent == 1.f ? EffectMagnitude(a_spell) :
			std::lerp(g_hold.saved, EffectMagnitude(a_spell), tuning.extent);
		g_hold.applied = density;
		g_hold.remaining = reduction.seconds ? static_cast<float>(reduction.seconds) : EffectDuration(a_spell) * tuning.secondary;
		g_live = true;

		if (!ApplyDensity(cell, density)) {
			g_live = false;
			g_hold = {};
			REX::WARN("[Air] SetAirDensity failed for '{}'.", a_spell->GetFullName());
			return false;
		}

		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[Air] {} density {:.3f} (was {:.3f}) for {:.1f}s cell {:08X}",
				a_spell->GetFullName(),
				density,
				g_hold.saved,
				g_hold.remaining,
				g_hold.cell);
		}
		return true;
	}

	void Draft(const RE::NiPoint3& pos, float radius, float temperature)
	{
		g_wind.Heat({pos.x,pos.y,pos.z}, radius, temperature - PlanetContext::TemperatureC());
	}

	void Gust(const RE::NiPoint3& pos, float radius, bool inward)
	{
		g_wind.Pulse({pos.x,pos.y,pos.z}, radius, inward);
	}

	RE::NiPoint3 Flow(const RE::NiPoint3& pos)
	{
		const auto v = g_wind.Sample({pos.x,pos.y,pos.z}, g_live ? g_hold.applied : PlanetContext::AirDensity());
		return {v.x,v.y,v.z};
	}

	void Update(float a_seconds)
	{
		g_wind.Advance(a_seconds);
		if (!g_live) {
			return;
		}

		g_hold.remaining -= a_seconds;
		if (g_hold.remaining > 0.0f) {
			return;
		}
		Restore();
	}

	std::size_t Count()
	{
		return g_live ? 1 : 0;
	}

	void Collapse()
	{
		g_wind = {};
		Restore();
	}

	void Clear()
	{
		g_wind = {};
		g_live = false;
		g_hold = {};
	}
}
