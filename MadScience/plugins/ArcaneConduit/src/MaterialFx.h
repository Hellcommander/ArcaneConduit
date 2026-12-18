#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

namespace RE
{
	class Actor;
	class TESObjectREFR;
}

namespace ARC::MaterialFx
{
	// CPU half of FLP::Catalog for every MaterialID: builtins, first-party
	// extras, and user-mod extras. Fluids are one family. Ice, metal, flesh,
	// paper, and hull plate use the same hooks. Incoming reagent vs mesh
	// mat= is Noita-like reaction on 3D tagged geometry, not a pixel grid.

	void Wound(RE::Actor* a_victim, float a_damage, std::uint32_t a_mat);

	// GPU debris. Solids still emit (shards/dust); count follows splitMin/Max.
	void EmitDebris(const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_scale);

	// Incoming reagent vs this mesh's mat=, then morph + tile HP. a_detach
	// splits tagged children (shards / tissue / thick visc).
	void Soak(RE::TESObjectREFR* a_ref, std::uint32_t a_mat, float a_energy, bool a_detach);

	// Floor blast: tile HP + ReactIncoming (not same-mat ReactRadius).
	void HitWorld(const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_radius, float a_energy);

	// OnDeath overlay + PhaseAction + optional residue puddle.
	// a_instability is 0–1+; phase gates on Catalog::phaseInstability when set.
	void AfterBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		std::uint32_t       a_mat,
		float               a_energy,
		float               a_instability);

	// Conductive / magnetic hop. Stream + yank toward nearby hostiles.
	void ArcChain(RE::Actor* a_caster, const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_energy);

	[[nodiscard]] float ShoveMul(std::uint32_t a_mat);
	[[nodiscard]] bool  WantsDetach(std::uint32_t a_mat);
	[[nodiscard]] float MergeEnergy(std::uint32_t a_mat, float a_addedMass);
	[[nodiscard]] float MergeInstability(std::uint32_t a_mat, float a_addedMass);

	void Update(float a_seconds);
	void Clear();
}
