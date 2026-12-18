#pragma once

namespace ARC::LandSegments
{
	// Starfield pages planet terrain as BGSSurface::Block cells under
	// LoadedCellDB. TES / Papyrus / MaterialFx stay on the game thread.
	// Layout math runs on SFCF::Jobs. GPU SPH (FluidProbe) drinks the emit
	// queue. Workers never touch forms, cells, or the renderer.
	//
	// Vanilla oceans are a TESWaterForm height plane plus
	// TESObjectREFR::ProcessInWater (slot 0x10E) — not a volume. SwimTick
	// drives that same fake from the GPU lake/ocean cylinder so the
	// character controller actually swims inside simulated water. WaveField
	// then fakes crests / undertow / CA pooling on that same plane. While the
	// volume is live, TESWaterForm displacement / size / normals / flow are
	// driven from H+V (restored on detach). CreationRenderer's
	// WaterHeightOverridePlaceable (RTTI 841254, GPU column 482561) is a
	// StorageTable structured buffer, not a TES stamp — local crests ride
	// GPU foam + the shader chop instead.

	void Init();
	void Install();
	void Update(float a_seconds);
	void Clear();
}
