#pragma once

// FluidProbe — one-shot diagnostic that answers whether an SFSE plugin can run
// its own GPU compute work on Starfield's D3D12 device without destabilising
// the game.
//
// This is the first feasibility gate for GPU-simulated liquids. It deliberately
// proves the *host integration*, not the solver: a fluid solver is well
// understood, whereas sharing a device with a closed-source renderer is the part
// that can turn out to be impossible. Everything it creates is released before
// it returns, and it never touches the game's own command queue.
//
// See docs/SPEC-GPUFluid.md for what this does and does not establish.

namespace FLP
{
	// Runs the probe once, honouring [General] Enabled in FluidProbe.ini.
	void OnDataLoaded();
	void HandleSFSEMessage(std::uint32_t a_type, void* a_data);
}
