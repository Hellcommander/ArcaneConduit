#include "TerrainOverlay.h"
#include "WeaveTerrain.h"
#include "VmBridge.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <unordered_map>

#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/SigScan.h"

#include "RE/B/BGSAmbienceSet.h"
#include "RE/B/BGSBiome.h"
#include "RE/B/BGSGroundCover.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSLayeredMaterialSwap.h"
#include "RE/B/BGSObjectSwap.h"
#include "RE/B/BGSPlanetData.h"
#include "RE/B/BGSResourceGenerationData.h"
#include "RE/B/BGSSurfaceBlock.h"
#include "RE/B/BGSSurfacePatternStyle.h"
#include "RE/B/BGSSurfaceTree.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/IDs_VTABLE.h"
#include "RE/M/Misc.h"
#include "RE/S/Setting.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESClimate.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESGlobal.h"
#include "RE/T/TESLandTexture.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESWaterForm.h"
#include "RE/T/TESWorldSpace.h"

#include "REL/Relocation.h"
#include "REX/LOG.h"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <exception>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace ARC::TerrainOverlay
{
	namespace
	{
		bool g_enabled{ true };
		bool g_dump{ false };
		bool g_dumpPlanet{ false };
		bool g_hookGen{ true };
		bool g_installed{ false };
		std::unordered_set<std::uint32_t> g_dumpedWorlds;
		std::unordered_set<std::string>   g_dumpedStems;

		constexpr float         kZMin{ -500.0f };
		constexpr float         kZMax{ 1000.0f };
		constexpr int           kEdge{ 128 };
		constexpr int           kRes{ 384 };
		constexpr std::uint32_t kTileCount{ 128u * 128u };
		constexpr std::uint32_t kFullCount{ 384u * 384u };
		constexpr std::uint32_t kMaxProps{ 48 };
		constexpr std::uint32_t kMaxSwaps{ 8 };
		constexpr std::uint32_t kMaxRsgd{ 8 };
		constexpr std::uint32_t kMaxOnam{ 8 };
		constexpr std::uint32_t kMaxMarkers{ 8 };
		// Load ID 59031 pointer BSTArrays (size@+0, cap@+4, data@+8).
		// CommonLib resourceGenerationData@0x300 / unk310@0x310 /
		// materialSwaps@0x320 are 8 bytes early and overlap; use these.
		constexpr std::size_t kRnamOff{ 0x308 };
		constexpr std::size_t kOnamOff{ 0x318 };
		constexpr std::size_t kNam1Off{ 0x328 };
		constexpr std::size_t kMarkerMapOff{ 0x338 };
		constexpr std::size_t kInamOff{ 0x3A0 };
		constexpr std::size_t kNnamOff{ 0x450 };
		// Load ID 59031 BTPS: 7×0x30 rows at +0x168 (CommonLib unk160@0x160
		// is 8 bytes early). Floats 0..1C match SetOverlayBiomePattern;
		// TESTexture at +0x20 (name at +0x28). ESM TX00..YX00 (fourcc
		// TX00..YX00) call 47810 into row (YX00-tag)*0x30 texture.
		constexpr std::size_t kBtpsOff{ 0x168 };

		struct BtpsRow
		{
			float             uvU;
			float             uvV;
			float             scaleU;
			float             scaleV;
			float             contrast;
			float             coverage;
			float             altMin;
			float             altMax;
			void*             texVtbl;
			RE::BSFixedString textureName;
		};
		static_assert(sizeof(BtpsRow) == 0x30);

		[[nodiscard]] BtpsRow* BtpsRowAt(RE::BGSBiome* a_biom, std::int32_t a_slot)
		{
			if (!a_biom || a_slot < 0 || a_slot > 6) {
				return nullptr;
			}
			return reinterpret_cast<BtpsRow*>(
					   reinterpret_cast<char*>(a_biom) + kBtpsOff) +
			       a_slot;
		}

		template <class T>
		[[nodiscard]] RE::BSTArray<T*>& BiomFormArray(RE::BGSBiome* a_biom, std::size_t a_off)
		{
			return *reinterpret_cast<RE::BSTArray<T*>*>(
				reinterpret_cast<char*>(a_biom) + a_off);
		}

		[[nodiscard]] RE::TESForm* UntagForm(void* a_slot)
		{
			const auto v = reinterpret_cast<std::uintptr_t>(a_slot);
			if (!v) {
				return nullptr;
			}
			if (v & 1) {
				return RE::TESForm::LookupByID(static_cast<std::uint32_t>(v >> 1));
			}
			return reinterpret_cast<RE::TESForm*>(a_slot);
		}

		[[nodiscard]] bool IsOswpForm(RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}
			const auto t = static_cast<RE::FormType>(
				*reinterpret_cast<const std::uint8_t*>(
					reinterpret_cast<const char*>(a_form) + 0x2E));
			return t == RE::FormType::kOSWP;
		}

		// ESM GNAM is formid + 20 floats (84 = 0x54). Runtime MaskGroup
		// stores the same 0x54 blob by value (ID 136332 push; free uses
		// capacity*0x54). Density float[14], enabled float[15] (sfform
		// _pack_biom_gnam). Load PNAM owns BSTArray at +0x2F8 (unk2F0) —
		// flora, not scatter. FNAM name lives at biome+0x440; BNAM bool
		// at +0x448 gates GNAM insert. Groups are registered on global
		// mask manager ID 938340 via 136322 (hashmap at mgr+0x18 keyed by
		// biome FormID → 0x18 BiomeMaskNode of named MaskGroups). Replace
		// occupied slots only — do not allocate MaskGroup / ObjectGen.
		struct GnamBlob
		{
			std::uint32_t formID;
			float         f[20];
		};
		static_assert(sizeof(GnamBlob) == 0x54);

		struct MaskGroup
		{
			std::int32_t   refcount;
			std::int32_t   pad04;
			std::uint32_t  size;
			std::uint32_t  capacity;
			GnamBlob*      data;
			float          footprints[4];
			std::uint8_t   flag;
			std::uint8_t   pad29[7];
		};
		static_assert(sizeof(MaskGroup) == 0x30);

		struct MaskEntry
		{
			RE::BSFixedString name;
			MaskGroup*        group;
		};
		static_assert(sizeof(MaskEntry) == 0x10);

		struct BiomeMaskNode
		{
			std::int32_t  refcount;
			std::int32_t  pad04;
			std::uint32_t size;
			std::uint32_t capacity;
			MaskEntry*    data;
		};
		static_assert(sizeof(BiomeMaskNode) == 0x18);

		struct MaskHashEntry
		{
			std::uint32_t  formID;
			std::uint32_t  pad04;
			BiomeMaskNode* node;
			std::int32_t   next;
			std::int32_t   pad14;
		};
		static_assert(sizeof(MaskHashEntry) == 0x18);

		constexpr REL::ID kMaskManager{ 938340 };
		constexpr REL::ID kMaskHashFind{ 36524 };

		constexpr const char* kMasks[7]{
			"Base", "Solid", "FlatOuter", "FlatInner", "Talus", "Flow", "Path"
		};

		[[nodiscard]] bool IsScatterForm(RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}
			const auto id = a_form->GetFormID();
			if (id == 0 || id == 0xFFFFFFFFu) {
				return false;
			}
			const auto t = static_cast<RE::FormType>(
				*reinterpret_cast<const std::uint8_t*>(
					reinterpret_cast<const char*>(a_form) + 0x2E));
			return t == RE::FormType::kPKIN || t == RE::FormType::kLVLP ||
			       t == RE::FormType::kCONT || t == RE::FormType::kREFR;
		}

		[[nodiscard]] bool LooksLikeGnam(const GnamBlob* a_obj)
		{
			if (!a_obj || a_obj->formID == 0 || a_obj->formID == 0xFFFFFFFFu) {
				return false;
			}
			auto* form = RE::TESForm::LookupByID(a_obj->formID);
			if (!IsScatterForm(form)) {
				return false;
			}
			const float enabled = a_obj->f[15];
			const float density = a_obj->f[14];
			if (enabled != 0.0f && enabled != 1.0f) {
				return false;
			}
			return density >= 0.0f && density <= 8.0f;
		}

		[[nodiscard]] BiomeMaskNode* FindBiomeMaskNode(RE::BGSBiome* a_biom)
		{
			if (!a_biom) {
				return nullptr;
			}
			REL::Relocation<void**> slot{ kMaskManager };
			auto* mgr = slot ? *slot : nullptr;
			if (!mgr) {
				return nullptr;
			}
			auto* map = reinterpret_cast<char*>(mgr) + 0x18;
			const auto formID = a_biom->GetFormID();
			using FindFn = std::uint64_t (*)(void*, const std::uint32_t*);
			REL::Relocation<FindFn> find{ kMaskHashFind };
			const auto it = find.get()(map, &formID);
			const auto end = *reinterpret_cast<std::uint64_t*>(
				reinterpret_cast<char*>(mgr) + 0x30);
			if (it == end) {
				return nullptr;
			}
			auto* table = *reinterpret_cast<MaskHashEntry**>(
				reinterpret_cast<char*>(mgr) + 0x28);
			if (!table) {
				return nullptr;
			}
			return table[it].node;
		}

		[[nodiscard]] MaskGroup* FindMask(RE::BGSBiome* a_biom, std::int32_t a_mask)
		{
			if (!a_biom || a_mask < 0 || a_mask > 6) {
				return nullptr;
			}
			auto* node = FindBiomeMaskNode(a_biom);
			if (!node || !node->data) {
				return nullptr;
			}
			const char* want = kMasks[a_mask];
			for (std::uint32_t i = 0; i < node->size; ++i) {
				auto& e = node->data[i];
				if (!e.group) {
					continue;
				}
				const char* n = e.name.c_str();
				if (n && n[0] && std::strcmp(n, want) == 0) {
					return e.group;
				}
			}
			return nullptr;
		}

		[[nodiscard]] GnamBlob* ScatterSlot(MaskGroup* a_group, std::uint32_t a_index)
		{
			if (!a_group || !a_group->data || a_index >= a_group->size) {
				return nullptr;
			}
			auto* blob = &a_group->data[a_index];
			return LooksLikeGnam(blob) ? blob : nullptr;
		}

		[[nodiscard]] GnamBlob* ScatterSlotRaw(MaskGroup* a_group, std::uint32_t a_index)
		{
			if (!a_group || !a_group->data || a_index >= a_group->size) {
				return nullptr;
			}
			return &a_group->data[a_index];
		}

		// KNAM: BGSBiome Load jump-table index 9 (BNAM-relative). Hashmap at
		// this+0x338, 0x10 slots, next==-1 empty. 59076 inserts a 0x20 wrap
		// (MarkerKeywordData vtbl at +0x10, heap BGSKeywordForm at +0x18,
		// sizeof 0x30). Scalar deleting dtor 59037 is 0x10. Replace-only —
		// do not allocate MarkerKeywordData.
		struct MarkerSlot
		{
			void*         ptr;
			std::int32_t next;
			std::int32_t index;
		};
		static_assert(sizeof(MarkerSlot) == 0x10);

		struct MarkerMap
		{
			void*         unk00;
			MarkerSlot*   table;
			std::uint64_t size;
			std::uint64_t unk18;
		};
		static_assert(sizeof(MarkerMap) == 0x20);

		struct MarkerWrap
		{
			std::uint32_t        key;
			std::uint32_t        pad;
			std::uint64_t        unk08;
			void*                 vtbl;
			RE::BGSKeywordForm*   kwda;
		};
		static_assert(sizeof(MarkerWrap) == 0x20);

		struct MarkerTiny
		{
			void*               vtbl;
			RE::BGSKeywordForm* kwda;
		};
		static_assert(sizeof(MarkerTiny) == 0x10);

		struct MarkerView
		{
			MarkerWrap*         wrap{ nullptr };
			RE::BGSKeywordForm* kwda{ nullptr };
		};

		[[nodiscard]] const void* MarkerVtbl()
		{
			return reinterpret_cast<const void*>(
				REL::Relocation<std::uintptr_t>{
					RE::VTABLE::BGSBiome__MarkerKeywordData[0] }
					.address());
		}

		[[nodiscard]] bool IsKeywordForm(RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}
			const auto id = a_form->GetFormID();
			if (id == 0 || id == 0xFFFFFFFFu) {
				return false;
			}
			const auto t = static_cast<RE::FormType>(
				*reinterpret_cast<const std::uint8_t*>(
					reinterpret_cast<const char*>(a_form) + 0x2E));
			return t == RE::FormType::kKYWD;
		}

		[[nodiscard]] bool LooksLikeHeapPtr(const void* a_ptr)
		{
			const auto u = reinterpret_cast<std::uintptr_t>(a_ptr);
			return u > 0x10000ull && (u >> 47) == 0;
		}

		[[nodiscard]] MarkerView ParseMarker(void* a_ptr)
		{
			MarkerView view;
			if (!a_ptr) {
				return view;
			}
			const void* want = MarkerVtbl();
			if (!want) {
				return view;
			}
			auto* wrap = static_cast<MarkerWrap*>(a_ptr);
			if (wrap->vtbl == want && wrap->kwda) {
				view.wrap = wrap;
				view.kwda = wrap->kwda;
				return view;
			}
			auto* tiny = static_cast<MarkerTiny*>(a_ptr);
			if (tiny->vtbl == want && tiny->kwda) {
				view.kwda = tiny->kwda;
			}
			return view;
		}

		[[nodiscard]] MarkerMap* MarkerMapOf(RE::BGSBiome* a_biom)
		{
			if (!a_biom) {
				return nullptr;
			}
			return reinterpret_cast<MarkerMap*>(
				reinterpret_cast<char*>(a_biom) + kMarkerMapOff);
		}

		[[nodiscard]] RE::TESForm* KeywordAt(RE::BGSKeywordForm* a_kwda, std::uint32_t a_index)
		{
			if (!a_kwda || a_index >= a_kwda->keywords.size()) {
				return nullptr;
			}
			auto* k = a_kwda->keywords[a_index];
			return IsKeywordForm(k) ? k : nullptr;
		}

		[[nodiscard]] RE::TESForm* MarkerType(const MarkerView& a_view)
		{
			if (a_view.wrap) {
				auto* byId = RE::TESForm::LookupByID(a_view.wrap->key);
				if (IsKeywordForm(byId)) {
					return byId;
				}
				auto* asPtr = *reinterpret_cast<RE::TESForm**>(a_view.wrap);
				if (LooksLikeHeapPtr(asPtr) && IsKeywordForm(asPtr)) {
					return asPtr;
				}
			}
			return KeywordAt(a_view.kwda, 0);
		}

		[[nodiscard]] MarkerView MarkerSlotAt(RE::BGSBiome* a_biom, std::uint32_t a_index)
		{
			MarkerView empty;
			auto* map = MarkerMapOf(a_biom);
			if (!map || !map->table || map->size == 0 || map->size > 64) {
				return empty;
			}
			std::uint32_t seen{ 0 };
			for (std::uint64_t i = 0; i < map->size; ++i) {
				auto& slot = map->table[i];
				if (slot.next == -1) {
					continue;
				}
				auto view = ParseMarker(slot.ptr);
				if (!view.kwda) {
					continue;
				}
				if (seen == a_index) {
					return view;
				}
				++seen;
				if (seen >= kMaxMarkers) {
					break;
				}
			}
			return empty;
		}

		[[nodiscard]] std::uint32_t OccupiedMarkers(RE::BGSBiome* a_biom)
		{
			auto* map = MarkerMapOf(a_biom);
			if (!map || !map->table || map->size == 0 || map->size > 64) {
				return 0;
			}
			std::uint32_t n{ 0 };
			for (std::uint64_t i = 0; i < map->size; ++i) {
				auto& slot = map->table[i];
				if (slot.next == -1) {
					continue;
				}
				if (ParseMarker(slot.ptr).kwda) {
					++n;
					if (n >= kMaxMarkers) {
						break;
					}
				}
			}
			return n;
		}

		void DisableMarker(const MarkerView& a_view)
		{
			if (a_view.wrap) {
				auto* byId = RE::TESForm::LookupByID(a_view.wrap->key);
				if (IsKeywordForm(byId)) {
					a_view.wrap->key = 0;
					a_view.wrap->pad = 0;
				} else {
					auto* asPtr = *reinterpret_cast<RE::TESForm**>(a_view.wrap);
					if (LooksLikeHeapPtr(asPtr) && IsKeywordForm(asPtr)) {
						*reinterpret_cast<RE::TESForm**>(a_view.wrap) = nullptr;
					}
				}
			}
			if (a_view.kwda && a_view.kwda->keywords.size() > 0) {
				a_view.kwda->keywords[0] = nullptr;
			}
		}

		bool WriteMarkerType(const MarkerView& a_view, RE::BGSKeyword* a_kywd)
		{
			bool wrote{ false };
			if (a_view.wrap) {
				auto* byId = RE::TESForm::LookupByID(a_view.wrap->key);
				if (IsKeywordForm(byId)) {
					a_view.wrap->key = a_kywd->GetFormID();
					a_view.wrap->pad = 0;
					wrote = true;
				} else {
					auto* asPtr = *reinterpret_cast<RE::TESForm**>(a_view.wrap);
					if (LooksLikeHeapPtr(asPtr) && IsKeywordForm(asPtr)) {
						*reinterpret_cast<RE::TESForm**>(a_view.wrap) = a_kywd;
						wrote = true;
					}
				}
			}
			if (!wrote && a_view.kwda && a_view.kwda->keywords.size() > 0) {
				a_view.kwda->keywords[0] = a_kywd;
				wrote = true;
			}
			return wrote;
		}

		[[nodiscard]] bool IsWaterForm(RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}
			const auto id = a_form->GetFormID();
			if (id == 0 || id == 0xFFFFFFFFu) {
				return false;
			}
			const auto t = static_cast<RE::FormType>(
				*reinterpret_cast<const std::uint8_t*>(
					reinterpret_cast<const char*>(a_form) + 0x2E));
			return t == RE::FormType::kWATR;
		}

		[[nodiscard]] RE::TESForm** InamSlot(RE::BGSBiome* a_biom)
		{
			if (!a_biom) {
				return nullptr;
			}
			return reinterpret_cast<RE::TESForm**>(
				reinterpret_cast<char*>(a_biom) + kInamOff);
		}

		[[nodiscard]] RE::TESForm* InamWater(RE::BGSBiome* a_biom)
		{
			auto* slot = InamSlot(a_biom);
			if (!slot) {
				return nullptr;
			}
			return IsWaterForm(*slot) ? *slot : nullptr;
		}

		[[nodiscard]] bool IsPatternStyleForm(RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}
			const auto id = a_form->GetFormID();
			if (id == 0 || id == 0xFFFFFFFFu) {
				return false;
			}
			const auto t = static_cast<RE::FormType>(
				*reinterpret_cast<const std::uint8_t*>(
					reinterpret_cast<const char*>(a_form) + 0x2E));
			return t == RE::FormType::kPTST;
		}

		[[nodiscard]] RE::TESForm** NnamSlot(RE::BGSBiome* a_biom)
		{
			if (!a_biom) {
				return nullptr;
			}
			return reinterpret_cast<RE::TESForm**>(
				reinterpret_cast<char*>(a_biom) + kNnamOff);
		}

		[[nodiscard]] RE::TESForm* NnamStyle(RE::BGSBiome* a_biom)
		{
			auto* slot = NnamSlot(a_biom);
			if (!slot) {
				return nullptr;
			}
			return IsPatternStyleForm(*slot) ? *slot : nullptr;
		}

		constexpr std::size_t   kSlot3{ 3 };
		constexpr std::size_t   kSlot4{ 4 };
		constexpr std::size_t   kAddOverlaySlot{ 1 };
		constexpr std::size_t   kAlignSlot4{ 4 };
		constexpr std::size_t   kContinentalSlot3{ 3 };
		constexpr std::size_t   kOceanSlot3{ 3 };

		using OverlayFn = void (*)(void* a_self, void* a_a1, void* a_a2, void* a_a3);
		using AddOverlayFn = void* (*)(void* a_self, void* a_a1, void* a_a2, void* a_a3);
		using AlignFn = void (*)(void* a_self, void* a_a1, void* a_a2, void* a_a3);
		using ContinentalFn = void (*)(void* a_self);

		OverlayFn                  g_origSlot3{ nullptr };
		OverlayFn                  g_origSlot4{ nullptr };
		AddOverlayFn               g_origAddOverlay{ nullptr };
		AlignFn                    g_origAlign4{ nullptr };
		ContinentalFn              g_origContinental3{ nullptr };
		ContinentalFn              g_origOcean3{ nullptr };
		std::atomic<bool>          g_hooked{ false };
		std::atomic<bool>          g_blockHooked{ false };
		std::atomic<bool>          g_alignHooked{ false };
		std::atomic<bool>          g_continentalHooked{ false };
		std::atomic<bool>          g_oceanHooked{ false };
		std::atomic<std::uint32_t> g_slot3Hits{ 0 };
		std::atomic<std::uint32_t> g_slot4Hits{ 0 };
		std::atomic<std::uint32_t> g_applyHits{ 0 };
		std::atomic<std::uint32_t> g_blockHits{ 0 };
		std::atomic<std::uint32_t> g_alignHits{ 0 };
		std::atomic<std::uint32_t> g_continentalHits{ 0 };
		std::atomic<std::uint32_t> g_oceanHits{ 0 };
		std::atomic<std::int32_t>  g_lastBlockX{ 0 };
		std::atomic<std::int32_t>  g_lastBlockY{ 0 };
		std::atomic<bool>          g_needFlush{ false };
		std::atomic<std::uint32_t> g_lastBuf{ 0 };
		std::atomic<std::uint32_t> g_dumpLeft{ 8 };
		std::atomic<std::int32_t>  g_lastCellX{ 0 };
		std::atomic<std::int32_t>  g_lastCellY{ 0 };
		std::atomic<std::uint32_t> g_lastEdge{ 0 };
		std::atomic<std::uint32_t> g_lastMatHits{ 0 };
		std::atomic<std::uint16_t> g_lastMat{ 0 };
		std::atomic<std::uint32_t> g_planetLastBuf{ 0 };
		std::atomic<std::uint32_t> g_planetLastEdge{ 0 };
		std::atomic<std::int32_t>  g_planetLastCellX{ 0 };
		std::atomic<std::int32_t>  g_planetLastCellY{ 0 };
		std::atomic<std::uint32_t> g_continentalLastN{ 0 };
		std::atomic<std::int32_t>  g_continentalLastW{ 0 };
		std::atomic<std::int32_t>  g_continentalLastH{ 0 };
		std::atomic<std::uint32_t> g_oceanLastN{ 0 };
		std::atomic<std::int32_t>  g_oceanLastW{ 0 };
		std::atomic<std::int32_t>  g_oceanLastH{ 0 };
		std::mutex                 g_planetLock;
		float                      g_planetScale{ 1.0f };
		float                      g_planetBias{ 0.0f };
		float                      g_continentalScale{ 1.0f };
		float                      g_oceanScale{ 1.0f };

		enum class SculptMode : std::uint8_t
		{
			kNone,
			kFlat,
			kDisk
		};

		struct Sculpt
		{
			SculptMode mode{ SculptMode::kNone };
			float      x{ 0 };
			float      y{ 0 };
			float      r{ 0 };
			float      z{ 4.5f };
			std::uint16_t mat{ 0 };
			bool          paintMat{ false };
		};

		std::mutex g_sculptLock;
		Sculpt     g_sculpt{};

		enum class MotionKind : std::uint8_t
		{
			kNone,
			kRipple,
			kRails,
			kHeave,
			kDunes
		};

		struct WaveMotion
		{
			MotionKind kind{ MotionKind::kNone };
			float      amp{ 0 };
			float      freq{ 0.1f };
			float      speed{ 0.4f };
			float      padR{ 40.0f };
		};

		struct MotionPreset
		{
			const char* stem;
			MotionKind   kind;
			float        amp;
			float        freq;
			float        speed;
			float        padR;
		};

		constexpr MotionPreset kMotionPresets[]{
			{ "VeilNursery", MotionKind::kHeave, 0.45f, 0.05f, 0.20f, 44.0f },
			{ "Patchwork", MotionKind::kHeave, 0.70f, 0.10f, 0.40f, 40.0f },
			{ "Hollowmere", MotionKind::kHeave, 0.55f, 0.08f, 0.18f, 40.0f },
			{ "Fluxmere", MotionKind::kRipple, 1.10f, 0.11f, 0.45f, 40.0f },
			{ "InversionSea", MotionKind::kRipple, 1.30f, 0.08f, 0.35f, 40.0f },
			{ "Railspan", MotionKind::kRails, 1.60f, 0.09f, 0.55f, 40.0f },
			{ "Stormspire", MotionKind::kHeave, 0.80f, 0.12f, 0.70f, 40.0f },
			{ "Conflux", MotionKind::kHeave, 0.65f, 0.09f, 0.30f, 40.0f },
			{ "Sandsea", MotionKind::kDunes, 0.90f, 0.07f, 0.25f, 42.0f },
			{ "Clockwork", MotionKind::kRails, 0.60f, 0.15f, 0.30f, 40.0f },
			{ "Synthgrid", MotionKind::kRails, 0.50f, 0.14f, 0.35f, 40.0f },
			{ "Skylands", MotionKind::kHeave, 0.75f, 0.06f, 0.22f, 40.0f },
			{ "Pyrezero", MotionKind::kHeave, 0.40f, 0.06f, 0.12f, 40.0f },
			{ "Bladeworld", MotionKind::kRails, 0.85f, 0.13f, 0.40f, 40.0f },
			{ "Watcherwake", MotionKind::kHeave, 0.90f, 0.07f, 0.16f, 40.0f },
			{ "Lospoiean", MotionKind::kHeave, 0.70f, 0.06f, 0.22f, 40.0f },
			{ "Ruincity", MotionKind::kHeave, 0.65f, 0.08f, 0.20f, 40.0f },
		};

		WaveMotion                g_motion{};
		std::atomic<std::uint32_t> g_motionHits{ 0 };

		[[nodiscard]] MotionKind ParseMotionKind(std::string_view a_kind)
		{
			if (a_kind == "ripple") {
				return MotionKind::kRipple;
			}
			if (a_kind == "rails") {
				return MotionKind::kRails;
			}
			if (a_kind == "heave") {
				return MotionKind::kHeave;
			}
			if (a_kind == "dunes") {
				return MotionKind::kDunes;
			}
			return MotionKind::kNone;
		}

		[[nodiscard]] WaveMotion PresetForStem(std::string_view a_stem)
		{
			for (const auto& preset : kMotionPresets) {
				if (a_stem == preset.stem) {
					return WaveMotion{
						preset.kind, preset.amp, preset.freq, preset.speed, preset.padR
					};
				}
			}
			return {};
		}

		struct PendingProp
		{
			std::uint32_t form{ 0 };
			float         x{ 0 };
			float         y{ 0 };
			float         z{ 4.5f };
			float         yaw{ 0 };
			std::uint8_t  tries{ 0 };
		};

		std::mutex              g_propLock;
		std::deque<PendingProp> g_pendingProps;
		std::vector<std::uint32_t> g_props;

		struct PlanetKnob
		{
			const char* plugin;
			const char* engine;
			enum class Kind : std::uint8_t
			{
				kBool,
				kFloat,
				kInt,
				kUInt
			} kind;
		};

		constexpr PlanetKnob kPlanetKnobs[]{
			{ "bAllowProcGenOnOverlays", "bAllowProcGenOnOverlays:ProcGen", PlanetKnob::Kind::kBool },
			{ "bDisableProcGen", "bDisableProcGen:ProcGen", PlanetKnob::Kind::kBool },
			{ "bDisableContinentalLayer", "bDisableContinentalLayer:ContinentalLayer", PlanetKnob::Kind::kBool },
			{ "bOverrideHeightRange", "bOverrideHeightRange:Terrain", PlanetKnob::Kind::kBool },
			{ "bPlanetContentEnabled", "bPlanetContentEnabled:Planet", PlanetKnob::Kind::kBool },
			{ "bEnablePlanetOceanWater", "bEnablePlanetOceanWater:Planet", PlanetKnob::Kind::kBool },
			{ "bAllowSurfaceTreeGenerationSave", "bAllowSurfaceTreeGenerationSave:Planet", PlanetKnob::Kind::kBool },
			{ "bReuseOverlayTextureIndex", "bReuseOverlayTextureIndex:Terrain", PlanetKnob::Kind::kBool },
			{ "fTerrainMinHeight", "fTerrainMinHeight:Terrain", PlanetKnob::Kind::kFloat },
			{ "fTerrainMaxHeight", "fTerrainMaxHeight:Terrain", PlanetKnob::Kind::kFloat },
			{ "fDefaultTerrainZMin", "fDefaultTerrainZMin:Terrain", PlanetKnob::Kind::kFloat },
			{ "fDefaultTerrainZMax", "fDefaultTerrainZMax:Terrain", PlanetKnob::Kind::kFloat },
			{ "uOverlayMergeZoneSize", "uOverlayMergeZoneSize:Overlays", PlanetKnob::Kind::kUInt },
			{ "uProcGenMaximumCellRequestsPerIteration", "uProcGenMaximumCellRequestsPerIteration:ProcGen", PlanetKnob::Kind::kUInt },
			{ "iSurfaceTreeGenerationSeed", "iSurfaceTreeGenerationSeed:Planet", PlanetKnob::Kind::kInt },
			{ "iPlanetContentManagerSeed", "iPlanetContentManagerSeed:Planet", PlanetKnob::Kind::kInt },
			{ "bUsePlanetContentManagerTestSeed", "bUsePlanetContentManagerTestSeed:Planet", PlanetKnob::Kind::kBool },
			{ "iPlanetContentManagerTestSeed", "iPlanetContentManagerTestSeed:Planet", PlanetKnob::Kind::kInt },
			{ "bGenerateRandomFlipAndRotationOfPatterns", "bGenerateRandomFlipAndRotationOfPatterns:Planet", PlanetKnob::Kind::kBool },
			{ "bBlendCurveEnablePerlinNoise", "bBlendCurveEnablePerlinNoise:Terrain", PlanetKnob::Kind::kBool },
			{ "bBlendCurveEnableBlueNoise", "bBlendCurveEnableBlueNoise:Terrain", PlanetKnob::Kind::kBool },
			{ "fBlendCurveFrequency", "fBlendCurveFrequency:Terrain", PlanetKnob::Kind::kFloat },
			{ "fBlendCurveMagnitude", "fBlendCurveMagnitude:Terrain", PlanetKnob::Kind::kFloat },
			{ "iBlendCurvePerlinNoiseSeed", "iBlendCurvePerlinNoiseSeed:Terrain", PlanetKnob::Kind::kInt },
			{ "iBlendCurveBlueNoiseKernel0", "iBlendCurveBlueNoiseKernel0:Terrain", PlanetKnob::Kind::kInt },
			{ "iBlendCurveBlueNoiseKernel1", "iBlendCurveBlueNoiseKernel1:Terrain", PlanetKnob::Kind::kInt },
			{ "bPlanetAutoWater", "bPlanetAutoWater:Planet", PlanetKnob::Kind::kBool },
			{ "bUseMaxBlockWaterHeight", "bUseMaxBlockWaterHeight:Planet", PlanetKnob::Kind::kBool },
			{ "fPlanetOceanHeight", "fPlanetOceanHeight:Planet", PlanetKnob::Kind::kFloat },
			{ "uDefaultEditorTerrainWidthInCells", "uDefaultEditorTerrainWidthInCells:Terrain", PlanetKnob::Kind::kUInt },
			{ "uDefaultGameTerrainWidthInCells", "uDefaultGameTerrainWidthInCells:Terrain", PlanetKnob::Kind::kUInt },
			{ "uPlanetBiomMapFaceDim", "uPlanetBiomMapFaceDim:Planet", PlanetKnob::Kind::kUInt },
			{ "uPlanetSurfaceMapPrecision", "uPlanetSurfaceMapPrecision:Planet", PlanetKnob::Kind::kUInt },
			{ "fObjectMapMinPct", "fObjectMapMinPct:ProcGen", PlanetKnob::Kind::kFloat },
			{ "fProcGenFootprintDitheringScale", "fProcGenFootprintDitheringScale:ProcGen", PlanetKnob::Kind::kFloat },
		};

		[[nodiscard]] std::uint16_t EncodeHeight(float a_z)
		{
			const float span = kZMax - kZMin;
			float t = (a_z - kZMin) / span;
			if (t < 0.0f) {
				t = 0.0f;
			}
			if (t > 1.0f) {
				t = 1.0f;
			}
			return static_cast<std::uint16_t>(t * 65535.0f + 0.5f);
		}

		[[nodiscard]] float DecodeHeight(std::uint16_t a_h)
		{
			return kZMin + (static_cast<float>(a_h) / 65535.0f) * (kZMax - kZMin);
		}

		// Memory checks for the generator hooks. These run on the IOManager thread for
		// every terrain tile of every planet, and VirtualQuery costs milliseconds per
		// call in this process (big address space): with 5-7 of them per tile the hooks
		// kept the single IOManager thread busy during planet loads (cdb, 2026-12-13).
		// Guarded first/last-byte probes give the same answer for the heap buffers
		// read here at a fraction of the cost.
		[[nodiscard]] bool PlausibleRange(const void* a_ptr, std::size_t a_bytes) noexcept
		{
			const auto addr = reinterpret_cast<std::uintptr_t>(a_ptr);
			return addr >= 0x10000 && a_bytes && addr + a_bytes > addr &&
			       addr + a_bytes - 1 <= 0x7FFFFFFFFFFF;
		}

		[[nodiscard]] bool ProbeRead(const void* a_ptr, std::size_t a_bytes) noexcept
		{
			if (!PlausibleRange(a_ptr, a_bytes)) {
				return false;
			}
			const auto* p = static_cast<const volatile std::uint8_t*>(a_ptr);
			__try {
				(void)p[0];
				(void)p[a_bytes - 1];
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		// An atomic OR with 0 is a real write that changes nothing, so read-only pages
		// fault (caught here) and a concurrent writer to the same byte is not undone.
		[[nodiscard]] bool ProbeWrite(void* a_ptr, std::size_t a_bytes) noexcept
		{
			if (!PlausibleRange(a_ptr, a_bytes)) {
				return false;
			}
			auto* p = static_cast<volatile char*>(a_ptr);
			__try {
				_InterlockedOr8(p, 0);
				_InterlockedOr8(p + (a_bytes - 1), 0);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		// a_mbi is no longer filled (kept so call sites stay unchanged); use Writable()
		// when the caller needs to know it may write.
		[[nodiscard]] bool Readable(void* a_ptr, std::size_t a_bytes, MEMORY_BASIC_INFORMATION& a_mbi)
		{
			(void)a_mbi;
			return a_ptr && ProbeRead(a_ptr, a_bytes);
		}

		[[nodiscard]] void* LoadPtr(void* a_base, std::size_t a_off)
		{
			MEMORY_BASIC_INFORMATION mbi{};
			if (!Readable(a_base, a_off + sizeof(void*), mbi)) {
				return nullptr;
			}
			return *reinterpret_cast<void**>(static_cast<std::uint8_t*>(a_base) + a_off);
		}

		[[nodiscard]] std::int32_t LoadI32(void* a_base, std::size_t a_off)
		{
			MEMORY_BASIC_INFORMATION mbi{};
			if (!Readable(a_base, a_off + sizeof(std::int32_t), mbi)) {
				return 0;
			}
			return *reinterpret_cast<std::int32_t*>(static_cast<std::uint8_t*>(a_base) + a_off);
		}

		[[nodiscard]] bool Writable(void* a_ptr, std::size_t a_bytes)
		{
			return a_ptr && ProbeRead(a_ptr, a_bytes) && ProbeWrite(a_ptr, a_bytes);
		}

		[[nodiscard]] std::uint16_t EncodeOverlayMat(int a_header)
		{
			if (a_header <= 0) {
				return 0;
			}
			const int idx = a_header - 1;
			if (idx < 0 || idx > 4) {
				return 0;
			}
			return static_cast<std::uint16_t>(7 << (3 * idx));
		}

		[[nodiscard]] bool Slot4Materials(
			void*           a2,
			std::uint16_t*  a_height,
			std::uint32_t   a_edge,
			std::uint16_t*& a_m)
		{
			a_m = nullptr;
			if (!a_height || !a_edge) {
				return false;
			}
			const auto n = a_edge * a_edge;
			const auto bytes = static_cast<std::size_t>(n) * 2;
			for (const std::size_t off : { std::size_t{ 0x10 }, std::size_t{ 0x18 } }) {
				auto* inner = LoadPtr(a2, off);
				auto* data = LoadPtr(inner, 0);
				if (!data || data == a_height) {
					continue;
				}
				if (Writable(data, bytes)) {
					a_m = static_cast<std::uint16_t*>(data);
					return true;
				}
			}
			if (Writable(a_height, bytes * 2)) {
				a_m = a_height + n;
				return true;
			}
			return false;
		}

		[[nodiscard]] std::uint8_t LoadU8(void* a_base, std::size_t a_off)
		{
			MEMORY_BASIC_INFORMATION mbi{};
			if (!Readable(a_base, a_off + 1, mbi)) {
				return 0;
			}
			return *reinterpret_cast<std::uint8_t*>(static_cast<std::uint8_t*>(a_base) + a_off);
		}

		[[nodiscard]] std::uint32_t EdgeFromKind(std::uint8_t a_kind)
		{
			if (a_kind >= 1 && a_kind <= 4) {
				return kEdge >> (a_kind - 1);
			}
			return kEdge;
		}

		// Slot 4 (ID 58103): dest height is u16[edge²] at *(*(a2+8)).
		// Inner loop is `mov [rbx+rdx*2], ax` with edge 128 >> (kind-1).
		// a2[0] is that kind byte. a1+8 / a1+0xC are signed cell XY.
		[[nodiscard]] bool Slot4Height(
			void*           a1,
			void*           a2,
			std::uint16_t*& a_h,
			std::uint32_t&  a_edge,
			std::int32_t&   a_cellX,
			std::int32_t&   a_cellY)
		{
			a_h = nullptr;
			a_edge = 0;
			a_cellX = 0;
			a_cellY = 0;
			auto* inner = LoadPtr(a2, 8);
			if (!inner) {
				return false;
			}
			auto* data = LoadPtr(inner, 0);
			if (!data) {
				return false;
			}
			MEMORY_BASIC_INFORMATION mag{};
			if (Readable(data, 4, mag) && std::memcmp(data, "BTDB", 4) == 0) {
				return false;
			}
			a_edge = EdgeFromKind(LoadU8(a2, 0));
			if (!a_edge) {
				a_edge = kEdge;
			}
			const auto bytes = static_cast<std::size_t>(a_edge) * a_edge * 2;
			if (!Writable(data, bytes)) {
				a_edge = kEdge;
				if (!Writable(data, kTileCount * 2)) {
					return false;
				}
			}
			a_h = static_cast<std::uint16_t*>(data);
			a_cellX = LoadI32(a1, 8);
			a_cellY = LoadI32(a1, 0x0C);
			if (a_cellX < -8 || a_cellX > 8 || a_cellY < -8 || a_cellY > 8) {
				a_cellX = 0;
				a_cellY = 0;
			}
			return true;
		}

		void PaintPlane(
			std::uint16_t* a_p,
			std::uint32_t  a_edge,
			std::int32_t   a_cellX,
			std::int32_t   a_cellY,
			const Sculpt&  a_sculpt,
			std::uint16_t  a_code,
			bool           a_disk)
		{
			const int edge = static_cast<int>(a_edge);
			if (!a_p || edge <= 0) {
				return;
			}
			if (!a_disk || (a_edge != kEdge && a_edge != kRes)) {
				const auto n = a_edge * a_edge;
				for (std::uint32_t i = 0; i < n; ++i) {
					a_p[i] = a_code;
				}
				return;
			}
			const float r2 = a_sculpt.r * a_sculpt.r;
			const int originX = a_edge == kRes ? -kEdge : a_cellX * edge;
			const int originY = a_edge == kRes ? -kEdge : a_cellY * edge;
			for (int y = 0; y < edge; ++y) {
				const float wy = static_cast<float>(originY + y);
				const float dy = wy - a_sculpt.y;
				for (int x = 0; x < edge; ++x) {
					const float wx = static_cast<float>(originX + x);
					const float dx = wx - a_sculpt.x;
					if (dx * dx + dy * dy <= r2) {
						a_p[y * edge + x] = a_code;
					}
				}
			}
		}

		// Per-world landing motion: additive time wave on one resolved slot-4
		// cell plane. Sample coords are overlay Ext samples (cell * edge + i);
		// the pad disk around (50, 50) stays at kit height.
		void ApplyMotion(
			std::uint16_t*    a_h,
			std::uint32_t     a_edge,
			std::int32_t      a_cellX,
			std::int32_t      a_cellY,
			const WaveMotion& a_motion)
		{
			if (!a_h || a_edge == 0 || a_motion.kind == MotionKind::kNone) {
				return;
			}
			const float t = static_cast<float>(GetTickCount64()) * 0.001f * a_motion.speed;
			const float pad2 = a_motion.padR * a_motion.padR;
			const float amp = a_motion.amp;
			const float freq = a_motion.freq;
			const int   edge = static_cast<int>(a_edge);
			for (int y = 0; y < edge; ++y) {
				const float wy = static_cast<float>(a_cellY * edge + y);
				const float dy = wy - 50.0f;
				for (int x = 0; x < edge; ++x) {
					const float wx = static_cast<float>(a_cellX * edge + x);
					const float dx = wx - 50.0f;
					if (dx * dx + dy * dy <= pad2) {
						continue;
					}
					float add = 0.0f;
					switch (a_motion.kind) {
					case MotionKind::kRipple:
						add = amp * std::sin(std::hypot(wx, wy) * freq + t);
						break;
					case MotionKind::kRails:
						{
							const float lane = std::sin(wx * freq * 3.4f + t);
							add = amp * lane * lane;
							break;
						}
					case MotionKind::kHeave:
						{
							const float d = std::hypot(dx, dy);
							add = amp * std::sin(t) * (1.0f - std::exp(-d * 0.025f));
							break;
						}
					case MotionKind::kDunes:
						add = amp * std::sin(wx * freq + t) +
						      amp * 0.4f * std::sin(wy * freq * 0.35f + t * 0.6f);
						break;
					default:
						break;
					}
					const auto i = static_cast<std::uint32_t>(y * edge + x);
					a_h[i] = EncodeHeight(DecodeHeight(a_h[i]) + add);
				}
			}
			g_motionHits.fetch_add(1, std::memory_order_relaxed);
		}

		// OverlayHeightModifier slot 4 reads the generation context and its
		// +0x50 lookup key (1.16.244). Neither is inherently a WRLD. Accept
		// only an actual TESWorldSpace primary vtable, including streamed
		// worlds that have never been the player world.
		std::uintptr_t worldTable{},cellTable{};
		unsigned DirectWorld(void* context,bool overlay) noexcept {
			if(!worldTable || !PlausibleRange(context,sizeof(void*))) return 0;
			__try {
				auto* candidate=context;
				for(unsigned i=0;i<(overlay?2u:1u);++i) {
					if(i) {
						if(!PlausibleRange(context,0x58)) break;
						candidate=*reinterpret_cast<void**>(static_cast<char*>(context)+0x50);
					}
					if((reinterpret_cast<std::uintptr_t>(candidate)&7u) || !PlausibleRange(candidate,sizeof(void*))) continue;
					// A generation job can also carry a native cell. Check both
					// vtables before reading a form ID, even during streaming.
					if(cellTable && *static_cast<std::uintptr_t*>(candidate)==cellTable) {
						if(!PlausibleRange(candidate,sizeof(RE::TESObjectCELL))) continue;
						candidate=static_cast<RE::TESObjectCELL*>(candidate)->cellWorldspace;
					}
					if(!(reinterpret_cast<std::uintptr_t>(candidate)&7u) && PlausibleRange(candidate,sizeof(RE::TESWorldSpace)) &&
						*static_cast<std::uintptr_t*>(candidate)==worldTable)
						return static_cast<RE::TESWorldSpace*>(candidate)->GetFormID();
				}
			} __except(EXCEPTION_EXECUTE_HANDLER) {return 0;}
			return 0;
		}

		void AfterOverlay(void* a_self, void* a_a1, void* a_a2, int a_slot)
		{
			Sculpt     sculpt;
			WaveMotion motion;
			{
				std::lock_guard lock{ g_sculptLock };
				sculpt = g_sculpt;
				motion = g_motion;
			}
			std::uint16_t* height{ nullptr };
			std::uint16_t* mats{ nullptr };
			std::uint32_t edge{ 0 };
			std::int32_t cellX{ 0 };
			std::int32_t cellY{ 0 };
			const bool resolved =
				a_slot == 4 && Slot4Height(a_a1, a_a2, height, edge, cellX, cellY);
			if (resolved) {
				g_lastBuf.store(edge * edge, std::memory_order_relaxed);
				g_lastEdge.store(edge, std::memory_order_relaxed);
				g_lastCellX.store(cellX, std::memory_order_relaxed);
				g_lastCellY.store(cellY, std::memory_order_relaxed);
				if (Slot4Materials(a_a2, height, edge, mats)) {
					g_lastMat.store(1, std::memory_order_relaxed);
				} else {
					g_lastMat.store(0, std::memory_order_relaxed);
				}
			}
			if (g_dump && g_dumpLeft.fetch_sub(1, std::memory_order_relaxed) > 0) {
				REX::INFO(
					"[TerrainOverlay] overlay slot {} this {:#x} a1 {:#x} a2 {:#x} "
					"h {:#x} m {:#x} edge {} cell {},{} sculpt {} mat {}",
					a_slot,
					reinterpret_cast<std::uintptr_t>(a_self),
					reinterpret_cast<std::uintptr_t>(a_a1),
					reinterpret_cast<std::uintptr_t>(a_a2),
					reinterpret_cast<std::uintptr_t>(height),
					reinterpret_cast<std::uintptr_t>(mats),
					edge,
					cellX,
					cellY,
					static_cast<int>(sculpt.mode),
					static_cast<int>(sculpt.paintMat));
			}
			if (!resolved) {
				return;
			}
			const bool disk = sculpt.mode == SculptMode::kDisk;
			bool painted = false;
			if (sculpt.mode != SculptMode::kNone) {
				PaintPlane(
					height, edge, cellX, cellY, sculpt, EncodeHeight(sculpt.z), disk);
				painted = true;
			} else if (motion.kind != MotionKind::kNone) {
				ApplyMotion(height, edge, cellX, cellY, motion);
			}
			if (sculpt.paintMat && mats) {
				PaintPlane(mats, edge, cellX, cellY, sculpt, sculpt.mat, disk);
				g_lastMatHits.fetch_add(1, std::memory_order_relaxed);
				painted = true;
			}
			if (LoadU8(a_a2,0)>=1 && LoadU8(a_a2,0)<=4 && edge==EdgeFromKind(LoadU8(a_a2,0))) {
				const auto context=LoadPtr(a_a1,0);
				WeaveTerrain::heights.Publish(LoadI32(a_a1,8),LoadI32(a_a1,0x0C),edge,height,context,a_self,DirectWorld(context,true),
					context && PlausibleRange(context,0x58) ? LoadPtr(context,0x50):nullptr);
			}
			if (painted) {
				g_applyHits.fetch_add(1, std::memory_order_relaxed);
			}
		}

		void HookedSlot3(void* a_self, void* a_a1, void* a_a2, void* a_a3)
		{
			g_slot3Hits.fetch_add(1, std::memory_order_relaxed);
			if (g_origSlot3) {
				g_origSlot3(a_self, a_a1, a_a2, a_a3);
			}
			AfterOverlay(a_self, a_a1, a_a2, 3);
		}

		void HookedSlot4(void* a_self, void* a_a1, void* a_a2, void* a_a3)
		{
			g_slot4Hits.fetch_add(1, std::memory_order_relaxed);
			if (g_origSlot4) {
				g_origSlot4(a_self, a_a1, a_a2, a_a3);
			}
			AfterOverlay(a_self, a_a1, a_a2, 4);
		}

		void AfterAddOverlay(void* a_self, void* a_a1, void* a_a2, void* a_result)
		{
			const auto blockX = LoadI32(a_a2, 0x40);
			const auto blockY = LoadI32(a_a2, 0x44);
			g_lastBlockX.store(blockX, std::memory_order_relaxed);
			g_lastBlockY.store(blockY, std::memory_order_relaxed);
			g_needFlush.store(true, std::memory_order_release);
			if (g_dump && g_dumpLeft.fetch_sub(1, std::memory_order_relaxed) > 0) {
				REX::INFO(
					"[TerrainOverlay] AddOverlayBlock this {:#x} a1 {:#x} a2 {:#x} "
					"result {:#x} xy {},{} a1+28 {}",
					reinterpret_cast<std::uintptr_t>(a_self),
					reinterpret_cast<std::uintptr_t>(a_a1),
					reinterpret_cast<std::uintptr_t>(a_a2),
					reinterpret_cast<std::uintptr_t>(a_result),
					blockX,
					blockY,
					LoadI32(a_a1, 0x28));
			}
		}

		void* HookedAddOverlayBlock(void* a_self, void* a_a1, void* a_a2, void* a_a3)
		{
			g_blockHits.fetch_add(1, std::memory_order_relaxed);
			void* result{ nullptr };
			if (g_origAddOverlay) {
				result = g_origAddOverlay(a_self, a_a1, a_a2, a_a3);
			}
			AfterAddOverlay(a_self, a_a1, a_a2, result);
			return result;
		}

		void ScalePlanetHeights(std::uint16_t* a_h, std::uint32_t a_edge, float a_scale, float a_bias)
		{
			if (!a_h || !a_edge || (a_scale == 1.0f && a_bias == 0.0f)) {
				return;
			}
			// ENAM −500/1000: code 0 → −500 m; mid-code ≈ 0 m.
			constexpr float kMidCode{ 500.0f * 65535.0f / 1500.0f };
			const auto n = a_edge * a_edge;
			for (std::uint32_t i = 0; i < n; ++i) {
				const float v = static_cast<float>(a_h[i]);
				const float out = kMidCode + (v - kMidCode) * a_scale + a_bias;
				const float clamped = std::clamp(out, 0.0f, 65535.0f);
				a_h[i] = static_cast<std::uint16_t>(clamped);
			}
		}

		void ShapeAlignedTile(std::uint16_t* a_h, std::uint32_t a_edge);

		void AfterPlanetAlign(void* a_self, void* a_a1, void* a_a2, void* a_a3)
		{
			(void)a_a3;
			float scale{ 1.0f };
			float bias{ 0.0f };
			{
				std::lock_guard lock{ g_planetLock };
				scale = g_planetScale;
				bias = g_planetBias;
			}
			std::uint16_t* height{ nullptr };
			std::uint32_t edge{ 0 };
			std::int32_t cellX{ 0 };
			std::int32_t cellY{ 0 };
			// Alignment slot4 (a1=cell, a2=tile) matches Overlay slot4 CC.
			if (!Slot4Height(a_a1, a_a2, height, edge, cellX, cellY)) {
				return;
			}
			g_planetLastBuf.store(edge * edge, std::memory_order_relaxed);
			g_planetLastEdge.store(edge, std::memory_order_relaxed);
			g_planetLastCellX.store(cellX, std::memory_order_relaxed);
			g_planetLastCellY.store(cellY, std::memory_order_relaxed);
			ScalePlanetHeights(height, edge, scale, bias);
			ShapeAlignedTile(height, edge);
			if (LoadU8(a_a2,0)>=1 && LoadU8(a_a2,0)<=4 && edge==EdgeFromKind(LoadU8(a_a2,0))) {
				const auto context=LoadPtr(a_a1,0);
				WeaveTerrain::heights.Publish(LoadI32(a_a1,8),LoadI32(a_a1,0x0C),edge,height,context,a_self,DirectWorld(context,false));
			}
			if (g_dumpPlanet && g_dumpLeft.fetch_sub(1, std::memory_order_relaxed) > 0) {
				REX::INFO(
					"[TerrainOverlay] planet align4 h {:#x} edge {} cell {},{} "
					"scale {:.3f} bias {:.1f}",
					reinterpret_cast<std::uintptr_t>(height),
					edge,
					cellX,
					cellY,
					scale,
					bias);
			}
		}

		void HookedAlignSlot4(void* a_self, void* a_a1, void* a_a2, void* a_a3)
		{
			g_alignHits.fetch_add(1, std::memory_order_relaxed);
			if (g_origAlign4) {
				g_origAlign4(a_self, a_a1, a_a2, a_a3);
			}
			AfterPlanetAlign(a_self, a_a1, a_a2, a_a3);
		}

		// --- Per-planet shaping of the game's own generator ----------------------
		//
		// A real planet (one with a .biom biome map) is generated by the engine:
		// streaming, LOD and collision are its job. These hooks sit on its
		// planet-wide height stages, so the shape can be ours per planet. The
		// transforms work on the grid's own range because the unit of the
		// HeightMapBezier floats is not established yet.
		enum class ShapeKind : std::uint8_t
		{
			kNone,
			kScarp,  // terraces: flat benches split by sharp steps
		};

		struct PlanetShape
		{
			std::string_view planet;    // PNDT EditorID
			ShapeKind        kind;
			float            steps;     // terrace count across the height range (continental stage)
			float            strength;  // 0 = engine shape, 1 = fully ours
			float            benchMeters;  // terrace height at the tile stage
			std::string_view world;     // EditorID of the planet's landing world
			// Relief at the tile stage: heights are stretched around reliefRefMeters
			// by this factor before benches are cut (absolute, so tiles still meet).
			// Foldwake's generated ground spans only about -18..+1 m (bot run
			// ship_field_20261205-104611), too low for 6 m benches to show.
			float            relief{ 1.0f };
			float            reliefRefMeters{ 0.0f };  // about the landing pad's ground height
		};

		constexpr PlanetShape kPlanetShapes[]{
			{ "Arc_Pndt_Foldwake", ShapeKind::kScarp, 7.0f, 0.85f, 7.0f, "ArcWRLDFoldwakeLanding", 5.0f, -8.0f },
		};

		// Door arm: a door onto a shaped planet arms its shape on activation, so the
		// tiles generated during the load that door starts are shaped too. The
		// per-tick SetPlanet() would clear it while the player is still in the
		// departure cell, so the arm holds until the planet resolves or times out.
		std::atomic<const PlanetShape*> g_doorShape{ nullptr };
		std::atomic<std::uint64_t>      g_doorShapeUntilMs{ 0 };
		constexpr std::uint64_t         kDoorArmMs = 120000;

		std::atomic<const PlanetShape*> g_planetShape{ nullptr };
		const PlanetShape*              g_forcedShape{ nullptr };  // set once at Init
		std::atomic<std::uint32_t>      g_shapeApplied{ 0 };
		std::atomic<int>                g_shapeLogLeft{ 16 };

		// Landing-world FormID of each shaped planet, filled at Init (main thread)
		// and only read afterwards.
		std::uint32_t                   g_shapeWorld[std::size(kPlanetShapes)]{};
		std::atomic<std::uint64_t>      g_shapeArmCheckMs{ 0 };
		std::atomic<std::uint32_t>      g_tilesShaped{ 0 };
		std::atomic<std::uint32_t>      g_tilesUnshaped{ 0 };

		// The shape normally follows the player's planet, set from the game tick.
		// That is too late for the first tiles: a load door or a landing generates
		// them while the tick is paused and the planet is still unknown, and they
		// would stay the engine's shape next to shaped ones streamed in later. So a
		// generator thread that finds no shape looks at the world the player's
		// cell belongs to (already the destination during a door load) and arms
		// the shape itself. Read-only, checked reads; at most ten times a second.
		[[nodiscard]] const PlanetShape* ArmedShape()
		{
			if (const auto* shape = g_planetShape.load(std::memory_order_acquire)) {
				return shape;
			}
			const auto now = ::GetTickCount64();
			auto       last = g_shapeArmCheckMs.load(std::memory_order_relaxed);
			if (now - last < 100 || !g_shapeArmCheckMs.compare_exchange_strong(last, now, std::memory_order_relaxed)) {
				return nullptr;
			}
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* cell = player ? static_cast<RE::TESObjectCELL*>(LoadPtr(player, offsetof(RE::TESObjectREFR, parentCell))) : nullptr;
			MEMORY_BASIC_INFORMATION mbi{};
			if (!cell || !Readable(cell, sizeof(RE::TESObjectCELL), mbi)) {
				return nullptr;
			}
			auto* world = cell->GetWorldSpace();
			if (!world) {
				return nullptr;
			}
			const auto worldID = static_cast<RE::TESForm*>(world)->GetFormID();
			for (std::size_t i = 0; i < std::size(kPlanetShapes); ++i) {
				if (g_shapeWorld[i] && g_shapeWorld[i] == worldID) {
					const PlanetShape* expected = nullptr;
					if (g_planetShape.compare_exchange_strong(expected, &kPlanetShapes[i], std::memory_order_acq_rel)) {
						REX::INFO("[PlanetShape] generator shape armed early for {} (player's cell is in {}).",
							kPlanetShapes[i].planet, kPlanetShapes[i].world);
					}
					return &kPlanetShapes[i];
				}
			}
			return nullptr;
		}

		[[nodiscard]] const PlanetShape* FindPlanetShape(std::string_view a_planet) noexcept
		{
			for (const auto& shape : kPlanetShapes) {
				if (shape.planet == a_planet) {
					return &shape;
				}
			}
			return nullptr;
		}

		void ShapeGrid(const PlanetShape& a_shape, float* a_data, std::uint32_t a_n)
		{
			float lo = a_data[0];
			float hi = a_data[0];
			for (std::uint32_t i = 1; i < a_n; ++i) {
				lo = (std::min)(lo, a_data[i]);
				hi = (std::max)(hi, a_data[i]);
			}
			const float range = hi - lo;
			if (!(range > 1e-6f) || !std::isfinite(range)) {
				return;
			}
			if (a_shape.kind == ShapeKind::kScarp) {
				const float step = range / (std::max)(1.0f, a_shape.steps);
				for (std::uint32_t i = 0; i < a_n; ++i) {
					const float t = (a_data[i] - lo) / step;
					const float bench = std::floor(t);
					// Flat bench for most of each step, then a steep rise.
					const float rise = std::clamp((t - bench - 0.8f) / 0.2f, 0.0f, 1.0f);
					const float shaped = lo + (bench + rise) * step;
					a_data[i] += (shaped - a_data[i]) * a_shape.strength;
				}
			}
			g_shapeApplied.fetch_add(1, std::memory_order_relaxed);
		}

		// Tile stage (AlignmentModifier slot 4): the u16 heights of one terrain
		// tile, the last word before the mesh is built, so a sharp step survives
		// here (anything done to the continental grid comes out smoothed, and the
		// mod's planets have no continental stage at all). Benches are cut at
		// absolute heights, so neighbouring tiles agree along their shared edge.
		// Codes follow SFBK ENAM -500/1000: metres = code * 1500 / 65535 - 500.
		void ShapeAlignedTile(std::uint16_t* a_h, std::uint32_t a_edge)
		{
			if (!a_h || !a_edge) {
				return;
			}
			const auto* shape = ArmedShape();
			if (!shape || shape->kind != ShapeKind::kScarp || !(shape->benchMeters > 0.01f)) {
				if (g_tilesUnshaped.fetch_add(1, std::memory_order_relaxed) == 0) {
					REX::INFO("[PlanetShape] tile stage ran with no planet shape (engine shape kept).");
				}
				return;
			}
			constexpr float kMetresPerCode = 1500.0f / 65535.0f;
			const float     step = shape->benchMeters;
			const float     relief = (std::max)(0.1f, shape->relief);
			const float     ref = shape->reliefRefMeters;
			const auto      n = a_edge * a_edge;
			float           lo = 1e9f;
			float           hi = -1e9f;
			for (std::uint32_t i = 0; i < n; ++i) {
				if (a_h[i] == 0) {
					continue;  // code 0 (-500 m) = no ground sample; stretching it made pits
				}
				const float raw = static_cast<float>(a_h[i]) * kMetresPerCode - 500.0f;
				lo = (std::min)(lo, raw);
				hi = (std::max)(hi, raw);
				// Full relief near the pad height only. Further away the stretch
				// eases off and the result stays within kReliefCap of the reference:
				// x5 on raw ground 370 m above the pad pinned tiles to the +1000 m
				// ceiling and gave walls and boundaries (in game 2026-12-05).
				constexpr float kReliefCore = 12.0f;
				constexpr float kReliefCap = 120.0f;
				const float     d = raw - ref;
				const float     ad = std::fabs(d);
				float           stretched = ad <= kReliefCore ? ad * relief
				                                              : kReliefCore * relief + (ad - kReliefCore) * 1.2f;
				stretched = (std::min)(stretched, kReliefCap);
				// Never move ground more than kMaxShift from the engine's own height:
				// tiles pushed far outside the generator's range came out invisible
				// or broken in game (the engine's tile bounds are from the raw data).
				constexpr float kMaxShift = 10.0f;  // 25 m still left distant LOD glitched (user, 2026-12-05 22:40)
				const float metres = std::clamp(ref + std::copysign(stretched, d), raw - kMaxShift, raw + kMaxShift);
				const float t = metres / step;
				const float bench = std::floor(t);
				// Flat bench for most of each step, then a steep rise.
				const float rise = std::clamp((t - bench - 0.8f) / 0.2f, 0.0f, 1.0f);
				const float shaped = (bench + rise) * step;
				const float out = metres + (shaped - metres) * shape->strength;
				a_h[i] = static_cast<std::uint16_t>(std::clamp((out + 500.0f) / kMetresPerCode, 0.0f, 65535.0f));
			}
			if (g_tilesShaped.fetch_add(1, std::memory_order_relaxed) < 3) {
				REX::INFO("[PlanetShape] tile shaped for {}: edge {}, heights {:.1f}..{:.1f} m, relief x{:.1f}, benches of {:.1f} m.",
					shape->planet, a_edge, lo, hi, relief, step);
			}
			g_shapeApplied.fetch_add(1, std::memory_order_relaxed);
		}

		// Logged without the dump flag (a few lines per session): which planet the
		// generator ran for and what the grid looked like.
		void LogPlanetStage(const char* a_stage, const PlanetShape* a_shape, const float* a_data, int a_w, int a_h)
		{
			if (g_shapeLogLeft.fetch_sub(1, std::memory_order_relaxed) <= 0) {
				return;
			}
			float       lo = a_data[0];
			float       hi = a_data[0];
			const auto  n = static_cast<std::uint32_t>(a_w) * static_cast<std::uint32_t>(a_h);
			for (std::uint32_t i = 1; i < n; ++i) {
				lo = (std::min)(lo, a_data[i]);
				hi = (std::max)(hi, a_data[i]);
			}
			REX::INFO("[PlanetShape] {} stage ran: grid {}x{} range {:.3f}..{:.3f}, planet shape {}.",
				a_stage, a_w, a_h, lo, hi, a_shape ? a_shape->planet : std::string_view{ "none (engine shape kept)" });
		}

		void AfterContinental(void* a_self)
		{
			float scale{ 1.0f };
			{
				std::lock_guard lock{ g_planetLock };
				scale = g_continentalScale;
			}
			// HeightMapBezier at this+0x18: { float* data; int w; int h }
			auto* grid = LoadPtr(a_self, 0x18);
			if (!grid) {
				return;
			}
			auto* data = static_cast<float*>(LoadPtr(grid, 0));
			const auto w = LoadI32(grid, 8);
			const auto h = LoadI32(grid, 0x0C);
			if (!data || w <= 0 || h <= 0 || w > 4096 || h > 4096) {
				return;
			}
			const auto n = static_cast<std::uint32_t>(w) * static_cast<std::uint32_t>(h);
			if (!Writable(data, static_cast<std::size_t>(n) * sizeof(float))) {
				return;
			}
			g_continentalLastN.store(n, std::memory_order_relaxed);
			g_continentalLastW.store(w, std::memory_order_relaxed);
			g_continentalLastH.store(h, std::memory_order_relaxed);
			if (scale != 1.0f) {
				for (std::uint32_t i = 0; i < n; ++i) {
					data[i] *= scale;
				}
			}
			const auto* shape = g_planetShape.load(std::memory_order_acquire);
			LogPlanetStage("continental", shape, data, w, h);
			if (shape) {
				ShapeGrid(*shape, data, n);
			}
			if (g_dumpPlanet && g_dumpLeft.fetch_sub(1, std::memory_order_relaxed) > 0) {
				REX::INFO(
					"[TerrainOverlay] continental slot3 grid {:#x} data {:#x} "
					"{}x{} scale {:.3f}",
					reinterpret_cast<std::uintptr_t>(grid),
					reinterpret_cast<std::uintptr_t>(data),
					w,
					h,
					scale);
			}
		}

		void HookedContinentalSlot3(void* a_self)
		{
			g_continentalHits.fetch_add(1, std::memory_order_relaxed);
			if (g_origContinental3) {
				g_origContinental3(a_self);
			}
			AfterContinental(a_self);
		}

		void AfterOcean(void* a_self)
		{
			float scale{ 1.0f };
			{
				std::lock_guard lock{ g_planetLock };
				scale = g_oceanScale;
			}
			// Same HeightMapBezier layout as Continental (mask/coast floats).
			auto* grid = LoadPtr(a_self, 0x18);
			if (!grid) {
				return;
			}
			auto* data = static_cast<float*>(LoadPtr(grid, 0));
			const auto w = LoadI32(grid, 8);
			const auto h = LoadI32(grid, 0x0C);
			if (!data || w <= 0 || h <= 0 || w > 4096 || h > 4096) {
				return;
			}
			const auto n = static_cast<std::uint32_t>(w) * static_cast<std::uint32_t>(h);
			if (!Writable(data, static_cast<std::size_t>(n) * sizeof(float))) {
				return;
			}
			g_oceanLastN.store(n, std::memory_order_relaxed);
			g_oceanLastW.store(w, std::memory_order_relaxed);
			g_oceanLastH.store(h, std::memory_order_relaxed);
			LogPlanetStage("ocean", g_planetShape.load(std::memory_order_acquire), data, w, h);
			if (scale != 1.0f) {
				for (std::uint32_t i = 0; i < n; ++i) {
					data[i] *= scale;
				}
			}
			if (g_dumpPlanet && g_dumpLeft.fetch_sub(1, std::memory_order_relaxed) > 0) {
				REX::INFO(
					"[TerrainOverlay] ocean slot3 grid {:#x} data {:#x} "
					"{}x{} scale {:.3f}",
					reinterpret_cast<std::uintptr_t>(grid),
					reinterpret_cast<std::uintptr_t>(data),
					w,
					h,
					scale);
			}
		}

		void HookedOceanSlot3(void* a_self)
		{
			g_oceanHits.fetch_add(1, std::memory_order_relaxed);
			if (g_origOcean3) {
				g_origOcean3(a_self);
			}
			AfterOcean(a_self);
		}

		void InstallOverlayHooks()
		{
			if (!g_hookGen || g_hooked.load(std::memory_order_acquire)) {
				return;
			}
			if (!SFCF::Sig::AddressLibraryPresent()) {
				REX::WARN("[TerrainOverlay] Address Library not present; overlay gen hook skipped.");
				return;
			}
			try {
				REL::Relocation<std::uintptr_t> vtable{
					RE::VTABLE::BGSTerrainBlock__OverlayHeightModifier[0]
				};
				const auto addr = vtable.address();
				if (!addr) {
					REX::WARN("[TerrainOverlay] OverlayHeightModifier vtable null.");
				} else {
					g_origSlot3 = reinterpret_cast<OverlayFn>(
						vtable.write_vfunc(kSlot3, &HookedSlot3));
					g_origSlot4 = reinterpret_cast<OverlayFn>(
						vtable.write_vfunc(kSlot4, &HookedSlot4));
					if (!g_origSlot3 || !g_origSlot4) {
						REX::WARN(
							"[TerrainOverlay] overlay slot 3/4 write_vfunc empty "
							"({:#x} / {:#x}).",
							reinterpret_cast<std::uintptr_t>(g_origSlot3),
							reinterpret_cast<std::uintptr_t>(g_origSlot4));
					} else {
						g_hooked.store(true, std::memory_order_release);
						REX::INFO(
							"[TerrainOverlay] overlay gen hooked write_vfunc slots 3/4 "
							"(IDs 58101/58103). Apply 54386 bytes not patched.");
					}
				}
			} catch (const std::exception& e) {
				REX::WARN("[TerrainOverlay] overlay gen hook failed: {}", e.what());
			}
			try {
				REL::Relocation<std::uintptr_t> vtable{
					RE::VTABLE::BGSPlanet____AddOverlayBlockFunctor[0]
				};
				if (!vtable.address()) {
					REX::WARN("[TerrainOverlay] AddOverlayBlockFunctor vtable null.");
					return;
				}
				g_origAddOverlay = reinterpret_cast<AddOverlayFn>(
					vtable.write_vfunc(kAddOverlaySlot, &HookedAddOverlayBlock));
				if (!g_origAddOverlay) {
					REX::WARN(
						"[TerrainOverlay] AddOverlayBlockFunctor slot 1 "
						"write_vfunc empty.");
					return;
				}
				g_blockHooked.store(true, std::memory_order_release);
				REX::INFO(
					"[TerrainOverlay] AddOverlayBlockFunctor slot 1 write_vfunc "
					"(ID 51691). Slot 0 dtor 37284 is shared; not patched.");
			} catch (const std::exception& e) {
				REX::WARN(
					"[TerrainOverlay] AddOverlayBlockFunctor hook failed: {}",
					e.what());
			}
		}

		void InstallPlanetHeightHooks()
		{
			if (!g_alignHooked.load(std::memory_order_acquire)) {
				try {
					REL::Relocation<std::uintptr_t> vtable{
						RE::VTABLE::BGSTerrainBlock__AlignmentModifier[0]
					};
					if (!vtable.address()) {
						REX::WARN("[TerrainOverlay] AlignmentModifier vtable null.");
					} else {
						g_origAlign4 = reinterpret_cast<AlignFn>(
							vtable.write_vfunc(kAlignSlot4, &HookedAlignSlot4));
						if (!g_origAlign4) {
							REX::WARN(
								"[TerrainOverlay] AlignmentModifier slot 4 write_vfunc empty.");
						} else {
							g_alignHooked.store(true, std::memory_order_release);
							REX::INFO(
								"[TerrainOverlay] planet Genesis hooked AlignmentModifier "
								"slot 4 write_vfunc (ID 57929). Slot 2 57925 is clear-only; "
								"Apply 54386 bytes not patched.");
						}
					}
				} catch (const std::exception& e) {
					REX::WARN(
						"[TerrainOverlay] AlignmentModifier hook failed: {}", e.what());
				}
			}

			if (g_continentalHooked.load(std::memory_order_acquire)) {
				return;
			}
			try {
				REL::Relocation<std::uintptr_t> vtable{
					RE::VTABLE::BGSTerrainBlock__ContinentalModifier[0]
				};
				if (!vtable.address()) {
					REX::WARN("[TerrainOverlay] ContinentalModifier vtable null.");
					return;
				}
				g_origContinental3 = reinterpret_cast<ContinentalFn>(
					vtable.write_vfunc(kContinentalSlot3, &HookedContinentalSlot3));
				if (!g_origContinental3) {
					REX::WARN(
						"[TerrainOverlay] ContinentalModifier slot 3 write_vfunc empty.");
					return;
				}
				g_continentalHooked.store(true, std::memory_order_release);
				REX::INFO(
					"[TerrainOverlay] planet Genesis hooked ContinentalModifier "
					"slot 3 write_vfunc (ID 57946 HeightMapBezier). Shared body "
					"also on OceanBiome[9] — bytes not trampolined.");
			} catch (const std::exception& e) {
				REX::WARN(
					"[TerrainOverlay] ContinentalModifier hook failed: {}", e.what());
			}

			if (g_oceanHooked.load(std::memory_order_acquire)) {
				return;
			}
			try {
				REL::Relocation<std::uintptr_t> vtable{
					RE::VTABLE::BGSTerrainBlock__OceanBiomeModifier[0]
				};
				if (!vtable.address()) {
					REX::WARN("[TerrainOverlay] OceanBiomeModifier vtable null.");
					return;
				}
				g_origOcean3 = reinterpret_cast<ContinentalFn>(
					vtable.write_vfunc(kOceanSlot3, &HookedOceanSlot3));
				if (!g_origOcean3) {
					REX::WARN(
						"[TerrainOverlay] OceanBiomeModifier slot 3 write_vfunc empty.");
					return;
				}
				g_oceanHooked.store(true, std::memory_order_release);
				REX::INFO(
					"[TerrainOverlay] planet Genesis hooked OceanBiomeModifier "
					"slot 3 write_vfunc (ID 57950 HeightMapBezier mask/coast). "
					"Body also on HeightMapBezier[8] — bytes not trampolined.");
			} catch (const std::exception& e) {
				REX::WARN(
					"[TerrainOverlay] OceanBiomeModifier hook failed: {}", e.what());
			}
		}

		void DumpAddr(const char* a_name, REL::ID a_id)
		{
			try {
				REX::INFO("[TerrainOverlay] {} {:#x} (ID {})", a_name, a_id.address(), a_id.id());
			} catch (const std::exception& e) {
				REX::WARN("[TerrainOverlay] {} dump failed: {}", a_name, e.what());
			}
		}

		void DumpSlots(const char* a_name, REL::ID a_id, std::uint32_t a_count)
		{
			try {
				REL::Relocation<std::uintptr_t> vt{ a_id };
				const auto addr = vt.address();
				if (!addr) {
					return;
				}
				const auto* slots = reinterpret_cast<const std::uintptr_t*>(addr);
				REX::INFO(
					"[TerrainOverlay] {} slots {:#x} {:#x} {:#x} {:#x} {:#x}",
					a_name,
					a_count > 0 ? slots[0] : 0,
					a_count > 1 ? slots[1] : 0,
					a_count > 2 ? slots[2] : 0,
					a_count > 3 ? slots[3] : 0,
					a_count > 4 ? slots[4] : 0);
			} catch (const std::exception& e) {
				REX::WARN("[TerrainOverlay] {} slot dump failed: {}", a_name, e.what());
			}
		}

		void DumpIniKnob(const char* a_engine)
		{
			auto* setting = RE::GetINISetting(a_engine);
			if (!setting) {
				REX::INFO("[TerrainOverlay] INI {} missing", a_engine);
				return;
			}
			switch (setting->GetType()) {
			case RE::Setting::Type::kBool:
				REX::INFO("[TerrainOverlay] INI {} = {}", a_engine, setting->GetBool());
				break;
			case RE::Setting::Type::kFloat:
				REX::INFO("[TerrainOverlay] INI {} = {:.4f}", a_engine, setting->GetFloat());
				break;
			case RE::Setting::Type::kInt:
				REX::INFO("[TerrainOverlay] INI {} = {}", a_engine, setting->GetInt());
				break;
			case RE::Setting::Type::kUInt:
				REX::INFO("[TerrainOverlay] INI {} = {}", a_engine, setting->GetUInt());
				break;
			default:
				REX::INFO("[TerrainOverlay] INI {} type {}", a_engine, static_cast<int>(setting->GetType()));
				break;
			}
		}

		[[nodiscard]] bool ParseBool(std::string_view a_text, bool& a_out)
		{
			std::string lower(a_text);
			for (char& ch : lower) {
				if (ch >= 'A' && ch <= 'Z') {
					ch = static_cast<char>(ch - 'A' + 'a');
				}
			}
			if (lower == "1" || lower == "true" || lower == "yes" || lower == "on") {
				a_out = true;
				return true;
			}
			if (lower == "0" || lower == "false" || lower == "no" || lower == "off") {
				a_out = false;
				return true;
			}
			return false;
		}

		void ApplyPlanetKnobs(const SFCF::Ini& a_ini)
		{
			const auto pairs = a_ini.GetSectionPairs("PlanetTerrain");
			if (pairs.empty()) {
				return;
			}
			for (const auto& [key, raw] : pairs) {
				if (key.starts_with("bDump") || key == "bEnabled") {
					continue;
				}
				bool blank{ true };
				for (char ch : raw) {
					if (ch != ' ' && ch != '\t') {
						blank = false;
						break;
					}
				}
				if (blank) {
					continue;
				}
				const PlanetKnob* knob{ nullptr };
				for (const auto& candidate : kPlanetKnobs) {
					if (key == candidate.plugin) {
						knob = &candidate;
						break;
					}
				}
				if (!knob) {
					REX::WARN("[TerrainOverlay] PlanetTerrain {} is not a named gen knob", key);
					continue;
				}
				auto* setting = RE::GetINISetting(knob->engine);
				if (!setting) {
					REX::WARN("[TerrainOverlay] engine INI {} missing", knob->engine);
					continue;
				}
				bool ok{ false };
				switch (knob->kind) {
				case PlanetKnob::Kind::kBool:
				{
					bool value{ false };
					ok = ParseBool(raw, value) && setting->SetValue(value);
					break;
				}
				case PlanetKnob::Kind::kFloat:
				{
					float value{ 0.0f };
					const auto res = std::from_chars(raw.data(), raw.data() + raw.size(), value);
					ok = res.ec == std::errc{} && setting->SetValue(value);
					break;
				}
				case PlanetKnob::Kind::kInt:
				{
					std::int32_t value{ 0 };
					const auto res = std::from_chars(raw.data(), raw.data() + raw.size(), value);
					ok = res.ec == std::errc{} && setting->SetValue(value);
					break;
				}
				case PlanetKnob::Kind::kUInt:
				{
					std::uint32_t value{ 0 };
					const auto res = std::from_chars(raw.data(), raw.data() + raw.size(), value);
					ok = res.ec == std::errc{} && setting->SetValue(value);
					break;
				}
				}
				if (ok) {
					REX::INFO("[TerrainOverlay] wrote {} from PlanetTerrain {}", knob->engine, key);
				} else {
					REX::WARN("[TerrainOverlay] failed to write {} = {}", knob->engine, raw);
				}
			}
		}

		void DumpModifierVtables()
		{
			if (!SFCF::Sig::AddressLibraryPresent()) {
				return;
			}
			try {
				REL::Relocation<std::uintptr_t> overlay{
					RE::VTABLE::BGSTerrainBlock__OverlayHeightModifier[0]
				};
				REL::Relocation<std::uintptr_t> grid{
					RE::VTABLE::BGSTerrainBlock__OverlayGrid[0]
				};
				REL::Relocation<std::uintptr_t> iface{
					RE::VTABLE::BGSTerrainBlock__IModifier[0]
				};
				REL::Relocation<std::uintptr_t> heightAdj{
					RE::VTABLE::BGSTerrainBlock__HeightAdjustmentModifier[0]
				};
				REL::Relocation<std::uintptr_t> wrldOverlay{
					RE::VTABLE::BGSWorldSpaceOverlayComponent[0]
				};
				REL::Relocation<std::uintptr_t> planetOverlays{
					RE::VTABLE::BGSPlanet__Overlays[0]
				};
				REL::Relocation<std::uintptr_t> terrainFile{
					RE::VTABLE::BGSTerrain__File[0]
				};
				REL::Relocation<std::uintptr_t> orderedLtex{
					RE::VTABLE::BGSPlanet__OrderedLandTextures[0]
				};
				REL::Relocation<std::uintptr_t> continental{
					RE::VTABLE::BGSTerrainBlock__ContinentalModifier[0]
				};
				REL::Relocation<std::uintptr_t> oceanBiome{
					RE::VTABLE::BGSTerrainBlock__OceanBiomeModifier[0]
				};
				REL::Relocation<std::uintptr_t> alignment{
					RE::VTABLE::BGSTerrainBlock__AlignmentModifier[0]
				};
				REL::Relocation<std::uintptr_t> procGen{
					RE::VTABLE::BGSPlanet__ProcGen[0]
				};
				REL::Relocation<std::uintptr_t> landscape{
					RE::VTABLE::BGSPlanet__Landscape[0]
				};
				const auto ov = overlay.address();
				REX::INFO(
					"[TerrainOverlay] OverlayHeightModifier {:#x} (ID 408973). "
					"OverlayGrid {:#x} (ID 408955). IModifier {:#x} (ID 408969). "
					"HeightAdjustmentModifier {:#x} (ID 404677). "
					"ContinentalModifier {:#x} (ID 408927). "
					"OceanBiomeModifier {:#x} (ID 408925). "
					"AlignmentModifier {:#x} (ID 408918). "
					"BGSWorldSpaceOverlayComponent {:#x} (ID 396414). "
					"BGSPlanet::Overlays {:#x} (ID 402800). "
					"BGSPlanet::OrderedLandTextures {:#x} (ID 402798). "
					"BGSPlanet::ProcGen {:#x} (ID 402910). "
					"BGSPlanet::Landscape {:#x} (ID 402751). "
					"BGSTerrain::File {:#x} (ID 409047). "
					"Apply 54386 is shared Overlay/Continental/Ocean/Rerange/"
					"HeightAdjustment slot 2. Alignment slot 2 is 57925. "
					"Do not detour Apply.",
					ov,
					grid.address(),
					iface.address(),
					heightAdj.address(),
					continental.address(),
					oceanBiome.address(),
					alignment.address(),
					wrldOverlay.address(),
					planetOverlays.address(),
					orderedLtex.address(),
					procGen.address(),
					landscape.address(),
					terrainFile.address());
				if (ov && (g_dump || g_dumpPlanet)) {
					DumpSlots("OverlayHeightModifier", RE::VTABLE::BGSTerrainBlock__OverlayHeightModifier[0], 5);
					DumpSlots("OverlayGrid", RE::VTABLE::BGSTerrainBlock__OverlayGrid[0], 5);
					DumpSlots("AddOverlayBlockFunctor", RE::VTABLE::BGSPlanet____AddOverlayBlockFunctor[0], 2);
					DumpSlots("ContinentalModifier", RE::VTABLE::BGSTerrainBlock__ContinentalModifier[0], 5);
					DumpSlots("OceanBiomeModifier", RE::VTABLE::BGSTerrainBlock__OceanBiomeModifier[0], 5);
					DumpSlots("AlignmentModifier", RE::VTABLE::BGSTerrainBlock__AlignmentModifier[0], 5);
				}
			} catch (const std::exception& e) {
				REX::WARN("[TerrainOverlay] vtable dump failed: {}", e.what());
			}
		}

		// The generator names landing worlds/cells Arc_WRLD_<Stem>Landing and
		// Arc_CELL_<Stem>Landing..., but the installed ArcaneConduit.esm (saved by
		// the CK) has them without underscores: ArcWRLD<Stem>Landing,
		// ArcCELL<Stem>Landing01. Accept both, or no planet gets its preset.
		// Returns what follows the prefix, or an empty view.
		[[nodiscard]] std::string_view AfterArcPrefix(const char* a_edid, std::string_view a_type)
		{
			if (!a_edid || !a_edid[0]) {
				return {};
			}
			const std::string_view id{ a_edid };
			if (!id.starts_with("Arc")) {
				return {};
			}
			auto rest = id.substr(3);
			const bool underscored = rest.starts_with('_');
			if (underscored) {
				rest.remove_prefix(1);
			}
			if (!rest.starts_with(a_type)) {
				return {};
			}
			rest.remove_prefix(a_type.size());
			if (underscored) {
				if (!rest.starts_with('_')) {
					return {};
				}
				rest.remove_prefix(1);
			}
			return rest;
		}

		[[nodiscard]] bool IsLandingWorld(const char* a_edid)
		{
			return AfterArcPrefix(a_edid, "WRLD").find("Landing") != std::string_view::npos;
		}

		[[nodiscard]] bool IsLandingCell(const char* a_edid)
		{
			return AfterArcPrefix(a_edid, "CELL").find("Landing") != std::string_view::npos;
		}

		[[nodiscard]] std::string ArcStem(const char* a_worldEdid)
		{
			auto stem = AfterArcPrefix(a_worldEdid, "WRLD");
			if (stem.empty()) {
				return {};
			}
			constexpr std::string_view kLanding{ "Landing" };
			if (stem.ends_with(kLanding)) {
				stem = stem.substr(0, stem.size() - kLanding.size());
			}
			return std::string{ stem };
		}

		[[nodiscard]] RE::BGSBiome* LookupArcBiome(std::string_view a_stem)
		{
			if (a_stem.empty()) {
				return nullptr;
			}
			std::string edid;
			edid.reserve(9 + a_stem.size());
			edid.append("Arc_BIOM_");
			edid.append(a_stem);
			auto* biom = RE::TESForm::LookupByEditorID<RE::BGSBiome>(
				RE::BSFixedString(edid.c_str()));
			if (!biom && a_stem == "VeilNursery") {
				biom = RE::TESForm::LookupByEditorID<RE::BGSBiome>(
					RE::BSFixedString("Arc_BIOM_VeilMire"));
			}
			return biom;
		}

		void LogOverlayBiome(std::string_view a_stem)
		{
			if (!g_dump || a_stem.empty()) {
				return;
			}
			std::string edid;
			edid.reserve(9 + a_stem.size());
			edid.append("Arc_BIOM_");
			edid.append(a_stem);
			auto* biom = LookupArcBiome(a_stem);
			if (!biom) {
				REX::INFO("[TerrainOverlay] BIOM {} missing", edid);
				return;
			}
			const auto* ltex = biom->unk80[0].landTexture;
			const auto* gcvr = biom->unk80[0].groundCover;
			const auto* nam2 = biom->unk3C8;
			const auto* ptst = NnamStyle(biom);
			const char* tx16 = biom->groundLayerNormal.textureName.c_str();
			std::uint32_t anamMask{ 0 };
			std::uint32_t anamLtex{ 0 };
			for (std::uint32_t i = 0; i < 7; ++i) {
				const auto* alt = biom->unkF0[i].landTexture;
				if (alt) {
					anamMask = i;
					anamLtex = alt->GetFormID();
					break;
				}
			}
			auto& nam1 = BiomFormArray<RE::BGSLayeredMaterialSwap>(biom, kNam1Off);
			auto& rnam = BiomFormArray<RE::BGSResourceGenerationData>(biom, kRnamOff);
			auto& onam = BiomFormArray<RE::TESForm>(biom, kOnamOff);
			const auto* lmsw = nam1.empty() ? nullptr : UntagForm(nam1[0]);
			const auto* rsgd = rnam.empty() ? nullptr : UntagForm(rnam[0]);
			const auto* oswp = onam.empty() ? nullptr : UntagForm(onam[0]);
			const auto* inam = InamWater(biom);
			const auto* btps0 = BtpsRowAt(biom, 0);
			REX::INFO(
				"[TerrainOverlay] BIOM {} ({:#x}) LNAM0 ltex {:#x} gcvr {:#x} "
				"ANAM{} {:#x} NNAM {:#x} NAM1 n={} {:#x} RNAM n={} {:#x} "
				"ONAM n={} {:#x} NAM2 {:#x} TX16 {} pnam {} knam {} BIAS {:#x} BIMT {:#x} "
				"INAM {:#x} NAM0 {:#x} CNAM {:#08x} BMC1 {:#08x} BMC2 {:#08x} "
				"BMC3 {:#08x} unk3F4 {:.3f} unk3F8 {:.3f} unk3FC {:.3f} "
				"BTPS0 offset {:.3f} scaleU {:.4f} noise {} (climate field not read)",
				edid,
				biom->GetFormID(),
				ltex ? ltex->GetFormID() : 0,
				gcvr ? gcvr->GetFormID() : 0,
				anamMask,
				anamLtex,
				ptst ? ptst->GetFormID() : 0,
				nam1.size(),
				lmsw ? lmsw->GetFormID() : 0,
				rnam.size(),
				rsgd ? rsgd->GetFormID() : 0,
				onam.size(),
				oswp ? oswp->GetFormID() : 0,
				nam2 ? nam2->GetFormID() : 0,
				tx16 && tx16[0] ? tx16 : "?",
				biom->unk2F0.size(),
				OccupiedMarkers(biom),
				biom->ambienceSet ? biom->ambienceSet->GetFormID() : 0,
				biom->musicType ? reinterpret_cast<const RE::TESForm*>(biom->musicType)->GetFormID() : 0,
				inam ? inam->GetFormID() : 0,
				biom->timeOfDayData
					? reinterpret_cast<const RE::TESForm*>(biom->timeOfDayData)->GetFormID()
					: 0,
				biom->color,
				biom->biomeColor1,
				biom->biomeColor2,
				biom->biomeColor3,
				biom->unk3F4,
				biom->unk3F8,
				biom->unk3FC,
				btps0 ? btps0->uvU : 0.0f,
				btps0 ? btps0->scaleU : 0.0f,
				btps0 && btps0->textureName.c_str() && btps0->textureName.c_str()[0]
					? btps0->textureName.c_str()
					: "-");
		}

		void LogOverlayBlock(const char* a_worldEdid)
		{
			if (!g_dump || !a_worldEdid || !a_worldEdid[0]) {
				return;
			}
			constexpr std::string_view kLanding{ "Landing" };
			const auto rest = AfterArcPrefix(a_worldEdid, "WRLD");
			if (!rest.ends_with(kLanding) || rest.size() <= kLanding.size()) {
				return;
			}
			const auto stem = rest.substr(0, rest.size() - kLanding.size());
			std::string edid;
			edid.reserve(9 + stem.size() + 7);
			edid.append("Arc_SFBK_");
			edid.append(stem);
			edid.append("Landing");
			const auto* block = RE::TESForm::LookupByEditorID<RE::BGSSurface::Block>(
				RE::BSFixedString(edid.c_str()));
			if (!block) {
				REX::INFO("[TerrainOverlay] SFBK {} missing for world {}", edid, a_worldEdid);
				return;
			}
			const char* path = block->unk30.c_str();
			REX::INFO(
				"[TerrainOverlay] SFBK {} ({:#x}) unk30 {} (LookupByEditorID ID 47403)",
				edid,
				block->GetFormID(),
				path && path[0] ? path : "?");
			LogOverlayBiome(stem);
		}

		void LogOverlayCell(RE::TESObjectCELL* a_cell)
		{
			if (!g_dump || !a_cell) {
				return;
			}
			const char* cellId = a_cell->GetFormEditorID();
			auto* world = a_cell->GetWorldSpace();
			const char* worldId = world ? world->GetFormEditorID() : nullptr;
			if (!IsLandingCell(cellId) && !IsLandingWorld(worldId)) {
				return;
			}
			const auto flags = a_cell->cellFlags.underlying();
			std::int32_t cellX{ 0 };
			std::int32_t cellY{ 0 };
			// cellData may not hold an EXTERIOR_DATA* on 1.16.244 (LandSegments crashed
			// on the same read); only follow it when the memory is readable.
			if (MEMORY_BASIC_INFORMATION mbi{}; world && a_cell->IsExterior() &&
				Readable(a_cell->cellData.exterior, 2 * sizeof(std::int32_t), mbi)) {
				cellX = a_cell->cellData.exterior->cellX;
				cellY = a_cell->cellData.exterior->cellY;
			}
			REX::INFO(
				"[TerrainOverlay] overlay cell {} ({:#x}) world {} ({:#x}) "
				"ext {},{} landHeight {:.1f} waterHeight {:.1f} water {:#x} lodWater {:#x} "
				"biome {:#x} ZNAM {:#x} WAMB {:#x} LTMP {:#x} flags {:#x} "
				"noBiomeSwap {} terrainManager {:#x} (XCGD not a named field)",
				cellId && cellId[0] ? cellId : "?",
				a_cell->GetFormID(),
				worldId && worldId[0] ? worldId : "?",
				world ? world->GetFormID() : 0,
				cellX,
				cellY,
				world ? world->defaultLandHeight : 0.0f,
				world ? world->defaultWaterHeight : 0.0f,
				world && world->worldWater ? world->worldWater->GetFormID() : 0,
				world && world->lodWater ? world->lodWater->GetFormID() : 0,
				world && world->biome ? world->biome->GetFormID() : 0,
				world && world->musicType
					? reinterpret_cast<const RE::TESForm*>(world->musicType)->GetFormID()
					: 0,
				world && world->ambienceSet ? world->ambienceSet->GetFormID() : 0,
				world && world->lightingTemplate
					? reinterpret_cast<const RE::TESForm*>(world->lightingTemplate)->GetFormID()
					: 0,
				flags,
				(flags & (1u << 20)) != 0,
				world && world->terrainManager ? reinterpret_cast<std::uintptr_t>(world->terrainManager.get()) : 0);
			LogOverlayBlock(worldId);
		}

		[[nodiscard]] RE::TESWorldSpace* PlayerWorld()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return nullptr;
			}
			auto* cell = player->parentCell;
			return cell ? cell->GetWorldSpace() : nullptr;
		}

		[[nodiscard]] RE::BGSBiome* BiomeForWorld(RE::TESWorldSpace* a_world)
		{
			if (!a_world) {
				return nullptr;
			}
			const auto stem = ArcStem(a_world->GetFormEditorID());
			if (stem.empty()) {
				return nullptr;
			}
			if (auto* named = LookupArcBiome(stem)) {
				return named;
			}
			return a_world->biome;
		}

		[[nodiscard]] RE::BGSBiome* ResolveBiome(RE::TESForm* a_form)
		{
			if (a_form) {
				if (auto* biom = a_form->As<RE::BGSBiome>()) {
					return biom;
				}
				if (auto* world = a_form->As<RE::TESWorldSpace>()) {
					return BiomeForWorld(world);
				}
			}
			return BiomeForWorld(PlayerWorld());
		}

		void LogPlanetRecords(std::string_view a_stem)
		{
			if ((!g_dump && !g_dumpPlanet) || a_stem.empty()) {
				return;
			}
			const std::string stem{ a_stem };
			if (!g_dumpedStems.insert(stem).second) {
				return;
			}
			std::string pndtEdid;
			pndtEdid.reserve(9 + stem.size());
			pndtEdid.append("Arc_Pndt_");
			pndtEdid.append(stem);
			auto* pndt = RE::TESForm::LookupByEditorID<RE::BGSPlanet::PlanetData>(
				RE::BSFixedString(pndtEdid.c_str()));
			if (!pndt) {
				REX::INFO("[TerrainOverlay] PNDT {} missing", pndtEdid);
				return;
			}
			auto* tree = pndt->surfaceTree;
			std::string sftrEdid;
			sftrEdid.reserve(9 + stem.size() + 7);
			sftrEdid.append("Arc_SFTR_");
			sftrEdid.append(stem);
			sftrEdid.append("Landing");
			auto* landingTree = RE::TESForm::LookupByEditorID<RE::BGSSurface::Tree>(
				RE::BSFixedString(sftrEdid.c_str()));
			const auto landingN = landingTree ? landingTree->unk58.size() : 0;
			const auto globeN = tree ? tree->unk58.size() : 0;
			REX::INFO(
				"[TerrainOverlay] PNDT {} ({:#x}) globe SFTR {:#x} n={} "
				"landing SFTR {} ({:#x}) n={} temp {:.1f} density {:.3f} "
				"resourceSpeed {} (RSCS named; KNAM is ESM-only)",
				pndtEdid,
				pndt->GetFormID(),
				tree ? tree->GetFormID() : 0,
				globeN,
				sftrEdid,
				landingTree ? landingTree->GetFormID() : 0,
				landingN,
				pndt->temperatureCelcius,
				pndt->density,
				static_cast<std::int32_t>(pndt->resourceCreationSpeed));
		}

		void LogPlanetWorld(RE::TESWorldSpace* a_world)
		{
			if (!a_world) {
				return;
			}
			const char* worldId = a_world->GetFormEditorID();
			LogPlanetRecords(ArcStem(worldId));
			if (!g_dumpPlanet || IsLandingWorld(worldId)) {
				return;
			}
			const auto formId = a_world->GetFormID();
			if (g_dumpedWorlds.size() >= 48 && !g_dumpedWorlds.contains(formId)) {
				return;
			}
			if (!g_dumpedWorlds.insert(formId).second) {
				return;
			}
			auto* biom = a_world->biome;
			const auto* ltex = biom ? biom->unk80[0].landTexture : nullptr;
			const auto* ptst = NnamStyle(biom);
			REX::INFO(
				"[TerrainOverlay] planet world {} ({:#x}) biome {:#x} LNAM0 {:#x} "
				"NNAM {:#x} unk3F4 {:.3f} unk3F8 {:.3f} unk3FC {:.3f} "
				"terrainManager {:#x} land {:.1f} water {:.1f} "
				"(climate field not read)",
				worldId && worldId[0] ? worldId : "?",
				formId,
				biom ? biom->GetFormID() : 0,
				ltex ? ltex->GetFormID() : 0,
				ptst ? ptst->GetFormID() : 0,
				biom ? biom->unk3F4 : 0.0f,
				biom ? biom->unk3F8 : 0.0f,
				biom ? biom->unk3FC : 0.0f,
				a_world->terrainManager ? reinterpret_cast<std::uintptr_t>(a_world->terrainManager.get()) : 0,
				a_world->defaultLandHeight,
				a_world->defaultWaterHeight);
		}

		void FlushPendingProps()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			auto* world = PlayerWorld();
			if (!world || ArcStem(world->GetFormEditorID()).empty()) {
				return;
			}
			std::vector<PendingProp> retry;
			{
				std::lock_guard lock{ g_propLock };
				retry.assign(g_pendingProps.begin(), g_pendingProps.end());
			}
			for (const auto& pose : retry) {
				if (!pose.form || pose.tries >= 3) {
					continue;
				}
				{
					std::lock_guard lock{ g_propLock };
					if (g_props.size() >= kMaxProps) {
						break;
					}
				}
				(void)VmBridge::PlaceOverlayProp(
					pose.form, player, pose.x, pose.y, pose.z, pose.yaw);
			}
			{
				std::lock_guard lock{ g_propLock };
				for (auto& pose : g_pendingProps) {
					if (pose.tries < 3) {
						++pose.tries;
					}
				}
				while (!g_pendingProps.empty() && g_pendingProps.front().tries >= 3) {
					g_pendingProps.pop_front();
				}
			}
		}

		class FullyLoadedSink final : public RE::BSTEventSink<RE::TESCellFullyLoadedEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESCellFullyLoadedEvent& a_event,
				RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*) override
			{
				LogOverlayCell(a_event.cell.get());
				if (a_event.cell) {
					LogPlanetWorld(a_event.cell->GetWorldSpace());
					const char* cellId = a_event.cell->GetFormEditorID();
					auto* world = a_event.cell->GetWorldSpace();
					if(world && RE::TESForm::LookupByID<RE::TESWorldSpace>(world->GetFormID())==world)
						WeaveTerrain::heights.Loaded({world,world->terrainManager.get(),
						a_event.cell.get(),world->GetFormID()});
					const char* worldId = world ? world->GetFormEditorID() : nullptr;
					BindWorld(worldId);
					if (IsLandingCell(cellId) || IsLandingWorld(worldId)) {
						g_needFlush.store(false, std::memory_order_relaxed);
						FlushPendingProps();
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		FullyLoadedSink g_loadedSink{};
	}

	namespace
	{
		// Door ref FormID -> shape of the planet it leads to. From PlanetDoors.json,
		// written by ArcaneConduit/tools/planet_doors.py (door EditorID -> planet).
		std::unordered_map<std::uint32_t, const PlanetShape*> g_doorShapes;

		[[nodiscard]] std::filesystem::path PlanetDoorsPath()
		{
			wchar_t    path[MAX_PATH]{};
			const auto n = ::GetModuleFileNameW(nullptr, path, MAX_PATH);
			if (n == 0 || n >= MAX_PATH) {
				return {};
			}
			return std::filesystem::path(std::wstring(path, n)).parent_path() / "Data" / "SFSE" / "Plugins" /
			       "ArcaneConduit" / "PlanetDoors.json";
		}

		void LoadPlanetDoors()
		{
			g_doorShapes.clear();
			const auto     file = PlanetDoorsPath();
			std::ifstream  in(file);
			if (!in) {
				REX::INFO("[PlanetShape] no PlanetDoors.json: doors do not arm planet shapes.");
				return;
			}
			nlohmann::json doc;
			try {
				in >> doc;
			} catch (const nlohmann::json::exception& e) {
				REX::WARN("[PlanetShape] PlanetDoors.json parse failed: {}", e.what());
				return;
			}
			std::size_t listed = 0;
			for (const auto& row : doc.value("doors", nlohmann::json::array())) {
				++listed;
				const auto  door = row.value("door", std::string{});
				const auto* shape = FindPlanetShape(row.value("planet", std::string{}));
				if (!shape) {
					continue;  // planet without a shape: nothing to arm
				}
				if (auto* ref = SFCF::Forms::ByEditorID(door)) {
					g_doorShapes[ref->GetFormID()] = shape;
				} else {
					REX::WARN("[PlanetShape] door '{}' not found.", door);
				}
			}
			REX::INFO("[PlanetShape] {} of {} planet door(s) arm a shape.", g_doorShapes.size(), listed);
		}

		class DoorSink final : public RE::BSTEventSink<RE::TESActivateEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESActivateEvent& a_event,
				RE::BSTEventSource<RE::TESActivateEvent>*) override
			{
				if (g_doorShapes.empty()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				// Raw pointers only: copying the smart pointer calls an unmapped function on 1.16.244.
				auto* target = a_event.target.get();
				auto* source = a_event.source.get();
				if (!target || !source || source != RE::PlayerCharacter::GetSingleton()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const auto it = g_doorShapes.find(target->GetFormID());
				if (it == g_doorShapes.end()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				g_doorShapeUntilMs.store(::GetTickCount64() + kDoorArmMs, std::memory_order_relaxed);
				g_doorShape.store(it->second, std::memory_order_release);
				g_planetShape.store(it->second, std::memory_order_release);
				REX::INFO("[PlanetShape] door {:08X} leads to {}: shape armed before the load.",
					target->GetFormID(), it->second->planet);
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		DoorSink g_doorSink;
		bool     g_doorSinkRegistered{ false };

		// Planet scatter bind: the mod's biomes carry disabled placeholder
		// placement slots (planet_scatter_slots.py); the planets' own prop
		// pack-ins live in the companion small master ArcaneConduit_Planets.esm
		// (build_planet_props_plugin.py), which ArcaneConduit.esm cannot name.
		// PlanetScatter.json maps biome + mask + slot -> PKIN EditorID + density.
		nlohmann::json g_scatterDoc;
		bool           g_scatterLoaded{ false };
		bool           g_scatterDone{ false };
		int            g_scatterTries{ 0 };
		float          g_scatterWait{ 0.0f };

		[[nodiscard]] std::int32_t MaskIndex(std::string_view a_name)
		{
			for (std::int32_t i = 0; i < 7; ++i) {
				if (a_name == kMasks[i]) {
					return i;
				}
			}
			return -1;
		}

		void LoadPlanetScatter()
		{
			g_scatterLoaded = true;
			std::ifstream in(PlanetDoorsPath().parent_path() / "PlanetScatter.json");
			if (!in) {
				g_scatterDone = true;
				REX::INFO("[PlanetScatter] no PlanetScatter.json: planet biomes keep their placeholders.");
				return;
			}
			try {
				in >> g_scatterDoc;
			} catch (const nlohmann::json::exception& e) {
				g_scatterDone = true;
				REX::WARN("[PlanetScatter] PlanetScatter.json parse failed: {}", e.what());
			}
		}

		// One pass. Returns true when finished (bound, or nothing more to try).
		bool BindPlanetScatter()
		{
			const auto biomes = g_scatterDoc.value("biomes", nlohmann::json::object());
			std::size_t bound = 0, total = 0, notReady = 0;
			for (auto it = biomes.begin(); it != biomes.end(); ++it) {
				auto* biome = SFCF::Forms::ByEditorID<RE::BGSBiome>(it.key());
				if (!biome) {
					REX::WARN("[PlanetScatter] biome '{}' not found.", it.key());
					continue;
				}
				for (const auto& row : it.value()) {
					++total;
					const auto mask = MaskIndex(row.value("mask", std::string{}));
					const auto index = row.value("index", 0u);
					const auto pkinID = row.value("pkin", std::string{});
					auto* pkin = SFCF::Forms::ByEditorID(pkinID);
					if (!pkin) {
						REX::WARN("[PlanetScatter] {} not found (is {} loaded?).", pkinID,
							g_scatterDoc.value("plugin", std::string{ "the props plugin" }));
						continue;
					}
					auto* group = FindMask(biome, mask);
					auto* slot = group ? ScatterSlotRaw(group, index) : nullptr;
					if (!slot) {
						++notReady;
						continue;
					}
					slot->formID = pkin->GetFormID();
					slot->f[14] = row.value("density", 0.05f);
					slot->f[15] = 1.0f;
					++bound;
				}
			}
			if (notReady && ++g_scatterTries < 30) {
				return false;  // biome mask tables not built yet: try again later
			}
			REX::INFO("[PlanetScatter] {} of {} planet prop slot(s) bound{}.", bound, total,
				notReady ? std::format(" ({} slot(s) never found: run planet_scatter_slots.py?)", notReady) : std::string{});
			return true;
		}
	}

	void Init()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		g_enabled = ini.GetBool("Anchorage", "bOverlayTerrain", true);
		g_dump = ini.GetBool("Anchorage", "bDumpOverlayTerrain", false);
		g_hookGen = ini.GetBool("Anchorage", "bHookOverlayGen", true);
		g_dumpPlanet = ini.GetBool("PlanetTerrain", "bDumpPlanetTerrain", false);
		if (const auto forced = ini.GetString("PlanetTerrain", "sForcePlanetShape", ""); !forced.empty()) {
			g_forcedShape = FindPlanetShape(forced);
			g_planetShape.store(g_forcedShape, std::memory_order_release);
			REX::INFO("[PlanetShape] sForcePlanetShape={} -> {}.", forced, g_forcedShape ? "found" : "no such planet shape");
		}
		for (std::size_t i = 0; i < std::size(kPlanetShapes); ++i) {
			auto* world = SFCF::Forms::ByEditorID(kPlanetShapes[i].world);
			g_shapeWorld[i] = world ? world->GetFormID() : 0;
			if (!world) {
				REX::WARN("[PlanetShape] landing world '{}' of {} not found: its first tiles keep the engine shape.",
					kPlanetShapes[i].world, kPlanetShapes[i].planet);
			}
		}
		LoadPlanetDoors();
		if (!g_scatterLoaded) {
			LoadPlanetScatter();
		}
		if (!g_doorSinkRegistered) {
			if (auto* src = RE::TESActivateEvent::GetEventSource()) {
				src->RegisterSink(&g_doorSink);
				g_doorSinkRegistered = true;
			} else {
				REX::WARN("[PlanetShape] TESActivateEvent source missing: doors do not arm planet shapes.");
			}
		}
	}

	void Install()
	{
		if (g_installed) {
			return;
		}
		g_installed = true;
		{
			const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
			ApplyPlanetKnobs(ini);
		}
		if (!g_enabled && !g_dumpPlanet) {
			return;
		}
		DumpModifierVtables();
		if(SFCF::Sig::AddressLibraryPresent()) {
			worldTable=REL::Relocation<std::uintptr_t>{RE::VTABLE::TESWorldSpace[0]}.address();
			cellTable=REL::Relocation<std::uintptr_t>{RE::VTABLE::TESObjectCELL[0]}.address();
		}
		InstallOverlayHooks();
		InstallPlanetHeightHooks();
		DumpAddr("OverlayHeightModifier Apply", REL::ID(54386));
		DumpAddr("OverlayHeightModifier slot3", REL::ID(58101));
		DumpAddr("OverlayHeightModifier slot4", REL::ID(58103));
		DumpAddr("OverlayGrid unique slot10", REL::ID(54392));
		DumpAddr("OverlayGrid unique slot13", REL::ID(58106));
		DumpAddr("OverlayGrid unique slot14", REL::ID(531957));
		DumpAddr("AddOverlayBlockFunctor vtable", RE::VTABLE::BGSPlanet____AddOverlayBlockFunctor[0]);
		DumpAddr("AddOverlayBlockFunctor slot1", REL::ID(51691));
		DumpAddr("TESForm::LookupByEditorID", REL::ID(47403));
		DumpAddr("BtdDataBlockHandle for-each", REL::ID(409003));
		DumpAddr("BGSBiome vtable", RE::VTABLE::BGSBiome[0]);
		DumpAddr("BGSSurface::PatternStyle vtable", RE::VTABLE::BGSSurface__PatternStyle[0]);
		DumpAddr("BGSLayeredMaterialSwap vtable", RE::VTABLE::BGSLayeredMaterialSwap[0]);
		DumpAddr("BGSResourceGenerationData vtable", RE::VTABLE::BGSResourceGenerationData[0]);
		DumpAddr("BGSBiome::MarkerKeywordData vtable", RE::VTABLE::BGSBiome__MarkerKeywordData[0]);
		DumpAddr("TESWaterForm vtable", RE::VTABLE::TESWaterForm[0]);
		DumpAddr("BGSAmbienceSet vtable", RE::VTABLE::BGSAmbienceSet[0]);
		DumpAddr("TESClimate vtable", RE::VTABLE::TESClimate[0]);
		DumpAddr("BGSLightingTemplate vtable", RE::VTABLE::BGSLightingTemplate[0]);
		DumpAddr("BGSTimeOfDayData vtable", RE::VTABLE::BGSTimeOfDayData[0]);
		DumpAddr("BGSPlanet::ProcGenRuntimeService vtable", RE::VTABLE::BGSPlanet__ProcGenRuntimeService[0]);
		DumpAddr("BGSPlanet::ContentPlacement vtable", RE::VTABLE::BGSPlanet__ContentPlacement[0]);
		DumpAddr("BGSPlanet::PlanetData vtable", RE::VTABLE::BGSPlanet__PlanetData[0]);
		DumpAddr("BGSSurface::Tree vtable", RE::VTABLE::BGSSurface__Tree[0]);
		DumpAddr("BGSSurface::Manager vtable", RE::VTABLE::BGSSurface__Manager[0]);
		DumpAddr("BGSPlanetContentManager vtable", RE::VTABLE::BGSPlanetContentManager[0]);
		DumpAddr("BSProcGen::DataManager vtable", RE::VTABLE::BSProcGen__DataManager[0]);
		DumpAddr("AlignmentModifier slot4 height (hook)", REL::ID(57929));
		DumpAddr("AlignmentModifier slot2 clear-only", REL::ID(57925));
		DumpAddr("ContinentalModifier slot3 HeightMapBezier", REL::ID(57946));
		DumpAddr("OceanBiomeModifier slot3 HeightMapBezier", REL::ID(57950));
		DumpAddr("ContinentalModifier dtor/slot0", REL::ID(57945));
		DumpAddr("OceanBiomeModifier slot0", REL::ID(57948));
		DumpAddr("BGSPlanet::Overlays slot0", REL::ID(51722));
		DumpAddr("BGSPlanet::Landscape slot0", REL::ID(51682));
		if (g_dump || g_dumpPlanet) {
			DumpAddr("RerangeHeightModifier vtable", RE::VTABLE::BGSTerrainBlock__RerangeHeightModifier[0]);
			DumpAddr("UpdateHeightModifier vtable", RE::VTABLE::BGSTerrainBlock__UpdateHeightModifier[0]);
			for (const auto& knob : kPlanetKnobs) {
				DumpIniKnob(knob.engine);
			}
		}
		if (g_enabled || g_dumpPlanet) {
			if (auto* source = RE::TESCellFullyLoadedEvent::GetEventSource()) {
				source->RegisterSink(&g_loadedSink);
				REX::INFO("[TerrainOverlay] TESCellFullyLoadedEvent sink registered.");
			} else {
				REX::WARN("[TerrainOverlay] TESCellFullyLoadedEvent source missing.");
			}
		}
		REX::INFO(
			"[TerrainOverlay] overlay BTD ground is build-time "
			"(ENAM-linear 384^2 u16 + 6 LTEX, 5x3-bit mats, OverlayMerge). "
			"Apply 54386 bytes not patched (shared Continental/Ocean). "
			"OverlayHeightModifier slots 3/4 write_vfunc {} (IDs 58101/58103). "
			"Papyrus SetOverlaySculpt / SetOverlayLayer queue height+mats. "
			"SetOverlayProp PlaceAtMe+SetPosition (OverlayGrid 54392 dtor / "
			"58106 FileID hashmap lookup / 531957 .rdata; AddOverlayBlockFunctor "
			"slot 1 ID 51691 write_vfunc {}; pending STAT recipes flush on "
			"overlay cell load / main tick. BtdDataBlockHandle for-each not "
			"hooked). "
			"BIOM LNAM/ANAM LTEX+GCVR / BTPS/NAM1/RNAM/GNAM/KNAM/INAM/PTST via SetOverlayLandTexture / "
			"SetOverlayGroundCover / SetOverlayAltLandTexture / "
			"SetOverlayAltGroundCover / SetOverlayBiomePattern / "
			"SetOverlayMaterialSwap / SetOverlayResourceGen / SetOverlayScatter / "
			"SetOverlayMarker / SetOverlayWater / "
			"SetOverlayPatternStyle "
			"(climate field not read). SFBK ANAM + "
			"BIOM LNAM/BTPS dump via "
			"LookupByEditorID 47403.",
			g_hooked.load(std::memory_order_relaxed) ? "on" : "off",
			g_blockHooked.load(std::memory_order_relaxed) ? "on" : "off");
	}

	void Update(float a_seconds)
	{
		// Publish native identities on the game thread. Streaming jobs for
		// unrelated worlds must never inherit the player's FormID by default.
		auto* player=RE::PlayerCharacter::GetSingleton();
		auto* cell=player ? player->parentCell : nullptr;
		auto* world=cell ? cell->GetWorldSpace() : nullptr;
		WeaveTerrain::heights.Observe({world,world ? world->terrainManager.get():nullptr,
			cell,world ? world->GetFormID():0u});
		if (g_needFlush.exchange(false, std::memory_order_acq_rel)) {
			FlushPendingProps();
		}
		if (g_scatterLoaded && !g_scatterDone) {
			g_scatterWait -= a_seconds;
			if (g_scatterWait <= 0.0f) {
				g_scatterWait = 2.0f;
				g_scatterDone = BindPlanetScatter();
			}
		}
	}

	bool Hooked() noexcept
	{
		return g_hooked.load(std::memory_order_acquire);
	}

	std::uint32_t Slot3Hits() noexcept
	{
		return g_slot3Hits.load(std::memory_order_relaxed);
	}

	std::uint32_t Slot4Hits() noexcept
	{
		return g_slot4Hits.load(std::memory_order_relaxed);
	}

	std::uint32_t ApplyHits() noexcept
	{
		return g_applyHits.load(std::memory_order_relaxed);
	}

	std::uint32_t LastBuffer() noexcept
	{
		return g_lastBuf.load(std::memory_order_relaxed);
	}

	std::string Describe()
	{
		Sculpt sculpt;
		std::uint32_t pending{ 0 };
		{
			std::lock_guard lock{ g_sculptLock };
			sculpt = g_sculpt;
		}
		{
			std::lock_guard lock{ g_propLock };
			pending = static_cast<std::uint32_t>(g_pendingProps.size());
		}
		char buf[384];
		std::snprintf(
			buf,
			sizeof(buf),
			"overlay-gen hook=%d slot3=%u slot4=%u apply=%u buf=%u edge=%u cell=%d,%d sculpt=%d z=%.1f r=%.1f mat=%d/%u hits=%u props=%u pending=%u block=%d/%u xy=%d,%d",
			static_cast<int>(Hooked()),
			Slot3Hits(),
			Slot4Hits(),
			ApplyHits(),
			LastBuffer(),
			g_lastEdge.load(std::memory_order_relaxed),
			g_lastCellX.load(std::memory_order_relaxed),
			g_lastCellY.load(std::memory_order_relaxed),
			static_cast<int>(sculpt.mode),
			sculpt.z,
			sculpt.r,
			static_cast<int>(sculpt.paintMat),
			static_cast<unsigned>(sculpt.mat),
			g_lastMatHits.load(std::memory_order_relaxed),
			PropCount(),
			pending,
			static_cast<int>(g_blockHooked.load(std::memory_order_relaxed)),
			g_blockHits.load(std::memory_order_relaxed),
			g_lastBlockX.load(std::memory_order_relaxed),
			g_lastBlockY.load(std::memory_order_relaxed));
		return buf;
	}

	bool PlanetHeightHooked() noexcept
	{
		return g_alignHooked.load(std::memory_order_acquire);
	}

	std::uint32_t PlanetHeightHits() noexcept
	{
		return g_alignHits.load(std::memory_order_relaxed);
	}

	std::string DescribePlanetHeight()
	{
		float scale{ 1.0f };
		float bias{ 0.0f };
		float cscale{ 1.0f };
		float oscale{ 1.0f };
		{
			std::lock_guard lock{ g_planetLock };
			scale = g_planetScale;
			bias = g_planetBias;
			cscale = g_continentalScale;
			oscale = g_oceanScale;
		}
		char buf[384];
		std::snprintf(
			buf,
			sizeof(buf),
			"planet-height align4=%d hits=%u buf=%u edge=%u cell=%d,%d scale=%.3f bias=%.1f "
			"continental=%d/%u %dx%d cscale=%.3f ocean=%d/%u %dx%d oscale=%.3f",
			static_cast<int>(PlanetHeightHooked()),
			PlanetHeightHits(),
			g_planetLastBuf.load(std::memory_order_relaxed),
			g_planetLastEdge.load(std::memory_order_relaxed),
			g_planetLastCellX.load(std::memory_order_relaxed),
			g_planetLastCellY.load(std::memory_order_relaxed),
			scale,
			bias,
			static_cast<int>(g_continentalHooked.load(std::memory_order_relaxed)),
			g_continentalHits.load(std::memory_order_relaxed),
			g_continentalLastW.load(std::memory_order_relaxed),
			g_continentalLastH.load(std::memory_order_relaxed),
			cscale,
			static_cast<int>(g_oceanHooked.load(std::memory_order_relaxed)),
			g_oceanHits.load(std::memory_order_relaxed),
			g_oceanLastW.load(std::memory_order_relaxed),
			g_oceanLastH.load(std::memory_order_relaxed),
			oscale);
		return buf;
	}

	bool SetPlanetHeightScale(float a_scale)
	{
		const float scale = std::clamp(a_scale, 0.05f, 8.0f);
		{
			std::lock_guard lock{ g_planetLock };
			g_planetScale = scale;
		}
		return PlanetHeightHooked();
	}

	float GetPlanetHeightScale()
	{
		std::lock_guard lock{ g_planetLock };
		return g_planetScale;
	}

	void ClearPlanetHeightScale()
	{
		std::lock_guard lock{ g_planetLock };
		g_planetScale = 1.0f;
		g_planetBias = 0.0f;
	}

	bool ContinentalHeightHooked() noexcept
	{
		return g_continentalHooked.load(std::memory_order_acquire);
	}

	std::uint32_t ContinentalHeightHits() noexcept
	{
		return g_continentalHits.load(std::memory_order_relaxed);
	}

	std::string DescribeContinentalHeight()
	{
		float scale{ 1.0f };
		{
			std::lock_guard lock{ g_planetLock };
			scale = g_continentalScale;
		}
		char buf[192];
		std::snprintf(
			buf,
			sizeof(buf),
			"continental-height hook=%d hits=%u last=%dx%d n=%u scale=%.3f "
			"(HeightMapBezier this+0x18; ID 57946)",
			static_cast<int>(ContinentalHeightHooked()),
			ContinentalHeightHits(),
			g_continentalLastW.load(std::memory_order_relaxed),
			g_continentalLastH.load(std::memory_order_relaxed),
			g_continentalLastN.load(std::memory_order_relaxed),
			scale);
		return buf;
	}

	void SetPlanet(std::string_view a_planetEditorID)
	{
		// [PlanetTerrain] sForcePlanetShape wins: a test can shape before landing.
		const auto* want = g_forcedShape ? g_forcedShape : FindPlanetShape(a_planetEditorID);
		if (const auto* door = g_doorShape.load(std::memory_order_acquire)) {
			const bool expired = ::GetTickCount64() > g_doorShapeUntilMs.load(std::memory_order_relaxed);
			if (!a_planetEditorID.empty() || expired) {
				g_doorShape.store(nullptr, std::memory_order_release);
				if (expired && a_planetEditorID.empty()) {
					REX::INFO("[PlanetShape] door arm for {} expired before the planet resolved.", door->planet);
				}
			} else if (!want) {
				want = door;  // still in the departure cell: keep the door's planet
			}
		}
		if (g_planetShape.exchange(want, std::memory_order_acq_rel) != want) {
			REX::INFO("[PlanetShape] generator shape is now {} (player planet '{}').",
				want ? want->planet : std::string_view{ "the engine's own" }, a_planetEditorID);
		}
	}

	std::uint32_t PlanetShapeApplied()
	{
		return g_shapeApplied.load(std::memory_order_relaxed);
	}

	bool SetContinentalHeightScale(float a_scale)
	{
		const float scale = std::clamp(a_scale, 0.05f, 8.0f);
		{
			std::lock_guard lock{ g_planetLock };
			g_continentalScale = scale;
		}
		return ContinentalHeightHooked();
	}

	float GetContinentalHeightScale()
	{
		std::lock_guard lock{ g_planetLock };
		return g_continentalScale;
	}

	void ClearContinentalHeightScale()
	{
		std::lock_guard lock{ g_planetLock };
		g_continentalScale = 1.0f;
	}

	bool OceanHeightHooked() noexcept
	{
		return g_oceanHooked.load(std::memory_order_acquire);
	}

	std::uint32_t OceanHeightHits() noexcept
	{
		return g_oceanHits.load(std::memory_order_relaxed);
	}

	std::string DescribeOceanHeight()
	{
		float scale{ 1.0f };
		{
			std::lock_guard lock{ g_planetLock };
			scale = g_oceanScale;
		}
		char buf[192];
		std::snprintf(
			buf,
			sizeof(buf),
			"ocean-height hook=%d hits=%u last=%dx%d n=%u scale=%.3f "
			"(HeightMapBezier mask/coast; ID 57950)",
			static_cast<int>(OceanHeightHooked()),
			OceanHeightHits(),
			g_oceanLastW.load(std::memory_order_relaxed),
			g_oceanLastH.load(std::memory_order_relaxed),
			g_oceanLastN.load(std::memory_order_relaxed),
			scale);
		return buf;
	}

	bool SetOceanHeightScale(float a_scale)
	{
		const float scale = std::clamp(a_scale, 0.05f, 8.0f);
		{
			std::lock_guard lock{ g_planetLock };
			g_oceanScale = scale;
		}
		return OceanHeightHooked();
	}

	float GetOceanHeightScale()
	{
		std::lock_guard lock{ g_planetLock };
		return g_oceanScale;
	}

	void ClearOceanHeightScale()
	{
		std::lock_guard lock{ g_planetLock };
		g_oceanScale = 1.0f;
	}

	bool SetSculpt(float a_x, float a_y, float a_radius, float a_z)
	{
		std::lock_guard lock{ g_sculptLock };
		g_sculpt.x = a_x;
		g_sculpt.y = a_y;
		g_sculpt.r = a_radius;
		g_sculpt.z = a_z;
		g_sculpt.mode = a_radius > 0.0f ? SculptMode::kDisk : SculptMode::kFlat;
		return Hooked();
	}

	bool SetLayer(int a_header)
	{
		std::lock_guard lock{ g_sculptLock };
		if (a_header < 0) {
			g_sculpt.paintMat = false;
			g_sculpt.mat = 0;
		} else {
			g_sculpt.paintMat = true;
			g_sculpt.mat = EncodeOverlayMat(a_header);
		}
		return Hooked();
	}

	void ClearSculpt()
	{
		std::lock_guard lock{ g_sculptLock };
		g_sculpt = {};
	}

	bool SetMotion(const char* a_kind, float a_amp, float a_freq, float a_speed, float a_padR)
	{
		std::lock_guard lock{ g_sculptLock };
		g_motion.kind = ParseMotionKind(a_kind ? a_kind : "");
		g_motion.amp = a_amp;
		g_motion.freq = a_freq;
		g_motion.speed = a_speed;
		g_motion.padR = a_padR > 0.0f ? a_padR : 40.0f;
		return Hooked();
	}

	void ClearMotion()
	{
		std::lock_guard lock{ g_sculptLock };
		g_motion = {};
	}

	void BindWorld(const char* a_worldEdid)
	{
		const auto stem = ArcStem(a_worldEdid);
		const auto next = PresetForStem(stem);
		std::lock_guard lock{ g_sculptLock };
		g_motion = next;
	}

	bool PlaceProp(RE::TESForm* a_base, float a_x, float a_y, float a_z, float a_yaw)
	{
		if (!SFCF::Forms::AsBound(a_base)) {
			return false;
		}
		auto* world = PlayerWorld();
		if (!world || ArcStem(world->GetFormEditorID()).empty()) {
			return false;
		}
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return false;
		}
		{
			std::lock_guard lock{ g_propLock };
			if (g_props.size() >= kMaxProps) {
				return false;
			}
			g_pendingProps.push_back({ a_base->GetFormID(), a_x, a_y, a_z, a_yaw, 0 });
			while (g_pendingProps.size() > 8) {
				g_pendingProps.pop_front();
			}
		}
		return VmBridge::PlaceOverlayProp(a_base->GetFormID(), player, a_x, a_y, a_z, a_yaw);
	}

	// Papyrus OnLoad of a placed prop: take the oldest queued pose, remember
	// the ref so ClearProps can delete it, and snap it to the pose.
	void BindProp(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		PendingProp pose{};
		bool        havePose{ false };
		{
			std::lock_guard lock{ g_propLock };
			if (!g_pendingProps.empty()) {
				pose = g_pendingProps.front();
				g_pendingProps.pop_front();
				havePose = true;
			}
			const auto id = a_ref->GetFormID();
			if (std::find(g_props.begin(), g_props.end(), id) == g_props.end()) {
				g_props.push_back(id);
			}
		}
		if (havePose) {
			(void)VmBridge::PoseBarrier(a_ref, RE::NiPoint3{ pose.x, pose.y, pose.z }, pose.yaw, 1.0f);
		}
	}

	void ClearProps()
	{
		std::vector<std::uint32_t> ids;
		{
			std::lock_guard lock{ g_propLock };
			ids.swap(g_props);
			g_pendingProps.clear();
		}
		for (const auto id : ids) {
			if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id)) {
				(void)VmBridge::DeleteConstruct(ref);
			}
		}
	}

	std::uint32_t PropCount() noexcept
	{
		std::lock_guard lock{ g_propLock };
		return static_cast<std::uint32_t>(g_props.size());
	}
}
