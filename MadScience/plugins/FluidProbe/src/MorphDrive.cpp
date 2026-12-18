#include "MorphDrive.h"

#include "EmitQueue.h"
#include "FluidTags.h"
#include "MaterialCatalog.h"
#include "OccupancyVolume.h"
#include "ParticleSim.h"
#include "SegmentRegistry.h"
#include "SegmentHardness.h"
#include "Util/Bus.h"
#include "Util/Ini.h"
#include "Util/Jobs.h"
#include "Util/MainThread.h"
#include "Util/RefrSidecar.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSBodyPartDefs.h"
#include "RE/B/BGSSaveLoad.h"
#include "RE/B/BSScriptUtil.h"
#include "RE/G/GameVM.h"
#include "RE/I/IVirtualMachine.h"
#include "RE/E/Events.h"
#include "RE/M/Main.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiCollisionObject.h"
#include "RE/N/NiMatrix3.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiUpdateData.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/P/Projectile.h"
#include "RE/S/SceneGraph.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"
#include "SFSE/Interfaces.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#undef ERROR

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <deque>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace FLP::Morph
{
	namespace
	{
		constexpr auto kIniName = "FluidProbe.ini"sv;

		struct Tracked
		{
			float fill{ 0.0f };
			float target{ 0.0f };
			float rate{ 0.0f };
			float swell{ 0.35f };
			float shrink{ 0.0f };
			float applied{ -1.0f };
			float restScale{ 0.0f };
			int   missing{ 0 };
		};

		std::mutex                              g_mutex;
		std::unordered_map<std::uint32_t, Tracked> g_tracked;
		float                                   g_defaultSwell{ 0.35f };
		float                                   g_defaultShrink{ 0.0f };
		float                                   g_defaultCompress{ 0.45f };
		float                                   g_defaultLifetime{ 0.0f };
		float                                   g_detachGravity{ -2.4f };
		bool                                    g_enabled{ true };
		bool                                    g_started{ false };
		bool                                    g_resizeCollision{ true };

		struct Shard
		{
			RE::NiPointer<RE::NiAVObject>              node;
			std::vector<RE::NiPointer<RE::NiAVObject>> extras;
			std::uint32_t                              owner{ 0 };
			float                                      life{ 0.0f };
			float                                      vx{ 0.0f };
			float                                      vy{ 0.0f };
			float                                      vz{ 0.0f };
		};
		std::vector<Shard> g_shards;
		std::size_t        g_maxShards{ 128 };
		float              g_defaultHP{ 40.0f };
		bool               g_persist{ true };
		bool               g_deleteCreated{ true };
		std::unordered_set<std::uint32_t> g_brokenRefs;
		std::atomic<std::uint64_t>        g_flushSerial{ 0 };
		std::atomic<std::uint64_t>        g_restoreSerial{ 0 };

		constexpr std::uint64_t kCulled = 1ull;

		struct SegState
		{
			float hp{ 0.0f };
			float maxHp{ 0.0f };
			bool  broken{ false };
			bool  cracked{ false };
		};
		std::unordered_map<std::uint32_t, std::unordered_map<std::string, SegState>> g_hp;
		std::unordered_map<std::uint32_t, std::string> g_lastBroken;

		constexpr int kKindBreak = 1;
		constexpr int kKindCrack = 2;
		constexpr int kKindRestore = 3;

		struct BreakEvent
		{
			std::uint32_t formID{ 0 };
			std::int32_t  kind{ 0 };
			std::uint32_t leak{ 0 };
			float         x{ 0 };
			float         y{ 0 };
			float         z{ 0 };
			std::string   key;
			std::string   group;
			std::string   hazard;
			std::string   anim;
		};
		std::deque<BreakEvent> g_poll;
		std::vector<BreakEvent> g_dispatch;
		BreakEvent g_current;
		std::vector<std::string> g_handlers;
		constexpr std::size_t kMaxEvents = 64;

		struct Drip
		{
			std::uint32_t owner{ 0 };
			std::uint32_t leak{ 0 };
			std::uint32_t debris{ 48 };
			float         interval{ 1.5f };
			float         acc{ 0.0f };
			float         x{ 0 };
			float         y{ 0 };
			float         z{ 0 };
			std::string   key;
		};
		std::vector<Drip> g_drips;

		bool  g_hitEnabled{ true };
		float g_hitAmount{ 18.0f };
		float g_hitRadius{ 48.0f };
		int   g_chainDepth{ 0 };

		[[nodiscard]] float Clamp01(float a_v) noexcept
		{
			return std::clamp(a_v, 0.0f, 1.0f);
		}

		struct MorphRest
		{
			float scale{ 1.0f };
			float axisLen[3]{ 1.0f, 1.0f, 1.0f };
			bool  captured{ false };
		};
		std::unordered_map<std::uint32_t, std::unordered_map<std::string, MorphRest>> g_rest;

		// Refs TESForm::LookupByID cannot find (live projectiles), held while a
		// caller drives their parts (PinRef / ForgetRef). Without this Tick()
		// dropped a round's state the frame after SetFill, rest pose included,
		// so the next SetFill captured the swollen size as rest (2026-12-06).
		std::mutex                                                          g_pinLock;
		std::unordered_map<std::uint32_t, RE::NiPointer<RE::TESObjectREFR>> g_pinned;
		// Refs whose broken parts spill no liquid (no splash, no drip): Conduit bolts
		// by default. A bolt burst spilling every part's authored leak flooded the fluid
		// sim and froze the game for seconds in Wetness (2026-12-07).
		std::unordered_set<std::uint32_t> g_quiet;

		[[nodiscard]] bool IsQuiet(std::uint32_t a_id)
		{
			const std::scoped_lock lock{ g_pinLock };
			return g_quiet.contains(a_id);
		}

		[[nodiscard]] RE::TESObjectREFR* ResolveRef(std::uint32_t a_id)
		{
			{
				const std::scoped_lock lock{ g_pinLock };
				if (const auto it = g_pinned.find(a_id); it != g_pinned.end()) {
					return it->second.get();
				}
			}
			auto* form = RE::TESForm::LookupByID(a_id);
			return form ? form->As<RE::TESObjectREFR>() : nullptr;
		}

		[[nodiscard]] std::string LowerCopy(std::string_view a_text);
		[[nodiscard]] std::string_view NodeName(RE::NiAVObject* a_obj);

		[[nodiscard]] bool NameIsGarmentSwell(std::string_view a_name)
		{
			return a_name.find("MAG") != std::string_view::npos ||
			       a_name.find("SFMAG") != std::string_view::npos ||
			       a_name.find("liner") != std::string_view::npos;
		}

		[[nodiscard]] float ColumnLength(const RE::NiMatrix3& a_m, int a_col)
		{
			const float x = a_m[0][static_cast<std::size_t>(a_col)];
			const float y = a_m[1][static_cast<std::size_t>(a_col)];
			const float z = a_m[2][static_cast<std::size_t>(a_col)];
			return std::sqrt(x * x + y * y + z * z);
		}

		void SetColumnLength(RE::NiMatrix3& a_m, int a_col, float a_len)
		{
			const float cur = ColumnLength(a_m, a_col);
			if (cur <= 1.0e-8f || a_len < 0.0f) {
				return;
			}
			const float s = a_len / cur;
			const auto c = static_cast<std::size_t>(a_col);
			a_m[0][c] *= s;
			a_m[1][c] *= s;
			a_m[2][c] *= s;
		}

		MorphRest& CaptureRest(std::uint32_t a_owner, RE::NiAVObject* a_obj)
		{
			auto key = LowerCopy(NodeName(a_obj));
			if (key.empty()) {
				key = "?";
			}
			auto& rest = g_rest[a_owner][key];
			if (!rest.captured) {
				rest.scale = a_obj->local.scale;
				if (rest.scale <= 1.0e-4f) {
					rest.scale = 1.0f;
				}
				for (int c = 0; c < 3; ++c) {
					rest.axisLen[c] = ColumnLength(a_obj->local.rotate, c);
					if (rest.axisLen[c] <= 1.0e-4f) {
						rest.axisLen[c] = 1.0f;
					}
				}
				rest.captured = true;
			}
			return rest;
		}

		[[nodiscard]] bool NameIsSwellHandle(std::string_view a_name, const Tags& a_tags)
		{
			return a_tags.hasSwell || a_tags.hasExpand || NameIsGarmentSwell(a_name) ||
			       TagContainsFold(a_name, "FLP_Swell") || TagContainsFold(a_name, "FLP_Expand") ||
			       TagStartsFold(a_name, "Swell_") || TagStartsFold(a_name, "Expand_");
		}

		[[nodiscard]] bool NameIsCompressHandle(std::string_view a_name, const Tags& a_tags)
		{
			return a_tags.hasCompress || a_tags.hasShrink ||
			       TagContainsFold(a_name, "FLP_Compress") || TagContainsFold(a_name, "FLP_Deform") ||
			       TagStartsFold(a_name, "Compress_") || TagStartsFold(a_name, "Deform_");
		}

		[[nodiscard]] bool NameIsCollisionMesh(std::string_view a_name)
		{
			return TagStartsFold(a_name, "collision_") || TagStartsFold(a_name, "col_") ||
			       TagContainsFold(a_name, "FLP_Collide") || TagContainsFold(a_name, "FLP_Collision");
		}

		[[nodiscard]] bool NameIsCollisionHandle(std::string_view a_name, RE::NiAVObject* a_obj)
		{
			if (a_obj && a_obj->collisionObject) {
				return true;
			}
			return NameIsCollisionMesh(a_name) || TagContainsFold(a_name, "bhk");
		}

		[[nodiscard]] bool IsSegmentNode(RE::NiAVObject* a_obj);

		[[nodiscard]] std::string NodeStem(std::string_view a_name)
		{
			auto cut = a_name;
			auto clip_fold = [&](std::string_view a_mark) {
				if (a_mark.empty() || cut.size() < a_mark.size()) {
					return;
				}
				for (std::size_t i = 0; i + a_mark.size() <= cut.size(); ++i) {
					if (TagStartsFold(cut.substr(i), a_mark)) {
						cut = cut.substr(0, i);
						return;
					}
				}
			};
			clip_fold("|FLP");
			clip_fold(" FLP:");
			if (const auto semi = cut.find(';'); semi != std::string_view::npos) {
				cut = cut.substr(0, semi);
			}
			while (!cut.empty() && std::isspace(static_cast<unsigned char>(cut.front()))) {
				cut.remove_prefix(1);
			}
			while (!cut.empty() && std::isspace(static_cast<unsigned char>(cut.back()))) {
				cut.remove_suffix(1);
			}
			return LowerCopy(cut);
		}

		[[nodiscard]] std::string CollisionBodyStem(std::string_view a_name)
		{
			auto stem = NodeStem(a_name);
			constexpr std::string_view kPref[] = {
				"collision_", "col_", "flp_collide_", "flp_collision_", "bhk_"
			};
			for (const auto p : kPref) {
				if (stem.size() > p.size() && stem.compare(0, p.size(), p) == 0) {
					stem.erase(0, p.size());
					break;
				}
			}
			constexpr std::string_view kSuf[] = {
				"_collision", "_collide", "_havok", "_bhk", "_col"
			};
			for (const auto s : kSuf) {
				if (stem.size() > s.size() && stem.compare(stem.size() - s.size(), s.size(), s) == 0) {
					stem.resize(stem.size() - s.size());
					break;
				}
			}
			return stem;
		}

		[[nodiscard]] bool IsCollisionFolder(std::string_view a_name)
		{
			const auto stem = NodeStem(a_name);
			return stem == "collision" || stem == "collisions" || stem == "bhk" ||
			       stem == "havok" || stem == "hkx" || stem == "collide";
		}

		[[nodiscard]] bool CollisionMatchesVisual(RE::NiAVObject* a_col, RE::NiAVObject* a_visual)
		{
			if (!a_col || !a_visual || a_col == a_visual) {
				return false;
			}
			const auto colName = NodeName(a_col);
			const auto visName = NodeName(a_visual);
			if (NameIsCollisionMesh(visName)) {
				return false;
			}
			if (!NameIsCollisionHandle(colName, a_col) && !NameIsCollisionMesh(colName)) {
				return false;
			}
			const auto colStem = CollisionBodyStem(colName);
			const auto visStem = NodeStem(visName);
			const auto colTags = ParseTags(colName);
			const auto visTags = ParseTags(visName);
			if (!visTags.id.empty() && !colTags.id.empty() && visTags.id == colTags.id) {
				return true;
			}
			if (!colStem.empty() && colStem == visStem) {
				return true;
			}
			if (!visTags.id.empty() && colStem == visTags.id) {
				return true;
			}
			if (!colTags.id.empty() && colTags.id == visStem) {
				return true;
			}
			return false;
		}

		[[nodiscard]] float MorphFactor(float a_fill, float a_swell, float a_shrink) noexcept
		{
			return std::max(0.05f, 1.0f - a_shrink * (1.0f - a_fill) + a_swell * a_fill);
		}

		struct MorphCensus
		{
			int  morphs{ 0 };
			int  visuals{ 0 };
			int  collisions{ 0 };
			bool rootIsMorph{ false };
			bool optIn{ false };
			bool optOut{ false };
		};

		void CensusWalk(RE::NiAVObject* a_obj, MorphCensus& a_c, bool a_isRoot)
		{
			if (!a_obj) {
				return;
			}
			const auto name = NodeName(a_obj);
			const auto tags = ParseTags(name);
			const bool morph = NameIsSwellHandle(name, tags) || NameIsCompressHandle(name, tags);
			const bool col = NameIsCollisionHandle(name, a_obj);
			if (tags.hasCollide) {
				if (tags.collide <= 0) {
					a_c.optOut = true;
				} else {
					a_c.optIn = true;
				}
			}
			if (morph) {
				++a_c.morphs;
				if (a_isRoot) {
					a_c.rootIsMorph = true;
				}
			}
			if (col && !morph) {
				++a_c.collisions;
			} else if (a_obj->GetAsNiNode() == nullptr || morph) {
				++a_c.visuals;
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					CensusWalk(child.get(), a_c, false);
				}
			}
		}

		[[nodiscard]] MorphCensus CensusOf(RE::NiAVObject* a_root)
		{
			MorphCensus c;
			CensusWalk(a_root, c, true);
			return c;
		}

		[[nodiscard]] bool WantsRefScale(RE::TESObjectREFR* a_ref, const MorphCensus& a_c, const Tracked& a_st)
		{
			if (!a_ref) {
				return false;
			}
			if (a_c.optOut) {
				return false;
			}
			if (a_c.optIn) {
				return true;
			}
			if (!g_resizeCollision) {
				return false;
			}
			// LiveProjectile already SetScale's the PROJ each frame.
			if (a_ref->As<RE::Projectile>()) {
				return false;
			}
			const bool whole = a_c.rootIsMorph || a_c.morphs == 0 ||
			                   (a_c.morphs >= 1 && a_c.visuals <= a_c.morphs);
			// Player / NPC capsule: whole-body MorphTo and shrink traps.
			// MAG / one-plate swell stays per-mesh so that mesh's collision
			// follows the piece, not the actor scale.
			if (a_ref->As<RE::Actor>()) {
				return whole || a_st.shrink > 0.001f;
			}
			return whole;
		}

		void Refresh3D(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_root)
		{
			if (!a_root) {
				return;
			}
			RE::NiUpdateData upd;
			upd.delta = 0.0f;
			(void)a_root->Update(&upd);
			(void)a_root->UpdateWorldData(&upd);
			(void)a_root->UpdateTransformAndBounds(&upd);
			if (a_ref) {
				a_ref->Set3DUpdateFlag(1u);
			}
		}

		// Collapse or restore Havok-bearing nodes to match a visual mesh change.
		// factor < 0 restores CaptureRest scale (show / un-cull).
		void ScaleCollisionWithMesh(std::uint32_t a_owner, RE::NiAVObject* a_obj, float a_factor)
		{
			if (!a_obj) {
				return;
			}
			const auto name = NodeName(a_obj);
			const bool col = NameIsCollisionHandle(name, a_obj);
			if (col || a_obj->collisionObject) {
				auto& rest = CaptureRest(a_owner, a_obj);
				if (a_factor < 0.0f) {
					a_obj->local.scale = rest.scale;
				} else {
					a_obj->local.scale = rest.scale * std::max(0.02f, a_factor);
				}
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					ScaleCollisionWithMesh(a_owner, child.get(), a_factor);
				}
			}
			if (NameIsCollisionMesh(name)) {
				return;
			}
			auto* parent = a_obj->parent ? a_obj->parent->GetAsNiNode() : nullptr;
			if (!parent) {
				return;
			}
			std::vector<RE::NiAVObject*> sibs;
			for (auto& child : parent->Children()) {
				auto* sib = child.get();
				if (sib && sib != a_obj && CollisionMatchesVisual(sib, a_obj)) {
					sibs.push_back(sib);
				}
			}
			for (auto* sib : sibs) {
				ScaleCollisionWithMesh(a_owner, sib, a_factor);
			}
		}

		void ApplyRefScale(RE::TESObjectREFR* a_ref, Tracked& a_st, float a_fill)
		{
			if (!a_ref) {
				return;
			}
			if (a_st.restScale <= 1.0e-4f) {
				a_st.restScale = a_ref->GetScale();
				if (a_st.restScale <= 1.0e-4f) {
					a_st.restScale = 1.0f;
				}
			}
			const float factor = MorphFactor(a_fill, a_st.swell, a_st.shrink);
			const float want = a_st.restScale * factor;
			if (auto* proj = a_ref->As<RE::Projectile>()) {
				proj->scale = want;
			}
			a_ref->SetScale(want);
		}

		void RestoreRefScale(RE::TESObjectREFR* a_ref, Tracked& a_st)
		{
			if (!a_ref || a_st.restScale <= 1.0e-4f) {
				return;
			}
			if (auto* proj = a_ref->As<RE::Projectile>()) {
				proj->scale = a_st.restScale;
			}
			a_ref->SetScale(a_st.restScale);
		}

		void ApplyNodeMorph(
			RE::NiAVObject* a_obj,
			std::uint32_t   a_owner,
			float           a_fill,
			float           a_refSwell,
			float           a_refShrink,
			bool            a_skipUniform)
		{
			if (!a_obj) {
				return;
			}
			const auto name = NodeName(a_obj);
			const auto tags = ParseTags(name);
			const bool swellHandle = NameIsSwellHandle(name, tags);
			const bool compressHandle = NameIsCompressHandle(name, tags);
			if (!swellHandle && !compressHandle) {
				return;
			}

			float swellAmt = 0.0f;
			if (swellHandle) {
				if (tags.hasExpand && tags.expand > 0.0f) {
					swellAmt = tags.expand;
				} else if (tags.hasSwell) {
					swellAmt = tags.swell;
				} else {
					swellAmt = a_refSwell;
				}
			}
			float shrinkAmt = 0.0f;
			if (compressHandle) {
				if (tags.hasCompress && tags.compress > 0.0f) {
					shrinkAmt = tags.compress;
				} else if (tags.hasShrink && tags.shrink > 0.0f) {
					shrinkAmt = tags.shrink;
				} else if (a_refShrink > 0.0f) {
					shrinkAmt = a_refShrink;
				} else {
					shrinkAmt = g_defaultCompress;
				}
			}
			const float factor = MorphFactor(a_fill, swellAmt, shrinkAmt);
			auto& rest = CaptureRest(a_owner, a_obj);
			const auto axis = tags.axis;
			if (axis == DeformAxis::All) {
				if (!a_skipUniform) {
					a_obj->local.scale = rest.scale * factor;
				}
				for (int c = 0; c < 3; ++c) {
					SetColumnLength(a_obj->local.rotate, c, rest.axisLen[c]);
				}
			} else {
				a_obj->local.scale = rest.scale;
				const int squash = static_cast<int>(axis) - 1;
				for (int c = 0; c < 3; ++c) {
					const float len = rest.axisLen[c] * (c == squash ? factor : 1.0f);
					SetColumnLength(a_obj->local.rotate, c, len);
				}
			}
			if (!a_skipUniform) {
				ScaleCollisionWithMesh(a_owner, a_obj, factor);
			}
		}

		[[nodiscard]] bool CollisionFollowsAncestor(RE::NiAVObject* a_obj)
		{
			if (!a_obj) {
				return false;
			}
			for (auto* p = a_obj->parent; p; p = p->parent) {
				const auto name = NodeName(p);
				const auto tags = ParseTags(name);
				if (NameIsSwellHandle(name, tags) || NameIsCompressHandle(name, tags)) {
					return true;
				}
				if (IsSegmentNode(p) && !NameIsCollisionMesh(name)) {
					return true;
				}
			}
			return false;
		}

		void ApplyCollisionMorph(
			RE::NiAVObject* a_obj,
			std::uint32_t   a_owner,
			float           a_fill,
			float           a_refSwell,
			float           a_refShrink)
		{
			if (!a_obj) {
				return;
			}
			const auto name = NodeName(a_obj);
			if (!NameIsCollisionHandle(name, a_obj)) {
				return;
			}
			const auto tags = ParseTags(name);
			if (NameIsSwellHandle(name, tags) || NameIsCompressHandle(name, tags)) {
				return;
			}
			if (CollisionFollowsAncestor(a_obj)) {
				return;
			}
			const float factor = MorphFactor(a_fill, a_refSwell, a_refShrink);
			auto& rest = CaptureRest(a_owner, a_obj);
			a_obj->local.scale = rest.scale * factor;
		}

		void WalkApply(
			RE::NiAVObject* a_obj,
			std::uint32_t   a_owner,
			float           a_fill,
			float           a_refSwell,
			float           a_refShrink,
			bool            a_skipUniform)
		{
			if (!a_obj) {
				return;
			}
			if ((a_obj->flags & kCulled) != 0) {
				if (g_resizeCollision) {
					ScaleCollisionWithMesh(a_owner, a_obj, 0.02f);
				}
				if (auto* node = a_obj->GetAsNiNode()) {
					for (auto& child : node->Children()) {
						WalkApply(child.get(), a_owner, a_fill, a_refSwell, a_refShrink, a_skipUniform);
					}
				}
				return;
			}
			const auto name = NodeName(a_obj);
			const auto tags = ParseTags(name);
			if (NameIsSwellHandle(name, tags) || NameIsCompressHandle(name, tags)) {
				ApplyNodeMorph(a_obj, a_owner, a_fill, a_refSwell, a_refShrink, a_skipUniform);
			} else if (!a_skipUniform) {
				ApplyCollisionMorph(a_obj, a_owner, a_fill, a_refSwell, a_refShrink);
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					WalkApply(child.get(), a_owner, a_fill, a_refSwell, a_refShrink, a_skipUniform);
				}
			}
		}

		void RestoreRest(RE::NiAVObject* a_obj, std::uint32_t a_owner)
		{
			if (!a_obj) {
				return;
			}
			auto key = LowerCopy(NodeName(a_obj));
			if (key.empty()) {
				key = "?";
			}
			if (auto owner = g_rest.find(a_owner); owner != g_rest.end()) {
				if (auto it = owner->second.find(key); it != owner->second.end() && it->second.captured) {
					a_obj->local.scale = it->second.scale;
					for (int c = 0; c < 3; ++c) {
						SetColumnLength(a_obj->local.rotate, c, it->second.axisLen[c]);
					}
				}
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					RestoreRest(child.get(), a_owner);
				}
			}
		}

		[[nodiscard]] RE::NiAVObject* Root3D(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			const auto lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}

		[[nodiscard]] bool IsUnder(RE::NiAVObject* a_obj, RE::NiAVObject* a_ancestor)
		{
			if (!a_obj || !a_ancestor) {
				return false;
			}
			for (auto* p = a_obj; p; p = p->parent) {
				if (p == a_ancestor) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool AlreadyHeld(RE::NiAVObject* a_obj)
		{
			if (!a_obj) {
				return false;
			}
			for (const auto& shard : g_shards) {
				if (shard.node.get() == a_obj || IsUnder(a_obj, shard.node.get())) {
					return true;
				}
				for (const auto& extra : shard.extras) {
					if (extra.get() == a_obj || IsUnder(a_obj, extra.get())) {
						return true;
					}
				}
			}
			return false;
		}

		[[nodiscard]] std::string LowerCopy(std::string_view a_text)
		{
			std::string out{ a_text };
			for (auto& c : out) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return out;
		}

		[[nodiscard]] bool EqualFold(std::string_view a_a, std::string_view a_b)
		{
			if (a_a.size() != a_b.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_a.size(); ++i) {
				const auto ca = static_cast<char>(std::tolower(static_cast<unsigned char>(a_a[i])));
				const auto cb = static_cast<char>(std::tolower(static_cast<unsigned char>(a_b[i])));
				if (ca != cb) {
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] std::uint32_t HazardMaterial(std::string_view a_hazard)
		{
			if (a_hazard.empty()) {
				return 0;
			}
			const auto s = LowerCopy(a_hazard);
			auto has = [&](std::string_view tok) {
				return s.find(tok) != std::string::npos;
			};
			if (has("lava") || has("melt") || has("magma")) {
				return static_cast<std::uint32_t>(Emit::Material::Lava);
			}
			if (has("fire") || has("burn") || has("flame") || has("ignite") || has("ember")) {
				return static_cast<std::uint32_t>(Emit::Material::Ember);
			}
			if (has("rad") || has("plasma") || has("spark") || has("electric") || has("arc") || has("shock")) {
				return static_cast<std::uint32_t>(Emit::Material::Plasma);
			}
			if (has("vent") || has("air") || has("depress") || has("vac") || has("atmo") || has("mist")) {
				return static_cast<std::uint32_t>(Emit::Material::Mist);
			}
			if (has("oil")) {
				return static_cast<std::uint32_t>(Emit::Material::Oil);
			}
			if (has("acid")) {
				return static_cast<std::uint32_t>(Emit::Material::Acid);
			}
			if (has("blood")) {
				return static_cast<std::uint32_t>(Emit::Material::Blood);
			}
			if (has("cool") || has("water")) {
				return static_cast<std::uint32_t>(Emit::Material::Water);
			}
			return 0;
		}

		enum class LimbHint : std::uint8_t
		{
			None = 0,
			Head,
			Torso,
			LArm,
			RArm,
			LLeg,
			RLeg
		};

		[[nodiscard]] LimbHint HintFromLimb(RE::BGSBodyPartDefs::LIMB_ENUM a_limb)
		{
			using L = RE::BGSBodyPartDefs::LIMB_ENUM;
			switch (a_limb) {
			case L::kHead1:
			case L::kHead2:
			case L::kEye1:
			case L::kLookAt1:
			case L::kBrain:
			case L::kFaceTargetSource:
				return LimbHint::Head;
			case L::kTorso:
			case L::kPelvis:
			case L::kCom:
			case L::kRoot:
				return LimbHint::Torso;
			case L::kLeftArm1:
			case L::kLeftArm2:
				return LimbHint::LArm;
			case L::kRightArm1:
			case L::kRightArm2:
				return LimbHint::RArm;
			case L::kLeftLeg1:
			case L::kLeftLeg2:
			case L::kLeftLeg3:
			case L::kLeftFoot:
				return LimbHint::LLeg;
			case L::kRightLeg1:
			case L::kRightLeg2:
			case L::kRightLeg3:
			case L::kRightFoot:
				return LimbHint::RLeg;
			default:
				return LimbHint::None;
			}
		}

		[[nodiscard]] LimbHint HintFromQuery(std::string_view a_q)
		{
			if (a_q == "larm" || a_q == "leftarm" || a_q == "left_arm" || a_q == "l_arm") {
				return LimbHint::LArm;
			}
			if (a_q == "rarm" || a_q == "rightarm" || a_q == "right_arm" || a_q == "r_arm") {
				return LimbHint::RArm;
			}
			if (a_q == "lleg" || a_q == "leftleg" || a_q == "left_leg" || a_q == "l_leg") {
				return LimbHint::LLeg;
			}
			if (a_q == "rleg" || a_q == "rightleg" || a_q == "right_leg" || a_q == "r_leg") {
				return LimbHint::RLeg;
			}
			if (a_q == "head" || a_q == "skull" || a_q == "brain") {
				return LimbHint::Head;
			}
			if (a_q == "torso" || a_q == "chest" || a_q == "pelvis") {
				return LimbHint::Torso;
			}
			return LimbHint::None;
		}

		[[nodiscard]] bool MatchesLimb(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_obj, LimbHint a_hint);

		[[nodiscard]] bool HayHasAny(const std::string& a_hay, std::initializer_list<const char*> a_toks)
		{
			for (const auto* tok : a_toks) {
				if (tok && a_hay.find(tok) != std::string::npos) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] std::string_view NodeName(RE::NiAVObject* a_obj)
		{
			if (!a_obj || !a_obj->name.c_str()) {
				return {};
			}
			return a_obj->name.c_str();
		}

		[[nodiscard]] bool IsSegmentNode(RE::NiAVObject* a_obj)
		{
			if (!a_obj) {
				return false;
			}
			const auto name = NodeName(a_obj);
			if (name.empty()) {
				return false;
			}
			const auto tags = ParseTags(name);
			if (tags.hasHp || tags.hasBreak || tags.hasDetach || tags.hasMat || tags.hasLeak ||
			    tags.startHidden || tags.crack >= 0.0f || !tags.id.empty() ||
			       !tags.reveal.empty() || !tags.group.empty() || !tags.swap.empty() ||
			       !tags.hazard.empty() || !tags.anim.empty() || tags.drip > 0.0f || tags.radius > 0.0f ||
			       !tags.chain.empty() || tags.hasWeak || tags.hasResist) {
				return true;
			}
			return LooksLikeSegment(name);
		}

		[[nodiscard]] std::string SegmentKey(RE::NiAVObject* a_obj)
		{
			const auto name = NodeName(a_obj);
			const auto tags = ParseTags(name);
			if (!tags.id.empty()) {
				return tags.id;
			}
			return LowerCopy(name);
		}

		void BindCollisionToBody(RE::NiAVObject* a_root, RE::NiAVObject* a_visual);
		void BindAllCollision(RE::NiAVObject* a_root);
		void RefreshNode3D(RE::NiAVObject* a_node);

		void SetCulled(RE::NiAVObject* a_obj, bool a_hide, RE::TESObjectREFR* a_ref = nullptr)
		{
			if (!a_obj) {
				return;
			}
			if (a_hide) {
				a_obj->flags |= kCulled;
			} else {
				a_obj->flags &= ~kCulled;
			}
			if (a_ref && g_resizeCollision) {
				BindCollisionToBody(Root3D(a_ref), a_obj);
				ScaleCollisionWithMesh(a_ref->GetFormID(), a_obj, a_hide ? 0.02f : -1.0f);
				Refresh3D(a_ref, a_obj);
			}
		}

		[[nodiscard]] bool IsCulled(RE::NiAVObject* a_obj)
		{
			return a_obj && (a_obj->flags & kCulled) != 0;
		}

		// Segment memo (2026-12-11; user: staged spell models should not be searched again on every call). Nearly
		// every entry point lists a model's segments first, and listing walks the scene graph several times (the
		// collision bind is a walk per segment). A staged bolt asks every frame. The list is now kept per reference
		// while nothing changed: same 3D root, same graph generation, and younger than half a second. The generation
		// goes up wherever this module re-parents or drops a node or re-reads segment records, so a kept list never
		// outlives a break, a detach or a new sidecar. Kept nodes are held by NiPointer, so a stale one cannot dangle.
		inline std::atomic<std::uint64_t> g_graphGen{ 1 };
		inline std::mutex                 g_segMemoLock;

		void GraphChanged() noexcept
		{
			g_graphGen.fetch_add(1, std::memory_order_relaxed);
		}

		struct SegMemo
		{
			RE::NiAVObject*                              root{ nullptr };
			std::uint64_t                                gen{ 0 };
			std::chrono::steady_clock::time_point        at{};
			std::vector<RE::NiPointer<RE::NiAVObject>>   nodes;
		};
		inline std::unordered_map<std::uint32_t, SegMemo> g_segMemo;

		struct BoundMemo
		{
			std::uint64_t                         gen{ 0 };
			std::chrono::steady_clock::time_point at{};
		};
		inline std::unordered_map<RE::NiAVObject*, BoundMemo> g_boundMemo;

		[[nodiscard]] bool MemoFresh(std::uint64_t a_gen, std::chrono::steady_clock::time_point a_at)
		{
			return a_gen == g_graphGen.load(std::memory_order_relaxed) &&
			       std::chrono::steady_clock::now() - a_at < std::chrono::milliseconds(500);
		}

		void CollectSegments(RE::NiAVObject* a_obj, std::vector<RE::NiAVObject*>& a_out)
		{
			if (!a_obj) {
				return;
			}
			if (IsSegmentNode(a_obj) && !NameIsCollisionMesh(NodeName(a_obj))) {
				a_out.push_back(a_obj);
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					CollectSegments(child.get(), a_out);
				}
			}
		}

		[[nodiscard]] bool CollisionOwnedByOther(RE::NiAVObject* a_col, RE::NiAVObject* a_visual)
		{
			if (!a_col || !a_visual) {
				return false;
			}
			if (IsUnder(a_col, a_visual)) {
				return false;
			}
			for (auto* p = a_col->parent; p; p = p->parent) {
				if (p == a_visual) {
					return false;
				}
				if (IsSegmentNode(p) && !NameIsCollisionMesh(NodeName(p))) {
					return true;
				}
			}
			return false;
		}

		void CollectMatchingCollision(RE::NiAVObject* a_root, RE::NiAVObject* a_visual, std::vector<RE::NiAVObject*>& a_out)
		{
			if (!a_visual) {
				return;
			}
			std::unordered_set<RE::NiAVObject*> seen;
			const auto consider = [&](RE::NiAVObject* a_cand) {
				if (!a_cand || a_cand == a_visual || seen.contains(a_cand)) {
					return;
				}
				if (IsUnder(a_cand, a_visual)) {
					return;
				}
				if (!CollisionMatchesVisual(a_cand, a_visual)) {
					return;
				}
				if (CollisionOwnedByOther(a_cand, a_visual)) {
					return;
				}
				seen.insert(a_cand);
				a_out.push_back(a_cand);
			};
			const auto walkFolder = [&](auto& a_self, RE::NiAVObject* a_folder) -> void {
				if (!a_folder) {
					return;
				}
				consider(a_folder);
				if (auto* node = a_folder->GetAsNiNode()) {
					for (auto& child : node->Children()) {
						a_self(a_self, child.get());
					}
				}
			};

			if (auto* parent = a_visual->parent ? a_visual->parent->GetAsNiNode() : nullptr) {
				for (auto& child : parent->Children()) {
					auto* sib = child.get();
					consider(sib);
					if (sib && sib != a_visual && IsCollisionFolder(NodeName(sib))) {
						walkFolder(walkFolder, sib);
					}
				}
			}

			if (!a_root) {
				return;
			}
			const auto visName = NodeName(a_visual);
			std::string token{ visName.substr(0, visName.find(';')) };
			while (!token.empty() && std::isspace(static_cast<unsigned char>(token.front()))) {
				token.erase(token.begin());
			}
			while (!token.empty() && std::isspace(static_cast<unsigned char>(token.back()))) {
				token.pop_back();
			}
			const auto visStem = NodeStem(visName);
			const auto visTags = ParseTags(visName);
			std::vector<std::string> names;
			auto addName = [&](std::string a_n) {
				if (!a_n.empty()) {
					names.push_back(std::move(a_n));
				}
			};
			constexpr const char* kPref[] = { "collision_", "col_", "FLP_Collide_", "FLP_Collision_" };
			constexpr const char* kSuf[] = { "_collision", "_col" };
			for (const auto* p : kPref) {
				if (!token.empty()) {
					addName(std::string{ p } + token);
				}
				if (!visStem.empty()) {
					addName(std::string{ p } + visStem);
				}
				if (!visTags.id.empty()) {
					addName(std::string{ p } + visTags.id);
				}
			}
			for (const auto* s : kSuf) {
				if (!token.empty()) {
					addName(token + s);
				}
				if (!visStem.empty()) {
					addName(visStem + s);
				}
			}
			for (const auto& n : names) {
				const RE::BSFixedString fs{ n.c_str() };
				consider(a_root->GetObjectByName(fs));
			}
		}

		void AdoptKeepingWorld(RE::NiNode* a_parent, RE::NiAVObject* a_child)
		{
			if (!a_parent || !a_child || a_child == a_parent || a_child->parent == a_parent) {
				return;
			}
			if (IsUnder(a_parent, a_child)) {
				return;
			}
			const auto worldXform = a_child->world;
			RE::NiPointer hold{ a_child };
			if (auto* oldParent = a_child->parent) {
				oldParent->RemoveChild(a_child);
			}
			a_child->local = a_parent->world.Inverse() * worldXform;
			a_parent->AddChild(a_child);
			GraphChanged();
		}

		void BindCollisionToBody(RE::NiAVObject* a_root, RE::NiAVObject* a_visual)
		{
			if (!a_visual || NameIsCollisionMesh(NodeName(a_visual))) {
				return;
			}
			std::vector<RE::NiAVObject*> matches;
			CollectMatchingCollision(a_root, a_visual, matches);
			auto* host = a_visual->GetAsNiNode();
			if (!host) {
				return;
			}
			for (auto* col : matches) {
				AdoptKeepingWorld(host, col);
			}
		}

		void CollectMorphHandles(RE::NiAVObject* a_obj, std::vector<RE::NiAVObject*>& a_out)
		{
			if (!a_obj) {
				return;
			}
			const auto name = NodeName(a_obj);
			if (!NameIsCollisionMesh(name)) {
				const auto tags = ParseTags(name);
				if (NameIsSwellHandle(name, tags) || NameIsCompressHandle(name, tags)) {
					a_out.push_back(a_obj);
				}
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					CollectMorphHandles(child.get(), a_out);
				}
			}
		}

		void BindAllCollision(RE::NiAVObject* a_root)
		{
			if (!a_root) {
				return;
			}
			{
				const std::scoped_lock lock{ g_segMemoLock };
				if (auto it = g_boundMemo.find(a_root); it != g_boundMemo.end() && MemoFresh(it->second.gen, it->second.at)) {
					return;
				}
			}
			struct Remember
			{
				RE::NiAVObject* root;
				~Remember()
				{
					const std::scoped_lock lock{ g_segMemoLock };
					if (g_boundMemo.size() >= 512) {
						g_boundMemo.clear();
					}
					g_boundMemo[root] = BoundMemo{ g_graphGen.load(std::memory_order_relaxed), std::chrono::steady_clock::now() };
				}
			} remember{ a_root };
			std::vector<RE::NiAVObject*> segs;
			CollectSegments(a_root, segs);
			for (auto* seg : segs) {
				BindCollisionToBody(a_root, seg);
			}
			std::vector<RE::NiAVObject*> morphs;
			CollectMorphHandles(a_root, morphs);
			for (auto* morph : morphs) {
				BindCollisionToBody(a_root, morph);
			}
		}

		void RefreshNode3D(RE::NiAVObject* a_node)
		{
			if (!a_node) {
				return;
			}
			RE::NiUpdateData upd;
			upd.delta = 0.0f;
			(void)a_node->Update(&upd);
			(void)a_node->UpdateWorldData(&upd);
			(void)a_node->UpdateTransformAndBounds(&upd);
		}

		[[nodiscard]] RE::NiAVObject* FindSegmentNode(RE::NiAVObject* a_root, std::string_view a_name)
		{
			if (!a_root) {
				return nullptr;
			}
			if (a_name.empty() || EqualFold(a_name, "root") || EqualFold(a_name, "*")) {
				return nullptr;
			}
			const RE::BSFixedString exact{ std::string{ a_name }.c_str() };
			if (auto* hit = a_root->GetObjectByName(exact)) {
				return hit;
			}
			std::vector<RE::NiAVObject*> segs;
			if (auto* node = a_root->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					CollectSegments(child.get(), segs);
				}
			} else {
				CollectSegments(a_root, segs);
			}
			for (auto* seg : segs) {
				if (EqualFold(NodeName(seg), a_name) || SegmentKey(seg) == LowerCopy(a_name)) {
					return seg;
				}
			}
			return nullptr;
		}

		SegState& SeedHP(std::uint32_t a_owner, RE::NiAVObject* a_obj)
		{
			auto key = SegmentKey(a_obj);
			auto& slot = g_hp[a_owner][key];
			if (slot.maxHp <= 0.0f && !slot.broken) {
				const auto tags = ParseTags(NodeName(a_obj));
				float hp = g_defaultHP;
				Seg::Record rec;
				if (Seg::Find(a_owner, key, rec)) {
					hp = rec.hp;
				} else if (tags.hasHp) {
					hp = tags.hp;
				} else if (tags.hasMat) {
					hp = Catalog::BreakHP(tags.material);
				}
				slot.hp = hp;
				slot.maxHp = std::max(1.0f, hp);
			}
			return slot;
		}

		void KickShard(Shard& a_shard, float a_ix, float a_iy, float a_iz)
		{
			a_shard.vx += a_ix;
			a_shard.vy += a_iy;
			a_shard.vz += a_iz;
		}

		[[nodiscard]] RE::NiNode* WorldAttach()
		{
			auto* graph = RE::Main::GetWorldRoot();
			if (!graph) {
				return nullptr;
			}
			auto* camRoot = graph->cameraRoot.get();
			if (camRoot && camRoot->parent) {
				return camRoot->parent;
			}
			return camRoot ? camRoot->GetAsNiNode() : nullptr;
		}

		[[nodiscard]] bool PieceWantsDetach(RE::NiAVObject* a_obj, float a_fill, bool a_force)
		{
			if (!a_obj || AlreadyHeld(a_obj)) {
				return false;
			}
			const std::string_view name{ a_obj->name.c_str() ? a_obj->name.c_str() : "" };
			const auto tags = ParseTags(name);
			const bool named = name.find("FLP_Detach") != std::string_view::npos ||
			                   name.find("flp_detach") != std::string_view::npos;
			if (!tags.hasDetach && !named) {
				return false;
			}
			if (a_force) {
				return true;
			}
			const float thresh = tags.hasDetach ? tags.detach : 0.85f;
			return a_fill + 1.0e-4f >= thresh;
		}

		void CollectDetachable(RE::NiAVObject* a_obj, float a_fill, bool a_force, std::vector<RE::NiAVObject*>& a_out)
		{
			if (!a_obj) {
				return;
			}
			if (NameIsCollisionMesh(NodeName(a_obj))) {
				if (auto* node = a_obj->GetAsNiNode()) {
					for (auto& child : node->Children()) {
						CollectDetachable(child.get(), a_fill, a_force, a_out);
					}
				}
				return;
			}
			if (PieceWantsDetach(a_obj, a_fill, a_force)) {
				a_out.push_back(a_obj);
				return;
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					CollectDetachable(child.get(), a_fill, a_force, a_out);
				}
			}
		}

		void DropNode(RE::NiAVObject* a_node)
		{
			if (!a_node) {
				return;
			}
			if (auto* parent = a_node->parent) {
				parent->RemoveChild(a_node);
			}
			a_node->flags |= kCulled;
			GraphChanged();
		}

		void DropShard(Shard& a_shard)
		{
			DropNode(a_shard.node.get());
			a_shard.node.reset();
			for (auto& extra : a_shard.extras) {
				DropNode(extra.get());
				extra.reset();
			}
			a_shard.extras.clear();
		}

		void ReparentToWorld(RE::NiAVObject* a_node)
		{
			if (!a_node) {
				return;
			}
			const auto worldXform = a_node->world;
			RE::NiPointer hold{ a_node };
			GraphChanged();
			if (auto* oldParent = a_node->parent) {
				oldParent->RemoveChild(a_node);
			}
			if (auto* world = WorldAttach()) {
				a_node->local = world->world.Inverse() * worldXform;
				world->AddChild(a_node);
			} else {
				a_node->local = worldXform;
			}
		}

		void LaunchShard(
			RE::TESObjectREFR* a_ref,
			RE::NiAVObject*    a_piece,
			float              a_life,
			float              a_ix,
			float              a_iy,
			float              a_iz,
			float              a_kickZ)
		{
			auto* root = Root3D(a_ref);
			BindCollisionToBody(root, a_piece);
			std::vector<RE::NiAVObject*> extras;
			CollectMatchingCollision(root, a_piece, extras);

			ReparentToWorld(a_piece);
			Shard shard;
			shard.node = RE::NiPointer<RE::NiAVObject>{ a_piece };
			shard.owner = a_ref->GetFormID();
			shard.life = a_life;
			if (a_kickZ != 0.0f) {
				shard.vz += a_kickZ;
			}
			KickShard(shard, a_ix, a_iy, a_iz);

			for (auto* extra : extras) {
				if (!extra || extra == a_piece || IsUnder(extra, a_piece)) {
					continue;
				}
				ReparentToWorld(extra);
				shard.extras.emplace_back(extra);
			}
			RefreshNode3D(a_piece);
			for (auto& extra : shard.extras) {
				RefreshNode3D(extra.get());
			}
			g_shards.push_back(std::move(shard));
		}

		std::int32_t SplitPieces(RE::TESObjectREFR* a_ref, float a_fill, bool a_force)
		{
			auto* root = Root3D(a_ref);
			if (!root) {
				return 0;
			}
			BindAllCollision(root);
			std::vector<RE::NiAVObject*> pieces;
			if (auto* node = root->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					CollectDetachable(child.get(), a_fill, a_force, pieces);
				}
			} else {
				CollectDetachable(root, a_fill, a_force, pieces);
				if (!pieces.empty() && pieces.front() == root) {
					pieces.clear();
				}
			}

			std::int32_t n = 0;
			for (auto* piece : pieces) {
				if (!piece || AlreadyHeld(piece) || g_shards.size() >= g_maxShards) {
					continue;
				}
				const std::string_view name{ piece->name.c_str() ? piece->name.c_str() : "" };
				const auto tags = ParseTags(name);
				float life = tags.lifetime > 0.0f ? tags.lifetime : g_defaultLifetime;
				const float kickZ = tags.impulse > 0.0f ? tags.impulse : 0.0f;
				LaunchShard(a_ref, piece, life, 0.0f, 0.0f, 0.0f, kickZ);
				++n;
			}
			return n;
		}

		[[nodiscard]] bool ClothingDetach(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_node)
		{
			if (!a_node) {
				return false;
			}
			const auto name = NodeName(a_node);
			const auto tags = ParseTags(name);
			if (tags.hasDetach) {
				return true;
			}
			if (name.find("FLP_Detach") != std::string_view::npos ||
			    name.find("flp_detach") != std::string_view::npos ||
			    name.find("Detach_") != std::string_view::npos) {
				return true;
			}
			if (a_ref) {
				Seg::Record rec;
				if (Seg::Find(a_ref->GetFormID(), SegmentKey(a_node), rec) &&
				    rec.role == Seg::Role::Detach) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool LivingBodyMesh(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_node)
		{
			return a_ref && a_ref->As<RE::Actor>() && a_node && !ClothingDetach(a_ref, a_node);
		}

		[[nodiscard]] bool AllSegments(std::string_view a_name)
		{
			return a_name.empty() || EqualFold(a_name, "root") || EqualFold(a_name, "*");
		}

		void ListSegments(RE::TESObjectREFR* a_ref, std::vector<RE::NiAVObject*>& a_out)
		{
			a_out.clear();
			if (!a_ref) {
				return;
			}
			auto* root = Root3D(a_ref);
			const auto id = a_ref->GetFormID();
			if (root) {
				const std::scoped_lock lock{ g_segMemoLock };
				if (auto it = g_segMemo.find(id); it != g_segMemo.end() && it->second.root == root && MemoFresh(it->second.gen, it->second.at)) {
					a_out.reserve(it->second.nodes.size());
					for (const auto& n : it->second.nodes) {
						a_out.push_back(n.get());
					}
					return;
				}
			}
			Seg::Discover(a_ref);
			BindAllCollision(root);
			const auto recs = Seg::Records(id);
			if (!recs.empty()) {
				for (const auto& rec : recs) {
					if (auto* node = Seg::Resolve(root, rec)) {
						a_out.push_back(node);
					}
				}
			}
			if (a_out.empty() && root) {
				if (auto* node = root->GetAsNiNode()) {
					for (auto& child : node->Children()) {
						CollectSegments(child.get(), a_out);
					}
				} else if (IsSegmentNode(root)) {
					a_out.push_back(root);
				}
			}
			if (root) {
				const std::scoped_lock lock{ g_segMemoLock };
				if (g_segMemo.size() >= 512) {
					g_segMemo.clear();
				}
				auto& m = g_segMemo[id];
				m.root = root;
				m.gen = g_graphGen.load(std::memory_order_relaxed);
				m.at = std::chrono::steady_clock::now();
				m.nodes.clear();
				m.nodes.reserve(a_out.size());
				for (auto* n : a_out) {
					m.nodes.emplace_back(n);
				}
			}
		}

		[[nodiscard]] bool QueryMatches(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_obj, std::string_view a_query)
		{
			if (!a_obj) {
				return false;
			}
			if (AllSegments(a_query)) {
				return true;
			}
			const auto q = LowerCopy(a_query);
			if (SegmentKey(a_obj) == q || EqualFold(NodeName(a_obj), a_query)) {
				return true;
			}
			Seg::Record rec;
			if (Seg::Find(a_ref->GetFormID(), SegmentKey(a_obj), rec) && rec.group == q) {
				return true;
			}
			const auto tags = ParseTags(NodeName(a_obj));
			if (tags.group == q) {
				return true;
			}
			if (const auto hint = HintFromQuery(q); hint != LimbHint::None) {
				return MatchesLimb(a_ref, a_obj, hint);
			}
			return false;
		}

		[[nodiscard]] bool MatchesLimb(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_obj, LimbHint a_hint)
		{
			if (!a_obj || a_hint == LimbHint::None) {
				return false;
			}
			std::string hay = LowerCopy(NodeName(a_obj));
			hay.push_back(' ');
			hay += SegmentKey(a_obj);
			Seg::Record rec;
			if (a_ref && Seg::Find(a_ref->GetFormID(), SegmentKey(a_obj), rec) && !rec.group.empty()) {
				hay.push_back(' ');
				hay += rec.group;
			}
			const auto tags = ParseTags(NodeName(a_obj));
			if (!tags.group.empty()) {
				hay.push_back(' ');
				hay += tags.group;
			}
			switch (a_hint) {
			case LimbHint::Head:
				return HayHasAny(hay, { "head", "skull", "helmet", "brain", "mandible", "jaw" });
			case LimbHint::Torso:
				return HayHasAny(hay, { "torso", "chest", "spine", "pelvis" });
			case LimbHint::LArm:
				return HayHasAny(hay, { "larm", "leftarm", "left_arm", "l_arm", "arm_l", "leftclaw" });
			case LimbHint::RArm:
				return HayHasAny(hay, { "rarm", "rightarm", "right_arm", "r_arm", "arm_r", "rightclaw" });
			case LimbHint::LLeg:
				return HayHasAny(hay, { "lleg", "leftleg", "left_leg", "l_leg", "leg_l", "lfoot", "leftfoot" });
			case LimbHint::RLeg:
				return HayHasAny(hay, { "rleg", "rightleg", "right_leg", "r_leg", "leg_r", "rfoot", "rightfoot" });
			default:
				return false;
			}
		}

		void CollectMatching(RE::TESObjectREFR* a_ref, std::string_view a_query, std::vector<RE::NiAVObject*>& a_out)
		{
			ListSegments(a_ref, a_out);
			if (AllSegments(a_query)) {
				return;
			}
			std::vector<RE::NiAVObject*> hit;
			hit.reserve(a_out.size());
			for (auto* n : a_out) {
				if (QueryMatches(a_ref, n, a_query)) {
					hit.push_back(n);
				}
			}
			if (hit.empty()) {
				if (auto* n = FindSegmentNode(Root3D(a_ref), a_query)) {
					hit.push_back(n);
				}
			}
			a_out = std::move(hit);
		}

		[[nodiscard]] bool SameNodeName(RE::NiAVObject* a_obj, std::string_view a_name)
		{
			if (!a_obj || a_name.empty()) {
				return false;
			}
			return EqualFold(NodeName(a_obj), a_name) || SegmentKey(a_obj) == LowerCopy(a_name);
		}

		void SetNamedCulled(RE::TESObjectREFR* a_ref, std::string_view a_name, bool a_hide)
		{
			if (!a_ref || a_name.empty()) {
				return;
			}
			if (auto* n = FindSegmentNode(Root3D(a_ref), a_name)) {
				SetCulled(n, a_hide, a_ref);
			}
		}

		void PushEvent(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_node, std::int32_t a_kind, const Seg::Record* a_rec, const Tags* a_tags)
		{
			if (!a_ref) {
				return;
			}
			BreakEvent ev;
			ev.formID = a_ref->GetFormID();
			ev.kind = a_kind;
			if (a_node) {
				ev.key = SegmentKey(a_node);
				const auto& p = a_node->world.translate;
				ev.x = p.x;
				ev.y = p.y;
				ev.z = p.z;
			}
			if (a_rec) {
				if (!a_rec->key.empty()) {
					ev.key = a_rec->key;
				}
				ev.group = a_rec->group;
				ev.hazard = a_rec->hazard;
				ev.anim = a_rec->anim;
				if (a_rec->hasLeak) {
					ev.leak = a_rec->leak;
				}
			}
			if (a_tags) {
				if (ev.group.empty()) {
					ev.group = a_tags->group;
				}
				if (ev.hazard.empty()) {
					ev.hazard = a_tags->hazard;
				}
				if (ev.anim.empty()) {
					ev.anim = a_tags->anim;
				}
				if (ev.leak == 0 && a_tags->hasLeak) {
					ev.leak = a_tags->leak;
				}
			}
			if (a_kind == kKindBreak && !ev.key.empty()) {
				g_lastBroken[ev.formID] = ev.key;
			}
			// Also on the shared bus, so other modules (AI planning, Rift levels,
			// audio, loot) can react to destruction without calling into this one.
			// Plain data only: the subscriber re-resolves the FormID.
			//   Break.Segment.Broken / Cracked / Restored
			//   form = the reference, x/y/z = the piece, value = leak material,
			//   text = "segment|group|hazard"
			{
				const char* topic = a_kind == kKindBreak ? "Break.Segment.Broken" :
				                    a_kind == kKindCrack ? "Break.Segment.Cracked" :
				                                           "Break.Segment.Restored";
				if (SFCF::Bus::HasSubscribers(topic)) {
					SFCF::Bus::Event out;
					out.topic = topic;
					out.form = ev.formID;
					out.x = ev.x;
					out.y = ev.y;
					out.z = ev.z;
					out.value = static_cast<std::int64_t>(ev.leak);
					out.text = ev.key + "|" + ev.group + "|" + ev.hazard;
					SFCF::Bus::Publish(std::move(out));
				}
			}
			if (g_poll.size() >= kMaxEvents) {
				g_poll.pop_front();
			}
			g_poll.push_back(ev);
			g_dispatch.push_back(std::move(ev));
		}

		void ArmDrip(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_node, const Seg::Record& a_rec)
		{
			if (!a_ref || !a_node || a_rec.drip <= 0.0f) {
				return;
			}
			const auto leak = a_rec.hasLeak ? a_rec.leak : HazardMaterial(a_rec.hazard);
			if (leak == 0) {
				return;
			}
			const auto key = a_rec.key.empty() ? SegmentKey(a_node) : a_rec.key;
			for (auto& d : g_drips) {
				if (d.owner == a_ref->GetFormID() && d.key == key) {
					d.interval = a_rec.drip;
					d.leak = leak;
					d.debris = std::min(48u, Seg::BehaviorFor(leak).debris);
					const auto& p = a_node->world.translate;
					d.x = p.x;
					d.y = p.y;
					d.z = p.z;
					return;
				}
			}
			Drip d;
			d.owner = a_ref->GetFormID();
			d.key = key;
			d.leak = leak;
			d.interval = a_rec.drip;
			d.debris = std::min(48u, Seg::BehaviorFor(leak).debris);
			const auto& p = a_node->world.translate;
			d.x = p.x;
			d.y = p.y;
			d.z = p.z;
			g_drips.push_back(d);
		}

		void DisarmDrip(std::uint32_t a_owner, std::string_view a_key)
		{
			const auto want = LowerCopy(a_key);
			std::erase_if(g_drips, [&](const Drip& a_d) {
				return a_d.owner == a_owner && a_d.key == want;
			});
		}

		void TickDrips(float a_dt)
		{
			std::erase_if(g_drips, [](Drip& a_d) {
				auto* form = RE::TESForm::LookupByID(a_d.owner);
				auto* ref = form ? form->As<RE::TESObjectREFR>() : nullptr;
				if (!ref) {
					return true;
				}
				if (auto* root = Root3D(ref)) {
					Seg::Record rec;
					if (Seg::Find(a_d.owner, a_d.key, rec)) {
						if (auto* node = Seg::Resolve(root, rec)) {
							const auto& p = node->world.translate;
							a_d.x = p.x;
							a_d.y = p.y;
							a_d.z = p.z;
						}
					}
				}
				return false;
			});
			for (auto& d : g_drips) {
				d.acc += a_dt;
				if (d.acc < d.interval) {
					continue;
				}
				d.acc = 0.0f;
				Emit::SplashAt(d.x, d.y, d.z, d.leak, d.debris, Catalog::Speed(d.leak));
			}
		}

		void ParseHandlers(std::string_view a_text)
		{
			g_handlers.clear();
			std::size_t start = 0;
			while (start <= a_text.size()) {
				const auto comma = a_text.find(',', start);
				auto piece = a_text.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
				while (!piece.empty() && std::isspace(static_cast<unsigned char>(piece.front()))) {
					piece.remove_prefix(1);
				}
				while (!piece.empty() && std::isspace(static_cast<unsigned char>(piece.back()))) {
					piece.remove_suffix(1);
				}
				if (!piece.empty()) {
					g_handlers.emplace_back(piece);
				}
				if (comma == std::string_view::npos) {
					break;
				}
				start = comma + 1;
			}
			if (g_handlers.empty()) {
				g_handlers.emplace_back("flp_segmenthandler");
			}
		}

		void FlushEvents()
		{
			std::vector<BreakEvent> pending;
			{
				const std::scoped_lock lock{ g_mutex };
				pending.swap(g_dispatch);
			}
			if (pending.empty()) {
				return;
			}
			auto* game = RE::GameVM::GetSingleton();
			auto* vm = game ? game->GetVM() : nullptr;
			if (!vm) {
				return;
			}
			const RE::BSFixedString fn{ "OnSegmentEvent" };
			for (const auto& ev : pending) {
				auto* ref = SFCF::RefrSidecar::Lookup(ev.formID);
				if (!ref) {
					continue;
				}
				const RE::BSFixedString key{ ev.key.c_str() };
				const RE::BSFixedString group{ ev.group.c_str() };
				const RE::BSFixedString hazard{ ev.hazard.c_str() };
				const RE::BSFixedString anim{ ev.anim.c_str() };
				for (const auto& script : g_handlers) {
					const RE::BSFixedString scriptName{ script.c_str() };
					vm->DispatchStaticCall(
						scriptName,
						fn,
						[&](RE::BSScrapArray<RE::BSScript::Variable>& a_args) {
							a_args.clear();
							RE::BSScript::Variable vRef;
							RE::BSScript::Variable vKey;
							RE::BSScript::Variable vGroup;
							RE::BSScript::Variable vKind;
							RE::BSScript::Variable vHaz;
							RE::BSScript::Variable vAnim;
							RE::BSScript::Variable vLeak;
							RE::BSScript::Variable vX;
							RE::BSScript::Variable vY;
							RE::BSScript::Variable vZ;
							RE::BSScript::PackVariable(vRef, ref);
							RE::BSScript::PackVariable(vKey, key);
							RE::BSScript::PackVariable(vGroup, group);
							RE::BSScript::PackVariable(vKind, ev.kind);
							RE::BSScript::PackVariable(vHaz, hazard);
							RE::BSScript::PackVariable(vAnim, anim);
							RE::BSScript::PackVariable(vLeak, static_cast<std::int32_t>(ev.leak));
							RE::BSScript::PackVariable(vX, ev.x);
							RE::BSScript::PackVariable(vY, ev.y);
							RE::BSScript::PackVariable(vZ, ev.z);
							a_args.push_back(vRef);
							a_args.push_back(vKey);
							a_args.push_back(vGroup);
							a_args.push_back(vKind);
							a_args.push_back(vHaz);
							a_args.push_back(vAnim);
							a_args.push_back(vLeak);
							a_args.push_back(vX);
							a_args.push_back(vY);
							a_args.push_back(vZ);
							return true;
						},
						nullptr,
						0);
				}
			}
		}

		bool DetachOne(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_piece, float a_ix, float a_iy, float a_iz)
		{
			if (!a_ref || !a_piece || AlreadyHeld(a_piece) || g_shards.size() >= g_maxShards) {
				return false;
			}
			if (a_piece == Root3D(a_ref)) {
				return false;
			}
			if (LivingBodyMesh(a_ref, a_piece)) {
				return false;
			}
			const auto tags = ParseTags(NodeName(a_piece));
			const float life = tags.lifetime > 0.0f ? tags.lifetime : g_defaultLifetime;
			float impulse = tags.impulse;
			if (impulse <= 0.0f && tags.hasMat) {
				impulse = Catalog::BreakImpulse(tags.material);
			}
			LaunchShard(a_ref, a_piece, life, a_ix, a_iy, a_iz, impulse > 0.0f ? impulse : 0.0f);
			return true;
		}

		void ApplyCrackVisual(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_node, std::string_view a_swap)
		{
			if (!a_ref || !a_node || a_swap.empty()) {
				return;
			}
			SetCulled(a_node, true, a_ref);
			SetNamedCulled(a_ref, a_swap, false);
		}

		float DamageNode(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_node, float a_damage, float a_ix, float a_iy, float a_iz);

		void ApplyChain(
			RE::TESObjectREFR* a_ref,
			RE::NiAVObject*    a_node,
			const Seg::Record* a_rec,
			const Tags&        a_tags,
			float              a_ix,
			float              a_iy,
			float              a_iz)
		{
			if (!a_ref || !a_node || g_chainDepth >= 4) {
				return;
			}
			const auto& chain = a_rec && !a_rec->chain.empty() ? a_rec->chain : a_tags.chain;
			if (chain.empty() || AllSegments(chain)) {
				return;
			}
			float dmg = a_rec && a_rec->chainDmg >= 0.0f ? a_rec->chainDmg : a_tags.chainDmg;
			if (dmg < 0.0f) {
				dmg = SeedHP(a_ref->GetFormID(), a_node).maxHp;
				if (dmg <= 0.0f) {
					dmg = g_defaultHP;
				}
			}
			if (dmg <= 0.0f) {
				return;
			}
			++g_chainDepth;
			std::vector<RE::NiAVObject*> segs;
			CollectMatching(a_ref, chain, segs);
			for (auto* seg : segs) {
				if (seg && seg != a_node) {
					DamageNode(a_ref, seg, dmg, a_ix, a_iy, a_iz);
				}
			}
			--g_chainDepth;
		}

		void BreakNode(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_node, float a_ix, float a_iy, float a_iz, bool a_emitDebris)
		{
			if (!a_ref || !a_node) {
				return;
			}
			auto& st = SeedHP(a_ref->GetFormID(), a_node);
			st.hp = 0.0f;
			st.broken = true;
			const auto key = SegmentKey(a_node);
			g_lastBroken[a_ref->GetFormID()] = key;
			const auto tags = ParseTags(NodeName(a_node));
			Seg::Record rec;
			const bool haveRec = Seg::Find(a_ref->GetFormID(), key, rec);
			PushEvent(a_ref, a_node, kKindBreak, haveRec ? &rec : nullptr, &tags);
			Seg::Record dripRec = rec;
			if (!haveRec) {
				dripRec.key = key;
				dripRec.drip = tags.drip;
				dripRec.hasLeak = tags.hasLeak;
				dripRec.leak = tags.leak;
				dripRec.hazard = tags.hazard;
			} else {
				if (dripRec.drip <= 0.0f) {
					dripRec.drip = tags.drip;
				}
				if (dripRec.hazard.empty()) {
					dripRec.hazard = tags.hazard;
				}
				if (!dripRec.hasLeak && tags.hasLeak) {
					dripRec.hasLeak = true;
					dripRec.leak = tags.leak;
				}
			}
			const bool quiet = IsQuiet(a_ref->GetFormID());
			if (!quiet) {
				ArmDrip(a_ref, a_node, dripRec);
			}
			const bool livingBody = LivingBodyMesh(a_ref, a_node);
			auto material = haveRec ? rec.material : tags.material;
			if (livingBody && material == 0) {
				material = static_cast<std::uint32_t>(Emit::Material::Flesh);
			}
			const auto behave = Seg::BehaviorFor(material);
			const auto leakMat = haveRec && rec.hasLeak ? rec.leak : (tags.hasLeak ? tags.leak : 0u);
			const bool hasLeak = haveRec ? rec.hasLeak : tags.hasLeak;
			if (a_emitDebris && !quiet) {
				const auto& p = a_node->world.translate;
				if (hasLeak) {
					const auto leakBehave = Seg::BehaviorFor(leakMat);
					Emit::SplashAt(
						p.x,
						p.y,
						p.z,
						leakMat,
						leakBehave.debris,
						Catalog::Speed(leakMat));
				} else if (livingBody || (haveRec ? rec.hasMat || rec.pipe : tags.hasMat)) {
					// Only solid debris is altered. Leak, hazard and liquid
					// emissions keep their authored amounts.
					const auto count = haveRec && (Catalog::IsSolid(material) || Catalog::IsGranular(material)) &&
					                   !behave.emitLiquid ?
					                       Seg::Hardness::DebrisCount(behave.debris, rec.hardness) : behave.debris;
					Emit::SplashAt(
						p.x,
						p.y,
						p.z,
						material,
						count,
						Catalog::Speed(material));
				}
				const auto& hazard = haveRec && !rec.hazard.empty() ? rec.hazard : tags.hazard;
				const auto hzMat = HazardMaterial(hazard);
				if (hzMat != 0 && hzMat != leakMat) {
					const auto hzBehave = Seg::BehaviorFor(hzMat);
					Emit::SplashAt(
						p.x,
						p.y,
						p.z,
						hzMat,
						std::min(96u, hzBehave.debris),
						Catalog::Speed(hzMat));
				}
			}
			auto mode = tags.breakMode;
			if (haveRec && !tags.hasBreak) {
				mode = rec.mode;
			} else if (!tags.hasBreak) {
				mode = behave.mode;
			}
			if (livingBody) {
				mode = BreakMode::Hide;
			}
			const auto& swapName = haveRec && !rec.swap.empty() ? rec.swap : tags.swap;
			const auto& revealName = haveRec && !rec.reveal.empty() ? rec.reveal : tags.reveal;
			if (mode == BreakMode::Swap && swapName.empty()) {
				mode = BreakMode::Hide;
			}
			if (!revealName.empty()) {
				if (!swapName.empty() && !SameNodeName(a_node, swapName)) {
					SetNamedCulled(a_ref, swapName, true);
				}
				SetNamedCulled(a_ref, revealName, false);
			} else if (st.cracked && mode != BreakMode::Swap && !swapName.empty()) {
				SetNamedCulled(a_ref, swapName, true);
			}
			ApplyChain(a_ref, a_node, haveRec ? &rec : nullptr, tags, a_ix, a_iy, a_iz);
			if (mode == BreakMode::Hide || mode == BreakMode::Disable) {
				SetCulled(a_node, true, a_ref);
				return;
			}
			if (mode == BreakMode::Swap) {
				SetCulled(a_node, true, a_ref);
				SetNamedCulled(a_ref, swapName, false);
				return;
			}
			DetachOne(a_ref, a_node, a_ix, a_iy, a_iz);
		}

		float DamageNode(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_node, float a_damage, float a_ix, float a_iy, float a_iz)
		{
			if (!a_ref || !a_node || a_damage <= 0.0f || AlreadyHeld(a_node)) {
				return 0.0f;
			}
			auto& st = SeedHP(a_ref->GetFormID(), a_node);
			if (st.broken) {
				return 0.0f;
			}
			Seg::Record rec;
			const bool haveRec = Seg::Find(a_ref->GetFormID(), SegmentKey(a_node), rec);
			const float multiplier = haveRec ? Seg::Hardness::DamageMultiplier(rec.hardness) : 1.0f;
			st.hp = std::max(0.0f, st.hp - a_damage * multiplier);
			if (st.hp <= 0.0f) {
				BreakNode(a_ref, a_node, a_ix, a_iy, a_iz, true);
				return 0.0f;
			}
			const auto tags = ParseTags(NodeName(a_node));
			const float crack = haveRec && rec.crack >= 0.0f ? rec.crack : tags.crack;
			if (!st.cracked && crack >= 0.0f && st.hp <= st.maxHp * crack) {
				st.cracked = true;
				const auto& swapName = haveRec && !rec.swap.empty() ? rec.swap : tags.swap;
				ApplyCrackVisual(a_ref, a_node, swapName);
				PushEvent(a_ref, a_node, kKindCrack, haveRec ? &rec : nullptr, &tags);
			}
			return st.hp;
		}

		[[nodiscard]] float ScaleByMaterial(
			RE::TESObjectREFR* a_ref,
			RE::NiAVObject*    a_node,
			float              a_damage,
			std::uint32_t      a_material)
		{
			if (!a_ref || !a_node || a_damage <= 0.0f || a_material == 0) {
				return a_damage;
			}
			Seg::Record rec;
			const bool haveRec = Seg::Find(a_ref->GetFormID(), SegmentKey(a_node), rec);
			const auto tags = ParseTags(NodeName(a_node));
			const bool hasWeak = haveRec ? rec.hasWeak : tags.hasWeak;
			const auto weak = haveRec && rec.hasWeak ? rec.weak : tags.weak;
			const bool hasResist = haveRec ? rec.hasResist : tags.hasResist;
			const auto resist = haveRec && rec.hasResist ? rec.resist : tags.resist;
			if (hasWeak && weak == a_material) {
				a_damage *= 2.0f;
			}
			if (hasResist && resist == a_material) {
				a_damage *= 0.5f;
			}
			return a_damage;
		}

		void RestoreNode(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_node)
		{
			if (!a_ref || !a_node) {
				return;
			}
			auto& st = SeedHP(a_ref->GetFormID(), a_node);
			st.broken = false;
			st.cracked = false;
			if (st.maxHp <= 0.0f) {
				st.maxHp = g_defaultHP;
			}
			st.hp = st.maxHp;
			SetCulled(a_node, false, a_ref);
			Seg::Record rec;
			const bool haveRec = Seg::Find(a_ref->GetFormID(), SegmentKey(a_node), rec);
			const auto tags = ParseTags(NodeName(a_node));
			const auto& swapName = haveRec && !rec.swap.empty() ? rec.swap : tags.swap;
			const auto& revealName = haveRec && !rec.reveal.empty() ? rec.reveal : tags.reveal;
			if (!swapName.empty() && !SameNodeName(a_node, swapName)) {
				SetNamedCulled(a_ref, swapName, true);
			}
			if (!revealName.empty() && !SameNodeName(a_node, revealName)) {
				SetNamedCulled(a_ref, revealName, true);
			}
			DisarmDrip(a_ref->GetFormID(), SegmentKey(a_node));
			PushEvent(a_ref, a_node, kKindRestore, haveRec ? &rec : nullptr, &tags);
		}

		float DamageRootSlot(RE::TESObjectREFR* a_ref, float a_damage)
		{
			auto& slot = g_hp[a_ref->GetFormID()]["root"];
			if (slot.maxHp <= 0.0f && !slot.broken) {
				slot.maxHp = g_defaultHP;
				slot.hp = g_defaultHP;
			}
			if (slot.broken) {
				return 0.0f;
			}
			slot.hp = std::max(0.0f, slot.hp - a_damage);
			if (slot.hp <= 0.0f) {
				slot.broken = true;
			}
			return slot.hp;
		}

		void TickShards(float a_dt)
		{
			for (auto it = g_shards.begin(); it != g_shards.end();) {
				auto* node = it->node.get();
				if (!node) {
					it = g_shards.erase(it);
					continue;
				}
				if (g_detachGravity != 0.0f) {
					it->vz += g_detachGravity * a_dt;
				}
				const float dx = it->vx * a_dt;
				const float dy = it->vy * a_dt;
				const float dz = it->vz * a_dt;
				node->local.translate.x += dx;
				node->local.translate.y += dy;
				node->local.translate.z += dz;
				for (auto& extra : it->extras) {
					if (auto* col = extra.get()) {
						col->local.translate.x += dx;
						col->local.translate.y += dy;
						col->local.translate.z += dz;
					}
				}
				RefreshNode3D(node);
				for (auto& extra : it->extras) {
					RefreshNode3D(extra.get());
				}
				if (it->life > 0.0f) {
					it->life -= a_dt;
					if (it->life <= 0.0f) {
						DropShard(*it);
						it = g_shards.erase(it);
						continue;
					}
				}
				++it;
			}
		}

		void DropOwned(std::uint32_t a_owner)
		{
			for (auto it = g_shards.begin(); it != g_shards.end();) {
				if (a_owner == 0 || it->owner == a_owner) {
					DropShard(*it);
					it = g_shards.erase(it);
				} else {
					++it;
				}
			}
		}

		void Apply(RE::TESObjectREFR* a_ref, Tracked& a_st)
		{
			auto* root = Root3D(a_ref);
			if (!root) {
				++a_st.missing;
				return;
			}
			a_st.missing = 0;
			BindAllCollision(root);
			const float fill = Clamp01(a_st.fill);
			if (std::abs(fill - a_st.applied) >= 0.0015f) {
				const auto census = CensusOf(root);
				const bool refScale = WantsRefScale(a_ref, census, a_st);
				WalkApply(root, a_ref->GetFormID(), fill, a_st.swell, a_st.shrink, refScale);
				if (refScale) {
					ApplyRefScale(a_ref, a_st, fill);
				}
				Refresh3D(a_ref, root);
				a_st.applied = fill;
			}
			SplitPieces(a_ref, fill, false);
		}

		Tracked& Ensure(RE::TESObjectREFR* a_ref)
		{
			auto& st = g_tracked[a_ref->GetFormID()];
			if (st.swell <= 0.0f && st.shrink <= 0.0f) {
				st.swell = g_defaultSwell;
				st.shrink = g_defaultShrink;
			}
			return st;
		}

		[[nodiscard]] float DerivedDelta(std::uint32_t a_a, std::uint32_t a_b) noexcept
		{
			namespace Dmg = Catalog::Dmg;
			const auto& A = Catalog::Get(a_a);
			const auto& B = Catalog::Get(a_b);
			float       d = 0.05f;
			d += std::abs(A.density - B.density) * 0.07f;
			d += (A.conductivity + B.conductivity) * 0.045f;
			d += (A.magneticAffinity + B.magneticAffinity) * 0.10f;
			if (A.tissue || B.tissue) {
				d += 0.07f;
			}
			const auto mask = A.damageMask | B.damageMask;
			if (mask & Dmg::Fire) {
				d += 0.08f;
			}
			if (mask & Dmg::Void) {
				d += 0.07f;
			}
			if (mask & Dmg::Plasma) {
				d += 0.06f;
			}
			if (A.phaseFluid || B.phaseFluid) {
				d += 0.04f;
			}
			return std::clamp(d, 0.03f, 0.35f);
		}

		[[nodiscard]] float ReactionDelta(std::uint32_t a_a, std::uint32_t a_b) noexcept
		{
			if (const auto extra = Catalog::TryReaction(a_a, a_b)) {
				return *extra;
			}
			auto lo = (std::min)(a_a, a_b);
			auto hi = (std::max)(a_a, a_b);
			if (lo == hi) {
				return 0.04f;
			}
			// 0–13 world/MAG. 14–26 spell library. 27–37 world reagents.
			// Count–2047 are user-mod extras (INI). Unlisted pairs use DerivedDelta.
			if (lo == 0 && hi == 1) {
				return 0.06f;
			}
			if (lo == 0 && hi == 2) {
				return 0.22f;
			}
			if (lo == 0 && hi == 3) {
				return 0.14f;
			}
			if (lo == 1 && hi == 2) {
				return 0.30f;
			}
			if (lo == 1 && hi == 3) {
				return 0.10f;
			}
			if (lo == 2 && hi == 3) {
				return 0.18f;
			}
			if (hi == 4 && lo <= 3) {
				return 0.08f;
			}
			if (hi == 5) {
				return 0.03f;
			}
			// Sand=6. Water makes mud; lava sinters; oil soaks.
			if (hi == 6) {
				if (lo == 0) {
					return 0.16f;
				}
				if (lo == 1) {
					return 0.08f;
				}
				if (lo == 2) {
					return 0.20f;
				}
				return 0.05f;
			}
			// Glass=7. Lava remelts; acid etches.
			if (hi == 7) {
				if (lo == 2) {
					return 0.22f;
				}
				if (lo == 3) {
					return 0.10f;
				}
				return 0.04f;
			}
			// Ice=8. Lava/water melt; oil barely.
			if (hi == 8) {
				if (lo == 2) {
					return 0.28f;
				}
				if (lo == 0) {
					return 0.12f;
				}
				if (lo == 3) {
					return 0.10f;
				}
				return 0.05f;
			}
			// Metal=9. Acid etches; lava heats.
			if (hi == 9) {
				if (lo == 2) {
					return 0.18f;
				}
				if (lo == 3) {
					return 0.16f;
				}
				return 0.04f;
			}
			// Blood=10. Water dilutes; lava cauterizes; acid dissolves.
			if (hi == 10) {
				if (lo == 0) {
					return 0.10f;
				}
				if (lo == 2) {
					return 0.20f;
				}
				if (lo == 3) {
					return 0.14f;
				}
				if (lo == 1) {
					return 0.06f;
				}
				if (lo == 4) {
					return 0.08f;
				}
				return 0.05f;
			}
			// Wood=11. Lava burns; water soaks; acid rots.
			if (hi == 11) {
				if (lo == 2) {
					return 0.26f;
				}
				if (lo == 0) {
					return 0.12f;
				}
				if (lo == 3) {
					return 0.14f;
				}
				if (lo == 1) {
					return 0.08f;
				}
				return 0.04f;
			}
			// Plastic=12. Lava melts; acid etches. Water barely.
			if (hi == 12) {
				if (lo == 2) {
					return 0.24f;
				}
				if (lo == 3) {
					return 0.12f;
				}
				if (lo == 1) {
					return 0.06f;
				}
				return 0.03f;
			}
			// Ceramic=13. Heat-resistant. Acid etches glaze; ice thermal-shocks.
			if (hi == 13) {
				if (lo == 3) {
					return 0.14f;
				}
				if (lo == 8) {
					return 0.12f;
				}
				if (lo == 2) {
					return 0.10f;
				}
				return 0.03f;
			}
			// Gel=14. Lava cooks; water thins.
			if (hi == 14) {
				if (lo == 2) {
					return 0.18f;
				}
				if (lo == 0) {
					return 0.08f;
				}
				if (lo == 3) {
					return 0.10f;
				}
				return 0.05f;
			}
			// Sludge=15. Water thins; lava cooks.
			if (hi == 15) {
				if (lo == 2) {
					return 0.16f;
				}
				if (lo == 0) {
					return 0.10f;
				}
				return 0.06f;
			}
			// Volatile=16. Lava ignites harder than oil.
			if (hi == 16) {
				if (lo == 2) {
					return 0.32f;
				}
				if (lo == 21) {
					return 0.28f;
				}
				return 0.08f;
			}
			// Slush=17. Lava melt; water dilutes.
			if (hi == 17) {
				if (lo == 2) {
					return 0.26f;
				}
				if (lo == 0) {
					return 0.10f;
				}
				return 0.06f;
			}
			// Mist=18 (steam/vapor alias). Water condenses; lava → mist via ParticleReact.
			if (hi == 18) {
				if (lo == 0) {
					return 0.08f;
				}
				if (lo == 8) {
					return 0.12f;
				}
				if (lo == 2) {
					return 0.16f;
				}
				return 0.05f;
			}
			// Mercury=19. Lava heats; acid etches.
			if (hi == 19) {
				if (lo == 2) {
					return 0.16f;
				}
				if (lo == 3) {
					return 0.12f;
				}
				return 0.05f;
			}
			// Plasma=20. Water quenches.
			if (hi == 20) {
				if (lo == 0) {
					return 0.20f;
				}
				if (lo == 8) {
					return 0.14f;
				}
				return 0.06f;
			}
			// Ember=21. Oil/wood fuel.
			if (hi == 21) {
				if (lo == 1) {
					return 0.28f;
				}
				if (lo == 11) {
					return 0.22f;
				}
				if (lo == 2) {
					return 0.12f;
				}
				return 0.06f;
			}
			// MagmaGlass=22. Water quenches.
			if (hi == 22) {
				if (lo == 0) {
					return 0.18f;
				}
				if (lo == 2) {
					return 0.14f;
				}
				return 0.05f;
			}
			// Slime=23. Weak reactions.
			if (hi == 23) {
				if (lo == 3) {
					return 0.06f;
				}
				if (lo == 2) {
					return 0.08f;
				}
				return 0.04f;
			}
			// Tar=24. Almost inert.
			if (hi == 24) {
				if (lo == 2) {
					return 0.08f;
				}
				return 0.04f;
			}
			// Iron=25. Lava heats; acid etches; water quenches.
			if (hi == 25) {
				if (lo == 2) {
					return 0.14f;
				}
				if (lo == 3) {
					return 0.12f;
				}
				if (lo == 0) {
					return 0.06f;
				}
				return 0.04f;
			}
			// Alloy=26.
			if (hi == 26) {
				if (lo == 2) {
					return 0.14f;
				}
				if (lo == 3) {
					return 0.12f;
				}
				return 0.05f;
			}
			// Salt=27 NaCl. Dissolves, depresses freeze point, chloride-etches metal.
			if (hi == 27) {
				if (lo == 0) {
					return 0.22f;
				}
				if (lo == 8 || lo == 17) {
					return 0.24f;
				}
				if (lo == 3) {
					return 0.16f;
				}
				if (lo == 9 || lo == 25) {
					return 0.16f;
				}
				if (lo == 2) {
					return 0.18f;
				}
				if (lo == 10) {
					return 0.10f;
				}
				if (lo == 4) {
					return 0.08f;
				}
				return 0.06f;
			}
			// Magnetite=28 Fe3O4. Ferrimagnetic — pulls ferrous IDs.
			if (hi == 28) {
				if (lo == 25) {
					return 0.26f;
				}
				if (lo == 9) {
					return 0.22f;
				}
				if (lo == 26) {
					return 0.20f;
				}
				if (lo == 2) {
					return 0.16f;
				}
				if (lo == 3) {
					return 0.14f;
				}
				if (lo == 27) {
					return 0.12f;
				}
				if (lo == 19) {
					return 0.12f;
				}
				if (lo == 20) {
					return 0.10f;
				}
				return 0.05f;
			}
			// Flesh=29. Acid/lava cook tissue; blood is the wound pair.
			if (hi == 29) {
				if (lo == 2) {
					return 0.22f;
				}
				if (lo == 3) {
					return 0.18f;
				}
				if (lo == 10) {
					return 0.08f;
				}
				return 0.04f;
			}
			// Bone=30.
			if (hi == 30) {
				if (lo == 3) {
					return 0.14f;
				}
				if (lo == 2) {
					return 0.10f;
				}
				return 0.03f;
			}
			// Chitin=31. Acid etches plates.
			if (hi == 31) {
				if (lo == 3) {
					return 0.16f;
				}
				if (lo == 2) {
					return 0.08f;
				}
				return 0.03f;
			}
			// Paper=32. Very flammable. Water soaks. Not wood 11.
			if (hi == 32) {
				if (lo == 2) {
					return 0.34f;
				}
				if (lo == 21) {
					return 0.30f;
				}
				if (lo == 16) {
					return 0.22f;
				}
				if (lo == 1) {
					return 0.16f;
				}
				if (lo == 0) {
					return 0.18f;
				}
				if (lo == 3) {
					return 0.10f;
				}
				return 0.05f;
			}
			// Silver=33. Best conductor, delicate. Non-ferrous.
			if (hi == 33) {
				if (lo == 20) {
					return 0.26f;
				}
				if (lo == 19) {
					return 0.16f;
				}
				if (lo == 2) {
					return 0.16f;
				}
				if (lo == 3) {
					return 0.14f;
				}
				if (lo == 27) {
					return 0.12f;
				}
				return 0.04f;
			}
			// Copper=34. Very conductive, tougher than silver. Acid → verdigris.
			if (hi == 34) {
				if (lo == 20) {
					return 0.20f;
				}
				if (lo == 3) {
					return 0.20f;
				}
				if (lo == 2) {
					return 0.16f;
				}
				if (lo == 27) {
					return 0.14f;
				}
				if (lo == 19) {
					return 0.10f;
				}
				if (lo == 0) {
					return 0.06f;
				}
				return 0.04f;
			}
			// Brass=35. Conducts like copper, less than copper. Stronger than copper.
			if (hi == 35) {
				if (lo == 20) {
					return 0.16f;
				}
				if (lo == 3) {
					return 0.18f;
				}
				if (lo == 2) {
					return 0.15f;
				}
				if (lo == 27) {
					return 0.12f;
				}
				if (lo == 19) {
					return 0.08f;
				}
				return 0.04f;
			}
			// Gold=36. Very delicate. Dense. Mercury amalgam. Acid almost inert.
			if (hi == 36) {
				if (lo == 19) {
					return 0.22f;
				}
				if (lo == 2) {
					return 0.14f;
				}
				if (lo == 20) {
					return 0.12f;
				}
				if (lo == 3) {
					return 0.04f;
				}
				return 0.03f;
			}
			// Bleach=37. Oxidizer. Always kicks (default 0.10). Not acid 3.
			if (hi == 37) {
				if (lo == 3) {
					return 0.40f;
				}
				if (lo == 4) {
					return 0.36f;
				}
				if (lo == 16) {
					return 0.32f;
				}
				if (lo == 10) {
					return 0.30f;
				}
				if (lo == 29) {
					return 0.28f;
				}
				if (lo == 32) {
					return 0.26f;
				}
				if (lo == 21) {
					return 0.24f;
				}
				if (lo == 11) {
					return 0.22f;
				}
				if (lo == 2) {
					return 0.20f;
				}
				if (lo == 15 || lo == 23 || lo == 31) {
					return 0.20f;
				}
				if (lo == 9 || lo == 25 || lo == 34) {
					return 0.20f;
				}
				if (lo == 1 || lo == 33 || lo == 35) {
					return 0.18f;
				}
				if (lo == 14 || lo == 26 || lo == 30) {
					return 0.16f;
				}
				if (lo == 12) {
					return 0.14f;
				}
				if (lo == 8) {
					return 0.12f;
				}
				if (lo == 0) {
					return 0.10f;
				}
				if (lo == 27) {
					return 0.08f;
				}
				if (lo == 7 || lo == 13 || lo == 36) {
					return 0.06f;
				}
				return 0.10f;
			}
			// User-mod extras (Count–2047) and any pair the tables omit.
			// Catalog phys + damage mask so a drop-in INI still etches / burns.
			return DerivedDelta(a_a, a_b);
		}

		namespace fs = std::filesystem;
		using json = nlohmann::json;

		void DisableRef(RE::TESObjectREFR* a_ref, bool a_deleteCreated)
		{
			if (!a_ref || a_ref->As<RE::Actor>()) {
				return;
			}
			if (auto* root = Root3D(a_ref)) {
				SetCulled(root, true, a_ref);
			}
			if (a_deleteCreated && a_ref->IsCreated()) {
				// The engine disables and deletes it (see DeleteCreatedRef); no flag pokes first.
				DeleteCreatedRef(a_ref);
				return;
			}
			a_ref->formFlags.set(true, RE::TESForm::FormFlags::kDisabled);
			a_ref->SetAltered(true);
		}

		void EnableRef(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return;
			}
			if (a_ref->IsDeleted()) {
				a_ref->SetDelete(false);
			}
			a_ref->formFlags.set(false, RE::TESForm::FormFlags::kDisabled);
			a_ref->SetAltered(true);
			if (auto* root = Root3D(a_ref)) {
				SetCulled(root, false, a_ref);
			}
		}

		void ApplySavedRef(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return;
			}
			const auto id = a_ref->GetFormID();
			if (auto it = g_tracked.find(id); it != g_tracked.end()) {
				Apply(a_ref, it->second);
			}
			auto hpIt = g_hp.find(id);
			if (hpIt != g_hp.end()) {
				std::vector<RE::NiAVObject*> segs;
				ListSegments(a_ref, segs);
				for (auto* seg : segs) {
					auto key = SegmentKey(seg);
					auto stIt = hpIt->second.find(key);
					if (stIt == hpIt->second.end()) {
						continue;
					}
					auto& st = stIt->second;
					if (st.broken) {
						BreakNode(a_ref, seg, 0.0f, 0.0f, 0.0f, false);
						continue;
					}
					Seg::Record rec;
					const bool haveRec = Seg::Find(id, key, rec);
					const auto tags = ParseTags(NodeName(seg));
					const float crack = haveRec && rec.crack >= 0.0f ? rec.crack : tags.crack;
					if (st.cracked || (crack >= 0.0f && st.hp <= st.maxHp * crack)) {
						st.cracked = true;
						const auto& swapName = haveRec && !rec.swap.empty() ? rec.swap : tags.swap;
						ApplyCrackVisual(a_ref, seg, swapName);
					}
				}
			}
			if (g_brokenRefs.contains(id) && !a_ref->IsDeleted()) {
				DisableRef(a_ref, false);
			}
		}

		[[nodiscard]] fs::path PersistRoot()
		{
			if (const char* local = std::getenv("LOCALAPPDATA")) {
				return fs::path(local) / "MadScience" / "Saves";
			}
			return {};
		}

		[[nodiscard]] std::string SanitizeStem(std::string_view a_raw)
		{
			std::string s{ a_raw };
			const auto slash = s.find_last_of("\\/");
			if (slash != std::string::npos) {
				s.erase(0, slash + 1);
			}
			const auto dot = s.find_last_of('.');
			if (dot != std::string::npos && dot > 0) {
				s.erase(dot);
			}
			for (char& c : s) {
				const auto u = static_cast<unsigned char>(c);
				if (u < 32 || u == 127 || std::strchr("<>:\"/\\|?*", c) != nullptr) {
					c = '_';
				}
			}
			while (!s.empty() && (s.back() == ' ' || s.back() == '.')) {
				s.pop_back();
			}
			if (s.size() > 96) {
				s.resize(96);
			}
			return s;
		}

		[[nodiscard]] fs::path CharacterDir()
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			const auto id = mgr ? mgr->currentPlayerID : 0ull;
			if (id == 0) {
				return {};
			}
			return PersistRoot() / std::format("{:016X}", id);
		}

		[[nodiscard]] fs::path LivePath()
		{
			const auto dir = CharacterDir();
			return dir.empty() ? fs::path{} : dir / "current_break.json";
		}

		[[nodiscard]] fs::path SnapshotPath()
		{
			const auto dir = CharacterDir();
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			if (dir.empty() || !mgr || !mgr->mostRecentSaveGame) {
				return {};
			}
			const auto stem = SanitizeStem(mgr->mostRecentSaveGame);
			return stem.empty() ? fs::path{} : dir / (stem + ".json");
		}

		struct PersistSnap
		{
			struct Seg
			{
				std::string k;
				float       hp{ 0.0f };
				float       maxHp{ 0.0f };
				bool        broken{ false };
				bool        cracked{ false };
			};
			struct Ref
			{
				std::uint32_t    id{ 0 };
				bool             brokenRef{ false };
				bool             hasFill{ false };
				float            fill{ 0.0f };
				float            swell{ 0.0f };
				float            shrink{ 0.0f };
				std::vector<Seg> segs;
				std::string      last;
			};
			std::vector<Ref> refs;
		};

		[[nodiscard]] PersistSnap CopyPersist()
		{
			PersistSnap out;
			std::unordered_set<std::uint32_t> ids;
			for (const auto& [id, _] : g_hp) {
				ids.insert(id);
			}
			for (const auto& [id, _] : g_tracked) {
				ids.insert(id);
			}
			for (auto id : g_brokenRefs) {
				ids.insert(id);
			}
			for (const auto& [id, _] : g_lastBroken) {
				ids.insert(id);
			}
			out.refs.reserve(ids.size());
			for (auto id : ids) {
				PersistSnap::Ref rec;
				rec.id = id;
				if (g_brokenRefs.contains(id)) {
					rec.brokenRef = true;
				}
				if (auto last = g_lastBroken.find(id); last != g_lastBroken.end()) {
					rec.last = last->second;
				}
				if (auto t = g_tracked.find(id); t != g_tracked.end()) {
					const auto& st = t->second;
					if (st.fill > 0.001f || st.shrink > 0.001f ||
					    std::abs(st.swell - g_defaultSwell) > 0.001f) {
						rec.hasFill = true;
						rec.fill = st.fill;
						rec.swell = st.swell;
						rec.shrink = st.shrink;
					}
				}
				if (auto h = g_hp.find(id); h != g_hp.end()) {
					for (const auto& [key, st] : h->second) {
						if (!st.broken && !st.cracked && st.hp >= st.maxHp && st.maxHp > 0.0f) {
							continue;
						}
						rec.segs.push_back({ key, st.hp, st.maxHp, st.broken, st.cracked });
					}
				}
				if (!rec.brokenRef && !rec.hasFill && rec.segs.empty() && rec.last.empty()) {
					continue;
				}
				out.refs.push_back(std::move(rec));
			}
			return out;
		}

		[[nodiscard]] std::string DumpPersist(const PersistSnap& a_snap)
		{
			json refs = json::array();
			for (const auto& rec : a_snap.refs) {
				json row;
				row["formID"] = SFCF::RefrSidecar::ToHex(rec.id);
				row["id"] = rec.id;
				if (rec.brokenRef) {
					row["brokenRef"] = true;
				}
				if (!rec.last.empty()) {
					row["last"] = rec.last;
				}
				if (rec.hasFill) {
					row["fill"] = rec.fill;
					row["swell"] = rec.swell;
					row["shrink"] = rec.shrink;
				}
				if (!rec.segs.empty()) {
					json segs = json::array();
					for (const auto& seg : rec.segs) {
						segs.push_back({
							{ "k", seg.k },
							{ "hp", seg.hp },
							{ "max", seg.maxHp },
							{ "b", seg.broken ? 1 : 0 },
							{ "c", seg.cracked ? 1 : 0 },
						});
					}
					row["segs"] = std::move(segs);
				}
				refs.push_back(std::move(row));
			}
			json root;
			root["v"] = 2;
			root["refs"] = std::move(refs);
			return root.dump();
		}

		void WritePersistText(const fs::path& a_path, const std::string& a_text)
		{
			if (a_path.empty()) {
				return;
			}
			std::error_code ec;
			fs::create_directories(a_path.parent_path(), ec);
			std::ofstream out(a_path, std::ios::binary | std::ios::trunc);
			if (!out) {
				REX::WARN("[Break] persist write failed {}", a_path.string());
				return;
			}
			out << a_text;
		}

		void QueuePersistWrite(fs::path a_live, fs::path a_snap, PersistSnap a_data)
		{
			if (a_live.empty() && a_snap.empty()) {
				return;
			}
			const auto serial = g_flushSerial.fetch_add(1, std::memory_order_acq_rel) + 1;
			SFCF::Jobs::Submit([live = std::move(a_live), snap = std::move(a_snap),
			                    data = std::move(a_data), serial]() {
				if (serial != g_flushSerial.load(std::memory_order_acquire)) {
					return;
				}
				const auto text = DumpPersist(data);
				WritePersistText(live, text);
				if (!snap.empty() && snap != live) {
					WritePersistText(snap, text);
				}
			});
		}

		void ApplyPersist(const PersistSnap& a_snap)
		{
			g_hp.clear();
			g_tracked.clear();
			g_brokenRefs.clear();
			g_lastBroken.clear();
			g_rest.clear();
			for (const auto& rec : a_snap.refs) {
				if (rec.brokenRef) {
					g_brokenRefs.insert(rec.id);
				}
				if (!rec.last.empty()) {
					g_lastBroken[rec.id] = rec.last;
				}
				if (rec.hasFill) {
					auto& st = g_tracked[rec.id];
					st.fill = rec.fill;
					st.target = st.fill;
					st.swell = rec.swell;
					st.shrink = rec.shrink;
				}
				for (const auto& seg : rec.segs) {
					auto& slot = g_hp[rec.id][seg.k];
					slot.hp = seg.hp;
					slot.maxHp = std::max(1.0f, seg.maxHp);
					slot.broken = seg.broken;
					slot.cracked = seg.cracked;
				}
			}
		}

		void ApplySavedRefs()
		{
			std::unordered_set<std::uint32_t> ids = g_brokenRefs;
			for (const auto& [id, _] : g_hp) {
				ids.insert(id);
			}
			for (const auto& [id, _] : g_tracked) {
				ids.insert(id);
			}
			for (auto id : ids) {
				if (auto* ref = SFCF::RefrSidecar::Lookup(id)) {
					ApplySavedRef(ref);
				}
			}
		}

		void FlushPersist()
		{
			if (!g_persist) {
				return;
			}
			const auto live = LivePath();
			PersistSnap data;
			{
				const std::scoped_lock lock{ g_mutex };
				data = CopyPersist();
			}
			QueuePersistWrite(live, {}, std::move(data));
		}

		void SnapshotPersist()
		{
			if (!g_persist) {
				return;
			}
			const auto live = LivePath();
			const auto snap = SnapshotPath();
			PersistSnap data;
			{
				const std::scoped_lock lock{ g_mutex };
				data = CopyPersist();
			}
			QueuePersistWrite(live, snap, std::move(data));
		}

		void RestorePersist()
		{
			if (!g_persist) {
				return;
			}
			const auto snap = SnapshotPath();
			const auto live = LivePath();
			const auto serial = g_restoreSerial.fetch_add(1, std::memory_order_acq_rel) + 1;
			const auto swell = g_defaultSwell;
			const auto shrink = g_defaultShrink;
			const auto defaultHp = g_defaultHP;
			std::function<std::optional<PersistSnap>()> work =
				[snap, live, swell, shrink, defaultHp]() -> std::optional<PersistSnap> {
					auto read = [&](const fs::path& path) -> std::optional<PersistSnap> {
						std::error_code existsEc;
						if (path.empty() || !fs::exists(path, existsEc)) {
							return std::nullopt;
						}
						std::ifstream in(path, std::ios::binary);
						if (!in) {
							return std::nullopt;
						}
						json root;
						try {
							in >> root;
						} catch (...) {
							REX::WARN("[Break] persist parse failed {}", path.string());
							return std::nullopt;
						}
						PersistSnap out;
						if (!root.contains("refs") || !root["refs"].is_array()) {
							return out;
						}
						for (const auto& rec : root["refs"]) {
							PersistSnap::Ref row;
							row.id = SFCF::RefrSidecar::FromJsonField(rec);
							if (row.id == 0) {
								continue;
							}
							row.brokenRef = rec.value("brokenRef", false);
							row.last = rec.value("last", std::string{});
							if (rec.contains("fill")) {
								row.hasFill = true;
								row.fill = rec.value("fill", 0.0f);
								row.swell = rec.value("swell", swell);
								row.shrink = rec.value("shrink", shrink);
							}
							if (rec.contains("segs") && rec["segs"].is_array()) {
								for (const auto& seg : rec["segs"]) {
									auto key = seg.value("k", std::string{});
									if (key.empty()) {
										continue;
									}
									row.segs.push_back({
										std::move(key),
										seg.value("hp", 0.0f),
										std::max(1.0f, seg.value("max", defaultHp)),
										seg.value("b", 0) != 0,
										seg.value("c", 0) != 0,
									});
								}
							}
							out.refs.push_back(std::move(row));
						}
						return out;
					};
					if (auto data = read(snap)) {
						return data;
					}
					return read(live);
				};
			std::function<void(std::optional<PersistSnap>&&)> apply =
				[serial](std::optional<PersistSnap>&& a_data) {
					if (serial != g_restoreSerial.load(std::memory_order_acquire)) {
						return;
					}
					if (!a_data) {
						return;
					}
					const std::scoped_lock lock{ g_mutex };
					ApplyPersist(*a_data);
					ApplySavedRefs();
				};
			SFCF::Jobs::Submit(std::move(work), std::move(apply));
		}

		void ClearSession()
		{
			g_hp.clear();
			g_tracked.clear();
			g_brokenRefs.clear();
			g_lastBroken.clear();
			g_rest.clear();
			g_poll.clear();
			g_dispatch.clear();
			g_drips.clear();
			g_current = {};
			DropOwned(0);
			Seg::Clear();
		}

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESHitEvent& a_event,
				RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				if (!g_enabled || !g_hitEnabled || g_hitAmount <= 0.0f) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto* target = a_event.target.get();
				if (!target) {
					return RE::BSEventNotifyControl::kContinue;
				}
				std::vector<RE::NiAVObject*> segs;
				ListSegments(target, segs);
				if (segs.empty()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				float x = 0.0f;
				float y = 0.0f;
				float z = 0.0f;
				if (a_event.usesHitData) {
					const auto& loc = a_event.hitData.impactData.location;
					x = loc.x;
					y = loc.y;
					z = loc.z;
				} else if (auto* root = Root3D(target)) {
					x = root->world.translate.x;
					y = root->world.translate.y;
					z = root->world.translate.z;
				}
				LimbHint hint = LimbHint::None;
				float amount = g_hitAmount;
				if (target->As<RE::Actor>() && a_event.usesHitData) {
					hint = HintFromLimb(a_event.hitData.damageLimb.get());
					if (a_event.hitData.healthDamage > 0.0f) {
						amount = a_event.hitData.healthDamage;
					}
				} else if (a_event.usesHitData && a_event.hitData.healthDamage > 0.0f) {
					amount = a_event.hitData.healthDamage;
				}
				{
					const std::scoped_lock lock{ g_mutex };
					const RE::NiPoint3 origin{ x, y, z };
					const float r2 = g_hitRadius * g_hitRadius;
					std::vector<RE::NiAVObject*> radiusHits;
					std::vector<RE::NiAVObject*> limbHits;
					RE::NiAVObject* nearest = nullptr;
					RE::NiAVObject* nearestLimb = nullptr;
					float best = 1.0e12f;
					float bestLimb = 1.0e12f;
					for (auto* seg : segs) {
						if (!seg || AlreadyHeld(seg)) {
							continue;
						}
						const float d2 = seg->world.translate.GetSquaredDistance(origin);
						if (d2 < best) {
							best = d2;
							nearest = seg;
						}
						if (d2 <= r2) {
							radiusHits.push_back(seg);
						}
						if (hint != LimbHint::None && MatchesLimb(target, seg, hint)) {
							if (d2 < bestLimb) {
								bestLimb = d2;
								nearestLimb = seg;
							}
							if (d2 <= r2) {
								limbHits.push_back(seg);
							}
						}
					}
					auto apply = [&](RE::NiAVObject* a_seg) {
						if (a_seg) {
							DamageNode(target, a_seg, amount, 0.0f, 0.0f, 0.0f);
						}
					};
					if (!limbHits.empty()) {
						for (auto* seg : limbHits) {
							apply(seg);
						}
					} else if (nearestLimb) {
						apply(nearestLimb);
					} else if (!radiusHits.empty()) {
						for (auto* seg : radiusHits) {
							apply(seg);
						}
					} else {
						apply(nearest);
					}
				}
				FlushEvents();
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class LoadGameSink final : public RE::BSTEventSink<RE::TESLoadGameEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESLoadGameEvent&,
				RE::BSTEventSource<RE::TESLoadGameEvent>*) override
			{
				if (SFCF::MainThread::Available()) {
					SFCF::MainThread::Post([]() {
						RestorePersist();
					});
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class SaveLoadSink final : public RE::BSTEventSink<RE::SaveLoadEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::SaveLoadEvent& a_event,
				RE::BSTEventSource<RE::SaveLoadEvent>*) override
			{
				using Op = RE::SaveLoadEvent::OpType;
				using Status = RE::SaveLoadEvent::Status;
				const auto saveOp = a_event.opType == Op::kAutosave || a_event.opType == Op::kQuicksave ||
				                    a_event.opType == Op::kManualSave || a_event.opType == Op::kExitSaveToMainMenu ||
				                    a_event.opType == Op::kExitSaveToDesktop;
				const auto loadOp = a_event.opType == Op::kLoadMostRecent || a_event.opType == Op::kQuickload ||
				                    a_event.opType == Op::kLoad || a_event.opType == Op::kLoadNamedFile;
				if (a_event.status == Status::kBegin && saveOp) {
					FlushPersist();
				} else if (a_event.status == Status::kSaveCompleted && saveOp) {
					SnapshotPersist();
				} else if (a_event.status == Status::kLoadSucceeded && loadOp) {
					if (SFCF::MainThread::Available()) {
						SFCF::MainThread::Post([]() {
							RestorePersist();
						});
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class LoadedSink final : public RE::BSTEventSink<RE::TESObjectLoadedEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESObjectLoadedEvent& a_event,
				RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
			{
			if (!a_event.loaded) {
				GraphChanged();
				Seg::Forget(a_event.formID);
				return RE::BSEventNotifyControl::kContinue;
			}
			const auto id = a_event.formID;
			if (!SFCF::MainThread::Available()) {
				return RE::BSEventNotifyControl::kContinue;
			}
			SFCF::MainThread::Post([id]() {
				if (auto* ref = SFCF::RefrSidecar::Lookup(id)) {
					if (Seg::DiscoverOnLoad()) {
						Seg::Discover(ref);
					}
					BindAllCollision(Root3D(ref));
					const std::scoped_lock lock{ g_mutex };
					if (g_hp.find(id) == g_hp.end() && g_tracked.find(id) == g_tracked.end() &&
					    !g_brokenRefs.contains(id)) {
						return;
					}
					ApplySavedRef(ref);
				}
			});
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		LoadGameSink  g_loadSink;
		SaveLoadSink  g_saveSink;
		LoadedSink    g_loadedSink;
		HitSink       g_hitSink;
		bool          g_persistInstalled{ false };
		bool          g_hitInstalled{ false };

		void InstallPersist()
		{
			if (g_persistInstalled || !g_persist) {
				return;
			}
			if (auto* load = RE::TESLoadGameEvent::GetEventSource()) {
				load->RegisterSink(&g_loadSink);
			}
			if (auto* save = RE::SaveLoadEvent::GetEventSource()) {
				save->RegisterSink(&g_saveSink);
			}
			if (auto* obj = RE::TESObjectLoadedEvent::GetEventSource()) {
				obj->RegisterSink(&g_loadedSink);
			}
			g_persistInstalled = true;
			REX::INFO("[Break] persist sinks registered (%LOCALAPPDATA%/MadScience/Saves).");
		}

		void InstallHits()
		{
			if (g_hitInstalled || !g_hitEnabled) {
				return;
			}
			if (auto* src = RE::TESHitEvent::GetEventSource()) {
				src->RegisterSink(&g_hitSink);
				g_hitInstalled = true;
				REX::INFO("[Break] TESHitEvent damages tagged segments ({:.0f} dmg, r={:.0f}).", g_hitAmount, g_hitRadius);
			}
		}

		[[nodiscard]] std::uint32_t MeshMaterialOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return static_cast<std::uint32_t>(Emit::Material::Metal);
			}
			std::vector<RE::NiAVObject*> segs;
			ListSegments(a_ref, segs);
			if (!segs.empty()) {
				Seg::Record rec;
				if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec) && rec.hasMat) {
					return rec.material;
				}
				const auto tags = ParseTags(NodeName(segs.front()));
				if (tags.hasMat) {
					return tags.material;
				}
			}
			if (a_ref->As<RE::Actor>()) {
				return static_cast<std::uint32_t>(Emit::Material::Flesh);
			}
			return static_cast<std::uint32_t>(Emit::Material::Metal);
		}
	}

	void Start()
	{
		if (g_started) {
			return;
		}
		const auto ini = SFCF::Ini::FromPluginModule(kIniName);
		g_enabled = ini.GetBool("Morph", "Enabled", true);
		g_defaultSwell = ini.GetFloat("Morph", "DefaultSwell", 0.35f);
		g_defaultShrink = ini.GetFloat("Morph", "DefaultShrink", 0.0f);
		g_defaultCompress = std::clamp(ini.GetFloat("Morph", "DefaultCompress", 0.45f), 0.05f, 0.95f);
		g_resizeCollision = ini.GetBool("Morph", "ResizeCollision", true);
		g_defaultLifetime = ini.GetFloat("Morph", "DetachLifetime", 0.0f);
		g_detachGravity = ini.GetFloat("Morph", "DetachGravity", -2.4f);
		g_maxShards = static_cast<std::size_t>((std::max)(std::int64_t{ 8 }, ini.GetInt("Break", "MaxShards", 128)));
		g_defaultHP = std::max(1.0f, ini.GetFloat("Break", "DefaultHP", 40.0f));
		g_persist = ini.GetBool("Break", "Persist", true);
		g_deleteCreated = ini.GetBool("Break", "DeleteCreated", true);
		g_hitEnabled = ini.GetBool("Break", "HitDamage", true);
		g_hitAmount = std::max(0.0f, ini.GetFloat("Break", "HitAmount", 18.0f));
		g_hitRadius = std::max(0.0f, ini.GetFloat("Break", "HitRadius", 48.0f));
		ParseHandlers(ini.GetString("Break", "Handlers", "flp_segmenthandler"));
		Seg::Init(
			g_defaultHP,
			ini.GetBool("Break", "DiscoverOnLoad", true),
			ini.GetBool("Break", "DiscoverActors", true));
		InstallPersist();
		InstallHits();
		if (!g_enabled) {
			REX::INFO("[Morph] disabled in config.");
			return;
		}
		if (!SFCF::MainThread::Available()) {
			REX::WARN("[Morph] no main-thread tick; SetFill will apply on the next Papyrus call only.");
			g_started = true;
			return;
		}
		SFCF::MainThread::PostPermanent([]() {
			Tick();
			// Floor under the player for the liquid (see Occupancy::AddActorGround).
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				const auto pos = player->GetPosition();
				// 2.5 m: the floor round a first-person camera is mostly never seen
				// (liquid poured beside or behind you fell through it).
				Occupancy::AddActorGround(player->GetFormID(), pos.x, pos.y, pos.z, 2.5f);
				// The player's body in the liquid (pushes it aside, drags it along).
				Particles::AddActorCapsule(player->GetFormID(), pos.x, pos.y, pos.z, 0.32f, 1.75f);
			}
			Occupancy::PublishGround();
			Particles::PublishActors();
		}, "TASK FluidProbe Morph (destructibles, swell)");
		g_started = true;
		REX::INFO(
			"[Morph] live swell/compress tick started (grow +{:.2f}, shrink -{:.2f}, compress -{:.2f}, collide={}).",
			g_defaultSwell,
			g_defaultShrink,
			g_defaultCompress,
			g_resizeCollision ? 1 : 0);
	}

	void Tick()
	{
		if (!g_enabled) {
			return;
		}
		using clock = std::chrono::steady_clock;
		static auto last = clock::now();
		const auto now = clock::now();
		float dt = std::chrono::duration<float>(now - last).count();
		last = now;
		dt = std::clamp(dt, 0.0f, 0.25f);
		if (dt <= 0.0f) {
			return;
		}

		const std::scoped_lock lock{ g_mutex };
		std::vector<std::uint32_t> drop;
		for (auto& [id, st] : g_tracked) {
			if (st.rate > 0.0f && std::abs(st.fill - st.target) > 0.001f) {
				const float dir = st.target > st.fill ? 1.0f : -1.0f;
				st.fill = Clamp01(st.fill + dir * st.rate * dt);
				if ((dir > 0.0f && st.fill >= st.target) || (dir < 0.0f && st.fill <= st.target)) {
					st.fill = st.target;
					st.rate = 0.0f;
				}
			}
			auto* ref = ResolveRef(id);
			if (!ref) {
				drop.push_back(id);
				continue;
			}
			Apply(ref, st);
			if (st.missing > 180) {
				drop.push_back(id);
			}
		}
		for (auto id : drop) {
			g_tracked.erase(id);
			g_rest.erase(id);
		}
		TickShards(dt);
		TickDrips(dt);
	}

	void SetFill(RE::TESObjectREFR* a_ref, float a_fill)
	{
		if (!a_ref || !g_enabled) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		auto& st = Ensure(a_ref);
		st.fill = Clamp01(a_fill);
		st.target = st.fill;
		st.rate = 0.0f;
		Apply(a_ref, st);
	}

	void MorphTo(RE::TESObjectREFR* a_ref, float a_fill, float a_seconds)
	{
		if (!a_ref || !g_enabled) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		auto& st = Ensure(a_ref);
		st.target = Clamp01(a_fill);
		const float dist = std::abs(st.target - st.fill);
		st.rate = dist / std::max(0.05f, a_seconds);
		if (st.rate <= 0.0f) {
			Apply(a_ref, st);
		}
	}

	float AddFill(RE::TESObjectREFR* a_ref, float a_delta)
	{
		if (!a_ref || !g_enabled) {
			return 0.0f;
		}
		const std::scoped_lock lock{ g_mutex };
		auto& st = Ensure(a_ref);
		st.fill = Clamp01(st.fill + a_delta);
		st.target = st.fill;
		st.rate = 0.0f;
		Apply(a_ref, st);
		return st.fill;
	}

	void SetSwellLimit(RE::TESObjectREFR* a_ref, float a_swell)
	{
		if (!a_ref) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		auto& st = Ensure(a_ref);
		st.swell = std::clamp(a_swell, 0.0f, 4.0f);
		st.applied = -1.0f;
		Apply(a_ref, st);
	}

	void SetShrinkLimit(RE::TESObjectREFR* a_ref, float a_shrink)
	{
		if (!a_ref) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		auto& st = Ensure(a_ref);
		st.shrink = std::clamp(a_shrink, 0.0f, 0.95f);
		st.applied = -1.0f;
		Apply(a_ref, st);
	}

	void ReapplyFill(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || !g_enabled) return;
		const std::scoped_lock lock{ g_mutex };
		auto it=g_tracked.find(a_ref->GetFormID());
		if (it==g_tracked.end()) return;
		it->second.applied=-1.f;
		Apply(a_ref,it->second);
	}

	float GetFill(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return 0.0f;
		}
		const std::scoped_lock lock{ g_mutex };
		const auto it = g_tracked.find(a_ref->GetFormID());
		return it == g_tracked.end() ? 0.0f : it->second.fill;
	}

	float React(RE::TESObjectREFR* a_ref, std::uint32_t a_matA, std::uint32_t a_matB)
	{
		return AddFill(a_ref, ReactionDelta(a_matA, a_matB));
	}

	std::int32_t ReactRadius(
		float         a_x,
		float         a_y,
		float         a_z,
		float         a_radius,
		std::uint32_t a_matA,
		std::uint32_t a_matB,
		float         a_morphSeconds,
		std::uint32_t a_skipFormID)
	{
		if (a_radius < 0.0f || !g_enabled) {
			return 0;
		}
		std::unordered_set<std::uint32_t> ids;
		for (const auto id : Seg::KnownIDs()) {
			ids.insert(id);
		}
		{
			const std::scoped_lock lock{ g_mutex };
			for (const auto& [id, _] : g_tracked) {
				ids.insert(id);
			}
		}
		const RE::NiPoint3 origin{ a_x, a_y, a_z };
		const float pad = a_radius + 256.0f;
		const float pad2 = pad * pad;
		std::int32_t n = 0;
		for (const auto id : ids) {
			if (id == a_skipFormID) {
				continue;
			}
			auto* ref = ResolveRef(id);
			if (!ref) {
				continue;
			}
			const auto p = ref->GetPosition();
			const float dx = p.x - origin.x;
			const float dy = p.y - origin.y;
			const float dz = p.z - origin.z;
			if (dx * dx + dy * dy + dz * dz > pad2) {
				continue;
			}
			(void)AddFill(ref, ReactionDelta(a_matA, a_matB));
			if (a_morphSeconds > 0.0f) {
				MorphTo(ref, GetFill(ref), a_morphSeconds);
			}
			++n;
		}
		return n;
	}

	std::uint32_t MeshMaterial(RE::TESObjectREFR* a_ref)
	{
		return MeshMaterialOf(a_ref);
	}

	std::optional<std::uint32_t> AuthoredMaterial(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return std::nullopt;
		}
		std::vector<RE::NiAVObject*> segs;
		ListSegments(a_ref, segs);
		if (segs.empty()) {
			return std::nullopt;
		}
		Seg::Record rec;
		if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec) && rec.hasMat) {
			return rec.material;
		}
		const auto tags = ParseTags(NodeName(segs.front()));
		if (tags.hasMat) {
			return tags.material;
		}
		return std::nullopt;
	}

	std::int32_t ReactIncoming(
		float         a_x,
		float         a_y,
		float         a_z,
		float         a_radius,
		std::uint32_t a_incoming,
		float         a_morphSeconds,
		std::uint32_t a_skipFormID)
	{
		if (a_radius < 0.0f || !g_enabled) {
			return 0;
		}
		std::unordered_set<std::uint32_t> ids;
		for (const auto id : Seg::KnownIDs()) {
			ids.insert(id);
		}
		{
			const std::scoped_lock lock{ g_mutex };
			for (const auto& [id, _] : g_tracked) {
				ids.insert(id);
			}
		}
		const RE::NiPoint3 origin{ a_x, a_y, a_z };
		const float pad = a_radius + 256.0f;
		const float pad2 = pad * pad;
		std::int32_t n = 0;
		for (const auto id : ids) {
			if (id == a_skipFormID) {
				continue;
			}
			auto* ref = ResolveRef(id);
			if (!ref) {
				continue;
			}
			const auto p = ref->GetPosition();
			const float dx = p.x - origin.x;
			const float dy = p.y - origin.y;
			const float dz = p.z - origin.z;
			if (dx * dx + dy * dy + dz * dz > pad2) {
				continue;
			}
			(void)AddFill(ref, ReactionDelta(a_incoming, MeshMaterialOf(ref)));
			if (a_morphSeconds > 0.0f) {
				MorphTo(ref, GetFill(ref), a_morphSeconds);
			}
			++n;
		}
		return n;
	}

	void Clear(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		auto it = g_tracked.find(a_ref->GetFormID());
		if (it == g_tracked.end()) {
			return;
		}
		it->second.fill = 0.0f;
		it->second.target = 0.0f;
		it->second.rate = 0.0f;
		it->second.applied = -1.0f;
		if (auto* root = Root3D(a_ref)) {
			RestoreRest(root, a_ref->GetFormID());
			Refresh3D(a_ref, root);
		}
		RestoreRefScale(a_ref, it->second);
		g_rest.erase(a_ref->GetFormID());
		DropOwned(a_ref->GetFormID());
		g_tracked.erase(it);
	}

	void PinRef(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		const std::scoped_lock lock{ g_pinLock };
		g_pinned[a_ref->GetFormID()] = RE::NiPointer<RE::TESObjectREFR>(a_ref);
	}

	void SetQuiet(RE::TESObjectREFR* a_ref, bool a_quiet)
	{
		if (!a_ref) {
			return;
		}
		const std::scoped_lock lock{ g_pinLock };
		if (a_quiet) {
			g_quiet.insert(a_ref->GetFormID());
		} else {
			g_quiet.erase(a_ref->GetFormID());
		}
	}

	void ForgetRef(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		const auto id = a_ref->GetFormID();
		{
			const std::scoped_lock lock{ g_mutex };
			g_tracked.erase(id);
			g_rest.erase(id);
			g_hp.erase(id);
			// Detached pieces (g_shards) stay: they are debris in the world now.
		}
		GraphChanged();
		Seg::ForgetAll(id);
		RE::NiPointer<RE::TESObjectREFR> release;  // let go outside the lock
		{
			const std::scoped_lock lock{ g_pinLock };
			if (const auto it = g_pinned.find(id); it != g_pinned.end()) {
				release = std::move(it->second);
				g_pinned.erase(it);
			}
			g_quiet.erase(id);
		}
	}

	std::int32_t Detach(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || !g_enabled) {
			return 0;
		}
		const std::scoped_lock lock{ g_mutex };
		Ensure(a_ref);
		return SplitPieces(a_ref, 1.0f, true);
	}

	void RemoveDetached(RE::TESObjectREFR* a_ref)
	{
		const std::scoped_lock lock{ g_mutex };
		DropOwned(a_ref ? a_ref->GetFormID() : 0);
	}

	std::int32_t DetachedCount(RE::TESObjectREFR* a_ref)
	{
		const std::scoped_lock lock{ g_mutex };
		if (!a_ref) {
			return static_cast<std::int32_t>(g_shards.size());
		}
		const auto id = a_ref->GetFormID();
		std::int32_t n = 0;
		for (const auto& shard : g_shards) {
			if (shard.owner == id && shard.node) {
				++n;
			}
		}
		return n;
	}

	std::int32_t SegmentCount(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || !g_enabled) {
			return 0;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		ListSegments(a_ref, segs);
		return static_cast<std::int32_t>(segs.size());
	}

	RE::BSFixedString SegmentName(RE::TESObjectREFR* a_ref, std::int32_t a_index)
	{
		if (!a_ref || a_index < 0) {
			return RE::BSFixedString{ "" };
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		ListSegments(a_ref, segs);
		if (static_cast<std::size_t>(a_index) >= segs.size()) {
			return RE::BSFixedString{ "" };
		}
		const auto key = SegmentKey(segs[static_cast<std::size_t>(a_index)]);
		return RE::BSFixedString{ key.c_str() };
	}

	float GetHP(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return 0.0f;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			if (AllSegments(a_segment)) {
				auto& slot = g_hp[a_ref->GetFormID()]["root"];
				if (slot.maxHp <= 0.0f && !slot.broken) {
					slot.maxHp = g_defaultHP;
					slot.hp = g_defaultHP;
				}
				return slot.hp;
			}
			return 0.0f;
		}
		float lo = 1.0e9f;
		for (auto* seg : segs) {
			lo = std::min(lo, SeedHP(a_ref->GetFormID(), seg).hp);
		}
		return lo >= 1.0e9f ? 0.0f : lo;
	}

	float GetMaxHP(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return 0.0f;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			if (AllSegments(a_segment)) {
				auto& slot = g_hp[a_ref->GetFormID()]["root"];
				if (slot.maxHp <= 0.0f && !slot.broken) {
					slot.maxHp = g_defaultHP;
					slot.hp = g_defaultHP;
				}
				return slot.maxHp;
			}
			return 0.0f;
		}
		float hi = 0.0f;
		for (auto* seg : segs) {
			hi = std::max(hi, SeedHP(a_ref->GetFormID(), seg).maxHp);
		}
		return hi;
	}

	void SetHP(RE::TESObjectREFR* a_ref, std::string_view a_segment, float a_hp)
	{
		if (!a_ref) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		const float hp = std::max(0.0f, a_hp);
		auto apply = [&](RE::NiAVObject* node) {
			auto& st = SeedHP(a_ref->GetFormID(), node);
			st.hp = hp;
			st.maxHp = std::max(st.maxHp, hp);
			st.broken = hp <= 0.0f;
			if (hp > 0.0f) {
				st.cracked = false;
			}
		};
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty() && AllSegments(a_segment)) {
			auto& slot = g_hp[a_ref->GetFormID()]["root"];
			slot.hp = hp;
			slot.maxHp = std::max(g_defaultHP, hp);
			slot.broken = hp <= 0.0f;
			slot.cracked = false;
			return;
		}
		for (auto* seg : segs) {
			apply(seg);
		}
	}

	float Damage(RE::TESObjectREFR* a_ref, std::string_view a_segment, float a_damage)
	{
		if (!a_ref || a_damage <= 0.0f || !g_enabled) {
			return 0.0f;
		}
		float out = 0.0f;
		{
			const std::scoped_lock lock{ g_mutex };
			std::vector<RE::NiAVObject*> segs;
			CollectMatching(a_ref, a_segment, segs);
			if (segs.empty()) {
				if (AllSegments(a_segment)) {
					out = DamageRootSlot(a_ref, a_damage);
				}
			} else {
				float lo = 1.0e9f;
				for (auto* seg : segs) {
					lo = std::min(lo, DamageNode(a_ref, seg, a_damage, 0.0f, 0.0f, 0.0f));
				}
				out = lo >= 1.0e9f ? 0.0f : lo;
			}
		}
		FlushEvents();
		return out;
	}

	float DamageAs(RE::TESObjectREFR* a_ref, std::string_view a_segment, float a_damage, std::uint32_t a_material)
	{
		if (!a_ref || a_damage <= 0.0f || !g_enabled) {
			return 0.0f;
		}
		float out = 0.0f;
		{
			const std::scoped_lock lock{ g_mutex };
			std::vector<RE::NiAVObject*> segs;
			CollectMatching(a_ref, a_segment, segs);
			if (segs.empty()) {
				if (AllSegments(a_segment)) {
					out = DamageRootSlot(a_ref, a_damage);
				}
			} else {
				float lo = 1.0e9f;
				for (auto* seg : segs) {
					const auto scaled = ScaleByMaterial(a_ref, seg, a_damage, a_material);
					lo = std::min(lo, DamageNode(a_ref, seg, scaled, 0.0f, 0.0f, 0.0f));
				}
				out = lo >= 1.0e9f ? 0.0f : lo;
			}
		}
		FlushEvents();
		return out;
	}

	std::int32_t DamageAtLocked(
		RE::TESObjectREFR* a_ref,
		float              a_x,
		float              a_y,
		float              a_z,
		float              a_radius,
		float              a_damage,
		std::uint32_t      a_material)
	{
		if (!a_ref || a_damage <= 0.0f || a_radius < 0.0f) {
			return 0;
		}
		std::vector<RE::NiAVObject*> segs;
		ListSegments(a_ref, segs);
		const RE::NiPoint3 origin{ a_x, a_y, a_z };
		const float r2 = a_radius * a_radius;
		std::int32_t broke = 0;
		for (auto* seg : segs) {
			if (!seg || AlreadyHeld(seg)) {
				continue;
			}
			if (seg->world.translate.GetSquaredDistance(origin) > r2) {
				continue;
			}
			auto& st = SeedHP(a_ref->GetFormID(), seg);
			const bool was = st.broken;
			const auto scaled = ScaleByMaterial(a_ref, seg, a_damage, a_material);
			DamageNode(a_ref, seg, scaled, 0.0f, 0.0f, 0.0f);
			if (!was && SeedHP(a_ref->GetFormID(), seg).broken) {
				++broke;
			}
		}
		return broke;
	}

	std::int32_t DamageAt(RE::TESObjectREFR* a_ref, float a_x, float a_y, float a_z, float a_radius, float a_damage)
	{
		if (!a_ref || a_damage <= 0.0f || a_radius < 0.0f || !g_enabled) {
			return 0;
		}
		std::int32_t broke = 0;
		{
			const std::scoped_lock lock{ g_mutex };
			broke = DamageAtLocked(a_ref, a_x, a_y, a_z, a_radius, a_damage, 0);
		}
		FlushEvents();
		return broke;
	}

	std::int32_t DamageAtAs(
		RE::TESObjectREFR* a_ref,
		float              a_x,
		float              a_y,
		float              a_z,
		float              a_radius,
		float              a_damage,
		std::uint32_t      a_material)
	{
		if (!a_ref || a_damage <= 0.0f || a_radius < 0.0f || !g_enabled) {
			return 0;
		}
		std::int32_t broke = 0;
		{
			const std::scoped_lock lock{ g_mutex };
			broke = DamageAtLocked(a_ref, a_x, a_y, a_z, a_radius, a_damage, a_material);
		}
		FlushEvents();
		return broke;
	}

	std::int32_t DamageRadius(float a_x, float a_y, float a_z, float a_radius, float a_damage)
	{
		return DamageRadiusAs(a_x, a_y, a_z, a_radius, a_damage, 0);
	}

	std::int32_t DamageRadiusAs(
		float         a_x,
		float         a_y,
		float         a_z,
		float         a_radius,
		float         a_damage,
		std::uint32_t a_material)
	{
		if (a_damage <= 0.0f || a_radius < 0.0f || !g_enabled) {
			return 0;
		}
		const auto ids = Seg::KnownIDs();
		const RE::NiPoint3 origin{ a_x, a_y, a_z };
		const float pad = a_radius + 256.0f;
		const float pad2 = pad * pad;
		std::int32_t broke = 0;
		{
			const std::scoped_lock lock{ g_mutex };
			for (const auto id : ids) {
				auto* ref = ResolveRef(id);
				if (!ref) {
					continue;
				}
				const auto p = ref->GetPosition();
				const float dx = p.x - origin.x;
				const float dy = p.y - origin.y;
				const float dz = p.z - origin.z;
				if (dx * dx + dy * dy + dz * dz > pad2) {
					continue;
				}
				broke += DamageAtLocked(ref, a_x, a_y, a_z, a_radius, a_damage, a_material);
			}
		}
		FlushEvents();
		return broke;
	}

	static std::int32_t DamageAllImpl(RE::TESObjectREFR* a_ref, float a_damage, bool a_thermal, float a_speed, float a_heatC)
	{
		if (!a_ref || a_damage <= 0.0f || !g_enabled) {
			return 0;
		}
		std::int32_t broke = 0;
		{
			const std::scoped_lock lock{ g_mutex };
			std::vector<RE::NiAVObject*> segs;
			ListSegments(a_ref, segs);
			if (segs.empty()) {
				if (!a_thermal) broke = DamageRootSlot(a_ref, a_damage) <= 0.0f ? 1 : 0;
			} else {
				for (auto* seg : segs) {
					if (a_thermal) {
						Seg::Record rec;
						if (Seg::Find(a_ref->GetFormID(), SegmentKey(seg), rec) &&
							((rec.minWearSpeed && a_speed < *rec.minWearSpeed) ||
							 (rec.minWearHeatC && a_heatC < *rec.minWearHeatC))) {
							continue;
						}
					}
					auto& st = SeedHP(a_ref->GetFormID(), seg);
					const bool was = st.broken;
					DamageNode(a_ref, seg, a_damage, 0.0f, 0.0f, 0.0f);
					if (!was && SeedHP(a_ref->GetFormID(), seg).broken) {
						++broke;
					}
				}
			}
		}
		FlushEvents();
		return broke;
	}

	std::int32_t DamageAll(RE::TESObjectREFR* a_ref, float a_damage)
	{
		return DamageAllImpl(a_ref, a_damage, false, 0.f, 0.f);
	}

	std::int32_t DamageAllThermal(RE::TESObjectREFR* a_ref, float a_damage, float a_speed, float a_heatC)
	{
		return DamageAllImpl(a_ref, a_damage, true, a_speed, a_heatC);
	}

	std::int32_t DetachSegment(RE::TESObjectREFR* a_ref, std::string_view a_segment, float a_ix, float a_iy, float a_iz)
	{
		if (!a_ref || !g_enabled) {
			return 0;
		}
		std::int32_t n = 0;
		{
			const std::scoped_lock lock{ g_mutex };
			if (AllSegments(a_segment)) {
				n = SplitPieces(a_ref, 1.0f, true);
			} else {
				std::vector<RE::NiAVObject*> segs;
				CollectMatching(a_ref, a_segment, segs);
				for (auto* node : segs) {
					if (!node) {
						continue;
					}
					if (LivingBodyMesh(a_ref, node)) {
						BreakNode(a_ref, node, a_ix, a_iy, a_iz, true);
						++n;
						continue;
					}
					if (DetachOne(a_ref, node, a_ix, a_iy, a_iz)) {
						auto& st = SeedHP(a_ref->GetFormID(), node);
						st.hp = 0.0f;
						st.broken = true;
						++n;
					}
				}
			}
		}
		FlushEvents();
		return n;
	}

	void HideSegment(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		auto mark = [a_ref](RE::NiAVObject* a_node) {
			if (!a_node) {
				return;
			}
			SetCulled(a_node, true, a_ref);
			SeedHP(a_ref->GetFormID(), a_node).broken = true;
		};
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		for (auto* seg : segs) {
			mark(seg);
		}
	}

	void ShowSegment(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		auto mark = [a_ref](RE::NiAVObject* a_node) {
			if (!a_node) {
				return;
			}
			SetCulled(a_node, false, a_ref);
			SeedHP(a_ref->GetFormID(), a_node).broken = false;
		};
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		for (auto* seg : segs) {
			mark(seg);
		}
	}

	void SwapSegment(RE::TESObjectREFR* a_ref, std::string_view a_from, std::string_view a_to)
	{
		if (!a_ref || a_from.empty() || a_to.empty()) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		auto* root = Root3D(a_ref);
		auto* from = FindSegmentNode(root, a_from);
		auto* to = FindSegmentNode(root, a_to);
		if (from) {
			SetCulled(from, true, a_ref);
			SeedHP(a_ref->GetFormID(), from).broken = true;
		}
		if (to) {
			SetCulled(to, false, a_ref);
			SeedHP(a_ref->GetFormID(), to).broken = false;
		}
	}

	bool IsAttached(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return false;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		for (auto* node : segs) {
			if (node && !AlreadyHeld(node)) {
				return true;
			}
		}
		return false;
	}

	bool IsVisible(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return false;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		for (auto* node : segs) {
			if (node && !IsCulled(node) && !AlreadyHeld(node)) {
				return true;
			}
		}
		return false;
	}

	void DeleteCreatedRef(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || !a_ref->IsCreated() || a_ref->IsDeleted() || a_ref->As<RE::Actor>()) {
			return;
		}
		auto* game = RE::GameVM::GetSingleton();
		auto* vm = game ? game->GetVM() : nullptr;
		if (!vm) {
			return;
		}
		const RE::BSFixedString script{ "arc_conduitcast" };
		const RE::BSFixedString fn{ "DeleteConstruct" };
		vm->DispatchStaticCall(
			script,
			fn,
			[a_ref](RE::BSScrapArray<RE::BSScript::Variable>& a_args) {
				a_args.clear();
				RE::BSScript::Variable vRef;
				RE::BSScript::PackVariable(vRef, a_ref);
				a_args.push_back(vRef);
				return true;
			},
			nullptr,
			0);
	}

	void BreakRef(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || a_ref->As<RE::Actor>()) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		SplitPieces(a_ref, 1.0f, true);
		DropOwned(a_ref->GetFormID());
		g_brokenRefs.insert(a_ref->GetFormID());
		DisableRef(a_ref, g_deleteCreated);
	}

	void RestoreRef(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		g_brokenRefs.erase(a_ref->GetFormID());
		EnableRef(a_ref);
	}

	std::int32_t Discover(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || !g_enabled) {
			return 0;
		}
		const auto n = (GraphChanged(), Seg::Discover(a_ref, true));
		BindAllCollision(Root3D(a_ref));
		return n;
	}

	bool HasSegments(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return false;
		}
		Seg::Discover(a_ref);
		BindAllCollision(Root3D(a_ref));
		return Seg::Has(a_ref->GetFormID());
	}

	std::int32_t SegmentMaterial(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return 0;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			return 0;
		}
		Seg::Record rec;
		if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec)) {
			return static_cast<std::int32_t>(rec.material);
		}
		return static_cast<std::int32_t>(ParseTags(NodeName(segs.front())).material);
	}

	RE::BSFixedString SegmentGroup(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return RE::BSFixedString{ "" };
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			return RE::BSFixedString{ "" };
		}
		Seg::Record rec;
		if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec) && !rec.group.empty()) {
			return RE::BSFixedString{ rec.group.c_str() };
		}
		const auto tags = ParseTags(NodeName(segs.front()));
		return RE::BSFixedString{ tags.group.c_str() };
	}

	std::int32_t BrokenCount(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return 0;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		std::int32_t n = 0;
		for (auto* seg : segs) {
			if (SeedHP(a_ref->GetFormID(), seg).broken) {
				++n;
			}
		}
		return n;
	}

	std::int32_t CrippledCount(RE::TESObjectREFR* a_ref, std::string_view a_limb)
	{
		if (!a_ref) {
			return 0;
		}
		(GraphChanged(), Seg::Discover(a_ref, true));
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_limb, segs);
		std::int32_t n = 0;
		for (auto* seg : segs) {
			if (seg && LivingBodyMesh(a_ref, seg) && !AlreadyHeld(seg) && IsCulled(seg)) {
				++n;
			}
		}
		return n;
	}

	RE::BSFixedString GetLastBroken(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return RE::BSFixedString{ "" };
		}
		const std::scoped_lock lock{ g_mutex };
		auto it = g_lastBroken.find(a_ref->GetFormID());
		if (it == g_lastBroken.end()) {
			return RE::BSFixedString{ "" };
		}
		return RE::BSFixedString{ it->second.c_str() };
	}

	bool IsBroken(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return false;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		for (auto* seg : segs) {
			if (SeedHP(a_ref->GetFormID(), seg).broken) {
				return true;
			}
		}
		return false;
	}

	bool IsCracked(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return false;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		for (auto* seg : segs) {
			const auto& st = SeedHP(a_ref->GetFormID(), seg);
			if (st.cracked && !st.broken) {
				return true;
			}
		}
		return false;
	}

	std::int32_t SegmentLeak(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return 0;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			return 0;
		}
		Seg::Record rec;
		if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec) && rec.hasLeak) {
			return static_cast<std::int32_t>(rec.leak);
		}
		const auto tags = ParseTags(NodeName(segs.front()));
		return tags.hasLeak ? static_cast<std::int32_t>(tags.leak) : 0;
	}

	RE::BSFixedString SegmentHazard(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return RE::BSFixedString{ "" };
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			return RE::BSFixedString{ "" };
		}
		Seg::Record rec;
		if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec) && !rec.hazard.empty()) {
			return RE::BSFixedString{ rec.hazard.c_str() };
		}
		const auto tags = ParseTags(NodeName(segs.front()));
		return RE::BSFixedString{ tags.hazard.c_str() };
	}

	RE::BSFixedString SegmentAnim(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return RE::BSFixedString{ "" };
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			return RE::BSFixedString{ "" };
		}
		Seg::Record rec;
		if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec) && !rec.anim.empty()) {
			return RE::BSFixedString{ rec.anim.c_str() };
		}
		const auto tags = ParseTags(NodeName(segs.front()));
		return RE::BSFixedString{ tags.anim.c_str() };
	}

	RE::BSFixedString SegmentReveal(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return RE::BSFixedString{ "" };
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			return RE::BSFixedString{ "" };
		}
		Seg::Record rec;
		if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec) && !rec.reveal.empty()) {
			return RE::BSFixedString{ rec.reveal.c_str() };
		}
		return RE::BSFixedString{ ParseTags(NodeName(segs.front())).reveal.c_str() };
	}

	RE::BSFixedString SegmentSwap(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return RE::BSFixedString{ "" };
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			return RE::BSFixedString{ "" };
		}
		Seg::Record rec;
		if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec) && !rec.swap.empty()) {
			return RE::BSFixedString{ rec.swap.c_str() };
		}
		return RE::BSFixedString{ ParseTags(NodeName(segs.front())).swap.c_str() };
	}

	float SegmentRadius(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return 0.0f;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			return 0.0f;
		}
		Seg::Record rec;
		if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec) && rec.radius > 0.0f) {
			return rec.radius;
		}
		return ParseTags(NodeName(segs.front())).radius;
	}

	std::int32_t ApplySegmentJson(RE::TESObjectREFR* a_ref, std::string_view a_json)
	{
		if (!a_ref) {
			return 0;
		}
		GraphChanged();
		return Seg::ApplyOverlay(a_ref, a_json);
	}

	std::int32_t ClearSegmentJson(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return 0;
		}
		GraphChanged();
		return Seg::ClearOverlay(a_ref);
	}

	RE::BSFixedString DumpSegmentJson(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return RE::BSFixedString{ "{}" };
		}
		nlohmann::json root;
		root["segments"] = nlohmann::json::array();
		{
			const std::scoped_lock lock{ g_mutex };
			std::vector<RE::NiAVObject*> segs;
			ListSegments(a_ref, segs);
			for (auto* seg : segs) {
				if (!seg) {
					continue;
				}
				nlohmann::json row;
				row["id"] = SegmentKey(seg);
				row["node"] = std::string{ NodeName(seg) };
				const auto& st = SeedHP(a_ref->GetFormID(), seg);
				row["hp"] = st.hp;
				row["max"] = st.maxHp;
				row["broken"] = st.broken;
				row["cracked"] = st.cracked;
				const auto& p = seg->world.translate;
				row["x"] = p.x;
				row["y"] = p.y;
				row["z"] = p.z;
				Seg::Record rec;
				if (Seg::Find(a_ref->GetFormID(), SegmentKey(seg), rec)) {
					if (rec.hardness != Seg::Hardness::kNeutral) {
						row["hardness"] = rec.hardness;
					}
					if (rec.minWearSpeed) row["speed"] = *rec.minWearSpeed;
					if (rec.minWearHeatC) row["heatC"] = *rec.minWearHeatC;
					if (!rec.group.empty()) {
						row["group"] = rec.group;
					}
					if (!rec.chain.empty()) {
						row["chain"] = rec.chain;
					}
					if (!rec.hazard.empty()) {
						row["hazard"] = rec.hazard;
					}
				}
				root["segments"].push_back(std::move(row));
			}
		}
		auto text = root.dump();
		if (text.size() > 12000) {
			text.resize(12000);
		}
		return RE::BSFixedString{ text.c_str() };
	}

	RE::BSFixedString FindNearest(RE::TESObjectREFR* a_ref, float a_x, float a_y, float a_z)
	{
		if (!a_ref) {
			return RE::BSFixedString{ "" };
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		ListSegments(a_ref, segs);
		const RE::NiPoint3 origin{ a_x, a_y, a_z };
		RE::NiAVObject* nearest = nullptr;
		float best = 1.0e12f;
		for (auto* seg : segs) {
			if (!seg) {
				continue;
			}
			const float d2 = seg->world.translate.GetSquaredDistance(origin);
			if (d2 < best) {
				best = d2;
				nearest = seg;
			}
		}
		if (!nearest) {
			return RE::BSFixedString{ "" };
		}
		const auto key = SegmentKey(nearest);
		return RE::BSFixedString{ key.c_str() };
	}

	float SegmentX(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return 0.0f;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		return segs.empty() || !segs.front() ? 0.0f : segs.front()->world.translate.x;
	}

	float SegmentY(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return 0.0f;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		return segs.empty() || !segs.front() ? 0.0f : segs.front()->world.translate.y;
	}

	float SegmentZ(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return 0.0f;
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		return segs.empty() || !segs.front() ? 0.0f : segs.front()->world.translate.z;
	}

	std::int32_t GroupCount(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return 0;
		}
		const std::scoped_lock lock{ g_mutex };
		Seg::Discover(a_ref);
		std::set<std::string> groups;
		for (const auto& rec : Seg::Records(a_ref->GetFormID())) {
			if (!rec.group.empty()) {
				groups.insert(rec.group);
			}
		}
		return static_cast<std::int32_t>(groups.size());
	}

	RE::BSFixedString GroupName(RE::TESObjectREFR* a_ref, std::int32_t a_index)
	{
		if (!a_ref || a_index < 0) {
			return RE::BSFixedString{ "" };
		}
		const std::scoped_lock lock{ g_mutex };
		Seg::Discover(a_ref);
		std::set<std::string> groups;
		for (const auto& rec : Seg::Records(a_ref->GetFormID())) {
			if (!rec.group.empty()) {
				groups.insert(rec.group);
			}
		}
		if (static_cast<std::size_t>(a_index) >= groups.size()) {
			return RE::BSFixedString{ "" };
		}
		auto it = groups.begin();
		std::advance(it, a_index);
		return RE::BSFixedString{ it->c_str() };
	}

	RE::BSFixedString SegmentChain(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return RE::BSFixedString{ "" };
		}
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_segment, segs);
		if (segs.empty()) {
			return RE::BSFixedString{ "" };
		}
		Seg::Record rec;
		if (Seg::Find(a_ref->GetFormID(), SegmentKey(segs.front()), rec) && !rec.chain.empty()) {
			return RE::BSFixedString{ rec.chain.c_str() };
		}
		return RE::BSFixedString{ ParseTags(NodeName(segs.front())).chain.c_str() };
	}

	std::int32_t PollEvent()
	{
		const std::scoped_lock lock{ g_mutex };
		if (g_poll.empty()) {
			g_current = {};
			return 0;
		}
		g_current = g_poll.front();
		g_poll.pop_front();
		return g_current.kind;
	}

	std::int32_t PendingEventCount()
	{
		const std::scoped_lock lock{ g_mutex };
		return static_cast<std::int32_t>(g_poll.size());
	}

	RE::TESObjectREFR* EventRef()
	{
		const std::scoped_lock lock{ g_mutex };
		if (g_current.formID == 0) {
			return nullptr;
		}
		return SFCF::RefrSidecar::Lookup(g_current.formID);
	}

	RE::BSFixedString EventSegment()
	{
		const std::scoped_lock lock{ g_mutex };
		return RE::BSFixedString{ g_current.key.c_str() };
	}

	RE::BSFixedString EventGroup()
	{
		const std::scoped_lock lock{ g_mutex };
		return RE::BSFixedString{ g_current.group.c_str() };
	}

	RE::BSFixedString EventHazard()
	{
		const std::scoped_lock lock{ g_mutex };
		return RE::BSFixedString{ g_current.hazard.c_str() };
	}

	RE::BSFixedString EventAnim()
	{
		const std::scoped_lock lock{ g_mutex };
		return RE::BSFixedString{ g_current.anim.c_str() };
	}

	std::int32_t EventLeak()
	{
		const std::scoped_lock lock{ g_mutex };
		return static_cast<std::int32_t>(g_current.leak);
	}

	float EventX()
	{
		const std::scoped_lock lock{ g_mutex };
		return g_current.x;
	}

	float EventY()
	{
		const std::scoped_lock lock{ g_mutex };
		return g_current.y;
	}

	float EventZ()
	{
		const std::scoped_lock lock{ g_mutex };
		return g_current.z;
	}

	std::int32_t Cripple(RE::TESObjectREFR* a_ref, std::string_view a_limb)
	{
		if (!a_ref || !g_enabled) {
			return 0;
		}
		(GraphChanged(), Seg::Discover(a_ref, true));
		std::int32_t n = 0;
		{
			const std::scoped_lock lock{ g_mutex };
			std::vector<RE::NiAVObject*> segs;
			CollectMatching(a_ref, a_limb, segs);
			for (auto* a_node : segs) {
				if (!a_node || !LivingBodyMesh(a_ref, a_node)) {
					continue;
				}
				if (IsCulled(a_node) && !AlreadyHeld(a_node)) {
					++n;
					continue;
				}
				BreakNode(a_ref, a_node, 0.0f, 0.0f, 0.0f, true);
				++n;
			}
		}
		FlushEvents();
		return n;
	}

	void RestoreSegment(RE::TESObjectREFR* a_ref, std::string_view a_segment)
	{
		if (!a_ref) {
			return;
		}
		{
			const std::scoped_lock lock{ g_mutex };
			std::vector<RE::NiAVObject*> segs;
			CollectMatching(a_ref, a_segment, segs);
			for (auto* seg : segs) {
				RestoreNode(a_ref, seg);
			}
		}
		FlushEvents();
	}

	void RestoreLimb(RE::TESObjectREFR* a_ref, std::string_view a_limb)
	{
		RestoreSegment(a_ref, a_limb);
	}

	bool IsCrippled(RE::TESObjectREFR* a_ref, std::string_view a_limb)
	{
		if (!a_ref) {
			return false;
		}
		(GraphChanged(), Seg::Discover(a_ref, true));
		const std::scoped_lock lock{ g_mutex };
		std::vector<RE::NiAVObject*> segs;
		CollectMatching(a_ref, a_limb, segs);
		for (auto* a_node : segs) {
			if (a_node && LivingBodyMesh(a_ref, a_node) && !AlreadyHeld(a_node) && IsCulled(a_node)) {
				return true;
			}
		}
		return false;
	}

	void HandleSFSEMessage(std::uint32_t a_type, void* a_data)
	{
		using MT = SFSE::MessagingInterface;
		(void)a_data;
		switch (a_type) {
		case MT::kPreSaveGame:
			FlushPersist();
			break;
		case MT::kPostSaveGame:
			SnapshotPersist();
			break;
		case MT::kPreLoadGame:
			{
				const std::scoped_lock lock{ g_mutex };
				ClearSession();
			}
			break;
		case MT::kPostLoadGame:
			if (SFCF::MainThread::Available()) {
				SFCF::MainThread::Post([]() {
					RestorePersist();
				});
			}
			break;
		default:
			break;
		}
	}

	bool Ready() noexcept
	{
		return g_enabled && g_started;
	}
	// Materials the worn garment / mesh takes up, from FLP absorb= tags on its
	// nodes (e.g. a MAG node "FLP:absorb=urine,water;swell=0.35"). Deduped,
	// up to a_max. SFMAG uses this for world absorption.
	std::uint32_t AbsorbList(RE::TESObjectREFR* a_ref, std::uint32_t* a_out, std::uint32_t a_max)
	{
		if (!a_ref || !a_out || a_max == 0) {
			return 0;
		}
		auto* root = Root3D(a_ref);
		if (!root) {
			return 0;
		}
		std::uint32_t n = 0;
		const auto walk = [&](auto&& self, RE::NiAVObject* a_obj) -> void {
			if (!a_obj || n >= a_max) {
				return;
			}
			const auto tags = ParseTags(NodeName(a_obj));
			for (const auto m : tags.absorb) {
				if (m == 0xFFFFFFFFu) {
					continue;
				}
				bool dup = false;
				for (std::uint32_t k = 0; k < n; ++k) {
					dup = dup || a_out[k] == m;
				}
				if (!dup && n < a_max) {
					a_out[n++] = m;
				}
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					self(self, child.get());
				}
			}
		};
		walk(walk, root);
		return n;
	}
}
