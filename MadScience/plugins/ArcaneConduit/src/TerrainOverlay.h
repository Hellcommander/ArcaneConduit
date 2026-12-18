#pragma once

#include <cstdint>
#include <string>

namespace RE
{
	class TESForm;
	class TESObjectREFR;
}

namespace ARC::TerrainOverlay
{
	// Overlay landing ground is BGSTerrainBlock::OverlayHeightModifier
	// (vtable REL::ID 408973) merging unique Arc_*Landing.btd files.
	// TES / Papyrus / MaterialFx stay on the game thread.
	//
	// Option A intercept: write_vfunc OverlayHeightModifier slots 3 and 4
	// (IDs 58101 / 58103). Those function bodies are overlay-unique.
	// Slot 4 height: `mov [rbx+rdx*2], ax` over edge² (128 >> lod).
	// rbx = *(*(a2+8)). Materials: `mov [r15+rdx*2], ax` from
	// *(*(a2+0x10)) / *(*(a2+0x18)), else packed at height+edge².
	// a1+8 / a1+0xC are signed cell XY. Apply (slot 2 / ID 54386) is
	// thiscall(this): zeros this+0x18 / this+0x20. Not detoured — that
	// body is also Continental/Ocean/Rerange/HeightAdjustment slot 2.
	// AlignmentModifier slot 2 is 57925. Slot 1 is ID 51641.
	//
	// Biome rules: LNAM unk80[0..6] landTexture/groundCover, ANAM unkF0[0..6]
	// landTexture/groundCover, BTPS 7×0x30 rows at +0x168 (CommonLib
	// unk160@0x160 stale; UV kept; scale/contrast/coverage/alt min/max;
	// TESTexture name at row+0x28 via SetOverlayBiomeNoise — ESM TX00..YX00),
	// NAM1 materialSwaps at +0x328 (LMSW, cap 8;
	// CommonLib materialSwaps@0x320 is stale and overlaps ONAM data*),
	// RNAM resourceGenerationData at +0x308 (RSGD, cap 8; CommonLib @0x300
	// stale), ONAM object swaps at +0x318 (OSWP / BGSObjectSwap, cap 8;
	// CommonLib unk310@0x310 stale), GNAM scatter (mask manager
	// ID 938340 via 136322; biome FormID → named MaskGroup; 0x54
	// formid+floats blobs; replace occupied only), KNAM
	// marker keywords (hashmap at BIOM+0x338,
	// 0x10 slots, next==-1 empty; 59076 wrap is MarkerKeywordData vtbl
	// at +0x10 plus heap BGSKeywordForm; replace existing slots only —
	// do not allocate MarkerKeywordData), INAM water (TESWaterForm* at
	// BIOM+0x3A0 — Load ID 59031; CommonLib water@0x398 is not the INAM
	// slot), and NNAM PatternStyle at BIOM+0x450 (Load ID 59031;
	// CommonLib patternStyle@0x448 is the BNAM bool byte, not PTST). Do
	// not read BGSBiome::climate (stale offset). Load PNAM owns unk2F0
	// (flora at +0x2F8). FNAM name is at +0x440; GNAM insert is gated by
	// BNAM at +0x448 and registered on mask manager 938340.
	// Sample 0 = −500 m; 4.5 m = u16 22042.
	//
	// OverlayGrid unique IDs 54392 / 58106 / 531957 are not tile inject:
	// slot 10 = inner 0x38 dtor (vtable-qwords=2, tail-jumps operator
	// delete 182799); slot 13 = unique 2-arg RTTI lookup of a FileID
	// BSTHashMap at this+0x10; slot 14 = .rdata type blob, not code.
	// OverlayGrid slots 0–9 share OverlayHeightModifier bodies; not hooked
	// (do not trampoline those bytes). BtdDataBlockHandle for-each is
	// planet-wide; not hooked. ContentPlacement unique slots are planet
	// gen; not hooked.
	//
	// Overlay tile-add: write_vfunc BGSPlanet::AddOverlayBlockFunctor
	// slot 1 only (ID 51691, unique). 4-arg thiscall; rax = new block.
	// After orig snapshots a2+0x40/0x44 and sets a main-thread flush flag.
	// TES / PlaceAtMe stay on the game thread: pending STAT recipes retry
	// when an Arc overlay landing cell fully loads, and on the plugin tick
	// after an overlay-block add. PlaceAtMe + SetPosition is the inject.
	// Kit STATs already in overlay Ext cells are ESM.
	//
	// Planet Genesis (not Option A): AlignmentModifier slot 4 ID 57929
	// writes u16 heights (edge 0x80>>lod) — unique write_vfunc. Slot 2
	// ID 57925 is clear/dtor only (same role as Apply 54386). Continental
	// slot3 57946 builds HeightMapBezier float grid at this+0x18
	// {float* data; int w; int h} — write_vfunc ContinentalModifier[3] only
	// (body also listed on OceanBiome[9]; do not trampoline bytes).
	// OceanBiome slot3 57950 fills the same layout from biome mask/coast
	// (gate DAT ~ bEnablePlanetOceanWater). ContentPlacement is
	// content/cleanup. Do not patch 54386.

