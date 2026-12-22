#pragma once
#include <string_view>

namespace RE { class Actor; }
namespace ARC::AstralFire
{
	bool Fire(RE::Actor* caster, std::string_view recipe, float power);
	void Update(float seconds);
	void Clear();
}
