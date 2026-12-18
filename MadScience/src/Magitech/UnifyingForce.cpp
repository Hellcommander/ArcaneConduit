#include "Magitech/UnifyingForce.h"
#include "Magitech/Masters.h"

#include "Util/Detour.h"
#include "Util/Memory.h"

#include "RE/N/NiAVObject.h"
#include "RE/N/NiMatrix3.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCamera.h"

#include "REX/FModule.h"
#include "REX/W32/KERNEL32.h"
#include "REX/LOG.h"

#include <cstring>

namespace Magitech::UnifyingForce
{
	namespace
	{
		// TheUnifyingForcePapyrusExtender.dll v2.1 (Nexus 16053).
		// SlowTimeProcess::GetLookPoint at RVA 0x15900. Confirmed against the
		// shipped PDB: camera look is written to outPoint, then XY is replaced
		// with actor yaw and Z with upW.y. MoveToCross's worker also clamps Z
		// to [player+0.80, player+3.00], which flattens pitch. Optional patch
		// only; we do not replace SetSlowTime / MoveToCross / saber throw.
		constexpr std::uintptr_t kLookRva = 0x15900;
		constexpr std::uint8_t   kLookPrologue[]{ 0x48, 0x8B, 0xC4, 0x55, 0x53 };
		constexpr std::uintptr_t kClampJeRva = 0x13DD9;
		constexpr std::uint8_t   kClampJeExpected[]{ 0x74, 0x2F };

		using LookFn = bool (*)(float, RE::NiPoint3&);
		LookFn g_originalLook{ nullptr };
		bool   g_installed{ false };

		[[nodiscard]] bool BytesMatch(std::uintptr_t a_addr, const std::uint8_t* a_need, std::size_t a_n)
		{
			return std::memcmp(reinterpret_cast<const void*>(a_addr), a_need, a_n) == 0;
		}

		[[nodiscard]] bool CameraLook(RE::NiPoint3& a_origin, RE::NiPoint3& a_dir)
		{
			auto* cam = RE::PlayerCamera::GetSingleton();
			if (!cam || !cam->cameraRoot) {
				return false;
			}
			if (!cam->IsInFirstPerson() && !cam->QCameraEquals(RE::CameraState::kIronSights)) {
				return false;
			}
			auto* root = cam->cameraRoot.get();
			if (!root) {
				return false;
			}
			const auto& t = root->world;
			RE::NiPoint3 localFwd{ 0.0f, 1.0f, 0.0f };
			auto world = t.translate + (t.rotate * localFwd) * t.scale;
			auto v = world - t.translate;
			const auto invR = t.rotate.Transpose();
			if (t.scale != 0.0f) {
				v = (invR * v) * (1.0f / t.scale);
			} else {
				v = invR * v;
			}
			v.x = -v.x;
			world = t.translate + (t.rotate * v) * t.scale;
			a_dir = world - t.translate;
			if (a_dir.Unitize() <= 0.0f) {
				return false;
			}
			a_origin = t.translate + (a_dir * 0.42f);
			return true;
		}

		bool LookPointHook(float a_distance, RE::NiPoint3& a_out)
		{
			if (a_distance <= 0.0f) {
				a_distance = 200.0f;
			}
			RE::NiPoint3 origin;
			RE::NiPoint3 dir;
			if (CameraLook(origin, dir)) {
				a_out = origin + (dir * a_distance);
				return true;
			}
			return g_originalLook ? g_originalLook(a_distance, a_out) : false;
		}
	}

	bool MasterLoaded()
	{
		return PluginLoaded(kMasterFile);
	}

	bool ExtenderLoaded()
	{
		return REX::W32::GetModuleHandleA(kExtenderDll) != nullptr;
	}

	bool ContentReady()
	{
		return MasterLoaded() && ExtenderLoaded();
	}

	bool InstallFirstPersonLookFix()
	{
		if (g_installed) {
			return true;
		}
		const auto mod = REX::FModule::GetLoadedModule(kExtenderDll);
		if (!mod.GetBaseAddress()) {
			REX::INFO(
				"[UnifyingForce] {} not loaded — first-person look patch idle.",
				kExtenderDll);
			return false;
		}
		const auto base = mod.GetBaseAddress();
		const auto look = base + kLookRva;
		const auto clamp = base + kClampJeRva;
		if (!BytesMatch(look, kLookPrologue, sizeof(kLookPrologue))) {
			REX::WARN(
				"[UnifyingForce] GetLookPoint prologue mismatch at {:#x} (need v2.1). "
				"First-person look patch skipped.",
				look);
			return false;
		}
		if (!BytesMatch(clamp, kClampJeExpected, sizeof(kClampJeExpected))) {
			REX::WARN(
				"[UnifyingForce] MoveToCross Z-clamp site mismatch at {:#x}. "
				"First-person look patch skipped.",
				clamp);
			return false;
		}
		const auto original = SFCF::Detour::Install(look, &LookPointHook, sizeof(kLookPrologue));
		if (!original) {
			REX::WARN("[UnifyingForce] GetLookPoint detour failed.");
			return false;
		}
		g_originalLook = reinterpret_cast<LookFn>(original);
		if (!SFCF::Memory::WriteBytes(clamp, { 0xEB, 0x2F })) {
			REX::WARN("[UnifyingForce] could not skip MoveToCross Z-clamp.");
			return false;
		}
		g_installed = true;
		REX::INFO(
			"[UnifyingForce] first-person concentration look patched in {} (GetLookPoint {:#x}).",
			kExtenderDll,
			look);
		return true;
	}
}
