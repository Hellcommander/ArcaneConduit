#pragma once

#include <cstddef>

namespace ARC::AlchemyBind
{
	// Restores cross-plugin links that small masters cannot hold. A small
	// master may not list another mod as a master, so companion ESMs leave
	// those fields empty and ship a bind file instead:
	//
	//   SFSE\Plugins\MadScience\AlchemyBind.json   alchemist bombs -> poisons.esm
	//   SFSE\Plugins\MadScience\Binds\*.json        one per companion ESM
	//
	// Each file names the plugins it needs ("plugin" / "requires") and is
	// skipped when they are not loaded. "recipes" add COBJ components and
	// "hazards" set a HAZD's spell, all by EditorID.
	//
	// Papyrus GetFormFromFile cannot write COBJ components. Call after
	// kPostDataLoad while Config is enabled. Safe to call more than once:
	// a form already on the recipe is left alone.
	void Apply();

	[[nodiscard]] std::size_t RecipesPatched();
	[[nodiscard]] std::size_t HazardsBound();
}
