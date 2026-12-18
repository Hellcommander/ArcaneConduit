#include "NativeCast.h"

#include "Util/SigScan.h"

#include "RE/A/Actor.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace ARC::NativeCast
{
	namespace
	{
		// Actor::DoCombatSpellApply(Actor*, SpellItem*, TESObjectREFR*), 1.16.244.
		constexpr std::uint64_t kID = 101675;

		// mov [rsp+8],rbx; mov [rsp+10],rbp; mov [rsp+18],rsi; push rdi;
		// sub rsp,60; mov rax,[rdx]; mov rsi,rcx; mov rcx,rdx
		constexpr std::array<std::uint8_t, 26> kPrologue{
			0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74,
			0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x60, 0x48, 0x8B, 0x02, 0x48, 0x8B, 0xF1
		};

		using Apply_t = void (*)(RE::Actor*, RE::SpellItem*, RE::TESObjectREFR*);

		Apply_t           g_fn{ nullptr };
		bool              g_enabled{ false };
		std::atomic<bool> g_loggedFirst{ false };
	}

	void Configure(bool a_enabled)
	{
		g_enabled = a_enabled;
		if (!a_enabled) {
			REX::INFO("[NativeCast] off ([SpellDB] bNativeCast=0); spells go through Papyrus.");
			return;
		}
		if (g_fn) {
			return;
		}
		const auto addr = SFCF::Sig::TryID(kID, "Actor::DoCombatSpellApply");
		if (!addr || !SFCF::Sig::BytesMatch(*addr, kPrologue, "Actor::DoCombatSpellApply")) {
			REX::WARN("[NativeCast] Actor::DoCombatSpellApply (ID {}) not verified; spells go through Papyrus.", kID);
			return;
		}
		g_fn = reinterpret_cast<Apply_t>(*addr);
		REX::INFO("[NativeCast] Actor::DoCombatSpellApply at {:#x} verified; spells are applied natively.", *addr);
	}

	bool Available() noexcept
	{
		return g_enabled && g_fn != nullptr;
	}

	bool Apply(RE::Actor* a_caster, RE::SpellItem* a_spell, RE::TESObjectREFR* a_target)
	{
		if (!Available() || !a_caster || !a_spell || !a_target) {
			return false;
		}
		g_fn(a_caster, a_spell, a_target);
		if (!g_loggedFirst.exchange(true)) {
			REX::INFO("[NativeCast] first native cast: spell {:08X} from {:08X} on {:08X}.",
				a_spell->GetFormID(), a_caster->GetFormID(), a_target->GetFormID());
		}
		return true;
	}
}
