#pragma once

// Formula language of the dynamic actor values (docs/DYNAMIC_ACTOR_VALUES.md).
// Our own syntax, written for MadScience; not taken from any other mod.
//
//   numbers        1  2.5  .5           constants  pi  true  false
//   operators      + - * / %   unary - !   < <= > >= == !=   && ||   c ? a : b
//   math           min(a,b,...) max(...) clamp(x,lo,hi) abs floor ceil round sqrt pow(a,b) if(c,a,b)
//   subject        av(Name) / Name     value on the subject (plugin AVIF or dynamic)
//                  base(Name)          its base value
//                  pav(Name)           the player's value
//                  isplayer()          1 when the subject is the player
//                  haskw(KeywordEdid)  1 when the subject (actor) has the keyword
//   world          global(GlobalEdid)  a GLOB's value
//                  items(ItemEdid)     how many the subject carries; pitems(...) for the player
//                  dist(player|RefEdid) distance subject -> ref in world units (-1 when unknown)
//   lists          inlist(List)  listcount(List)    dynamic form lists
//   natives        any other name(args...) calls an evaluator a C++ module registered
//
// Names may be bare words or "quoted strings" (for names with odd characters).

#include <memory>
#include <string>
#include <string_view>

namespace RE
{
	class TESObjectREFR;
}

namespace SFCF::DynamicAV::Formula
{
	class Program;

	// Null and a message in a_error when the text does not parse.
	[[nodiscard]] std::shared_ptr<const Program> Compile(std::string_view a_text, std::string& a_error);

	// Main thread when the formula reads the world (items, dist, plugin AVs).
	[[nodiscard]] float Run(const Program& a_program, RE::TESObjectREFR* a_subject);

	[[nodiscard]] const std::string& Source(const Program& a_program);
}
