#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace ARC::VisualFx
{
	// Spell mods do not swap meshes. The delivery's mesh, FLP particles, and
	// MaterialID are the dry signal. Tags warp, overlay, and grade that art.
	//
	// Hydra is the geometry exception: heads are extra turrets of the same
	// spell (ForkHeads + Arc_Hazd_Hydra shell), not a reskin. They still
	// inherit MaterialID, overlays, and corruption filters.
	//
	// Starfield budget: one EFSH tint (PlayShader), NiAVObject scale/spin
	// on Conduit_* nodes, FLP::Emit overlays of the parent MaterialID,
	// modest TES projectile SetScale. No vertex-jitter shader, no unique
	// hydra_* / piercing_* meshes.

	struct Tone
	{
		float         scaleMul{ 1.0f };
		float         warpHz{ 0.0f };
		float         warpAmp{ 0.0f };
		float         sparkMul{ 1.0f };
		float         spiral{ 0.0f };
		float         instability{ 0.0f };
		float         hueJitter{ 0.0f };
		bool          hydraTurrets{ false };
		std::uint32_t overlayMat{ 0 };
	};

	void Update(float a_seconds);
	void Clear();

	[[nodiscard]] const Tone& Resolve();

	// 1 + warp, clamped. Conduit nodes and TES projectile scale.
	[[nodiscard]] float MeshScale();
	[[nodiscard]] float RodSpinMul();

	// EFSH lookup alias. Particles stay on the real MaterialID.
	[[nodiscard]] std::string GradeAlias(std::string_view a_material);

	// Parent-material particles, count scaled by sparkMul. Optional second
	// layer when overlayMat is set (chaos / sear), still not a new mesh.
	void Overlay(
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_mat,
		std::uint32_t       a_count,
		float               a_speed,
		float               a_lifetime = 0.0f);

	void OverlayBurst(const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_scale);

	// Throttled trail for plugin-flown rounds. No-ops when the tone is dry.
	// Twining pairs skip this: Twining::Tick emits Overlay at both strand
	// positions so a global one-shot cannot collapse the braid to one ribbon.
	void Trail(
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_mat);
}
