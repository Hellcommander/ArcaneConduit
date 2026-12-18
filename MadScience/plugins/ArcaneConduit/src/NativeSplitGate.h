#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace ARC::NativeSplit
{
	// The reservation covers the whole synchronous birth operation, not only
	// rune transfer. Different split modules share one ledger per native form.
	class Ledger
	{
		enum class Status { Available, Held, Consumed };
		struct Entry
		{
			Status status{ Status::Available };
			std::uintptr_t identity{};
			std::uint64_t serial{};
			float age{};
		};

	public:
		class Reservation
		{
			friend class Ledger;
			Ledger* owner{};
			std::uint32_t id{};
			std::uint64_t serial{};
			Reservation(Ledger* o, std::uint32_t i, std::uint64_t s) : owner(o), id(i), serial(s) {}
		public:
			Reservation() = default;
			Reservation(const Reservation&) = delete;
			Reservation& operator=(const Reservation&) = delete;
			Reservation(Reservation&& other) noexcept :
				owner(std::exchange(other.owner, nullptr)), id(other.id), serial(other.serial) {}
			~Reservation() { if (owner) owner->Finish(id, serial, false); }
			explicit operator bool() const noexcept { return owner != nullptr; }
			void Commit()
			{
				if (owner) {
					owner->Finish(id, serial, true);
					owner = nullptr;
				}
			}
		};

		explicit Ledger(std::size_t capacity = 4096) : capacity_(capacity) {}

		// The engine initialization hook identifies a newly created lifetime;
		// normal repeated claims of the same live ref may not reset consumption.
		void Observe(std::uint32_t id, std::uintptr_t identity, bool initializing = false)
		{
			std::scoped_lock lock(mutex_);
			auto it = entries_.find(id);
			if (it == entries_.end()) return;
			auto& e = it->second;
			if (initializing || (identity && e.identity && e.identity != identity)) {
				entries_.erase(it);
				return;
			}
			if (identity) e.identity = identity;
			e.age = 0.f;
		}

		[[nodiscard]] Reservation Acquire(std::uint32_t id, std::uintptr_t identity = 0)
		{
			if (!id) return {};
			std::scoped_lock lock(mutex_);
			auto it = entries_.find(id);
			if (it != entries_.end() && identity && it->second.identity && it->second.identity != identity) {
				entries_.erase(it);
				it = entries_.end();
			}
			if (it == entries_.end()) {
				if (entries_.size() >= capacity_) return {}; // fail closed
				it = entries_.try_emplace(id).first;
			}
			auto& e = it->second;
			if (e.status != Status::Available) return {};
			if (identity) e.identity = identity;
			e.status = Status::Held;
			e.age = 0.f;
			e.serial = ++serial_;
			return Reservation(this, id, e.serial);
		}

		[[nodiscard]] bool Consumed(std::uint32_t id)
		{
			std::scoped_lock lock(mutex_);
			const auto it = entries_.find(id);
			return it != entries_.end() && it->second.status == Status::Consumed;
		}

		// Keep tombstones for long-lived native refs, including those not
		// discoverable by form lookup during ordinary impact processing.
		template<class StillLive>
		void Advance(float dt, StillLive&& live)
		{
			std::scoped_lock lock(mutex_);
			for (auto it = entries_.begin(); it != entries_.end();) {
				auto& e = it->second;
				e.age += dt;
				if (e.status != Status::Held && e.age > 120.f && !live(it->first))
					it = entries_.erase(it);
				else ++it;
			}
		}

		void Clear()
		{
			std::scoped_lock lock(mutex_);
			entries_.clear();
		}

	private:
		void Finish(std::uint32_t id, std::uint64_t serial, bool success)
		{
			std::scoped_lock lock(mutex_);
			auto it = entries_.find(id);
			if (it == entries_.end() || it->second.serial != serial || it->second.status != Status::Held) return;
			it->second.status = success ? Status::Consumed : Status::Available;
			it->second.age = 0.f;
		}
		std::mutex mutex_;
		std::unordered_map<std::uint32_t, Entry> entries_;
		std::size_t capacity_;
		std::uint64_t serial_{};
	};
}
