#include "Havok.h"

#include "WorldRay.h"

#include "Apotheosis.h"
#include "Config.h"
#include "Motion.h"

#include "RE/A/Actor.h"
#include "RE/B/bhkNPCollisionObject.h"
#include "RE/E/ExtraHavok.h"
#include "RE/IDs_VTABLE.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiCollisionObject.h"
#include "RE/N/NiNode.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REL/Relocation.h"
#include "Util/SigScan.h"

#include "REX/LOG.h"

#include <cstddef>
#include <cstdint>

namespace ARC::Havok
{
	namespace
	{
		using SetLinVelFn = void (*)(void*, std::uint32_t, const float*, int);

		constexpr std::ptrdiff_t kNPWorldFromBhk = 0x50;
		// mov [rsp+10h], rbx; mov [rsp+18h], rbp; push rsi; push r14; push r15; sub rsp, 50h
		constexpr std::uint8_t kVelPrologue[] = {
			0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18,
			0x56, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x50
		};

		SetLinVelFn g_setLinVel{ nullptr };
		bool        g_warnedBox{ false };
		bool        g_warnedRay{ false };

		[[nodiscard]] bool WorldVtableOk(const void* a_world)
		{
			if (!a_world) {
				return false;
			}
			if (!SFCF::Sig::AddressLibraryPresent()) {
				return false;
			}
			const auto got = *reinterpret_cast<const std::uintptr_t*>(a_world);
			const std::uintptr_t known[] = {
				RE::VTABLE::hknpWorld[0].address(),
				RE::VTABLE::hknpWorld[1].address(),
				RE::VTABLE::hknpWorld[2].address(),
				RE::VTABLE::hknpBSWorld[0].address(),
				RE::VTABLE::hknpBSWorld[1].address(),
				RE::VTABLE::hknpBSWorld[2].address(),
			};
			for (const auto id : known) {
				if (got == id) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool IsNpCollision(RE::NiCollisionObject* a_col)
		{
			if (!a_col) {
				return false;
			}
			const auto vt = *reinterpret_cast<std::uintptr_t*>(a_col);
			if (!SFCF::Sig::AddressLibraryPresent()) {
				return false;
			}
			REL::Relocation<std::uintptr_t> linked{ RE::VTABLE::bhkNPCollisionObject[0] };
			REL::Relocation<std::uintptr_t> unlinked{ RE::VTABLE::bhkNPCollisionObjectUnlinked[0] };
			return vt == linked.address() || vt == unlinked.address();
		}

		[[nodiscard]] std::uint32_t BodyIdFromNode(RE::NiAVObject* a_node, int a_depth)
		{
			if (!a_node || a_depth > 8) {
				return kInvalidBodyId;
			}
			if (IsNpCollision(a_node->collisionObject.get())) {
				auto* np = reinterpret_cast<RE::bhkNPCollisionObject*>(a_node->collisionObject.get());
				if (np->HasBodyId()) {
					return np->BodyId();
				}
			}
			if (auto* node = a_node->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					const auto id = BodyIdFromNode(child.get(), a_depth + 1);
					if (id != kInvalidBodyId) {
						return id;
					}
				}
			}
			return kInvalidBodyId;
		}

		[[nodiscard]] std::uintptr_t ResolveLinVel()
		{
			const auto addr = SFCF::Sig::FindCode(
				"Havok", SFCF::Sig::Pattern::kSetBodyLinearVelocity, 160855);
			return addr.value_or(0);
		}

		bool ApplyLinearVelocity(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_velocity)
		{
			if (!g_setLinVel || !a_ref) {
				return false;
			}
			auto*            world = NPWorldOf(a_ref);
			const auto       id = BodyId(a_ref);
			if (!world || id == kInvalidBodyId) {
				return false;
			}
			alignas(16) float vel[4] = { a_velocity.x, a_velocity.y, a_velocity.z, 0.0f };
			g_setLinVel(world, id, vel, 1);
			return true;
		}
	}

	void Init()
	{
		(void)WorldRay::Init();
		const auto addr = ResolveLinVel();
		if (SFCF::Sig::BytesMatch(addr, kVelPrologue, "Havok")) {
			g_setLinVel = reinterpret_cast<SetLinVelFn>(addr);
			REX::INFO(
				"[Havok] SetBodyLinearVelocity bound at {:#x}. "
				"NPWorld(ExtraHavok+0x18→+0x50), BodyId(bhkNPCollisionObject+0x28). "
				"Unmapped: kinematic box, ClosestHit.",
				addr);
			return;
		}

		g_setLinVel = nullptr;
		REX::WARN("[Havok] SetBodyLinearVelocity unresolved; Impulse uses Motion integrator.");
	}

