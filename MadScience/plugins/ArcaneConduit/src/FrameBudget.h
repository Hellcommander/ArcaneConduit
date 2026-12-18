#pragma once



#include <cstdint>



namespace ARC::FrameBudget

{

	// High-FPS reliability for the Conduit tick. Simulation dt comes from the

	// same BSTimer Main uses (hitch SMA + timescale), not a plugin chrono

	// clock. Quality ramps down when *real* frame time (unscaled) exceeds the

	// engine cap (fMainFramerateCapMS / iFPSClamp), and back up when there is

	// headroom. Cosmetic FLP, afterglow, and reverb shed first.

	//

	// Address Library (1.16.244.0): BSTimer 936957, paused dt copy 883593,

	// TtbhkWorld::SetDeltaTime 124990. Settings via RE::GetINISetting.

	// Havok world raycasts are not mapped (see Havok.h ClosestHit). Actor

	// queries batch through Targeting's per-frame ProcessLists snapshot.



	void Init();



	// Resolve engine vs fallback dt, update SMA/quality. Returns seconds to

	// integrate this tick, or 0 to skip (paused, stall, or not yet ticked).

	[[nodiscard]] float BeginFrame(float a_fallbackDelta);



	[[nodiscard]] std::uint64_t FrameSerial() noexcept;

	[[nodiscard]] bool  Enabled() noexcept;

	[[nodiscard]] float Delta() noexcept;

	[[nodiscard]] float Quality() noexcept;

	[[nodiscard]] float FrameTimeSMA() noexcept;

	[[nodiscard]] float TargetFrameTime() noexcept;

	[[nodiscard]] float FixedStep() noexcept;

	[[nodiscard]] bool  OverBudget() noexcept;

	[[nodiscard]] bool  SkipCosmetic() noexcept;

	[[nodiscard]] bool  GrainsEnabled() noexcept;

	[[nodiscard]] float ParticleMul() noexcept;

	[[nodiscard]] std::uint32_t AudioVoiceCap() noexcept;

	[[nodiscard]] std::uint32_t ArcCap(std::uint32_t a_base) noexcept;

	[[nodiscard]] std::uint32_t ScaleCount(std::uint32_t a_n, std::uint32_t a_min = 1) noexcept;



	void AddSample(const char* a_name, float a_ms);



	class ScopedTimer

	{

	public:

		explicit ScopedTimer(const char* a_name) noexcept;

		~ScopedTimer();

		ScopedTimer(const ScopedTimer&) = delete;

		ScopedTimer& operator=(const ScopedTimer&) = delete;



	private:

		const char*   _name;

		std::uint64_t _start{ 0 };

	};

}


