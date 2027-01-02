// Akimbo pose probe (reverse-engineering pass, 2026-12-14).
//
// Goal: two one-handed pistols held one per hand. The right arm keeps the vanilla
// pistol animation; the left arm and WeaponLeft copy it, mirrored, after the game has
// animated the skeleton. Facts from the vanilla skeletons (3rd, 1st, female, crowd):
//   - every left bone's rest local = mirror of the right one:
//       child of C_Chest (L_Clavicle, WeaponLeft): L = P * R * F, t_L = P * t_R
//       child of a sided bone (biceps, forearm, wrist, fingers, twists): L = F * R * F, t_L = F * t_R
//     with P = diag(1, 1, -1) (chest space) and F = diag(1, -1, 1) (bone space), on the
//     matrices as the .nif stores them.
//   - WEAPON and WeaponLeft hang off C_Chest; the gun graph's two-bone IK pulls the
//     hands to R_HandIk / L_HandIk (children of WEAPON). Graph variable bNoLeftHandIK
//     (player_gun.agx "LeftArm IK", Disable Variable) turns the left one off; the exe
//     never names it, the graph never assigns it.
//   - SetGraphVariableBool = rva 0xF0A2B0 (holder, const BSFixedString*, bool).
//   - TESCamera::Update (rva 0xF14380) is called directly from PlayerCamera's update
//     (call at 0x1E8C08C) and from a PlayerCharacter virtual (call at 0x1A4B66D).
//     Writes made after it were visible for TrueFirstPerson (its arm moves showed).
//
// Probe results (run dualwield_akimbo_20261214-154100): in memory world = local * parent
// on raw entries (the .nif matrices transposed), so the mirror on raw memory is
// L = F * R * Mp (formula B); exact (0.000 m) in both skeletons and still in place
// later; bNoLeftHandIK is taken by the player graph.
//
// The pose (DualWield [Akimbo]): with two pistols drawn, every frame after the camera
// update: left-hand IK off, left arm + WeaponLeft = mirrored right side, first person
// spread outward, left arm lowered while aiming down sights. During an off-hand shot
// the graph's mirror plays the fire on the left arm; the right arm is held at its last
// own pose then (the graph would give it the mirrored support grip).

#include "DualWield.h"
#include "CameraPoseGate.h"
#include "ShieldAttachment.h"
#include "Util/Ini.h"
#include "Arc7Arms.h"
#include "Arc7Graph.h"
#include <bit>
#include <cstring>
#include "../../CombatShields/Bash.h"
#include "../../CombatShields/Motion.h"
#include <mutex>
#include "RE/P/PlayerCamera.h"
#include "RE/U/UI.h"
#include "RE/P/Projectile.h"


#include "REX/LOG.h"

#include "RE/A/Actor.h"
#include "RE/B/BSFixedString.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiMatrix3.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiPoint.h"
#include "RE/I/IAnimationGraphManagerHolder.h"
#include "RE/P/PlayerCharacter.h"
#include "Util/MainThread.h"
#include "../../ArcaneConduit/src/WeaponPosePass.h"
#include "Util/Memory.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include "REL/Relocation.h"
#include "../../ArcaneConduit/src/ProjectileHooks.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <string>
#include <vector>

