#include "LivingHull.h"
#include "LivingDesigner.h"
#include "../../ShipWeaponPowers/src/ResourceDrain.h"
#include "RE/T/TESObjectWEAP.h"
#include "Api.h"

#include "Mount.h"

#include "RE/A/Actor.h"
#include "RE/G/GameVM.h"

#include "REX/LOG.h"

namespace CMT
{
	namespace
	{
		constexpr auto kScript = "cmt_mount";

		bool NativeIsReady(std::monostate)
		{
			return Enabled();
		}

		bool NativeIsMounted(std::monostate)
		{
			return IsMounted();
		}

		RE::Actor* NativeGetMount(std::monostate)
		{
			return CurrentMount();
		}

		bool NativeIsMountable(std::monostate, RE::Actor* a_target)
		{
			return IsMountable(a_target);
		}

		bool NativeCanMount(std::monostate, RE::Actor* a_target)
		{
			return CanMount(a_target);
		}

		bool NativeMountActor(std::monostate, RE::Actor* a_target)
		{
			return MountActor(a_target);
		}

		bool NativeDismount(std::monostate)
		{
			if (!IsMounted()) {
				return false;
			}
			Dismount();
			return true;
		}

		bool NativeMountNearest(std::monostate)
		{
			return MountNearest();
		}
	}

	static std::int32_t Surface(std::monostate, RE::Actor* body, RE::TESObjectREFR* deck,
        RE::TESObjectREFR* home, std::int32_t mode, float dt)
    {
        return SurfaceStep(body, deck, home, mode, dt);
    }
    static std::vector<float> TailPose(std::monostate, RE::Actor* a) { return Living::TailPose(a); }
    static void TrackHull(std::monostate, RE::Actor* a, RE::TESObjectREFR* ship, bool flying) { Living::Track(a,ship,flying); }
    static void ReleaseHull(std::monostate, RE::Actor* a) { Living::Release(a); }
    static void PulseHull(std::monostate, RE::Actor* a, std::int32_t cmd) { Living::Pulse(a,cmd); }

    static bool BindPart(std::monostate, RE::TESObjectREFR* ship, RE::TESObjectREFR* part)
    {
        return SWP::ResourceDrain::RegisterPart(ship,part);
    }
    static float SurfaceShot(std::monostate, RE::TESObjectREFR* ship, RE::TESObjectWEAP* gun)
    {
        return SWP::ResourceDrain::SurfaceShot(ship,gun);
    }
    void RegisterPapyrus()
	{
		// Called at API init (VM usually missing) and again at kPostDataLoad.
		static bool registered = false;
		if (registered) {
			return;
		}
		auto* game = RE::GameVM::GetSingleton();
		auto* vm = game ? game->GetVM() : nullptr;
		if (!vm) {
			REX::INFO("[CreatureMount] VM not ready yet; natives register at data load.");
			return;
		}
		registered = true;
        Designer::Install();
        vm->BindNativeMethod("arc_livingpilot", "BindPart", &BindPart, std::nullopt, false);
        vm->BindNativeMethod("arc_livingpilot", "SurfaceShot", &SurfaceShot, std::nullopt, false);
        vm->BindNativeMethod("arc_livingpilot", "Surface", &Surface, std::nullopt, false);
        vm->BindNativeMethod("arc_livingpilot", "TailPose", &TailPose, std::nullopt, false);
        vm->BindNativeMethod("arc_livingpilot", "Track", &TrackHull, std::nullopt, false);
        vm->BindNativeMethod("arc_livingpilot", "Release", &ReleaseHull, std::nullopt, false);
        vm->BindNativeMethod("arc_livingpilot", "Pulse", &PulseHull, std::nullopt, false);

		vm->BindNativeMethod(kScript, "IsReady", &NativeIsReady, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsMounted", &NativeIsMounted, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMount", &NativeGetMount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsMountable", &NativeIsMountable, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CanMount", &NativeCanMount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MountActor", &NativeMountActor, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Dismount", &NativeDismount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MountNearest", &NativeMountNearest, std::nullopt, false);

		REX::INFO("[CreatureMount] registered cmt_mount natives.");
	}
}