	void Init();
	void Install();
	void Update(float a_seconds);

	[[nodiscard]] bool          Hooked() noexcept;
	[[nodiscard]] std::uint32_t Slot3Hits() noexcept;
	[[nodiscard]] std::uint32_t Slot4Hits() noexcept;
	[[nodiscard]] std::uint32_t ApplyHits() noexcept;
	[[nodiscard]] std::uint32_t LastBuffer() noexcept;
	[[nodiscard]] std::string   Describe();

	[[nodiscard]] bool          PlanetHeightHooked() noexcept;
	[[nodiscard]] std::uint32_t PlanetHeightHits() noexcept;
	[[nodiscard]] std::string   DescribePlanetHeight();
	bool                        SetPlanetHeightScale(float a_scale);
	[[nodiscard]] float         GetPlanetHeightScale();
	void                        ClearPlanetHeightScale();

	[[nodiscard]] bool          ContinentalHeightHooked() noexcept;
	[[nodiscard]] std::uint32_t ContinentalHeightHits() noexcept;
	[[nodiscard]] std::string   DescribeContinentalHeight();
	bool                        SetContinentalHeightScale(float a_scale);
	[[nodiscard]] float         GetContinentalHeightScale();
	void                        ClearContinentalHeightScale();

	[[nodiscard]] bool          OceanHeightHooked() noexcept;
	[[nodiscard]] std::uint32_t OceanHeightHits() noexcept;
	[[nodiscard]] std::string   DescribeOceanHeight();
	bool                        SetOceanHeightScale(float a_scale);
	[[nodiscard]] float         GetOceanHeightScale();
	void                        ClearOceanHeightScale();

	bool SetSculpt(float a_x, float a_y, float a_radius, float a_z);
	bool SetLayer(int a_header);
	void ClearSculpt();

	// asKind: ripple / rails / heave / dunes. Empty or unknown clears.
	bool SetMotion(const char* a_kind, float a_amp, float a_freq, float a_speed, float a_padR);
	void ClearMotion();
	// Cell-load: per-world landing preset (Arc_WRLD_<stem> or ArcWRLD<stem>), or none.
	void BindWorld(const char* a_worldEdid);