namespace DW::Akimbo
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		constexpr std::uintptr_t kCamUpdateRva = 0xF14380;
		constexpr std::uintptr_t kCallSites[] = { 0x1E8C08C, 0x1A4B66D };
		constexpr std::uintptr_t kSetBoolRva = 0xF0A2B0;
		constexpr std::uint8_t   kSetBoolBytes[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x41, 0x0F, 0xB6, 0xF0 };
		constexpr std::size_t    kGet3DSlot = 171;        // Actor: Get3D(out, firstPerson)
		constexpr std::size_t    kNodeUpdateSlot = 73;    // NiAVObject: update self + children (TrueFirstPerson)
		constexpr std::uintptr_t kUpdateDataGlobalRva = 0x5E7A420;

		using CamUpdateFn = void (*)(void*);
		using SetBoolFn = bool (*)(void*, const RE::BSFixedString*, bool);

		std::uintptr_t       g_base{ 0 };
		bool                 g_hooked{ false };
		SetBoolFn            g_setBool{ nullptr };
		std::atomic<int>     g_calls{ 0 };
		std::atomic<bool>    g_testOn{ false };
		Clock::time_point    g_testUntil{};
		std::atomic<int>     g_frames{ 0 };
		bool                 g_ikOff{ false };
		bool                 g_loggedWrite{ false };
		int                  g_mode{ 1 };  // 1 = F R Mp (proven); 0 = P R F (probe only)

		// Last written left-wrist world positions, to see if they are still there later.
		RE::NiPoint3 g_wroteWrist[2]{};
		bool         g_wrote[2]{ false, false };

		float& E(RE::NiMatrix3& m, int r, int c) { return reinterpret_cast<float*>(&m.entry[r])[c]; }
		float  E(const RE::NiMatrix3& m, int r, int c) { return reinterpret_cast<const float*>(&m.entry[r])[c]; }

		RE::NiMatrix3 Mul(const RE::NiMatrix3& a, const RE::NiMatrix3& b)
		{
			RE::NiMatrix3 o{};
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					float s = 0.0f;
					for (int k = 0; k < 3; ++k) {
						s += E(a, r, k) * E(b, k, c);
					}
					E(o, r, c) = s;
				}
			}
			return o;
		}

		RE::NiMatrix3 Transpose(const RE::NiMatrix3& a)
		{
			RE::NiMatrix3 o{};
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					E(o, r, c) = E(a, c, r);
				}
			}
			return o;
		}

		RE::NiPoint3 Apply(const RE::NiMatrix3& m, const RE::NiPoint3& v)
		{
			return { E(m, 0, 0) * v.x + E(m, 0, 1) * v.y + E(m, 0, 2) * v.z,
				E(m, 1, 0) * v.x + E(m, 1, 1) * v.y + E(m, 1, 2) * v.z,
				E(m, 2, 0) * v.x + E(m, 2, 1) * v.y + E(m, 2, 2) * v.z };
		}

		float Diff(const RE::NiMatrix3& a, const RE::NiMatrix3& b)
		{
			float d = 0.0f;
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					d = std::max(d, std::fabs(E(a, r, c) - E(b, r, c)));
				}
			}
			return d;
		}

		// Diagonal sign flips on raw entries. Row r negated = D * M; column c = M * D.
		RE::NiMatrix3 FlipRow(RE::NiMatrix3 m, int r)
		{
			for (int c = 0; c < 3; ++c) {
				E(m, r, c) = -E(m, r, c);
			}
			return m;
		}
		RE::NiMatrix3 FlipCol(RE::NiMatrix3 m, int c)
		{
			for (int r = 0; r < 3; ++r) {
				E(m, r, c) = -E(m, r, c);
			}
			return m;
		}

		// Mirrored local rotation for a left node from its right twin. a_chest: the
		// parent is C_Chest (mirror axis z = row/col 2), else a sided bone (y = 1).
		RE::NiMatrix3 MirrorRot(const RE::NiMatrix3& R, bool a_chest, int a_mode)
		{
			const int pAxis = a_chest ? 2 : 1;
			return a_mode == 0 ? FlipCol(FlipRow(R, pAxis), 1) : FlipCol(FlipRow(R, 1), pAxis);
		}

		RE::NiPoint3 MirrorPos(RE::NiPoint3 t, bool a_chest)
		{
			if (a_chest) {
				t.z = -t.z;
			} else {
				t.y = -t.y;
			}
			return t;
		}

		RE::NiAVObject* Root(RE::Actor* a_actor, bool a_first)
		{
			if (!a_actor) {
				return nullptr;
			}
			if (!a_first) {
				const auto lock = a_actor->loadedData.LockRead();
				const auto* data = *lock;
				return data ? data->data3D.get() : nullptr;
			}
			using Fn = RE::NiPointer<RE::NiAVObject>* (*)(RE::Actor*, RE::NiPointer<RE::NiAVObject>*, bool);
			auto**                        vtbl = *reinterpret_cast<void***>(a_actor);
			RE::NiPointer<RE::NiAVObject> out;
			reinterpret_cast<Fn>(vtbl[kGet3DSlot])(a_actor, &out, true);
			return out.get();
		}

		RE::NiAVObject* Find(RE::NiAVObject* a_root, const char* a_name)
		{
			auto* node = a_root ? a_root->GetAsNiNode() : nullptr;
			return node ? node->GetObjectByName(RE::BSFixedString{ a_name }) : nullptr;
		}

		void GameUpdate(RE::NiAVObject* a_node)
		{
			alignas(16) std::byte data[0x50]{};
			std::memcpy(data + 0x44, reinterpret_cast<const void*>(g_base + kUpdateDataGlobalRva), 4);
			using Fn = void (*)(void*, void*);
			auto** vtbl = *reinterpret_cast<void***>(a_node);
			reinterpret_cast<Fn>(vtbl[kNodeUpdateSlot])(a_node, data);
		}

		bool SetBool(RE::Actor* a_actor, const char* a_name, bool a_value)
		{
			if (!g_setBool || !a_actor) {
				return false;
			}
			const RE::BSFixedString name{ a_name };
			return g_setBool(reinterpret_cast<std::byte*>(a_actor) + 0x60, &name, a_value);
		}

		// Mirror target of a world point: reflect it through the chest's mirror plane.
		RE::NiPoint3 MirrorWorld(RE::NiAVObject* a_chest, const RE::NiPoint3& a_p)
		{
			const auto& cw = a_chest->world;
			const float s = cw.scale != 0.0f ? cw.scale : 1.0f;
			// chest space = R^T (p - t) / s under parent*local (column) math, and the
			// layout check below says which; mode 1 uses the transposed matrix.
			const RE::NiMatrix3 R = g_mode == 0 ? cw.rotate : Transpose(cw.rotate);
			RE::NiPoint3 d{ a_p.x - cw.translate.x, a_p.y - cw.translate.y, a_p.z - cw.translate.z };
			RE::NiPoint3 local = Apply(Transpose(R), d);
			local.x /= s;
			local.y /= s;
			local.z /= s;
			local.z = -local.z;
			const RE::NiPoint3 back = Apply(R, local);
			return { cw.translate.x + back.x * s, cw.translate.y + back.y * s, cw.translate.z + back.z * s };
		}

		// Copy every L_ node under a_left from its R_ twin, mirrored, top-down.
		int MirrorTree(RE::NiAVObject* a_root, RE::NiAVObject* a_left, bool a_chest)
		{
			if (!a_left) {
				return 0;
			}
			int         n = 0;
			const char* ln = a_left->name.c_str();
			std::string twin;
			if (ln && std::strncmp(ln, "L_", 2) == 0) {
				twin = std::string("R_") + (ln + 2);
			} else if (ln && std::strcmp(ln, "WeaponLeft") == 0) {
				twin = "WEAPON";
			}
			if (!twin.empty()) {
				if (auto* r = Find(a_root, twin.c_str())) {
					a_left->local.rotate = MirrorRot(r->local.rotate, a_chest, g_mode);
					a_left->local.translate = MirrorPos(r->local.translate, a_chest);
					a_left->local.scale = r->local.scale;
					++n;
				}
			}
			if (auto* node = a_left->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					if (child) {
						n += MirrorTree(a_root, child.get(), false);
					}
				}
			}
			return n;
		}

		void WritePose(RE::Actor* a_player, bool a_first)
		{
			auto* root = Root(a_player, a_first);
			auto* chest = Find(root, "C_Chest");
			auto* clav = Find(root, "L_Clavicle");
			auto* wl = Find(root, "WeaponLeft");
			if (!chest || !clav) {
				return;
			}
			int n = MirrorTree(root, clav, true);
			GameUpdate(clav);
			if (wl) {
				n += MirrorTree(root, wl, true);
				GameUpdate(wl);
			}
			auto* lw = Find(root, "L_Wrist");
			auto* rw = Find(root, "R_Wrist");
			if (lw && rw) {
				const int i = a_first ? 1 : 0;
				g_wroteWrist[i] = lw->world.translate;
				g_wrote[i] = true;
				if (!g_loggedWrite) {
					const auto want = MirrorWorld(chest, rw->world.translate);
					REX::INFO("[DualWield] akimbo test ({}): {} nodes mirrored; L_Wrist {:.3f} m from the mirrored R_Wrist (0 = the mirror maths fits), arms {:.2f} m apart.",
						a_first ? "1st" : "3rd", n, lw->world.translate.GetDistance(want), lw->world.translate.GetDistance(rw->world.translate));
				}
			}
		}

		// ---- the pose ---------------------------------------------------------
		Settings             g_set{};
		std::atomic<bool>    g_wanted{ false };      // DualWield: two pistols, left real, no reload
		std::atomic<bool>    g_holdRight{ false };   // DualWield: off-hand shot (graph mirror on)
		std::uint64_t        g_lastStamp{ ~0ull };
		Clock::time_point    g_lastPose{};
		Clock::time_point    g_ikResend{};
		float                g_sightBlend{ 0.0f };
		bool                 g_poseOn{ false };
		bool                 g_loggedPose[2]{ false, false };

		struct Skel
		{
			RE::NiAVObject*                                   root{ nullptr };
			std::vector<std::pair<RE::NiAVObject*, RE::NiTransform>> right;  // R_ arm + WEAPON, last own pose
		};
		Skel g_skel[2]{};

		constexpr std::uintptr_t kPlayerAnimHolderVtRva = 0x4CBC2E8;

		bool SehGraphInt(RE::IAnimationGraphManagerHolder* a_h, const RE::BSFixedString* a_name, std::int32_t* a_out)
		{
			__try {
				return a_h->GetGraphVariableImplInt(*a_name, *a_out);
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		bool Sighted(RE::PlayerCharacter* a_player)
		{
			auto* h = static_cast<RE::IAnimationGraphManagerHolder*>(a_player);
			if (*reinterpret_cast<std::uintptr_t*>(h) != g_base + kPlayerAnimHolderVtRva) {
				return false;
			}
			static const RE::BSFixedString kSighted{ "iIsSighted" };
			std::int32_t v = 0;
			return SehGraphInt(h, &kSighted, &v) && v > 0;
		}

		bool HoldsGun(RE::NiAVObject* a_root, const char* a_name)
		{
			auto* node = Find(a_root, a_name);
			auto* n = node ? node->GetAsNiNode() : nullptr;
			if (!n) {
				return false;
			}
			for (auto& c : n->Children()) {
				if (c) {
					return true;
				}
			}
			return false;
		}

		void CollectRight(RE::NiAVObject* a_node, std::vector<std::pair<RE::NiAVObject*, RE::NiTransform>>& a_out)
		{
			if (!a_node) {
				return;
			}
			a_out.emplace_back(a_node, a_node->local);
			if (auto* n = a_node->GetAsNiNode()) {
				for (auto& c : n->Children()) {
					if (c) {
						const char* cn = c->name.c_str();
						if (cn && std::strncmp(cn, "R_", 2) == 0) {
							CollectRight(c.get(), a_out);
						}
					}
				}
			}
		}

		// Chest-local position of a world point (world = local * parent on raw entries).
		RE::NiPoint3 ToChest(RE::NiAVObject* a_chest, const RE::NiPoint3& a_p)
		{
			const auto&  w = a_chest->world;
			const float  s = w.scale != 0.0f ? w.scale : 1.0f;
			RE::NiPoint3 d{ a_p.x - w.translate.x, a_p.y - w.translate.y, a_p.z - w.translate.z };
			auto row = [&](int i) { return (E(w.rotate, i, 0) * d.x + E(w.rotate, i, 1) * d.y + E(w.rotate, i, 2) * d.z) / s; };
			return { row(0), row(1), row(2) };
		}

		// Row-vector rotation about chest-local z (the left/right axis).
		RE::NiMatrix3 RotZ(float a_rad)
		{
			RE::NiMatrix3 q{};
			const float   c = std::cos(a_rad), s = std::sin(a_rad);
			E(q, 0, 0) = c;
			E(q, 0, 1) = s;
			E(q, 1, 0) = -s;
			E(q, 1, 1) = c;
			E(q, 2, 2) = 1.0f;
			return q;
		}

		RE::NiPoint3 RowMul(const RE::NiPoint3& v, const RE::NiMatrix3& m)
		{
			return { v.x * E(m, 0, 0) + v.y * E(m, 1, 0) + v.z * E(m, 2, 0), v.x * E(m, 0, 1) + v.y * E(m, 1, 1) + v.z * E(m, 2, 1),
				v.x * E(m, 0, 2) + v.y * E(m, 1, 2) + v.z * E(m, 2, 2) };
		}

		// Swing a chest child about pivot c (chest-local) by q.
		void SwingChild(RE::NiAVObject* a_node, const RE::NiPoint3& a_c, const RE::NiMatrix3& a_q)
		{
			a_node->local.rotate = Mul(a_node->local.rotate, a_q);
			RE::NiPoint3 r{ a_node->local.translate.x - a_c.x, a_node->local.translate.y - a_c.y, a_node->local.translate.z - a_c.z };
			r = RowMul(r, a_q);
			a_node->local.translate = { r.x + a_c.x, r.y + a_c.y, r.z + a_c.z };
		}

		void Pose(RE::PlayerCharacter* a_player, bool a_first, bool a_holdRight, float a_sight)
		{
			const int i = a_first ? 1 : 0;
			auto&     sk = g_skel[i];
			auto*     root = Root(a_player, a_first);
			if (!root) {
				return;
			}
			if (sk.root != root) {
				sk = {};
				sk.root = root;
			}
			auto* chest = Find(root, "C_Chest");
			auto* lclav = Find(root, "L_Clavicle");
			auto* rclav = Find(root, "R_Clavicle");
			auto* wl = Find(root, "WeaponLeft");
			auto* wr = Find(root, "WEAPON");
			if (!chest || !lclav || !rclav || !wl || !wr) {
				return;
			}
			if (a_holdRight && !sk.right.empty()) {
				// Off-hand shot: the graph mirrors, so the left arm already plays the
				// fire; the right arm keeps its own last pose.
				for (auto& [node, tf] : sk.right) {
					node->local = tf;
				}
				GameUpdate(rclav);
				GameUpdate(wr);
			} else {
				sk.right.clear();
				CollectRight(rclav, sk.right);
				sk.right.emplace_back(wr, wr->local);
				(void)MirrorTree(root, lclav, true);
				(void)MirrorTree(root, wl, true);
			}
			// Which way is the body's left in chest space: from the shoulders (L_Biceps vs
			// R_Biceps), which never cross. (The .nif rest says -z; in game it is +z.)
			// First person holds the right gun near (or across) the centre line, so the
			// mirror can put the left hand beside or right of it: keep the left wrist at
			// least the gap further left than the right wrist.
			const float gap = a_first ? g_set.spreadFirst : g_set.spreadThird;
			float       moved = 0.0f;
			GameUpdate(lclav);
			auto* lwr = Find(root, "L_Wrist");
			auto* rwr = Find(root, "R_Wrist");
			auto* lsh = Find(root, "L_Biceps");
			auto* rsh = Find(root, "R_Biceps");
			float leftSign = 1.0f;
			if (lsh && rsh) {
				leftSign = ToChest(chest, lsh->world.translate).z >= ToChest(chest, rsh->world.translate).z ? 1.0f : -1.0f;
			}
			if (lwr && rwr && gap > 0.0f) {
				const float lz = ToChest(chest, lwr->world.translate).z;
				const float rz = ToChest(chest, rwr->world.translate).z;
				const float apart = leftSign * (lz - rz);  // > 0: left hand is on the left
				if (apart < gap) {
					moved = leftSign * (gap - apart);
					lclav->local.translate.z += moved;
					wl->local.translate.z += moved;
				}
			}
			if (a_sight > 0.0f && g_set.sightDropDeg > 0.0f) {
				// Lower the left arm and gun about the shoulder: of the two swing
				// directions, the one that takes the wrist down (world up in chest space).
				GameUpdate(lclav);
				auto* lw = Find(root, "L_Wrist");
				const RE::NiPoint3 c = lclav->local.translate;
				const float        a = g_set.sightDropDeg * a_sight * 0.0174533f;
				RE::NiPoint3       up{ E(chest->world.rotate, 0, 2), E(chest->world.rotate, 1, 2), E(chest->world.rotate, 2, 2) };
				float              sign = 1.0f;
				if (lw) {
					const auto  p = ToChest(chest, lw->world.translate);
					RE::NiPoint3 r{ p.x - c.x, p.y - c.y, p.z - c.z };
					const auto  pa = RowMul(r, RotZ(a));
					const auto  pb = RowMul(r, RotZ(-a));
					const float ha = pa.x * up.x + pa.y * up.y + pa.z * up.z;
					const float hb = pb.x * up.x + pb.y * up.y + pb.z * up.z;
					sign = ha <= hb ? 1.0f : -1.0f;
				}
				const auto q = RotZ(sign * a);
				SwingChild(lclav, c, q);
				SwingChild(wl, c, q);
			}
			GameUpdate(lclav);
			GameUpdate(wl);
			if (!g_loggedPose[i]) {
				g_loggedPose[i] = true;
				auto* lw = Find(root, "L_Wrist");
				auto* rw = Find(root, "R_Wrist");
				float side = 0.0f;
				if (lw && rw) {
					side = leftSign * (ToChest(chest, lw->world.translate).z - ToChest(chest, rw->world.translate).z);
				}
				REX::INFO("[DualWield] akimbo pose on ({} person): hands {:.2f} m apart, left hand {:.2f} m left of the right (moved out {:.2f} m, left = {}z).",
					a_first ? "1st" : "3rd", (lw && rw) ? lw->world.translate.GetDistance(rw->world.translate) : -1.0f, side, std::fabs(moved), leftSign > 0 ? "+" : "-");
			}
		}

		void SetIk(RE::PlayerCharacter* a_player, bool a_off)
		{
			(void)SetBool(a_player, "bNoLeftHandIK", a_off);
		}

        // Publish only positions from the completed pose. The weapon-fire worker
        // must never walk or retain the live animation graph.
        struct Barrels
        {
            Clock::time_point at{};
            RE::NiPoint3 point[2]{};
            bool valid[2]{};
            RE::TESObjectREFR* owner{};
        };
        std::mutex barrelLock;
        Barrels barrels;
        std::atomic<std::uint64_t> poseEpoch{};

        void ClearBarrels()
        {
            std::lock_guard lock(barrelLock);
            ++poseEpoch;
            barrels = {};
        }

        void CaptureBarrels(RE::PlayerCharacter* player)
        {
            const auto epoch = poseEpoch.load();
            Barrels next{};
            next.owner = player;
            auto* camera = RE::PlayerCamera::GetSingleton();
            const bool first = camera && (camera->IsInFirstPerson() || camera->QCameraEquals(RE::CameraState::kIronSights));
            auto* view = first ? Root(player, true) : nullptr;
            auto* body = Root(player, false);
            const auto feet = player->GetPosition();
            for (unsigned i = 0; i < 2; ++i) {
                for (auto* root : { view, body }) {
                    if (!root) continue;
                    auto* hand = Find(root, i ? "WeaponLeft" : "WEAPON");
                    auto* node = Find(hand, "ProjectileNode");
                    if (!node) continue;
                    const auto pos = node->world.translate;
                    const float reach = pos.GetDistance(feet);
                    if (!(reach > 0.001f && reach <= 3.0f)) continue;
                    next.point[i] = pos;
                    next.valid[i] = true;
                    break;
                }
            }
            next.at = Clock::now();
            std::lock_guard lock(barrelLock);
            // A reload or holster can invalidate a capture while we traverse the nodes.
            if (epoch == poseEpoch.load() && g_wanted.load()) barrels = next;
        }

        using LaunchFn = void* (*)(void*, RE::ProjectileLaunchData*, std::uint32_t);
        LaunchFn launchOriginal{};
        static_assert(offsetof(RE::ProjectileLaunchData, equipIndex) == 0x90);
        static_assert(offsetof(RE::ProjectileLaunchData, useOrigin) == 0xE4);

        void* LaunchFromHand(void* out, RE::ProjectileLaunchData* shot, std::uint32_t flags)
        {
            if (!shot || !g_wanted.load() || !shot->projectileBase || shot->spell ||
                shot->equipIndex.index > 1 || !shot->shooter ||
                shot->shooter != RE::PlayerCharacter::GetSingleton()) {
                return launchOriginal(out, shot, flags);
            }
            const auto hand = shot->equipIndex.index;
            Barrels frame;
            {
                std::lock_guard lock(barrelLock);
                frame = barrels;
            }
            const auto old = shot->origin.position;
            const auto pos = frame.point[hand];
            if (frame.owner != shot->shooter || !frame.valid[hand] ||
                Clock::now() - frame.at > std::chrono::milliseconds(100) ||
                !(old.GetDistance(pos) <= 4.0f)) {
                return launchOriginal(out, shot, flags);
            }
            // The engine already computed a target for this pellet. Leave that
            // target, the cell and all weapon-specific flags in place.
            const bool wasExplicit = shot->useOrigin;
            shot->origin.position = pos;
            shot->useOrigin = true;
            void* result = launchOriginal(out, shot, flags);
            shot->origin.position = old;
            shot->useOrigin = wasExplicit;
            static std::atomic<unsigned> samples[2]{};
            if (samples[hand].fetch_add(1) < 4)
                REX::INFO("[DualWield] muzzle hand={} ({:.3f}, {:.3f}, {:.3f}) shift={:.3f} m", hand, pos.x, pos.y, pos.z, old.GetDistance(pos));
            return result;
        }

        void InstallBarrels()
        {
            // 1.16.244 weapon fire, after the aim builder, inside the pellet loop.
            constexpr std::uint8_t signature[] = {
                0x45,0x33,0xc0,0x48,0x8d,0x95,0x90,0,0,0,0x48,0x8d,0x4d,0x30,
                0xe8,0xed,0x5e,0x09,0x01,0x48,0x8b,0xd0 };
            const auto site = g_base + 0xAA5E50;
            if (launchOriginal) return;
            const auto next=ARC::ProjectileHooks::predecessor(site+14);
            if (!next || next==reinterpret_cast<std::uintptr_t>(&LaunchFromHand) ||
                std::memcmp(reinterpret_cast<const void*>(site), signature, 14) ||
                std::memcmp(reinterpret_cast<const void*>(site+19), signature+19, 3)) {
                REX::WARN("[DualWield] unexpected projectile call, leaving muzzle handling unchanged.");
                return;
            }
            launchOriginal = reinterpret_cast<LaunchFn>(next);
            REL::GetTrampoline().write_call<5>(site + 14, reinterpret_cast<std::uintptr_t>(&LaunchFromHand));
            REX::INFO("[DualWield] per-hand muzzle hook installed.");
        }


        std::atomic<int> shieldRequest{};
        using CombatShields::Motion::Strike;
        std::atomic<Strike> bashStart{Strike::none};
        std::atomic<bool> rushDrive{}, recoilStart{};
        CombatShields::Motion::Track shieldTrack;
        bool shieldIk{};
        std::atomic<unsigned> plateViews{};
        std::atomic<ULONGLONG> plateSample{};
        CameraPose::Gate poseGate;
        bool poseInstalled{};

        // Only the local first-person skeleton gets a transmissive plate.
        // Inventory, world drops and the exterior keep their solid titanium faces.
        bool Visor(RE::NiAVObject* body,bool inside)
        {
            auto* a=Find(body,"CS770_Plate0");
            auto* b=Find(body,"CS770_Plate1");
            auto* va=Find(body,"CS770_Visor0");
            auto* vb=Find(body,"CS770_Visor1");
            // The articulated shield has a real opening and a single crystal
            // insert. Only the earlier paired-surface model needs a swap.
            if (!va && !vb && a && b && Find(body,"CS770_Caelumite") && Find(body,"CS770_Lining"))
                return true;
            if (!a || !b || !va || !vb) return false;
            for (auto* mesh : {a,b,va,vb}) {
                const bool visor=mesh==va || mesh==vb;
                if (visor==inside) mesh->flags &= ~std::uint64_t{1};
                else mesh->flags |= 1;
            }
            return true;
        }

#include "FollowHand.inl"

        bool AnimatePlate(RE::Actor* player,RE::NiAVObject* root,bool first,CombatShields::Motion::Key k,int site)
        {
            using namespace CombatShields::Motion;
            if(!root || (first && (root->flags&1))) return false;
            auto* slot=Find(root,"WeaponLeft");
            auto* body=Find(slot,"CS770_Body");
            if(!slot || !body) return first ? MissingMount(slot ? "CS770_Body" : "WeaponLeft") : false;
            if(first ? !MountPathVisible(body,slot,root) : (body->flags&1)!=0) return false;
            const bool inside=first;
            const bool paired=Visor(body,inside);
            static bool announced[2]{};
            if (paired && !announced[first]) {
                REX::INFO("[DualWield] CS770A first={} window={}",first,
                    Find(body,"CS770_Visor0") ? (inside ? "visor" : "solid") : "crystal");
                announced[first]=true;
            }
            auto* chest=Find(root,"C_Chest");
            auto* clav=Find(root,"L_Clavicle");
            auto* upper=Find(root,"L_Biceps");
            auto* fore=Find(root,"L_Forearm");
            auto* wrist=Find(root,"L_Wrist");
            if (!chest || !clav || !upper || !fore || !wrist ||
                !slot->parent || !(slot->parent->world.scale > 1.e-6f) || (!first && slot->parent!=chest) ||
                upper->parent!=clav || fore->parent!=upper || wrist->parent!=fore) {
                if(!first) return false;
                return MissingMount(!chest?"C_Chest":!clav?"L_Clavicle":!upper?"L_Biceps":
                    !fore?"L_Forearm":!wrist?"L_Wrist":"arm or socket parent");
            }
            if(first && (!InBranch(clav,chest) || !InBranch(slot,root))) return MissingMount("first-person branch");
            const float a=fore->local.translate.x,b=wrist->local.translate.x;
            if (!(a>.12f && a<.48f && b>.12f && b<.48f)) return false;
            const float yaw=player->GetAngleZ();
            const V x{std::cos(yaw),-std::sin(yaw),0}, y{std::sin(yaw),std::cos(yaw),0}, z{0,0,1};
            auto world=[&](V v){return x*v.x+y*v.y+z*v.z;};
            auto pt=[](RE::NiPoint3 p){return V{p.x,p.y,p.z};};
            const V origin=pt(chest->world.translate);
            const float scale=chest->world.scale;
            if (!(scale>.5f && scale<1.6f)) return false;
            auto orientWorld=[&](RE::NiAVObject* bone,V forward,V side){
                const V r=unit(forward), u=unit(cross(r,side)), f=cross(u,r);
                RE::NiMatrix3 mat{};
                int i=0;
                for(auto v:{r,f,u}){
                    E(mat,i,0)=v.x; E(mat,i,1)=v.y; E(mat,i,2)=v.z; ++i;
                }
                bone->local.rotate=Mul(mat,Transpose(bone->parent->world.rotate));
                GameUpdate(bone);
            };
            // The first-person camera may update only once. Bind before any
            // procedural arm writes can replace the animated wrist sample.
            if(first) {
                return FollowHand(root,false,site,shieldTrack.lift);
            }

            MountFrame bind{};
            const auto parent=ReadMount(slot->parent->world);
            if(!parent.valid() || !BodyBind(body,slot,bind)) return false;
            const V p=(pt(upper->world.translate)-origin)*(1.f/scale);
            if (!(p.norm2()<1.f)) return false;
            const V shoulder{p.dot(x),p.dot(y),p.z};
            const float feetZ=player->GetPosition().z;
            const float chestHeight=(origin.z-feetZ)/scale;
            if(!std::isfinite(chestHeight)) return false;
            const auto arm=solve(k,shoulder,a,b,chestHeight);
            auto orient=[&](RE::NiAVObject* bone,V forward,V side){
                orientWorld(bone,world(forward),world(side));
            };
            const V humerus=arm.elbow-shoulder, radius=arm.wrist-arm.elbow;
            const V normal=unit(cross(humerus,radius));
            if (!(normal.norm2()>.99f)) return false;
            auto& overlay=shieldHands[0];
            overlay.remember(18,"L_Biceps",upper);
            overlay.remember(15,"L_Forearm",fore);
            overlay.remember(16,"L_Wrist",wrist);
            orient(upper,humerus,cross(normal,humerus));
            orient(fore,radius,cross(normal,radius));
            overlay.joints[18].written=upper->local.rotate;
            overlay.joints[15].written=fore->local.rotate;
            // Starfield hand space: +X along the metacarpals, +Y toward the little finger.
            // Solve the wrist first. The handle follows the live knuckles, including
            // animation offsets, instead of using the theoretical IK end point.
            const V down{0,0,-1};
            orient(wrist,arm.front,down);
            overlay.joints[16].written=wrist->local.rotate;
            const V palm=pt(wrist->world.translate);
            auto* middle=Find(wrist,"L_Middle");
            auto* index=Find(wrist,"L_Index");
            auto* ring=Find(wrist,"L_Ring");
            V grip=palm+world(arm.front*.078f+arm.right*.023f)*scale;
            if (middle && index && ring) {
                const auto line=(pt(index->world.translate)+pt(middle->world.translate)+pt(ring->world.translate))*(1.f/3.f);
                const auto span=(line-palm).norm2()/(scale*scale);
                if (span>.0025f && span<.0169f)
                    grip=line+world(arm.right*Attach::knuckleOffset+down*.009f)*scale;
            }
            const MountFrame target{grip,world(arm.right),world(arm.front),z,scale};
            const auto slotPose=Attach::slotLocal(parent,bind,target,slot->local.scale);
            if(!slotPose.valid()) return false;
            WriteMount(slot,slotPose);
            CloseShieldHand(body,wrist,false);
            // CRS-7A. Both fittings are direct children of the weapon body.
            // Keep the grip at the knuckles while the band tracks the actual arm.
            auto* cuff=Find(body,"CS770_Cuff");
            auto* link=Find(body,"CS770_Strut");
            if (cuff && link && cuff->parent==body && link->parent==body) {
                const V delta=pt(fore->world.translate)-palm;
                const V axis=unit(delta);
                const V center=palm+delta*.38f;
                const V mount=pt(body->world.translate)+world(arm.front*.086f-arm.right*.086f)*body->world.scale;
                const V toMount=mount-center;
                const V radial=unit(toMount-axis*axis.dot(toMount));
                const V cuffJoint=center+radial*(.064f*body->world.scale);
                const V rod=mount-cuffJoint;
                auto localDir=[&](V v){return V{v.dot(x),v.dot(y),v.z};};
                if (axis.norm2()>.99f && radial.norm2()>.99f && rod.norm2()>.0001f) {
                    cuff->local.translate=ToChest(body,{center.x,center.y,center.z});
                    orient(cuff,localDir(axis),localDir(radial));
                    link->local.translate=ToChest(body,{cuffJoint.x,cuffJoint.y,cuffJoint.z});
                    link->local.scale=std::sqrt(rod.norm2())/(.18f*body->world.scale);
                    orient(link,localDir(rod),localDir(axis));
                }
            }
            if(player!=RE::PlayerCharacter::GetSingleton()) return true;
            static int lastGrip[2]{};
            const int state=shieldRequest.load();
            if(MountTrace()) {
                static ULONGLONG nextSample{};
                const auto now=GetTickCount64();
                if(state!=lastGrip[first] || (chestHeight<.90f && now>=nextSample)) {
                    nextSample=now+200;
                    constexpr auto bounds=CombatShields::Bash::Plate::tree[0];
                    const auto& w=body->world;
                    auto support=[&](int axis,short lo,short hi){
                        const float v=worldAxis(w.rotate,axis).z;
                        return v*(v<0 ? hi : lo);
                    };
                    const float rim=w.translate.z-feetZ+w.scale*CombatShields::Bash::Plate::unit*
                        (support(0,bounds.x,bounds.X)+support(1,bounds.y,bounds.Y)+support(2,bounds.z,bounds.Z));
                    REX::INFO("[ShieldStance] chest={} rollSin={} rimBound={} gripZ={} elbowZ={}",
                        chestHeight,worldAxis(w.rotate,0).z,rim,grip.z-feetZ,fore->world.translate.z-feetZ);
                }
            }
            if (state!=lastGrip[first]) {
                lastGrip[first]=state;
                const auto actual=pt(body->world.translate);
                  if(cuff && link){
                      auto center=palm+(pt(fore->world.translate)-palm)*.38f;
                      auto mount=actual+world(arm.front*.086f-arm.right*.086f)*body->world.scale;
                      auto endPoint=pt(link->world.translate)+worldAxis(link->world.rotate,0)*(.18f*link->world.scale);
                      REX::INFO("[DualWield] CRS7A first={} state={} cuff error {:.2f} mm strut error {:.2f} mm",
                          first,state,1000.f*std::sqrt((pt(cuff->world.translate)-center).norm2()),1000.f*std::sqrt((mount-endPoint).norm2()));
                  }
                REX::INFO("[DualWield] shield grip first={} state={} anchor error {:.1f} mm, wrist {:.1f} mm, knuckles={}",
                    first,state,1000.f*std::sqrt((actual-grip).norm2()),
                    1000.f*std::sqrt((actual-palm).norm2()),middle && index && ring);
            }
            return true;
        }

        CombatShields::Motion::Sight PlateSight(RE::PlayerCharacter* player)
        {
            using namespace CombatShields::Motion;
            auto* camera=RE::PlayerCamera::GetSingleton();
            if(!camera || !camera->cameraRoot) return {};
            const auto& view=camera->cameraRoot->world;
            const auto yaw=player->GetAngleZ();
            const V right{std::cos(yaw),-std::sin(yaw),0},forward{right.y*-1.f,right.x,0};
            const auto local=[&](V v){ return V{v.dot(right),v.dot(forward),v.z}; };
            const V aim=local(unit(worldAxis(view.rotate,1)));
            if(camera->IsInFirstPerson() || camera->QCameraEquals(RE::CameraState::kIronSights)){
                auto* chest=Find(Root(player,true),"C_Chest");
                if(chest && chest->world.scale>.5f && chest->world.scale<1.6f){
                    const auto delta=view.translate-chest->world.translate;
                    return Sight::project(local(V{delta.x,delta.y,delta.z}*(1.f/chest->world.scale)),aim);
                }
            }
            // Follow aim pitch from shoulder height without pulling the
            // shield sideways when the external camera orbits the player.
            return Sight::project({0,0,.342f},{0,aim.y,aim.z});
        }

        void UpdatePlate(RE::PlayerCharacter* player,float dt,Clock::time_point now,int site=-1)
        {
            const int mode=shieldRequest.load();
            const auto strike=bashStart.exchange(Strike::none);
            const bool recoil=recoilStart.exchange(false);
            bool attached=false;
            static CombatShields::Motion::SightFilter sight;
            if (mode && player) {
                const auto motion=shieldTrack.step(dt,mode==2,strike!=Strike::none,recoil,strike,rushDrive.load());
                const auto key=sight.update(PlateSight(player),dt).place(motion);
                auto* worldRoot=Root(player,false);
                auto* viewRoot=Root(player,true);
                // Compare the incoming scene with the pose write, including failed attachments.
                const bool traceLeaves=MountTrace();
                const bool traceFirst=traceLeaves && viewRoot && viewRoot!=worldRoot && FirstView();
                auto sample=[&](bool first) {
                    static thread_local int lastMode[2]{};
                    static thread_local unsigned ticks[2]{};
                    const bool due=lastMode[first]!=mode || ++ticks[first]%30==0;
                    lastMode[first]=mode;
                    return due;
                };
                const bool watchWorld=traceLeaves && sample(false);
                const bool watchView=traceFirst && sample(true);
                auto inspect=[&](RE::NiAVObject* root,bool first,const char* phase,bool placed) {
                    const auto stamp=SFCF::MainThread::FrameStamp();
                    auto* slot=root ? Find(root,"WeaponLeft") : nullptr;
                    auto* body=slot ? Find(slot,"CS770_Body") : nullptr;
                    if(!body) {
                        REX::INFO("[ShieldLeaf] frame={} site={} first={} mode={} phase={} missing={}",
                            stamp,site,first,mode,phase,!root?"root":!slot?"slot":"body");
                        return;
                    }
                    auto* camera=RE::PlayerCamera::GetSingleton();
                    const auto plate=ReadMount(body->world);
                    if(camera && camera->cameraRoot && plate.valid()) {
                        const auto view=ReadMount(camera->cameraRoot->world);
                        const auto eye=plate.inverse(view.origin-plate.origin)*(1.f/plate.scale);
                        const auto ray=plate.inverse(view.y),up=plate.inverse(view.z);
                        REX::INFO("[ShieldView] frame={} site={} first={} mode={} phase={} placed={} eye={},{},{} ray={},{},{} up={},{},{}",
                            stamp,site,first,mode,phase,placed,eye.x,eye.y,eye.z,ray.x,ray.y,ray.z,up.x,up.y,up.z);
                    }
                    for(auto label:{"CS770_Plate0","CS770_Plate1","CS770_Caelumite","CS770_Lining","CS770_GripPalm"}) {
                        auto* leaf=Find(body,label);
                        if(!leaf) {
                            REX::INFO("[ShieldLeaf] frame={} first={} phase={} missing={}",stamp,first,phase,label);
                            continue;
                        }
                        const auto t=ReadMount(leaf->world);
                        REX::INFO("[ShieldLeaf] frame={} site={} first={} mode={} phase={} placed={} name={} pathVisible={} flags={} scale={} bodyScale={} bodyDistance={} axisDots={},{},{}",
                            stamp,site,first,mode,phase,placed,label,MountPathVisible(leaf,slot,root),
                            static_cast<std::uint64_t>(leaf->flags),t.scale,plate.scale,
                            leaf->world.translate.GetDistance(body->world.translate),
                            t.x.dot(plate.x),t.y.dot(plate.y),t.z.dot(plate.z));
                    }
                };
                if(watchWorld) inspect(worldRoot,false,"before",false);
                if(watchView) inspect(viewRoot,true,"before",false);
                const bool world=AnimatePlate(player,worldRoot,false,key,site);
                const bool local=viewRoot && viewRoot!=worldRoot && FirstView() &&
                    AnimatePlate(player,viewRoot,true,key,site);
                if(!world && worldRoot) shieldHands[0].release(worldRoot);
                if(!local && viewRoot && viewRoot!=worldRoot) shieldHands[1].release(viewRoot);
                if(watchWorld) inspect(worldRoot,false,"after",world);
                if(watchView) inspect(viewRoot,true,"after",local);
                // Opt-in camera center ray in shield space, before render submission.
                if(mode==2 && MountTrace()) {
                    static unsigned rays{};
                    auto* camera=RE::PlayerCamera::GetSingleton();
                    const bool first=FirstView();
                    auto* root=first ? (local ? viewRoot : nullptr) : (world ? worldRoot : nullptr);
                    if(root && camera && camera->cameraRoot && rays<1200) {
                        if(auto* body=Find(Find(root,"WeaponLeft"),"CS770_Body")) {
                            const auto plate=ReadMount(body->world);
                            const auto view=ReadMount(camera->cameraRoot->world);
                            if(plate.valid()) {
                                const auto eye=plate.inverse(view.origin-plate.origin)*(1.f/plate.scale);
                                const auto ray=plate.inverse(view.y);
                                const auto up=plate.inverse(view.z);
                                ++rays;
                                REX::INFO("[ShieldRay] frame={} first={} lift={} eye={},{},{} ray={},{},{} up={},{},{}",
                                    SFCF::MainThread::FrameStamp(),first,shieldTrack.lift,eye.x,eye.y,eye.z,
                                    ray.x,ray.y,ray.z,up.x,up.y,up.z);
                            }
                        }
                    }
                }
                plateViews.store((world ? 1u : 0u) | (local ? 2u : 0u));
                plateSample.store(GetTickCount64());
                attached=world || local;
                if (attached!=shieldIk) REX::INFO("[DualWield] CS770A arms, first={} third={}",local,world);
            } else {
                if(player && shieldIk) {
                    if(auto* world=Root(player,false)) shieldHands[0].release(world);
                    if(auto* view=Root(player,true)) shieldHands[1].release(view);
                }
                shieldTrack={}; sight={}; plateViews.store(0);
            }
            if (attached!=shieldIk || (attached && now>=g_ikResend)) {
                SetIk(player,attached);
                if (attached!=shieldIk) REX::INFO("[DualWield] WeaponLeft CS770_Body pose active={}",attached);
                shieldIk=attached;
                g_ikResend=now+std::chrono::milliseconds(500);
            }
        }

		#include "Arc7Pose.inl"

		void AfterCameraPose(RE::PlayerCharacter* a_player,int site)
		{
			// Two call sites can run in one frame: once per engine frame.
			const auto stamp = SFCF::MainThread::FrameStamp();
			if (stamp != 0 && stamp == g_lastStamp) {
                // A second camera site may see a newer animated hand. Never
                // advance Track, consume a strike, or write the world arm here.
                if(shieldRequest.load() && FirstView()) {
                    auto* view=Root(a_player,true);
                    if(view && view!=Root(a_player,false)) (void)FollowHand(view,true,site,shieldTrack.lift);
                }
				return;
			}
			g_lastStamp = stamp;
			const auto now = Clock::now();
			const float dt = std::clamp(std::chrono::duration<float>(now - g_lastPose).count(), 0.0f, 0.1f);
			g_lastPose = now;
			Sling::Restore();

			// Cheap flags first: the 3D (and its lock) is only touched while DualWield says
			// two pistols are out and no loading screen is up. Taking the player's
			// loadedData lock on every camera update, loading screens included, froze
			// cell loads (2 of 3 runs, 2026-12-14).
            if (shieldIk || shieldRequest.load()) {
                if (g_poseOn) { ClearBarrels(); g_poseOn=false; SetIk(a_player,false); }
                UpdatePlate(a_player,dt,now,site);
                if (shieldRequest.load()) return;
            }
			bool on = g_set.enabled && g_wanted.load();
			if (on) {
				auto* r3 = Root(a_player, false);
				on = r3 && HoldsGun(r3, "WEAPON") && HoldsGun(r3, "WeaponLeft");
			}
			if (!on) {
				if (g_poseOn) {
					ClearBarrels();
					g_poseOn = false;
					SetIk(a_player, false);
					g_sightBlend = 0.0f;
					g_loggedPose[0] = g_loggedPose[1] = false;
					REX::INFO("[DualWield] akimbo pose off.");
				}
				Sling::Animate(a_player,false,dt);
				return;
			}
			if (!g_poseOn || now >= g_ikResend) {
				SetIk(a_player, true);  // re-sent: a graph reload (weapon swap) resets it
				g_ikResend = now + std::chrono::milliseconds(500);
			}
			g_poseOn = true;
			const float want = Sighted(a_player) ? 1.0f : 0.0f;
			const float step = g_set.sightBlend > 0.0f ? dt / g_set.sightBlend : 1.0f;
			g_sightBlend = want > g_sightBlend ? std::min(want, g_sightBlend + step) : std::max(want, g_sightBlend - step);
			const bool hold = g_holdRight.load();
			Pose(a_player, false, hold, g_sightBlend);
			Pose(a_player, true, hold, g_sightBlend);
			Sling::Animate(a_player,true,dt);
			CaptureBarrels(a_player);
		}

		void AfterCamera(int site)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			if (!g_testOn.load()) {
				AfterCameraPose(player,site);
                ARC::WeaponVisibility::finish(GameUpdate,
                    (reinterpret_cast<const std::uint8_t*>(player)[0xFC]&7)>=3);
				return;
			}
			if (Clock::now() >= g_testUntil) {
				g_testOn.store(false);
				(void)SetBool(player, "bNoLeftHandIK", false);
				g_ikOff = false;
				REX::INFO("[DualWield] akimbo test over after {} frames; left-hand IK back on.", g_frames.load());
				return;
			}
			if (!g_ikOff) {
				g_ikOff = true;
				REX::INFO("[DualWield] akimbo test: bNoLeftHandIK=true {}.", SetBool(player, "bNoLeftHandIK", true) ? "taken by the graph" : "NOT taken");
			}
			WritePose(player, false);
			WritePose(player, true);
			g_loggedWrite = g_frames.fetch_add(1) > 0;
		}

		CamUpdateFn   g_orig[2]{ nullptr, nullptr };

		template <int I>
		void CamHook(void* a_cam)
		{
			g_orig[I](a_cam);
			g_calls.fetch_add(1);
			// AfterCameraPose deduplicates camera callbacks by engine frame stamp.
			poseGate.submit(true,GetTickCount64(),[]{ AfterCamera(I); });
		}
	}

    // QASmoke only. Never publish this pose into the player's damage gate.
    bool SecurityPose(RE::Actor* actor,CombatShields::Motion::Key k,bool report)
    {
        auto* root=Root(actor,false);
        if(!AnimatePlate(actor,root,false,k,-1)) return false;
        auto* body=Find(Find(root,"WeaponLeft"),"CS770_Body");
        if(!body || !MountPathVisible(body,Find(root,"WeaponLeft"),root)) return false;
        const auto plate=ReadMount(body->world);
        if(!plate.valid()) return false;
        if(report) {
            const auto p=actor->GetPosition();
            const auto q=RE::PlayerCharacter::GetSingleton()->GetPosition();
            const auto toCamera=CombatShields::Motion::unit({q.x-p.x,q.y-p.y,0});
            const float facing=plate.y.dot(toCamera);
            REX::INFO("[ShieldSecurity] subject={:08X} up={} facing={} height={} view={}",
                actor->GetFormID(),plate.z.z,facing,plate.origin.z-p.z,
                facing>.94f ? "front" : std::abs(facing)<.25f ? "side" :
                facing>.44f && facing<.90f ? "quarter" : "other");
        }
        return plate.z.z>.98f;
    }

	bool Install(bool enableBarrels)
	{
		if (poseInstalled) {
			return true;
		}
		if (SFCF::Memory::ModuleVersionString()!="1.16.244.0") {
            REX::WARN("[DualWield] unsupported camera layout, skipping native pose");
            return false;
        }
        g_base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
		if (std::memcmp(reinterpret_cast<const void*>(g_base + kSetBoolRva), kSetBoolBytes, sizeof(kSetBoolBytes)) == 0) {
			g_setBool = reinterpret_cast<SetBoolFn>(g_base + kSetBoolRva);
		} else {
			REX::WARN("[DualWield] graph bool setter bytes differ at {:#x}.", kSetBoolRva);
		}
        // Other camera plugins can already own these calls at DataLoaded.
        // Preserve each existing call independently, including SFSE relay stubs.
        auto installSite = []<int I>() {
            constexpr auto site=kCallSites[I];
            const auto address=g_base+site;
            const auto* p=reinterpret_cast<const std::uint8_t*>(address);
            if(p[0]!=0xE8){
                REX::WARN("[DualWield] camera site {:#x} is not a direct call, leaving it alone",site);
                return false;
            }
            std::int32_t rel{};
            std::memcpy(&rel,p+1,sizeof(rel));
            const auto target=address+5+rel;
            const auto original=reinterpret_cast<CamUpdateFn>(target);
            const bool chained=target!=g_base+kCamUpdateRva;
            if(chained){
                MEMORY_BASIC_INFORMATION region{};
                constexpr DWORD executable=PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY;
                if(!VirtualQuery(reinterpret_cast<const void*>(target),&region,sizeof(region)) ||
                   region.State!=MEM_COMMIT || !(region.Protect&executable) || (region.Protect&PAGE_GUARD) ||
                   region.AllocationBase==reinterpret_cast<void*>(g_base) ||
                   original==&CamHook<0> || original==&CamHook<1> || target==address){
                    REX::WARN("[DualWield] incompatible camera target at {:#x}, skipping this site",site);
                    return false;
                }
            }
            // Publish the predecessor before installing our callback.
            g_orig[I]=original;
            REL::GetTrampoline().write_call<5>(address,reinterpret_cast<std::uintptr_t>(&CamHook<I>));
            std::int32_t installed{};
            std::memcpy(&installed,p+1,sizeof(installed));
            if(p[0]!=0xE8 || installed==rel) return false;
            REX::INFO("[DualWield] camera site {:#x} installed, chained={}",site,chained);
            return true;
        };
        const bool useSites=SFCF::Ini::FromPluginModule("MadScience.ini").GetBool("DualWield","bHookCamera",true);
        const bool first=useSites && installSite.operator()<0>();
        const bool second=useSites && installSite.operator()<1>();
        g_hooked=first || second;
        poseInstalled=true;
        REX::INFO("[DualWield] camera callbacks enabled={} sites={}/2, gameplay pose fallback available",useSites,int(first)+int(second));
        if(enableBarrels) InstallBarrels();
        return true;
	}

	void Configure(const Settings& a_s)
	{
		g_set = a_s;
	}

    unsigned PlateViews(){return GetTickCount64()-plateSample.load()<500 ? plateViews.load() : 0u;}
    void TickPlate(RE::PlayerCharacter* player)
    {
        if(!poseInstalled || !player) return;
        poseGate.submit(false,GetTickCount64(),[&] {
            // Keep the camera mod's final viewpoint. Only pose the player's
            // attachments, with the same frame stamp and strike consumption.
            auto* ui=RE::UI::GetSingleton();
            if(!ui || ui->IsMenuOpen(RE::BSFixedString{"LoadingMenu"}) ||
                ui->IsMenuOpen(RE::BSFixedString{"MainMenu"})) return;
            static bool reported{};
            if(!reported) {
                REX::INFO("[DualWield] driving weapon pose on gameplay tick without camera writes");
                reported=true;
            }
            AfterCamera(-1);
        });
    }

    void PlateRequest(bool active,bool held,bool recoil)
    {
        shieldRequest.store(active ? (held ? 2 : 1) : 0);
        if (recoil && active) recoilStart.store(true);
    }
    void PlateBash(Strike move){ bashStart.store(move); }
    void PlateDrive(bool moving){ rushDrive.store(moving); }

	void SetWanted(bool a_on)
	{
		if (g_wanted.exchange(a_on) && !a_on) {
			ClearBarrels();
		}
	}

	void SetHoldRight(bool a_on)
	{
		g_holdRight.store(a_on);
	}

	bool PoseOn()
	{
		return g_poseOn;
	}

	CombatShields::Bash::Pose HeldShield(RE::Actor* player, const char* slot, bool requireVisible)
	{
		using namespace CombatShields::Bash;
		if (!player) return {};
		// Damage, blocking and bash sweeps use only the world skeleton.
		const auto feet = player->GetPosition();
		auto* root = Root(player,false);
		auto* hand = Find(root,slot);
		auto* body = Find(hand,"CS770_Body");
		if (!body || (body->flags & 1)) return {};
		if (requireVisible && !MountPathVisible(body,hand,root)) return {};
		const auto& world = body->world;
		const auto p = world.translate;
		const float d = p.GetDistance(feet);
		if (!(d>.1f && d<2.8f)) return {};
		// Raw NiMatrix3 stores local axes by row (see the pose probe above).
		auto axis = [&](int r) { return V{ E(world.rotate,r,0), E(world.rotate,r,1), E(world.rotate,r,2) }; };
		CombatShields::Bash::Pose pose{{p.x,p.y,p.z},axis(0),axis(1),axis(2),world.scale};
		return pose.valid() ? pose : CombatShields::Bash::Pose{};
	}

	CombatShields::Bash::Pose ShieldPose()
	{
		return HeldShield(RE::PlayerCharacter::GetSingleton(),"WeaponLeft",false);
	}

	CombatShields::Bash::V TargetChest(RE::Actor* target)
	{
		const auto feet = target->GetPosition();
		if (auto* node = Find(Root(target,false),"C_Chest")) {
			const auto p = node->world.translate;
			if (p.GetDistance(feet)<2.5f && p.z>feet.z+.2f) return {p.x,p.y,p.z};
		}
		return {feet.x,feet.y,feet.z+1.24f};
	}

	void ShieldPulse(const float (&scales)[4])
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		constexpr const char* rings[]{ "CS770_Wave0", "CS770_Wave1", "CS770_Wave2", "CS770_Field" };
		for (bool first : { false, true }) {
			auto* hand = Find(Root(player, first), "WeaponLeft");
			for (int i = 0; hand && i < 4; ++i) {
				if (auto* ring = Find(hand, rings[i])) {
					if (scales[i] > 0) {
						ring->local.scale = scales[i];
						ring->flags &= ~std::uint64_t{ 1 };
					} else {
						ring->flags |= 1;
					}
				}
			}
		}
	}

	void GunsShown(bool& a_right, bool& a_left)
	{
		auto* r3 = Root(RE::PlayerCharacter::GetSingleton(), false);
		a_right = r3 && HoldsGun(r3, "WEAPON");
		a_left = r3 && HoldsGun(r3, "WeaponLeft");
	}

	std::string Report()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		std::string out = std::format("hooked={} cameraCalls={} setBool={}", g_hooked, g_calls.load(), g_setBool != nullptr);
		for (const bool first : { false, true }) {
			auto* root = Root(player, first);
			auto* chest = Find(root, "C_Chest");
			auto* rc = Find(root, "R_Clavicle");
			auto* lc = Find(root, "L_Clavicle");
			auto* lw = Find(root, "L_Wrist");
			if (!chest || !rc || !lc) {
				out += std::format(" | {}: no arm nodes", first ? "1st" : "3rd");
				continue;
			}
			// Layout: does world = parent.world * local (as CommonLibSF multiplies)?
			const float col = Diff(rc->world.rotate, Mul(chest->world.rotate, rc->local.rotate));
			const float row = Diff(rc->world.rotate, Mul(rc->local.rotate, chest->world.rotate));
			// Mirror formulas against the real left clavicle (close only in a near
			// symmetric pose, e.g. unarmed standing).
			const float a = Diff(lc->local.rotate, MirrorRot(rc->local.rotate, true, 0));
			const float b = Diff(lc->local.rotate, MirrorRot(rc->local.rotate, true, 1));
			out += std::format(" | {}: parent*local err {:.3f}, local*parent err {:.3f}; clavicle mirror A(P R F) err {:.3f}, B(F R P) err {:.3f}",
				first ? "1st" : "3rd", col, row, a, b);
			const int i = first ? 1 : 0;
			if (g_wrote[i] && lw) {
				out += std::format("; L_Wrist {:.3f} m from the last written spot", lw->world.translate.GetDistance(g_wroteWrist[i]));
			}
		}
		return out;
	}

	bool Test(float a_seconds, int a_mode)
	{
		if (!g_hooked) {
			return false;
		}
		g_mode = a_mode == 0 ? 0 : 1;
		g_frames.store(0);
		g_loggedWrite = false;
		g_testUntil = Clock::now() + std::chrono::milliseconds(static_cast<int>(std::clamp(a_seconds, 0.5f, 60.0f) * 1000.0f));
		g_testOn.store(true);
		REX::INFO("[DualWield] akimbo test for {:.1f} s, mirror formula {}.", a_seconds, g_mode == 0 ? "A (P R F)" : "B (F R P)");
		return true;
	}
}
