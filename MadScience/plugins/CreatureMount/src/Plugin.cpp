#include "LivingHull.h"
#include "LivingDesigner.h"
#include "Emitter.h"
#include "GraftImpact.h"
#include "Config.h"
#include "Mount.h"

#include "Util/MainThread.h"
#include "Util/Memory.h"

#include "REX/LOG.h"
#include "SFSE/Interfaces.h"

#include <algorithm>
#include <chrono>

namespace CMT
{
	namespace
	{
		void RegisterPhysicsTick()
		{
			static bool registered = false;
			if (registered) {
				return;
			}
			registered = true;

			if (!SFCF::MainThread::Available()) {
				REX::WARN("[CreatureMount] no SFSE task interface; ride snap will not tick.");
				return;
			}

			SFCF::MainThread::PostPermanent([]() {
				using clock = std::chrono::steady_clock;
				static auto last = clock::now();

				const auto  now = clock::now();
				const float elapsed = std::chrono::duration<float>(now - last).count();
				last = now;

				constexpr float kMaxFrame = 0.25f;
				if (elapsed <= 0.0f || elapsed > kMaxFrame) {
					NoteSkippedFrame();
					return;
				}

				// No lower clamp: raising small steps to 1/240 s ran every cooldown 5-9x fast when SFSE
				// called this several times per frame (prompt every 0.6 s, facing scan ~36x a second).
				const float seconds = std::min(elapsed, 1.0f / 20.0f);
				Update(seconds);
				Living::Tick(seconds);
				Designer::Tick();
                Designer::Emit::Tick(seconds);
			}, "TASK CreatureMount");
		}
	}

	void OnDataLoaded()
	{
		auto& config = Config::Get();
		config.Load();

		REX::INFO("CreatureMount on game version {}", SFCF::Memory::ModuleVersionString());

		if (!config.GetSettings().enabled) {
			REX::INFO("CreatureMount disabled in INI; tagged creatures stay unrideable.");
			return;
		}

		Install();
		RegisterPhysicsTick();
        Living::InstallSurfaceCamera();
        Designer::Emit::Install();
        Designer::Impact::install();
	}

	void HandleSFSEMessage(std::uint32_t a_type, void*)
	{
		if (a_type == SFSE::MessagingInterface::kPreLoadGame ||
		    a_type == SFSE::MessagingInterface::kPostLoadGame) {
			Clear();
			Living::Reset();
			Designer::Clear();
		}
	}
}
