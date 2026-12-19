#pragma once
#include <string_view>

namespace ARC::Arendeth
{
	// Match a compiled root and its direct impact branch, never a UI selection.
	constexpr const char* Sound(std::string_view root, std::string_view trigger, std::string_view child)
	{
		struct Cue { std::string_view root, trigger, child; const char* sound; };
		constexpr Cue cues[] = {
			{ "Rimeshard", "Shard Burst", "Rimeshard (echo)", "d2_em_crystal_hit" },
			{ "Ferro-Shard Bolt", "OnImpact", "Stone Spikes", "d2_em_jagged" },
			{ "Mass Driver Pellet", "OnImpact", "Quakefield", "d2_em_tremor" },
			{ "Void Needle", "OnImpact", "Darkwell", "d2_rfc_seed" },
			{ "Micro-Singularity Pellet", "OnImpact", "Singularity", "d2_rfc_anchor" },
			{ "Mass Driver Pellet", "OnImpact", "Gravity Well", "d2_rfc_link" },
			{ "Void Needle", "OnImpact", "Temporal Fracture", "d2_rfc_eject" },
			{ "Micro-Singularity Pellet", "OnImpact", "Vacuum Collapse", "d2_vdm_void_collapse" },
			{ "Arcbolt", "OnImpact", "Thunderfield", "d2_wm_rod" },
			{ "Rimeshard", "OnImpact", "Glacial Snare", "d2_wm_blackice" },
			{ "Stormfork", "OnImpact", "Stormweb", "d2_wm_sheet" },
			{ "Rimeshard", "OnImpact", "Cryobloom", "d2_wm_diamonddust" },
			{ "Rimeshard", "OnImpact", "Cryostorm", "d2_sel_frost_gale" },
			{ "Emberlance", "OnImpact", "Emberbloom", "d2_ban_fireburst" },
			{ "Water Bolt", "OnImpact", "Water Vortex", "d2_hyd_whirlpool" },
			{ "Shearwind", "OnImpact", "Gustbloom", "d2_swa_gale_burst" },
			{ "Acid Grenade", "Cluster Seed", "Acid Grenade (echo)", "d2_aat_burst" },
		};
		for (const auto& cue : cues) {
			if (cue.root == root && cue.trigger == trigger && cue.child == child) return cue.sound;
		}
		return nullptr;
	}
}