	void* NPWorld(RE::TESObjectCELL* a_cell)
	{
		// Engine-style lookup in WorldRay (interior check, exterior global, no lock, SEH).
		// The old walk read cell+0x50 as an extra list for every cell and crashed on the
		// QASmoke cell (2026-12-07, Havok.cpp:163 access violation, crash log 03-53-46).
		bool  interior = false;
		auto* np = WorldRay::CellWorld(a_cell, &interior);
		static int logged = 0;
		if (logged < 3) {
			++logged;
			REX::INFO("[Havok] cell world {:p} ({}) for cell {:p}", np, interior ? "interior" : "exterior", static_cast<void*>(a_cell));
		}
		return WorldVtableOk(np) ? np : nullptr;
	}

	void* NPWorldOf(RE::TESObjectREFR* a_ref)
	{
		return a_ref ? NPWorld(a_ref->parentCell) : nullptr;
	}

	bool HasWorld(RE::TESObjectCELL* a_cell)
	{
		return NPWorld(a_cell) != nullptr;
	}

	std::uint32_t BodyId(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return kInvalidBodyId;
		}
		const auto  lock = a_ref->loadedData.LockRead();
		const auto* data = *lock;
		if (!data || !data->data3D) {
			return kInvalidBodyId;
		}
		return BodyIdFromNode(data->data3D.get(), 0);
	}

	bool HasBody(RE::TESObjectREFR* a_ref)
	{
		return BodyId(a_ref) != kInvalidBodyId;
	}

	bool Impulse(RE::Actor* a_victim, const RE::NiPoint3& a_velocity, bool a_limpFirst)
	{
		if (!a_victim || a_velocity.Length() <= 0.0f) {
			return false;
		}
		if (Apotheosis::Ignores(a_victim)) {
			return false;
		}
		if (a_limpFirst && HasBody(a_victim)) {
			(void)Motion::Limp(a_victim);
		}
		if (ApplyLinearVelocity(a_victim, a_velocity)) {
			return true;
		}
		if (Motion::Push(a_victim, a_velocity)) {
			return true;
		}
		return false;
	}

	bool Shove(RE::TESObjectREFR* a_from, RE::Actor* a_victim, float a_force, bool a_limpFirst)
	{
		if (!a_from || !a_victim || a_force <= 0.0f) {
			return false;
		}
		if (Apotheosis::Ignores(a_victim)) {
			return false;
		}
		if (a_limpFirst && HasBody(a_victim)) {
			(void)Motion::Limp(a_victim);
		}
		RE::NiPoint3 dir = a_victim->GetPosition() - a_from->GetPosition();
		const float  length = dir.Length();
		if (length >= 1.0f) {
			dir /= length;
			const float speed = a_force * Config::Get().MotionShoveSpeed();
			if (ApplyLinearVelocity(a_victim, dir * speed)) {
				return true;
			}
		}
		return Motion::Shove(a_from, a_victim, a_force);
	}

	bool Lift(RE::Actor* a_victim, float a_upSpeed)
	{
		if (!a_victim || a_upSpeed <= 0.0f) {
			return false;
		}
		return Impulse(a_victim, RE::NiPoint3{ 0.0f, 0.0f, a_upSpeed }, HasBody(a_victim));
	}

	bool Drive(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_velocity)
	{
		if (!a_ref || a_velocity.Length() <= 0.0f) {
			return false;
		}
		return ApplyLinearVelocity(a_ref, a_velocity);
	}

	bool PlaceKinematicBox(
		RE::TESObjectREFR*,
		const RE::NiPoint3&,
		const RE::NiPoint3&,
		const RE::NiPoint3&)
	{
		if (!g_warnedBox) {
			g_warnedBox = true;
			REX::WARN(
				"[Havok] PlaceKinematicBox unmapped — bhkAddBodiesCommand (sizeof 0x48, "
				"handler ID 471617) only inserts already-allocated body ids. No convex-box "
				"mint wrapped. Effects must soft-block (OBB + Impulse) + HAZD/Construct visual.");
		}
		return false;
	}

	bool ClosestHit(
		RE::TESObjectREFR*,
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_dir,
		float               a_maxDist,
		RE::NiPoint3&       a_hitOut,
		std::uint32_t&      a_bodyOut)
	{
		// hknpBSWorld::CastRay through WorldRay (ported from the Climb plugin).
		RE::NiPoint3 dir = a_dir;
		if (dir.Unitize() <= 0.0f || a_maxDist <= 0.0f) {
			return false;
		}
		const RE::NiPoint3 to{ a_origin.x + dir.x * a_maxDist, a_origin.y + dir.y * a_maxDist, a_origin.z + dir.z * a_maxDist };
		const auto hit = WorldRay::Cast(a_origin, to);
		if (!hit.hit) {
			return false;
		}
		a_hitOut = hit.point;
		a_bodyOut = hit.body;
		return true;
	}
}