	bool          SetLandTexture(RE::TESForm* a_where, std::int32_t a_slot, RE::TESForm* a_ltex);
	RE::TESForm*  GetLandTexture(RE::TESForm* a_where, std::int32_t a_slot);
	bool          SetGroundCover(RE::TESForm* a_where, std::int32_t a_slot, RE::TESForm* a_gcvr);
	RE::TESForm*  GetGroundCover(RE::TESForm* a_where, std::int32_t a_slot);
	bool          SetAltLandTexture(RE::TESForm* a_where, std::int32_t a_slot, RE::TESForm* a_ltex);
	RE::TESForm*  GetAltLandTexture(RE::TESForm* a_where, std::int32_t a_slot);
	bool          SetAltGroundCover(RE::TESForm* a_where, std::int32_t a_slot, RE::TESForm* a_gcvr);
	RE::TESForm*  GetAltGroundCover(RE::TESForm* a_where, std::int32_t a_slot);
	bool          SetBiomePattern(
					 RE::TESForm* a_where,
					 std::int32_t a_slot,
					 float         a_scale,
					 float         a_contrast,
					 float         a_coverage,
					 float         a_altMin,
					 float         a_altMax);
	float         GetBiomeScale(RE::TESForm* a_where, std::int32_t a_slot);
	float         GetBiomeCoverage(RE::TESForm* a_where, std::int32_t a_slot);
	bool          SetBiomeNoise(RE::TESForm* a_where, std::int32_t a_slot, const char* a_path);
	std::string   GetBiomeNoise(RE::TESForm* a_where, std::int32_t a_slot);
	bool          SetMaterialSwap(RE::TESForm* a_where, std::int32_t a_index, RE::TESForm* a_lmsw);
	RE::TESForm*  GetMaterialSwap(RE::TESForm* a_where, std::int32_t a_index);
	std::int32_t  MaterialSwapCount(RE::TESForm* a_where);
	void          ClearMaterialSwaps(RE::TESForm* a_where);
	bool          SetResourceGen(RE::TESForm* a_where, std::int32_t a_index, RE::TESForm* a_rsgd);
	RE::TESForm*  GetResourceGen(RE::TESForm* a_where, std::int32_t a_index);
	std::int32_t  ResourceGenCount(RE::TESForm* a_where);
	void          ClearResourceGens(RE::TESForm* a_where);
	bool          SetObjectSwap(RE::TESForm* a_where, std::int32_t a_index, RE::TESForm* a_oswp);
	RE::TESForm*  GetObjectSwap(RE::TESForm* a_where, std::int32_t a_index);
	std::int32_t  ObjectSwapCount(RE::TESForm* a_where);
	void          ClearObjectSwaps(RE::TESForm* a_where);
	bool          SetScatter(
					 RE::TESForm* a_where,
					 std::int32_t a_mask,
					 std::int32_t a_index,
					 RE::TESForm* a_pkin,
					 float         a_density);
	RE::TESForm*  GetScatter(RE::TESForm* a_where, std::int32_t a_mask, std::int32_t a_index);
	float         GetScatterDensity(RE::TESForm* a_where, std::int32_t a_mask, std::int32_t a_index);
	std::int32_t  ScatterCount(RE::TESForm* a_where, std::int32_t a_mask);
	void          ClearScatter(RE::TESForm* a_where, std::int32_t a_mask);
	bool          SetMarker(RE::TESForm* a_where, std::int32_t a_index, RE::TESForm* a_kywd);
	RE::TESForm*  GetMarker(RE::TESForm* a_where, std::int32_t a_index);
	std::int32_t  MarkerCount(RE::TESForm* a_where);
	void          ClearMarkers(RE::TESForm* a_where);
	bool          SetWater(RE::TESForm* a_where, RE::TESForm* a_watr);
	RE::TESForm*  GetWater(RE::TESForm* a_where);
	bool          SetPatternStyle(RE::TESForm* a_where, RE::TESForm* a_style);
	RE::TESForm*  GetPatternStyle(RE::TESForm* a_where);
	std::string   DescribeBiome(RE::TESForm* a_where);

	bool          PlaceProp(RE::TESForm* a_base, float a_x, float a_y, float a_z, float a_yaw);
	void          BindProp(RE::TESObjectREFR* a_ref);
	void          ClearProps();
	[[nodiscard]] std::uint32_t PropCount() noexcept;

	// Tells the planet-wide generator hooks which planet the player is on, so
	// a planet with a shape entry gets its own terrain from the engine's
	// generator. Main thread; cheap when unchanged.
	void SetPlanet(std::string_view a_planetEditorID);
	[[nodiscard]] std::uint32_t PlanetShapeApplied();
}
