#include "NativePerks.h"

#include "Util/SigScan.h"

#include "REX/LOG.h"

#include <array>
#include <cstdint>

namespace ARC::NativePerks
{
	namespace
	{
		constexpr std::uint64_t kHandleEntryPointID = 67378;
		constexpr std::uint64_t kAddPerkID = 101220;

		// mov [rsp+10],rdx; mov [rsp+18],r8; mov [rsp+20],r9; sub rsp,28; lea r8,[rsp+40]
		constexpr std::array<std::uint8_t, 24> kHandleEntryPointPrologue{
			0x48, 0x89, 0x54, 0x24, 0x10, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x4C, 0x89,
			0x4C, 0x24, 0x20, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8D, 0x44, 0x24, 0x40
		};
		// mov [rsp+8],rbx; mov [rsp+20],r9b; mov [rsp+18],r8b; push rbp; push rsi;
		// push rdi; push r12; push r13; push r14
		constexpr std::array<std::uint8_t, 24> kAddPerkPrologue{
			0x48, 0x89, 0x5C, 0x24, 0x08, 0x44, 0x88, 0x4C, 0x24, 0x20, 0x44, 0x88,
			0x44, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56
		};

		using HandleEntryPoint_t = void (*)(std::uint32_t, RE::Actor*, ...);
		using AddPerk_t = void (*)(RE::Actor*, RE::BGSPerk*, std::uint8_t, std::uint8_t, bool);

		HandleEntryPoint_t g_entryPoint{ nullptr };
		AddPerk_t          g_addPerk{ nullptr };
		int                g_state{ -1 };  // -1 unchecked, 0 unavailable, 1 ok

		bool Resolve()
		{
			if (g_state >= 0) {
				return g_state == 1;
			}
			const auto ep = SFCF::Sig::TryID(kHandleEntryPointID, "BGSEntryPoint::HandleEntryPoint");
			const auto ap = SFCF::Sig::TryID(kAddPerkID, "Actor::AddPerk");
			const bool epOk = ep && SFCF::Sig::BytesMatch(*ep, kHandleEntryPointPrologue, "BGSEntryPoint::HandleEntryPoint");
			const bool apOk = ap && SFCF::Sig::BytesMatch(*ap, kAddPerkPrologue, "Actor::AddPerk");
			if (epOk) {
				g_entryPoint = reinterpret_cast<HandleEntryPoint_t>(*ep);
			}
			if (apOk) {
				g_addPerk = reinterpret_cast<AddPerk_t>(*ap);
			}
			g_state = (epOk && apOk) ? 1 : 0;
			if (g_state == 1) {
				REX::INFO("[NativePerks] HandleEntryPoint (ID {}) and Actor::AddPerk (ID {}) verified.", kHandleEntryPointID, kAddPerkID);
			} else {
				REX::WARN("[NativePerks] not verified (HandleEntryPoint {}, AddPerk {}); perk calls are off.",
					epOk ? "ok" : "mismatch", apOk ? "ok" : "mismatch");
			}
			return g_state == 1;
		}
	}

	bool Available()
	{
		return Resolve();
	}

	bool AddPerk(RE::Actor* a_actor, RE::BGSPerk* a_perk)
	{
		if (!a_actor || !a_perk || !Resolve()) {
			return false;
		}
		g_addPerk(a_actor, a_perk, 0, 5, true);
		return true;
	}

	float ModOxygenUse(RE::Actor* a_owner, float a_value)
	{
		// 1.16.244, ID 102900 calls HandleEntryPoint(0x88, actor, &value)
		// after distributing the cost between oxygen, CO2 and health.
		if (a_owner && Resolve()) {
			g_entryPoint(0x88, a_owner, &a_value);
		}
		return a_value;
	}

	float SpellEntryPoint(std::uint32_t a_entryPoint, RE::Actor* a_owner, RE::TESForm* a_spell, RE::TESObjectREFR* a_target,
		float a_value)
	{
		if (!a_owner || !a_spell || !Resolve()) {
			return a_value;
		}
		// The engine passes pointers to the spell and target pointers, then the
		// value to modify (active-effect setup 0x1741BD0).
		RE::TESForm*       spell = a_spell;
		RE::TESObjectREFR* target = a_target;
		float              value = a_value;
		g_entryPoint(a_entryPoint, a_owner, &spell, &target, &value);
		return value;
	}
}
