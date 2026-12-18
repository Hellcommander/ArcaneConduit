#pragma once

#include <cstdint>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace FLP
{
	// Authoring tags stamped on NIF extra data / node names / Blender `FLP`
	// custom properties. The hashed .mesh is geometry-only, so the NIF (or a
	// sidecar `.flp.json` next to the mesh, or flp_break.ApplySegmentJson) is
	// the source of truth.
	//
	// Example:  absorb=urine,water;swell=0.35;collide=1;emit=behind;phase=solid
	// Compress: compress=0.5;axis=z  or  deform=x  (opt-in; untagged meshes stay still)
	// Expand:   expand=0.35;axis=z  or  Expand_Blob / FLP_Expand  (same fill, grows past rest)
	// Break tiles: hp=40;mat=metal;break=detach;impulse=4;lifetime=8;swap=FLP_Broken;reveal=FLP_Core;group=hull;leak=oil;crack=0.5;hidden=1;hazard=fire;anim=limp;drip=1.5;radius=64;chain=core;chaindmg=40;weak=acid;resist=plasma;id=tile_03
	// Collision bind: name the Havok mesh collision_Hull_03 / col_Hull_03 next to Hull_03 (or a Collision/ folder). Detach/hide/morph keep it on that body.
	// Mount seat: mount=saddle;offset=12;speed=280  or  Mount_Seat / FLP_Mount / Saddle (CreatureMount)
	enum class BreakMode : std::uint8_t
	{
		Detach = 0,
		Hide = 1,
		Swap = 2,
		Disable = 3
	};

	enum class DeformAxis : std::uint8_t
	{
		All = 0,
		X = 1,
		Y = 2,
		Z = 3
	};

	struct Tags
	{
		std::vector<std::uint32_t> absorb;
		float                      swell{ 0.35f };
		float                      shrink{ 0.0f };
		float                      compress{ 0.0f };
		float                      expand{ 0.0f };
		DeformAxis                 axis{ DeformAxis::All };
		float                      detach{ -1.0f };
		float                      lifetime{ 0.0f };
		float                      hp{ -1.0f };
		float                      impulse{ 0.0f };
		std::uint32_t              material{ 0 };
		std::uint32_t              leak{ 0 };
		std::string                swap;
		std::string                reveal;
		std::string                group;
		std::string                id;
		std::string                hazard;
		std::string                anim;
		BreakMode                  breakMode{ BreakMode::Detach };
		float                      crack{ -1.0f };
		float                      radius{ 0.0f };
		float                      drip{ 0.0f };
		std::string                chain;
		float                      chainDmg{ -1.0f };
		std::uint32_t              weak{ 0 };
		std::uint32_t              resist{ 0 };
		std::string                mount;
		float                      mountOffset{ 0.0f };
		float                      mountSpeed{ 0.0f };
		bool                       hasMount{ false };
		bool                       hasSwell{ false };
		bool                       hasShrink{ false };
		bool                       hasCompress{ false };
		bool                       hasExpand{ false };
		// collide=1: MorphTo also TESObjectREFR::SetScale so Havok follows.
		// collide=0: visual nodes only. Unset uses INI ResizeCollision.
		std::int8_t                collide{ -1 };
		bool                       hasCollide{ false };
		bool                       hasDetach{ false };
		bool                       hasHp{ false };
		bool                       hasBreak{ false };
		bool                       hasMat{ false };
		bool                       hasLeak{ false };
		bool                       hasWeak{ false };
		bool                       hasResist{ false };
		bool                       startHidden{ false };
		bool                       emitBehind{ false };
		bool                       solid{ false };
		bool                       granular{ false };
		bool                       valid{ false };
	};

	[[nodiscard]] Tags ParseTags(std::string_view a_text);
	[[nodiscard]] bool NameLooksTagged(std::string_view a_name);
	// Swell / compress handles only. Break tiles and unrelated FLP: tags are not morphs.
	[[nodiscard]] bool LooksLikeMorph(std::string_view a_name);
	// Tile / segment / detach authoring names, including Segment_* without FLP:.
	[[nodiscard]] bool LooksLikeSegment(std::string_view a_name);
	// Rider seat bones. Not a break tile — CreatureMount walks these itself.
	[[nodiscard]] bool LooksLikeMount(std::string_view a_name);
	[[nodiscard]] std::uint32_t MaterialFromName(std::string_view a_name);

	[[nodiscard]] inline bool TagStartsFold(std::string_view a_name, std::string_view a_prefix)
	{
		if (a_name.size() < a_prefix.size()) {
			return false;
		}
		for (std::size_t i = 0; i < a_prefix.size(); ++i) {
			const auto a = static_cast<char>(std::tolower(static_cast<unsigned char>(a_name[i])));
			const auto b = static_cast<char>(std::tolower(static_cast<unsigned char>(a_prefix[i])));
			if (a != b) {
				return false;
			}
		}
		return true;
	}

	[[nodiscard]] inline bool TagContainsFold(std::string_view a_hay, std::string_view a_needle)
	{
		if (a_needle.empty() || a_hay.size() < a_needle.size()) {
			return false;
		}
		for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
			if (TagStartsFold(a_hay.substr(i), a_needle)) {
				return true;
			}
		}
		return false;
	}
}
