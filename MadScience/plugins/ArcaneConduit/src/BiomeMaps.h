#pragma once

namespace ARC::BiomeMaps
{
	// Planet biome maps (Data\PlanetData\BiomeMaps\<planet>.biom) hold the
	// biome of every surface cell as a RUNTIME FormID. For this mod's biomes
	// that is 0xFE000000 | small-file index << 12 | local id, and the index
	// changes with the load order (0x015 through MO2, 0x007 on a direct
	// launch, 2026-12-05). A map written for another order names forms that do
	// not exist: the planet still generates, but as bare default terrain with
	// none of its own biome ("looks like a moon").
	//
	// Call once after data load, before any planet is visited. Every loose map
	// whose FE-prefixed biome IDs all share one index, and whose IDs name BIOM
	// forms under the index the mod has now, is rewritten to that index.
	// Files that already match, vanilla maps and maps of other mods are left
	// alone.
	void Remap();
}
