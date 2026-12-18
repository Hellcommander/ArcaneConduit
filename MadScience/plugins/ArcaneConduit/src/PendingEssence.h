#pragma once
#include <algorithm>
#include <utility>

namespace ARC::PendingEssence
{
	// Pass the actual player debit through synchronous dispatch. A twinned
	// cast can claim this amount only once, even if it spawns two objects.
	struct Receipt
	{
		float paid{};
		void Record(float amount) { paid += std::max(0.f, amount); }
		float Take() { return std::exchange(paid, 0.f); }
	};

	inline thread_local Receipt* dispatch = nullptr;

	struct Scope
	{
		Receipt payment;
		Receipt* previous;
		explicit Scope(float actual) : previous(dispatch)
		{
			payment.Record(actual);
			dispatch = &payment;
		}
		~Scope() { dispatch = previous; }
		Scope(const Scope&) = delete;
		Scope& operator=(const Scope&) = delete;
	};

	inline float Claim() { return dispatch ? dispatch->Take() : 0.f; }
}
