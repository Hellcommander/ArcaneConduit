#pragma once
#include <string>
#include <string_view>

namespace ARC::Aetherguard
{
	void ApplySpinCamera(void* state);
	std::string PoleaxeMoves(std::string_view layout);
	void Init();
	void Update(float elapsed);
	void Reset();
}
