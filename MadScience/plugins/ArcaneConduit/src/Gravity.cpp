#include "Gravity.h"
#include "SpellCraft.h"
#include <cmath>
#include "SpellForms.h"

#include "Config.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"

#include "Util/SigScan.h"

#include "REX/LOG.h"

#include <algorithm>

namespace ARC::Gravity
{
	namespace
	{
		using SetFn = void (*)(RE::TESObjectCELL*, float);

		struct Hold
		{
			RE::TESFormID cell{ 0 };
			float         saved{ 1.0f };
			float         applied{ 0.0f };
			float         remaining{ 0.0f };
		};

		Hold  g_hold;
		bool  g_live{ false };
		SetFn g_set{ nullptr };

		// First 8 bytes of the unique signature (position-independent).
		constexpr std::uint8_t kPrologue[] = {
			0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x55
		};

		[[nodiscard]] float EffectMagnitude(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return 0.0f;
			}
			return a_spell->listOfEffects.front()->data.magnitude;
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
				"Gravity", SFCF::Sig::Pattern::kSetGravityScale, 62781);
			return addr.value_or(0);
		}

		bool ApplyScale(RE::TESObjectCELL* a_cell, float a_scale)
		{
			if (!a_cell) {
				return false;
			}
			if (g_set) {
				g_set(a_cell, a_scale);
				return true;
			}
			return VmBridge::SetCellGravity(a_cell, a_scale);
		}

		void Restore()
		{
			if (!g_live) {
				return;
			}
			if (auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(g_hold.cell)) {
				(void)ApplyScale(cell, g_hold.saved);
			}
			g_live = false;
			g_hold = {};
		}
	}

	void Init()
	{
		const auto addr = ResolveSetter();
		if (SFCF::Sig::BytesMatch(addr, kPrologue, "Gravity")) {
			g_set = reinterpret_cast<SetFn>(addr);
			REX::INFO("[Gravity] TESObjectCELL::SetGravityScale bound at {:#x}.", addr);
			return;
		}

		g_set = nullptr;
		REX::WARN("[Gravity] setter unresolved; using Cell.SetGravityScale via Papyrus.");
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

		auto* cell = a_caster->parentCell;
		if (!cell) {
			REX::WARN("[Gravity] '{}' has no parent cell.", a_spell->GetFullName());
			return false;
		}

		if (g_live) {
			Restore();
		}

		const auto tuning = SpellForms::TuningFor(a_spell, 'V');
		g_hold.cell = cell->GetFormID();
		g_hold.saved = a_caster->GetGravityScale();
		const auto reduction = SpellForms::TraitsFor(a_spell).gravity;
		const float scale = reduction.seconds ? reduction.Apply(g_hold.saved) :
			tuning.extent == 1.f ? EffectMagnitude(a_spell) :
			std::lerp(g_hold.saved, EffectMagnitude(a_spell), tuning.extent);
		g_hold.applied = scale;
		g_hold.remaining = reduction.seconds ? static_cast<float>(reduction.seconds) : EffectDuration(a_spell) * tuning.secondary;
		g_live = true;

		if (!ApplyScale(cell, scale)) {
			g_live = false;
			g_hold = {};
			REX::WARN("[Gravity] SetGravityScale failed for '{}'.", a_spell->GetFullName());
			return false;
		}

		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[Gravity] {} scale {:.2f} (was {:.2f}) for {:.1f}s cell {:08X} native={}",
				a_spell->GetFullName(),
				scale,
				g_hold.saved,
				g_hold.remaining,
				g_hold.cell,
				g_set != nullptr);
		}
		return true;
	}

	void Update(float a_seconds)
	{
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
		Restore();
	}

	void Clear()
	{
		g_live = false;
		g_hold = {};
	}
}
