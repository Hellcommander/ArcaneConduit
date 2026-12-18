#include "GripArchetype.h"

#include "Util/FormLookup.h"

#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <Windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>

namespace ARC::GripArchetype
{
	namespace
	{
		constexpr std::uintptr_t kLoadSubgraphTableRva = 0xEFCA50;
		// First bytes of the loader on 1.16.244: mov [rsp+18],r8b; mov [rsp+10],edx; push rbp,rbx,rsi,rdi,r12.
		constexpr std::uint8_t kPrologue[] = { 0x44, 0x88, 0x44, 0x24, 0x18, 0x89, 0x54, 0x24,
			0x10, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41 };
		constexpr std::uint32_t kHumanRace = 0x0000347D;
		constexpr const char*   kTable = "Meshes/AnimTextData/GeneratedSubgraphData/ArcConduit_HumanRace.txt";
		constexpr const char*   kKeyword = "AnimArcConduit";

		// The engine's fixed path buffer (TESRace load builds the same one on its stack).
		struct FixedPath
		{
			char          text[0x104];
			std::uint16_t length;
			std::uint16_t pad;
		};
		static_assert(offsetof(FixedPath, length) == 0x104);

		using LoadFn = char (*)(FixedPath*, std::uint32_t, std::uint8_t);

		int Call(LoadFn a_fn, FixedPath* a_path, std::uint32_t a_race, char* a_out) noexcept
		{
			__try {
				*a_out = a_fn(a_path, a_race, 1);
				return 0;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return static_cast<int>(GetExceptionCode());
			}
		}
	}

	void Init()
	{
		const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
		const auto fn = base + kLoadSubgraphTableRva;
		if (std::memcmp(reinterpret_cast<const void*>(fn), kPrologue, sizeof(kPrologue)) != 0) {
			REX::WARN("[GripArchetype] subgraph table loader not found at rva {:#x} (different game version?). "
					  "The Conduit keeps the plain heavy grip.", kLoadSubgraphTableRva);
			return;
		}
		auto* keyword = SFCF::Forms::ByEditorID(kKeyword);
		REX::INFO("[GripArchetype] keyword {} {}", kKeyword,
			keyword ? std::format("{:08X}", keyword->GetFormID()) : std::string("NOT FOUND (rows will not match)"));

		FixedPath path{};
		const auto len = std::strlen(kTable);
		std::memcpy(path.text, kTable, len);
		path.length = static_cast<std::uint16_t>(len);
		char ok = 0;
		const int fault = Call(reinterpret_cast<LoadFn>(fn), &path, kHumanRace, &ok);
		if (fault) {
			REX::WARN("[GripArchetype] loader faulted ({:#x}) on {}", static_cast<unsigned>(fault), kTable);
			return;
		}
		REX::INFO("[GripArchetype] {} for HumanRace {:08X}: loader returned {}", kTable, kHumanRace, static_cast<int>(ok));
	}
}
