#pragma once

#include <cstddef>
#include <deque>
#include <vector>

namespace ARC
{
	// Bounded reuse for frequently spawned POD-ish objects (globs, afterglow
	// bolts, columns). Pointers stay valid because storage is a deque.
	// Callers Reset() via assignment in Release.
	template <class T>
	class Pool
	{
	public:
		explicit Pool(std::size_t a_initial = 0, std::size_t a_max = 256) :
			_max(a_max > 0 ? a_max : 1)
		{
			for (std::size_t i = 0; i < a_initial && _all.size() < _max; ++i) {
				_all.emplace_back();
				_free.push_back(&_all.back());
			}
		}

		[[nodiscard]] T* Acquire()
		{
			if (!_free.empty()) {
				T* t = _free.back();
				_free.pop_back();
				*t = T{};
				return t;
			}
			if (_all.size() >= _max) {
				return nullptr;
			}
			_all.emplace_back();
			return &_all.back();
		}

		void Release(T* a_t)
		{
			if (!a_t) {
				return;
			}
			*a_t = T{};
			_free.push_back(a_t);
		}

		void Clear()
		{
			_free.clear();
			for (auto& t : _all) {
				t = T{};
				_free.push_back(&t);
			}
		}

		[[nodiscard]] std::size_t Size() const noexcept { return _all.size(); }
		[[nodiscard]] std::size_t FreeCount() const noexcept { return _free.size(); }
		[[nodiscard]] std::size_t LiveCount() const noexcept
		{
			return _all.size() > _free.size() ? _all.size() - _free.size() : 0;
		}

	private:
		std::size_t     _max;
		std::deque<T>   _all;
		std::vector<T*> _free;
	};
}
