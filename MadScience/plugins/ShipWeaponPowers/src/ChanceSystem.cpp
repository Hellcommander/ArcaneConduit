#include "ChanceSystem.h"

#include <chrono>
#include <mutex>
#include <random>
#include <unordered_map>

namespace SWP
{
	struct ChanceSystem::Impl
	{
		std::mutex                              mutex;
		std::mt19937                            rng{ std::random_device{}() };
		std::uniform_real_distribution<float>   dist{ 0.0f, 100.0f };
		std::unordered_map<std::uint64_t, double> cooldownUntil;  // key -> ready-at time

		static std::uint64_t Key(std::uint32_t a_ship, std::uint32_t a_power)
		{
			return (static_cast<std::uint64_t>(a_ship) << 32) | a_power;
		}
	};

	ChanceSystem::ChanceSystem() :
		_impl(new Impl())
	{}

	ChanceSystem& ChanceSystem::Get()
	{
		static ChanceSystem instance;
		return instance;
	}

	double ChanceSystem::NowSeconds()
	{
		using clock = std::chrono::steady_clock;
		return std::chrono::duration<double>(clock::now().time_since_epoch()).count();
	}

	bool ChanceSystem::Roll(float a_percent)
	{
		if (a_percent >= 100.0f) {
			return true;
		}
		if (a_percent <= 0.0f) {
			return false;
		}
		std::scoped_lock lock(_impl->mutex);
		return _impl->dist(_impl->rng) < a_percent;
	}

	bool ChanceSystem::IsOffCooldown(std::uint32_t a_shipID, std::uint32_t a_powerID) const
	{
		std::scoped_lock lock(_impl->mutex);
		const auto       it = _impl->cooldownUntil.find(Impl::Key(a_shipID, a_powerID));
		if (it == _impl->cooldownUntil.end()) {
			return true;
		}
		return NowSeconds() >= it->second;
	}

	void ChanceSystem::SetCooldown(std::uint32_t a_shipID, std::uint32_t a_powerID, float a_seconds)
	{
		std::scoped_lock lock(_impl->mutex);
		_impl->cooldownUntil[Impl::Key(a_shipID, a_powerID)] = NowSeconds() + static_cast<double>(a_seconds);
	}
}
